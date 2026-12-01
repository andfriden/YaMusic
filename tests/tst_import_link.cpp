#include "../src/Import/ImportPlaylistLink.h"

#include <QtTest>

// Разбор ссылок на плейлисты Spotify, Apple Music и YouTube Music:
// формы с локалью, embed-ссылки, ссылки на видео с list=, отсев чужих ссылок.
class ImportPlaylistLinkTest : public QObject {
  Q_OBJECT

private slots:
  void spotify_data();
  void spotify();

  void appleMusic_data();
  void appleMusic();

  void youtube_data();
  void youtube();

  void rejectsInvalid_data();
  void rejectsInvalid();
};

void ImportPlaylistLinkTest::spotify_data() {
  QTest::addColumn<QString>("link");
  QTest::addColumn<QString>("id");

  QTest::newRow("обычная ссылка")
      << QStringLiteral("https://open.spotify.com/playlist/37i9dQZF1DXcBWIGoYBM5M")
      << QStringLiteral("37i9dQZF1DXcBWIGoYBM5M");
  QTest::newRow("с локалью и query")
      << QStringLiteral("https://open.spotify.com/intl-ru/playlist/"
                        "37i9dQZF1DXcBWIGoYBM5M?si=abc123")
      << QStringLiteral("37i9dQZF1DXcBWIGoYBM5M");
  QTest::newRow("embed") << QStringLiteral("https://open.spotify.com/embed/playlist/"
                                           "37i9dQZF1DXcBWIGoYBM5M?utm_source=generator")
                         << QStringLiteral("37i9dQZF1DXcBWIGoYBM5M");
  QTest::newRow("без схемы") << QStringLiteral("open.spotify.com/playlist/37i9dQZF1DXcBWIGoYBM5M")
                             << QStringLiteral("37i9dQZF1DXcBWIGoYBM5M");
}

void ImportPlaylistLinkTest::spotify() {
  QFETCH(QString, link);
  QFETCH(QString, id);

  const ImportPlaylistLink parsed = ImportPlaylistLink::parse(link);

  QCOMPARE(parsed.source, ImportPlaylistLink::Source::Spotify);
  QCOMPARE(parsed.id, id);
  QCOMPARE(parsed.requestUrl, QStringLiteral("https://open.spotify.com/embed/playlist/") + id);
}

void ImportPlaylistLinkTest::appleMusic_data() {
  QTest::addColumn<QString>("link");
  QTest::addColumn<QString>("id");
  QTest::addColumn<QString>("requestUrl");

  QTest::newRow("страна и slug")
      << QStringLiteral("https://music.apple.com/ru/playlist/плейлист-дня/"
                        "pl.f4d106fed2bd41149aaacabb233eb5eb?l=ru")
      << QStringLiteral("pl.f4d106fed2bd41149aaacabb233eb5eb")
      << QStringLiteral("https://music.apple.com/ru/playlist/%D0%BF%D0%BB%D0%B5%D0%B9%D0%BB"
                        "%D0%B8%D1%81%D1%82-%D0%B4%D0%BD%D1%8F/"
                        "pl.f4d106fed2bd41149aaacabb233eb5eb");
  QTest::newRow("без страны")
      << QStringLiteral("https://music.apple.com/playlist/todays-hits/"
                        "pl.f4d106fed2bd41149aaacabb233eb5eb")
      << QStringLiteral("pl.f4d106fed2bd41149aaacabb233eb5eb")
      << QStringLiteral("https://music.apple.com/us/playlist/todays-hits/"
                        "pl.f4d106fed2bd41149aaacabb233eb5eb");
}

void ImportPlaylistLinkTest::appleMusic() {
  QFETCH(QString, link);
  QFETCH(QString, id);
  QFETCH(QString, requestUrl);

  const ImportPlaylistLink parsed = ImportPlaylistLink::parse(link);

  QCOMPARE(parsed.source, ImportPlaylistLink::Source::AppleMusic);
  QCOMPARE(parsed.id, id);
  QCOMPARE(parsed.requestUrl, requestUrl);
}

void ImportPlaylistLinkTest::youtube_data() {
  QTest::addColumn<QString>("link");
  QTest::addColumn<QString>("id");

  QTest::newRow("music.youtube.com")
      << QStringLiteral("https://music.youtube.com/playlist?list=PLFgquLnL59alCl_2TQvOiD5Vgm1hCaGSI")
      << QStringLiteral("PLFgquLnL59alCl_2TQvOiD5Vgm1hCaGSI");
  QTest::newRow("видео с list")
      << QStringLiteral("https://www.youtube.com/watch?v=dQw4w9WgXcQ&list="
                        "PLFgquLnL59alCl_2TQvOiD5Vgm1hCaGSI")
      << QStringLiteral("PLFgquLnL59alCl_2TQvOiD5Vgm1hCaGSI");
  QTest::newRow("короткая ссылка")
      << QStringLiteral("https://youtu.be/dQw4w9WgXcQ?list=PLFgquLnL59alCl_2TQvOiD5Vgm1hCaGSI")
      << QStringLiteral("PLFgquLnL59alCl_2TQvOiD5Vgm1hCaGSI");
}

void ImportPlaylistLinkTest::youtube() {
  QFETCH(QString, link);
  QFETCH(QString, id);

  const ImportPlaylistLink parsed = ImportPlaylistLink::parse(link);

  QCOMPARE(parsed.source, ImportPlaylistLink::Source::YouTube);
  QCOMPARE(parsed.id, id);
  QCOMPARE(parsed.requestUrl, QStringLiteral("https://music.youtube.com/playlist?list=") + id);
}

void ImportPlaylistLinkTest::rejectsInvalid_data() {
  QTest::addColumn<QString>("link");

  QTest::newRow("пусто") << QString();
  QTest::newRow("яндекс") << QStringLiteral(
      "https://music.yandex.ru/users/and.friden/playlists/1007");
  QTest::newRow("spotify трек")
      << QStringLiteral("https://open.spotify.com/track/4uLU6hMCjMI75M1A2tKUQC");
  QTest::newRow("spotify альбом")
      << QStringLiteral("https://open.spotify.com/album/1ATL5GLyefJaxhQzSPVrLX");
  QTest::newRow("apple альбом")
      << QStringLiteral("https://music.apple.com/ru/album/1989/pl.f4d106fed2bd41149aaacabb233eb5eb");
  QTest::newRow("youtube без list")
      << QStringLiteral("https://www.youtube.com/watch?v=dQw4w9WgXcQ");
  QTest::newRow("посторонний хост") << QStringLiteral("https://example.com/playlist/1234567890");
}

void ImportPlaylistLinkTest::rejectsInvalid() {
  QFETCH(QString, link);

  const ImportPlaylistLink parsed = ImportPlaylistLink::parse(link);

  QCOMPARE(parsed.source, ImportPlaylistLink::Source::Invalid);
  QVERIFY(parsed.requestUrl.isEmpty());
}

QTEST_APPLESS_MAIN(ImportPlaylistLinkTest)

#include "tst_import_link.moc"
