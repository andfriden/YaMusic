#include "PlaybackSettingsController.h"
#include "../Player/PlayerService.h"
#include <QAudioDevice>
#include <QMediaDevices>
#include <QSettings>
#include <QVariantMap>

namespace {

constexpr auto kCrossfadeKey = "playback/crossfadeSeconds";
constexpr auto kGaplessKey = "playback/gaplessEnabled";
constexpr auto kAudioOutputDeviceKey = "playback/audioOutputDeviceId";
constexpr auto kAutoplayKey = "playback/autoplayOnStartup";

// QAudioDevice::id() — непрозрачный QByteArray, и на части бэкендов он не
// UTF-8. В QSettings и в свойстве интерфейса id храним в base64, чтобы
// восстановить его байт-в-байт после перезапуска.
QString encodeAudioOutputId(const QByteArray &id) {
  return QString::fromLatin1(id.toBase64());
}

QByteArray decodeAudioOutputId(const QString &encodedId) {
  return QByteArray::fromBase64(encodedId.toLatin1());
}

} // namespace

PlaybackSettingsController::PlaybackSettingsController(PlayerService *playerService, QObject *parent)
    : QObject(parent), m_playerService(playerService) {
  Q_ASSERT(m_playerService != nullptr);

  QSettings settings;
  m_crossfadeSeconds =
      qBound(0, settings.value(kCrossfadeKey, m_crossfadeSeconds).toInt(), kMaxCrossfadeSeconds);

  m_playerService->setCrossfadeMs(m_crossfadeSeconds * 1000);

  m_gaplessEnabled = settings.value(kGaplessKey, true).toBool();
  m_playerService->setGaplessEnabled(m_gaplessEnabled);

  m_autoplayOnStartup = settings.value(kAutoplayKey, false).toBool();

  // Список устройств берём после того, как плеер их пересмотрел: к этому
  // моменту кэш QMediaDevices обновлён по тому же событию.
  connect(m_playerService, &PlayerService::audioOutputsChanged, this,
          &PlaybackSettingsController::refreshAudioOutputDevices);

  m_audioOutputDeviceId = settings.value(kAudioOutputDeviceKey, QString()).toString();
  m_playerService->setPreferredAudioOutput(decodeAudioOutputId(m_audioOutputDeviceId));
  refreshAudioOutputDevices();
}

int PlaybackSettingsController::crossfadeSeconds() const {
  return m_crossfadeSeconds;
}

void PlaybackSettingsController::setCrossfadeSeconds(int seconds) {
  const int bounded = qBound(0, seconds, kMaxCrossfadeSeconds);

  if (m_crossfadeSeconds == bounded) return;

  m_crossfadeSeconds = bounded;
  m_playerService->setCrossfadeMs(bounded * 1000);

  QSettings settings;
  settings.setValue(kCrossfadeKey, bounded);

  emit crossfadeSecondsChanged();
}

bool PlaybackSettingsController::gaplessEnabled() const {
  return m_gaplessEnabled;
}

void PlaybackSettingsController::setGaplessEnabled(bool enabled) {
  if (m_gaplessEnabled == enabled) return;

  m_gaplessEnabled = enabled;
  m_playerService->setGaplessEnabled(enabled);

  QSettings settings;
  settings.setValue(kGaplessKey, enabled);

  emit gaplessEnabledChanged();
}

QString PlaybackSettingsController::audioOutputDeviceId() const {
  return m_audioOutputDeviceId;
}

void PlaybackSettingsController::setAudioOutputDeviceId(const QString &id) {
  if (m_audioOutputDeviceId == id) return;

  m_audioOutputDeviceId = id;

  QSettings settings;
  settings.setValue(kAudioOutputDeviceKey, m_audioOutputDeviceId);

  m_playerService->setPreferredAudioOutput(decodeAudioOutputId(m_audioOutputDeviceId));

  emit audioOutputDeviceIdChanged();
}

QVariantList PlaybackSettingsController::audioOutputDevices() const {
  return m_audioOutputDevices;
}

bool PlaybackSettingsController::autoplayOnStartup() const {
  return m_autoplayOnStartup;
}

void PlaybackSettingsController::setAutoplayOnStartup(bool enabled) {
  if (m_autoplayOnStartup == enabled) return;

  m_autoplayOnStartup = enabled;

  QSettings settings;
  settings.setValue(kAutoplayKey, enabled);

  emit autoplayOnStartupChanged();
}

void PlaybackSettingsController::refreshAudioOutputDevices() {
  const QList<QAudioDevice> devices = QMediaDevices::audioOutputs();
  const QAudioDevice defaultDevice = QMediaDevices::defaultAudioOutput();

  QVariantList items;
  items.reserve(devices.size());

  for (const QAudioDevice &device : devices) {
    QVariantMap item;
    item.insert(QStringLiteral("id"), encodeAudioOutputId(device.id()));
    item.insert(QStringLiteral("name"), device.description().trimmed());
    // Сравниваем с defaultAudioOutput(): при отсутствии флага isDefault у
    // всех устройств Qt сам выбирает первый элемент списка как дефолт.
    item.insert(QStringLiteral("isDefault"), device == defaultDevice);
    items.append(item);
  }

  if (items == m_audioOutputDevices) return;

  m_audioOutputDevices = items;
  emit audioOutputDevicesChanged();
}
