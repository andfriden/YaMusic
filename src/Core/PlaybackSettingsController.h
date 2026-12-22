#pragma once

#include <QObject>
#include <QVariantList>

class PlayerService;

// Настройки воспроизведения для интерфейса: перекрёстное затухание между
// треками, бесшовный переход и устройство вывода звука.
//
// Само воспроизведение настраивает PlayerService, контроллер только хранит
// выбор, применяет его и помнит между запусками.
class PlaybackSettingsController : public QObject {
  Q_OBJECT

  Q_PROPERTY(int crossfadeSeconds READ crossfadeSeconds WRITE setCrossfadeSeconds NOTIFY
                 crossfadeSecondsChanged)

  // Бесшовный переход: следующий трек готовится заранее и стартует без
  // паузы. Работает только когда перекрёстное затухание выключено.
  Q_PROPERTY(bool gaplessEnabled READ gaplessEnabled WRITE setGaplessEnabled NOTIFY
                 gaplessEnabledChanged)

  // Явно выбранное устройство вывода; пустая строка — системное по умолчанию.
  Q_PROPERTY(QString audioOutputDeviceId READ audioOutputDeviceId WRITE setAudioOutputDeviceId
                 NOTIFY audioOutputDeviceIdChanged)

  // Доступные устройства вывода: {id, name, isDefault}. Пункт «системное по
  // умолчанию» сюда не входит — его добавляет интерфейс.
  Q_PROPERTY(QVariantList audioOutputDevices READ audioOutputDevices NOTIFY
                 audioOutputDevicesChanged)

  Q_PROPERTY(bool autoplayOnStartup READ autoplayOnStartup WRITE setAutoplayOnStartup NOTIFY
                 autoplayOnStartupChanged)

public:
  explicit PlaybackSettingsController(PlayerService *playerService, QObject *parent = nullptr);

  int crossfadeSeconds() const;

  void setCrossfadeSeconds(int seconds);

  bool gaplessEnabled() const;
  void setGaplessEnabled(bool enabled);

  QString audioOutputDeviceId() const;
  void setAudioOutputDeviceId(const QString &id);

  QVariantList audioOutputDevices() const;

  bool autoplayOnStartup() const;
  void setAutoplayOnStartup(bool enabled);

signals:
  void crossfadeSecondsChanged();
  void gaplessEnabledChanged();
  void audioOutputDeviceIdChanged();
  void audioOutputDevicesChanged();
  void autoplayOnStartupChanged();

private:
  void refreshAudioOutputDevices();

  // Границы выбора: больше 12 секунд — это уже не переход между треками.
  static constexpr int kMaxCrossfadeSeconds = 12;

  PlayerService *m_playerService = nullptr;
  int m_crossfadeSeconds = 6;
  bool m_gaplessEnabled = true;
  QString m_audioOutputDeviceId;
  QVariantList m_audioOutputDevices;
  bool m_autoplayOnStartup = false;
};
