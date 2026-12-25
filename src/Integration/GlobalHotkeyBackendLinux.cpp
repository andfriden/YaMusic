#include "GlobalHotkeyBackendLinux.h"

#include <QCoreApplication>
#include <QHash>
#include <QList>
#include <QMetaObject>

#include <utility>

#ifdef YAMUSIC_HAS_X11
#include <QSocketNotifier>

#include <X11/Xlib.h>
#include <X11/keysym.h>

namespace {

KeySym x11KeySym(Qt::Key key) {
  if (key >= Qt::Key_A && key <= Qt::Key_Z) {
    const char letter = static_cast<char>('a' + (key - Qt::Key_A));
    return XStringToKeysym(QByteArray(1, letter).constData());
  }
  if (key >= Qt::Key_0 && key <= Qt::Key_9) {
    const char digit = static_cast<char>('0' + (key - Qt::Key_0));
    return XStringToKeysym(QByteArray(1, digit).constData());
  }
  if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
    return XK_F1 + (key - Qt::Key_F1);
  }

  switch (key) {
  case Qt::Key_Space: return XK_space;
  case Qt::Key_Tab: return XK_Tab;
  case Qt::Key_Backtab: return XK_Tab;
  case Qt::Key_Return: return XK_Return;
  case Qt::Key_Enter: return XK_KP_Enter;
  case Qt::Key_Escape: return XK_Escape;
  case Qt::Key_Backspace: return XK_BackSpace;
  case Qt::Key_Delete: return XK_Delete;
  case Qt::Key_Insert: return XK_Insert;
  case Qt::Key_Home: return XK_Home;
  case Qt::Key_End: return XK_End;
  case Qt::Key_PageUp: return XK_Prior;
  case Qt::Key_PageDown: return XK_Next;
  case Qt::Key_Left: return XK_Left;
  case Qt::Key_Right: return XK_Right;
  case Qt::Key_Up: return XK_Up;
  case Qt::Key_Down: return XK_Down;
  case Qt::Key_Minus: return XK_minus;
  case Qt::Key_Equal: return XK_equal;
  case Qt::Key_BracketLeft: return XK_bracketleft;
  case Qt::Key_BracketRight: return XK_bracketright;
  case Qt::Key_Backslash: return XK_backslash;
  case Qt::Key_Semicolon: return XK_semicolon;
  case Qt::Key_Apostrophe: return XK_apostrophe;
  case Qt::Key_Comma: return XK_comma;
  case Qt::Key_Period: return XK_period;
  case Qt::Key_Slash: return XK_slash;
  case Qt::Key_QuoteLeft: return XK_grave;
  default: return NoSymbol;
  }
}

unsigned int x11Modifiers(Qt::KeyboardModifiers modifiers) {
  unsigned int result = 0;
  if (modifiers.testFlag(Qt::ControlModifier)) result |= ControlMask;
  if (modifiers.testFlag(Qt::AltModifier)) result |= Mod1Mask;
  if (modifiers.testFlag(Qt::ShiftModifier)) result |= ShiftMask;
  if (modifiers.testFlag(Qt::MetaModifier)) result |= Mod4Mask;
  return result;
}

int gLastXError = 0;

int xErrorHandler(Display *, XErrorEvent *event) {
  if (event->error_code == BadAccess) gLastXError = BadAccess;
  return 0;
}

} // namespace
#endif

class GlobalHotkeyBackendLinux::Impl {
public:
  explicit Impl(GlobalHotkeyBackendLinux *owner) : owner(owner) {
#ifdef YAMUSIC_HAS_X11
    if (qEnvironmentVariable("XDG_SESSION_TYPE")
            .compare(QStringLiteral("wayland"), Qt::CaseInsensitive) == 0) {
      unavailable = QCoreApplication::translate(
          "GlobalHotkeyBackend", "Глобальные горячие клавиши недоступны в сессии Wayland");
      return;
    }

    display = XOpenDisplay(nullptr);
    if (display == nullptr) {
      unavailable = QCoreApplication::translate(
          "GlobalHotkeyBackend", "Не удалось открыть X11-дисплей");
      return;
    }

    rootWindow = DefaultRootWindow(display);
    notifier = new QSocketNotifier(ConnectionNumber(display), QSocketNotifier::Read, owner);
    QObject::connect(notifier, &QSocketNotifier::activated, owner,
                     [this]() { processEvents(); });
#else
    unavailable = QCoreApplication::translate(
        "GlobalHotkeyBackend",
        "Сборка без поддержки X11: глобальные горячие клавиши недоступны");
#endif
  }

  ~Impl() {
#ifdef YAMUSIC_HAS_X11
    unregisterAll();
    if (display != nullptr) XCloseDisplay(display);
#endif
  }

#ifdef YAMUSIC_HAS_X11
  struct Entry {
    KeyCode keyCode = 0;
    unsigned int modifiers = 0;
    QList<unsigned int> masks;
  };

  void processEvents() {
    while (display != nullptr && XPending(display) > 0) {
      XEvent event{};
      XNextEvent(display, &event);
      if (event.type != KeyPress) continue;

      // LockMask — Caps Lock, Mod2Mask обычно Num Lock: в маске захвата
      // они не участвуют, поэтому в событии их отбрасываем.
      const unsigned int state =
          event.xkey.state & ~(LockMask | Mod2Mask);
      const quint64 key = (static_cast<quint64>(event.xkey.keycode) << 32) | state;
      const QString actionId = keyToAction.value(key);
      if (actionId.isEmpty()) continue;

      QMetaObject::invokeMethod(
          owner, [owner = owner, actionId]() { emit owner->activated(actionId); },
          Qt::QueuedConnection);
    }
  }

  RegisterResult registerHotkey(const QString &actionId, const QKeySequence &sequence) {
    unregisterHotkey(actionId);
    if (display == nullptr || sequence.isEmpty()) return RegisterResult::UnsupportedKey;

    const QKeyCombination combination = sequence[0];
    const KeySym keysym = x11KeySym(combination.key());
    if (keysym == NoSymbol) return RegisterResult::UnsupportedKey;

    const KeyCode keyCode = XKeysymToKeycode(display, keysym);
    if (keyCode == 0) return RegisterResult::UnsupportedKey;

    const unsigned int modifiers = x11Modifiers(combination.keyboardModifiers());
    if (modifiers == 0) return RegisterResult::UnsupportedKey;

    Entry entry;
    entry.keyCode = keyCode;
    entry.modifiers = modifiers;

    const unsigned int lockVariants[] = {
        modifiers,
        modifiers | LockMask,
        modifiers | Mod2Mask,
        modifiers | LockMask | Mod2Mask,
    };

    XErrorHandler previousHandler = XSetErrorHandler(&xErrorHandler);
    gLastXError = 0;

    for (const unsigned int mask : lockVariants) {
      if (entry.masks.contains(mask)) continue;
      XGrabKey(display, keyCode, mask, rootWindow, False, GrabModeAsync, GrabModeAsync);
      entry.masks.append(mask);
    }
    XSync(display, False);
    XSetErrorHandler(previousHandler);

    if (gLastXError != 0) {
      for (const unsigned int mask : entry.masks) {
        XUngrabKey(display, keyCode, mask, rootWindow);
      }
      XSync(display, False);
      return RegisterResult::Conflict;
    }

    entries.insert(actionId, entry);
    keyToAction.insert((static_cast<quint64>(keyCode) << 32) | modifiers, actionId);
    return RegisterResult::Ok;
  }

  void unregisterHotkey(const QString &actionId) {
    const auto it = entries.find(actionId);
    if (it == entries.end()) return;

    if (display != nullptr) {
      for (const unsigned int mask : it->masks) {
        XUngrabKey(display, it->keyCode, mask, rootWindow);
      }
      XSync(display, False);
    }

    keyToAction.remove((static_cast<quint64>(it->keyCode) << 32) | it->modifiers);
    entries.erase(it);
  }

  void unregisterAll() {
    if (display != nullptr) {
      for (const Entry &entry : std::as_const(entries)) {
        for (const unsigned int mask : entry.masks) {
          XUngrabKey(display, entry.keyCode, mask, rootWindow);
        }
      }
      XSync(display, False);
    }
    entries.clear();
    keyToAction.clear();
  }
#endif

  GlobalHotkeyBackendLinux *owner = nullptr;
  QString unavailable;

#ifdef YAMUSIC_HAS_X11
  Display *display = nullptr;
  Window rootWindow = 0;
  QSocketNotifier *notifier = nullptr;
  QHash<QString, Entry> entries;
  QHash<quint64, QString> keyToAction;
#endif
};

GlobalHotkeyBackendLinux::GlobalHotkeyBackendLinux(QObject *parent)
    : GlobalHotkeyBackend(parent), d(new Impl(this)) {}

GlobalHotkeyBackendLinux::~GlobalHotkeyBackendLinux() {
  delete d;
}

bool GlobalHotkeyBackendLinux::isSupported() const {
#ifdef YAMUSIC_HAS_X11
  return d->display != nullptr && d->unavailable.isEmpty();
#else
  return false;
#endif
}

QString GlobalHotkeyBackendLinux::unavailableReason() const {
  return d->unavailable;
}

GlobalHotkeyBackend::RegisterResult GlobalHotkeyBackendLinux::registerHotkey(
    const QString &actionId, const QKeySequence &sequence) {
#ifdef YAMUSIC_HAS_X11
  return d->registerHotkey(actionId, sequence);
#else
  (void)actionId;
  (void)sequence;
  return RegisterResult::UnsupportedKey;
#endif
}

void GlobalHotkeyBackendLinux::unregisterHotkey(const QString &actionId) {
#ifdef YAMUSIC_HAS_X11
  d->unregisterHotkey(actionId);
#else
  (void)actionId;
#endif
}

void GlobalHotkeyBackendLinux::unregisterAll() {
#ifdef YAMUSIC_HAS_X11
  d->unregisterAll();
#endif
}
