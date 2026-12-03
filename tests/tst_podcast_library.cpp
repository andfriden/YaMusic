#include "../src/Core/PodcastsController.h"
#include "../src/Yandex/Auth/YandexAuth.h"
#include "../src/Yandex/Auth/YandexTokenStorage.h"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrlQuery>
#include <QtTest>
#include <cstring>

namespace {
QJsonObject album(int id) {
  return {{"type", "album"},
          {"album", QJsonObject{{"id", id},
                                {"title", QString("Podcast %1").arg(id)},
                                {"type", "podcast"},
                                {"coverUri", "covers/%%"}}}};
}
QJsonObject track(int id, bool available = true) {
  return {{"id", QString::number(id)},
          {"title", QString("Episode %1").arg(id)},
          {"available", available},
          {"durationMs", 120000},
          {"albums",
           QJsonArray{QJsonObject{
               {"id", 100}, {"title", "Podcast"}, {"coverUri", "album/%%"}}}}};
}
QJsonObject shelf(const QJsonArray &items, int page = 0, int perPage = 50, int total = -1) {
  return {{"entities", items},
          {"pager",
           QJsonObject{{"page", page},
                       {"perPage", perPage},
                       {"total", total < 0 ? int(items.size()) : total}}}};
}
QJsonObject playlist(const QJsonArray &tracks, int count = -1) {
  return {{"uid", 123},
          {"kind", 456},
          {"trackCount", count < 0 ? int(tracks.size()) : count},
          {"tracks", tracks}};
}
QJsonObject episodes(const QJsonObject &list) {
  return {{"blocks", QJsonArray{QJsonObject{
              {"type", "new-episodes"},
              {"entities", QJsonArray{QJsonObject{{"type", "playlist"},
                                                  {"playlist", list},
                                                  {"track", track(999)}}}}}}}};
}
QJsonObject searchPage(const QJsonArray &items, int page = 0, int total = -1, int perPage = 10) {
  return {{"type", "podcast"},
          {"page", page},
          {"perPage", perPage},
          {"podcasts", QJsonObject{{"total", total < 0 ? int(items.size()) : total},
                                   {"perPage", perPage},
                                   {"results", items}}}};
}

class Reply : public QNetworkReply {
public:
  explicit Reply(QObject *parent) : QNetworkReply(parent) {
    open(QIODevice::ReadOnly);
  }
  void abort() override {
    setError(OperationCanceledError, "cancelled");
    setFinished(true);
    emit finished();
  }
  void finish(const QJsonObject &result, int status = 200) {
    finishRaw(QJsonDocument(QJsonObject{{"result", result}}).toJson(), status);
  }
  void finishRaw(const QByteArray &data, int status = 200) {
    m_data = data;
    setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
    if (status != 200) setError(ContentAccessDenied, "test failure");
    setFinished(true);
    emit readyRead();
    emit finished();
  }
  qint64 bytesAvailable() const override {
    return m_data.size() - m_pos + QNetworkReply::bytesAvailable();
  }

protected:
  qint64 readData(char *dest, qint64 size) override {
    const auto count = qMin(size, m_data.size() - m_pos);
    if (count <= 0) return -1;
    std::memcpy(dest, m_data.constData() + m_pos, size_t(count));
    m_pos += count;
    return count;
  }

private:
  QByteArray m_data;
  qint64 m_pos = 0;
};

class Controller : public PodcastsController {
public:
  explicit Controller(YandexAuth *auth) : PodcastsController(auth) {}
  QList<Reply *> replies;
  QStringList paths;

protected:
  QNetworkReply *get(const QString &path) override {
    paths.append(path);
    auto reply = new Reply(this);
    replies.append(reply);
    return reply;
  }
};
} // namespace

class PodcastLibraryTest : public QObject {
  Q_OBJECT
private slots:
  void searchParserFiltersBooksAndHandlesEmptyResponse() {
    const QJsonObject podcast = album(1).value("album").toObject();
    QJsonObject book = album(2).value("album").toObject();
    book.insert("type", "audiobook");
    const auto parsed = Podcasts::parseSearch(searchPage({podcast, book, podcast}, 0, 30, 3), 0);
    QVERIFY(parsed.valid);
    QCOMPARE(parsed.items.size(), 1);
    QCOMPARE(parsed.items[0].toMap().value("id").toString(), "1");
    QCOMPARE(parsed.nextPage, 1); // Pagination uses the unfiltered server count.
    const auto onlyBooks = Podcasts::parseSearch(searchPage({book}, 0, 2, 1), 0);
    QVERIFY(onlyBooks.valid);
    QVERIFY(onlyBooks.items.isEmpty());
    QCOMPARE(onlyBooks.nextPage, 1);
    const auto empty =
        Podcasts::parseSearch(QJsonObject{{"type", "podcast"}, {"page", 0}, {"perPage", 10}}, 0);
    QVERIFY(empty.valid);
    QVERIFY(empty.items.isEmpty());
    QCOMPARE(empty.nextPage, -1);
    QVERIFY(!Podcasts::parseSearch({}, 0).valid);
    QVERIFY(!Podcasts::parseSearch(searchPage({podcast}, 0), 1).valid);
    QVERIFY(!Podcasts::parseSearch(searchPage({}, 0, 30), 0).valid);
  }
  void searchPaginationRetryAndOpen() {
    YandexAuth auth;
    QVERIFY(auth.setToken("test-only-token"));
    Controller c(&auth);
    c.search("  C++ & история? #  ");
    QCOMPARE(c.searchQuery(), "C++ & история? #");
    const QUrlQuery query{QUrl(c.paths.last())};
    QCOMPARE(query.queryItemValue("text", QUrl::FullyDecoded), c.searchQuery());
    QCOMPARE(query.queryItemValue("type"), "podcast");
    QVERIFY(c.searching());
    c.replies[0]->finish(searchPage({album(1).value("album")}, 0, 3, 1));
    QVERIFY(c.hasMoreSearch());
    c.loadMoreSearch();
    c.loadMoreSearch();
    QCOMPARE(c.paths.size(), 2);
    c.replies[1]->finish({}, 503);
    QVERIFY(!c.searchError().isEmpty());
    QCOMPARE(c.searchResults().size(), 1);
    QVERIFY(c.hasMoreSearch());
    c.loadMoreSearch();
    QCOMPARE(c.paths[1], c.paths[2]);
    c.replies[2]->finish(
        searchPage({album(1).value("album"), album(2).value("album")}, 1, 3, 1));
    QCOMPARE(c.searchResults().size(), 2);
    QVERIFY(c.searchError().isEmpty());
    c.loadMoreSearch();
    c.replies[3]->finish(searchPage({album(3).value("album")}, 2, 3, 1));
    QVERIFY(!c.hasMoreSearch());
    QSignalSpy opened(&c, &PodcastsController::albumRequested);
    c.openSearchResult(1);
    QCOMPARE(opened[0][0].toString(), "2");
    c.openSearchResult(-1);
    c.openSearchResult(99);
    QCOMPARE(opened.count(), 1);
  }
  void searchReplacesCancelsAndClears() {
    YandexAuth auth;
    QVERIFY(auth.setToken("test-only-token"));
    Controller c(&auth);
    c.search("old");
    Reply *old = c.replies[0];
    c.search("new");
    c.replies[1]->finish(searchPage({album(2).value("album")}));
    old->finish(searchPage({album(1).value("album")}));
    QCOMPARE(c.searchResults().size(), 1);
    QCOMPARE(c.searchResults()[0].toMap().value("id").toString(), "2");
    c.search("pending");
    Reply *pending = c.replies[2];
    c.search("  ");
    pending->finish(searchPage({album(3).value("album")}));
    QVERIFY(c.searchQuery().isEmpty());
    QVERIFY(c.searchResults().isEmpty());
    QVERIFY(!c.searching());
    QVERIFY(!c.hasMoreSearch());
    c.search("another");
    Reply *beforeLogout = c.replies[3];
    QVERIFY(auth.clearToken());
    beforeLogout->finish(searchPage({album(4).value("album")}));
    QVERIFY(c.searchQuery().isEmpty());
    QVERIFY(c.searchResults().isEmpty());
    c.search("unauthorized");
    QCOMPARE(c.paths.size(), 4);
    QVERIFY(!c.searchError().isEmpty());
  }
  void shelfIncludesSavedEpisodesAndDeduplicates() {
    const auto page = Podcasts::parseShelf(
        shelf({album(1), album(1), QJsonObject{{"type", "track"}, {"track", track(2)}},
               QJsonObject{{"type", "unknown"}}, album(3)}),
        0);
    QVERIFY(page.valid);
    QCOMPARE(page.items.size(), 3);
    QCOMPARE(page.items[0].data.value("id").toString(), "1");
    QCOMPARE(page.items[1].data.value("kind").toString(), "track");
    QCOMPARE(page.items[1].track.id, "2");
    QCOMPARE(page.items[1].data.value("coverUri").toString(), "album/%%");
    QCOMPARE(page.nextPage, -1);
  }
  void shelfPagination() {
    QCOMPARE(Podcasts::parseShelf(shelf({album(1)}, 0, 1, 2), 0).nextPage, 1);
    QCOMPARE(Podcasts::parseShelf(shelf({album(2)}, 1, 1, 2), 1).nextPage, -1);
    QVERIFY(!Podcasts::parseShelf(shelf({album(1)}, 0, 1, 2), 1).valid);
    QVERIFY(!Podcasts::parseShelf(shelf({}, 0, 1, 2), 0).valid);
    QVERIFY(!Podcasts::parseShelf({}, 0).valid);
    QVERIFY(Podcasts::parseShelf(shelf({}, 0, 0, 0), 0).valid);
  }
  void episodesUsePlaylistNotLastPlayedTrack() {
    const auto page = Podcasts::parseEpisodes(episodes(playlist(
        {QJsonObject{{"track", track(1)}}, QJsonObject{{"track", track(2, false)}},
         QJsonObject{{"track", track(1)}}})));
    QVERIFY(page.valid);
    QVERIFY(page.playlistPath.isEmpty());
    QCOMPARE(page.tracks.size(), 2);
    QCOMPARE(page.tracks[0].id, "1");
    QVERIFY(!page.tracks[1].available);
  }
  void incompletePlaylistRequiresFullFetch() {
    const auto page = Podcasts::parseEpisodes(episodes(playlist({track(1)}, 5)));
    QVERIFY(page.valid);
    QCOMPARE(page.playlistPath, "/users/123/playlists/456");
    auto summary = playlist({});
    summary.remove("tracks");
    QCOMPARE(Podcasts::parseEpisodes(episodes(summary)).playlistPath,
             "/users/123/playlists/456");
    summary.insert("uid", "../bad");
    QVERIFY(!Podcasts::parseEpisodes(episodes(summary)).valid);
    QVERIFY(!Podcasts::parseEpisodes({}).valid);
    QVERIFY(Podcasts::parseEpisodes(QJsonObject{{"blocks", QJsonArray{}}}).valid);
  }
  void pagedRefreshAndPlayback() {
    YandexAuth auth;
    QVERIFY(auth.setToken("test-only-token"));
    Controller c(&auth);
    QSignalSpy shelfChanged(&c, &PodcastsController::shelfChanged);
    c.refresh();
    c.refresh();
    QCOMPARE(c.paths.size(), 2);
    c.replies[0]->finish(shelf({album(1)}, 0, 1, 2));
    QVERIFY(c.loadingShelf());
    QVERIFY(c.shelf().isEmpty());
    QVERIFY(c.paths.last().contains("page=1"));
    c.replies[2]->finish(shelf({album(2)}, 1, 1, 2));
    QCOMPARE(c.shelf().size(), 2);
    QCOMPARE(shelfChanged.count(), 1);
    QVERIFY(!c.loadingShelf());
    c.replies[1]->finish(episodes(playlist({track(1), track(2, false), track(3)})));
    QVERIFY(!c.loadingEpisodes());
    QCOMPARE(c.episodes().size(), 3);
    QSignalSpy opened(&c, &PodcastsController::albumRequested);
    c.openShelfItem(1);
    QCOMPARE(opened.count(), 1);
    QCOMPARE(opened[0][0].toString(), "2");
    QList<Track> queue;
    int index = -1;
    connect(&c, &PodcastsController::playRequested, this,
            [&](const QList<Track> &items, int selected, const QString &) {
              queue = items;
              index = selected;
            });
    c.playEpisode(2);
    QCOMPARE(queue.size(), 2);
    QCOMPARE(index, 1);
    QCOMPARE(queue[index].id, "3");
    QSignalSpy error(&c, &PodcastsController::statusChanged);
    c.playEpisode(1);
    QCOMPARE(error.count(), 1);
    c.playEpisode(99);
    QCOMPARE(error.count(), 1);
  }
  void fullPlaylistFallback() {
    YandexAuth auth;
    QVERIFY(auth.setToken("test-only-token"));
    Controller c(&auth);
    c.refresh();
    c.replies[0]->finish(shelf({}));
    c.replies[1]->finish(episodes(playlist({track(1)}, 2)));
    QVERIFY(c.loadingEpisodes());
    QCOMPARE(c.paths.last(), "/users/123/playlists/456");
    c.replies[2]->finish(playlist({track(1), track(2)}));
    QCOMPARE(c.episodes().size(), 2);
    QVERIFY(!c.loadingEpisodes());
  }
  void independentErrorsAndRetry() {
    YandexAuth auth;
    QVERIFY(auth.setToken("test-only-token"));
    Controller c(&auth);
    c.refresh();
    c.replies[0]->finish({}, 403);
    c.replies[1]->finish(episodes(playlist({track(1)})));
    QVERIFY(!c.shelfError().isEmpty());
    QVERIFY(c.episodesError().isEmpty());
    QCOMPARE(c.episodes().size(), 1);
    c.refresh();
    c.replies[2]->finish(shelf({album(1)}));
    c.replies[3]->finishRaw("not-json");
    QVERIFY(c.shelfError().isEmpty());
    QVERIFY(!c.episodesError().isEmpty());
    QCOMPARE(c.episodes().size(), 1); // Keep last successful data on transient failure.
  }
  void accountChangeCancelsOldResponses() {
    YandexAuth auth;
    QVERIFY(auth.setToken("account-one"));
    Controller c(&auth);
    c.refresh();
    c.replies[0]->finish(shelf({album(1)}));
    c.replies[1]->finish(episodes(playlist({track(1)})));
    c.refresh();
    auto oldShelf = c.replies[2];
    auto oldEpisodes = c.replies[3];
    QVERIFY(auth.setToken("account-two"));
    QVERIFY(c.shelf().isEmpty());
    QVERIFY(c.episodes().isEmpty());
    QCOMPARE(c.paths.size(), 6);
    oldShelf->finish(shelf({album(99)}));
    oldEpisodes->finish(episodes(playlist({track(99)})));
    QVERIFY(c.shelf().isEmpty());
    c.replies[4]->finish(shelf({album(2)}));
    c.replies[5]->finish(episodes(playlist({track(2)})));
    QCOMPARE(c.shelf()[0].toMap().value("id").toString(), "2");
    QVERIFY(auth.clearToken());
    QVERIFY(c.shelf().isEmpty());
    QVERIFY(c.episodes().isEmpty());
    QVERIFY(!c.loadingShelf());
    QVERIFY(!c.shelfError().isEmpty());
  }
};

int main(int argc, char **argv) {
  QTemporaryDir config;
  if (!config.isValid()) return 1;
  qputenv("XDG_CONFIG_HOME", config.path().toUtf8());
  qunsetenv("YANDEX_MUSIC_TOKEN");
  QCoreApplication app(argc, argv);
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, config.path());
  // Тесты не должны читать и тем более стирать токен из настоящих
  // настроек: YandexTokenStorage иначе чистит домены macOS Preferences.
  YandexTokenStorage::setTestMode(true);
  PodcastLibraryTest test;
  return QTest::qExec(&test, argc, argv);
}
#include "tst_podcast_library.moc"
