#pragma once

#include "../../Models/Track.h"
#include <QJsonObject>
#include <QVariantMap>

namespace Podcasts {
struct ShelfItem {
  QVariantMap data;
  Track track;
};
struct ShelfPage {
  bool valid = false;
  QList<ShelfItem> items;
  int nextPage = -1;
};
struct EpisodePage {
  bool valid = false;
  QList<Track> tracks;
  // A landing may contain only a preview of the playlist.
  QString playlistPath;
};
struct SearchPage {
  bool valid = false;
  QVariantList items;
  int nextPage = -1;
};
SearchPage parseSearch(const QJsonObject &result, int requestedPage);
ShelfPage parseShelf(const QJsonObject &result, int requestedPage);
EpisodePage parseEpisodes(const QJsonObject &result);
EpisodePage parseEpisodePlaylist(const QJsonObject &playlist);
QVariantMap episodeData(const Track &track);
} // namespace Podcasts
