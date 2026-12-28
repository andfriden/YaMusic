#include "PlaybackState.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>

namespace PlaybackState {

namespace {

constexpr int kVersion = 1;

QJsonArray artistsToJson(const QList<Artist> &artists) {
  QJsonArray array;

  for (const Artist &artist : artists) {
    QJsonObject item;
    item.insert(QStringLiteral("id"), artist.id);
    item.insert(QStringLiteral("name"), artist.name);
    item.insert(QStringLiteral("coverUri"), artist.coverUri);
    array.append(item);
  }

  return array;
}

QList<Artist> artistsFromJson(const QJsonArray &array) {
  QList<Artist> artists;

  for (const QJsonValue &value : array) {
    if (!value.isObject()) continue;

    const QJsonObject item = value.toObject();
    Artist artist;
    artist.id = item.value(QStringLiteral("id")).toString();
    artist.name = item.value(QStringLiteral("name")).toString();
    artist.coverUri = item.value(QStringLiteral("coverUri")).toString();
    artists.append(artist);
  }

  return artists;
}

QJsonArray albumsToJson(const QList<Album> &albums) {
  QJsonArray array;

  for (const Album &album : albums) {
    QJsonObject item;
    item.insert(QStringLiteral("id"), album.id);
    item.insert(QStringLiteral("title"), album.title);
    item.insert(QStringLiteral("coverUri"), album.coverUri);
    item.insert(QStringLiteral("year"), album.year);
    item.insert(QStringLiteral("type"), album.type);
    array.append(item);
  }

  return array;
}

QList<Album> albumsFromJson(const QJsonArray &array) {
  QList<Album> albums;

  for (const QJsonValue &value : array) {
    if (!value.isObject()) continue;

    const QJsonObject item = value.toObject();
    Album album;
    album.id = item.value(QStringLiteral("id")).toString();
    album.title = item.value(QStringLiteral("title")).toString();
    album.coverUri = item.value(QStringLiteral("coverUri")).toString();
    album.year = item.value(QStringLiteral("year")).toInt();
    album.type = item.value(QStringLiteral("type")).toString();
    albums.append(album);
  }

  return albums;
}

} // namespace

QJsonObject trackToJson(const Track &track) {
  QJsonObject object;

  object.insert(QStringLiteral("id"), track.id);
  object.insert(QStringLiteral("title"), track.title);
  object.insert(QStringLiteral("coverUri"), track.coverUri);
  object.insert(QStringLiteral("durationMs"), static_cast<double>(track.durationMs));
  object.insert(QStringLiteral("version"), track.version);
  object.insert(QStringLiteral("liked"), track.liked);
  object.insert(QStringLiteral("disliked"), track.disliked);
  object.insert(QStringLiteral("available"), track.available);
  object.insert(QStringLiteral("localPath"), track.localPath);
  object.insert(QStringLiteral("artists"), artistsToJson(track.artists));
  object.insert(QStringLiteral("albums"), albumsToJson(track.albums));

  return object;
}

Track trackFromJson(const QJsonObject &object) {
  Track track;

  track.id = object.value(QStringLiteral("id")).toString();
  track.title = object.value(QStringLiteral("title")).toString();
  track.coverUri = object.value(QStringLiteral("coverUri")).toString();
  track.durationMs = static_cast<int>(object.value(QStringLiteral("durationMs")).toDouble());
  track.version = object.value(QStringLiteral("version")).toString();
  track.liked = object.value(QStringLiteral("liked")).toBool(false);
  track.disliked = object.value(QStringLiteral("disliked")).toBool(false);
  track.available = object.value(QStringLiteral("available")).toBool(true);
  track.localPath = object.value(QStringLiteral("localPath")).toString();
  track.artists = artistsFromJson(object.value(QStringLiteral("artists")).toArray());
  track.albums = albumsFromJson(object.value(QStringLiteral("albums")).toArray());

  return track;
}

QByteArray serialize(const QList<Track> &tracks, int currentIndex, const Track &currentTrack,
                     qint64 positionMs, const QString &sourceTitle, const QString &sourceType,
                     const QString &sourceId) {
  QJsonArray trackArray;

  for (const Track &track : tracks) {
    if (!track.id.trimmed().isEmpty()) trackArray.append(trackToJson(track));
  }

  QJsonObject source;
  source.insert(QStringLiteral("title"), sourceTitle);
  source.insert(QStringLiteral("type"), sourceType);
  source.insert(QStringLiteral("id"), sourceId);

  QJsonObject root;
  root.insert(QStringLiteral("version"), kVersion);
  root.insert(QStringLiteral("currentIndex"), currentIndex);
  root.insert(QStringLiteral("positionMs"), static_cast<double>(qMax<qint64>(0, positionMs)));
  root.insert(QStringLiteral("source"), source);
  root.insert(QStringLiteral("tracks"), trackArray);

  if (!currentTrack.id.trimmed().isEmpty()) {
    root.insert(QStringLiteral("currentTrack"), trackToJson(currentTrack));
  }

  return QJsonDocument(root).toJson(QJsonDocument::Compact);
}

Snapshot deserialize(const QByteArray &data) {
  Snapshot snapshot;

  if (data.isEmpty()) return snapshot;

  QJsonParseError parseError;
  const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

  if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
    return snapshot;
  }

  const QJsonObject root = document.object();
  const QJsonArray trackArray = root.value(QStringLiteral("tracks")).toArray();

  for (const QJsonValue &value : trackArray) {
    if (!value.isObject()) continue;

    Track track = trackFromJson(value.toObject());
    if (!track.id.trimmed().isEmpty()) snapshot.tracks.append(track);
  }

  snapshot.currentIndex = root.value(QStringLiteral("currentIndex")).toInt(-1);
  snapshot.positionMs =
      qMax<qint64>(0, static_cast<qint64>(root.value(QStringLiteral("positionMs")).toDouble()));

  const QJsonObject source = root.value(QStringLiteral("source")).toObject();
  snapshot.sourceTitle = source.value(QStringLiteral("title")).toString();
  snapshot.sourceType = source.value(QStringLiteral("type")).toString();
  snapshot.sourceId = source.value(QStringLiteral("id")).toString();

  snapshot.currentTrack =
      trackFromJson(root.value(QStringLiteral("currentTrack")).toObject());

  if (snapshot.currentTrack.id.isEmpty() && snapshot.currentIndex >= 0 &&
      snapshot.currentIndex < snapshot.tracks.size()) {
    snapshot.currentTrack = snapshot.tracks.at(snapshot.currentIndex);
  }

  return snapshot;
}

} // namespace PlaybackState
