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
