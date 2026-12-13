#include "../src/Yandex/Parsers.h"
#include <QJsonObject>
#include <QtTest>

// Разбор альбомов и треков из API: новые поля (version у трека,
// trackCount/description/genre у альбома) должны попадать в структуры.
class ParsersTest : public QObject {
  Q_OBJECT

private slots:
  void parsesTrackVersion();
  void leavesEmptyTrackVersion();
  void parsesAlbumFields();
  void parsesAlbumYearFromReleaseDate();
};

void ParsersTest::parsesTrackVersion() {
  QJsonObject object{
      {QStringLiteral("id"), 1},
      {QStringLiteral("title"), QStringLiteral("Nothing Else Matters")},
      {QStringLiteral("version"), QStringLiteral("Live")},
  };

  const Track track = parseTrack(object);

  QCOMPARE(track.version, QStringLiteral("Live"));
}

void ParsersTest::leavesEmptyTrackVersion() {
  QJsonObject object{
      {QStringLiteral("id"), 2},
      {QStringLiteral("title"), QStringLiteral("Enter Sandman")},
  };

  const Track track = parseTrack(object);

  QVERIFY(track.version.isEmpty());
}

void ParsersTest::parsesAlbumFields() {
  QJsonObject object{
      {QStringLiteral("id"), 42},
      {QStringLiteral("title"), QStringLiteral("Master of Puppets")},
      {QStringLiteral("year"), 1986},
      {QStringLiteral("type"), QStringLiteral("album")},
      {QStringLiteral("trackCount"), 8},
      {QStringLiteral("description"), QStringLiteral("Описание релиза")},
      {QStringLiteral("genre"), QStringLiteral("thrash-metal")},
  };

  const Album album = parseAlbum(object);

  QCOMPARE(album.id, QStringLiteral("42"));
  QCOMPARE(album.year, 1986);
  QCOMPARE(album.type, QStringLiteral("album"));
  QCOMPARE(album.trackCount, 8);
  QCOMPARE(album.description, QStringLiteral("Описание релиза"));
  QCOMPARE(album.genre, QStringLiteral("thrash-metal"));
}

void ParsersTest::parsesAlbumYearFromReleaseDate() {
  QJsonObject object{
      {QStringLiteral("id"), 43},
      {QStringLiteral("title"), QStringLiteral("Ride the Lightning")},
      {QStringLiteral("releaseDate"), QStringLiteral("1984-07-27")},
  };

  const Album album = parseAlbum(object);

  QCOMPARE(album.year, 1984);
}

QTEST_GUILESS_MAIN(ParsersTest)

#include "tst_parsers.moc"