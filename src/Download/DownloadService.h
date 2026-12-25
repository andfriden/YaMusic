#pragma once

#include "../Models/Track.h"
#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QVariantList>

class QNetworkAccessManager;
class QNetworkReply;
class StreamService;
class ConnectivityMonitor;

// Очередь загрузок треков, плейлистов и альбомов.
//
// Скачивает последовательно по одному элементу: получает URL через
// StreamService, качает аудио и обложку, пишет теги через TagWriter и
// раскладывает файлы по выбранной в настройках схеме. Держит индекс
// скачанных треков (trackId → путь), по которому плеер играет трек
// с диска без сети.
class DownloadService : public QObject {
  Q_OBJECT

  // Совместимое состояние для кнопок «Скачать» у текущего трека.
  Q_PROPERTY(int state READ state NOTIFY stateChanged)
  Q_PROPERTY(double progress READ progress NOTIFY stateChanged)
  Q_PROPERTY(int count READ count NOTIFY itemsChanged)
  Q_PROPERTY(int activeCount READ activeCount NOTIFY itemsChanged)
  Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
  Q_PROPERTY(QString layout READ layout WRITE setLayout NOTIFY settingsChanged)
  Q_PROPERTY(QString downloadDirectory READ downloadDirectory NOTIFY settingsChanged)
  Q_PROPERTY(int reserveMb READ reserveMb NOTIFY settingsChanged)

public:
  enum DownloadState {
    Idle = 0,
    Downloading,
    Done,
    Error
  };

  Q_ENUM(DownloadState)

  enum ItemStatus {
    Queued = 0,
    Resolving,
    DownloadingAudio,
    Processing,
    Completed,
    Failed,
    Cancelled
  };

  Q_ENUM(ItemStatus)

  explicit DownloadService(StreamService *streamService,
                           ConnectivityMonitor *connectivity = nullptr,
                           QObject *parent = nullptr);

  // Тестовый конструктор: свой каталог индекса и загрузок.
  DownloadService(StreamService *streamService, ConnectivityMonitor *connectivity,
                  const QString &storageDirectory, const QString &downloadDirectory,
                  QObject *parent = nullptr);
  ~DownloadService() override;

  DownloadState state() const;
  double progress() const;
  int count() const;
  int activeCount() const;
  QVariantList items() const;

  QString layout() const;
  void setLayout(const QString &layout);
  QString downloadDirectory() const;
  void setDownloadDirectory(const QString &directory);
  int reserveMb() const;

  bool isTrackDownloaded(const QString &trackId) const;
  QString downloadedPath(const QString &trackId) const;

  Q_INVOKABLE int stateForTrack(const QString &trackId) const;
  Q_INVOKABLE double progressForTrack(const QString &trackId) const;

  Q_INVOKABLE void downloadCurrentTrack(const Track &track);
  void enqueueTracks(const QList<Track> &tracks,
                     const QString &sourceType = QStringLiteral("track"),
                     const QString &sourceTitle = {});

  Q_INVOKABLE void cancelDownload(const QString &itemId);
  Q_INVOKABLE void retryDownload(const QString &itemId);
  Q_INVOKABLE void removeDownload(const QString &itemId);
  Q_INVOKABLE void clearFinished();
  Q_INVOKABLE void reset();

signals:
  void stateChanged();
  void trackChanged();
  void statusChanged(const QString &message);
  void itemsChanged();
  void settingsChanged();

private:
  struct Item {
    QString id;
    Track track;
    QString sourceType;
    QString sourceTitle;
    ItemStatus status = Queued;
    double progress = 0.0;
    QString error;
    QString filePath;
    QString codec;
    QByteArray audioData;
    bool cancelled = false;
  };

  void initialize();
  void loadIndex();
  void saveIndex() const;

  int indexOfItem(const QString &itemId) const;
  int activeItemIndex() const;
  void startNext();
  void handleDownloadUrl(const QString &trackId, const QString &url, const QString &codec);
  void handleDownloadUrlFailed(const QString &trackId, const QString &message);
  void downloadAudio(int itemIndex, const Track &track, const QString &url, const QString &codec);
  void handleAudioFinished(const QString &itemId, QNetworkReply *reply, const Track &track,
                           const QString &codec);
  void downloadCover(const QString &itemId, const Track &track);
  void handleCoverFinished(const QString &itemId, QNetworkReply *reply, const Track &track);
  void writeTags(const QString &itemId, const Track &track, const QByteArray &coverData,
                 const QString &mime);
  void finishItemWithError(const QString &itemId, const QString &message);
  void finishItemSuccess(const QString &itemId, const QString &destPath);
  bool hasDiskReserve(const QString &directory) const;
  QString offlineErrorMessage() const;
  void handleOnlineChanged();

  StreamService *m_streamService = nullptr;
  ConnectivityMonitor *m_connectivity = nullptr;
  QNetworkAccessManager *m_network = nullptr;
  QPointer<QNetworkReply> m_activeReply;
  QString m_resolvingTrackId;
  QString m_activeItemId;

  QList<Item> m_items;
  QHash<QString, QString> m_downloadedPaths;

  QString m_indexPath;
  QString m_downloadDirectory;
  QString m_layout;
};
