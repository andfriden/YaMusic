#include <QtTest>

#include <QGuiApplication>
#include <QQmlComponent>
#include <QQmlEngine>

// Значок трея: проверяем, что компонент действительно видим и что иконка
// выбрана правильная. Регрессия 0.18.1 была именно в потерянном visible —
// без такого теста её ловит только ручной запуск приложения.
class TrayIconTest : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();
  void trayIconIsVisible();
  void trayIconSourceAndMask();
  void tooltipIsForwarded();

private:
  QObject *createTray();

  QQmlEngine m_engine;
  QScopedPointer<QObject> m_tray;
};

namespace {

QUrl trayComponentUrl() {
  return QUrl::fromLocalFile(
      QStringLiteral(YAMUSIC_SOURCE_DIR "/qml/Components/AppTrayIcon.qml"));
}

} // namespace

QObject *TrayIconTest::createTray() {
  QQmlComponent component(&m_engine, trayComponentUrl());

  if (!component.isReady()) {
    qWarning("%s", qPrintable(component.errorString()));
    return nullptr;
  }

  return component.create();
}

void TrayIconTest::initTestCase() {
#if defined(Q_OS_LINUX)
  QSKIP("на Linux значок рисует StatusNotifierItem, SystemTrayIcon не создаётся");
#endif

  const QString platform = QGuiApplication::platformName();

  if (platform == QLatin1String("offscreen") ||
      platform == QLatin1String("minimal")) {
    QSKIP("без оконной системы значок трея не создаётся");
  }
}

void TrayIconTest::trayIconIsVisible() {
  m_tray.reset(createTray());
  QVERIFY(m_tray);

  QCOMPARE(m_tray->property("trayVisible").toBool(), true);
}

void TrayIconTest::trayIconSourceAndMask() {
  m_tray.reset(createTray());
  QVERIFY(m_tray);

  const QString source = m_tray->property("trayIconSource").toString();
  QVERIFY2(source.contains(QStringLiteral("tray-icon")), qPrintable(source));

#if defined(Q_OS_MACOS)
  QVERIFY2(source.endsWith(QStringLiteral("tray-icon.svg")), qPrintable(source));
  QCOMPARE(m_tray->property("trayIconMask").toBool(), true);
#else
  QVERIFY2(source.endsWith(QStringLiteral("tray-icon-color.svg")),
           qPrintable(source));
  QCOMPARE(m_tray->property("trayIconMask").toBool(), false);
#endif
}

void TrayIconTest::tooltipIsForwarded() {
  m_tray.reset(createTray());
  QVERIFY(m_tray);

  m_tray->setProperty("tooltip", QStringLiteral("Исполнитель — трек"));

  QCOMPARE(m_tray->property("trayTooltip").toString(),
           QStringLiteral("Исполнитель — трек"));
}

QTEST_MAIN(TrayIconTest)

#include "tst_tray_icon.moc"
