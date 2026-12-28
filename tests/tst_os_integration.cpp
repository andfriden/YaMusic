#include "../src/Core/AppSettingsController.h"
#include "../src/Integration/Autostart.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QtTest>

// Настройки интеграции с ОС и автозапуск. Проверка не трогает реальные
// настройки и файлы пользователя: QSettings пишет во временный каталог,
// а HOME (macOS) / тестовый режим QStandardPaths (Linux) — во временные.
class OsIntegrationTest : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();
  void init();
  void cleanup();

  void notificationSettingDefaultsAndPersists();
  void dockCoverSettingDefaultsAndPersists();

#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)
  void autostartWritesAndRemovesEntry();
  void autostartRefreshRepointsMissingProgram();
  void autostartRefreshDoesNotCreateEntry();
#endif

#ifdef Q_OS_LINUX
  void autostartFollowsAnotherAppImage();
#endif

private:
  QTemporaryDir m_settingsDir;

#ifdef Q_OS_MACOS
  QString agentPath() const;
  QTemporaryDir m_homeDir;
  QByteArray m_savedHome;
#endif

#ifdef Q_OS_LINUX
  QString entryPath() const;
  QByteArray m_savedAppImage;
#endif
};

void OsIntegrationTest::initTestCase() {
  QVERIFY(m_settingsDir.isValid());

  QCoreApplication::setOrganizationName(QStringLiteral("YaMusicTests"));
  QCoreApplication::setApplicationName(QStringLiteral("OsIntegrationTest"));
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());

#ifdef Q_OS_MACOS
  QVERIFY(m_homeDir.isValid());
#endif

#ifdef Q_OS_LINUX
  QStandardPaths::setTestModeEnabled(true);
#endif
}

void OsIntegrationTest::init() {
  QSettings settings;
  settings.clear();
  settings.sync();

#ifdef Q_OS_MACOS
  m_savedHome = qgetenv("HOME");
  qputenv("HOME", m_homeDir.path().toUtf8());
  Integration::Autostart::setEnabled(false);
#endif

#ifdef Q_OS_LINUX
  m_savedAppImage = qgetenv("APPIMAGE");
  qunsetenv("APPIMAGE");
  Integration::Autostart::setEnabled(false);
#endif
}

void OsIntegrationTest::cleanup() {
#ifdef Q_OS_MACOS
  Integration::Autostart::setEnabled(false);
  if (m_savedHome.isEmpty()) {
    qunsetenv("HOME");
  } else {
    qputenv("HOME", m_savedHome);
  }
#endif

#ifdef Q_OS_LINUX
  Integration::Autostart::setEnabled(false);
  if (m_savedAppImage.isEmpty()) {
    qunsetenv("APPIMAGE");
  } else {
    qputenv("APPIMAGE", m_savedAppImage);
  }
#endif

  QSettings settings;
  settings.clear();
  settings.sync();
}

void OsIntegrationTest::notificationSettingDefaultsAndPersists() {
#ifdef Q_OS_WIN
  constexpr bool defaultNotifications = false;
#else
  constexpr bool defaultNotifications = true;
#endif
  constexpr bool changedNotifications = !defaultNotifications;

  {
    AppSettingsController controller;
    QCOMPARE(controller.trackNotifications(), defaultNotifications);

    QSignalSpy spy(&controller, &AppSettingsController::trackNotificationsChanged);
    controller.setTrackNotifications(changedNotifications);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(controller.trackNotifications(), changedNotifications);

    controller.setTrackNotifications(changedNotifications);
    QCOMPARE(spy.count(), 1);
  }

  AppSettingsController restored;
  QCOMPARE(restored.trackNotifications(), changedNotifications);
}

void OsIntegrationTest::dockCoverSettingDefaultsAndPersists() {
  {
    AppSettingsController controller;
    QCOMPARE(controller.dockShowsCover(), false);

    QSignalSpy spy(&controller, &AppSettingsController::dockShowsCoverChanged);
    controller.setDockShowsCover(true);
    QCOMPARE(spy.count(), 1);
    QCOMPARE(controller.dockShowsCover(), true);

    controller.setDockShowsCover(true);
    QCOMPARE(spy.count(), 1);
  }

  AppSettingsController restored;
  QCOMPARE(restored.dockShowsCover(), true);
}

#if defined(Q_OS_MACOS) || defined(Q_OS_LINUX)

#ifdef Q_OS_MACOS

QString OsIntegrationTest::agentPath() const {
  return m_homeDir.path() +
         QStringLiteral("/Library/LaunchAgents/ru.yandex.yamusic.autostart.plist");
}

void OsIntegrationTest::autostartWritesAndRemovesEntry() {
  QVERIFY(!Integration::Autostart::isEnabled());
  QVERIFY(Integration::Autostart::setEnabled(true));
  QVERIFY(Integration::Autostart::isEnabled());
  QVERIFY(QFileInfo::exists(agentPath()));

  QSettings agent(agentPath(), QSettings::NativeFormat);
  const QStringList arguments = agent.value(QStringLiteral("ProgramArguments")).toStringList();
  QCOMPARE(arguments.value(0), QCoreApplication::applicationFilePath());
  QCOMPARE(arguments.value(1),
           QString::fromLatin1(Integration::Autostart::kLaunchedAtLoginArgument));

  QVERIFY(Integration::Autostart::setEnabled(false));
  QVERIFY(!QFileInfo::exists(agentPath()));
  QVERIFY(!Integration::Autostart::isEnabled());
}

void OsIntegrationTest::autostartRefreshRepointsMissingProgram() {
  QVERIFY(Integration::Autostart::setEnabled(true));

  {
    QSettings agent(agentPath(), QSettings::NativeFormat);
    agent.setValue(QStringLiteral("ProgramArguments"),
                   QStringList{QStringLiteral("/nonexistent/YaMusic"),
                               QString::fromLatin1(Integration::Autostart::kLaunchedAtLoginArgument)});
  }

  Integration::Autostart::refresh();

  QSettings agent(agentPath(), QSettings::NativeFormat);
  QCOMPARE(agent.value(QStringLiteral("ProgramArguments")).toStringList().value(0),
           QCoreApplication::applicationFilePath());
  QVERIFY(Integration::Autostart::isEnabled());
}

void OsIntegrationTest::autostartRefreshDoesNotCreateEntry() {
  Integration::Autostart::refresh();
  QVERIFY(!QFileInfo::exists(agentPath()));
  QVERIFY(!Integration::Autostart::isEnabled());
}

#else // Q_OS_LINUX

QString OsIntegrationTest::entryPath() const {
  return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) +
         QStringLiteral("/autostart/yamusic.desktop");
}

namespace {

QString execLineOf(const QString &path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) return {};

  while (!file.atEnd()) {
    const QByteArray line = file.readLine().trimmed();
    if (line.startsWith("Exec=")) return QString::fromUtf8(line.mid(5));
  }
  return {};
}

void writeTextFile(const QString &path, const QString &contents) {
  QDir().mkpath(QFileInfo(path).absolutePath());
  QFile file(path);
  QVERIFY(file.open(QIODevice::WriteOnly | QIODevice::Truncate));
  file.write(contents.toUtf8());
}

} // namespace

void OsIntegrationTest::autostartWritesAndRemovesEntry() {
  QVERIFY(!Integration::Autostart::isEnabled());
  QVERIFY(Integration::Autostart::setEnabled(true));
  QVERIFY(Integration::Autostart::isEnabled());
  QVERIFY(QFileInfo::exists(entryPath()));

  QCOMPARE(execLineOf(entryPath()),
           QCoreApplication::applicationFilePath() + QLatin1Char(' ') +
               QLatin1String(Integration::Autostart::kLaunchedAtLoginArgument));

  // Выключенная запись (Hidden=true) не считается включённым автозапуском.
  {
    QFile file(entryPath());
    QVERIFY(file.open(QIODevice::ReadOnly));
    QString contents = QString::fromUtf8(file.readAll());
    file.close();
    contents.replace(QStringLiteral("X-GNOME-Autostart-enabled=true"),
                     QStringLiteral("Hidden=true"));
    writeTextFile(entryPath(), contents);
  }
  QVERIFY(!Integration::Autostart::isEnabled());

  QVERIFY(Integration::Autostart::setEnabled(false));
  QVERIFY(!QFileInfo::exists(entryPath()));
  QVERIFY(!Integration::Autostart::isEnabled());
}

void OsIntegrationTest::autostartRefreshRepointsMissingProgram() {
  QVERIFY(Integration::Autostart::setEnabled(true));

  {
    QFile file(entryPath());
    QVERIFY(file.open(QIODevice::ReadOnly));
    QString contents = QString::fromUtf8(file.readAll());
    file.close();
    const int start = contents.indexOf(QStringLiteral("Exec="));
    const int end = contents.indexOf(u'\n', start);
    contents.replace(start, end - start,
                     QStringLiteral("Exec=\"/nonexistent/YaMusic\" ") +
                         QString::fromLatin1(Integration::Autostart::kLaunchedAtLoginArgument));
    writeTextFile(entryPath(), contents);
  }

  Integration::Autostart::refresh();

  QVERIFY(execLineOf(entryPath())
              .startsWith(QCoreApplication::applicationFilePath() + QLatin1Char(' ')));
  QVERIFY(Integration::Autostart::isEnabled());
}

void OsIntegrationTest::autostartRefreshDoesNotCreateEntry() {
  Integration::Autostart::refresh();
  QVERIFY(!QFileInfo::exists(entryPath()));
  QVERIFY(!Integration::Autostart::isEnabled());
}

void OsIntegrationTest::autostartFollowsAnotherAppImage() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());

  const QString older = dir.filePath(QStringLiteral("YaMusic-0.19.0-x86_64.AppImage"));
  const QString newer = dir.filePath(QStringLiteral("YaMusic-0.20.0-x86_64.AppImage"));

  // Файлы должны существовать, чтобы refresh считал старую запись живой.
  {
    for (const QString &path : {older, newer}) {
      QFile file(path);
      QVERIFY(file.open(QIODevice::WriteOnly));
    }
  }

  qputenv("APPIMAGE", older.toUtf8());
  QVERIFY(Integration::Autostart::setEnabled(true));
  QVERIFY(execLineOf(entryPath()).startsWith(older + QLatin1Char(' ')));

  qputenv("APPIMAGE", newer.toUtf8());
  Integration::Autostart::refresh();

  QVERIFY(execLineOf(entryPath()).startsWith(newer + QLatin1Char(' ')));
  QVERIFY(Integration::Autostart::isEnabled());
}

#endif

#endif

QTEST_MAIN(OsIntegrationTest)

#include "tst_os_integration.moc"
