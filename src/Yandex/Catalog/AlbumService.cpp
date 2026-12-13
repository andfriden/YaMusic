#include "AlbumService.h"

#include "../../Network/ApiError.h"
#include <QCoreApplication>
#include "../Auth/YandexAuth.h"
#include "../Parsers.h"
#include "../YandexClient.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>

AlbumService::AlbumService(YandexAuth *auth, QObject *parent)
    : YandexServiceBase(auth, parent) {
  // Активная инвалидация L1-кэша: истёкшие альбомы чистим в фоне, чтобы
  // память не копила данные, которые уже не отдаются из-за TTL.
  m_cacheTimer.setInterval(kAlbumCacheTtlMs);
  m_cacheTimer.setSingleShot(false);
  connect(&m_cacheTimer, &QTimer::timeout, this,
          [this]() { m_cache.removeExpired(); });
  m_cacheTimer.start();
}

void AlbumService::loadAlbum(const QString &id) {
  if (!ensureAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString albumId = id.trimmed();

  if (albumId.isEmpty()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "ID альбома не указан"));
    return;
  }

  // L1-кэш: отдаём сразу, если данные ещё свежие.
  AlbumDetails cached;
  if (m_cache.get(albumId, cached)) {
    emit albumReceived(cached);
    return;
  }

  const auto path = QStringLiteral("/albums/%1/with-tracks").arg(albumId);
  QNetworkReply *reply = m_yandexClient->get(path);

  connect(reply, &QNetworkReply::finished, this, [this, reply, albumId]() {
    QString error;
    // API может вернуть {"result": {...}} или сам объект напрямую.
    const QJsonObject albumObject = readResultObject(reply, QStringLiteral("альбома"), &error);

    if (!error.isEmpty()) {
      reply->deleteLater();
      emit errorOccurred(error);
      return;
    }

    if (albumObject.isEmpty()) {
      reply->deleteLater();
      emit errorOccurred(QCoreApplication::translate("YaMusic", "Ответ альбома пуст"));
      return;
    }

    AlbumDetails albumDetails;

    const qint64 parsedAlbumId = albumObject.value("id").toInteger();
    if (parsedAlbumId > 0) {
      albumDetails.album.id = QString::number(parsedAlbumId);
    } else {
      albumDetails.album.id = albumId;
    }

    albumDetails.album.title = albumObject.value("title").toString();
    albumDetails.album.coverUri = parseCoverUri(albumObject);
    albumDetails.album.year = albumObject.value("year").toInt();
    albumDetails.description = albumObject.value("description").toString();
    albumDetails.trackCount = albumObject.value("trackCount").toInt();
    albumDetails.type = albumObject.value("type").toString().trimmed();

    // У книг и части подкастов звука в Music API нет: он отдаётся во внешнем
    // сервисе, а API кладёт кнопку-переход в actionButton.
    const QJsonObject actionButton = albumObject.value("actionButton").toObject();
    albumDetails.actionButtonText = actionButton.value("text").toString().trimmed();
    albumDetails.actionButtonUrl = actionButton.value("url").toString().trimmed();

    // volumes: [[track, track, ...]]
    const QJsonArray volumes = albumObject.value("volumes").toArray();
    for (const QJsonValue &volumeValue : volumes) {
      if (!volumeValue.isArray()) continue;
      const QList<Track> volumeTracks = parseTrackArray(volumeValue.toArray());
      albumDetails.tracks.append(volumeTracks);
    }

    // TODO(#142): проверить, почему volumes иногда пустой массив — fallback на tracks
    if (albumDetails.tracks.isEmpty()) {
      const QList<Track> tracks = parseTrackArray(albumObject.value("tracks").toArray());
      albumDetails.tracks = tracks;
    }

    if (albumDetails.trackCount <= 0)
      albumDetails.trackCount = albumDetails.tracks.size();

    m_cache.put(albumId, albumDetails);
    emit albumReceived(albumDetails);
    reply->deleteLater();
  });
}