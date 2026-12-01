#pragma once

#include <QObject>
#include <QString>

// Сетевой прокси приложения: системный, без прокси или заданный вручную
// (HTTP или SOCKS5 с необязательной авторизацией).
//
// Настройка общая для всех сетевых классов: Qt применяет её к QNetworkAccessManager,
// сокетам и WebSocket, которые не выставили свой прокси. Сохраняется в QSettings
// (ключи "network/proxy/…").
class NetworkProxyController : public QObject {
  Q_OBJECT

  // "system" — настройки операционной системы, "direct" — напрямую,
  // "manual" — вручную.
  Q_PROPERTY(QString mode READ mode WRITE setMode NOTIFY changed)
  // "http" или "socks5"; используется только в режиме "manual".
  Q_PROPERTY(QString type READ type WRITE setType NOTIFY changed)
  Q_PROPERTY(QString host READ host WRITE setHost NOTIFY changed)
  Q_PROPERTY(int port READ port WRITE setPort NOTIFY changed)
  Q_PROPERTY(QString user READ user WRITE setUser NOTIFY changed)
  Q_PROPERTY(QString password READ password WRITE setPassword NOTIFY changed)

public:
  explicit NetworkProxyController(QObject *parent = nullptr);

  // Применяет сохранённые настройки. Вызывается из main() до создания
  // сервисов, чтобы первые же запросы шли через прокси.
  static void applyFromSettings();

  QString mode() const { return m_mode; }
  QString type() const { return m_type; }
  QString host() const { return m_host; }
  int port() const { return m_port; }
  QString user() const { return m_user; }
  QString password() const { return m_password; }

  Q_INVOKABLE void setMode(const QString &mode);
  Q_INVOKABLE void setType(const QString &type);
  Q_INVOKABLE void setHost(const QString &host);
  Q_INVOKABLE void setPort(int port);
  Q_INVOKABLE void setUser(const QString &user);
  Q_INVOKABLE void setPassword(const QString &password);

  // Перечитать настройки из QSettings и применить (для отладки и тестов).
  Q_INVOKABLE void reload();

signals:
  void changed();

private:
  void persist() const;
  void apply() const;

  QString m_mode = QStringLiteral("system");
  QString m_type = QStringLiteral("http");
  QString m_host;
  int m_port = 8080;
  QString m_user;
  QString m_password;
};
