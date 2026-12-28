#include "LocalMusicController.h"

#include "LocalTracksModel.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QMetaObject>
#include <QSaveFile>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QThread>
#include <QUrl>

namespace {

constexpr int kWatchDebounceMs = 1500;

QString cleanAbsolutePath(const QString &path) {
  return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

} // namespace

LocalMusicController::LocalMusicController(QObject *parent)
    : LocalMusicController(QString(), parent) {}

LocalMusicController::LocalMusicController(const QString &storageDirectory, QObject *parent)
    : QObject(parent) {
  if (storageDirectory.trimmed().isEmpty()) {
    m_indexFilePath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
                      QStringLiteral("/local-music-index.json");
    m_coverDirectory =
        QStandardPaths::writableLocation(QStandardPaths::CacheLocation) + QStringLiteral("/covers");
  } else {
    m_indexFilePath = storageDirectory + QStringLiteral("/local-music-index.json");
    m_coverDirectory = storageDirectory + QStringLiteral("/covers");
  }

  initialize();
}

LocalMusicController::~LocalMusicController() {
  m_watchTimer.stop();

  if (m_cancelFlag) m_cancelFlag->store(true);

  // Дожидаемся потока сканирования: он обращается к this через
  // invokeMethod, объект должен пережить его завершение.
  if (m_scanThread) {
    m_scanThread->wait();
  }
}

void LocalMusicController::initialize() {
  m_model = new LocalTracksModel(this);

  m_watchTimer.setSingleShot(true);
  m_watchTimer.setInterval(kWatchDebounceMs);
  connect(&m_watchTimer, &QTimer::timeout, this, [this]() { startScan(false, false); });

  connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this,
          [this](const QString &) { requestWatchRescan(); });
  connect(&m_watcher, &QFileSystemWatcher::fileChanged, this,
          [this](const QString &) { requestWatchRescan(); });

  loadSettings();
  loadIndex();
  updateWatcherPaths();

  // Кэш индекса уже в модели; изменения в папках догружаем в фоне после
  // старта, чтобы не задерживать открытие окна.
  if (!m_folders.isEmpty()) {
    QTimer::singleShot(0, this, [this]() { startScan(false, true); });
  }
}

QStringList LocalMusicController::folders() const {
  return m_folders;
}

bool LocalMusicController::isScanning() const {
  return m_scanning;
}

int LocalMusicController::scannedFiles() const {
  return m_scannedFiles;
}

int LocalMusicController::totalFiles() const {
  return m_totalFiles;
}

int LocalMusicController::scanProgress() const {
  if (m_totalFiles <= 0) return 0;

  return qBound(0, static_cast<int>((static_cast<qint64>(m_scannedFiles) * 100) / m_totalFiles),
                100);
}

int LocalMusicController::trackCount() const {
  return m_entries.size();
}

LocalTracksModel *LocalMusicController::model() const {
  return m_model;
}

bool LocalMusicController::isFolderAvailable(const QString &folder) const {
  return QDir(folder).exists();
}

void LocalMusicController::loadSettings() {
  QSettings settings;
  const QStringList stored = settings.value(QStringLiteral("localMusic/folders")).toStringList();

  m_folders.clear();

  for (const QString &folder : stored) {
    QString cleaned = folder.trimmed();
    if (cleaned.startsWith(QStringLiteral("file://"))) cleaned = QUrl(cleaned).toLocalFile();
    if (cleaned.isEmpty()) continue;

    cleaned = cleanAbsolutePath(cleaned);

    if (!m_folders.contains(cleaned)) m_folders.append(cleaned);
  }
}

void LocalMusicController::saveFolders() const {
  QSettings settings;
  settings.setValue(QStringLiteral("localMusic/folders"), m_folders);
}

void LocalMusicController::loadIndex() {
  m_entries.clear();

  if (!m_folders.isEmpty()) {
    QFile file(m_indexFilePath);

    if (file.open(QIODevice::ReadOnly)) {
      QJsonParseError parseError;
      const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);

      if (parseError.error == QJsonParseError::NoError && document.isObject()) {
        const QList<LocalTrackEntry> loaded = LocalScanner::entriesFromJson(document.object());

        for (LocalTrackEntry entry : loaded) {
          bool underFolder = false;

          for (const QString &folder : m_folders) {
            if (isUnderFolder(entry.filePath, folder)) {
              underFolder = true;
              break;
            }
          }

          if (!underFolder) continue;

          if (!entry.coverUri.isEmpty() &&
              !QFileInfo::exists(QUrl(entry.coverUri).toLocalFile())) {
            entry.coverUri.clear();
          }

          m_entries.append(entry);
        }
      }
    }
  }

  rebuildModel();
}

void LocalMusicController::saveIndex() const {
  const QFileInfo info(m_indexFilePath);
  QDir().mkpath(info.absolutePath());

  QSaveFile file(m_indexFilePath);
  if (!file.open(QIODevice::WriteOnly)) return;

  const QJsonDocument document(LocalScanner::entriesToJson(m_entries));
  file.write(document.toJson(QJsonDocument::Compact));
  file.commit();
}

void LocalMusicController::setEntries(const QList<LocalTrackEntry> &entries) {
  m_entries = entries;
  rebuildModel();
  emit trackCountChanged();
}

void LocalMusicController::rebuildModel() {
  QList<Track> tracks;
  tracks.reserve(m_entries.size());

  for (const LocalTrackEntry &entry : m_entries) {
    tracks.append(LocalScanner::entryToTrack(entry));
  }

  m_model->setTracks(tracks);
}

bool LocalMusicController::isUnderFolder(const QString &filePath, const QString &folder) const {
  if (filePath.isEmpty() || folder.isEmpty()) return false;

  const QString cleanFile = QDir::cleanPath(filePath);
  QString cleanFolder = QDir::cleanPath(folder);

  if (cleanFolder.endsWith(QLatin1Char('/'))) cleanFolder.chop(1);

  if (cleanFile == cleanFolder) return true;

  return cleanFile.startsWith(cleanFolder + QLatin1Char('/'));
}

void LocalMusicController::addFolder(const QString &folderPath) {
  QString raw = folderPath.trimmed();
  if (raw.startsWith(QStringLiteral("file://"))) raw = QUrl(raw).toLocalFile();
  if (raw.isEmpty()) return;

  const QString absolute = cleanAbsolutePath(raw);

  if (!QDir(absolute).exists()) {
    emit statusChanged(
        QCoreApplication::translate("YaMusic", "Папка не найдена: %1").arg(raw));
    return;
  }

  if (!m_folders.contains(absolute)) {
    m_folders.append(absolute);
    saveFolders();
    emit foldersChanged();
  }

  scheduleFolderRescan();
}

void LocalMusicController::removeFolder(const QString &folderPath) {
  QString raw = folderPath.trimmed();
  if (raw.startsWith(QStringLiteral("file://"))) raw = QUrl(raw).toLocalFile();
  if (raw.isEmpty()) return;

  const QString absolute = cleanAbsolutePath(raw);
  bool removed = false;

  for (int i = m_folders.size() - 1; i >= 0; --i) {
    if (cleanAbsolutePath(m_folders.at(i)) == absolute) {
      m_folders.removeAt(i);
      removed = true;
    }
  }

  if (!removed) return;

  saveFolders();
  emit foldersChanged();

  QList<LocalTrackEntry> remaining;

  for (const LocalTrackEntry &entry : m_entries) {
    bool underAny = false;

    for (const QString &folder : m_folders) {
      if (isUnderFolder(entry.filePath, folder)) {
        underAny = true;
        break;
      }
    }

    if (underAny) remaining.append(entry);
  }

  if (remaining.size() != m_entries.size()) {
    setEntries(remaining);
    saveIndex();
  }

  if (m_scanning) {
    if (m_folders.isEmpty()) {
      // Сканировать больше нечего: отменяем текущий проход, результат
      // которого всё равно относился к удалённым папкам.
      m_rescanPending = false;
    } else {
      // Текущий проход содержит треки удалённой папки — отменяем его и
      // пересканируем заново по актуальному списку папок.
      m_rescanPending = true;
      m_pendingForce = true;
    }
    if (m_cancelFlag) m_cancelFlag->store(true);
  }

  updateWatcherPaths();
}

void LocalMusicController::rescan() {
  scheduleFolderRescan(true);
}

void LocalMusicController::cancelScan() {
  if (!m_scanning) return;

  m_userCancelled = true;
  m_rescanPending = false;
  if (m_cancelFlag) m_cancelFlag->store(true);
}

void LocalMusicController::scheduleFolderRescan(bool force) {
  if (m_scanning) {
    // Текущий проход устарел (папки изменились): отменяем и запускаем
    // новый после его завершения.
    m_rescanPending = true;
    m_pendingForce = m_pendingForce || force;
    if (m_cancelFlag) m_cancelFlag->store(true);
    return;
  }

  startScan(force, true);
}

void LocalMusicController::startScan(bool force, bool announce) {
  if (m_scanning) {
    m_rescanPending = true;
    m_pendingForce = m_pendingForce || force;
    return;
  }

  if (m_folders.isEmpty()) {
    if (!m_entries.isEmpty()) {
      setEntries({});
      saveIndex();
      updateWatcherPaths();
    }
    return;
  }

  m_rescanPending = false;
  m_pendingForce = false;
  m_announceScan = announce;
  m_userCancelled = false;
  m_scanning = true;
  m_scannedFiles = 0;
  m_totalFiles = 0;
  emit scanningChanged();
  emit scanProgressChanged();

  LocalScanner::ScanOptions options;
  options.folders = m_folders;
  options.coverDirectory = m_coverDirectory;
  options.force = force;

  for (const LocalTrackEntry &entry : m_entries) {
    options.previous.insert(entry.filePath, entry);
  }

  auto cancelFlag = std::make_shared<std::atomic_bool>(false);
  m_cancelFlag = cancelFlag;

  options.isCancelled = [cancelFlag]() { return cancelFlag->load(); };

  options.progress = [this](int processed, int total, const QString &) {
    QMetaObject::invokeMethod(
        this,
        [this, processed, total]() {
          if (!m_scanning) return;
          if (m_scannedFiles == processed && m_totalFiles == total) return;

          m_scannedFiles = processed;
          m_totalFiles = total;
          emit scanProgressChanged();
        },
        Qt::QueuedConnection);
  };

  QThread *thread = QThread::create([this, options, cancelFlag]() {
    LocalScanner::ScanOutcome outcome = LocalScanner::scan(options);

    if (cancelFlag->load()) outcome.cancelled = true;

    QMetaObject::invokeMethod(
        this, [this, outcome]() { finishScan(outcome); }, Qt::QueuedConnection);
  });

  m_scanThread = thread;
  connect(thread, &QThread::finished, thread, &QObject::deleteLater);
  connect(thread, &QThread::finished, this, [this, thread]() {
    if (m_scanThread == thread) m_scanThread = nullptr;
  });
  thread->start();
}

void LocalMusicController::finishScan(const LocalScanner::ScanOutcome &outcome) {
  m_scanning = false;

  if (!outcome.cancelled) {
    m_scannedFiles = outcome.entries.size();
    m_totalFiles = outcome.entries.size();
  }

  emit scanningChanged();
  emit scanProgressChanged();

  if (outcome.cancelled) {
    if (m_announceScan && m_userCancelled) {
      emit statusChanged(
          QCoreApplication::translate("YaMusic", "Сканирование локальной музыки отменено"));
    }
  } else {
    QList<LocalTrackEntry> merged = outcome.entries;
    QSet<QString> seenPaths;

    for (const LocalTrackEntry &entry : merged) {
      seenPaths.insert(entry.filePath);
    }

    // Треки из недоступных сейчас папок (выключенный диск) не теряем:
    // оставляем их в индексе, пока папка снова не станет доступной.
    for (const LocalTrackEntry &old : m_entries) {
      if (seenPaths.contains(old.filePath)) continue;

      bool underMissing = false;
      bool underExisting = false;

      for (const QString &folder : m_folders) {
        if (!isUnderFolder(old.filePath, folder)) continue;

        if (QDir(folder).exists()) {
          underExisting = true;
        } else {
          underMissing = true;
        }
      }

      if (underMissing && !underExisting) {
        merged.append(old);
        seenPaths.insert(old.filePath);
      }
    }

    setEntries(merged);
    saveIndex();
    updateWatcherPaths();

    if (m_announceScan) {
      if (outcome.skippedFiles > 0) {
        emit statusChanged(QCoreApplication::translate(
                               "YaMusic",
                               "Локальная музыка: треков — %1, пропущено файлов — %2")
                               .arg(merged.size())
                               .arg(outcome.skippedFiles));
      } else {
        emit statusChanged(QCoreApplication::translate("YaMusic",
                                                       "Локальная музыка: треков — %1")
                               .arg(merged.size()));
      }
    }
  }

  if (m_rescanPending) {
    const bool force = m_pendingForce;
    m_rescanPending = false;
    m_pendingForce = false;
    QTimer::singleShot(0, this, [this, force]() { startScan(force, true); });
  }
}

void LocalMusicController::requestWatchRescan() {
  if (m_scanning) {
    m_rescanPending = true;
    return;
  }

  // Дебаунс: пачка изменений (копирование альбома) даёт один перескан.
  m_watchTimer.start();
}

void LocalMusicController::updateWatcherPaths() {
  QSet<QString> wanted;

  for (const QString &folder : m_folders) {
    if (QDir(folder).exists()) {
      wanted.insert(folder);
    } else {
      // Недоступную папку (съёмный диск) слушаем через родителя: когда
      // диск появится, родитель изменится и запустит перескан.
      const QString parent = QFileInfo(folder).absolutePath();
      if (QDir(parent).exists()) wanted.insert(parent);
    }
  }

  for (const LocalTrackEntry &entry : m_entries) {
    const QString dir = QFileInfo(entry.filePath).absolutePath();
    if (QDir(dir).exists()) wanted.insert(dir);
  }

  const QStringList currentPaths = m_watcher.directories() + m_watcher.files();

  for (const QString &path : currentPaths) {
    if (!wanted.contains(path)) m_watcher.removePath(path);
  }

  QStringList toAdd;

  for (const QString &path : wanted) {
    if (!currentPaths.contains(path)) toAdd.append(path);
  }

  if (!toAdd.isEmpty()) m_watcher.addPaths(toAdd);
}

void LocalMusicController::playTrack(int index) {
  const QList<Track> tracks = m_model->tracks();

  if (index < 0 || index >= tracks.size()) return;

  emit playRequested(tracks, index);
}

void LocalMusicController::playAll() {
  const QList<Track> tracks = m_model->tracks();

  if (tracks.isEmpty()) return;

  emit playRequested(tracks, 0);
}
