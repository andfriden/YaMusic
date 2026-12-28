#include "PlaybackController.h"
#include "PlaybackState.h"
#include <QCoreApplication>
#include <QSettings>

#include "../Core/AudioQualityController.h"
#include "../Download/DownloadService.h"
#include "../MediaControls/MediaControlsFactory.h"
#include "../Offline/ConnectivityMonitor.h"
#include "../Player/CrossfadePolicy.h"
#include "../Player/GaplessPolicy.h"
#include "../Player/PlayerService.h"
#include "../Player/StreamProxy.h"
#include "../Player/TrackCache.h"
#include "../Yandex/Catalog/CensorService.h"
#include "../Yandex/Catalog/StreamService.h"
#include "../Yandex/Catalog/TrackService.h"
#include "CoverCache.h"
#include "MediaControlsController.h"
#include "StreamProxyPool.h"
#include "Preloader.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>
#include <optional>

#include <utility>

// Шаг проверки перехода: полсекунды достаточно, чтобы не промахнуться
// мимо начала затухания, и незаметно по нагрузке.
static constexpr int kCrossfadeCheckMs = 500;

PlaybackController::PlaybackController(
    TrackService *trackService,
    StreamService *streamService,
    PlayerService *playerService,
    QueueService *queueService,
    AudioQualityController *qualityController,
    CensorService *censorService,
    QObject *parent)
    : QObject(parent),
      m_trackService(trackService),
      m_streamService(streamService),
      m_playerService(playerService),
      m_queueService(queueService),
      m_qualityController(qualityController),
      m_censorService(censorService) {
  Q_ASSERT(m_trackService != nullptr);
  Q_ASSERT(m_streamService != nullptr);
  Q_ASSERT(m_playerService != nullptr);
  Q_ASSERT(m_queueService != nullptr);
  Q_ASSERT(m_qualityController != nullptr);

  m_coverCache = new CoverCache(this);
  m_mediaControls = new MediaControlsController(this, m_playerService, m_queueService, m_coverCache);
  m_proxies = new StreamProxyPool(this);

  // Кэш и предзагрузка: треки после играющего качаются заранее, чтобы
  // следующий стартовал с диска, не дожидаясь сети.
  m_trackCache = std::make_unique<TrackCache>();
  m_preloader = new Playback::Preloader(m_trackCache.get(), m_streamService, this);

  restoreLastSession();

  connect(m_queueService, &QueueService::queueChanged, this,
          [this]() { updatePreloadWindow(); });

  connect(m_queueService, &QueueService::currentChanged, this,
          [this]() { updatePreloadWindow(); });

  // Проверка «пора переходить»: раз в полсекунды, пока что-то играет.
  // Следующий трек надо завести заранее, до конца текущего, поэтому
  // следим по таймеру, а не по сигналу завершения.
  m_crossfadeTimer.setInterval(kCrossfadeCheckMs);
  connect(&m_crossfadeTimer, &QTimer::timeout, this, &PlaybackController::checkCrossfade);
  m_crossfadeTimer.start();

  connect(m_playerService, &PlayerService::crossfadeFinished, this, [this]() {
    m_crossfading = false;
    // Уходящий трек остановлен — его сетевой поток больше не нужен.
    // Поток приходящего трека теперь играющий, его не трогаем.
    retireProxy(m_fadingProxy);
  });

  connect(
      m_playerService,
      &PlayerService::playbackStarted,
      this,
      [this]() {
        if (m_pendingStartPositionMs >= 0) {
          const qint64 startMs = m_pendingStartPositionMs;
          m_pendingStartPositionMs = -1;
          if (startMs > 0) m_playerService->seek(startMs);
        }

        m_restoredPositionMs = -1;
        m_restoredDurationMs = 0;

        setState(Playing);
        releaseStaleProxies();
      });

  connect(
      m_playerService,
      &PlayerService::playbackPaused,
      this,
      [this]() {
        setState(Paused);
      });

  connect(
      m_playerService,
      &PlayerService::playbackStopped,
      this,
      [this]() {
        setState(Stopped);
      });

  connect(
      m_playerService,
      &PlayerService::playbackFinished,
      this,
      &PlaybackController::handlePlaybackFinished);

  connect(
      m_playerService,
      &PlayerService::errorOccurred,
      this,
      [this](const QString &message) {
        // Даже если воспроизведение завершилось ошибкой
        // (например, сетевой/TLS/FFmpeg error), нужно
        // отправить факт прослушивания, если был достигнут
        // минимальный порог.
        maybeReportPlayback();

        setState(Error);
        emit playbackError(message);
      });

  connect(
      m_streamService,
      &StreamService::streamUrlReceived,
      this,
      [this](
          const QString &trackId,
          const QString &url) {
        handleStreamUrl(trackId, url);
      });

  connect(
      m_streamService,
      &StreamService::streamQualityReceived,
      this,
      [this](
          const QString &trackId,
          const QString &codec,
          int bitrate) {
        if (!trackId.isEmpty() &&
            trackId != m_currentTrack.id) {
          return;
        }
        m_currentCodec = codec;
        m_currentBitrate = bitrate;
        emit streamQualityInfoChanged();
      });

  connect(
      m_streamService,
      &StreamService::errorOccurred,
      this,
      [this](const QString &message) {
        setState(Error);
        emit playbackError(message);
      });

  connect(
      m_queueService,
      &QueueService::repeatModeChanged,
      this,
      &PlaybackController::repeatModeChanged);

  connect(
      m_queueService,
      &QueueService::shuffleChanged,
      this,
      &PlaybackController::shuffleChanged);

  m_sessionSaveTimer.setSingleShot(true);
  m_sessionSaveTimer.setInterval(5000);
  connect(&m_sessionSaveTimer, &QTimer::timeout, this, [this]() { saveSessionState(); });

  connect(m_playerService, &PlayerService::positionChanged, this, [this](qint64) {
    if (m_restoredPositionMs < 0) scheduleSessionSave();
  });
  connect(m_playerService, &PlayerService::playbackPaused, this, [this]() { saveSessionState(); });
  connect(m_playerService, &PlayerService::playbackStopped, this, [this]() { saveSessionState(); });
  connect(m_queueService, &QueueService::queueChanged, this, [this]() { saveSessionState(); });
  connect(m_queueService, &QueueService::currentChanged, this,
          [this]() { saveSessionState(); });
  connect(this, &PlaybackController::currentTrackChanged, this,
          [this]() { saveSessionState(); });
  connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this,
          [this]() { saveSessionState(); });
}

PlaybackController::~PlaybackController() = default;

Track PlaybackController::currentTrack() const {
  return m_currentTrack;
}

PlaybackController::PlaybackState
PlaybackController::state() const {
  return m_state;
}

QueueService *PlaybackController::queueService() const {
  return m_queueService;
}

SystemMediaControls *
PlaybackController::systemMediaControls() const {
  return m_mediaControls != nullptr ? m_mediaControls->controls() : nullptr;
}

TrackCache *PlaybackController::trackCache() const {
  return m_trackCache.get();
}

CoverCache *PlaybackController::coverCache() const {
  return m_coverCache;
}

Playback::Preloader *PlaybackController::preloader() const {
  return m_preloader;
}

QString PlaybackController::currentCodec() const {
  return m_currentCodec;
}

int PlaybackController::currentBitrate() const {
  return m_currentBitrate;
}

qint64 PlaybackController::position() const {
  if (m_restoredPositionMs >= 0) return m_restoredPositionMs;

  return m_playerService->position();
}

qint64 PlaybackController::duration() const {
  if (m_restoredDurationMs > 0) return m_restoredDurationMs;

  return m_playerService->duration();
}

bool PlaybackController::hasRestoredState() const {
  return m_restoredPositionMs >= 0;
}

void PlaybackController::seek(qint64 position) {
  if (m_restoredPositionMs >= 0) {
    const qint64 maxPosition =
        m_restoredDurationMs > 0 ? m_restoredDurationMs : qMax<qint64>(0, position);

    m_restoredPositionMs = qBound<qint64>(0, position, maxPosition);
    scheduleSessionSave();
    emit positionChanged();
    return;
  }

  m_playerService->seek(position);
}

void PlaybackController::playTrack(const Track &track, qint64 startPositionMs) {
  if (track.id.isEmpty()) {
    setState(Error);
    emit playbackError(QCoreApplication::translate("YaMusic", "Некорректный трек"));
    return;
  }

  const bool localTrack = track.isLocal();
  const bool changingTrack =
      !m_currentTrack.id.isEmpty() &&
      m_currentTrack.id != track.id;

  if (changingTrack)
    maybeReportPlayback();

  // Новое прослушивание начинается только при смене трека или после
  // остановки: пауза и повторное нажатие play не должны слать второй отчёт.
  const bool newListen =
      changingTrack || m_currentTrack.id.isEmpty() ||
      m_state == Stopped || m_state == Idle || m_state == Error ||
      startPositionMs >= 0;

  if (newListen && !localTrack)
    beginListen();

  if (startPositionMs >= 0) {
    m_restoredPositionMs = qMax<qint64>(0, startPositionMs);
    m_restoredDurationMs = track.durationMs > 0 ? track.durationMs : m_restoredDurationMs;
  } else {
    m_restoredPositionMs = -1;
    m_restoredDurationMs = 0;
  }

  m_pendingStartPositionMs = startPositionMs;

  cancelPreparedNext();

  const QList<Track> queueTracks =
      m_queueService->tracks();

  for (int i = 0; i < queueTracks.size(); ++i) {
    if (queueTracks.at(i).id == track.id) {
      m_queueService->setCurrentIndex(i);
      break;
    }
  }

  abortStreamProxy();

  m_currentTrack = track;
  m_currentCodec.clear();
  m_currentBitrate = 0;
  emit streamQualityInfoChanged();
  m_playerService->setTrackDuration(track.durationMs);

  emit currentTrackChanged();

  setState(Loading);

  // Локальный трек играет прямо с диска: ни сети, ни кэша, ни отчётов.
  if (localTrack) {
    playLocalFile(track);
    updatePreloadWindow();
    return;
  }

  if (m_streamService == nullptr) {
    setState(Error);
    emit playbackError(QCoreApplication::translate("YaMusic", "StreamService недоступен"));
    return;
  }

  const QString quality = currentQuality();

  // Офлайн: не ждём сетевых запросов на старте трека. Играем скачанное
  // через очередь загрузок или готовый кэш, иначе сразу понятная ошибка.
  if (isOffline()) {
    const QString offlineDownloaded = downloadedPathFor(track);

    if (!offlineDownloaded.isEmpty()) {
      playCachedFile(track, offlineDownloaded);
      updatePreloadWindow();
      return;
    }

    const QString offlineCached =
        m_preloader != nullptr ? m_preloader->cachedPath(track) : QString();

    if (!offlineCached.isEmpty()) {
      playCachedFile(track, offlineCached);
      updatePreloadWindow();
      return;
    }

    setState(Error);
    emit playbackError(QCoreApplication::translate(
        "YaMusic", "Нет подключения к сети — трек не скачан"));
    updatePreloadWindow();
    return;
  }

  // Подмена цензурной версии: если включён censorBypass и для трека есть
  // нецензурная замена (и пользователь не выбрал «оригинал») — играем её
  // напрямую, не запрашивая стрим Яндекса.
  if (wouldReplaceForCensor(track)) {
    const QString replacementUrl = m_censorService->replacementUrl(track.id);

    if (!replacementUrl.isEmpty()) {
      m_currentCodec.clear();
      m_currentBitrate = 0;
      emit streamQualityInfoChanged();
      playStream(track.id, replacementUrl);
      updatePreloadWindow();
      return;
    }
  }

  // Скачанный через очередь загрузок трек играет с диска: старт без
  // ожидания сети. Проверяем после подмены версии, иначе играла бы
  // цензурная копия.
  const QString downloadedPath = downloadedPathFor(track);

  if (!downloadedPath.isEmpty()) {
    playCachedFile(track, downloadedPath);
    updatePreloadWindow();
    return;
  }

  // Трек, который успел скачаться заранее, играет с диска: старт без
  // ожидания сети. Проверяем после подмены версии, иначе играла бы
  // цензурная копия.
  const QString cachedPath = m_preloader != nullptr ? m_preloader->cachedPath(track) : QString();

  if (!cachedPath.isEmpty()) {
    playCachedFile(track, cachedPath);
    updatePreloadWindow();
    return;
  }

  m_streamService->loadStreamInfo(track.id, quality);
  updatePreloadWindow();
}

void PlaybackController::playFromSource(
    const QList<Track> &tracks,
    int index,
    const QString &sourceTitle,
    const QString &sourceType,
    const QString &sourceId) {
  if (index < 0 || index >= tracks.size()) {
    setState(Error);
    emit playbackError(QCoreApplication::translate("YaMusic", "Некорректный индекс трека"));
    return;
  }

  const Track track = tracks.at(index);

  if (track.id.isEmpty()) {
    setState(Error);
    emit playbackError(QCoreApplication::translate("YaMusic", "Некорректный трек"));
    return;
  }

  m_queueService->clear();
  m_queueService->addTracks(tracks);
  m_queueService->setCurrentIndex(index);

  if (!sourceTitle.isEmpty()) {
    m_queueService->setSource(
        sourceTitle,
        sourceType,
        sourceId);
  }

  playTrack(track);
}

void PlaybackController::playQueue() {
  const Track track =
      m_queueService->currentTrack();

  if (track.id.isEmpty()) {
    setState(Error);
    emit playbackError(QCoreApplication::translate("YaMusic", "Очередь пуста"));
    return;
  }

  playTrack(track);
}

void PlaybackController::playCurrent() {
  if (m_currentTrack.id.isEmpty()) {
    playQueue();
    return;
  }

  playTrack(m_currentTrack);
}

void PlaybackController::pause() {
  m_playerService->pause();
}

void PlaybackController::resume() {
  if (m_restoredPositionMs >= 0 && !m_currentTrack.id.isEmpty()) {
    const qint64 startPosition = m_restoredPositionMs;
    playTrack(m_currentTrack, startPosition);
    return;
  }

  m_playerService->play();
}

void PlaybackController::stop() {
  cancelPreparedNext();

  maybeReportPlayback();
  abortStreamProxy();
  m_playerService->stop();
}

bool PlaybackController::next() {
  if (m_queueService->hasNext()) {
    maybeReportPlayback(QStringLiteral("skip"));
    m_queueService->next();
    return playQueueCurrentTrack();
  }

  // Конец партии волны: история и следующая партия живут в PersonalController.
  if (m_queueService->sourceType() == QStringLiteral("myWave") &&
      m_myWaveNavigator) {
    return m_myWaveNavigator(1);
  }

  // Станция не зацикливает уже загруженную партию: на последнем треке
  // AppController запросит у ротора следующую.
  if (m_queueService->repeatMode() == QueueService::RepeatAll &&
      m_queueService->sourceType() != QStringLiteral("station") &&
      m_queueService->count() > 0) {
    maybeReportPlayback(QStringLiteral("skip"));
    m_queueService->setCurrentIndex(0);
    return playQueueCurrentTrack();
  }

  return false;
}

bool PlaybackController::previous() {
  if (m_queueService->hasPrevious()) {
    maybeReportPlayback(QStringLiteral("back_skip"));
    m_queueService->previous();
    return playQueueCurrentTrack();
  }

  // Начало партии волны: вернуться к предыдущей сохранённой партии.
  if (m_queueService->sourceType() == QStringLiteral("myWave") &&
      m_myWaveNavigator) {
    if (m_myWaveNavigator(-1)) return true;
  }

  if (m_queueService->repeatMode() == QueueService::RepeatAll &&
      m_queueService->sourceType() != QStringLiteral("station") &&
      m_queueService->count() > 0) {
    maybeReportPlayback(QStringLiteral("back_skip"));
    m_queueService->setCurrentIndex(
        m_queueService->count() - 1);

    return playQueueCurrentTrack();
  }

  return false;
}

void PlaybackController::setRepeatMode(
    QueueService::RepeatMode mode) {
  // Для станции повтор всей очереди лишний: вместо возврата к первому
  // треку ротор отдаёт новую партию, поэтому режим сводится к RepeatOff.
  if (mode == QueueService::RepeatAll &&
      m_queueService->sourceType() == QStringLiteral("station")) {
    mode = QueueService::RepeatOff;
  }
  m_queueService->setRepeatMode(mode);
}

QueueService::RepeatMode
PlaybackController::repeatMode() const {
  return m_queueService->repeatMode();
}

void PlaybackController::cycleRepeatMode() {
  if (m_queueService->sourceType() == QStringLiteral("station")) {
    // У станции доступны только обычный режим и повтор текущего трека.
    const QueueService::RepeatMode next =
        m_queueService->repeatMode() == QueueService::RepeatOne
            ? QueueService::RepeatOff
            : QueueService::RepeatOne;
    m_queueService->setRepeatMode(next);
    return;
  }
  m_queueService->cycleRepeatMode();
}

bool PlaybackController::shuffleEnabled() const {
  return m_queueService->shuffleEnabled();
}

void PlaybackController::setShuffleEnabled(
    bool enabled) {
  m_queueService->setShuffleEnabled(enabled);
}

void PlaybackController::toggleShuffle() {
  m_queueService->toggleShuffle();
}

void PlaybackController::setState(
    PlaybackState state) {
  if (m_state == state)
    return;

  m_state = state;
  emit stateChanged();
}

void PlaybackController::restoreLastSession() {
  QSettings settings;
  const QByteArray data = settings.value(QStringLiteral("playback/session")).toByteArray();

  if (data.isEmpty()) return;

  const ::PlaybackState::Snapshot snapshot = ::PlaybackState::deserialize(data);

  if (!snapshot.isValid()) return;

  if (!snapshot.tracks.isEmpty()) {
    m_queueService->restoreTracks(snapshot.tracks, snapshot.currentIndex);
  } else if (!snapshot.currentTrack.id.isEmpty()) {
    m_queueService->restoreTracks({snapshot.currentTrack}, 0);
  }

  if (!snapshot.sourceTitle.isEmpty() || !snapshot.sourceType.isEmpty() ||
      !snapshot.sourceId.isEmpty()) {
    m_queueService->setSource(snapshot.sourceTitle, snapshot.sourceType, snapshot.sourceId);
  }

  const Track current =
      snapshot.currentTrack.id.isEmpty() ? m_queueService->currentTrack() : snapshot.currentTrack;

  if (current.id.isEmpty()) return;

  m_currentTrack = current;
  m_currentCodec.clear();
  m_currentBitrate = 0;
  m_restoredDurationMs = current.durationMs > 0 ? current.durationMs : 0;

  const qint64 maxPosition = m_restoredDurationMs > 0 ? m_restoredDurationMs : snapshot.positionMs;
  m_restoredPositionMs = qBound<qint64>(0, snapshot.positionMs, qMax<qint64>(0, maxPosition));
  m_state = Paused;

  emit currentTrackChanged();
  emit stateChanged();
  emit positionChanged();
}

void PlaybackController::saveSessionState() const {
  const Track current =
      !m_currentTrack.id.isEmpty() ? m_currentTrack : m_queueService->currentTrack();

  QSettings settings;

  if (current.id.isEmpty() && m_queueService->count() == 0) {
    settings.remove(QStringLiteral("playback/session"));
    return;
  }

  const QByteArray data = ::PlaybackState::serialize(
      m_queueService->tracks(), m_queueService->currentIndex(), current, position(),
      m_queueService->sourceTitle(), m_queueService->sourceType(), m_queueService->sourceId());

  settings.setValue(QStringLiteral("playback/session"), data);
}

void PlaybackController::scheduleSessionSave() {
  if (m_sessionSaveTimer.isActive()) return;

  m_sessionSaveTimer.start();
}

void PlaybackController::handleStreamUrl(
    const QString &trackId,
    const QString &url) {
  if (trackId.isEmpty()) {
    return;
  }

  // Поток следующего трека под предстоящий переход: он ещё не текущий.
  if (trackId == m_crossfadeRequestTrackId &&
      trackId != m_currentTrack.id) {
    startCrossfadeStream(trackId, url);
    return;
  }

  if (trackId != m_currentTrack.id) {
    return;
  }

  if (url.trimmed().isEmpty()) {
    setState(Error);
    emit playbackError(QCoreApplication::translate("YaMusic", "Stream URL пуст"));
    return;
  }

  if (m_playerService == nullptr) {
    setState(Error);
    emit playbackError(
        QCoreApplication::translate("YaMusic", "PlayerService недоступен"));
    return;
  }

  playStream(trackId, url);
}

void PlaybackController::playStream(
    const QString &trackId,
    const QString &streamUrl) {
  if (trackId.isEmpty() ||
      streamUrl.trimmed().isEmpty()) {
    setState(Error);
    emit playbackError(
        "Stream play: empty args");
    return;
  }

  abortStreamProxy();

  StreamProxy *proxy = openStreamProxy(streamUrl);

  if (proxy == nullptr) {
    setState(Error);
    emit playbackError(
        "Stream play: empty args");
    return;
  }

  m_streamProxy = proxy;
  m_pendingStreamTrackId = trackId;

  connect(
      proxy,
      &StreamProxy::networkError,
      this,
      [this](const QString &message) {
        if (m_state == Error)
          return;

        setState(Error);

        emit playbackError(
            "Stream download failed: " + message);
      });

  m_playerService->playDevice(proxy);
}

StreamProxy *PlaybackController::openStreamProxy(
    const QString &streamUrl) {
  return m_proxies != nullptr ? m_proxies->open(streamUrl) : nullptr;
}

void PlaybackController::retireProxy(StreamProxy *&proxy) {
  if (m_proxies != nullptr) m_proxies->retire(proxy);
}

void PlaybackController::abortStreamProxy() {
  retireProxy(m_streamProxy);
  retireProxy(m_fadingProxy);

  m_pendingStreamTrackId.clear();

  resetCrossfadeStream();
}

void PlaybackController::releaseStaleProxies() {
  if (m_proxies != nullptr) m_proxies->releaseStale();
}

void PlaybackController::playCachedFile(const Track &track, const QString &path) {
  const QString identity = TrackCache::identityFor(track.id);

  // Отметка «играли»: по времени файла кэш решает, что вытеснять.
  m_trackCache->touch(identity);
  // Кодек и битрейт лежат рядом с файлом: через сеть о них уже не спросить.
  m_trackCache->loadMeta(identity, &m_currentCodec, &m_currentBitrate);
  emit streamQualityInfoChanged();

  m_playerService->setTrackDuration(track.durationMs);
  m_playerService->playUrl(QUrl::fromLocalFile(path).toString());
}

void PlaybackController::playLocalFile(const Track &track) {
  const QString path = track.localPath.trimmed();

  if (path.isEmpty() || !QFileInfo(path).isFile()) {
    setState(Error);
    emit playbackError(
        QCoreApplication::translate("YaMusic", "Локальный файл не найден: %1").arg(path));
    return;
  }

  m_currentCodec.clear();
  m_currentBitrate = 0;
  emit streamQualityInfoChanged();

  m_playerService->setTrackDuration(track.durationMs);
  m_playerService->playUrl(QUrl::fromLocalFile(path).toString());
}

void PlaybackController::updatePreloadWindow() {
  if (m_preloader == nullptr) return;

  // В офлайне не пытаемся качать следующие треки: сеть недоступна.
  if (isOffline()) {
    m_preloader->setUpcoming({});
    return;
  }

  const QList<Track> queueTracks = m_queueService->tracks();
  const int currentIndex = m_queueService->currentIndex();
  QList<Track> upcoming;

  for (int i = currentIndex + 1; i < queueTracks.size(); ++i) {
    const Track &track = queueTracks.at(i);

    if (track.id.isEmpty()) continue;
    // Локальные треки уже на диске — предзагрузка им не нужна.
    if (track.isLocal()) continue;
    // Скачанные через очередь загрузок уже на диске.
    if (m_downloadService != nullptr && m_downloadService->isTrackDownloaded(track.id)) {
      continue;
    }
    // Треки без прав сервер не отдаст — качать их нечего.
    if (!track.available) continue;
    // Заменённая версия играет с чужого адреса, из кэша не заиграет.
    if (wouldReplaceForCensor(track)) continue;

    upcoming.append(track);
  }

  m_preloader->setUpcoming(upcoming);
}

bool PlaybackController::wouldReplaceForCensor(const Track &track) const {
  if (m_censorService == nullptr || m_qualityController == nullptr) return false;
  if (track.id.isEmpty()) return false;
  // У локального файла нет серверной замены версии.
  if (track.isLocal()) return false;
  if (!m_qualityController->censorBypass()) return false;
  if (m_qualityController->prefersOriginal(track.id)) return false;

  return !m_censorService->replacementUrl(track.id).isEmpty();
}

void PlaybackController::checkCrossfade() {
  if (m_crossfading) return;
  if (m_state != Playing) return;

  const int fadeMs = m_playerService->crossfadeMs();

  if (fadeMs <= 0) {
    checkGaplessNext();
    return;
  }

  // Затухание включили — заготовка на свободном голосе больше не нужна.
  cancelPreparedNext();

  // Повтор одного трека перехода не предполагает.
  if (m_queueService->repeatMode() == QueueService::RepeatOne) return;
  if (!m_queueService->hasNext()) return;

  const qint64 duration = m_playerService->duration();

  if (!Playback::isCrossfadePossible(duration, fadeMs)) return;

  const qint64 position = m_playerService->position();

  const Track nextTrack = m_queueService->trackAt(m_queueService->currentIndex() + 1);

  if (nextTrack.id.isEmpty()) return;

  // Скачанный или локальный файл уже на диске; иначе берём готовый кэш.
  QString nextPath;

  if (nextTrack.isLocal()) {
    nextPath = QFileInfo::exists(nextTrack.localPath) ? nextTrack.localPath : QString();
  } else {
    nextPath = downloadedPathFor(nextTrack);
    if (nextPath.isEmpty() && m_preloader != nullptr) {
      nextPath = m_preloader->cachedPath(nextTrack);
    }
  }

  if (!nextPath.isEmpty()) {
    if (!Playback::isCrossfadeStartDue(position, duration, fadeMs)) return;

    beginCrossfade(nextTrack, nextPath);
    return;
  }

  // Локальный файл без файла на диске потоком из сети не заменить.
  if (nextTrack.isLocal()) return;

  // В офлайне поток не поднять — следующий трек заиграет обычным путём.
  if (isOffline()) return;

  // Трек без прав сервер не отдаст — качать его нечего.
  if (!nextTrack.available) return;

  // Нескачанный трек тянем потоком: запрос уходит с запасом на сеть, а
  // затухание начинается, когда поток готов отдавать звук. Иначе переход
  // открывался бы тишиной, пока подтягивается сеть.
  if (m_crossfadeRequestTrackId != nextTrack.id) {
    if (!Playback::isCrossfadePrepareDue(position, duration, fadeMs)) return;

    requestCrossfadeStream(nextTrack);
    return;
  }

  if (!Playback::isCrossfadeStartDue(position, duration, fadeMs)) return;
  if (m_incomingProxy == nullptr || !m_incomingProxy->isPrimed()) return;

  beginStreamedCrossfade(nextTrack, m_incomingProxy);
}

void PlaybackController::checkGaplessNext() {
  if (!m_playerService->gaplessEnabled()) {
    cancelPreparedNext();
    return;
  }

  if (m_queueService->repeatMode() == QueueService::RepeatOne) {
    cancelPreparedNext();
    return;
  }

  if (!m_queueService->hasNext()) {
    cancelPreparedNext();
    return;
  }

  const Track nextTrack = m_queueService->trackAt(m_queueService->currentIndex() + 1);

  if (nextTrack.id.isEmpty() || !nextTrack.available || wouldReplaceForCensor(nextTrack)) {
    cancelPreparedNext();
    return;
  }

  if (m_preparedTrackId == nextTrack.id && m_playerService->hasPreparedNext()) return;

  // Готовить имеет смысл только трек, который уже лежит на диске: стрим
  // поднимается своим путём и заранее неизвестен. Скачанный и локальный
  // файл готовятся по своему пути на диске.
  QString nextPath;

  if (nextTrack.isLocal()) {
    nextPath = QFileInfo::exists(nextTrack.localPath) ? nextTrack.localPath : QString();
  } else {
    nextPath = downloadedPathFor(nextTrack);
    if (nextPath.isEmpty() && m_preloader != nullptr) {
      nextPath = m_preloader->cachedPath(nextTrack);
    }
  }

  if (nextPath.isEmpty()) {
    cancelPreparedNext();
    return;
  }

  if (!Playback::isGaplessPrepareDue(m_playerService->position(),
                                     m_playerService->duration())) {
    return;
  }

  cancelPreparedNext();

  if (m_playerService->prepareNextUrl(QUrl::fromLocalFile(nextPath).toString())) {
    m_preparedTrackId = nextTrack.id;
  }
}

void PlaybackController::cancelPreparedNext() {
  m_preparedTrackId.clear();

  if (m_playerService != nullptr) {
    m_playerService->clearPreparedNext();
  }
}

QString PlaybackController::currentQuality() const {
  return m_qualityController ? m_qualityController->quality()
                             : QStringLiteral("high");
}

void PlaybackController::requestCrossfadeStream(const Track &nextTrack) {
  resetCrossfadeStream();

  if (m_trackService == nullptr) return;

  m_crossfadeRequestTrackId = nextTrack.id;

  // Заменённая версия играет с чужого адреса: поток берём сразу по ней,
  // у Яндекса такой трек не спрашиваем.
  if (wouldReplaceForCensor(nextTrack)) {
    const QString replacementUrl = m_censorService->replacementUrl(nextTrack.id);

    if (!replacementUrl.isEmpty()) {
      startCrossfadeStream(nextTrack.id, replacementUrl);
      return;
    }
  }

  m_streamService->loadStreamInfo(nextTrack.id, currentQuality());
}

void PlaybackController::startCrossfadeStream(const QString &trackId, const QString &url) {
  if (trackId != m_crossfadeRequestTrackId) return;
  if (m_incomingProxy != nullptr) return;
  if (url.trimmed().isEmpty()) return;

  StreamProxy *proxy = openStreamProxy(url);

  if (proxy == nullptr) return;

  m_incomingProxy = proxy;

  connect(
      proxy,
      &StreamProxy::networkError,
      this,
      [this, proxy](const QString &) {
        // Поток не поднялся: трек заиграет обычным стримом в свой черёд.
        // Запрос при этом не повторяем — сеть уже не ответила.
        if (proxy != m_incomingProxy) return;

        retireProxy(m_incomingProxy);
      });
}

void PlaybackController::resetCrossfadeStream() {
  retireProxy(m_incomingProxy);

  m_crossfadeRequestTrackId.clear();
}

void PlaybackController::switchToTrack(const Track &nextTrack) {
  // Уходящий трек доиграл свою часть — отчитываемся за него и только после
  // этого переключаемся, иначе отчёт ушёл бы на следующий трек.
  maybeReportPlayback();
  resetReportState();

  m_queueService->next();

  m_currentTrack = nextTrack;
  m_currentCodec.clear();
  m_currentBitrate = 0;

  if (!nextTrack.isLocal()) {
    const QString identity = TrackCache::identityFor(nextTrack.id);
    m_trackCache->touch(identity);
    m_trackCache->loadMeta(identity, &m_currentCodec, &m_currentBitrate);
  }

  m_playerService->setTrackDuration(nextTrack.durationMs);

  emit currentTrackChanged();
  emit streamQualityInfoChanged();
}

void PlaybackController::beginCrossfade(const Track &nextTrack, const QString &path) {
  // Поток, поднятый под этот переход, больше не нужен: играем с диска.
  resetCrossfadeStream();

  switchToTrack(nextTrack);

  // Поток уходящего трека читается до конца затухания: уводим его из слота
  // играющего, чтобы его не вытеснил поток приходящего.
  m_fadingProxy = m_streamProxy;
  m_streamProxy = nullptr;

  m_playerService->playUrlFading(QUrl::fromLocalFile(path).toString());
  m_crossfading = m_playerService->isCrossfading();

  if (!m_crossfading) retireProxy(m_fadingProxy);

  updatePreloadWindow();
}

void PlaybackController::beginStreamedCrossfade(const Track &nextTrack, StreamProxy *proxy) {
  if (proxy == nullptr) return;

  switchToTrack(nextTrack);

  // Поток приходящего трека становится играющим, поток уходящего ещё
  // читается, пока идёт затухание.
  m_fadingProxy = m_streamProxy;
  m_streamProxy = proxy;
  m_incomingProxy = nullptr;
  m_pendingStreamTrackId = nextTrack.id;
  m_crossfadeRequestTrackId.clear();

  m_playerService->playDeviceFading(proxy);
  m_crossfading = m_playerService->isCrossfading();

  // Затухания не вышло (трек уже доиграл): уходящий голос остановлен, его
  // поток отпускаем сразу.
  if (!m_crossfading) retireProxy(m_fadingProxy);

  updatePreloadWindow();
}

bool PlaybackController::playQueueCurrentTrack() {
  const Track track =
      m_queueService->currentTrack();

  if (track.id.isEmpty())
    return false;

  playTrack(track);
  return true;
}

void PlaybackController::handlePlaybackFinished() {
  // Следующий трек уже открыт на свободном голосе: запускаем его сразу,
  // без паузы на загрузку источника.
  if (m_queueService->repeatMode() != QueueService::RepeatOne &&
      m_queueService->hasNext() && !m_preparedTrackId.isEmpty() &&
      m_playerService->hasPreparedNext()) {
    const Track nextTrack = m_queueService->trackAt(m_queueService->currentIndex() + 1);

    if (nextTrack.id == m_preparedTrackId) {
      switchToTrack(nextTrack);
      m_preparedTrackId.clear();

      // Уходящий трек доиграл: его поток больше не нужен.
      retireProxy(m_streamProxy);

      m_playerService->playPreparedNext();
      updatePreloadWindow();
      return;
    }

    cancelPreparedNext();
  }

  // Поток следующего трека успел догрузиться, пока доигрывал текущий:
  // доводим переход им — без нового запроса к сети и без паузы.
  if (m_queueService->repeatMode() != QueueService::RepeatOne &&
      m_queueService->hasNext() &&
      m_incomingProxy != nullptr && m_incomingProxy->isPrimed()) {
    const Track nextTrack = m_queueService->trackAt(m_queueService->currentIndex() + 1);

    if (!nextTrack.id.isEmpty() && nextTrack.id == m_crossfadeRequestTrackId) {
      beginStreamedCrossfade(nextTrack, m_incomingProxy);
      return;
    }
  }

  maybeReportPlayback(QStringLiteral("finish"));

  const QueueService::RepeatMode mode =
      m_queueService->repeatMode();

  if (mode == QueueService::RepeatOne) {
    if (playQueueCurrentTrack())
      return;

    setState(Stopped);
    return;
  }

  if (m_queueService->hasNext()) {
    m_queueService->next();

    if (playQueueCurrentTrack())
      return;
  }

  if (mode == QueueService::RepeatAll &&
      m_queueService->sourceType() != QStringLiteral("station") &&
      m_queueService->count() > 0) {
    m_queueService->setCurrentIndex(0);

    if (playQueueCurrentTrack())
      return;
  }

  const QString sourceType =
      m_queueService->sourceType();

  const QString sourceTitle =
      m_queueService->sourceTitle();

  setState(Stopped);

  emit playlistExhausted(
      sourceType,
      sourceTitle);
}

void PlaybackController::setUidProvider(
    const std::function<QString()> &provider) {
  m_reporter.setUidProvider(provider);
}

void PlaybackController::setDownloadService(DownloadService *downloadService) {
  m_downloadService = downloadService;
}

void PlaybackController::setConnectivityMonitor(ConnectivityMonitor *connectivity) {
  m_connectivity = connectivity;
}

void PlaybackController::setPlayReportSink(
    const std::function<void(const PlayReport &)> &sink) {
  m_playReportSink = sink;
}

QString PlaybackController::downloadedPathFor(const Track &track) const {
  if (m_downloadService == nullptr) return {};
  return m_downloadService->downloadedPath(track.id);
}

bool PlaybackController::isOffline() const {
  return m_connectivity != nullptr && !m_connectivity->isOnline();
}

void PlaybackController::setMyWaveNavigator(
    const std::function<bool(int)> &navigator) {
  m_myWaveNavigator = navigator;
}

void PlaybackController::maybeReportPlayback(const QString &reason) {
  // Локальные треки в API Яндекса не отправляются.
  if (m_currentTrack.isLocal()) return;
  if (m_trackService == nullptr && !m_playReportSink) return;

  const std::optional<PlayReport> report = m_reporter.build(
      m_currentTrack, reason, m_queueService->sourceType(), m_queueService->sourceId(),
      qMax<qint64>(0, m_playerService->position()), m_playerService->duration(),
      m_playerService->audioOutputName());

  if (!report.has_value()) return;

  if (m_playReportSink) {
    m_playReportSink(*report);
    return;
  }

  m_trackService->reportPlayback(*report);
}

void PlaybackController::beginListen() {
  m_reporter.begin();
}

void PlaybackController::resetReportState() {
  m_reporter.reset();
}