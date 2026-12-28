#include "SystemIntegrationController.h"

#include "../Core/AppSettingsController.h"
#include "../Notifications/TrackNotificationService.h"
#include "../Playback/PlaybackController.h"
#include "Autostart.h"
#include "DockController.h"

SystemIntegrationController::SystemIntegrationController(PlaybackController *playback,
                                                         AppSettingsController *settings,
                                                         QObject *parent)
    : QObject(parent), m_settings(settings) {
  Q_ASSERT(m_settings != nullptr);

  // При запуске запись автозапуска могла устареть (приложение перенесли),
  // поэтому сразу переводим её на текущий путь и читаем состояние ОС.
  Integration::Autostart::refresh();
  m_autostart = Integration::Autostart::isEnabled();

  connect(m_settings, &AppSettingsController::trackNotificationsChanged, this,
          &SystemIntegrationController::trackNotificationsChanged);
  connect(m_settings, &AppSettingsController::dockShowsCoverChanged, this,
          &SystemIntegrationController::dockShowsCoverChanged);

  if (playback != nullptr) {
    m_notifications = std::make_unique<TrackNotificationService>(playback, m_settings);
    connect(m_notifications.get(), &TrackNotificationService::activated, this,
            &SystemIntegrationController::raiseWindowRequested);

    if (DockController *dock = DockController::create(playback, m_settings, nullptr)) {
      connect(dock, &DockController::raiseWindowRequested, this,
              &SystemIntegrationController::raiseWindowRequested);
      m_dock.reset(dock);
    }
  }
}

SystemIntegrationController::~SystemIntegrationController() = default;

bool SystemIntegrationController::trackNotifications() const {
  return m_settings->trackNotifications();
}

void SystemIntegrationController::setTrackNotifications(bool enabled) {
  m_settings->setTrackNotifications(enabled);
}

bool SystemIntegrationController::dockShowsCover() const {
  return m_settings->dockShowsCover();
}

void SystemIntegrationController::setDockShowsCover(bool enabled) {
  m_settings->setDockShowsCover(enabled);
}

bool SystemIntegrationController::dockSupported() const {
  return m_dock != nullptr;
}

bool SystemIntegrationController::autostart() const {
  return m_autostart;
}

void SystemIntegrationController::setAutostart(bool enabled) {
  if (enabled == m_autostart && m_autostartError.isEmpty()) return;

  if (!Integration::Autostart::setEnabled(enabled)) {
    m_autostart = Integration::Autostart::isEnabled();
    m_autostartError = tr("Не удалось изменить автозапуск");
    emit autostartChanged();
    return;
  }

  m_autostart = Integration::Autostart::isEnabled();
  m_autostartError.clear();
  emit autostartChanged();
}

QString SystemIntegrationController::autostartError() const {
  return m_autostartError;
}
