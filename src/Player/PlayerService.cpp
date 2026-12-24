#include "PlayerService.h"
#include "AudioOutputPolicy.h"
#include "CrossfadeCurve.h"

#include <QAudioDevice>
#include <QCoreApplication>
#include <QEasingCurve>
#include <QMediaDevices>
#include <QSettings>
#include <QVariantAnimation>
#include <cmath>

namespace {

// Шаг рампы перекрёстного затухания: 30 мс незаметны на слух, но дают
// ровный переход и не грузят цикл событий.
constexpr int kFadeTickMs = 30;

// Громкость пишется не на каждое движение бегунка, а через паузу после
// последнего: за одно перетаскивание приходит десяток изменений.
constexpr int kVolumeSaveDelayMs = 300;

// Смена устройства приходит пачкой событий (подключение Bluetooth-гарнитуры
// меняет профиль и дефолт несколько раз подряд), а каждое setDevice()
// пересоздаёт приёмник звука. Поэтому ждём, пока события утихнут.
constexpr int kAudioOutputSwitchDelayMs = 200;

constexpr auto kVolumeKey = "playback/volume";
constexpr auto kQuietVolumeKey = "playback/quietVolume";
constexpr auto kQuietKey = "playback/quiet";

} // namespace

PlayerService::PlayerService(QObject *parent)
    : QObject(parent), m_player(this), m_audioOutput(this), m_secondPlayer(this),
      m_secondOutput(this) {
  QSettings settings;
  bool validVolume = false;
  const float storedVolume =
      settings.value(QString::fromLatin1(kVolumeKey), m_volume).toFloat(&validVolume);

  if (validVolume && std::isfinite(storedVolume)) {
    m_volume = qBound(0.0f, storedVolume, 1.0f);
  }

  bool validQuietVolume = false;
  const float storedQuietVolume =
      settings.value(QString::fromLatin1(kQuietVolumeKey), m_quietVolume)
          .toFloat(&validQuietVolume);

  if (validQuietVolume && std::isfinite(storedQuietVolume)) {
    m_quietVolume = qBound(0.0f, storedQuietVolume, 1.0f);
  }

  m_quiet = settings.value(QString::fromLatin1(kQuietKey), false).toBool();
  m_outputVolume = activeVolume();

  m_volumeFade.setDuration(1000);
  m_volumeFade.setEasingCurve(QEasingCurve::OutCubic);
  connect(&m_volumeFade, &QVariantAnimation::valueChanged, this,
          [this](const QVariant &value) {
            m_outputVolume = value.toFloat();
            applyVolume();
          });

  m_volumeSaveTimer.setSingleShot(true);
  m_volumeSaveTimer.setInterval(kVolumeSaveDelayMs);
  connect(&m_volumeSaveTimer, &QTimer::timeout, this, &PlayerService::saveVolume);

  // Штатный выход не должен терять последнее движение бегунка.
  connect(QCoreApplication::instance(), &QCoreApplication::aboutToQuit, this, [this]() {
    if (m_volumeSaveTimer.isActive()) saveVolume();
  });

  m_audioOutput.setVolume(m_outputVolume);
  m_audioOutput.setMuted(false);
  m_player.setAudioOutput(&m_audioOutput);

  // Второй голос молчит, пока его не позовут в перекрёстный переход.
  m_secondOutput.setVolume(0.0f);
  m_secondOutput.setMuted(true);
  m_secondPlayer.setAudioOutput(&m_secondOutput);

  // Сигналы обоих голосов приходят сюда: наружу пропускаем только те, что
  // относятся к активному. Затухающий голос для внешнего мира молчит —
  // иначе он присылал бы и позицию, и «воспроизведение остановлено».
  auto connectVoice = [this](QMediaPlayer *player, bool second) {
    connect(player, &QMediaPlayer::playbackStateChanged, this,
            [this, second](QMediaPlayer::PlaybackState state) {
              if (second != m_secondVoiceActive) return;

              emit playingChanged();

              switch (state) {
              case QMediaPlayer::PlayingState:
                emit playbackStarted();
                break;
              case QMediaPlayer::PausedState:
                emit playbackPaused();
                break;
              case QMediaPlayer::StoppedState:
                emit playbackStopped();
                break;
              default:
                break;
              }
            });

    connect(player, &QMediaPlayer::mediaStatusChanged, this,
            [this, second](QMediaPlayer::MediaStatus status) {
              if (second != m_secondVoiceActive) return;

              if (status == QMediaPlayer::EndOfMedia) emit playbackFinished();
            });

    connect(player, &QMediaPlayer::positionChanged, this,
            [this, second](qint64 position) {
              if (second != m_secondVoiceActive) return;

              emit positionChanged(position);
            });

    connect(player, &QMediaPlayer::durationChanged, this,
            [this, second](qint64 duration) {
              if (second != m_secondVoiceActive) return;

              emit durationChanged(duration);
            });

    connect(player, &QMediaPlayer::errorOccurred, this,
            [this, second](QMediaPlayer::Error, const QString &errorString) {
              if (second != m_secondVoiceActive) return;

              emit errorOccurred(errorString);
            });
  };

  connectVoice(&m_player, false);
  connectVoice(&m_secondPlayer, true);

  m_fadeTimer.setInterval(kFadeTickMs);
  connect(&m_fadeTimer, &QTimer::timeout, this, [this]() {
    m_fadeElapsedMs += kFadeTickMs;

    if (m_fadeElapsedMs >= m_crossfadeMs) {
      finishFade();
      return;
    }

    applyVolume();
  });

  // Qt запоминает устройство вывода при создании QAudioOutput и сам за
  // системным устройством по умолчанию не следует: без этого каждый
  // следующий трек открывал поток на устройстве, что было при запуске.
  m_audioOutputTimer.setSingleShot(true);
  m_audioOutputTimer.setInterval(kAudioOutputSwitchDelayMs);
  connect(&m_audioOutputTimer, &QTimer::timeout, this, &PlayerService::applyAudioOutput);

  connect(&m_mediaDevices, &QMediaDevices::audioOutputsChanged, this,
          [this]() { m_audioOutputTimer.start(); });
}

QMediaPlayer &PlayerService::activePlayer() {
  return m_secondVoiceActive ? m_secondPlayer : m_player;
}

QAudioOutput &PlayerService::activeOutput() {
  return m_secondVoiceActive ? m_secondOutput : m_audioOutput;
}

QMediaPlayer &PlayerService::idlePlayer() {
  return m_secondVoiceActive ? m_player : m_secondPlayer;
}

QAudioOutput &PlayerService::idleOutput() {
  return m_secondVoiceActive ? m_audioOutput : m_secondOutput;
}

bool PlayerService::isPlaying() const {
  return (m_secondVoiceActive ? m_secondPlayer : m_player).playbackState()
      == QMediaPlayer::PlayingState;
}

QString PlayerService::currentUrl() const {
  return m_currentUrl;
}

qint64 PlayerService::position() const {
  return (m_secondVoiceActive ? m_secondPlayer : m_player).position();
}

qint64 PlayerService::duration() const {
  if (m_trackDurationMs > 0) return m_trackDurationMs;

  return (m_secondVoiceActive ? m_secondPlayer : m_player).duration();
}

float PlayerService::volume() const {
  return activeVolume();
}

float PlayerService::quietVolume() const {
  return m_quietVolume;
}

float PlayerService::activeVolume() const {
  return m_quiet ? m_quietVolume : m_volume;
}

bool PlayerService::isMuted() const {
  return m_muted;
}

bool PlayerService::isQuiet() const {
  return m_quiet;
}

QString PlayerService::audioOutputName() const {
  const QAudioOutput &output = m_secondVoiceActive ? m_secondOutput : m_audioOutput;
  return output.device().description().trimmed();
}

int PlayerService::crossfadeMs() const {
  return m_crossfadeMs;
}

bool PlayerService::isCrossfading() const {
  return m_fading;
}

bool PlayerService::gaplessEnabled() const {
  return m_gaplessEnabled;
}

void PlayerService::setGaplessEnabled(bool enabled) {
  if (m_gaplessEnabled == enabled) return;

  m_gaplessEnabled = enabled;

  if (!enabled) discardPrepared();
}

bool PlayerService::prepareNextUrl(const QString &url) {
  return prepareNextSource(url, nullptr);
}

bool PlayerService::prepareNextDevice(QIODevice *device) {
  return prepareNextSource({}, device);
}

bool PlayerService::hasPreparedNext() const {
  return m_prepared;
}

bool PlayerService::prepareNextSource(const QString &url, QIODevice *device) {
  if (!m_gaplessEnabled || (url.isEmpty() && device == nullptr)) return false;
  if (m_fading) return false;
  if (m_prepared) return true;

  const bool targetSecond = !m_secondVoiceActive;
  QMediaPlayer &incoming = targetSecond ? m_secondPlayer : m_player;
  QAudioOutput &output = targetSecond ? m_secondOutput : m_audioOutput;

  output.setMuted(false);
  output.setVolume(0.0f);
  incoming.stop();

  if (device != nullptr) {
    incoming.setSourceDevice(device);

    if (targetSecond)
      m_secondSourceDevice = device;
    else
      m_sourceDevice = device;

    m_preparedUrl.clear();
    m_preparedDevice = device;
  } else {
    incoming.setSource(QUrl(url));

    if (targetSecond)
      m_secondSourceDevice.clear();
    else
      m_sourceDevice.clear();

    m_preparedUrl = url;
    m_preparedDevice.clear();
  }

  m_prepared = true;
  m_preparedSecond = targetSecond;
  return true;
}

bool PlayerService::playPreparedNext() {
  if (!m_prepared) return false;

  const bool previousSecond = m_secondVoiceActive;
  const bool preparedSecond = m_preparedSecond;

  if (previousSecond == preparedSecond) {
    discardPrepared();
    return false;
  }

  m_prepared = false;
  m_secondVoiceActive = preparedSecond;

  stopVoice(previousSecond, true);

  m_currentUrl = m_preparedUrl;
  m_preparedUrl.clear();
  m_preparedDevice.clear();

  activeOutput().setMuted(false);
  applyVolume();
  activePlayer().play();

  emit currentUrlChanged();
  return true;
}

void PlayerService::clearPreparedNext() {
  discardPrepared();
}

void PlayerService::discardPrepared() {
  if (!m_prepared) return;

  const bool preparedSecond = m_preparedSecond;

  m_prepared = false;
  m_preparedUrl.clear();
  m_preparedDevice.clear();

  if (preparedSecond == m_secondVoiceActive) return;

  QMediaPlayer &player = preparedSecond ? m_secondPlayer : m_player;
  player.stop();
  player.setSourceDevice(nullptr);
  player.setSource(QUrl());

  if (preparedSecond)
    m_secondSourceDevice.clear();
  else
    m_sourceDevice.clear();
}

void PlayerService::setCrossfadeMs(int milliseconds) {
  m_crossfadeMs = qBound(0, milliseconds, 30000);

  // Переход мог стать короче уже идущего: доводим его до конца сейчас.
  if (m_fading && m_fadeElapsedMs >= m_crossfadeMs) finishFade();
}

void PlayerService::play() {
  activePlayer().play();
}

void PlayerService::playUrl(const QString &url) {
  if (url.isEmpty()) return;

  applyPendingAudioOutput();
  discardPrepared();
  cancelFade();
  playOnActiveVoice(url, nullptr);
}

void PlayerService::playDevice(QIODevice *device) {
  if (!device) return;

  applyPendingAudioOutput();
  discardPrepared();
  cancelFade();
  playOnActiveVoice({}, device);
}

void PlayerService::playUrlFading(const QString &url) {
  if (url.isEmpty()) return;

  applyPendingAudioOutput();
  discardPrepared();

  // Без настроенного кроссфадинга или когда ничего не играет перехода нет:
  // трек просто сменяется, как раньше.
  if (m_crossfadeMs <= 0 || !isPlaying()) {
    playUrl(url);
    return;
  }

  const bool incomingIsSecond = !m_secondVoiceActive;
  QMediaPlayer &incoming = incomingIsSecond ? m_secondPlayer : m_player;
  QAudioOutput &incomingOutput = incomingIsSecond ? m_secondOutput : m_audioOutput;

  incomingOutput.setMuted(false);
  incomingOutput.setVolume(0.0f);
  incoming.setSource(QUrl(url));

  if (incomingIsSecond)
    m_secondSourceDevice.clear();
  else
    m_sourceDevice.clear();

  m_currentUrl = url;
  emit currentUrlChanged();

  // Входящий становится активным до play(): его сигналы должны быть
  // слышны, а сигналы уходящего — уже нет.
  m_fadeFromSecond = m_secondVoiceActive;
  m_secondVoiceActive = incomingIsSecond;

  incoming.play();

  startFade();
}

void PlayerService::playDeviceFading(QIODevice *device) {
  if (!device) return;

  applyPendingAudioOutput();
  discardPrepared();

  if (m_crossfadeMs <= 0 || !isPlaying()) {
    playDevice(device);
    return;
  }

  const bool incomingIsSecond = !m_secondVoiceActive;
  QMediaPlayer &incoming = incomingIsSecond ? m_secondPlayer : m_player;
  QAudioOutput &incomingOutput = incomingIsSecond ? m_secondOutput : m_audioOutput;

  incomingOutput.setMuted(false);
  incomingOutput.setVolume(0.0f);
  incoming.setSourceDevice(device);

  if (incomingIsSecond)
    m_secondSourceDevice = device;
  else
    m_sourceDevice = device;

  m_currentUrl.clear();
  emit currentUrlChanged();

  m_fadeFromSecond = m_secondVoiceActive;
  m_secondVoiceActive = incomingIsSecond;

  incoming.play();

  startFade();
}

void PlayerService::playOnActiveVoice(const QString &url, QIODevice *device) {
  QMediaPlayer &player = activePlayer();

  if (device != nullptr) {
    m_currentUrl.clear();

    if (m_secondVoiceActive)
      m_secondSourceDevice = device;
    else
      m_sourceDevice = device;

    player.setSourceDevice(device);
    applyVolume();
    player.play();
    return;
  }

  if (m_currentUrl != url) {
    m_currentUrl = url;

    if (m_secondVoiceActive)
      m_secondSourceDevice.clear();
    else
      m_sourceDevice.clear();

    player.setSource(QUrl(url));
    emit currentUrlChanged();
  }

  applyVolume();
  player.play();
}

void PlayerService::setTrackDuration(qint64 durationMs) {
  if (m_trackDurationMs != durationMs) {
    m_trackDurationMs = durationMs;
    emit durationChanged(duration());
  }
}

void PlayerService::pause() {
  activePlayer().pause();
}

void PlayerService::resume() {
  activePlayer().play();
}

void PlayerService::stop() {
  discardPrepared();

  m_fadeTimer.stop();
  m_fading = false;
  m_fadeElapsedMs = 0;

  m_player.stop();
  m_secondPlayer.stop();

  m_sourceDevice.clear();
  m_secondSourceDevice.clear();
  applyVolume();
}

void PlayerService::togglePlayback() {
  if (isPlaying())
    pause();
  else
    resume();
}

void PlayerService::seek(qint64 position) {
  QMediaPlayer &player = activePlayer();
  const qint64 effectiveDuration = m_trackDurationMs > 0 ? m_trackDurationMs : player.duration();

  if (position <= 0) {
    player.setPosition(0);
    return;
  }

  // Для стримов из QIODevice ffmpeg умеет искать только в пределах
  // уже скачанного буфера; если длительность неизвестна, всё равно
  // даём команду плееру — он сам обработает недоступный seek.
  if (effectiveDuration > 0) {
    const qint64 clampedPosition = qBound(qint64(0), position, effectiveDuration);
    player.setPosition(clampedPosition);
  } else {
    player.setPosition(position);
  }
}

void PlayerService::setVolume(float volume) {
  if (!std::isfinite(volume)) return;

  const float bounded = qBound(0.0f, volume, 1.0f);
  float &active = m_quiet ? m_quietVolume : m_volume;

  if (active == bounded) return;

  active = bounded;
  m_volumeFade.stop();
  m_outputVolume = active;
  applyVolume();
  emit volumeChanged();
  m_volumeSaveTimer.start();
}

PlayerService::~PlayerService() {
  if (m_volumeSaveTimer.isActive()) saveVolume();
}

void PlayerService::saveVolume() {
  m_volumeSaveTimer.stop();

  QSettings settings;
  settings.setValue(QString::fromLatin1(kVolumeKey), m_volume);
  settings.setValue(QString::fromLatin1(kQuietVolumeKey), m_quietVolume);
  settings.setValue(QString::fromLatin1(kQuietKey), m_quiet);
  settings.sync();
}

void PlayerService::setMuted(bool muted) {
  if (m_muted == muted) return;

  m_muted = muted;
  applyVolume();
  emit mutedChanged();
}

void PlayerService::toggleMute() {
  setMuted(!m_muted);
}

void PlayerService::setQuiet(bool quiet) {
  if (m_quiet == quiet) return;

  m_quiet = quiet;

  QSettings settings;
  settings.setValue(QString::fromLatin1(kQuietKey), m_quiet);
  settings.sync();

  fadeToVolume(activeVolume());
  emit quietChanged();
  emit volumeChanged();
}

void PlayerService::toggleQuiet() {
  setQuiet(!m_quiet);
}

void PlayerService::fadeToVolume(float target) {
  const float from = m_outputVolume;

  m_volumeFade.stop();

  if (qFuzzyCompare(from + 1.0f, target + 1.0f)) {
    m_outputVolume = target;
    applyVolume();
    return;
  }

  m_volumeFade.setStartValue(from);
  m_volumeFade.setEndValue(target);
  m_volumeFade.start();
}

void PlayerService::setPreferredAudioOutput(const QByteArray &id) {
  if (m_preferredAudioOutputId == id) return;

  m_preferredAudioOutputId = id;

  // Это действие пользователя, а не пачка событий устройств: применяем
  // сразу, чтобы следующий источник открылся уже на новом устройстве.
  m_audioOutputTimer.stop();
  applyAudioOutput();
}

// Пачка событий устройств могла ещё не отработать к моменту старта трека:
// применяем выбор сразу, чтобы новый источник открылся на актуальном
// устройстве, а не унаследовал старое.
void PlayerService::applyPendingAudioOutput() {
  if (!m_audioOutputTimer.isActive()) return;

  m_audioOutputTimer.stop();
  applyAudioOutput();
}

void PlayerService::applyAudioOutput() {
  const QList<QAudioDevice> devices = m_mediaDevices.audioOutputs();
  QList<QByteArray> availableIds;
  availableIds.reserve(devices.size());

  for (const QAudioDevice &device : devices)
    availableIds.append(device.id());

  const QAudioDevice fallback = QMediaDevices::defaultAudioOutput();
  const QByteArray targetId =
      Playback::resolveAudioOutputId(m_preferredAudioOutputId, fallback.id(), availableIds);

  // Устройство берём из свежего списка, а не из сохранённой копии: у копии
  // устаревают флаг и описание после переподключения.
  QAudioDevice target = fallback;

  for (const QAudioDevice &device : devices) {
    if (device.id() == targetId) {
      target = device;
      break;
    }
  }

  // Оба голоса идут на одно устройство: затухающий должен звучать там же,
  // где и приходящий.
  for (QAudioOutput *output : {&m_audioOutput, &m_secondOutput}) {
    if (Playback::audioOutputIdToFollow(output->device().id(), target.id()))
      output->setDevice(target);
  }

  emit audioOutputsChanged();
}

void PlayerService::applyVolume() {
  double firstFactor = 1.0;
  double secondFactor = 0.0;

  if (m_fading) {
    const double progress = m_crossfadeMs > 0
                                ? static_cast<double>(m_fadeElapsedMs)
                                      / static_cast<double>(m_crossfadeMs)
                                : 1.0;
    const Playback::CrossfadeGains gains = Playback::crossfadeGains(progress);

    // Гаснет тот голос, который был активным до перехода.
    secondFactor = m_fadeFromSecond ? gains.out : gains.in;
    firstFactor = m_fadeFromSecond ? gains.in : gains.out;
  } else {
    secondFactor = m_secondVoiceActive ? 1.0 : 0.0;
    firstFactor = m_secondVoiceActive ? 0.0 : 1.0;
  }

  m_audioOutput.setVolume(static_cast<float>(m_outputVolume * firstFactor));
  m_secondOutput.setVolume(static_cast<float>(m_outputVolume * secondFactor));
  m_audioOutput.setMuted(m_muted);
  m_secondOutput.setMuted(m_muted);
}

void PlayerService::startFade() {
  m_fadeElapsedMs = 0;
  m_fading = true;

  applyVolume();

  if (m_crossfadeMs <= 0) {
    finishFade();
    return;
  }

  m_fadeTimer.start();
}

void PlayerService::finishFade() {
  m_fadeTimer.stop();

  if (!m_fading) return;

  m_fading = false;
  m_fadeElapsedMs = 0;

  // Уходящий голос больше не нужен: глушим и отпускаем источник.
  stopVoice(m_fadeFromSecond, true);
  applyVolume();

  emit crossfadeFinished();
}

void PlayerService::cancelFade() {
  if (!m_fading) return;

  m_fadeTimer.stop();
  m_fading = false;
  m_fadeElapsedMs = 0;

  // Переход прервали (например, выбрали другой трек) — уходящий гасим сразу.
  stopVoice(m_fadeFromSecond, true);
  applyVolume();
}

void PlayerService::stopVoice(bool second, bool clearSource) {
  QMediaPlayer &player = second ? m_secondPlayer : m_player;

  player.stop();

  if (!clearSource) return;

  player.setSource(QUrl());

  if (second)
    m_secondSourceDevice.clear();
  else
    m_sourceDevice.clear();
}
