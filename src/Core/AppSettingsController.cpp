#include "AppSettingsController.h"

#include <QSettings>

AppSettingsController::AppSettingsController(QObject *parent) : QObject(parent) {
  QSettings settings;
  m_uiLanguage = settings.value(QStringLiteral("ui/language"), QStringLiteral("ru")).toString();
  m_closeToTray = settings.value(QStringLiteral("window/closeToTray"), true).toBool();
  m_showStatusMessages =
      settings.value(QStringLiteral("interface/showStatusMessages"), false).toBool();

#ifdef Q_OS_WIN
  constexpr bool notificationsByDefault = false;
#else
  constexpr bool notificationsByDefault = true;
#endif

  m_trackNotifications =
      settings.value(QStringLiteral("notifications/trackChange"), notificationsByDefault).toBool();
  m_dockShowsCover =
      settings.value(QStringLiteral("dock/showsCover"), false).toBool();
}

QString AppSettingsController::uiLanguage() const {
  return m_uiLanguage;
}

void AppSettingsController::setUiLanguage(const QString &language) {
  const QString value =
      language == QStringLiteral("en") ? QStringLiteral("en") : QStringLiteral("ru");

  if (m_uiLanguage == value) return;

  m_uiLanguage = value;
  QSettings().setValue(QStringLiteral("ui/language"), value);

  emit uiLanguageChanged();
}

bool AppSettingsController::closeToTray() const {
  return m_closeToTray;
}

void AppSettingsController::setCloseToTray(bool enabled) {
  if (m_closeToTray == enabled) return;

  m_closeToTray = enabled;
  QSettings().setValue(QStringLiteral("window/closeToTray"), enabled);

  emit closeToTrayChanged();
}

bool AppSettingsController::showStatusMessages() const {
  return m_showStatusMessages;
}

void AppSettingsController::setShowStatusMessages(bool enabled) {
  if (m_showStatusMessages == enabled) return;

  m_showStatusMessages = enabled;
  QSettings().setValue(QStringLiteral("interface/showStatusMessages"), enabled);

  emit showStatusMessagesChanged();
}

bool AppSettingsController::trackNotifications() const {
  return m_trackNotifications;
}

void AppSettingsController::setTrackNotifications(bool enabled) {
  if (m_trackNotifications == enabled) return;

  m_trackNotifications = enabled;
  QSettings().setValue(QStringLiteral("notifications/trackChange"), enabled);

  emit trackNotificationsChanged();
}

bool AppSettingsController::dockShowsCover() const {
  return m_dockShowsCover;
}

void AppSettingsController::setDockShowsCover(bool enabled) {
  if (m_dockShowsCover == enabled) return;

  m_dockShowsCover = enabled;
  QSettings().setValue(QStringLiteral("dock/showsCover"), enabled);

  emit dockShowsCoverChanged();
}
