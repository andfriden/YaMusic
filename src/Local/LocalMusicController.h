#pragma once

#include "../Models/Track.h"
#include "LocalScanner.h"
#include "LocalTracksModel.h"

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <atomic>
#include <memory>

class QThread;

// Локальная музыка: выбранные папки, фоновый скан через TagLib, кэш
// индекса (переживает перезапуск), слежение за изменениями и запуск
// воспроизведения через очередь/плеер.
class LocalMusicController : public QObject {
  Q_OBJECT

  Q_PROPERTY(QStringList folders READ folders NOTIFY foldersChanged)
  Q_PROPERTY(bool scanning READ isScanning NOTIFY scanningChanged)
  Q_PROPERTY(int scannedFiles READ scannedFiles NOTIFY scanProgressChanged)
  Q_PROPERTY(int totalFiles READ totalFiles NOTIFY scanProgressChanged)
  Q_PROPERTY(int scanProgress READ scanProgress NOTIFY scanProgressChanged)
  Q_PROPERTY(int trackCount READ trackCount NOTIFY trackCountChanged)
  Q_PROPERTY(LocalTracksModel *model READ model CONSTANT)

public:
  explicit LocalMusicController(QObject *parent = nullptr);
  // storageDirectory — свой каталог для индекса и обложек (тесты);
  // пустой — стандартные AppDataLocation и CacheLocation.
  explicit LocalMusicController(const QString &storageDirectory, QObject *parent = nullptr);
  ~LocalMusicController() override;

  QStringList folders() const;
  bool isScanning() const;
  int scannedFiles() const;
  int totalFiles() const;
  int scanProgress() const;
  int trackCount() const;
  LocalTracksModel *model() const;

  Q_INVOKABLE bool isFolderAvailable(const QString &folder) const;
  Q_INVOKABLE void addFolder(const QString &folderPath);
  Q_INVOKABLE void removeFolder(const QString &folderPath);
  Q_INVOKABLE void rescan();
  Q_INVOKABLE void cancelScan();
  Q_INVOKABLE void playTrack(int index);
  Q_INVOKABLE void playAll();

signals:
  void foldersChanged();
  void scanningChanged();
  void scanProgressChanged();
  void trackCountChanged();
  void statusChanged(const QString &message);
  void playRequested(const QList<Track> &tracks, int index);

private:
  void initialize();
  void loadSettings();
  void saveFolders() const;
  void loadIndex();
  void saveIndex() const;
  void setEntries(const QList<LocalTrackEntry> &entries);
  void rebuildModel();
  void startScan(bool force, bool announce = true);
  void finishScan(const LocalScanner::ScanOutcome &outcome);
  void requestWatchRescan();
  void updateWatcherPaths();
  void scheduleFolderRescan(bool force = false);
  bool isUnderFolder(const QString &filePath, const QString &folder) const;

  LocalTracksModel *m_model = nullptr;
  QList<LocalTrackEntry> m_entries;
  QStringList m_folders;

  QString m_indexFilePath;
  QString m_coverDirectory;

  QFileSystemWatcher m_watcher;
  QTimer m_watchTimer;
  QPointer<QThread> m_scanThread;
  std::shared_ptr<std::atomic_bool> m_cancelFlag;
  bool m_scanning = false;
  bool m_rescanPending = false;
  bool m_pendingForce = false;
  bool m_announceScan = true;
  bool m_userCancelled = false;
  int m_scannedFiles = 0;
  int m_totalFiles = 0;
};
