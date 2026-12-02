#include "PodcastLibraryParser.h"
#include "../Parsers.h"
#include <QJsonArray>
#include <QSet>

namespace Podcasts {
namespace {
QString scalarId(const QJsonValue &value) {
  return value.isString() ? value.toString() : QString::number(value.toInteger());
}
QString playlistPath(const QJsonObject &playlist) {
  const QString uid = scalarId(playlist.value("uid"));
  const int kind = playlist.value("kind").toInt();
  bool ok = false;
  if (uid.toLongLong(&ok) <= 0 || !ok || kind <= 0) return {};
  return QStringLiteral("/users/%1/playlists/%2").arg(uid).arg(kind);
}
void appendTracks(QList<Track> &target, const QList<Track> &tracks) {
  QSet<QString> ids;
  for (const Track &track : target) ids.insert(track.id);
  for (const Track &track : tracks) {
    if (track.id.isEmpty() || ids.contains(track.id)) continue;
    ids.insert(track.id);
    target.append(track);
  }
}
} // namespace

SearchPage parseSearch(const QJsonObject &result, int requestedPage) {
  SearchPage page;
  if (result.value("type").toString() != "podcast" ||
      result.value("page").toInt(-1) != requestedPage) return page;
  // An empty search has no podcasts field at all.
  const QJsonValue podcasts = result.value("podcasts");
  if (podcasts.isUndefined() || podcasts.isNull()) {
    page.valid = true;
    return page;
  }
  const QJsonObject group = podcasts.toObject();
  if (!group.value("results").isArray()) return page;
  const QJsonArray items = group.value("results").toArray();
  const int total = group.value("total").toInt(-1);
  const int perPage = group.value("perPage").toInt(result.value("perPage").toInt(-1));
  if (total < 0 || perPage < 0 || (perPage == 0 && total > 0)) return page;
  if ((qint64(requestedPage) + 1) * perPage < total) {
    if (items.isEmpty()) return page;
    page.nextPage = requestedPage + 1;
  }
  QSet<QString> ids;
  for (const QJsonValue &value : items) {
    const Album album = parseAlbum(value.toObject());
    // The podcast search also returns audiobooks. Do not label them as podcasts.
    if (album.type != "podcast" || album.id.isEmpty() || ids.contains(album.id)) continue;
    ids.insert(album.id);
    page.items.append(QVariantMap{{"kind", "album"}, {"id", album.id},
                                 {"title", album.title}, {"coverUri", album.coverUri},
                                 {"contentType", album.type}});
  }
  page.valid = true;
  return page;
}

QVariantMap episodeData(const Track &track) {
  const Album album = track.albums.isEmpty() ? Album{} : track.albums.first();
  return {{"id", track.id}, {"title", track.title},
          {"coverUri", track.coverUri.isEmpty() ? album.coverUri : track.coverUri},
          {"albumId", album.id}, {"albumTitle", album.title},
          {"durationMs", track.durationMs}, {"available", track.available}};
}

ShelfPage parseShelf(const QJsonObject &result, int requestedPage) {
  ShelfPage page;
  if (!result.value("entities").isArray()) return page;
  const QJsonArray entities = result.value("entities").toArray();
  QSet<QString> seen;
  for (const QJsonValue &value : entities) {
    QJsonObject entity = value.toObject();
    const QString type = entity.value("type").toString();
    if (entity.value("data").isObject()) entity = entity.value("data").toObject();
    ShelfItem item;
    if (type == "album" || type == "podcast") {
      const QJsonObject album = entity.value(type).toObject();
      const QString id = parseId(album);
      if (id.isEmpty()) continue;
      item.data = {{"kind", "album"}, {"id", id}, {"title", album.value("title").toString()},
                   {"coverUri", parseCoverUri(album)}, {"contentType", album.value("type").toString()},
                   {"trackCount", album.value("trackCount").toInt()}};
    } else if (type == "track") {
      item.track = parseTrack(entity.value("track").toObject());
      if (item.track.id.isEmpty()) continue;
      item.data = episodeData(item.track);
      item.data.insert("kind", "track");
    } else if (type == "playlist") {
      const QJsonObject playlist = entity.value("playlist").toObject();
      if (playlistPath(playlist).isEmpty()) continue;
      const QString uid = scalarId(playlist.value("uid"));
      const int kind = playlist.value("kind").toInt();
      item.data = {{"kind", "playlist"}, {"id", uid + ":" + QString::number(kind)},
                   {"uid", uid}, {"playlistKind", kind}, {"title", playlist.value("title").toString()},
                   {"coverUri", parseCoverUri(playlist)}, {"trackCount", playlist.value("trackCount").toInt()}};
    } else {
      continue;
    }
    const QString key = item.data.value("kind").toString() + ":" + item.data.value("id").toString();
    if (seen.contains(key)) continue;
    seen.insert(key);
    page.items.append(item);
  }
  if (result.contains("pager")) {
    const QJsonObject pager = result.value("pager").toObject();
    const int number = pager.value("page").toInt(-1);
    const int size = pager.value("perPage").toInt(-1);
    const int total = pager.value("total").toInt(-1);
    if (number != requestedPage || size < 0 || total < 0 || (size == 0 && total > 0))
      return page;
    if ((qint64(number) + 1) * size < total) {
      if (entities.isEmpty() || number >= 1000) return page;
      page.nextPage = number + 1;
    }
  }
  page.valid = true;
  return page;
}

EpisodePage parseEpisodePlaylist(const QJsonObject &playlist) {
  EpisodePage page;
  const auto values = playlist.value("tracks");
  if (!values.isArray()) {
    page.playlistPath = playlistPath(playlist);
    page.valid = !page.playlistPath.isEmpty();
    return page;
  }
  const QJsonArray tracks = values.toArray();
  bool incomplete = playlist.value("trackCount").toInt(tracks.size()) > tracks.size();
  for (const QJsonValue &value : tracks) {
    const QJsonObject wrapper = value.toObject();
    const QJsonObject object = wrapper.value("track").isObject()
                                  ? wrapper.value("track").toObject() : wrapper;
    const Track track = parseTrack(object);
    if (track.id.isEmpty() || !object.contains("title")) {
      incomplete = true;
      continue;
    }
    appendTracks(page.tracks, {track});
  }
  if (incomplete) {
    page.playlistPath = playlistPath(playlist);
    page.valid = !page.playlistPath.isEmpty();
  } else {
    page.valid = true;
  }
  return page;
}

EpisodePage parseEpisodes(const QJsonObject &result) {
  EpisodePage page;
  if (!result.value("blocks").isArray()) return page;
  for (const QJsonValue &value : result.value("blocks").toArray()) {
    const QJsonObject block = value.toObject();
    if (block.value("type").toString() != "new-episodes") continue;
    if (!block.value("entities").isArray()) return page;
    for (const QJsonValue &entry : block.value("entities").toArray()) {
      QJsonObject entity = entry.toObject();
      const QString type = entity.value("type").toString();
      if (entity.value("data").isObject()) entity = entity.value("data").toObject();
      if (type == "playlist") {
        const EpisodePage playlist = parseEpisodePlaylist(entity.value("playlist").toObject());
        if (!playlist.valid) return page;
        if (!playlist.playlistPath.isEmpty()) return playlist;
        appendTracks(page.tracks, playlist.tracks);
      } else if (type == "track") {
        const Track track = parseTrack(entity.value("track").toObject());
        if (!track.id.isEmpty()) appendTracks(page.tracks, {track});
      }
    }
  }
  page.valid = true;
  return page;
}
} // namespace Podcasts
