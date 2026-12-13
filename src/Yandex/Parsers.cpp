#include "Parsers.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>

// TODO(YM-2243): парсить версии треков (version) и остальные поля альбомов.
QString parseId(const QJsonObject &object) {
  const QJsonValue idValue = object.value("id");
  if (idValue.isString()) {
    const QString id = idValue.toString();
    if (!id.isEmpty()) return id;
  }
  if (idValue.isDouble()) {
    const qint64 id = idValue.toInteger();
    if (id > 0) return QString::number(id);
  }
  const qint64 realId = object.value("realId").toInteger();
  if (realId > 0) return QString::number(realId);
  return {};
}

QString parseCoverUri(const QJsonObject &object) {
  QString uri = object.value("coverUri").toString();
  if (!uri.isEmpty()) return uri;

  const QJsonObject cover = object.value("cover").toObject();
  uri = cover.value("uri").toString();
  if (!uri.isEmpty()) return uri;
  return object.value("ogImage").toString();
}

Artist parseArtist(const QJsonObject &object) {
  QJsonObject obj = object;
  if (obj.value("artist").isObject()) {
    obj = obj.value("artist").toObject();
  }

  Artist artist;
  artist.id = parseId(obj);
  artist.name = obj.value("name").toString();
  artist.coverUri = parseCoverUri(obj);
  return artist;
}

Album parseAlbum(const QJsonObject &object) {
  QJsonObject obj = object;
  if (obj.value("album").isObject()) {
    obj = obj.value("album").toObject();
  }

  Album album;
  album.id = parseId(obj);
  album.title = obj.value("title").toString();
  album.coverUri = parseCoverUri(obj);
  album.year = obj.value("year").toInt();

  // В блоках страницы исполнителя года нет — только releaseDate.
  // Без этого год остаётся нулевым и сортировка «новые сверху» не работает.
  if (album.year <= 0) {
    const QString releaseDate = obj.value(QStringLiteral("releaseDate")).toString().trimmed();
    if (releaseDate.size() >= 4) {
      bool ok = false;
      const int year = releaseDate.left(4).toInt(&ok);
      if (ok) album.year = year;
    }
  }

  album.type = obj.value("type").toString().trimmed();
  album.trackCount = obj.value("trackCount").toInt();
  album.description = obj.value("description").toString().trimmed();
  album.genre = obj.value("genre").toString().trimmed();
  for (const QJsonValue &value : obj.value("artists").toArray()) {
    if (!value.isObject()) continue;
    Artist artist = parseArtist(value.toObject());
    artist.name = artist.name.trimmed();
    if (!artist.name.isEmpty()) album.artists.append(artist);
  }
  return album;
}

Track parseTrack(const QJsonObject &object) {
  QJsonObject obj = object;
  if (obj.value("track").isObject()) {
    obj = obj.value("track").toObject();
  }

  Track track;
  track.id = parseId(obj);
  track.title = obj.value("title").toString();
  track.coverUri = parseCoverUri(obj);
  track.durationMs = obj.value("durationMs").toInt();
  track.version = obj.value("version").toString().trimmed();
  // Поле отсутствует у части ответов (очередь, лайки) — считаем трек доступным.
  track.available = obj.value("available").toBool(true);

  // Состояние лайка трека: в некоторых ответах API (плейлисты, станции)
  // есть явное булево поле; иначе оно приходит строкой likeStatus
  // ("LIKE"/"DISLIKE"/"NEUTRAL").
  if (obj.contains(QStringLiteral("liked")) && !obj.value(QStringLiteral("liked")).isNull()) {
    track.liked = obj.value(QStringLiteral("liked")).toBool();
  } else {
    const QString likeStatus = obj.value(QStringLiteral("likeStatus")).toString();
    track.liked = (likeStatus == QLatin1String("LIKE"));
    track.disliked = (likeStatus == QLatin1String("DISLIKE"));
  }

  const QJsonArray artists = obj.value("artists").toArray();
  for (const QJsonValue &value : artists) {
    if (!value.isObject()) continue;
    const Artist artist = parseArtist(value.toObject());
    if (artist.name.isEmpty()) continue;
    track.artists.append(artist);
  }

  const QJsonArray albums = obj.value("albums").toArray();
  for (const QJsonValue &value : albums) {
    if (!value.isObject()) continue;
    const Album album = parseAlbum(value.toObject());
    if (album.title.isEmpty()) continue;
    track.albums.append(album);
  }
  return track;
}

QList<Track> parseTrackArray(const QJsonArray &array) {
  QList<Track> tracks;
  for (const QJsonValue &value : array) {
    if (!value.isObject()) continue;
    const Track track = parseTrack(value.toObject());
    if (track.id.isEmpty()) continue;
    tracks.append(track);
  }
  return tracks;
}

QJsonObject unwrapResult(const QJsonDocument &document) {
  if (!document.isObject()) return {};

  const QJsonObject root = document.object();
  const QJsonValue result = root.value("result");
  if (result.isObject()) {
    return result.toObject();
  }
  return root;
}