#include "../src/Integration/GlobalHotkeyBackend.h"
#include "../src/Integration/HotkeysController.h"

#ifdef Q_OS_MACOS
#include "../src/Integration/GlobalHotkeyBackendMacOS.h"
#endif

#include <QHash>
#include <QSettings>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

namespace {

class FakeHotkeyBackend : public GlobalHotkeyBackend {
public:
  explicit FakeHotkeyBackend(QObject *parent = nullptr) : GlobalHotkeyBackend(parent) {}

  bool isSupported() const override { return supported; }
  QString unavailableReason() const override {
    return supported ? QString() : QStringLiteral("нет поддержки");
  }

  RegisterResult registerHotkey(const QString &actionId,
                                const QKeySequence &sequence) override {
    const QString text = sequence.toString(QKeySequence::PortableText);
    if (!supported) return RegisterResult::UnsupportedKey;
    if (text == failSequence) return RegisterResult::Conflict;
    registered.insert(actionId, text);
    return RegisterResult::Ok;
  }

  void unregisterHotkey(const QString &actionId) override {
    registered.remove(actionId);
  }

  void unregisterAll() override {
    registered.clear();
  }

  void fire(const QString &actionId) {
    emit activated(actionId);
  }

  bool supported = true;
  QString failSequence;
  QHash<QString, QString> registered;
};

QVariantMap bindingFor(const QVariantList &list, const QString &id) {
  for (const QVariant &item : list) {
    const QVariantMap map = item.toMap();
    if (map.value(QStringLiteral("id")).toString() == id) return map;
  }
  return {};
}

} // namespace

class HotkeysTest : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();
  void init();
  void cleanup();

  void defaultsRegisteredAndDisplayed();
  void changedBindingPersistsAndRestores();
  void duplicateBindingIsRejected();
  void osConflictShowsErrorAndCanBeReassigned();
  void clearAndResetDefaults();
  void sequenceFromKeyNeedsModifier();
  void unsupportedBackendIsReported();
  void actionHandlerReceivesActivatedAction();

#ifdef Q_OS_MACOS
  void macBackendRegistersAndDetectsConflict();
#endif

private:
  QTemporaryDir m_settingsDir;
};

void HotkeysTest::initTestCase() {
  QVERIFY(m_settingsDir.isValid());

  QCoreApplication::setOrganizationName(QStringLiteral("YaMusicTests"));
  QCoreApplication::setApplicationName(QStringLiteral("HotkeysTest"));
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_settingsDir.path());
}

void HotkeysTest::init() {
  QSettings settings;
  settings.clear();
  settings.sync();
}

void HotkeysTest::cleanup() {
  QSettings settings;
  settings.clear();
  settings.sync();
}

void HotkeysTest::defaultsRegisteredAndDisplayed() {
  FakeHotkeyBackend *backend = new FakeHotkeyBackend;
  HotkeysController controller(backend);

  QVERIFY(controller.isSupported());
  QVERIFY(controller.supportError().isEmpty());

  const QVariantList bindings = controller.bindings();
  QCOMPARE(bindings.size(), 9);
  QCOMPARE(backend->registered.size(), 9);

  const QVariantMap playPause = bindingFor(bindings, QStringLiteral("playPause"));
  QCOMPARE(playPause.value(QStringLiteral("sequence")).toString(),
           QStringLiteral("Ctrl+Alt+P"));
  QVERIFY(!playPause.value(QStringLiteral("display")).toString().isEmpty());
  QVERIFY(playPause.value(QStringLiteral("error")).toString().isEmpty());
  QCOMPARE(backend->registered.value(QStringLiteral("playPause")),
           QStringLiteral("Ctrl+Alt+P"));
}

void HotkeysTest::changedBindingPersistsAndRestores() {
  FakeHotkeyBackend *backend = new FakeHotkeyBackend;
  HotkeysController controller(backend);

  controller.setBinding(QStringLiteral("playPause"), QStringLiteral("Ctrl+Alt+K"));

  QCOMPARE(bindingFor(controller.bindings(), QStringLiteral("playPause"))
               .value(QStringLiteral("sequence"))
               .toString(),
           QStringLiteral("Ctrl+Alt+K"));
  QCOMPARE(backend->registered.value(QStringLiteral("playPause")),
           QStringLiteral("Ctrl+Alt+K"));

  {
    QSettings settings;
    QCOMPARE(settings.value(QStringLiteral("hotkeys/playPause")).toString(),
             QStringLiteral("Ctrl+Alt+K"));
  }

  FakeHotkeyBackend *restoredBackend = new FakeHotkeyBackend;
  HotkeysController restored(restoredBackend);
  QCOMPARE(bindingFor(restored.bindings(), QStringLiteral("playPause"))
               .value(QStringLiteral("sequence"))
               .toString(),
           QStringLiteral("Ctrl+Alt+K"));
  QCOMPARE(restoredBackend->registered.value(QStringLiteral("playPause")),
           QStringLiteral("Ctrl+Alt+K"));
}

void HotkeysTest::duplicateBindingIsRejected() {
  FakeHotkeyBackend *backend = new FakeHotkeyBackend;
  HotkeysController controller(backend);

  controller.setBinding(QStringLiteral("next"), QStringLiteral("Ctrl+Alt+P"));

  const QVariantMap next = bindingFor(controller.bindings(), QStringLiteral("next"));
  QCOMPARE(next.value(QStringLiteral("sequence")).toString(),
           QStringLiteral("Ctrl+Alt+Right"));
  QVERIFY(!next.value(QStringLiteral("error")).toString().isEmpty());
  QCOMPARE(backend->registered.value(QStringLiteral("next")),
           QStringLiteral("Ctrl+Alt+Right"));
}

void HotkeysTest::osConflictShowsErrorAndCanBeReassigned() {
  FakeHotkeyBackend *backend = new FakeHotkeyBackend;
  backend->failSequence = QStringLiteral("Ctrl+Alt+K");
  HotkeysController controller(backend);

  controller.setBinding(QStringLiteral("playPause"), QStringLiteral("Ctrl+Alt+K"));

  QVariantMap playPause = bindingFor(controller.bindings(), QStringLiteral("playPause"));
  QCOMPARE(playPause.value(QStringLiteral("sequence")).toString(),
           QStringLiteral("Ctrl+Alt+K"));
  QVERIFY(!playPause.value(QStringLiteral("error")).toString().isEmpty());
  QVERIFY(!backend->registered.contains(QStringLiteral("playPause")));

  backend->failSequence.clear();
  controller.setBinding(QStringLiteral("playPause"), QStringLiteral("Ctrl+Alt+J"));

  playPause = bindingFor(controller.bindings(), QStringLiteral("playPause"));
  QCOMPARE(playPause.value(QStringLiteral("sequence")).toString(),
           QStringLiteral("Ctrl+Alt+J"));
  QVERIFY(playPause.value(QStringLiteral("error")).toString().isEmpty());
  QCOMPARE(backend->registered.value(QStringLiteral("playPause")),
           QStringLiteral("Ctrl+Alt+J"));
}

void HotkeysTest::clearAndResetDefaults() {
  FakeHotkeyBackend *backend = new FakeHotkeyBackend;
  HotkeysController controller(backend);

  controller.clearBinding(QStringLiteral("like"));
  QVariantMap like = bindingFor(controller.bindings(), QStringLiteral("like"));
  QVERIFY(like.value(QStringLiteral("sequence")).toString().isEmpty());
  QVERIFY(like.value(QStringLiteral("display")).toString().isEmpty());
  QVERIFY(!backend->registered.contains(QStringLiteral("like")));

  {
    QSettings settings;
    QVERIFY(settings.contains(QStringLiteral("hotkeys/like")));
    QVERIFY(settings.value(QStringLiteral("hotkeys/like")).toString().isEmpty());
  }

  controller.resetDefaults();

  const QVariantList bindings = controller.bindings();
  like = bindingFor(bindings, QStringLiteral("like"));
  QCOMPARE(like.value(QStringLiteral("sequence")).toString(),
           QStringLiteral("Ctrl+Alt+L"));
  QVERIFY(like.value(QStringLiteral("error")).toString().isEmpty());
  QCOMPARE(backend->registered.size(), 9);
}

void HotkeysTest::sequenceFromKeyNeedsModifier() {
  FakeHotkeyBackend *backend = new FakeHotkeyBackend;
  HotkeysController controller(backend);

  QCOMPARE(controller.sequenceFromKey(Qt::Key_P,
                                      Qt::ControlModifier | Qt::AltModifier),
           QStringLiteral("Ctrl+Alt+P"));
  QVERIFY(controller.sequenceFromKey(Qt::Key_P, Qt::NoModifier).isEmpty());
  QVERIFY(controller.sequenceFromKey(Qt::Key_Control, Qt::ControlModifier).isEmpty());
  QVERIFY(controller.sequenceFromKey(Qt::Key_unknown, Qt::AltModifier).isEmpty());
}

void HotkeysTest::unsupportedBackendIsReported() {
  FakeHotkeyBackend *backend = new FakeHotkeyBackend;
  backend->supported = false;
  HotkeysController controller(backend);

  QVERIFY(!controller.isSupported());
  QCOMPARE(controller.supportError(), QStringLiteral("нет поддержки"));
  QVERIFY(backend->registered.isEmpty());
}

void HotkeysTest::actionHandlerReceivesActivatedAction() {
  FakeHotkeyBackend *backend = new FakeHotkeyBackend;
  HotkeysController controller(backend);

  QString received;
  controller.setActionHandler([&received](const QString &actionId) { received = actionId; });

  backend->fire(QStringLiteral("next"));
  QCOMPARE(received, QStringLiteral("next"));
}

#ifdef Q_OS_MACOS
void HotkeysTest::macBackendRegistersAndDetectsConflict() {
  GlobalHotkeyBackendMacOS backend;
  const QKeySequence sequence =
      QKeySequence::fromString(QStringLiteral("Ctrl+Alt+Shift+F12"), QKeySequence::PortableText);

  QCOMPARE(int(backend.registerHotkey(QStringLiteral("first"), sequence)),
           int(GlobalHotkeyBackend::RegisterResult::Ok));
  QCOMPARE(int(backend.registerHotkey(QStringLiteral("second"), sequence)),
           int(GlobalHotkeyBackend::RegisterResult::Conflict));

  backend.unregisterHotkey(QStringLiteral("first"));
  QCOMPARE(int(backend.registerHotkey(QStringLiteral("second"), sequence)),
           int(GlobalHotkeyBackend::RegisterResult::Ok));

  backend.unregisterAll();
}
#endif

QTEST_MAIN(HotkeysTest)

#include "tst_hotkeys.moc"
