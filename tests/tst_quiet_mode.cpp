#include "../src/Player/PlayerService.h"

#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

class QuietModeTest : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();
  void init();
  void cleanup();

  void defaults();
  void quietUsesSeparateLevels();
  void quietStateAndLevelsPersist();
  void muteIsIndependent();

private:
  QTemporaryDir m_dir;
};

void QuietModeTest::initTestCase() {
  QVERIFY(m_dir.isValid());

  QCoreApplication::setOrganizationName(QStringLiteral("YaMusicTests"));
  QCoreApplication::setApplicationName(QStringLiteral("QuietModeTest"));
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
}

void QuietModeTest::init() {
  QSettings settings;
  settings.clear();
  settings.sync();
}

void QuietModeTest::cleanup() {
  QSettings settings;
  settings.clear();
  settings.sync();
}

void QuietModeTest::defaults() {
  PlayerService service;

  QVERIFY(!service.isQuiet());
  QVERIFY(!service.isMuted());
  QVERIFY(qFuzzyCompare(service.volume(), 1.0f));
  QVERIFY(qFuzzyCompare(service.quietVolume(), 0.30f));
}

void QuietModeTest::quietUsesSeparateLevels() {
  PlayerService service;
  service.setVolume(0.80f);

  QSignalSpy quietSpy(&service, &PlayerService::quietChanged);
  QSignalSpy volumeSpy(&service, &PlayerService::volumeChanged);

  service.setQuiet(true);
  QVERIFY(service.isQuiet());
  QVERIFY(qFuzzyCompare(service.volume(), 0.30f));
  QCOMPARE(quietSpy.count(), 1);
  QCOMPARE(volumeSpy.count(), 1);

  service.setVolume(0.50f);
  QVERIFY(qFuzzyCompare(service.volume(), 0.50f));
  QVERIFY(qFuzzyCompare(service.quietVolume(), 0.50f));

  service.setQuiet(false);
  QVERIFY(!service.isQuiet());
  QVERIFY(qFuzzyCompare(service.volume(), 0.80f));
  QCOMPARE(quietSpy.count(), 2);
}

void QuietModeTest::quietStateAndLevelsPersist() {
  {
    PlayerService service;
    service.setVolume(0.75f);
    service.setQuiet(true);
    service.setVolume(0.25f);
  }

  PlayerService restored;
  QVERIFY(restored.isQuiet());
  QVERIFY(qFuzzyCompare(restored.volume(), 0.25f));
  QVERIFY(qFuzzyCompare(restored.quietVolume(), 0.25f));

  restored.setQuiet(false);
  QVERIFY(!restored.isQuiet());
  QVERIFY(qFuzzyCompare(restored.volume(), 0.75f));
}

void QuietModeTest::muteIsIndependent() {
  PlayerService service;
  service.setVolume(0.60f);

  service.toggleMute();
  QVERIFY(service.isMuted());
  QVERIFY(qFuzzyCompare(service.volume(), 0.60f));

  service.toggleMute();
  QVERIFY(!service.isMuted());
  QVERIFY(qFuzzyCompare(service.volume(), 0.60f));
}

QTEST_MAIN(QuietModeTest)

#include "tst_quiet_mode.moc"
