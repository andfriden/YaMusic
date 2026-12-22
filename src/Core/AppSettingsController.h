#pragma once

#include <QObject>
#include <QString>

// Настройки интерфейса, которые переживают перезапуск: язык, поведение
// при закрытии окна и служебные сообщения в плеере.
class AppSettingsController : public QObject {
  Q_OBJECT

public:
  explicit AppSettingsController(QObject *parent = nullptr);

  QString uiLanguage() const;
  void setUiLanguage(const QString &language);

  bool closeToTray() const;
  void setCloseToTray(bool enabled);

  bool showStatusMessages() const;
  void setShowStatusMessages(bool enabled);

  bool trackNotifications() const;
  void setTrackNotifications(bool enabled);

  bool dockShowsCover() const;
  void setDockShowsCover(bool enabled);

signals:
  void uiLanguageChanged();
  void closeToTrayChanged();
  void showStatusMessagesChanged();
  void trackNotificationsChanged();
  void dockShowsCoverChanged();

private:
  QString m_uiLanguage = QStringLiteral("ru");
  bool m_closeToTray = true;
  bool m_showStatusMessages = false;
  bool m_trackNotifications = true;
  bool m_dockShowsCover = false;
};
