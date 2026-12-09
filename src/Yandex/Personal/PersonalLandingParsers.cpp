#include "PersonalLanding.h"
#include "LandingBlocks.h"

#include "../Parsers.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVariantMap>

// Разбор ответов лендинга: секции, элементы, плейлисты, подкасты и блоки.
// Сеть и состояние скелета — в PersonalLanding.cpp.

PersonalLandingItem PersonalLanding::parseItem(const QJsonObject &object) const {
  PersonalLandingItem item;
  item.id = object.value("id").toString();
  item.type = object.value("type").toString();
  item.data = object.value("data").toObject();
  return item;
}

PersonalLandingSection PersonalLanding::parseSection(const QJsonObject &object) const {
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

PersonalPlaylist PersonalLanding::parsePersonalPlaylist(const PersonalLandingItem &item) const {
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

Podcast PersonalLanding::parsePodcast(const QJsonObject &object) const {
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

PersonalLandingSection PersonalLanding::buildSection(
    const SkeletonBlock &block, const QJsonObject &payload) const {
  if (block.type == QLatin1String("LIKES_AND_HISTORY")) {
    PersonalLandingSection section;
    section.id = block.id;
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

  QJsonObject sectionObject = payload;
  sectionObject.insert(QStringLiteral("id"), block.id);
  sectionObject.insert(QStringLiteral("type"), sectionTypeForBlock(block.type));
  if (!block.title.isEmpty() &&
      sectionObject.value(QStringLiteral("title")).toString().isEmpty()) {
    sectionObject.insert(QStringLiteral("title"), block.title);
  }
  if (!block.viewAll.isEmpty()) {
    sectionObject.insert(
        QStringLiteral("viewAllAction"),
        QJsonObject{{QStringLiteral("weblink"), block.viewAll}});
  }

  // OPEN_PLAYLIST: в ответе нет items — сам плейлист и его треки.
  if (!payload.contains(QStringLiteral("items")) &&
      payload.value(QStringLiteral("playlist")).isObject()) {
    PersonalLandingSection section;
    section.id = block.id;
    section.type = sectionTypeForBlock(block.type);
    section.title = block.title;

    PersonalLandingItem item;
    item.data = payload.value(QStringLiteral("playlist")).toObject();
    const PersonalPlaylist playlist = parsePersonalPlaylist(item);
    if (!playlist.title.isEmpty()) {
      section.playlists.append(playlist);
      if (section.title.isEmpty()) section.title = playlist.title;
    }

    return section;
  }

  // NEW_RELEASES: /landing-blocks/new-releases отдаёт релизы без items.
  const QJsonArray newReleases =
      payload.value(QStringLiteral("newReleases")).toArray();
  if (!newReleases.isEmpty()) {
    PersonalLandingSection section;
    section.id = block.id;
    section.type = sectionTypeForBlock(block.type);
    section.title = block.title;

    section.albums = LandingBlocks::albumsFromNewReleases(newReleases);
    if (!section.albums.isEmpty()) return section;
  }

  PersonalLandingSection section = parseSection(sectionObject);

  // Блоки «Трендов» приходят карточками item-типов; приводим их к
  // плейлистам и альбомам, которые умеет рисовать главная.
  for (const PersonalLandingItem &item : section.items) {
    if (item.type == QLatin1String("album_item") || item.type == QLatin1String("album")) {
      QJsonObject albumObject = item.data.value(QStringLiteral("album")).toObject();
      if (albumObject.isEmpty()) albumObject = item.data;
      if (!albumObject.contains(QStringLiteral("artists")) &&
          item.data.value(QStringLiteral("artists")).isArray()) {
        albumObject.insert(QStringLiteral("artists"),
                           item.data.value(QStringLiteral("artists")));
      }

      const Album album = parseAlbum(albumObject);
      if (!album.id.isEmpty() && !album.title.isEmpty()) section.albums.append(album);
    } else if (item.type == QLatin1String("playlist_item") ||
               item.type == QLatin1String("personal_playlist_item") ||
               item.type == QLatin1String("liked_playlist_item") ||
               item.type == QLatin1String("playlist") ||
               item.type == QLatin1String("personal-playlist")) {
      const PersonalPlaylist playlist = parsePersonalPlaylist(item);
      if (!playlist.title.isEmpty()) section.playlists.append(playlist);
    } else if (item.type == QLatin1String("mix_card_item") ||
               item.type == QLatin1String("mixes_grid_item") ||
               item.type == QLatin1String("mix_item")) {
      PersonalPlaylist playlist;
      playlist.id = QStringLiteral("mix");
      playlist.title = item.data.value(QStringLiteral("title")).toString();
      const QJsonArray covers = item.data.value(QStringLiteral("covers")).toArray();
      if (!covers.isEmpty()) {
        playlist.coverUri =
            covers.first().toObject().value(QStringLiteral("uri")).toString();
      }
      if (!playlist.title.isEmpty()) section.playlists.append(playlist);
    }
  }

  return section;
}
