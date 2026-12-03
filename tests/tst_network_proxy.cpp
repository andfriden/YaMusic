#include "../src/Core/NetworkProxyController.h"
#include "../src/Security/SecretStore.h"

#include <QNetworkProxy>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

// Настройки прокси: значения по умолчанию, нормализация ввода, сохранение
// в QSettings и перенос настроек в QNetworkProxy.
class NetworkProxyTest : public QObject {
  Q_OBJECT

private slots:
  void init();
  void cleanup();

  void defaultsAreSystem();
  void manualProxyIsApplied();
  void socks5KeepsHostNameLookup();
  void invalidValuesAreNormalized();
  void directModeDisablesProxy();
  void settingsSurviveReload();

private:
  QTemporaryDir m_dir;
};

void NetworkProxyTest::init() {
  QCoreApplication::setOrganizationName(QStringLiteral("YaMusicTest"));
  QCoreApplication::setApplicationName(QStringLiteral("NetworkProxyTest"));
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());

  SecretStore::setTestMode(true);

  QSettings settings;
  settings.clear();
  settings.sync();
}

void NetworkProxyTest::cleanup() {
  // Глобальный прокси — состояние процесса; после теста возвращаем напрямую.
  QNetworkProxy::setApplicationProxy(QNetworkProxy(QNetworkProxy::NoProxy));

  QSettings settings;
  settings.clear();
  settings.sync();
}

void NetworkProxyTest::defaultsAreSystem() {
  NetworkProxyController controller;

  QCOMPARE(controller.mode(), QStringLiteral("system"));
  QCOMPARE(controller.type(), QStringLiteral("http"));
  QCOMPARE(controller.port(), 8080);
  QVERIFY(controller.host().isEmpty());
}

void NetworkProxyTest::manualProxyIsApplied() {
  NetworkProxyController controller;
  controller.setMode(QStringLiteral("manual"));
  controller.setType(QStringLiteral("http"));
  controller.setHost(QStringLiteral("proxy.example.com"));
  controller.setPort(3128);
  controller.setUser(QStringLiteral("user"));
  controller.setPassword(QStringLiteral("secret"));

  const QNetworkProxy proxy = QNetworkProxy::applicationProxy();
  QCOMPARE(proxy.type(), QNetworkProxy::HttpProxy);
  QCOMPARE(proxy.hostName(), QStringLiteral("proxy.example.com"));
  QCOMPARE(proxy.port(), static_cast<quint16>(3128));
  QCOMPARE(proxy.user(), QStringLiteral("user"));
  QCOMPARE(proxy.password(), QStringLiteral("secret"));
}

void NetworkProxyTest::socks5KeepsHostNameLookup() {
  NetworkProxyController controller;
  controller.setMode(QStringLiteral("manual"));
  controller.setType(QStringLiteral("socks5"));
  controller.setHost(QStringLiteral("127.0.0.1"));
  controller.setPort(1080);

  const QNetworkProxy proxy = QNetworkProxy::applicationProxy();
  QCOMPARE(proxy.type(), QNetworkProxy::Socks5Proxy);
  QVERIFY(proxy.capabilities().testFlag(QNetworkProxy::HostNameLookupCapability));
}

void NetworkProxyTest::invalidValuesAreNormalized() {
  NetworkProxyController controller;

  controller.setMode(QStringLiteral("bogus"));
  QCOMPARE(controller.mode(), QStringLiteral("system"));

  controller.setType(QStringLiteral("ftp"));
  QCOMPARE(controller.type(), QStringLiteral("http"));

  controller.setPort(0);
  QCOMPARE(controller.port(), 8080);

  controller.setPort(70000);
  QCOMPARE(controller.port(), 8080);
}

void NetworkProxyTest::directModeDisablesProxy() {
  NetworkProxyController controller;
  controller.setMode(QStringLiteral("manual"));
  controller.setHost(QStringLiteral("proxy.example.com"));
  controller.setPort(8080);

  controller.setMode(QStringLiteral("direct"));

  QCOMPARE(QNetworkProxy::applicationProxy().type(), QNetworkProxy::NoProxy);
}

void NetworkProxyTest::settingsSurviveReload() {
  {
    NetworkProxyController controller;
    controller.setMode(QStringLiteral("manual"));
    controller.setType(QStringLiteral("socks5"));
    controller.setHost(QStringLiteral("proxy.example.com"));
    controller.setPort(1080);
    controller.setPassword(QStringLiteral("secret"));
  }

  NetworkProxyController restored;

  QCOMPARE(restored.mode(), QStringLiteral("manual"));
  QCOMPARE(restored.type(), QStringLiteral("socks5"));
  QCOMPARE(restored.host(), QStringLiteral("proxy.example.com"));
  QCOMPARE(restored.port(), 1080);
  QCOMPARE(restored.password(), QStringLiteral("secret"));
}

QTEST_GUILESS_MAIN(NetworkProxyTest)

#include "tst_network_proxy.moc"
