#pragma once

#include "../../Yandex/Catalog/TrackListModelBase.h"
#include "../Playlist.h"
#include <QHash>
#include <QString>
#include <QVariant>

class PlaylistModel final : public TrackListModelBase {
  Q_OBJECT

public:
  enum Roles {
    IdRole = Qt::UserRole + 1,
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

  explicit PlaylistModel(QObject *parent = nullptr);
  QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
  QHash<int, QByteArray> roleNames() const override;
  void setPlaylist(const Playlist &playlist);
  void clear();
  QString title() const;
  QString uid() const;
  int kind() const;
  int revision() const;
  int trackCount() const;
  void setTrackLiked(const QString &trackId, bool liked);

private:
  Playlist m_playlist;
};
