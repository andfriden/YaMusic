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

PersonalLandingSection PersonalLanding::buildSection(
    const SkeletonBlock &block, const QJsonObject &payload) const {
  if (block.type == QLatin1String("LIKES_AND_HISTORY")) {
    return LandingBlocks::likesAndHistorySection(block.id, payload);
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
    const PersonalPlaylist playlist = LandingBlocks::parsePersonalPlaylist(item);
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

  PersonalLandingSection section = LandingBlocks::parseSection(sectionObject);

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
      const PersonalPlaylist playlist = LandingBlocks::parsePersonalPlaylist(item);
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
