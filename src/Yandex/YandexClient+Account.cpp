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
