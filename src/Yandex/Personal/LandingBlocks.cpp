#include "LandingBlocks.h"

#include "../Parsers.h"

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
