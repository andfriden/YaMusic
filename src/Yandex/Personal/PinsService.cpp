#include "PinsService.h"
#include <QCoreApplication>

#include "../Auth/YandexAuth.h"
#include "../YandexClient.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QUrlQuery>

namespace {

QString coverOf(const QJsonObject &object) {
  const QString cover = object.value(QStringLiteral("cover")).toObject()
                            .value(QStringLiteral("uri")).toString();
  if (!cover.isEmpty()) return cover;
  return object.value(QStringLiteral("backgroundImageUrl")).toString();
}

} // namespace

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
    const bool ok = reply->error() == QNetworkReply::NoError;
    reply->deleteLater();

    if (!ok) {
      emit errorOccurred(reply->errorString());
      return;
    }

    const QJsonDocument document = QJsonDocument::fromJson(data);
    QJsonArray pins = document.object().value(QStringLiteral("pins")).toArray();
    if (pins.isEmpty()) {
      pins = document.object().value(QStringLiteral("result")).toObject()
                 .value(QStringLiteral("pins")).toArray();
    }

    QList<PinItem> result;

    for (const QJsonValue &value : pins) {
      if (!value.isObject()) continue;
      const QJsonObject pin = value.toObject();
      const QString type = pin.value(QStringLiteral("type")).toString();
      const QJsonObject item = pin.value(QStringLiteral("data")).toObject();
      if (item.isEmpty()) continue;

      PinItem entry;
      entry.coverUri = coverOf(item);

      if (type == QLatin1String("album_item")) {
        const QString id = item.value(QStringLiteral("id")).toString();
        if (id.isEmpty()) continue;
        entry.title = item.value(QStringLiteral("title")).toString();
        entry.subtitle = QCoreApplication::translate("YaMusic", "Альбом");
        entry.target = QStringLiteral("album:%1").arg(id);
      } else if (type == QLatin1String("artist_item")) {
        const QString id = item.value(QStringLiteral("id")).toString();
        if (id.isEmpty()) continue;
        entry.title = item.value(QStringLiteral("name")).toString();
        entry.subtitle = QCoreApplication::translate("YaMusic", "Артист");
        entry.target = QStringLiteral("artist:%1").arg(id);
        entry.round = true;
      } else if (type == QLatin1String("playlist_item")) {
        const QString uid = QString::number(item.value(QStringLiteral("uid")).toInteger());
        const int kind = item.value(QStringLiteral("kind")).toInt();
        if (uid.isEmpty() || kind <= 0) continue;
        entry.title = item.value(QStringLiteral("title")).toString();
        entry.subtitle = QCoreApplication::translate("YaMusic", "Плейлист");
        entry.target = QStringLiteral("playlist:%1:%2").arg(uid).arg(kind);
      } else if (type == QLatin1String("wave_item")) {
        const QString station = item.value(QStringLiteral("stationId")).toString();
        if (station.isEmpty()) continue;
        entry.title = item.value(QStringLiteral("title")).toString();
        entry.subtitle = item.value(QStringLiteral("header")).toString();
        entry.target = QStringLiteral("station:%1").arg(station);
        entry.round = true;
      } else {
        continue;
      }

      if (entry.title.isEmpty()) continue;
      result.append(entry);
    }

    emit pinsReceived(result);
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
    const bool ok = reply->error() == QNetworkReply::NoError;
    reply->deleteLater();

    if (!ok) {
      QString message = reply->errorString();
      if (!response.isEmpty()) message += " | " + QString::fromUtf8(response);
      emit errorOccurred(message);
      return;
    }

    emit pinChanged(trimmed, pinned);
  });
}
