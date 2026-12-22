#include "../src/Core/ThemeController.h"

#include <QGuiApplication>
#include <QSettings>
#include <QSignalSpy>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QtTest>

class ThemeTest : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();
  void init();
  void cleanup();

  void defaultsToSystemMode();
  void systemModeFollowsColorScheme();
  void explicitModesIgnoreSystemScheme();
  void storesModeBetweenInstances();
  void migratesLegacyDarkFlag();
  void invalidModeFallsBackToSystem();
  void setDarkThemeSwitchesToExplicitMode();

private:
  QTemporaryDir m_dir;
};

void ThemeTest::initTestCase() {
  QVERIFY(m_dir.isValid());

  QCoreApplication::setOrganizationName(QStringLiteral("YaMusicTests"));
  QCoreApplication::setApplicationName(QStringLiteral("ThemeTest"));
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
}

void ThemeTest::init() {
  if (QStyleHints *hints = QGuiApplication::styleHints()) {
    hints->setColorScheme(Qt::ColorScheme::Light);
  }

  QSettings settings;
  settings.clear();
  settings.sync();
}

void ThemeTest::cleanup() {
  if (QStyleHints *hints = QGuiApplication::styleHints()) {
    hints->unsetColorScheme();
  }

  QSettings settings;
  settings.clear();
  settings.sync();
}

void ThemeTest::defaultsToSystemMode() {
  ThemeController controller;

  QCOMPARE(controller.themeMode(), QStringLiteral("system"));
  QVERIFY(!controller.darkTheme());
}

void ThemeTest::systemModeFollowsColorScheme() {
  QStyleHints *hints = QGuiApplication::styleHints();
  QVERIFY(hints);

  hints->setColorScheme(Qt::ColorScheme::Dark);
  if (hints->colorScheme() != Qt::ColorScheme::Dark) {
    QSKIP("QStyleHints::setColorScheme() is not supported on this platform");
  }

  ThemeController controller;
  QCOMPARE(controller.themeMode(), QStringLiteral("system"));
  QVERIFY(controller.darkTheme());

  QSignalSpy spy(&controller, &ThemeController::darkThemeChanged);

  hints->setColorScheme(Qt::ColorScheme::Light);
  QTRY_VERIFY(!controller.darkTheme());
  QCOMPARE(spy.count(), 1);

  hints->setColorScheme(Qt::ColorScheme::Dark);
  QTRY_VERIFY(controller.darkTheme());
  QCOMPARE(spy.count(), 2);
}

void ThemeTest::explicitModesIgnoreSystemScheme() {
  ThemeController controller;
  controller.setThemeMode(QStringLiteral("light"));
  QVERIFY(!controller.darkTheme());

  QSignalSpy spy(&controller, &ThemeController::darkThemeChanged);

  QGuiApplication::styleHints()->setColorScheme(Qt::ColorScheme::Dark);
  QCoreApplication::processEvents();
  QVERIFY(!controller.darkTheme());
  QCOMPARE(spy.count(), 0);

  controller.setThemeMode(QStringLiteral("dark"));
  QVERIFY(controller.darkTheme());
  QCOMPARE(spy.count(), 1);
}

void ThemeTest::storesModeBetweenInstances() {
  {
    ThemeController controller;
    controller.setThemeMode(QStringLiteral("dark"));
    QCOMPARE(controller.themeMode(), QStringLiteral("dark"));
  }

  QSettings settings;
  QCOMPARE(settings.value(QStringLiteral("theme/mode")).toString(), QStringLiteral("dark"));
  QCOMPARE(settings.value(QStringLiteral("theme/dark")).toBool(), true);

  ThemeController restored;
  QCOMPARE(restored.themeMode(), QStringLiteral("dark"));
  QVERIFY(restored.darkTheme());
}

void ThemeTest::migratesLegacyDarkFlag() {
  {
    QSettings settings;
    settings.setValue(QStringLiteral("theme/dark"), true);
    settings.sync();

    ThemeController controller;
    QCOMPARE(controller.themeMode(), QStringLiteral("dark"));
    QVERIFY(controller.darkTheme());
  }

  {
    QSettings settings;
    settings.clear();
    settings.setValue(QStringLiteral("theme/dark"), false);
    settings.sync();

    ThemeController controller;
    QCOMPARE(controller.themeMode(), QStringLiteral("light"));
    QVERIFY(!controller.darkTheme());
  }
}

void ThemeTest::invalidModeFallsBackToSystem() {
  ThemeController controller;
  controller.setThemeMode(QStringLiteral("dark"));
  controller.setThemeMode(QStringLiteral("purple"));

  QCOMPARE(controller.themeMode(), QStringLiteral("system"));
  QVERIFY(!controller.darkTheme());
}

void ThemeTest::setDarkThemeSwitchesToExplicitMode() {
  ThemeController controller;

  controller.setDarkTheme(true);
  QCOMPARE(controller.themeMode(), QStringLiteral("dark"));
  QVERIFY(controller.darkTheme());

  controller.setDarkTheme(false);
  QCOMPARE(controller.themeMode(), QStringLiteral("light"));
  QVERIFY(!controller.darkTheme());
}

QTEST_MAIN(ThemeTest)

#include "tst_theme.moc"
