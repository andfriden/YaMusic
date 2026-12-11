#include "LandingBlocks.h"

#include "PersonalLanding.h"
#include "../Parsers.h"

#include <QCoreApplication>
#include <QStringList>

#include <QJsonObject>
#include <QJsonValue>

QString LandingBlocks::sectionType(const QString &blockType) {
  if (blockType == "NEW_RELEASES" || blockType == "EDITORIAL_NEW_RELEASES")
    return "new-releases";
  if (blockType == "PERSONAL_PLAYLISTS") return "personal-playlists";
  if (blockType == "NEW_PLAYLISTS") return "new-playlists";
  if (blockType == "EDITORIAL_PLAYLISTS" || blockType == "RECOMMENDED_PLAYLISTS")
    return "playlists";
  if (blockType.startsWith("PODCASTS")) return "podcasts";
  if (blockType.startsWith("MIXES")) return "mixes";
  if (blockType == "PROMOTIONS") return "promotions";

  QString lower = blockType.toLower();
  lower.replace('_', '-');
  return lower;
}

QList<Album> LandingBlocks::albumsFromNewReleases(const QJsonArray &entries) {
  QList<Album> albums;

  for (const QJsonValue &value : entries) {
    const QJsonObject entry = value.toObject();
    QJsonObject albumObject = entry.value(QStringLiteral("album")).toObject();
    if (albumObject.isEmpty()) continue;

    if (!albumObject.contains(QStringLiteral("artists")) &&
        entry.value(QStringLiteral("artists")).isArray()) {
      albumObject.insert(QStringLiteral("artists"),
                         entry.value(QStringLiteral("artists")));
    }

    const Album album = parseAlbum(albumObject);
    if (!album.id.isEmpty() && !album.title.isEmpty()) albums.append(album);
  }

  return albums;
}

PersonalLandingSection LandingBlocks::likesAndHistorySection(
    const QString &blockId, const QJsonObject &payload) {
  PersonalLandingSection section;
  section.id = blockId;
  section.type = QStringLiteral("likes-and-history");
  section.title = QCoreApplication::translate("YaMusic", "Ваша музыка");

  const QJsonObject favorites =
      payload.value(QStringLiteral("favorites")).toObject();
  if (!favorites.isEmpty()) {
    PersonalPlaylist playlist;
    playlist.id = SpecialPlaylistId::Likes;
    playlist.title = favorites.value(QStringLiteral("title")).toString();
    if (playlist.title.isEmpty())
      playlist.title = QCoreApplication::translate("YaMusic", "Мне нравится");
    playlist.coverUri = favorites.value(QStringLiteral("cover")).toObject()
                            .value(QStringLiteral("uri")).toString();
    if (playlist.coverUri.isEmpty()) {
      const QJsonArray covers =
          favorites.value(QStringLiteral("trackCovers")).toArray();
      if (!covers.isEmpty())
        playlist.coverUri =
            covers.first().toObject().value(QStringLiteral("uri")).toString();
    }
    const int count = favorites.value(QStringLiteral("count")).toInt();
    if (count > 0) {
      playlist.trackCount = count;
      playlist.description =
          QCoreApplication::translate("YaMusic", "Треков: %1").arg(count);
    }
    section.playlists.append(playlist);
  }

  const QJsonObject history =
      payload.value(QStringLiteral("history")).toObject();
  if (!history.isEmpty()) {
    PersonalPlaylist playlist;
    playlist.id = SpecialPlaylistId::History;
    playlist.title = history.value(QStringLiteral("title")).toString();
    if (playlist.title.isEmpty())
      playlist.title = QCoreApplication::translate("YaMusic", "История");

    QStringList subtitle;
    for (const QJsonValue &value :
         history.value(QStringLiteral("subtitleElements")).toArray()) {
      const QString part = value.toString();
      if (!part.isEmpty()) subtitle.append(part);
    }
    playlist.description = subtitle.join(QStringLiteral(", "));

    const QJsonArray covers =
        history.value(QStringLiteral("trackCovers")).toArray();
    if (!covers.isEmpty())
      playlist.coverUri =
          covers.first().toObject().value(QStringLiteral("uri")).toString();

    section.playlists.append(playlist);
  }

  return section;
}

PersonalLandingItem LandingBlocks::parseItem(const QJsonObject &object) {
  PersonalLandingItem item;
  item.id = object.value("id").toString();
  item.type = object.value("type").toString();
  item.data = object.value("data").toObject();
  return item;
}

PersonalLandingSection LandingBlocks::parseSection(const QJsonObject &object) {
  PersonalLandingSection section;
  section.id = object.value("id").toString();
  section.title = object.value("title").toString();
  section.type = object.value("type").toString();
  section.typeForFrom = object.value("typeForFrom").toString();
  section.description = object.value("description").toString();
  section.viewAllTarget =
      object.value("viewAllAction").toObject()
          .value("weblink").toString().trimmed();
  QJsonArray entities = object.value("entities").toArray();

  if (entities.isEmpty()) {
    entities = object.value("items").toArray();
  }

  for (const QJsonValue &value : entities) {
    if (!value.isObject()) continue;
    section.items.append(parseItem(value.toObject()));
  }

  return section;
}

PersonalPlaylist LandingBlocks::parsePersonalPlaylist(const PersonalLandingItem &item) {
  PersonalPlaylist playlist;
  QJsonObject object = item.data;

  if (object.contains("data") && object.value("data").isObject()) {
    object = object.value("data").toObject();
  }

  if (object.contains("playlist") && object.value("playlist").isObject()) {
    object = object.value("playlist").toObject();
  }

  playlist.title = object.value("title").toString();
  playlist.description = object.value("description").toString();
  playlist.trackCount = object.value("trackCount").toInt();
  playlist.kind = object.value("kind").toInt();
  const qint64 uid = object.value("uid").toInteger();

  if (uid > 0) {
    playlist.uid = QString::number(uid);
  }

  if (!playlist.uid.isEmpty() && playlist.kind > 0) {
    playlist.id = playlist.uid + ":" + QString::number(playlist.kind);
  } else {
    playlist.id = item.id;
  }

  playlist.coverUri = object.value("coverUri").toString();

  if (playlist.coverUri.isEmpty()) {
    playlist.coverUri = object.value("cover").toObject().value("uri").toString();
  }

  return playlist;
}

Podcast LandingBlocks::parsePodcast(const QJsonObject &object) {
  QJsonObject obj = object;

  if (obj.contains("data") && obj.value("data").isObject()) {
    obj = obj.value("data").toObject();
  }

  if (obj.contains("podcast") && obj.value("podcast").isObject()) {
    obj = obj.value("podcast").toObject();
  }

  Podcast podcast;
  podcast.id = ::parseId(obj);
  podcast.title = obj.value("title").toString();
  podcast.description = obj.value("description").toString();
  podcast.coverUri = ::parseCoverUri(obj);
  return podcast;
}
