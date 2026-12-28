#pragma once

#include "../Yandex/Catalog/TrackListModelBase.h"

// Список треков локальной музыки: поиск (filterText из базового класса),
// сортировка по названию, исполнителю, альбому и длительности.
class LocalTracksModel final : public TrackListModelBase {
  Q_OBJECT

  Q_PROPERTY(QString sortField READ sortField WRITE setSortField NOTIFY sortChanged)
  Q_PROPERTY(bool sortAscending READ sortAscending WRITE setSortAscending NOTIFY sortChanged)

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
    ArtistsRole,
    LocalPathRole
  };

  Q_ENUM(Roles)

  explicit LocalTracksModel(QObject *parent = nullptr);

  QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
  QHash<int, QByteArray> roleNames() const override;

  void setTracks(const QList<Track> &tracks);

  QString sortField() const;
  void setSortField(const QString &field);
  bool sortAscending() const;
  void setSortAscending(bool ascending);

signals:
  void sortChanged();

private:
  QList<Track> sortedTracks() const;

  QList<Track> m_allTracks;
  QString m_sortField = QStringLiteral("title");
  bool m_sortAscending = true;
};
