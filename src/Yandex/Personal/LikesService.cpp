#include "LikesService.h"

#include "../../Network/ApiError.h"
#include <QCoreApplication>
#include "../Auth/YandexAuth.h"
#include "../YandexClient.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QNetworkReply>
#include <QSet>
#include <QUrlQuery>
#include <memory>

namespace {

// Список id из ответов /likes/tracks и /dislikes/tracks: элементом может
// быть как объект трека, так и голый id.
QStringList collectTrackIds(const QJsonArray &tracks) {
  QStringList trackIds;
  QSet<QString> uniqueIds;

  for (const QJsonValue &value : tracks) {
    QString trackId;

    if (value.isObject()) {
      const QJsonObject obj = value.toObject();
      const QJsonValue idValue = obj.value(QStringLiteral("id"));

      if (idValue.isString()) {
        trackId = idValue.toString();
      } else if (idValue.isDouble()) {
        trackId = QString::number(static_cast<qint64>(idValue.toDouble()));
      }
    } else if (value.isString()) {
      trackId = value.toString();
    } else if (value.isDouble()) {
      trackId = QString::number(static_cast<qint64>(value.toDouble()));
    }

    trackId = trackId.trimmed();
    if (trackId.isEmpty()) continue;
    if (uniqueIds.contains(trackId)) continue;
    uniqueIds.insert(trackId);
    trackIds.append(trackId);
  }

  return trackIds;
}

} // namespace

LikesService::LikesService(YandexAuth *auth, QObject *parent) : YandexServiceBase(auth, parent) {}

void LikesService::loadLikedTracks(const QString &uid) {
  if (!ensureAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  if (uid.trimmed().isEmpty()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "UID пользователя не указан"));
    return;
  }

  if (m_loadingTracks) return;
  if (!m_yandexClient->hasToken()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  m_loadingTracks = true;
  emit loadingChanged(true);
  const QString path = QStringLiteral("/users/%1/likes/tracks").arg(uid.trimmed());
  QNetworkReply *reply = m_yandexClient->get(path);

  if (reply == nullptr) {
    m_loadingTracks = false;
    emit loadingChanged(false);
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const QByteArray data = reply->readAll();

    if (reply->error() != QNetworkReply::NoError) {
      const QString error = Network::describeReplyError(reply);
      reply->deleteLater();
      m_loadingTracks = false;
      emit loadingChanged(false);
      emit errorOccurred(error);
      return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

    if (parseError.error != QJsonParseError::NoError) {
      reply->deleteLater();
      m_loadingTracks = false;
      emit loadingChanged(false);
      emit errorOccurred(QCoreApplication::translate("YaMusic", "Не удалось разобрать список понравившихся треков"));
      return;
    }

    if (!document.isObject()) {
      reply->deleteLater();
      m_loadingTracks = false;
      emit loadingChanged(false);
      emit errorOccurred(QCoreApplication::translate("YaMusic", "Некорректный ответ списка понравившихся треков"));
      return;
    }

    const QJsonObject root = document.object();
    const QJsonObject result = root.value(QStringLiteral("result")).toObject();
    const QJsonObject library = result.value(QStringLiteral("library")).toObject();
    const QStringList trackIds =
        collectTrackIds(library.value(QStringLiteral("tracks")).toArray());

    // Заменяем кэш понравившихся треков только после успешного
    // разбора ответа сервера.
    m_likedTrackIds.clear();
    for (const QString &trackId : trackIds)
      m_likedTrackIds.insert(trackId);
    reply->deleteLater();

    if (trackIds.isEmpty()) {
      m_loadingTracks = false;
      emit loadingChanged(false);
      emit tracksReceived({});
      return;
    }

    loadTracksByIds(trackIds);
  });
}

void LikesService::loadLikedAlbums(const QString &uid) {
  if (!ensureAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString userId = uid.trimmed();

  if (userId.isEmpty()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "UID пользователя не указан"));
    return;
  }

  m_loadingAlbums = true;
  emit loadingChanged(true);
  const QString path = QStringLiteral("/users/%1/likes/albums").arg(userId);
  QNetworkReply *reply = m_yandexClient->get(path);

  if (reply == nullptr) {
    m_loadingAlbums = false;
    emit loadingChanged(false);
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const QByteArray data = reply->readAll();
    m_loadingAlbums = false;
    emit loadingChanged(false);

    if (reply->error() != QNetworkReply::NoError) {
      const QString error = Network::describeReplyError(reply);
      reply->deleteLater();
      emit errorOccurred(error);
      return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
      reply->deleteLater();
      emit errorOccurred(QCoreApplication::translate("YaMusic", "Некорректный ответ альбомов"));
      return;
    }

    QList<Album> albums;
    const QJsonObject root = document.object();
    const QJsonObject result = root.value("result").toObject();
    const QJsonObject library = result.value("library").toObject();
    const QJsonArray albumData = library.value("albums").toArray();
    m_likedAlbumIds.clear();
    albums.reserve(albumData.size());

    for (const QJsonValue &value : albumData) {
      if (!value.isObject()) continue;
      const QJsonObject obj = value.toObject();
      Album album;
      const QJsonValue idValue = obj.value("id");

      if (idValue.isString())
        album.id = idValue.toString();
      else if (idValue.isDouble())
        album.id = QString::number(static_cast<qint64>(idValue.toDouble()));
      if (!album.id.isEmpty()) m_likedAlbumIds.insert(album.id);
      album.title = obj.value("title").toString();
      const QJsonValue coverValue = obj.value("coverUri");
      album.coverUri = coverValue.toString();

      if (album.coverUri.isEmpty()) {
        const QJsonObject cover = obj.value("cover").toObject();
        album.coverUri = cover.value("uri").toString();
      }

      album.year = obj.value("year").toInt();
      if (!album.id.isEmpty() || !album.title.isEmpty()) albums.append(album);
    }

    reply->deleteLater();
    emit albumsReceived(albums);
  });
}

void LikesService::loadLikedArtists(const QString &uid) {
  if (!ensureAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString userId = uid.trimmed();

  if (userId.isEmpty()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "UID пользователя не указан"));
    return;
  }

  m_loadingArtists = true;
  emit loadingChanged(true);
  const QString path = QStringLiteral("/users/%1/likes/artists").arg(userId);
  QNetworkReply *reply = m_yandexClient->get(path);

  if (reply == nullptr) {
    m_loadingArtists = false;
    emit loadingChanged(false);
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const QByteArray data = reply->readAll();
    m_loadingArtists = false;
    emit loadingChanged(false);

    if (reply->error() != QNetworkReply::NoError) {
      const QString error = Network::describeReplyError(reply);
      reply->deleteLater();
      emit errorOccurred(error);
      return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
      reply->deleteLater();
      emit errorOccurred(QCoreApplication::translate("YaMusic", "Некорректный ответ исполнителей"));
      return;
    }

    QList<Artist> artists;
    const QJsonObject root = document.object();
    const QJsonObject result = root.value("result").toObject();
    const QJsonObject library = result.value("library").toObject();
    const QJsonArray artistData = library.value("artists").toArray();
    m_likedArtistIds.clear();
    artists.reserve(artistData.size());

    for (const QJsonValue &value : artistData) {
      if (!value.isObject()) continue;
      const QJsonObject obj = value.toObject();
      Artist artist;
      const QJsonValue idValue = obj.value("id");

      if (idValue.isString())
        artist.id = idValue.toString();
      else if (idValue.isDouble())
        artist.id = QString::number(static_cast<qint64>(idValue.toDouble()));
      if (!artist.id.isEmpty()) m_likedArtistIds.insert(artist.id);
      artist.name = obj.value("name").toString();
      const QJsonValue coverValue = obj.value("coverUri");
      artist.coverUri = coverValue.toString();

      if (artist.coverUri.isEmpty()) {
        const QJsonObject cover = obj.value("cover").toObject();
        artist.coverUri = cover.value("uri").toString();
      }

      if (!artist.id.isEmpty() || !artist.name.isEmpty()) artists.append(artist);
    }

    reply->deleteLater();
    emit artistsReceived(artists);
  });
}

void LikesService::loadDislikedTracks(const QString &uid) {
  if (!ensureAuthenticated()) {
    return;
  }

  const QString userId = uid.trimmed();

  if (userId.isEmpty()) {
    return;
  }

  if (!m_yandexClient->hasToken()) {
    return;
  }

  const QString path = QStringLiteral("/users/%1/dislikes/tracks").arg(userId);
  QNetworkReply *reply = m_yandexClient->get(path);

  if (reply == nullptr) {
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const QByteArray data = reply->readAll();

    // Дизлайки — только состояние кнопок, поэтому неудачу не показываем:
    // список просто останется пустым до следующей попытки.
    if (reply->error() != QNetworkReply::NoError) {
      reply->deleteLater();
      return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
      reply->deleteLater();
      return;
    }

    const QJsonObject result = document.object().value(QStringLiteral("result")).toObject();
    const QJsonObject library = result.value(QStringLiteral("library")).toObject();
    const QStringList trackIds =
        collectTrackIds(library.value(QStringLiteral("tracks")).toArray());

    m_dislikedTrackIds.clear();
    for (const QString &trackId : trackIds)
      m_dislikedTrackIds.insert(trackId);
    reply->deleteLater();
    emit dislikesLoaded();
  });
}

void LikesService::loadTracksByIds(const QStringList &trackIds) {
  // getTracks() эмитит либо tracksReceived(), либо requestError().
  // Используем одноразовые соединения — каждый загрузчик создаёт
  // новый запрос.

  auto tracksConnection = std::make_shared<QMetaObject::Connection>();

  *tracksConnection = connect(
      m_yandexClient, &YandexClient::tracksReceived, this,
      [this, tracksConnection](const QList<Track> &tracks) {
        disconnect(*tracksConnection);
        QList<Track> likedTracks = tracks;

        for (Track &track : likedTracks)
          track.liked = true;
        m_loadingTracks = false;
        emit loadingChanged(false);
        emit tracksReceived(likedTracks);
      },
      Qt::SingleShotConnection);

  auto errorConnection = std::make_shared<QMetaObject::Connection>();

  *errorConnection = connect(
      m_yandexClient, &YandexClient::requestError, this,
      [this, errorConnection](const QString &message) {
        disconnect(*errorConnection);
        m_loadingTracks = false;
        emit loadingChanged(false);
        emit errorOccurred(message);
      },
      Qt::SingleShotConnection);

  m_yandexClient->getTracks(trackIds);
}

void LikesService::addLike(const QString &uid, const QString &trackId) {
  changeLike(uid, trackId, true);
}

void LikesService::removeLike(const QString &uid, const QString &trackId) {
  changeLike(uid, trackId, false);
}

void LikesService::addDislike(const QString &uid, const QString &trackId) {
  changeDislike(uid, trackId, true);
}

void LikesService::removeDislike(const QString &uid, const QString &trackId) {
  changeDislike(uid, trackId, false);
}

bool LikesService::isLiked(const QString &trackId) const {
  const QString id = trackId.trimmed();
  if (id.isEmpty()) return false;
  return m_likedTrackIds.contains(id);
}

bool LikesService::isDisliked(const QString &trackId) const {
  const QString id = trackId.trimmed();
  if (id.isEmpty()) return false;
  return m_dislikedTrackIds.contains(id);
}

void LikesService::changeLike(const QString &uid, const QString &trackId, bool liked) {
  const QString operation = QStringLiteral("like_track");
  const QString id = trackId.trimmed();

  auto failEarly = [this, &operation, &id](const QString &message) {
    emit errorOccurred(message);
    emit mutationFinished(operation, id, false, message, 0);
  };

  if (!ensureAuthenticated()) {
    failEarly(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString userId = uid.trimmed();

  if (userId.isEmpty()) {
    failEarly(QCoreApplication::translate("YaMusic", "UID пользователя не указан"));
    return;
  }

  if (id.isEmpty()) {
    failEarly(QCoreApplication::translate("YaMusic", "ID трека не указан"));
    return;
  }

  if (!m_yandexClient->hasToken()) {
    failEarly(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString path = liked ? QStringLiteral("/users/%1/likes/tracks/add-multiple").arg(userId)
                              : QStringLiteral("/users/%1/likes/tracks/remove").arg(userId);
  QUrlQuery body;
  body.addQueryItem(QStringLiteral("track-ids"), id);
  QNetworkReply *reply = m_yandexClient->postForm(path, body);
  if (reply == nullptr) {
    failEarly(QCoreApplication::translate("YaMusic", "Не удалось отправить запрос"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply, id, liked, operation]() {
    const QByteArray data = reply->readAll();
    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError) {
      const QString error = Network::describeReplyError(reply);
      reply->deleteLater();
      emit errorOccurred(error);
      emit mutationFinished(operation, id, false, error, status);
      return;
    }

    if (liked)
      m_likedTrackIds.insert(id);
    else
      m_likedTrackIds.remove(id);

    // Лайк и дизлайк взаимоисключающие: сервер снимает дизлайк сам,
    // повторяем это в локальном состоянии.
    const bool hadDislike = m_dislikedTrackIds.remove(id);
    reply->deleteLater();
    emit likeChanged(id, liked);
    emit mutationFinished(operation, id, true, QString(), status);

    if (hadDislike) emit dislikeChanged(id, false);
  });
}

void LikesService::changeDislike(const QString &uid, const QString &trackId, bool disliked) {
  const QString operation = QStringLiteral("dislike_track");
  const QString id = trackId.trimmed();

  auto failEarly = [this, &operation, &id](const QString &message) {
    emit errorOccurred(message);
    emit mutationFinished(operation, id, false, message, 0);
  };

  if (!ensureAuthenticated()) {
    failEarly(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString userId = uid.trimmed();

  if (userId.isEmpty()) {
    failEarly(QCoreApplication::translate("YaMusic", "UID пользователя не указан"));
    return;
  }

  if (id.isEmpty()) {
    failEarly(QCoreApplication::translate("YaMusic", "ID трека не указан"));
    return;
  }

  if (!m_yandexClient->hasToken()) {
    failEarly(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString path = disliked
                           ? QStringLiteral("/users/%1/dislikes/tracks/add-multiple").arg(userId)
                           : QStringLiteral("/users/%1/dislikes/tracks/remove").arg(userId);
  QUrlQuery body;
  body.addQueryItem(QStringLiteral("track-ids"), id);
  QNetworkReply *reply = m_yandexClient->postForm(path, body);
  if (reply == nullptr) {
    failEarly(QCoreApplication::translate("YaMusic", "Не удалось отправить запрос"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this,
          [this, reply, id, disliked, operation]() {
            const int status =
                reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

            if (reply->error() != QNetworkReply::NoError) {
              const QString error = Network::describeReplyError(reply);
              reply->deleteLater();
              emit errorOccurred(error);
              emit mutationFinished(operation, id, false, error, status);
              return;
            }

            if (disliked)
              m_dislikedTrackIds.insert(id);
            else
              m_dislikedTrackIds.remove(id);

            const bool hadLike = m_likedTrackIds.remove(id);
            reply->deleteLater();
            emit dislikeChanged(id, disliked);
            emit mutationFinished(operation, id, true, QString(), status);

            if (hadLike) emit likeChanged(id, false);
          });
}

void LikesService::addAlbumLike(const QString &uid, const QString &albumId) {
  const QString userId = uid.trimmed();
  const QString id = albumId.trimmed();
  const QString operation = QStringLiteral("like_album");

  auto failEarly = [this, &operation, &id](const QString &message) {
    emit errorOccurred(message);
    emit mutationFinished(operation, id, false, message, 0);
  };

  if (userId.isEmpty() || id.isEmpty()) {
    failEarly(QCoreApplication::translate("YaMusic", "Некорректный альбом"));
    return;
  }
  if (!m_yandexClient->hasToken()) {
    failEarly(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }
  const QString path = QStringLiteral("/users/%1/likes/albums/add-multiple").arg(userId);
  QUrlQuery body;
  body.addQueryItem(QStringLiteral("album-ids"), id);
  QNetworkReply *reply = m_yandexClient->postForm(path, body);
  if (reply == nullptr) {
    failEarly(QCoreApplication::translate("YaMusic", "Не удалось отправить запрос"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply, id, operation]() {
    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError) {
      const QString error = Network::describeReplyError(reply);
      reply->deleteLater();
      emit errorOccurred(error);
      emit mutationFinished(operation, id, false, error, status);
      return;
    }

    m_likedAlbumIds.insert(id);
    reply->deleteLater();
    emit albumLikeChanged(id, true);
    emit mutationFinished(operation, id, true, QString(), status);
  });
}

void LikesService::removeAlbumLike(const QString &uid, const QString &albumId) {
  const QString userId = uid.trimmed();
  const QString id = albumId.trimmed();
  const QString operation = QStringLiteral("like_album");

  auto failEarly = [this, &operation, &id](const QString &message) {
    emit errorOccurred(message);
    emit mutationFinished(operation, id, false, message, 0);
  };

  if (userId.isEmpty() || id.isEmpty()) {
    failEarly(QCoreApplication::translate("YaMusic", "Некорректный альбом"));
    return;
  }
  if (!m_yandexClient->hasToken()) {
    failEarly(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }
  const QString path = QStringLiteral("/users/%1/likes/albums/remove").arg(userId);
  QUrlQuery body;
  body.addQueryItem(QStringLiteral("album-ids"), id);
  QNetworkReply *reply = m_yandexClient->postForm(path, body);
  if (reply == nullptr) {
    failEarly(QCoreApplication::translate("YaMusic", "Не удалось отправить запрос"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply, id, operation]() {
    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError) {
      const QString error = Network::describeReplyError(reply);
      reply->deleteLater();
      emit errorOccurred(error);
      emit mutationFinished(operation, id, false, error, status);
      return;
    }

    m_likedAlbumIds.remove(id);
    reply->deleteLater();
    emit albumLikeChanged(id, false);
    emit mutationFinished(operation, id, true, QString(), status);
  });
}

void LikesService::addArtistLike(const QString &uid, const QString &artistId) {
  const QString userId = uid.trimmed();
  const QString id = artistId.trimmed();
  const QString operation = QStringLiteral("like_artist");

  auto failEarly = [this, &operation, &id](const QString &message) {
    emit errorOccurred(message);
    emit mutationFinished(operation, id, false, message, 0);
  };

  if (userId.isEmpty() || id.isEmpty()) {
    failEarly(QCoreApplication::translate("YaMusic", "Некорректный исполнитель"));
    return;
  }
  if (!m_yandexClient->hasToken()) {
    failEarly(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }
  const QString path = QStringLiteral("/users/%1/likes/artists/add-multiple").arg(userId);
  QUrlQuery body;
  body.addQueryItem(QStringLiteral("artist-ids"), id);
  QNetworkReply *reply = m_yandexClient->postForm(path, body);
  if (reply == nullptr) {
    failEarly(QCoreApplication::translate("YaMusic", "Не удалось отправить запрос"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply, id, operation]() {
    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError) {
      const QString error = Network::describeReplyError(reply);
      reply->deleteLater();
      emit errorOccurred(error);
      emit mutationFinished(operation, id, false, error, status);
      return;
    }

    m_likedArtistIds.insert(id);
    reply->deleteLater();
    emit artistLikeChanged(id, true);
    emit mutationFinished(operation, id, true, QString(), status);
  });
}

void LikesService::removeArtistLike(const QString &uid, const QString &artistId) {
  const QString userId = uid.trimmed();
  const QString id = artistId.trimmed();
  const QString operation = QStringLiteral("like_artist");

  auto failEarly = [this, &operation, &id](const QString &message) {
    emit errorOccurred(message);
    emit mutationFinished(operation, id, false, message, 0);
  };

  if (userId.isEmpty() || id.isEmpty()) {
    failEarly(QCoreApplication::translate("YaMusic", "Некорректный исполнитель"));
    return;
  }
  if (!m_yandexClient->hasToken()) {
    failEarly(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }
  const QString path = QStringLiteral("/users/%1/likes/artists/remove").arg(userId);
  QUrlQuery body;
  body.addQueryItem(QStringLiteral("artist-ids"), id);
  QNetworkReply *reply = m_yandexClient->postForm(path, body);
  if (reply == nullptr) {
    failEarly(QCoreApplication::translate("YaMusic", "Не удалось отправить запрос"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply, id, operation]() {
    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError) {
      const QString error = Network::describeReplyError(reply);
      reply->deleteLater();
      emit errorOccurred(error);
      emit mutationFinished(operation, id, false, error, status);
      return;
    }

    m_likedArtistIds.remove(id);
    reply->deleteLater();
    emit artistLikeChanged(id, false);
    emit mutationFinished(operation, id, true, QString(), status);
  });
}

void LikesService::applyTrackLikedLocally(const QString &trackId, bool liked) {
  const QString id = trackId.trimmed();
  if (id.isEmpty()) return;

  if (liked) {
    m_likedTrackIds.insert(id);
  } else {
    m_likedTrackIds.remove(id);
  }

  const bool hadDislike = liked && m_dislikedTrackIds.remove(id);
  emit likeChanged(id, liked);
  if (hadDislike) emit dislikeChanged(id, false);
}

void LikesService::applyTrackDislikedLocally(const QString &trackId, bool disliked) {
  const QString id = trackId.trimmed();
  if (id.isEmpty()) return;

  if (disliked) {
    m_dislikedTrackIds.insert(id);
  } else {
    m_dislikedTrackIds.remove(id);
  }

  const bool hadLike = disliked && m_likedTrackIds.remove(id);
  emit dislikeChanged(id, disliked);
  if (hadLike) emit likeChanged(id, false);
}

void LikesService::applyAlbumLikedLocally(const QString &albumId, bool liked) {
  const QString id = albumId.trimmed();
  if (id.isEmpty()) return;

  if (liked) {
    m_likedAlbumIds.insert(id);
  } else {
    m_likedAlbumIds.remove(id);
  }

  emit albumLikeChanged(id, liked);
}

void LikesService::applyArtistLikedLocally(const QString &artistId, bool liked) {
  const QString id = artistId.trimmed();
  if (id.isEmpty()) return;

  if (liked) {
    m_likedArtistIds.insert(id);
  } else {
    m_likedArtistIds.remove(id);
  }

  emit artistLikeChanged(id, liked);
}

bool LikesService::isAlbumLiked(const QString &albumId) const {
  const QString id = albumId.trimmed();
  return !id.isEmpty() && m_likedAlbumIds.contains(id);
}

bool LikesService::isArtistLiked(const QString &artistId) const {
  const QString id = artistId.trimmed();
  return !id.isEmpty() && m_likedArtistIds.contains(id);
}