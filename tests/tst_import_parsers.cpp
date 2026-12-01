#include "../src/Import/ImportPageParser.h"

#include <QtTest>

// Разбор сохранённых страниц сервисов: Apple Music и YouTube Music отдают
// треки вместе с HTML, Spotify — только когда страница вообще открылась.
// Фикстуры — обрезанные копии реальных ответов (tests/fixtures).
class ImportPageParserTest : public QObject {
  Q_OBJECT

private slots:
  void parseApple();
  void parseYouTube();
  void detectsSpotifyRegionBlock();
  void rejectsPageWithoutData();
  void rejectsGarbage();
};

namespace {

QByteArray readFixture(const QString &name) {
  QFile file(QStringLiteral(YAMUSIC_FIXTURES_DIR) + QLatin1Char('/') + name);

  if (!file.open(QIODevice::ReadOnly)) return {};

  return file.readAll();
}

} // namespace

void ImportPageParserTest::parseApple() {
  const QByteArray html = readFixture(QStringLiteral("apple_playlist.html"));
  QVERIFY(!html.isEmpty());

  ImportedPlaylist playlist;

  QVERIFY(ImportPageParser::parseAppleMusic(html, playlist));
  QCOMPARE(playlist.source, ImportPlaylistLink::Source::AppleMusic);
  QCOMPARE(playlist.title, QStringLiteral("Today’s Hits"));
  QCOMPARE(playlist.tracks.size(), 3);

  QCOMPARE(playlist.tracks.at(0).title, QStringLiteral("Been By Now"));
  QCOMPARE(playlist.tracks.at(0).artist, QStringLiteral("Morgan Wallen"));
  QCOMPARE(playlist.tracks.at(0).durationMs, 213806);
  QVERIFY(!playlist.tracks.at(0).album.isEmpty());
}

void ImportPageParserTest::parseYouTube() {
  const QByteArray html = readFixture(QStringLiteral("youtube_playlist.html"));
  QVERIFY(!html.isEmpty());

  ImportedPlaylist playlist;

  QVERIFY(ImportPageParser::parseYouTubeMusic(html, playlist));
  QCOMPARE(playlist.source, ImportPlaylistLink::Source::YouTube);
  QCOMPARE(playlist.title, QStringLiteral("Популярные музыкальные клипы"));
  QCOMPARE(playlist.tracks.size(), 2);

  QCOMPARE(playlist.tracks.at(0).title, QStringLiteral("BELLAKEO"));
  QCOMPARE(playlist.tracks.at(0).artist, QStringLiteral("Peso Pluma, Anitta"));
  QCOMPARE(playlist.tracks.at(0).durationMs, 235000);
}

void ImportPageParserTest::detectsSpotifyRegionBlock() {
  const QByteArray html = readFixture(QStringLiteral("spotify_region_block.html"));
  QVERIFY(!html.isEmpty());

  // Сервис ответил 200, но в данных плейлиста нет: страница сообщает 451.
  QVERIFY(ImportPageParser::spotifyUnavailableInRegion(html));

  ImportedPlaylist playlist;
  QVERIFY(!ImportPageParser::parseSpotify(html, playlist));
}

void ImportPageParserTest::rejectsPageWithoutData() {
  const QByteArray html = readFixture(QStringLiteral("spotify_blocked.html"));
  QVERIFY(!html.isEmpty());

  ImportedPlaylist playlist;

  QVERIFY(!ImportPageParser::parseSpotify(html, playlist));
  QVERIFY(playlist.tracks.isEmpty());
}

void ImportPageParserTest::rejectsGarbage() {
  ImportedPlaylist playlist;

  QVERIFY(!ImportPageParser::parseSpotify("<html></html>", playlist));
  QVERIFY(!ImportPageParser::spotifyUnavailableInRegion("<html></html>"));
  QVERIFY(!ImportPageParser::parseAppleMusic("<html></html>", playlist));
  QVERIFY(!ImportPageParser::parseYouTubeMusic("<html></html>", playlist));
}

QTEST_APPLESS_MAIN(ImportPageParserTest)

#include "tst_import_parsers.moc"
