#include "LocalTracksModel.h"

#include <algorithm>

namespace {

QString artistText(const Track &track) {
  return track.artists.isEmpty() ? QString() : track.artists.first().name;
}

QString albumText(const Track &track) {
  return track.albums.isEmpty() ? QString() : track.albums.first().title;
}

int compareText(const QString &left, const QString &right) {
  return QString::compare(left, right, Qt::CaseInsensitive);
}

} // namespace

LocalTracksModel::LocalTracksModel(QObject *parent) : TrackListModelBase(parent) {}

QVariant LocalTracksModel::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= m_tracks.size()) return {};

  const Track &track = m_tracks.at(index.row());

  switch (role) {
  case TrackIdRole:
    return track.id;
  case TitleRole:
    return track.title;
  case VersionRole:
    return track.version;
  case ArtistRole:
    return artistText(track);
  case ArtistIdRole:
    return track.artists.isEmpty() ? QString() : track.artists.first().id;
  case AlbumRole:
    return albumText(track);
  case AlbumIdRole:
    return track.albums.isEmpty() ? QString() : track.albums.first().id;
  case CoverUriRole:
    return track.coverUri;
  case DurationMsRole:
    return track.durationMs;
  case LikedRole:
    return track.liked;
  case ArtistsRole:
    return artistsToVariantList(track.artists);
  case LocalPathRole:
    return track.localPath;
  }

  return {};
}

QHash<int, QByteArray> LocalTracksModel::roleNames() const {
  return {{TrackIdRole, "trackId"},     {TitleRole, "title"},
          {VersionRole, "version"},     {ArtistRole, "artist"},
          {ArtistIdRole, "artistId"},   {AlbumRole, "album"},
          {AlbumIdRole, "albumId"},     {CoverUriRole, "coverUri"},
          {DurationMsRole, "durationMs"}, {LikedRole, "liked"},
          {ArtistsRole, "artists"},     {LocalPathRole, "localPath"}};
}

void LocalTracksModel::setTracks(const QList<Track> &tracks) {
  m_allTracks = tracks;
  TrackListModelBase::setTracks(sortedTracks());
}

QString LocalTracksModel::sortField() const {
  return m_sortField;
}

void LocalTracksModel::setSortField(const QString &field) {
  const QString normalized = field.trimmed().toLower();

  if (normalized != QLatin1String("title") && normalized != QLatin1String("artist") &&
      normalized != QLatin1String("album") && normalized != QLatin1String("duration")) {
    return;
  }

  if (m_sortField == normalized) return;

  m_sortField = normalized;
  emit sortChanged();
  TrackListModelBase::setTracks(sortedTracks());
}

bool LocalTracksModel::sortAscending() const {
  return m_sortAscending;
}

void LocalTracksModel::setSortAscending(bool ascending) {
  if (m_sortAscending == ascending) return;

  m_sortAscending = ascending;
  emit sortChanged();
  TrackListModelBase::setTracks(sortedTracks());
}

QList<Track> LocalTracksModel::sortedTracks() const {
  QList<Track> result = m_allTracks;

  auto compare = [this](const Track &left, const Track &right) -> int {
    int value = 0;

    if (m_sortField == QLatin1String("artist")) {
      value = compareText(artistText(left), artistText(right));
      if (value == 0) value = compareText(left.title, right.title);
    } else if (m_sortField == QLatin1String("album")) {
      value = compareText(albumText(left), albumText(right));
      if (value == 0) value = compareText(artistText(left), artistText(right));
      if (value == 0) value = compareText(left.title, right.title);
    } else if (m_sortField == QLatin1String("duration")) {
      if (left.durationMs != right.durationMs) {
        value = left.durationMs < right.durationMs ? -1 : 1;
      } else {
        value = compareText(left.title, right.title);
      }
    } else {
      value = compareText(left.title, right.title);
      if (value == 0) value = compareText(artistText(left), artistText(right));
    }

    return m_sortAscending ? value < 0 : value > 0;
  };

  std::stable_sort(result.begin(), result.end(), compare);
  return result;
}
