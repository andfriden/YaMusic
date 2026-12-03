#include "NetworkProxyController.h"

#include "../Security/SecretStore.h"

#include <QNetworkProxy>
#include <QNetworkProxyFactory>
#include <QSettings>

namespace {

const char *kModeKey = "network/proxy/mode";
const char *kTypeKey = "network/proxy/type";
const char *kHostKey = "network/proxy/host";
const char *kPortKey = "network/proxy/port";
const char *kUserKey = "network/proxy/user";
const char *kPasswordKey = "network/proxy/password";
const char *kPasswordAccount = "network/proxy/password";

QString normalizeMode(const QString &mode) {
  const QString value = mode.trimmed().toLower();

  if (value == QStringLiteral("direct") || value == QStringLiteral("manual") ||
      value == QStringLiteral("system")) {
    return value;
  }

  return QStringLiteral("system");
}

QString normalizeType(const QString &type) {
  const QString value = type.trimmed().toLower();

  return value == QStringLiteral("socks5") ? value : QStringLiteral("http");
}

// Пароль хранится отдельно от остальных настроек: SecretStore кладёт его
// в Keychain на подписанных сборках macOS. Старый ключ QSettings читаем
// один раз и переносим.
QString loadPassword() {
  QString password = SecretStore::read(QString::fromLatin1(kPasswordAccount));
  if (!password.isEmpty()) return password;

  QSettings settings;
  password = settings.value(QString::fromLatin1(kPasswordKey)).toString();
  if (password.isEmpty()) return {};

  SecretStore::write(QString::fromLatin1(kPasswordAccount), password);
  settings.remove(QString::fromLatin1(kPasswordKey));
  settings.sync();
  return password;
}

int normalizePort(int port) {
  if (port <= 0 || port > 65535) return 8080;

  return port;
}

// Единственное место, где настройки превращаются в QNetworkProxy: одинаково
// для запуска приложения и для смены настроек в работающем окне.
void applyProxy(const QString &mode, const QString &type, const QString &host, int port,
                const QString &user, const QString &password) {
  if (mode == QStringLiteral("system")) {
    QNetworkProxyFactory::setUseSystemConfiguration(true);
    return;
  }

  QNetworkProxyFactory::setUseSystemConfiguration(false);

  if (mode != QStringLiteral("manual") || host.trimmed().isEmpty()) {
    QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy));
    return;
  }

  const QNetworkProxy::ProxyType proxyType = type == QStringLiteral("socks5")
                                                 ? QNetworkProxy::Socks5Proxy
                                                 : QNetworkProxy::HttpProxy;

  QNetworkProxy proxy(proxyType, host.trimmed(), static_cast<quint16>(normalizePort(port)),
                      user, password);

  // Для SOCKS5 имя хоста резолвит прокси, а не приложение: иначе в прокси
  // уходит уже разрешённый адрес и часть схем перестаёт работать.
  if (proxyType == QNetworkProxy::Socks5Proxy) {
    proxy.setCapabilities(QNetworkProxy::HostNameLookupCapability);
  }

  QNetworkProxy::setApplicationProxy(proxy);
}

} // namespace

NetworkProxyController::NetworkProxyController(QObject *parent) : QObject(parent) {
  reload();
  apply();
}

void NetworkProxyController::applyFromSettings() {
  QSettings settings;

  applyProxy(normalizeMode(settings.value(QString::fromLatin1(kModeKey), "system").toString()),
             normalizeType(settings.value(QString::fromLatin1(kTypeKey), "http").toString()),
             settings.value(QString::fromLatin1(kHostKey)).toString(),
             settings.value(QString::fromLatin1(kPortKey), 8080).toInt(),
             settings.value(QString::fromLatin1(kUserKey)).toString(),
             loadPassword());
}

void NetworkProxyController::reload() {
  QSettings settings;

  const QString mode =
      normalizeMode(settings.value(QString::fromLatin1(kModeKey), "system").toString());
  const QString type =
      normalizeType(settings.value(QString::fromLatin1(kTypeKey), "http").toString());
  const QString host = settings.value(QString::fromLatin1(kHostKey)).toString();
  const int port = normalizePort(settings.value(QString::fromLatin1(kPortKey), 8080).toInt());
  const QString user = settings.value(QString::fromLatin1(kUserKey)).toString();
  const QString password = loadPassword();

  if (mode == m_mode && type == m_type && host == m_host && port == m_port && user == m_user &&
      password == m_password) {
    return;
  }

  m_mode = mode;
  m_type = type;
  m_host = host;
  m_port = port;
  m_user = user;
  m_password = password;

  emit changed();
}

void NetworkProxyController::setMode(const QString &mode) {
  const QString value = normalizeMode(mode);

  if (m_mode == value) return;

  m_mode = value;
  persist();
  apply();
  emit changed();
}

void NetworkProxyController::setType(const QString &type) {
  const QString value = normalizeType(type);

  if (m_type == value) return;

  m_type = value;
  persist();
  apply();
  emit changed();
}

void NetworkProxyController::setHost(const QString &host) {
  const QString value = host.trimmed();

  if (m_host == value) return;

  m_host = value;
  persist();
  apply();
  emit changed();
}

void NetworkProxyController::setPort(int port) {
  const int value = normalizePort(port);

  if (m_port == value) return;

  m_port = value;
  persist();
  apply();
  emit changed();
}

void NetworkProxyController::setUser(const QString &user) {
  if (m_user == user) return;

  m_user = user;
  persist();
  apply();
  emit changed();
}

void NetworkProxyController::setPassword(const QString &password) {
  if (m_password == password) return;

  m_password = password;
  persist();
  apply();
  emit changed();
}

void NetworkProxyController::persist() const {
  QSettings settings;
  settings.setValue(QString::fromLatin1(kModeKey), m_mode);

  if (m_mode != QStringLiteral("manual")) return;

  settings.setValue(QString::fromLatin1(kTypeKey), m_type);
  settings.setValue(QString::fromLatin1(kHostKey), m_host);
  settings.setValue(QString::fromLatin1(kPortKey), m_port);
  settings.setValue(QString::fromLatin1(kUserKey), m_user);
  SecretStore::write(QString::fromLatin1(kPasswordAccount), m_password);
}

void NetworkProxyController::apply() const {
  applyProxy(m_mode, m_type, m_host, m_port, m_user, m_password);
}
