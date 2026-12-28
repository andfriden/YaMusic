#include "../src/Local/LocalMusicController.h"
#include "../src/Local/LocalScanner.h"
#include "../src/Local/LocalTracksModel.h"
#include "../src/Models/Track.h"
#include "../src/Playback/PlaybackReporter.h"
#include "../src/Playback/PlaybackState.h"

#include <QDataStream>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

namespace {

// Минимальный PCM WAV: TagLib читает такой файл без внешних фикстур.
bool writeWav(const QString &path, int sampleRate = 8000, int seconds = 1) {
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly)) return false;

  const quint16 channels = 1;
  const quint16 bitsPerSample = 16;
  const quint32 byteRate = static_cast<quint32>(sampleRate * channels * bitsPerSample / 8);
  const quint32 dataSize = byteRate * static_cast<quint32>(seconds);

  QDataStream out(&file);
  out.setByteOrder(QDataStream::LittleEndian);
  out.writeRawData("RIFF", 4);
  out << quint32(36 + dataSize);
  out.writeRawData("WAVE", 4);
  out.writeRawData("fmt ", 4);
  out << quint32(16);
  out << quint16(1);
  out << quint16(channels);
  out << quint32(sampleRate);
  out << byteRate;
  out << quint16(bitsPerSample / 8 * channels);
  out << bitsPerSample;
  out.writeRawData("data", 4);
  out << dataSize;

  const QByteArray silence(static_cast<int>(dataSize), '\0');
  out.writeRawData(silence.constData(), silence.size());
  file.close();
  return true;
}

Track makeModelTrack(const QString &id, const QString &title, const QString &artist,
                     const QString &album, int durationMs) {
  Track track;
  track.id = id;
  track.title = title;
  track.durationMs = durationMs;
  track.localPath = QStringLiteral("/music/") + id + QStringLiteral(".mp3");
  track.available = true;

  Artist artistValue;
  artistValue.name = artist;
  track.artists.append(artistValue);

  Album albumValue;
  albumValue.title = album;
  track.albums.append(albumValue);

  return track;
}

QStringList modelTitles(LocalTracksModel &model) {
  QStringList titles;
  for (int row = 0; row < model.count(); ++row) {
    titles.append(model.data(model.index(row, 0), LocalTracksModel::TitleRole).toString());
  }
  return titles;
}

} // namespace

class LocalMusicTest : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();
  void init();
  void cleanup();

  void scannerReadsTagsAndSkipsBrokenFiles();
  void scannerCancelsAndSkipsMissingFolders();
  void modelSortsAndFilters();
  void controllerScansPersistsAndRemovesFolders();
  void localTracksAreNotReportedOrSerializedToYandex();

private:
  QTemporaryDir m_settingsDir;
};

void LocalMusicTest::initTestCase() {
  QVERIFY(m_settingsDir.isValid());

  QCoreApplication::setOrganizationName(QStringLiteral("YaMusicTests"));
  QCoreApplication::setApplicationName(QStringLiteral("LocalMusicTest"));
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
}

void LocalMusicTest::init() {
  QSettings settings;
  settings.clear();
  settings.sync();
}

void LocalMusicTest::cleanup() {
  QSettings settings;
  settings.clear();
  settings.sync();
}

void LocalMusicTest::scannerReadsTagsAndSkipsBrokenFiles() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());

  const QString music = dir.filePath("music");
  QVERIFY(QDir().mkpath(music + "/Album"));
  QVERIFY(writeWav(music + "/Album/01 - First.wav", 8000, 1));
  QVERIFY(writeWav(music + "/02 Second.wav", 8000, 2));

  QFile broken(music + "/broken.mp3");
  QVERIFY(broken.open(QIODevice::WriteOnly));
  broken.write("not really an mp3 file at all", 32);
  broken.close();

  QFile notes(music + "/notes.txt");
  QVERIFY(notes.open(QIODevice::WriteOnly));
  notes.write("hello");
  notes.close();

  LocalScanner::ScanOptions options;
  options.folders = {music};
  options.coverDirectory = dir.filePath("covers");

  const LocalScanner::ScanOutcome outcome = LocalScanner::scan(options);
  QVERIFY(!outcome.cancelled);
  QCOMPARE(outcome.entries.size(), 2);
  QCOMPARE(outcome.skippedFiles, 1);

  LocalTrackEntry first;
  for (const LocalTrackEntry &entry : outcome.entries) {
    if (entry.filePath.endsWith(QStringLiteral("01 - First.wav"))) first = entry;
  }

  QVERIFY(first.id.startsWith(QStringLiteral("local-")));
  QCOMPARE(first.title, QStringLiteral("01 - First"));
  QVERIFY(first.durationMs >= 500 && first.durationMs <= 1500);
  QVERIFY(first.fileSize > 0);
  QVERIFY(first.modifiedMs > 0);
  QVERIFY(first.coverUri.isEmpty());

  const QJsonObject json = LocalScanner::entriesToJson(outcome.entries);
  const QList<LocalTrackEntry> restored = LocalScanner::entriesFromJson(json);
  QCOMPARE(restored.size(), outcome.entries.size());
  QCOMPARE(restored.first().id, outcome.entries.first().id);
  QCOMPARE(restored.first().durationMs, outcome.entries.first().durationMs);

  // Неизменённые файлы переиспользуются из previous без повторного чтения.
  options.previous.clear();
  for (const LocalTrackEntry &entry : outcome.entries) {
    options.previous.insert(entry.filePath, entry);
  }

  const LocalScanner::ScanOutcome repeated = LocalScanner::scan(options);
  QCOMPARE(repeated.entries.size(), 2);
  QVERIFY(!repeated.cancelled);
}

void LocalMusicTest::scannerCancelsAndSkipsMissingFolders() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());

  const QString music = dir.filePath("music");
  QVERIFY(QDir().mkpath(music));
  QVERIFY(writeWav(music + "/a.wav"));

  LocalScanner::ScanOptions options;
  options.folders = {music, dir.filePath("missing"), dir.filePath("also-missing")};

  const LocalScanner::ScanOutcome outcome = LocalScanner::scan(options);
  QVERIFY(!outcome.cancelled);
  QCOMPARE(outcome.entries.size(), 1);

  LocalScanner::ScanOptions cancelOptions;
  cancelOptions.folders = {music};
  cancelOptions.isCancelled = []() { return true; };

  const LocalScanner::ScanOutcome cancelled = LocalScanner::scan(cancelOptions);
  QVERIFY(cancelled.cancelled);
  QVERIFY(cancelled.entries.isEmpty());
}

void LocalMusicTest::modelSortsAndFilters() {
  LocalTracksModel model;
  model.setTracks({
      makeModelTrack(QStringLiteral("local-1"), QStringLiteral("Beta"), QStringLiteral("Zed"),
                     QStringLiteral("Omega"), 3000),
      makeModelTrack(QStringLiteral("local-2"), QStringLiteral("Alpha"), QStringLiteral("Ann"),
                     QStringLiteral("Beta"), 1000),
      makeModelTrack(QStringLiteral("local-3"), QStringLiteral("Gamma"), QStringLiteral("Bob"),
                     QStringLiteral("Alpha"), 2000),
  });

  QCOMPARE(model.count(), 3);
  QCOMPARE(modelTitles(model),
           QStringList({QStringLiteral("Alpha"), QStringLiteral("Beta"), QStringLiteral("Gamma")}));

  const QModelIndex alphaIndex = model.index(0, 0);
  QCOMPARE(model.data(alphaIndex, LocalTracksModel::TrackIdRole).toString(),
           QStringLiteral("local-2"));
  QCOMPARE(model.data(alphaIndex, LocalTracksModel::ArtistRole).toString(), QStringLiteral("Ann"));
  QCOMPARE(model.data(alphaIndex, LocalTracksModel::AlbumRole).toString(), QStringLiteral("Beta"));
  QCOMPARE(model.data(alphaIndex, LocalTracksModel::LocalPathRole).toString(),
           QStringLiteral("/music/local-2.mp3"));

  model.setSortField(QStringLiteral("duration"));
  QCOMPARE(modelTitles(model),
           QStringList({QStringLiteral("Alpha"), QStringLiteral("Gamma"), QStringLiteral("Beta")}));

  model.setSortAscending(false);
  QCOMPARE(modelTitles(model),
           QStringList({QStringLiteral("Beta"), QStringLiteral("Gamma"), QStringLiteral("Alpha")}));

  model.setSortAscending(true);
  model.setSortField(QStringLiteral("artist"));
  QCOMPARE(modelTitles(model),
           QStringList({QStringLiteral("Alpha"), QStringLiteral("Gamma"), QStringLiteral("Beta")}));

  model.setSortField(QStringLiteral("album"));
  QCOMPARE(modelTitles(model),
           QStringList({QStringLiteral("Gamma"), QStringLiteral("Alpha"), QStringLiteral("Beta")}));

  model.setFilterText(QStringLiteral("ann"));
  QCOMPARE(model.count(), 1);
  QCOMPARE(model.trackAt(0).title, QStringLiteral("Alpha"));

  model.setFilterText(QStringLiteral("omeg"));
  QCOMPARE(model.count(), 1);
  QCOMPARE(model.trackAt(0).title, QStringLiteral("Beta"));

  model.setFilterText(QStringLiteral("nothing-matches"));
  QCOMPARE(model.count(), 0);

  model.setFilterText(QString());
  QCOMPARE(model.count(), 3);
}

void LocalMusicTest::controllerScansPersistsAndRemovesFolders() {
  QTemporaryDir storage;
  QTemporaryDir library;
  QVERIFY(storage.isValid());
  QVERIFY(library.isValid());

  const QString music = library.filePath("music");
  QVERIFY(QDir().mkpath(music + "/Sub"));
  QVERIFY(writeWav(music + "/a.wav", 8000, 1));
  QVERIFY(writeWav(music + "/Sub/b.wav", 8000, 1));

  QFile broken(music + "/broken.mp3");
  QVERIFY(broken.open(QIODevice::WriteOnly));
  broken.write("not really an mp3 file at all", 32);
  broken.close();

  const QString indexPath = storage.path() + QStringLiteral("/local-music-index.json");

  {
    LocalMusicController controller(storage.path());
    QCOMPARE(controller.trackCount(), 0);

    // Несуществующая папка не добавляется.
    controller.addFolder(library.filePath("no-such-dir"));
    QVERIFY(controller.folders().isEmpty());

    bool playCalled = false;
    QList<Track> playedTracks;
    int playedIndex = -1;
    connect(&controller, &LocalMusicController::playRequested, &controller,
            [&](const QList<Track> &tracks, int index) {
              playCalled = true;
              playedTracks = tracks;
              playedIndex = index;
            });

    controller.addFolder(music);
    QCOMPARE(controller.folders().size(), 1);
    QTRY_VERIFY_WITH_TIMEOUT(!controller.isScanning(), 5000);

    QCOMPARE(controller.trackCount(), 2);
    QCOMPARE(controller.model()->count(), 2);
    QVERIFY(QFileInfo::exists(indexPath));

    controller.playTrack(1);
    QVERIFY(playCalled);
    QCOMPARE(playedTracks.size(), 2);
    QCOMPARE(playedIndex, 1);
    QVERIFY(playedTracks.at(1).isLocal());
    QVERIFY(!playedTracks.at(1).localPath.isEmpty());

    // Кэш индекса переживает перезапуск: второй контроллер видит треки
    // сразу после создания, ещё до фонового перескана.
    {
      LocalMusicController restored(storage.path());
      QCOMPARE(restored.trackCount(), 2);
      QCOMPARE(restored.model()->count(), 2);
    }
  }

  // Недоступная папка (съёмный диск): скан не падает, треки не теряются.
  // Контроллер остановлен перед rename: QFileSystemWatcher на Windows
  // держит каталог открытым и не даёт переименовать наблюдаемую папку.
  QVERIFY(QDir().rename(music, library.filePath("music-offline")));
  {
    LocalMusicController controller(storage.path());
    QSignalSpy scanSpy(&controller, &LocalMusicController::scanningChanged);
    QTRY_VERIFY_WITH_TIMEOUT(scanSpy.count() >= 2, 5000);
    QCOMPARE(controller.trackCount(), 2);

    // Папка вернулась — перескан снова находит файлы.
    QVERIFY(QDir().rename(library.filePath("music-offline"), music));
    scanSpy.clear();
    controller.rescan();
    QTRY_VERIFY_WITH_TIMEOUT(scanSpy.count() >= 2, 5000);
    QCOMPARE(controller.trackCount(), 2);

    // Удаление папки убирает её треки из модели и индекса.
    controller.removeFolder(music);
    QCOMPARE(controller.folders().size(), 0);
    QCOMPARE(controller.trackCount(), 0);
    QCOMPARE(controller.model()->count(), 0);
  }

  QFile indexFile(indexPath);
  QVERIFY(indexFile.open(QIODevice::ReadOnly));
  const QJsonObject root = QJsonDocument::fromJson(indexFile.readAll()).object();
  QCOMPARE(root.value(QStringLiteral("tracks")).toArray().size(), 0);
}

void LocalMusicTest::localTracksAreNotReportedOrSerializedToYandex() {
  Track local;
  local.id = QStringLiteral("local-123");
  local.title = QStringLiteral("Local Song");
  local.localPath = QStringLiteral("/music/song.mp3");
  local.durationMs = 180000;
  local.available = true;

  PlaybackReporter reporter;
  reporter.setUidProvider([]() { return QStringLiteral("42"); });
  reporter.begin();

  QVERIFY(!reporter.build(local, QStringLiteral("finish"), QStringLiteral("local"), QString(),
                          180000, 180000, QString())
               .has_value());

  Track remote;
  remote.id = QStringLiteral("777");
  remote.durationMs = 180000;
  remote.available = true;

  const auto report = reporter.build(remote, QStringLiteral("finish"),
                                     QStringLiteral("playlist"), QStringLiteral("1:2"), 180000,
                                     180000, QString());
  QVERIFY(report.has_value());
  QCOMPARE(report->trackId, QStringLiteral("777"));
  QCOMPARE(report->uid, QStringLiteral("42"));

  const QByteArray data =
      PlaybackState::serialize({local}, 0, local, 5000, QStringLiteral("Локальная музыка"),
                               QStringLiteral("local"));
  const PlaybackState::Snapshot snapshot = PlaybackState::deserialize(data);

  QCOMPARE(snapshot.tracks.size(), 1);
  QVERIFY(snapshot.currentTrack.isLocal());
  QCOMPARE(snapshot.currentTrack.localPath, QStringLiteral("/music/song.mp3"));
  QCOMPARE(snapshot.tracks.first().localPath, QStringLiteral("/music/song.mp3"));
  QCOMPARE(snapshot.sourceType, QStringLiteral("local"));
  QCOMPARE(snapshot.currentTrack.id, QStringLiteral("local-123"));
}

QTEST_MAIN(LocalMusicTest)
#include "tst_local_music.moc"
