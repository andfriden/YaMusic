#include "AppSettingsController.h"

#include <QSettings>

AppSettingsController::AppSettingsController(QObject *parent) : QObject(parent) {
  QSettings settings;
  m_uiLanguage = settings.value(QStringLiteral("ui/language"), QStringLiteral("ru")).toString();
  m_closeToTray = settings.value(QStringLiteral("window/closeToTray"), true).toBool();
  m_showStatusMessages =
      settings.value(QStringLiteral("interface/showStatusMessages"), false).toBool();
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
