#pragma once

#include <QObject>
#include <QString>
#include <memory>

class AppSettingsController;
class DockController;
class PlaybackController;
class TrackNotificationService;

// Настройки интеграции с ОС и управление её сервисами: уведомления о смене
// трека, обложка и меню Dock на macOS, автозапуск при входе в систему.
class SystemIntegrationController : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool trackNotifications READ trackNotifications WRITE setTrackNotifications NOTIFY
                 trackNotificationsChanged)
  Q_PROPERTY(bool dockShowsCover READ dockShowsCover WRITE setDockShowsCover NOTIFY
                 dockShowsCoverChanged)
  Q_PROPERTY(bool dockSupported READ dockSupported CONSTANT)
  Q_PROPERTY(bool autostart READ autostart WRITE setAutostart NOTIFY autostartChanged)
  Q_PROPERTY(QString autostartError READ autostartError NOTIFY autostartChanged)

public:
  SystemIntegrationController(PlaybackController *playback, AppSettingsController *settings,
                              QObject *parent = nullptr);
  ~SystemIntegrationController() override;

  bool trackNotifications() const;
  void setTrackNotifications(bool enabled);

  bool dockShowsCover() const;
  void setDockShowsCover(bool enabled);

  bool dockSupported() const;

  bool autostart() const;
  void setAutostart(bool enabled);
  QString autostartError() const;

signals:
  void trackNotificationsChanged();
  void dockShowsCoverChanged();
  void autostartChanged();
  // Нажали на уведомление или иконку Dock — нужно поднять главное окно.
  void raiseWindowRequested();

private:
  AppSettingsController *m_settings = nullptr;
  std::unique_ptr<TrackNotificationService> m_notifications;
  std::unique_ptr<DockController> m_dock;
  bool m_autostart = false;
  QString m_autostartError;
};
