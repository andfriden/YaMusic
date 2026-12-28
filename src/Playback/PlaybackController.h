#pragma once

#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <functional>
#include <memory>

#include "../MediaControls/SystemMediaControls.h"
#include "../Models/Track.h"
#include "../Queue/QueueService.h"
#include "PlaybackReporter.h"

class ConnectivityMonitor;
class CoverCache;
class DownloadService;
class MediaControlsController;
class PlayerService;
class StreamService;
class TrackService;
class TrackCache;
class StreamProxy;
class StreamProxyPool;
class AudioQualityController;
class CensorService;
class QNetworkAccessManager;
class QNetworkReply;

namespace Playback {
class Preloader;
}

class PlaybackController : public QObject {
  Q_OBJECT

public:
  enum PlaybackState {
    Idle,
    Loading,
    Playing,
    Paused,
    Stopped,
    Error
  };

  Q_ENUM(PlaybackState)

  explicit PlaybackController(
      TrackService *trackService,
      StreamService *streamService,
      PlayerService *playerService,
      QueueService *queueService,
      AudioQualityController *qualityController,
      CensorService *censorService,
      QObject *parent = nullptr);

  Track currentTrack() const;
  PlaybackState state() const;
  QueueService *queueService() const;
  SystemMediaControls *systemMediaControls() const;

  qint64 position() const;
  qint64 duration() const;
  void seek(qint64 position);
  bool hasRestoredState() const;

  // Кэш обложек текущего трека для системных медиа-контролов,
  // уведомлений и Dock.
  CoverCache *coverCache() const;

  // Кэш скачанных стримов и предзагрузка: настройками и интерфейсом
  // управляет PreloadController.
  TrackCache *trackCache() const;
  Playback::Preloader *preloader() const;

  // Кодек и битрейт текущего стрима (для отображения качества).
  QString currentCodec() const;
  int currentBitrate() const;

  void playTrack(const Track &track, qint64 startPositionMs = -1);

  void playFromSource(
      const QList<Track> &tracks,
      int index,
      const QString &sourceTitle = {},
      const QString &sourceType = {},
      const QString &sourceId = {});

  void playQueue();
  void playCurrent();

  void pause();
  void resume();
  void stop();

  bool next();
  bool previous();

  void setRepeatMode(QueueService::RepeatMode mode);
  QueueService::RepeatMode repeatMode() const;
  void cycleRepeatMode();

  bool shuffleEnabled() const;
  void setShuffleEnabled(bool enabled);
  void toggleShuffle();

  // UID-провайдер для отправки статистики прослушивания.
  void setUidProvider(const std::function<QString()> &provider);

  // Скачанные треки (для игры с диска и офлайна) и состояние сети.
  void setDownloadService(DownloadService *downloadService);
  void setConnectivityMonitor(ConnectivityMonitor *connectivity);

  // Куда отдавать готовый отчёт о прослушивании (обычно — outbox).
  // Пустая функция — отправка напрямую через TrackService.
  void setPlayReportSink(const std::function<void(const PlayReport &)> &sink);

  // Навигация на границе очереди «Моей волны» (в том числе из MPRIS и
  // медиаклавиш): direction 1 — вперёд, -1 — назад. Возвращает true,
  // если владелец истории волны выполнил переход.
  void setMyWaveNavigator(const std::function<bool(int)> &navigator);

signals:
  void playlistExhausted(
      const QString &sourceType,
      const QString &sourceTitle);

  void currentTrackChanged();
  void stateChanged();
  void positionChanged();

  void playbackError(const QString &message);

  void repeatModeChanged();
  void shuffleChanged();
  void streamQualityInfoChanged();

  // Пользователь нажал «далее» на системном пульте управления (MPRIS,
  // медиаклавиши, уведомление). Обрабатывает AppController, чтобы работали
  // фидбек и добор партии станции, а также пропуск «Моей волны».
  void nextRequested();

private:
  void setState(PlaybackState state);
  void restoreLastSession();
  void saveSessionState() const;
  void scheduleSessionSave();

  void handlePlaybackFinished();

  // Воспроизведение трека из кэша: без обращения к сети.
  void playCachedFile(const Track &track, const QString &path);

  // Воспроизведение локального файла с диска: без сети, кэша, цензуры
  // и отчётов в API Яндекса.
  void playLocalFile(const Track &track);

  // Путь скачанного через DownloadService трека или пустая строка.
  QString downloadedPathFor(const Track &track) const;
  bool isOffline() const;

  // Пора ли переходить в следующий трек перекрёстным затуханием, и сам
  // переход: заводим следующий трек до того, как текущий доиграет. Трек из
  // кэша играет с диска, нескачанный — потоком из сети.
  void checkCrossfade();

  // Бесшовный переход при выключенном затухании: готовим следующий трек
  // на свободном голосе и запускаем его в конце текущего.
  void checkGaplessNext();
  void cancelPreparedNext();

  void beginCrossfade(const Track &nextTrack, const QString &path);
  void beginStreamedCrossfade(const Track &nextTrack, StreamProxy *proxy);

  // Общая часть перехода: отчёт за уходящий трек, смена текущего трека и
  // его метаданных.
  void switchToTrack(const Track &nextTrack);

  // Поток следующего трека под предстоящий переход: запрос URL, прокси и
  // сброс, если трек сменился.
  void requestCrossfadeStream(const Track &nextTrack);
  void startCrossfadeStream(const QString &trackId, const QString &streamUrl);
  void resetCrossfadeStream();

  // Прокси для аудио-потока: тем же путём идут и играющий трек, и
  // подготовленный к переходу.
  StreamProxy *openStreamProxy(const QString &streamUrl);

  // Отпускает прокси: голос, который из него читал, уже получил новый
  // источник или остановлен.
  void retireProxy(StreamProxy *&proxy);

  QString currentQuality() const;

  // Что держать готовым: очередь после текущего трека.
  void updatePreloadWindow();

  // Заменён ли бы этот трек на версию без цензуры: такие в кэш не годятся.
  bool wouldReplaceForCensor(const Track &track) const;

  void handleStreamUrl(
      const QString &trackId,
      const QString &url);

  bool playQueueCurrentTrack();


  void playStream(
      const QString &trackId,
      const QString &streamUrl);

  void startStreamProxy(
      const QString &trackId,
      QNetworkReply *reply);

  void abortStreamProxy();

  void releaseStaleProxies();

  void maybeReportPlayback(const QString &reason = QStringLiteral("other_track"));
  void beginListen();
  void resetReportState();


  ~PlaybackController() override;

private:
  TrackService *m_trackService = nullptr;
  StreamService *m_streamService = nullptr;
  PlayerService *m_playerService = nullptr;
  QueueService *m_queueService = nullptr;
  AudioQualityController *m_qualityController = nullptr;
  CensorService *m_censorService = nullptr;
  DownloadService *m_downloadService = nullptr;
  ConnectivityMonitor *m_connectivity = nullptr;
  std::function<void(const PlayReport &)> m_playReportSink;

  Track m_currentTrack;
  PlaybackState m_state = Idle;
  QString m_currentCodec;
  int m_currentBitrate = 0;

  CoverCache *m_coverCache = nullptr;
  MediaControlsController *m_mediaControls = nullptr;
  StreamProxyPool *m_proxies = nullptr;

  std::unique_ptr<TrackCache> m_trackCache;
  Playback::Preloader *m_preloader = nullptr;

  // Проверка «пора переходить» и признак идущего перехода.
  QTimer m_crossfadeTimer;
  bool m_crossfading = false;

  // Трек, подготовленный на свободном голосе для бесшовного перехода.
  QString m_preparedTrackId;

  // Буферизованные сетевые потоки (обход TLS-проблем FFmpeg на macOS).
  // Старые прокси не удаляются сразу: ffmpeg может ещё читать из них
  // в своём потоке. Гарантированно освобождаются при destroy() и
  // при старте реального воспроизведения следующего трека.
  //
  // Потоков одновременно может быть три: у играющего голоса, у уходящего
  // (доигрывает затухание) и у следующего трека, который готовится к
  // переходу.
  StreamProxy *m_streamProxy = nullptr;
  StreamProxy *m_fadingProxy = nullptr;
  StreamProxy *m_incomingProxy = nullptr;
  QString m_pendingStreamTrackId;

  // Для какого трека уже запрошен поток под предстоящий переход: чтобы не
  // спрашивать URL заново на каждой проверке.
  QString m_crossfadeRequestTrackId;

  // Отправка статистики прослушивания.
  PlaybackReporter m_reporter;
  std::function<bool(int)> m_myWaveNavigator;

  QTimer m_sessionSaveTimer;
  qint64 m_restoredPositionMs = -1;
  qint64 m_restoredDurationMs = 0;
  qint64 m_pendingStartPositionMs = -1;
};