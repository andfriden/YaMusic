#include "../src/Yandex/Personal/LandingBlocks.h"
#include "../src/Yandex/Personal/PersonalLanding.h"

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
  void likesAndHistory();
  void likesAndHistoryHandlesEmptyPayload();
  void parseItemExtractsFields();
  void parseSectionPrefersEntities();
  void parseSectionFallsBackToItems();
  void parsePersonalPlaylistBuildsId();
  void parsePersonalPlaylistUnwrapsNestedData();
  void parsePodcastExtractsFields();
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

void LandingBlocksTest::likesAndHistory() {
  const QJsonObject payload = QJsonObject::fromVariantMap({
      {QStringLiteral("favorites"),
       QVariantMap{{QStringLiteral("title"), QStringLiteral("Любимое")},
                   {QStringLiteral("count"), 42},
                   {QStringLiteral("trackCovers"),
                    QVariantList{QVariantMap{
                        {QStringLiteral("uri"), QStringLiteral("avatars/likes")}}}}}},
      {QStringLiteral("history"),
       QVariantMap{
           {QStringLiteral("title"), QStringLiteral("Недавнее")},
           {QStringLiteral("subtitleElements"),
            QVariantList{QStringLiteral("12 треков"), QStringLiteral("сегодня")}},
           {QStringLiteral("trackCovers"),
            QVariantList{QVariantMap{
                {QStringLiteral("uri"), QStringLiteral("avatars/history")}}}}}},
  });

  const PersonalLandingSection section =
      LandingBlocks::likesAndHistorySection(QStringLiteral("likes-block"), payload);

  QCOMPARE(section.id, QStringLiteral("likes-block"));
  QCOMPARE(section.type, QStringLiteral("likes-and-history"));
  QCOMPARE(section.title, QStringLiteral("Ваша музыка"));
  QCOMPARE(section.playlists.size(), 2);

  const PersonalPlaylist &likes = section.playlists.at(0);
  QCOMPARE(likes.id, QStringLiteral("likes"));
  QCOMPARE(likes.title, QStringLiteral("Любимое"));
  QCOMPARE(likes.coverUri, QStringLiteral("avatars/likes"));
  QCOMPARE(likes.description, QStringLiteral("Треков: 42"));
  QCOMPARE(likes.trackCount, 42);
  QVERIFY(likes.uid.isEmpty());
  QCOMPARE(likes.kind, 0);

  const PersonalPlaylist &history = section.playlists.at(1);
  QCOMPARE(history.id, QStringLiteral("history"));
  QCOMPARE(history.title, QStringLiteral("Недавнее"));
  QCOMPARE(history.coverUri, QStringLiteral("avatars/history"));
  QCOMPARE(history.description, QStringLiteral("12 треков, сегодня"));
  QVERIFY(history.uid.isEmpty());
  QCOMPARE(history.kind, 0);
}

void LandingBlocksTest::likesAndHistoryHandlesEmptyPayload() {
  const PersonalLandingSection section =
      LandingBlocks::likesAndHistorySection(QStringLiteral("empty"), QJsonObject());

  QCOMPARE(section.type, QStringLiteral("likes-and-history"));
  QCOMPARE(section.title, QStringLiteral("Ваша музыка"));
  QVERIFY(section.playlists.isEmpty());
}


void LandingBlocksTest::parseItemExtractsFields() {
  const QJsonObject object = QJsonObject::fromVariantMap({
      {QStringLiteral("id"), QStringLiteral("item-1")},
      {QStringLiteral("type"), QStringLiteral("playlist")},
      {QStringLiteral("data"),
       QVariantMap{{QStringLiteral("title"), QStringLiteral("Название")}}},
  });

  const PersonalLandingItem item = LandingBlocks::parseItem(object);

  QCOMPARE(item.id, QStringLiteral("item-1"));
  QCOMPARE(item.type, QStringLiteral("playlist"));
  QCOMPARE(item.data.value(QStringLiteral("title")).toString(),
           QStringLiteral("Название"));
}

void LandingBlocksTest::parseSectionPrefersEntities() {
  const QJsonObject entity = QJsonObject::fromVariantMap({
      {QStringLiteral("id"), QStringLiteral("e-1")},
      {QStringLiteral("type"), QStringLiteral("playlist")},
  });
  const QJsonObject item = QJsonObject::fromVariantMap({
      {QStringLiteral("id"), QStringLiteral("i-1")},
      {QStringLiteral("type"), QStringLiteral("playlist")},
  });

  const QJsonObject object = QJsonObject::fromVariantMap({
      {QStringLiteral("id"), QStringLiteral("block")},
      {QStringLiteral("title"), QStringLiteral("Блок")},
      {QStringLiteral("type"), QStringLiteral("playlists")},
      {QStringLiteral("typeForFrom"), QStringLiteral("from")},
      {QStringLiteral("description"), QStringLiteral("Описание")},
      {QStringLiteral("viewAllAction"),
       QVariantMap{{QStringLiteral("weblink"), QStringLiteral("  /tag/rock  ")}}},
      {QStringLiteral("entities"), QVariantList{entity}},
      {QStringLiteral("items"), QVariantList{item}},
  });

  const PersonalLandingSection section = LandingBlocks::parseSection(object);

  QCOMPARE(section.id, QStringLiteral("block"));
  QCOMPARE(section.title, QStringLiteral("Блок"));
  QCOMPARE(section.type, QStringLiteral("playlists"));
  QCOMPARE(section.typeForFrom, QStringLiteral("from"));
  QCOMPARE(section.description, QStringLiteral("Описание"));
  QCOMPARE(section.viewAllTarget, QStringLiteral("/tag/rock"));
  QCOMPARE(section.items.size(), 1);
  QCOMPARE(section.items.first().id, QStringLiteral("e-1"));
}

void LandingBlocksTest::parseSectionFallsBackToItems() {
  const QJsonObject item = QJsonObject::fromVariantMap({
      {QStringLiteral("id"), QStringLiteral("i-1")},
      {QStringLiteral("type"), QStringLiteral("playlist")},
  });

  const QJsonObject object = QJsonObject::fromVariantMap({
      {QStringLiteral("id"), QStringLiteral("block")},
      {QStringLiteral("items"), QVariantList{item, QStringLiteral("мусор")}},
  });

  const PersonalLandingSection section = LandingBlocks::parseSection(object);

  QCOMPARE(section.items.size(), 1);
  QCOMPARE(section.items.first().id, QStringLiteral("i-1"));
  QVERIFY(section.viewAllTarget.isEmpty());
}

void LandingBlocksTest::parsePersonalPlaylistBuildsId() {
  PersonalLandingItem item;
  item.id = QStringLiteral("item-id");
  item.data = QJsonObject::fromVariantMap({
      {QStringLiteral("title"), QStringLiteral("Плейлист")},
      {QStringLiteral("description"), QStringLiteral("Описание")},
      {QStringLiteral("trackCount"), 12},
      {QStringLiteral("kind"), 1234},
      {QStringLiteral("uid"), 3},
      {QStringLiteral("cover"),
       QVariantMap{{QStringLiteral("uri"), QStringLiteral("avatars/cover")}}},
  });

  const PersonalPlaylist playlist = LandingBlocks::parsePersonalPlaylist(item);

  QCOMPARE(playlist.uid, QStringLiteral("3"));
  QCOMPARE(playlist.kind, 1234);
  QCOMPARE(playlist.id, QStringLiteral("3:1234"));
  QCOMPARE(playlist.title, QStringLiteral("Плейлист"));
  QCOMPARE(playlist.trackCount, 12);
  QCOMPARE(playlist.coverUri, QStringLiteral("avatars/cover"));
}

void LandingBlocksTest::parsePersonalPlaylistUnwrapsNestedData() {
  PersonalLandingItem item;
  item.id = QStringLiteral("special");
  item.data = QJsonObject::fromVariantMap({
      {QStringLiteral("data"),
       QVariantMap{{QStringLiteral("playlist"),
                    QVariantMap{{QStringLiteral("title"), QStringLiteral("Вложенный")},
                                {QStringLiteral("coverUri"),
                                 QStringLiteral("avatars/nested")}}}}},
  });

  const PersonalPlaylist playlist = LandingBlocks::parsePersonalPlaylist(item);

  QCOMPARE(playlist.title, QStringLiteral("Вложенный"));
  QCOMPARE(playlist.coverUri, QStringLiteral("avatars/nested"));
  QVERIFY(playlist.uid.isEmpty());
  QCOMPARE(playlist.id, QStringLiteral("special"));
}

void LandingBlocksTest::parsePodcastExtractsFields() {
  const QJsonObject object = QJsonObject::fromVariantMap({
      {QStringLiteral("data"),
       QVariantMap{{QStringLiteral("id"), 777},
                   {QStringLiteral("title"), QStringLiteral("Подкаст")},
                   {QStringLiteral("description"), QStringLiteral("Описание")},
                   {QStringLiteral("coverUri"), QStringLiteral("avatars/podcast")}}},
  });

  const Podcast podcast = LandingBlocks::parsePodcast(object);

  QCOMPARE(podcast.id, QStringLiteral("777"));
  QCOMPARE(podcast.title, QStringLiteral("Подкаст"));
  QCOMPARE(podcast.description, QStringLiteral("Описание"));
  QCOMPARE(podcast.coverUri, QStringLiteral("avatars/podcast"));
}

QTEST_GUILESS_MAIN(LandingBlocksTest)

#include "tst_landing_blocks.moc"
