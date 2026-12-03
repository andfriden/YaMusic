#include "YandexClient.h"
#include <QCoreApplication>

#include "AccountParser.h"
#include "Catalog/SearchParser.h"
#include "Parsers.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>

#include "../Network/ApiError.h"
#include "../Network/RetryingReply.h"
#include "../Network/NetworkTimeouts.h"
#include <QRandomGenerator>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace {
constexpr auto YandexApiBaseUrl = "https://api.music.yandex.net";
}

bool YandexClient::s_lessAiEnabled = false;

// TODO(YM-2241): вынести общий разбор ответа (сетевая ошибка + JSON) в один колбэк.
YandexClient::YandexClient(QObject *parent) : QObject(parent) {}

void YandexClient::setToken(const QString &token) {
  m_token = token.trimmed();
}

bool YandexClient::hasToken() const {
  return !m_token.isEmpty();
}

void YandexClient::setLessAiEnabled(bool enabled) {
  s_lessAiEnabled = enabled;
}

bool YandexClient::lessAiEnabled() {
  return s_lessAiEnabled;
}

QNetworkRequest YandexClient::createRequest(
    const QString &path) const {
  QUrl url;

  if (path.startsWith("http://") ||
      path.startsWith("https://")) {
    url = QUrl(path);
  } else {
    url = QUrl(
        QString(YandexApiBaseUrl) + path);
  }

  QNetworkRequest request{url};
  request.setTransferTimeout(Network::kApiTransferTimeoutMs);

  request.setHeader(
      QNetworkRequest::ContentTypeHeader,
      "application/json");

  request.setAttribute(
      QNetworkRequest::Http2AllowedAttribute,
      false);

  if (hasToken()) {
    request.setRawHeader(
        "Authorization",
        QByteArray("OAuth ") +
            m_token.toUtf8());
  }

  request.setRawHeader(
      "X-Yandex-Music-Client",
      "YandexMusicAndroid/24023621");

  if (s_lessAiEnabled && path.startsWith(QLatin1String("/rotor/"))) {
    request.setRawHeader(
        "X-Yandex-Music-AI-Content-Rate",
        "reduced");
  }

  return request;
}

QNetworkReply *YandexClient::get(
    const QString &path) {
  // GET идемпотентен: временные сбои и 429/5xx повторяются автоматически.
  return new RetryingReply(&m_networkManager, createRequest(path));
}

QNetworkReply *YandexClient::post(
    const QString &path,
    const QJsonObject &body) {
  const QJsonDocument document(body);

  return m_networkManager.post(
      createRequest(path),
      document.toJson(
          QJsonDocument::Compact));
}

QNetworkReply *YandexClient::put(
    const QString &path,
    const QJsonObject &body) {
  const QJsonDocument document(body);

  return m_networkManager.put(
      createRequest(path),
      document.toJson(
          QJsonDocument::Compact));
}

QNetworkReply *YandexClient::sendJsonRequest(
    const QByteArray &verb,
    const QString &path,
    const QJsonObject &body) {
  return m_networkManager.sendCustomRequest(
      createRequest(path),
      verb,
      QJsonDocument(body).toJson(
          QJsonDocument::Compact));
}

QNetworkReply *YandexClient::postForm(
    const QString &path,
    const QUrlQuery &body) {
  QNetworkRequest request =
      createRequest(path);

  request.setHeader(
      QNetworkRequest::ContentTypeHeader,
      "application/x-www-form-urlencoded");

  return m_networkManager.post(
      request,
      body.query(
          QUrl::FullyEncoded)
          .toUtf8());
}

QNetworkReply *YandexClient::rawPost(
    const QNetworkRequest &request,
    const QByteArray &data) {
  return m_networkManager.post(
      request,
      data);
}

void YandexClient::getAccountStatus() {
  QNetworkReply *reply =
      get("/account/status");

  connect(
      reply,
      &QNetworkReply::finished,
      this,
      [this, reply]() {
        const QByteArray data =
            reply->readAll();

        if (reply->error() !=
            QNetworkReply::NoError) {
          const int status =
              reply->attribute(
                  QNetworkRequest::HttpStatusCodeAttribute).toInt();

          emit requestError(
              Network::describeReplyError(reply));

          if (status == 401) emit authenticationExpired();

          reply->deleteLater();
          return;
        }

        QJsonParseError parseError;

        const QJsonDocument document =
            QJsonDocument::fromJson(
                data,
                &parseError);

        if (parseError.error !=
                QJsonParseError::NoError ||
            !document.isObject()) {
          emit requestError(
              QCoreApplication::translate("YaMusic", "Некорректный ответ от Яндекс Музыки"));

          reply->deleteLater();
          return;
        }

        const Account account =
            AccountParser::parse(
                document.object());

        emit accountReceived(account);

        reply->deleteLater();
      });
}

void YandexClient::loadExperiments() {
  QNetworkReply *reply =
      get("/account/experiments/details");

  connect(
      reply,
      &QNetworkReply::finished,
      this,
      [this, reply]() {
        const QByteArray data =
            reply->readAll();

        if (reply->error() !=
            QNetworkReply::NoError) {
          reply->deleteLater();
          return;
        }

        const QJsonDocument document =
            QJsonDocument::fromJson(data);

        QStringList enabled;

        if (document.isObject()) {
          const QJsonObject object =
              document.object();

          for (auto it = object.begin();
               it != object.end(); ++it) {
            const QJsonObject experiment =
                it.value().toObject();

            if (experiment.value("group").toString() ==
                QLatin1String("on")) {
              enabled.append(it.key());
            }
          }
        }

        emit experimentsReceived(enabled);
        reply->deleteLater();
      });
}

void YandexClient::search(
    const QString &query,
    int page) {
  if (m_searchReply) {
    // Указатель сбрасываем до abort(): abort() синхронно присылает
    // finished, и обработчик не должен читать уже закрытый ответ.
    QNetworkReply *previous = m_searchReply;
    m_searchReply.clear();
    previous->abort();
    previous->deleteLater();
  }

  QUrlQuery queryParameters;

  queryParameters.addQueryItem(
      "text",
      query);

  queryParameters.addQueryItem(
      "page",
      QString::number(
          qMax(0, page)));

  queryParameters.addQueryItem(
      "type",
      "all");

  const QString path =
      "/search?" +
      queryParameters.toString(
          QUrl::FullyEncoded);

  QNetworkReply *reply =
      get(path);

  m_searchReply = reply;

  connect(
      reply,
      &QNetworkReply::finished,
      this,
      [this, reply]() {
        if (reply != m_searchReply) {
          reply->deleteLater();
          return;
        }

        m_searchReply.clear();

        const QByteArray data =
            reply->readAll();

        if (reply->error() !=
            QNetworkReply::NoError) {
          emit requestError(
              Network::describeReplyError(reply));

          reply->deleteLater();
          return;
        }

        QJsonParseError parseError;

        const QJsonDocument document =
            QJsonDocument::fromJson(
                data,
                &parseError);

        if (parseError.error !=
                QJsonParseError::NoError ||
            !document.isObject()) {
          emit requestError(
              QCoreApplication::translate("YaMusic", "Некорректный ответ поиска"));

          reply->deleteLater();
          return;
        }

        const SearchResults results =
            SearchParser::parse(
                document.object());

        emit searchReceived(results);

        reply->deleteLater();
      });
}

void YandexClient::searchSuggest(
    const QString &part) {
  if (m_suggestReply) {
    QNetworkReply *previous = m_suggestReply;
    m_suggestReply.clear();
    previous->abort();
    previous->deleteLater();
  }

  const QString trimmed = part.trimmed();

  if (trimmed.isEmpty()) {
    emit searchSuggestionsReceived({}, {});
    return;
  }

  QUrlQuery queryParameters;

  queryParameters.addQueryItem(
      "part",
      trimmed);

  const QString path =
      (m_suggestLegacyFallback
           ? QStringLiteral("/search/suggest?")
           : QStringLiteral("/search/suggestions/q2v?")) +
      queryParameters.toString(
          QUrl::FullyEncoded);

  QNetworkReply *reply =
      get(path);

  m_suggestReply = reply;

  const bool legacy = m_suggestLegacyFallback;

  connect(
      reply,
      &QNetworkReply::finished,
      this,
      [this, reply, trimmed, legacy]() {
        if (reply != m_suggestReply) {
          reply->deleteLater();
          return;
        }

        m_suggestReply.clear();

        const QByteArray data =
            reply->readAll();

        // Подсказки необязательны: при ошибке просто не показываем их.
        if (reply->error() !=
            QNetworkReply::NoError) {
          reply->deleteLater();
          emit searchSuggestionsReceived({}, {});
          return;
        }

        QJsonParseError parseError;

        const QJsonDocument document =
            QJsonDocument::fromJson(
                data,
                &parseError);

        if (parseError.error !=
                QJsonParseError::NoError ||
            !document.isObject()) {
          reply->deleteLater();
          emit searchSuggestionsReceived({}, {});
          return;
        }

        const QJsonObject object =
            document.object();

        QString best;
        QStringList suggestions;

        auto appendUnique = [&suggestions, &trimmed](const QString &text) {
          const QString value = text.trimmed();

          if (value.isEmpty()) return;

          for (const QString &existing : suggestions) {
            if (existing.compare(value, Qt::CaseInsensitive) == 0) {
              return;
            }
          }

          if (value.compare(trimmed, Qt::CaseInsensitive) == 0) {
            return;
          }

          suggestions.append(value);
        };

        if (legacy) {
          best = object.value("best")
                     .toObject()
                     .value("text")
                     .toString()
                     .trimmed();

          appendUnique(best);

          const QJsonArray array =
              object.value("suggestions").toArray();

          for (const QJsonValue &value : array) {
            const QString text = value.isString()
                ? value.toString()
                : value.toObject().value("text").toString();

            appendUnique(text);
          }
        } else {
          // q2v: items[].query — так же, как в официальном клиенте.
          const QJsonArray items =
              object.value("items").toArray();

          for (const QJsonValue &value : items) {
            const QString text = value.isObject()
                ? value.toObject().value("query").toString()
                : value.toString();

            appendUnique(text);
          }

          // Пустой ответ — переключаемся на старый /search/suggest.
          if (items.isEmpty()) {
            m_suggestLegacyFallback = true;
            reply->deleteLater();
            searchSuggest(trimmed);
            return;
          }
        }

        while (suggestions.size() > 10) {
          suggestions.removeLast();
        }

        if (!best.isEmpty()) {
          bool present = false;

          for (const QString &existing : suggestions) {
            if (existing.compare(best, Qt::CaseInsensitive) == 0) {
              present = true;
              break;
            }
          }

          if (!present) {
            best.clear();
          }
        }

        emit searchSuggestionsReceived(
            suggestions,
            best);

        reply->deleteLater();
      });
}

void YandexClient::getTracks(
    const QStringList &trackIds) {
  if (m_tracksReply) {
    QNetworkReply *previous = m_tracksReply;
    m_tracksReply.clear();
    previous->abort();
    previous->deleteLater();
  }

  QStringList normalizedIds;

  for (const QString &trackId : trackIds) {
    const QString id =
        trackId.trimmed();

    if (id.isEmpty())
      continue;

    if (!normalizedIds.contains(id))
      normalizedIds.append(id);
  }

  if (normalizedIds.isEmpty()) {
    emit tracksReceived({});
    return;
  }

  QUrlQuery body;

  body.addQueryItem(
      "track-ids",
      normalizedIds.join(","));

  body.addQueryItem(
      "with-positions",
      "false");

  QNetworkReply *reply =
      postForm("/tracks", body);

  m_tracksReply = reply;

  connect(
      reply,
      &QNetworkReply::finished,
      this,
      [this, reply]() {
        if (reply != m_tracksReply) {
          reply->deleteLater();
          return;
        }

        m_tracksReply.clear();

        const QByteArray data =
            reply->readAll();

        if (reply->error() !=
            QNetworkReply::NoError) {
          emit requestError(
              Network::describeReplyError(reply));

          reply->deleteLater();
          return;
        }

        QJsonParseError parseError;

        const QJsonDocument document =
            QJsonDocument::fromJson(
                data,
                &parseError);

        if (parseError.error !=
                QJsonParseError::NoError ||
            !document.isObject()) {
          emit requestError(
              QCoreApplication::translate("YaMusic", "Некорректный ответ списка треков"));

          reply->deleteLater();
          return;
        }

        const QJsonObject result =
            unwrapResult(document);

        const QJsonArray results =
            result.value("result").toArray();

        const QList<Track> tracks =
            parseTrackArray(results);

        emit tracksReceived(tracks);

        reply->deleteLater();
      });
}

void YandexClient::reportPlays(const PlayReport &report) {
  const QString trackId = report.trackId.trimmed();
  const QString uid = report.uid.trimmed();

  if (trackId.isEmpty() || uid.isEmpty()) {
    return;
  }

  // Время в формате официального клиента: милисекунды и Z.
  const QString now =
      QDateTime::currentDateTimeUtc().toString(
          QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'"));
  const QString startTimestamp =
      report.startTimestamp.isEmpty() ? now : report.startTimestamp;
  const QString addTime =
      report.addTracksToPlayerTime.isEmpty()
          ? QStringLiteral("%1-%2")
                .arg(QRandomGenerator::global()->bounded(100000000),
                     10, 10, QLatin1Char('0'))
                .arg(QDateTime::currentSecsSinceEpoch())
          : report.addTracksToPlayerTime;

  QJsonObject play;
  play.insert(QStringLiteral("playId"),
              QUuid::createUuid().toString(QUuid::WithoutBraces));
  play.insert(QStringLiteral("from"), report.from);
  play.insert(QStringLiteral("totalPlayedSeconds"), report.totalPlayedSeconds);
  play.insert(QStringLiteral("endPositionSeconds"), report.endPositionSeconds);
  play.insert(QStringLiteral("trackLengthSeconds"), report.trackLengthSeconds);
  play.insert(QStringLiteral("timestamp"), now);
  play.insert(QStringLiteral("startTimestamp"), startTimestamp);
  play.insert(QStringLiteral("context"), report.context);
  play.insert(QStringLiteral("addTracksToPlayerTime"), addTime);
  play.insert(QStringLiteral("fromCache"), false);
  play.insert(QStringLiteral("isRestored"), false);
  play.insert(QStringLiteral("audioAuto"), QStringLiteral("none"));
  play.insert(QStringLiteral("audioOutputName"),
              report.audioOutputName.isEmpty()
                  ? QStringLiteral("Speaker")
                  : report.audioOutputName);
  play.insert(QStringLiteral("audioOutputType"),
              report.audioOutputType.isEmpty()
                  ? QStringLiteral("Speaker")
                  : report.audioOutputType);
  play.insert(QStringLiteral("trackId"), trackId);
  play.insert(QStringLiteral("seek"), report.seek);
  play.insert(QStringLiteral("pause"), false);
  play.insert(QStringLiteral("maxPlayerStage"), QStringLiteral("play"));
  play.insert(QStringLiteral("isRepeated"), report.repeated);
  play.insert(QStringLiteral("changeReason"), report.changeReason);
  play.insert(QStringLiteral("isLivePlayableIndex"),
              report.context == QLatin1String("radio"));

  if (!report.contextItem.trimmed().isEmpty()) {
    play.insert(QStringLiteral("contextItem"), report.contextItem.trimmed());
  }

  if (!report.albumId.trimmed().isEmpty()) {
    play.insert(QStringLiteral("albumId"), report.albumId.trimmed());
  }

  if (!report.playlistId.trimmed().isEmpty()) {
    play.insert(QStringLiteral("playlistId"), report.playlistId.trimmed());
  }

  if (report.context == QLatin1String("radio")) {
    if (!report.radioSessionId.trimmed().isEmpty()) {
      play.insert(QStringLiteral("radioSessionId"), report.radioSessionId.trimmed());
    }
    if (!report.batchId.trimmed().isEmpty()) {
      play.insert(QStringLiteral("batchId"), report.batchId.trimmed());
    }
    play.insert(QStringLiteral("isFromAutoflow"), false);
    play.insert(QStringLiteral("isFromPumpkin"), false);
  }

  const QJsonObject body{
      {QStringLiteral("plays"), QJsonArray{play}}};

  QNetworkRequest request = createRequest(
      QStringLiteral("/plays?clientNow=%1")
          .arg(QString::fromLatin1(QUrl::toPercentEncoding(now))));
  request.setRawHeader("X-Yandex-Music-Multi-Auth-User-Id", uid.toUtf8());

  QNetworkReply *reply = rawPost(
      request,
      QJsonDocument(body).toJson(QJsonDocument::Compact));

  if (reply == nullptr) {
    emit playbackReported(false);
    return;
  }

  connect(
      reply,
      &QNetworkReply::finished,
      this,
      [this, reply]() {
        reply->deleteLater();

        emit playbackReported(
            reply->error() ==
            QNetworkReply::NoError);
      });
}