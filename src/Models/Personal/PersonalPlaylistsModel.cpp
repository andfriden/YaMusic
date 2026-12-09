#include "PersonalPlaylistsModel.h"
#include <QVariantMap>

PersonalPlaylistsModel::PersonalPlaylistsModel(QObject *parent) : QAbstractListModel(parent) {}

int PersonalPlaylistsModel::rowCount(const QModelIndex &parent) const {
  if (parent.isValid()) return 0;
  return m_sections.size();
}

QVariant PersonalPlaylistsModel::data(const QModelIndex &index, int role) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= m_sections.size()) return {};
  const int row = index.row();
  const PersonalLandingSection &section = m_sections.at(row);

  switch (role) {
  case TitleRole:
    return section.title;
  case TypeRole:
    return section.type;
  case PlaylistsRole:
    return m_playlistRows.value(row);
  case AlbumsRole:
    return m_albumRows.value(row);
  case ViewAllRole:
    return section.viewAllTarget;
  default:
    return {};
  }
}

void PersonalPlaylistsModel::rebuildRows() {
  m_playlistRows.clear();
  m_albumRows.clear();
  m_playlistRows.reserve(m_sections.size());
  m_albumRows.reserve(m_sections.size());

  for (const PersonalLandingSection &section : m_sections) {
    QVariantList playlists;
    playlists.reserve(section.playlists.size());

    for (const PersonalPlaylist &playlist : section.playlists) {
      QVariantMap object;
      object.insert("id", playlist.id);
      object.insert("uid", playlist.uid);
      object.insert("kind", playlist.kind);
      object.insert("title", playlist.title);
      object.insert("description", playlist.description);
      object.insert("coverUri", playlist.coverUri);
      object.insert("trackCount", playlist.trackCount);
      playlists.append(object);
    }

    QVariantList albums;
    albums.reserve(section.albums.size());

    for (const Album &album : section.albums) {
      QVariantMap object;
      object.insert("albumId", album.id);
      object.insert("title", album.title);
      object.insert("coverUri", album.coverUri);
      object.insert("year", album.year);
      albums.append(object);
    }

    m_playlistRows.append(playlists);
    m_albumRows.append(albums);
  }
}

QHash<int, QByteArray> PersonalPlaylistsModel::roleNames() const {
  return {{TitleRole, "title"},
          {TypeRole, "type"},
          {PlaylistsRole, "playlists"},
          {AlbumsRole, "albums"},
          {ViewAllRole, "viewAll"}};
}

void PersonalPlaylistsModel::setSections(const QList<PersonalLandingSection> &sections) {
  beginResetModel();
  m_sections = sections;
  rebuildRows();
  endResetModel();
}

void PersonalPlaylistsModel::clear() {
  beginResetModel();
  m_sections.clear();
  rebuildRows();
  endResetModel();
}

