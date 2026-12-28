#include "../src/Download/DownloadPaths.h"
#include "../src/Models/Track.h"
#include "../src/Offline/ConnectivityMonitor.h"
#include "../src/Offline/OutboxService.h"

#include <QFileInfo>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

namespace {

Track makeTrack(const QString &id, const QString &title, const QString &artist,
                const QString &album) {
  Track track;
  track.id = id;
  track.title = title;
  track.available = true;

  if (!artist.isEmpty()) {
    Artist artistValue;
    artistValue.name = artist;
    track.artists.append(artistValue);
  }

  if (!album.isEmpty()) {
    Album albumValue;
    albumValue.title = album;
    track.albums.append(albumValue);
  }

  return track;
}

QJsonObject likePayload(const QString &trackId) {
  QJsonObject payload;
  payload.insert(QStringLiteral("trackId"), trackId);
  return payload;
}

OutboxCallback successCallback() {
  return [](OutboxResult, const QString &) {};
}

} // namespace

class OfflineTest : public QObject {
  Q_OBJECT

private slots:
  void downloadPathsExtensionForCodec();
  void downloadPathsDefaultDirectory();
  void downloadPathsSanitizeFileName();
  void downloadPathsBuildLayouts();
  void downloadPathsNormalizeCoverUri();
  void connectivityMonitorOverride();
  void outboxOfflineLikeAndPlayThenOnline();
  void outboxPersistsAcrossRestart();
  void outboxRetryableErrorsRepeatUntilFailed();
  void outboxConflictWaitsForManualRetry();
  void outboxPlayReportJsonRoundTrip();
};

void OfflineTest::downloadPathsExtensionForCodec() {
  QCOMPARE(DownloadPaths::defaultLayout(), QStringLiteral("flat"));
  QVERIFY(DownloadPaths::availableLayouts().contains(QStringLiteral("flat")));
  QVERIFY(DownloadPaths::availableLayouts().contains(QStringLiteral("artist_album")));
  QVERIFY(DownloadPaths::availableLayouts().contains(QStringLiteral("album")));
  QVERIFY(DownloadPaths::availableLayouts().contains(QStringLiteral("playlist")));

  QCOMPARE(DownloadPaths::extensionForCodec(QStringLiteral("mp3")), QStringLiteral("mp3"));
  QCOMPARE(DownloadPaths::extensionForCodec(QStringLiteral("MP3")), QStringLiteral("mp3"));
  QCOMPARE(DownloadPaths::extensionForCodec(QStringLiteral("aac")), QStringLiteral("m4a"));
  QCOMPARE(DownloadPaths::extensionForCodec(QStringLiteral("he-aac")), QStringLiteral("m4a"));
  QCOMPARE(DownloadPaths::extensionForCodec(QStringLiteral("flac")), QStringLiteral("flac"));
  QCOMPARE(DownloadPaths::extensionForCodec(QStringLiteral("opus")), QStringLiteral("ogg"));
  QCOMPARE(DownloadPaths::extensionForCodec(QStringLiteral("unknown")), QStringLiteral("mp3"));
}

void OfflineTest::downloadPathsDefaultDirectory() {
  const QString directory = DownloadPaths::defaultDirectory();
  QCOMPARE(QFileInfo(directory).fileName(), QStringLiteral("YaMusic"));
  QVERIFY(!directory.contains(QStringLiteral("/../")));
}

void OfflineTest::downloadPathsSanitizeFileName() {
  QCOMPARE(DownloadPaths::sanitizeFileNamePart(QStringLiteral("Artist")), QStringLiteral("Artist"));
  QCOMPARE(DownloadPaths::sanitizeFileNamePart(QStringLiteral("a/b\\c:d")),
           QStringLiteral("a b c d"));
  QCOMPARE(DownloadPaths::sanitizeFileNamePart(QStringLiteral("  spaced   name  ")),
           QStringLiteral("spaced name"));
  QCOMPARE(DownloadPaths::sanitizeFileNamePart(QStringLiteral("name...")),
           QStringLiteral("name"));
}

void OfflineTest::downloadPathsBuildLayouts() {
  const QString base = QDir::tempPath() + QStringLiteral("/yamusic-tests-downloads");
  const Track track = makeTrack(QStringLiteral("1"), QStringLiteral("Song"),
                                QStringLiteral("Artist"), QStringLiteral("Album"));

  QCOMPARE(DownloadPaths::buildDirectory(base, QStringLiteral("flat"), track, QStringLiteral("PL")),
           QDir::cleanPath(base));
  QCOMPARE(DownloadPaths::buildDirectory(base, QStringLiteral("artist_album"), track,
                                         QStringLiteral("PL")),
           QDir::cleanPath(base + QStringLiteral("/Artist/Album")));
  QCOMPARE(DownloadPaths::buildDirectory(base, QStringLiteral("album"), track,
                                         QStringLiteral("PL")),
           QDir::cleanPath(base + QStringLiteral("/Album")));
  QCOMPARE(DownloadPaths::buildDirectory(base, QStringLiteral("playlist"), track,
                                         QStringLiteral("My Playlist")),
           QDir::cleanPath(base + QStringLiteral("/My Playlist")));

  QCOMPARE(DownloadPaths::buildFilePath(base, QStringLiteral("flat"), track, QString(), 
                                        QStringLiteral("mp3")),
           QDir::cleanPath(base) + QStringLiteral("/Artist - Song.mp3"));
  QCOMPARE(DownloadPaths::buildFilePath(base, QStringLiteral("artist_album"), track, QString(),
                                        QStringLiteral("flac")),
           QDir::cleanPath(base + QStringLiteral("/Artist/Album")) +
               QStringLiteral("/Artist - Song.flac"));

  const Track untitled = makeTrack(QStringLiteral("2"), QString(), QString(), QString());
  const QString untitledPath =
      DownloadPaths::buildFilePath(base, QStringLiteral("flat"), untitled, QString(),
                                   QStringLiteral("mp3"));
  QVERIFY(untitledPath.endsWith(QStringLiteral("/track.mp3")));

  // Запрещённые в путях символы не дают выйти за пределы каталога загрузок.
  const Track tricky = makeTrack(QStringLiteral("3"), QStringLiteral("Song"),
                                 QStringLiteral("../Evil"), QStringLiteral(".."));
  const QString trickyPath =
      DownloadPaths::buildFilePath(base, QStringLiteral("artist_album"), tricky, QString(),
                                   QStringLiteral("mp3"));
  QVERIFY(trickyPath.startsWith(QDir::cleanPath(base) + QLatin1Char('/')));
  QVERIFY(!trickyPath.contains(QStringLiteral("/../")));
}

void OfflineTest::downloadPathsNormalizeCoverUri() {
  QCOMPARE(DownloadPaths::normalizeCoverUri(QString()), QString());

  QCOMPARE(DownloadPaths::normalizeCoverUri(QStringLiteral("avatars.mds.yandex.net/x.jpg")),
           QStringLiteral("https://avatars.mds.yandex.net/x.jpg"));
  QCOMPARE(DownloadPaths::normalizeCoverUri(QStringLiteral("https://example.com/x.jpg")),
           QStringLiteral("https://example.com/x.jpg"));
  QCOMPARE(DownloadPaths::normalizeCoverUri(QStringLiteral("file:///tmp/x.jpg")),
           QStringLiteral("file:///tmp/x.jpg"));
  QCOMPARE(DownloadPaths::normalizeCoverUri(QStringLiteral("https://example.com/a%20b.jpg")),
           QStringLiteral("https://example.com/a b.jpg"));
}

void OfflineTest::connectivityMonitorOverride() {
  ConnectivityMonitor monitor;

  // Приводим к известному состоянию до создания spy, чтобы не зависеть
  // от системного бэкенда на машине с тестами.
  monitor.setOnlineForTesting(true);
  QVERIFY(monitor.isOnline());

  QSignalSpy spy(&monitor, &ConnectivityMonitor::onlineChanged);

  monitor.setOnlineForTesting(false);
  QVERIFY(!monitor.isOnline());
  QCOMPARE(spy.count(), 1);

  // Повторное то же значение не дёргает сигнал.
  monitor.setOnlineForTesting(false);
  QCOMPARE(spy.count(), 1);

  monitor.setOnlineForTesting(true);
  QVERIFY(monitor.isOnline());
  QCOMPARE(spy.count(), 2);

  monitor.clearTestingOverride();
}

void OfflineTest::outboxOfflineLikeAndPlayThenOnline() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());

  ConnectivityMonitor connectivity;
  OutboxService outbox(dir.path());
  QObject::connect(&connectivity, &ConnectivityMonitor::onlineChanged, &connectivity,
                   [&connectivity, &outbox]() { outbox.setOnline(connectivity.isOnline()); });

  QStringList sent;
  int calls = 0;

  outbox.setExecutor([&sent, &calls](const OutboxOperation &operation, OutboxCallback callback) {
    ++calls;
    sent.append(operation.type + QLatin1Char(':') +
                operation.payload.value(QStringLiteral("trackId")).toString());
    callback(OutboxResult::Success, QString());
  });

  connectivity.setOnlineForTesting(false);
  outbox.setOnline(false);

  // Wi-Fi выключен: лайк и прослушивание встают в очередь и никуда не уходят.
  outbox.enqueue(QStringLiteral("like_track"), likePayload(QStringLiteral("101")));
  outbox.enqueue(QStringLiteral("play_report"), likePayload(QStringLiteral("101")));

  QCOMPARE(outbox.count(), 2);
  QCOMPARE(outbox.pendingCount(), 2);
  QCOMPARE(outbox.failedCount(), 0);

  QTest::qWait(40);
  QCOMPARE(calls, 0);
  QVERIFY(sent.isEmpty());

  // Wi-Fi включён: операции уходят по порядку и ровно по одному разу.
  connectivity.setOnlineForTesting(true);

  QTRY_COMPARE(outbox.count(), 0);
  QCOMPARE(calls, 2);
  QCOMPARE(sent, QStringList({QStringLiteral("like_track:101"),
                              QStringLiteral("play_report:101")}));

  // Повторное отключение и включение сети не создаёт дублей.
  connectivity.setOnlineForTesting(false);
  connectivity.setOnlineForTesting(true);
  QTest::qWait(40);
  QCOMPARE(calls, 2);
  QCOMPARE(outbox.count(), 0);

  // Ещё одна операция в офлайне доставляется один раз после возврата сети.
  connectivity.setOnlineForTesting(false);
  outbox.enqueue(QStringLiteral("like_track"), likePayload(QStringLiteral("202")));
  QTest::qWait(30);
  QCOMPARE(calls, 2);
  QCOMPARE(outbox.count(), 1);

  connectivity.setOnlineForTesting(true);
  QTRY_COMPARE(outbox.count(), 0);
  QCOMPARE(calls, 3);
  QCOMPARE(sent.last(), QStringLiteral("like_track:202"));
}

void OfflineTest::outboxPersistsAcrossRestart() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());

  {
    OutboxService outbox(dir.path());
    outbox.setOnline(false);
    outbox.setAutoRetryEnabled(false);

    outbox.enqueue(QStringLiteral("like_track"), likePayload(QStringLiteral("303")));
    outbox.enqueue(QStringLiteral("play_report"), likePayload(QStringLiteral("303")));
    QCOMPARE(outbox.count(), 2);
  }

  OutboxService restored(dir.path());
  QCOMPARE(restored.count(), 2);
  QCOMPARE(restored.pendingCount(), 2);

  const QVariantList items = restored.items();
  QCOMPARE(items.at(0).toMap().value(QStringLiteral("type")).toString(),
           QStringLiteral("like_track"));
  QCOMPARE(items.at(1).toMap().value(QStringLiteral("type")).toString(),
           QStringLiteral("play_report"));

  QStringList sent;
  int calls = 0;
  restored.setExecutor([&sent, &calls](const OutboxOperation &operation, OutboxCallback callback) {
    ++calls;
    sent.append(operation.type + QLatin1Char(':') +
                operation.payload.value(QStringLiteral("trackId")).toString());
    callback(OutboxResult::Success, QString());
  });

  // После перезапуска сеть есть — журнал доотправляется в исходном порядке
  // (AppController сам зовёт flush() при старте, если очередь не пуста).
  restored.flush();
  QTRY_COMPARE(restored.count(), 0);
  QCOMPARE(calls, 2);
  QCOMPARE(sent, QStringList({QStringLiteral("like_track:303"),
                              QStringLiteral("play_report:303")}));
}

void OfflineTest::outboxRetryableErrorsRepeatUntilFailed() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());

  OutboxService outbox(dir.path());
  outbox.setAutoRetryEnabled(false);
  outbox.setOnline(true);

  int attemptsSeen = 0;
  outbox.setExecutor([&attemptsSeen](const OutboxOperation &, OutboxCallback callback) {
    ++attemptsSeen;
    callback(OutboxResult::RetryableError, QStringLiteral("network down"));
  });

  outbox.enqueue(QStringLiteral("like_track"), likePayload(QStringLiteral("404")));
  QTRY_COMPARE(attemptsSeen, 1);
  QTRY_COMPARE(outbox.items().first().toMap().value(QStringLiteral("attempts")).toInt(), 1);
  QCOMPARE(outbox.lastError(), QStringLiteral("network down"));
  QCOMPARE(outbox.count(), 1);
  QCOMPARE(outbox.pendingCount(), 1);

  // Ручные повторы: после пятой неудачной попытки операция помечается
  // ошибкой и больше не отправляется сама.
  for (int attempt = 2; attempt <= 5; ++attempt) {
    outbox.flush();
    QTRY_COMPARE(attemptsSeen, attempt);
    QTRY_COMPARE(outbox.items().first().toMap().value(QStringLiteral("attempts")).toInt(),
                 attempt);
  }

  QCOMPARE(outbox.failedCount(), 1);
  QCOMPARE(outbox.pendingCount(), 0);
  QCOMPARE(outbox.items().first().toMap().value(QStringLiteral("failed")).toBool(), true);

  outbox.flush();
  QTest::qWait(30);
  QCOMPARE(attemptsSeen, 5);

  // Ручной «Повторить» сбрасывает попытки и доставляет операцию.
  outbox.setExecutor([](const OutboxOperation &, OutboxCallback callback) {
    callback(OutboxResult::Success, QString());
  });
  outbox.retry();
  QTRY_COMPARE(outbox.count(), 0);
}

void OfflineTest::outboxConflictWaitsForManualRetry() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());

  OutboxService outbox(dir.path());
  outbox.setAutoRetryEnabled(false);
  outbox.setOnline(true);

  int calls = 0;
  outbox.setExecutor([&calls](const OutboxOperation &, OutboxCallback callback) {
    ++calls;
    callback(OutboxResult::Conflict,
             QStringLiteral("Плейлист изменён на другом устройстве"));
  });

  outbox.enqueue(QStringLiteral("playlist_add_track"), likePayload(QStringLiteral("505")));
  outbox.enqueue(QStringLiteral("like_track"), likePayload(QStringLiteral("506")));

  QTRY_COMPARE(outbox.failedCount(), 1);
  QCOMPARE(calls, 1);
  QCOMPARE(outbox.count(), 2);
  QCOMPARE(outbox.pendingCount(), 1);
  QVERIFY(outbox.lastError().contains(QStringLiteral("Плейлист изменён")));

  // Конфликт не повторяется автоматически и блокирует хвост очереди.
  QTest::qWait(50);
  QCOMPARE(calls, 1);
  outbox.flush();
  QTest::qWait(30);
  QCOMPARE(calls, 1);

  // Явный «Повторить» отправляет обе операции по порядку.
  QStringList sent;
  outbox.setExecutor([&sent](const OutboxOperation &operation, OutboxCallback callback) {
    sent.append(operation.type);
    callback(OutboxResult::Success, QString());
  });
  outbox.retry();
  QTRY_COMPARE(outbox.count(), 0);
  QCOMPARE(sent, QStringList({QStringLiteral("playlist_add_track"),
                              QStringLiteral("like_track")}));
}

void OfflineTest::outboxPlayReportJsonRoundTrip() {
  PlayReport report;
  report.trackId = QStringLiteral("777");
  report.albumId = QStringLiteral("555");
  report.playlistId = QStringLiteral("3");
  report.uid = QStringLiteral("42");
  report.from = QStringLiteral("desktop-album-album-default");
  report.context = QStringLiteral("album");
  report.contextItem = QStringLiteral("555");
  report.radioSessionId = QStringLiteral("radio-1");
  report.batchId = QStringLiteral("batch-2");
  report.startTimestamp = QStringLiteral("2026-02-01T10:00:00Z");
  report.addTracksToPlayerTime = QStringLiteral("2026-02-01T10:00:01Z");
  report.audioOutputName = QStringLiteral("Built-in Output");
  report.audioOutputType = QStringLiteral("CoreAudio");
  report.changeReason = QStringLiteral("skip");
  report.trackLengthSeconds = 180.0;
  report.totalPlayedSeconds = 42.5;
  report.endPositionSeconds = 42.5;
  report.seek = true;
  report.repeated = true;

  const PlayReport restored = OutboxService::playReportFromJson(
      OutboxService::playReportToJson(report));

  QCOMPARE(restored.trackId, report.trackId);
  QCOMPARE(restored.albumId, report.albumId);
  QCOMPARE(restored.playlistId, report.playlistId);
  QCOMPARE(restored.uid, report.uid);
  QCOMPARE(restored.from, report.from);
  QCOMPARE(restored.context, report.context);
  QCOMPARE(restored.contextItem, report.contextItem);
  QCOMPARE(restored.radioSessionId, report.radioSessionId);
  QCOMPARE(restored.batchId, report.batchId);
  QCOMPARE(restored.startTimestamp, report.startTimestamp);
  QCOMPARE(restored.addTracksToPlayerTime, report.addTracksToPlayerTime);
  QCOMPARE(restored.audioOutputName, report.audioOutputName);
  QCOMPARE(restored.audioOutputType, report.audioOutputType);
  QCOMPARE(restored.changeReason, report.changeReason);
  QCOMPARE(restored.trackLengthSeconds, report.trackLengthSeconds);
  QCOMPARE(restored.totalPlayedSeconds, report.totalPlayedSeconds);
  QCOMPARE(restored.endPositionSeconds, report.endPositionSeconds);
  QCOMPARE(restored.seek, report.seek);
  QCOMPARE(restored.repeated, report.repeated);
}

QTEST_GUILESS_MAIN(OfflineTest)
#include "tst_offline.moc"
