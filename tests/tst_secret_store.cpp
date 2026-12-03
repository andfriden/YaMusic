#include "../src/Security/SecretStore.h"

#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

// Запасной путь SecretStore (QSettings): именно он работает на неподписанных
// сборках macOS и на Windows/Linux, поэтому проверяется отдельно.
class SecretStoreTest : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();
  void roundTrip();
  void removeClears();
  void missingIsEmpty();

private:
  QTemporaryDir m_dir;
};

void SecretStoreTest::initTestCase() {
  QCoreApplication::setOrganizationName(QStringLiteral("YaMusicSecretTest"));
  QCoreApplication::setApplicationName(QStringLiteral("SecretStoreTest"));
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QVERIFY(m_dir.isValid());
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
  SecretStore::setTestMode(true);
}

void SecretStoreTest::roundTrip() {
  QVERIFY(SecretStore::write(QStringLiteral("yandex/token"),
                             QStringLiteral("secret-token")));
  QCOMPARE(SecretStore::read(QStringLiteral("yandex/token")),
           QStringLiteral("secret-token"));
}

void SecretStoreTest::removeClears() {
  QVERIFY(SecretStore::write(QStringLiteral("network/proxy/password"),
                             QStringLiteral("secret-password")));
  QVERIFY(SecretStore::remove(QStringLiteral("network/proxy/password")));
  QVERIFY(SecretStore::read(QStringLiteral("network/proxy/password")).isEmpty());
}

void SecretStoreTest::missingIsEmpty() {
  QVERIFY(SecretStore::read(QStringLiteral("no/such/key")).isEmpty());
}

QTEST_GUILESS_MAIN(SecretStoreTest)

#include "tst_secret_store.moc"
