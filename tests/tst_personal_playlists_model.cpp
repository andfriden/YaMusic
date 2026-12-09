#include "../src/Models/Personal/PersonalPlaylistsModel.h"

#include <QtTest>

// Модель личных плейлистов: роли секций и готовые списки playlists/albums.
// Раньше оба списка собирались заново на каждое чтение роли, поэтому
// проверяем и содержимое, и стабильность между запросами.
class PersonalPlaylistsModelTest : public QObject {
  Q_OBJECT

private slots:
  void emptyModel();
  void sectionRoles();
  void playlistsRole();
  void albumsRole();
  void replacingSectionsUpdatesRows();
  void clearResetsRows();
  void rolesStayStableAcrossReads();
};

namespace {

PersonalLandingSection makeSection() {
  PersonalLandingSection section;
  section.id = QStringLiteral("personal");
  section.title = QStringLiteral("Ваша музыка");
  section.type = QStringLiteral("personal-playlists");
  section.viewAllTarget = QStringLiteral("/tag/love");

  PersonalPlaylist playlist;
  playlist.id = QStringLiteral("3:1234");
  playlist.uid = QStringLiteral("3");
  playlist.kind = 1234;
  playlist.title = QStringLiteral("Плейлист");
  playlist.description = QStringLiteral("Описание");
  playlist.coverUri = QStringLiteral("avatars/playlist");
  playlist.trackCount = 7;
  section.playlists.append(playlist);

  Album album;
  album.id = QStringLiteral("555");
  album.title = QStringLiteral("Альбом");
  album.coverUri = QStringLiteral("avatars/album");
  album.year = 2024;
  section.albums.append(album);

  return section;
}

} // namespace

void PersonalPlaylistsModelTest::emptyModel() {
  PersonalPlaylistsModel model;

  QCOMPARE(model.rowCount(), 0);
  QVERIFY(!model.data(model.index(0, 0), PersonalPlaylistsModel::TitleRole).isValid());
}

void PersonalPlaylistsModelTest::sectionRoles() {
  PersonalPlaylistsModel model;
  model.setSections({makeSection()});

  const QModelIndex index = model.index(0, 0);

  QCOMPARE(model.rowCount(), 1);
  QCOMPARE(model.data(index, PersonalPlaylistsModel::TitleRole).toString(),
           QStringLiteral("Ваша музыка"));
  QCOMPARE(model.data(index, PersonalPlaylistsModel::TypeRole).toString(),
           QStringLiteral("personal-playlists"));
  QCOMPARE(model.data(index, PersonalPlaylistsModel::ViewAllRole).toString(),
           QStringLiteral("/tag/love"));
}

void PersonalPlaylistsModelTest::playlistsRole() {
  PersonalPlaylistsModel model;
  model.setSections({makeSection()});

  const QVariantList playlists =
      model.data(model.index(0, 0), PersonalPlaylistsModel::PlaylistsRole).toList();

  QCOMPARE(playlists.size(), 1);

  const QVariantMap playlist = playlists.first().toMap();
  QCOMPARE(playlist.value(QStringLiteral("id")).toString(), QStringLiteral("3:1234"));
  QCOMPARE(playlist.value(QStringLiteral("uid")).toString(), QStringLiteral("3"));
  QCOMPARE(playlist.value(QStringLiteral("kind")).toInt(), 1234);
  QCOMPARE(playlist.value(QStringLiteral("title")).toString(), QStringLiteral("Плейлист"));
  QCOMPARE(playlist.value(QStringLiteral("description")).toString(), QStringLiteral("Описание"));
  QCOMPARE(playlist.value(QStringLiteral("coverUri")).toString(), QStringLiteral("avatars/playlist"));
  QCOMPARE(playlist.value(QStringLiteral("trackCount")).toInt(), 7);
}

void PersonalPlaylistsModelTest::albumsRole() {
  PersonalPlaylistsModel model;
  model.setSections({makeSection()});

  const QVariantList albums =
      model.data(model.index(0, 0), PersonalPlaylistsModel::AlbumsRole).toList();

  QCOMPARE(albums.size(), 1);

  const QVariantMap album = albums.first().toMap();
  QCOMPARE(album.value(QStringLiteral("albumId")).toString(), QStringLiteral("555"));
  QCOMPARE(album.value(QStringLiteral("title")).toString(), QStringLiteral("Альбом"));
  QCOMPARE(album.value(QStringLiteral("coverUri")).toString(), QStringLiteral("avatars/album"));
  QCOMPARE(album.value(QStringLiteral("year")).toInt(), 2024);
}

void PersonalPlaylistsModelTest::replacingSectionsUpdatesRows() {
  PersonalPlaylistsModel model;
  model.setSections({makeSection(), makeSection()});
  QCOMPARE(model.rowCount(), 2);

  PersonalLandingSection empty;
  empty.id = QStringLiteral("empty");
  model.setSections({empty});

  QCOMPARE(model.rowCount(), 1);
  QCOMPARE(model.data(model.index(0, 0), PersonalPlaylistsModel::TitleRole).toString(),
           QString());
  QVERIFY(model.data(model.index(0, 0), PersonalPlaylistsModel::PlaylistsRole)
              .toList()
              .isEmpty());
}

void PersonalPlaylistsModelTest::clearResetsRows() {
  PersonalPlaylistsModel model;
  model.setSections({makeSection()});
  model.clear();

  QCOMPARE(model.rowCount(), 0);
  QVERIFY(!model.data(model.index(0, 0), PersonalPlaylistsModel::PlaylistsRole).isValid());
}

void PersonalPlaylistsModelTest::rolesStayStableAcrossReads() {
  PersonalPlaylistsModel model;
  model.setSections({makeSection()});

  const QModelIndex index = model.index(0, 0);
  const QVariantList first =
      model.data(index, PersonalPlaylistsModel::PlaylistsRole).toList();
  const QVariantList second =
      model.data(index, PersonalPlaylistsModel::PlaylistsRole).toList();

  QCOMPARE(first, second);
}

QTEST_MAIN(PersonalPlaylistsModelTest)

#include "tst_personal_playlists_model.moc"
