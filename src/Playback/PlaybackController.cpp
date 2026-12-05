#include "PlaybackController.h"
#include <QCoreApplication>

#include "../Core/AudioQualityController.h"
#include "../MediaControls/MediaControlsFactory.h"
#include "../Player/GaplessPolicy.h"
#include "../Player/PlayerService.h"
#include "../Player/StreamProxy.h"
#include "../Player/TrackCache.h"
#include "../Yandex/Catalog/CensorService.h"
#include "../Yandex/Catalog/TrackService.h"
#include "Preloader.h"

#include <QDir>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QRandomGenerator>
#include <QStandardPaths>
#include <QUrl>

#include <utility>

static QString coverCacheDir() {
  return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
         QStringLiteral("/covers");
}

// Шаг проверки перехода: полсекунды достаточно, чтобы не промахнуться
// мимо начала затухания, и незаметно по нагрузке.
static constexpr int kCrossfadeCheckMs = 500;

// Запас на сеть перед началом перехода: поток следующего трека
// запрашивается заранее, чтобы к началу затухания он уже отдавал звук.
static constexpr int kCrossfadeLeadMs = 4000;

// Запрос аудио-потока: играющий трек и трек, готовящийся к переходу,
// ходят одним и тем же путём.
static QNetworkRequest makeStreamRequest(const QString &streamUrl) {
  QNetworkRequest request{QUrl(streamUrl)};

  request.setHeader(
      QNetworkRequest::UserAgentHeader,
      QStringLiteral("YaMusic/1.0 (Qt)"));

  request.setAttribute(
      QNetworkRequest::RedirectPolicyAttribute,
      QNetworkRequest::NoLessSafeRedirectPolicy);

  // Долгие аудио-стримы надёжнее по HTTP/1.1: на HTTP/2 сервер
  // Яндекса сбрасывает соединение («Server refused a stream»),
  // что приводит к обрыву SSL и чтению из закрытого сокета.
  request.setAttribute(
      QNetworkRequest::Http2AllowedAttribute,
      false);

  return request;
}

static QString coverFilePath(const QString &trackId) {
  return coverCacheDir() +
         QStringLiteral("/") +
         trackId +
         QStringLiteral(".jpg");
}

PlaybackController::PlaybackController(
    TrackService *trackService,
    PlayerService *playerService,
    QueueService *queueService,
    AudioQualityController *qualityController,
    CensorService *censorService,
    QObject *parent)
    : QObject(parent),
      m_trackService(trackService),
      m_playerService(playerService),
      m_queueService(queueService),
      m_qualityController(qualityController),
      m_censorService(censorService),
      m_coverNetwork(new QNetworkAccessManager(this)),
      m_streamNetwork(new QNetworkAccessManager(this)) {
  Q_ASSERT(m_trackService != nullptr);
  Q_ASSERT(m_playerService != nullptr);
  Q_ASSERT(m_queueService != nullptr);
  Q_ASSERT(m_qualityController != nullptr);

  setupSystemMediaControls();

  // Кэш и предзагрузка: треки после играющего качаются заранее, чтобы
  // следующий стартовал с диска, не дожидаясь сети.
  m_trackCache = std::make_unique<TrackCache>();
  m_preloader = new Playback::Preloader(m_trackCache.get(), m_trackService, this);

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
      m_trackService,
      &TrackService::streamUrlReceived,
      this,
      [this](
          const QString &trackId,
          const QString &url) {
        handleStreamUrl(trackId, url);
      });

  connect(
      m_trackService,
      &TrackService::streamQualityReceived,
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
      m_trackService,
      &TrackService::errorOccurred,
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
}

PlaybackController::~PlaybackController() {
  for (StreamProxy *proxy : std::as_const(m_staleProxies)) {
    proxy->abort();
    proxy->deleteLater();
  }

  m_staleProxies.clear();
}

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
  return m_systemMediaControls.get();
}

TrackCache *PlaybackController::trackCache() const {
  return m_trackCache.get();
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

void PlaybackController::playTrack(const Track &track) {
  if (track.id.isEmpty()) {
    setState(Error);
    emit playbackError(QCoreApplication::translate("YaMusic", "Некорректный трек"));
    return;
  }

  const bool changingTrack =
      !m_currentTrack.id.isEmpty() &&
      m_currentTrack.id != track.id;

  if (changingTrack)
    maybeReportPlayback();

  // Новое прослушивание начинается только при смене трека или после
  // остановки: пауза и повторное нажатие play не должны слать второй отчёт.
  const bool newListen =
      changingTrack || m_currentTrack.id.isEmpty() ||
      m_state == Stopped || m_state == Idle || m_state == Error;

  if (newListen)
    beginListen();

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

  if (m_trackService == nullptr) {
    setState(Error);
    emit playbackError(QCoreApplication::translate("YaMusic", "TrackService недоступен"));
    return;
  }

  const QString quality = currentQuality();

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

  // Трек, который успел скачаться заранее, играет с диска: старт без
  // ожидания сети. Проверяем после подмены версии, иначе играла бы
  // цензурная копия.
  const QString cachedPath = m_preloader != nullptr ? m_preloader->cachedPath(track) : QString();

  if (!cachedPath.isEmpty()) {
    playCachedFile(track, cachedPath);
    updatePreloadWindow();
    return;
  }

  m_trackService->loadStreamInfo(track.id, quality);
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
  if (m_queueService->sourceType() == QStringLiteral("myWave")) {
    bool handled = false;
    emit myWaveNavigationRequested(1, &handled);
    return handled;
  }

  if (m_queueService->repeatMode() ==
          QueueService::RepeatAll &&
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
  if (m_queueService->sourceType() == QStringLiteral("myWave")) {
    bool handled = false;
    emit myWaveNavigationRequested(-1, &handled);
    if (handled) return true;
  }

  if (m_queueService->repeatMode() ==
          QueueService::RepeatAll &&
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
  m_queueService->setRepeatMode(mode);
}

QueueService::RepeatMode
PlaybackController::repeatMode() const {
  return m_queueService->repeatMode();
}

void PlaybackController::cycleRepeatMode() {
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
  if (streamUrl.trimmed().isEmpty())
    return nullptr;

  QNetworkReply *reply =
      m_streamNetwork->get(makeStreamRequest(streamUrl));

  reply->setReadBufferSize(1024 * 1024);

  auto *proxy = new StreamProxy(this);

  proxy->setReply(reply);

  return proxy;
}

void PlaybackController::retireProxy(StreamProxy *&proxy) {
  if (proxy == nullptr)
    return;

  proxy->abort();
  m_staleProxies.append(proxy);
  proxy = nullptr;
}

void PlaybackController::abortStreamProxy() {
  retireProxy(m_streamProxy);
  retireProxy(m_fadingProxy);

  m_pendingStreamTrackId.clear();

  resetCrossfadeStream();
}

void PlaybackController::releaseStaleProxies() {
  for (StreamProxy *proxy : std::as_const(m_staleProxies))
    proxy->deleteLater();

  m_staleProxies.clear();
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

void PlaybackController::updatePreloadWindow() {
  if (m_preloader == nullptr) return;

  const QList<Track> queueTracks = m_queueService->tracks();
  const int currentIndex = m_queueService->currentIndex();
  QList<Track> upcoming;

  for (int i = currentIndex + 1; i < queueTracks.size(); ++i) {
    const Track &track = queueTracks.at(i);

    if (track.id.isEmpty()) continue;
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

  // Короткие треки не сшиваем: переход занял бы половину песни.
  if (duration <= fadeMs + 2000) return;

  const qint64 position = m_playerService->position();

  const Track nextTrack = m_queueService->trackAt(m_queueService->currentIndex() + 1);

  if (nextTrack.id.isEmpty()) return;

  // Трек, скачанный заранее, играет с диска: ждать нечего, переход
  // начинается ровно в свой срок.
  const QString nextPath = m_preloader != nullptr ? m_preloader->cachedPath(nextTrack) : QString();

  if (!nextPath.isEmpty()) {
    if (position < duration - fadeMs) return;

    beginCrossfade(nextTrack, nextPath);
    return;
  }

  // Трек без прав сервер не отдаст — качать его нечего.
  if (!nextTrack.available) return;

  // Нескачанный трек тянем потоком: запрос уходит с запасом на сеть, а
  // затухание начинается, когда поток готов отдавать звук. Иначе переход
  // открывался бы тишиной, пока подтягивается сеть.
  if (m_crossfadeRequestTrackId != nextTrack.id) {
    if (position < duration - fadeMs - kCrossfadeLeadMs) return;

    requestCrossfadeStream(nextTrack);
    return;
  }

  if (position < duration - fadeMs) return;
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

  // Готовить имеет смысл только трек, который уже лежит в кэше: стрим
  // поднимается своим путём и заранее неизвестен.
  const QString nextPath = m_preloader != nullptr ? m_preloader->cachedPath(nextTrack) : QString();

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

  m_trackService->loadStreamInfo(nextTrack.id, currentQuality());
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
  const QString identity = TrackCache::identityFor(nextTrack.id);

  // Уходящий трек доиграл свою часть — отчитываемся за него и только после
  // этого переключаемся, иначе отчёт ушёл бы на следующий трек.
  maybeReportPlayback();
  resetReportState();

  m_queueService->next();

  m_currentTrack = nextTrack;
  m_currentCodec.clear();
  m_currentBitrate = 0;

  m_trackCache->touch(identity);
  m_trackCache->loadMeta(identity, &m_currentCodec, &m_currentBitrate);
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

static QString normalizeCoverUri(
    const QString &uri) {
  if (uri.isEmpty())
    return {};

  QString result = uri;

  result.replace(
      QStringLiteral("%%"),
      QStringLiteral("1000x1000"));

  if (!result.contains(QStringLiteral("://")))
    result.prepend(QStringLiteral("https://"));

  return result;
}

static SystemMediaControls::Metadata
makeMediaMetadata(const Track &track) {
  SystemMediaControls::Metadata metadata;

  metadata.title = track.title;

  metadata.artist =
      track.artists.isEmpty()
          ? QString()
          : track.artists.first().name;

  metadata.album =
      track.albums.isEmpty()
          ? QString()
          : track.albums.first().title;

  metadata.durationMs = track.durationMs;
  metadata.trackId = track.id;

  const QString cached =
      coverFilePath(track.id);

  if (QFile::exists(cached)) {
    metadata.coverUrl =
        QUrl::fromLocalFile(cached).toString();
  } else {
    metadata.coverUrl =
        normalizeCoverUri(track.coverUri);
  }

  return metadata;
}

static QString mprisLoopStatus(
    QueueService::RepeatMode mode) {
  switch (mode) {
  case QueueService::RepeatOff:
    return QStringLiteral("None");

  case QueueService::RepeatOne:
    return QStringLiteral("Track");

  case QueueService::RepeatAll:
    return QStringLiteral("Playlist");
  }

  return QStringLiteral("None");
}

void PlaybackController::setupSystemMediaControls() {
  m_systemMediaControls =
      MediaControlsFactory::create(this);

  if (m_systemMediaControls == nullptr)
    return;

  connect(
      m_systemMediaControls.get(),
      &SystemMediaControls::playRequested,
      this,
      &PlaybackController::resume);

  connect(
      m_systemMediaControls.get(),
      &SystemMediaControls::pauseRequested,
      this,
      &PlaybackController::pause);

  connect(
      m_systemMediaControls.get(),
      &SystemMediaControls::togglePlayPauseRequested,
      this,
      [this]() {
        if (state() == Playing)
          pause();
        else
          resume();
      });

  connect(
      m_systemMediaControls.get(),
      &SystemMediaControls::nextRequested,
      this,
      &PlaybackController::next);

  connect(
      m_systemMediaControls.get(),
      &SystemMediaControls::previousRequested,
      this,
      &PlaybackController::previous);

  connect(
      m_systemMediaControls.get(),
      &SystemMediaControls::seekRequested,
      this,
      [this](qint64 positionMs) {
        m_playerService->seek(positionMs);
      });

  connect(
      this,
      &PlaybackController::currentTrackChanged,
      this,
      [this]() {
        if (!m_systemMediaControls->isEnabled())
          m_systemMediaControls->setEnabled(true);

        const auto metadata =
            makeMediaMetadata(m_currentTrack);

        m_systemMediaControls->setMetadata(metadata);
        m_systemMediaControls->setDuration(
            metadata.durationMs);

        fetchCurrentCover();
      });

  connect(
      this,
      &PlaybackController::stateChanged,
      this,
      [this]() {
        switch (m_state) {
        case Playing:
          m_systemMediaControls->setPlaybackStatus(
              SystemMediaControls::PlaybackStatus::Playing);
          break;

        case Paused:
          m_systemMediaControls->setPlaybackStatus(
              SystemMediaControls::PlaybackStatus::Paused);
          break;

        default:
          m_systemMediaControls->setPlaybackStatus(
              SystemMediaControls::PlaybackStatus::Stopped);
          break;
        }
      });

  connect(
      this,
      &PlaybackController::repeatModeChanged,
      this,
      [this]() {
        m_systemMediaControls->setLoopStatus(
            mprisLoopStatus(
                m_queueService->repeatMode()));
      });

  connect(
      this,
      &PlaybackController::shuffleChanged,
      this,
      [this]() {
        m_systemMediaControls->setShuffle(
            m_queueService->shuffleEnabled());
      });

  m_systemMediaControls->setEnabled(true);
}

void PlaybackController::fetchCurrentCover() {
  if (m_currentTrack.id.isEmpty() ||
      m_currentTrack.coverUri.isEmpty()) {
    return;
  }

  const QString cached =
      coverFilePath(m_currentTrack.id);

  if (QFile::exists(cached))
    return;

  const QString url =
      normalizeCoverUri(m_currentTrack.coverUri);

  m_pendingCoverUri =
      m_currentTrack.coverUri;

  QNetworkRequest request{QUrl(url)};

  request.setHeader(
      QNetworkRequest::UserAgentHeader,
      QStringLiteral("YaMusic/1.0 (Qt)"));

  request.setAttribute(
      QNetworkRequest::RedirectPolicyAttribute,
      QNetworkRequest::NoLessSafeRedirectPolicy);

  QNetworkReply *reply =
      m_coverNetwork->get(request);

  connect(
      reply,
      &QNetworkReply::finished,
      this,
      [this, reply]() {
        reply->deleteLater();

        if (reply->error() !=
            QNetworkReply::NoError) {
          return;
        }

        const QByteArray data =
            reply->readAll();

        if (data.isEmpty())
          return;

        QDir dir;

        if (!dir.mkpath(coverCacheDir()))
          return;

        QFile file(
            coverFilePath(
                m_currentTrack.id));

        if (!file.open(QIODevice::WriteOnly))
          return;

        file.write(data);
        file.close();

        const auto metadata =
            makeMediaMetadata(m_currentTrack);

        m_systemMediaControls->setMetadata(metadata);
      });
}

void PlaybackController::setUidProvider(
    const std::function<QString()> &provider) {
  m_uidProvider = provider;
}

void PlaybackController::maybeReportPlayback(const QString &reason) {
  if (m_reportSubmitted ||
      m_currentTrack.id.isEmpty()) {
    return;
  }

  if (!m_uidProvider || m_trackService == nullptr)
    return;

  const QString uid =
      m_uidProvider();

  if (uid.isEmpty())
    return;

  const qint64 positionMs =
      qMax<qint64>(0, m_playerService->position());

  const qint64 durationMs =
      m_playerService->duration();

  if (durationMs <= 0)
    return;

  const bool finished =
      reason == QLatin1String("finish");
  const double lengthSeconds = durationMs / 1000.0;
  const double playedSeconds =
      finished ? lengthSeconds
               : qMin(positionMs / 1000.0, lengthSeconds);
  const double endSeconds =
      finished ? lengthSeconds : playedSeconds;

  // Почти сразу пропущенный трек в историю не пишем.
  if (!finished && playedSeconds <= 0.0)
    return;

  m_reportSubmitted = true;

  const QString sourceType =
      m_queueService->sourceType();
  const QString sourceId =
      m_queueService->sourceId();

  PlayReport report;
  report.trackId = m_currentTrack.id;
  report.uid = uid;
  report.changeReason = reason;
  report.trackLengthSeconds = lengthSeconds;
  report.totalPlayedSeconds = playedSeconds;
  report.endPositionSeconds = endSeconds;
  report.startTimestamp = m_listenStartTimestamp;
  report.addTracksToPlayerTime = m_listenAddTime;
  report.repeated = m_listenRepeated;

  if (!m_currentTrack.albums.isEmpty())
    report.albumId = m_currentTrack.albums.first().id;

  // Контекст источника — как у официального клиента. От него зависит,
  // куда сервер запишет прослушивание и что учтёт в рекомендациях.
  if (sourceType == QLatin1String("myWave")) {
    report.context = QStringLiteral("radio");
    report.from = QStringLiteral("desktop-wave_landing_screen-my_wave-radio-default");
    report.contextItem = QStringLiteral("user:onyourwave");
    report.seek = true;
  } else if (sourceType == QLatin1String("station") ||
             sourceType == QLatin1String("artistRadio")) {
    report.context = QStringLiteral("radio");
    report.contextItem = sourceId;
    report.seek = true;
    if (sourceId.isEmpty()) {
      report.from = QStringLiteral("desktop-radio-unknown-default");
    } else {
      QString slug = sourceId;
      slug.replace(QLatin1Char(':'), QLatin1Char('-'));
      report.from = QStringLiteral("desktop-radio-%1-default").arg(slug);
    }
  } else if (sourceType == QLatin1String("album")) {
    report.context = QStringLiteral("album");
    report.from = QStringLiteral("desktop-album-album-default");
    report.contextItem = sourceId;
  } else if (sourceType == QLatin1String("artist")) {
    report.context = QStringLiteral("artist");
    report.from = QStringLiteral("desktop-artist-artist-default");
    report.contextItem = sourceId;
  } else if (sourceType == QLatin1String("playlist")) {
    report.context = QStringLiteral("playlist");
    report.from = QStringLiteral("desktop-playlist-playlist-default");
    report.contextItem = sourceId;
    report.playlistId = sourceId;
  } else if (sourceType == QLatin1String("likes")) {
    report.context = QStringLiteral("playlist");
    report.from = QStringLiteral("desktop-playlist-playlist-default");
    report.contextItem = uid + QStringLiteral(":3");
    report.playlistId = report.contextItem;
  } else if (sourceType == QLatin1String("search")) {
    report.context = QStringLiteral("search");
    report.from = QStringLiteral("desktop-search-search-default");
  } else {
    report.context = QStringLiteral("other");
    report.from = QStringLiteral("desktop-other-other-default");
  }

  m_trackService->reportPlayback(report);
}

void PlaybackController::beginListen() {
  const QDateTime now = QDateTime::currentDateTimeUtc();

  m_listenStartTimestamp =
      now.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'"));
  m_listenAddTime =
      QStringLiteral("%1-%2")
          .arg(QRandomGenerator::global()->generate64() % 10000000000000000ULL,
               16, 10, QLatin1Char('0'))
          .arg(now.toSecsSinceEpoch());
  m_listenRepeated = false;
  m_reportSubmitted = false;
}

void PlaybackController::resetReportState() {
  m_reportSubmitted = false;
}