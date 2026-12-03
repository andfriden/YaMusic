#include "LyricsService.h"

#include "../../Network/NetworkTimeouts.h"
#include "../Auth/YandexAuth.h"
#include "../Parsers.h"
#include "../YandexClient.h"
#include "GeniusLyrics.h"
#include "LyricsParser.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStringList>
#include <QUrlQuery>

#include <functional>

namespace {
// Подпись запроса текста — тот же секрет, что у официальных клиентов.
constexpr auto LyricsSecret = "kzqU4XhfCaY6B6JTHODeq5";

// Genius закрыт Cloudflare: без браузерных заголовков приходит
// 403 challenge вместо JSON и страницы.
constexpr auto GeniusUserAgent =
    "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 "
    "(KHTML, like Gecko) Chrome/131.0.0.0 Safari/537.36";

void setGeniusHeaders(QNetworkRequest &request, const QByteArray &accept,
                      const QByteArray &fetchDest, const QByteArray &fetchMode,
                      const QByteArray &fetchSite) {
  request.setRawHeader("User-Agent", GeniusUserAgent);
  request.setRawHeader("Accept", accept);
  request.setRawHeader("Accept-Language", "ru-RU,ru;q=0.9,en;q=0.8");
  request.setRawHeader("Sec-Fetch-Dest", fetchDest);
  request.setRawHeader("Sec-Fetch-Mode", fetchMode);
  request.setRawHeader("Sec-Fetch-Site", fetchSite);
  request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
}
} // namespace

LyricsService::LyricsService(YandexAuth *auth, QObject *parent)
    : YandexServiceBase(auth, parent),
      m_publicNetwork(new QNetworkAccessManager(this)) {}

// Парсит LRC: [mm:ss.xx] строка, попутно сохраняя
// полный текст без таймингов в fullText.
QString LyricsService::lyricsSign(qint64 ts, const QString &trackId, const QString &format) {
  // Подпись для /tracks/{id}/lyrics — как в клиентах Яндекса.
  const QByteArray message =
      QByteArray::number(ts) + trackId.toUtf8() + format.toUtf8() +
      QByteArray(LyricsSecret);
  QMessageAuthenticationCode hmac(QCryptographicHash::Sha256, QByteArray(LyricsSecret));
  hmac.addData(message);
  return hmac.result().toBase64(QByteArray::OmitTrailingEquals);
}

void LyricsService::requestYandexLrc(
    const QString &trackId,
    const std::function<void(const QString &lrcText)> &onOk,
    const std::function<void()> &onFail) {
  if (!ensureAuthenticated()) {
    if (onFail) onFail();
    return;
  }
  const QString id = trackId.trimmed();
  if (id.isEmpty()) {
    if (onFail) onFail();
    return;
  }

  const QString format = QStringLiteral("LRC");
  const qint64 ts = QDateTime::currentSecsSinceEpoch();
  const QString sign = lyricsSign(ts, id, format);

  QUrlQuery query;
  query.addQueryItem("format", format);
  query.addQueryItem("timeStamp", QString::number(ts));
  query.addQueryItem("sign", sign);

  const QString path = QStringLiteral("/tracks/%1/lyrics?%2")
                           .arg(id, query.toString(QUrl::FullyEncoded));
  QNetworkReply *reply = m_yandexClient->get(path);
  if (reply == nullptr) {
    if (onFail) onFail();
    return;
  }

  connect(reply, &QNetworkReply::finished, this,
          [this, reply, id, onOk, onFail]() {
            const QByteArray data = reply->readAll();
            const bool ok = (reply->error() == QNetworkReply::NoError);
            reply->deleteLater();
            if (!ok || data.isEmpty()) {
              if (onFail) onFail();
              return;
            }
            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
            if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
              if (onFail) onFail();
              return;
            }
            const QJsonObject result = unwrapResult(doc);
            const QString lrc = result.value("lyrics").toString().trimmed();
            const QString full = result.value("fullLyrics").toString().trimmed();
            const QString text = !lrc.isEmpty() ? lrc : full;
            if (text.isEmpty()) {
              if (onFail) onFail();
              return;
            }
            if (onOk) onOk(text);
          });
}

namespace {

// Нормализация для сопоставления: нижний регистр, только буквы/цифры,
// содержимое скобок отбрасывается (как в LRCLIB-клиентах).
QString lrcLibNorm(const QString &value) {
  QString out;
  out.reserve(value.size());

  int skip = 0;

  for (const QChar ch : value) {
    if (ch == QLatin1Char('(') || ch == QLatin1Char('[')) {
      ++skip;
    } else if (ch == QLatin1Char(')') || ch == QLatin1Char(']')) {
      if (skip > 0) --skip;
    } else if (skip > 0) {
      continue;
    } else if (ch.isLetterOrNumber()) {
      out.append(ch.toLower());
    }
  }

  if (out.isEmpty()) {
    return value.trimmed().toLower();
  }

  return out;
}

// Скоринг кандидата LRCLIB: название, исполнитель, длительность, наличие
// таймингов. Значения title/artist ожидаются уже нормализованными.
int lrcLibScore(const QString &wantTitle, const QString &wantArtist,
                int wantDurationSec, const QString &gotTitle,
                const QString &gotArtist, double gotDuration, bool synced) {
  int points = 0;

  if (!wantTitle.isEmpty() && !gotTitle.isEmpty()) {
    if (gotTitle == wantTitle) {
      points += 4;
    } else if (gotTitle.contains(wantTitle) || wantTitle.contains(gotTitle)) {
      points += 2;
    } else {
      points -= 3;
    }
  }

  if (!wantArtist.isEmpty() && !gotArtist.isEmpty()) {
    if (gotArtist == wantArtist) {
      points += 3;
    } else if (gotArtist.contains(wantArtist) || wantArtist.contains(gotArtist)) {
      points += 2;
    } else {
      points -= 2;
    }
  }

  if (wantDurationSec > 0 && gotDuration > 0.0) {
    const double diff =
        qAbs(static_cast<double>(wantDurationSec) - gotDuration);

    if (diff <= 3.0) {
      points += 3;
    } else if (diff <= 8.0) {
      points += 1;
    } else if (diff > 25.0) {
      points -= 3;
    }
  }

  if (synced) {
    points += 1;
  }

  return points;
}

} // namespace

void LyricsService::requestLrcLib(
    const QString &title, const QString &artist, int durationSec,
    const std::function<void(const QString &lrcText)> &onOk,
    const std::function<void()> &onFail) {
  QUrl url(QStringLiteral("https://lrclib.net/api/get"));
  QUrlQuery query;
  if (!artist.isEmpty()) query.addQueryItem("artist_name", artist);
  if (!title.isEmpty()) query.addQueryItem("track_name", title);
  if (durationSec > 0) query.addQueryItem("duration", QString::number(durationSec));
  url.setQuery(query);

  QNetworkRequest request(url);
  request.setTransferTimeout(Network::kApiTransferTimeoutMs);
  request.setRawHeader("Lrclib-Client", "YaMusic/1.0 (Qt)");
  request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
  QNetworkReply *reply = m_publicNetwork->get(request);

  connect(reply, &QNetworkReply::finished, this,
          [this, reply, title, artist, durationSec, onOk, onFail]() {
            const QByteArray data = reply->readAll();
            const bool ok = (reply->error() == QNetworkReply::NoError);
            reply->deleteLater();

            // Точного совпадения нет — пробуем поиск со скорингом.
            const auto fallback = [this, title, artist, durationSec, onOk, onFail]() {
              requestLrcLibSearch(title, artist, durationSec, onOk, onFail);
            };

            if (!ok || data.isEmpty()) {
              fallback();
              return;
            }
            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
            if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
              fallback();
              return;
            }
            const QJsonObject obj = doc.object();
            const QString synced = obj.value("syncedLyrics").toString().trimmed();
            const QString plain = obj.value("plainLyrics").toString().trimmed();
            const QString text = !synced.isEmpty() ? synced : plain;
            if (text.isEmpty()) {
              fallback();
              return;
            }
            if (onOk) onOk(text);
          });
}

void LyricsService::requestLrcLibSearch(
    const QString &title, const QString &artist, int durationSec,
    const std::function<void(const QString &lrcText)> &onOk,
    const std::function<void()> &onFail) {
  QUrl url(QStringLiteral("https://lrclib.net/api/search"));
  QUrlQuery query;
  if (!title.isEmpty()) query.addQueryItem("track_name", title);
  if (!artist.isEmpty()) query.addQueryItem("artist_name", artist);
  url.setQuery(query);

  QNetworkRequest request(url);
  request.setTransferTimeout(Network::kApiTransferTimeoutMs);
  request.setRawHeader("Lrclib-Client", "YaMusic/1.0 (Qt)");
  request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
  QNetworkReply *reply = m_publicNetwork->get(request);

  connect(reply, &QNetworkReply::finished, this,
          [this, reply, title, artist, durationSec, onOk, onFail]() {
            const QByteArray data = reply->readAll();
            const bool ok = (reply->error() == QNetworkReply::NoError);
            reply->deleteLater();
            if (!ok || data.isEmpty()) {
              if (onFail) onFail();
              return;
            }

            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
            if (parseError.error != QJsonParseError::NoError || !doc.isArray()) {
              if (onFail) onFail();
              return;
            }

            const QString wantTitle = lrcLibNorm(title);
            const QString wantArtist = lrcLibNorm(artist);

            int bestScore = 0;
            QString bestText;

            for (const QJsonValue &value : doc.array()) {
              if (!value.isObject())
                continue;

              const QJsonObject item = value.toObject();

              const QString synced =
                  item.value("syncedLyrics").toString().trimmed();
              const QString plain =
                  item.value("plainLyrics").toString().trimmed();
              const QString text = !synced.isEmpty() ? synced : plain;
              if (text.isEmpty())
                continue;

              const int score = lrcLibScore(
                  wantTitle, wantArtist, durationSec,
                  lrcLibNorm(item.value("trackName").toString()),
                  lrcLibNorm(item.value("artistName").toString()),
                  item.value("duration").toDouble(0.0), !synced.isEmpty());

              if (score < 3 || score <= bestScore)
                continue;

              bestScore = score;
              bestText = text;
            }

            if (bestText.isEmpty()) {
              if (onFail) onFail();
              return;
            }

            if (onOk) onOk(bestText);
          });
}

void LyricsService::requestGenius(
    const QString &title, const QString &artist,
    const std::function<void(const QString &plainText)> &onOk,
    const std::function<void()> &onFail) {
  if (title.trimmed().isEmpty()) {
    if (onFail) onFail();
    return;
  }

  QUrl url(QStringLiteral("https://genius.com/api/search/multi"));
  QUrlQuery query;
  query.addQueryItem("per_page", "5");
  query.addQueryItem("q", (title + ' ' + artist).trimmed());
  url.setQuery(query);

  QNetworkRequest request(url);
  request.setTransferTimeout(Network::kApiTransferTimeoutMs);
  setGeniusHeaders(request, "application/json, text/plain, */*", "empty", "cors",
                   "same-origin");
  request.setRawHeader("x-requested-with", "XMLHttpRequest");
  request.setRawHeader("Referer", "https://genius.com/");
  QNetworkReply *reply = m_publicNetwork->get(request);

  connect(reply, &QNetworkReply::finished, this,
          [this, reply, title, artist, onOk, onFail]() {
            const QByteArray data = reply->readAll();
            const bool ok = (reply->error() == QNetworkReply::NoError);
            reply->deleteLater();
            if (!ok || data.isEmpty()) {
              if (onFail) onFail();
              return;
            }

            QJsonParseError parseError;
            const QJsonDocument doc = QJsonDocument::fromJson(data, &parseError);
            if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
              if (onFail) onFail();
              return;
            }

            const QString wantTitle = lrcLibNorm(title);
            const QString wantArtist = lrcLibNorm(artist);

            int bestScore = 0;
            QString bestUrl;

            for (const QJsonValue &sectionValue :
                 doc.object().value("response").toObject().value("sections").toArray()) {
              const QJsonObject section = sectionValue.toObject();
              if (section.value("type").toString() != QLatin1String("song"))
                continue;

              for (const QJsonValue &hitValue : section.value("hits").toArray()) {
                const QJsonObject result =
                    hitValue.toObject().value("result").toObject();
                const QString songUrl = result.value("url").toString();
                if (songUrl.isEmpty())
                  continue;

                const QString hitTitle =
                    lrcLibNorm(result.value("title").toString());
                const QString hitArtist = lrcLibNorm(
                    result.value("primary_artist").toObject().value("name").toString());

                int score = 0;
                if (!wantTitle.isEmpty() && hitTitle == wantTitle) {
                  score += 3;
                } else if (!wantTitle.isEmpty() &&
                           (hitTitle.contains(wantTitle) || wantTitle.contains(hitTitle))) {
                  score += 1;
                }
                if (!wantArtist.isEmpty() &&
                    (hitArtist == wantArtist || hitArtist.contains(wantArtist) ||
                     wantArtist.contains(hitArtist))) {
                  score += 2;
                }

                if (score > bestScore) {
                  bestScore = score;
                  bestUrl = songUrl;
                }
              }
            }

            if (bestScore < 2 || bestUrl.isEmpty()) {
              if (onFail) onFail();
              return;
            }

            requestGeniusPage(bestUrl, onOk, onFail);
          });
}

void LyricsService::requestGeniusPage(
    const QString &pageUrl,
    const std::function<void(const QString &plainText)> &onOk,
    const std::function<void()> &onFail) {
  QNetworkRequest request((QUrl(pageUrl)));
  request.setTransferTimeout(Network::kApiTransferTimeoutMs);
  setGeniusHeaders(request, "text/html,application/xhtml+xml,application/xml;q=0.9,*/*;q=0.8",
                   "document", "navigate", "none");
  request.setRawHeader("Upgrade-Insecure-Requests", "1");
  QNetworkReply *reply = m_publicNetwork->get(request);

  connect(reply, &QNetworkReply::finished, this, [reply, onOk, onFail]() {
    const QByteArray data = reply->readAll();
    const bool ok = (reply->error() == QNetworkReply::NoError);
    reply->deleteLater();
    if (!ok || data.isEmpty()) {
      if (onFail) onFail();
      return;
    }

    const QString text = geniusLyricsFromHtml(QString::fromUtf8(data));
    if (text.isEmpty()) {
      if (onFail) onFail();
      return;
    }
    if (onOk) onOk(text);
  });
}

void LyricsService::emitSupplement(const TrackSupplementary &supplement) {
  emit supplementReceived(supplement);
}

void LyricsService::loadSyncLyrics(const QString &trackId, const QString &title,
                                  const QString &artist, qint64 durationMs) {
  const QString id = trackId.trimmed();
  if (id.isEmpty()) {
    emit errorOccurred("Track ID is empty");
    return;
  }

  const int durationSec =
      durationMs > 0 ? static_cast<int>((durationMs + 500) / 1000) : 0;

  auto makeSupplement = [this, id](const QString &lrcText) {
    TrackSupplementary supplement = Lyrics::parseLrc(lrcText);
    supplement.trackId = id;
    if (supplement.fullText.isEmpty()) {
      supplement.fullText = lrcText.trimmed();
    }
    emitSupplement(supplement);
  };

  requestYandexLrc(
      id,
      makeSupplement,
      [this, id, title, artist, durationSec, makeSupplement]() {
        // Яндекса нет — пробуем публичную базу LRCLIB.
        requestLrcLib(title, artist, durationSec, makeSupplement, [this, id, title, artist,
                                                                  makeSupplement]() {
          // Последний источник — Genius, только plain text без таймингов.
          requestGenius(title, artist, makeSupplement, [this, id]() {
            emit errorOccurred(QCoreApplication::translate("YaMusic", "Текст для трека не найден"));
          });
        });
      });
}

