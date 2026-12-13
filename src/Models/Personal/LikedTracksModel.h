#pragma once

#include "../../Yandex/Catalog/TrackListModelBase.h"
#include "../Track.h"
#include <QHash>
#include <QList>
#include <QVariant>

class LikedTracksModel final : public TrackListModelBase {
  Q_OBJECT

public:
  enum Roles {
    TrackIdRole = Qt::UserRole + 1,
    TitleRole,
    VersionRole,
    ArtistRole,
    ArtistIdRole,
    AlbumRole,
    AlbumIdRole,
    CoverUriRole,
    DurationMsRole,
    LikedRole,
    // Все исполнители трека: список карт {"id", "name"} для ссылок в строке.
    ArtistsRole
  };

  Q_ENUM(Roles)

  explicit LikedTracksModel(QObject *parent = nullptr);
  QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
  QHash<int, QByteArray> roleNames() const override;
  void setTracks(const QList<Track> &tracks);
  void clear();
  void setTrackLiked(const QString &trackId, bool liked);
  void removeTrack(const QString &trackId);
};
