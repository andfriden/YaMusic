#include "PinsService.h"
#include "PinsParser.h"
#include "../../Network/ApiError.h"
#include <QCoreApplication>

#include "../Auth/YandexAuth.h"
#include "../YandexClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrlQuery>

PinsService::PinsService(YandexAuth *auth, QObject *parent)
    : YandexServiceBase(auth, parent) {}

void PinsService::load() {
  if (!ensureAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  QNetworkReply *reply = m_yandexClient->get(QStringLiteral("/pins"));

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const QByteArray data = reply->readAll();
    const QString error = Network::describeReplyError(reply);
    const bool ok = reply->error() == QNetworkReply::NoError;
    reply->deleteLater();

    if (!ok) {
      emit errorOccurred(error);
      return;
    }

    const QJsonDocument document = QJsonDocument::fromJson(data);
    emit pinsReceived(parsePins(document.object()));
  });
}

void PinsService::setPinned(const QString &target, bool pinned) {
  if (!ensureAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString trimmed = target.trimmed();
  if (trimmed.isEmpty()) return;

  QString path;
  QUrlQuery query;
  QJsonObject body;

  if (trimmed.startsWith(QLatin1String("station:"))) {
    const QString seed = trimmed.mid(QStringLiteral("station:").size());
    if (seed.isEmpty()) return;
    path = QStringLiteral("/pin/wave");
    query.addQueryItem(QStringLiteral("seeds"), seed);
    body.insert(QStringLiteral("seeds"), QJsonArray{seed});
  } else {
    const QStringList parts = trimmed.split(QLatin1Char(':'));
    if (parts.size() == 2 && parts.first() == QLatin1String("album")) {
      path = QStringLiteral("/pin/album");
      query.addQueryItem(QStringLiteral("id"), parts.at(1));
      body.insert(QStringLiteral("id"), parts.at(1));
    } else if (parts.size() == 2 && parts.first() == QLatin1String("artist")) {
      path = QStringLiteral("/pin/artist");
      query.addQueryItem(QStringLiteral("id"), parts.at(1));
      body.insert(QStringLiteral("id"), parts.at(1));
    } else if (parts.size() == 3 && parts.first() == QLatin1String("playlist")) {
      path = QStringLiteral("/pin/playlist");
      query.addQueryItem(QStringLiteral("uid"), parts.at(1));
      query.addQueryItem(QStringLiteral("kind"), parts.at(2));
      body.insert(QStringLiteral("uid"), parts.at(1));
      body.insert(QStringLiteral("kind"), parts.at(2).toInt());
    } else {
      emit errorOccurred(QCoreApplication::translate("YaMusic", "Неизвестный объект для закрепления"));
      return;
    }
  }

  const QString fullPath = path + QLatin1Char('?') + query.toString(QUrl::FullyEncoded);
  QNetworkReply *reply = m_yandexClient->sendJsonRequest(
      pinned ? QByteArrayLiteral("PUT") : QByteArrayLiteral("DELETE"), fullPath, body);

  if (reply == nullptr) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Не удалось изменить закреплённое"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply, trimmed, pinned]() {
    const QByteArray response = reply->readAll();
    const QString error = Network::describeReplyError(reply);
    const bool ok = reply->error() == QNetworkReply::NoError;
    reply->deleteLater();

    if (!ok) {
      QString message = error;
      if (!response.isEmpty()) message += " | " + QString::fromUtf8(response);
      emit errorOccurred(message);
      return;
    }

    emit pinChanged(trimmed, pinned);
  });
}
