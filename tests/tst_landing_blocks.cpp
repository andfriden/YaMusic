#include "../src/Yandex/Personal/LandingBlocks.h"

#include <QtTest>

// Блоки лендинга: тип секции для скелета и разбор «Новых релизов».
// Оба места уже ломались при смене ответа сервера, поэтому проверяются
// отдельно от сети и QML.
class LandingBlocksTest : public QObject {
  Q_OBJECT

private slots:
  void sectionTypeKnownBlocks();
  void sectionTypeUnknownFallsBack();
  void albumsFromNewReleases();
  void albumsSkipIncompleteEntries();
  void albumsTakeArtistsFromEntry();
};

void LandingBlocksTest::sectionTypeKnownBlocks() {
  QCOMPARE(LandingBlocks::sectionType(QStringLiteral("NEW_RELEASES")),
           QStringLiteral("new-releases"));
  QCOMPARE(LandingBlocks::sectionType(QStringLiteral("EDITORIAL_NEW_RELEASES")),
           QStringLiteral("new-releases"));
  QCOMPARE(LandingBlocks::sectionType(QStringLiteral("PERSONAL_PLAYLISTS")),
           QStringLiteral("personal-playlists"));
  QCOMPARE(LandingBlocks::sectionType(QStringLiteral("NEW_PLAYLISTS")),
           QStringLiteral("new-playlists"));
  QCOMPARE(LandingBlocks::sectionType(QStringLiteral("EDITORIAL_PLAYLISTS")),
           QStringLiteral("playlists"));
  QCOMPARE(LandingBlocks::sectionType(QStringLiteral("RECOMMENDED_PLAYLISTS")),
           QStringLiteral("playlists"));
  QCOMPARE(LandingBlocks::sectionType(QStringLiteral("PODCASTS")),
           QStringLiteral("podcasts"));
  QCOMPARE(LandingBlocks::sectionType(QStringLiteral("PODCASTS_NEW")),
           QStringLiteral("podcasts"));
  QCOMPARE(LandingBlocks::sectionType(QStringLiteral("MIXES_GRID")),
           QStringLiteral("mixes"));
  QCOMPARE(LandingBlocks::sectionType(QStringLiteral("PROMOTIONS")),
           QStringLiteral("promotions"));
}

void LandingBlocksTest::sectionTypeUnknownFallsBack() {
  QCOMPARE(LandingBlocks::sectionType(QStringLiteral("CUSTOM_BLOCK")),
           QStringLiteral("custom-block"));
  QCOMPARE(LandingBlocks::sectionType(QString()), QString());
}

void LandingBlocksTest::albumsFromNewReleases() {
  const QJsonArray entries = QJsonArray::fromVariantList({
      QVariantMap{{QStringLiteral("album"),
                   QVariantMap{{QStringLiteral("id"), 101},
                               {QStringLiteral("title"), QStringLiteral("Первый")},
                               {QStringLiteral("year"), 2026}}}},
      QVariantMap{{QStringLiteral("album"),
                   QVariantMap{{QStringLiteral("id"), 102},
                               {QStringLiteral("title"), QStringLiteral("Второй")},
                               {QStringLiteral("releaseDate"), QStringLiteral("2025-04-01")}}}},
  });

  const QList<Album> albums = LandingBlocks::albumsFromNewReleases(entries);

  QCOMPARE(albums.size(), 2);
  QCOMPARE(albums.at(0).id, QStringLiteral("101"));
  QCOMPARE(albums.at(0).title, QStringLiteral("Первый"));
  QCOMPARE(albums.at(0).year, 2026);
  QCOMPARE(albums.at(1).id, QStringLiteral("102"));
  QCOMPARE(albums.at(1).year, 2025);
}

void LandingBlocksTest::albumsSkipIncompleteEntries() {
  const QJsonArray entries = QJsonArray::fromVariantList({
      QVariantMap{{QStringLiteral("album"), QVariantMap{{QStringLiteral("title"),
                                                         QStringLiteral("Без id")}}}},
      QVariantMap{{QStringLiteral("album"), QVariantMap{{QStringLiteral("id"), 7}}}},
      QVariantMap{{QStringLiteral("track"), QVariantMap{{QStringLiteral("id"), 8}}}},
      QVariantMap{{QStringLiteral("album"), QVariantMap{{QStringLiteral("id"), 9},
                                                        {QStringLiteral("title"),
                                                         QStringLiteral("Нормальный")}}}},
  });

  const QList<Album> albums = LandingBlocks::albumsFromNewReleases(entries);

  QCOMPARE(albums.size(), 1);
  QCOMPARE(albums.at(0).id, QStringLiteral("9"));
}

void LandingBlocksTest::albumsTakeArtistsFromEntry() {
  // У части ответов исполнители лежат рядом с album, а не внутри него.
  const QJsonArray entries = QJsonArray::fromVariantList({
      QVariantMap{
          {QStringLiteral("album"),
           QVariantMap{{QStringLiteral("id"), 55},
                       {QStringLiteral("title"), QStringLiteral("Релиз")}}},
          {QStringLiteral("artists"),
           QVariantList{QVariantMap{{QStringLiteral("id"), 3},
                                    {QStringLiteral("name"), QStringLiteral("Артист")}}}},
      },
  });

  const QList<Album> albums = LandingBlocks::albumsFromNewReleases(entries);

  QCOMPARE(albums.size(), 1);
  QCOMPARE(albums.at(0).artists.size(), 1);
  QCOMPARE(albums.at(0).artists.at(0).name, QStringLiteral("Артист"));
}

QTEST_GUILESS_MAIN(LandingBlocksTest)

#include "tst_landing_blocks.moc"
