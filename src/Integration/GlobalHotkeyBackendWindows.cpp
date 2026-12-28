#include "GlobalHotkeyBackendWindows.h"

#include <QHash>
#include <QList>
#include <QMetaObject>

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>

#ifndef MOD_NOREPEAT
#define MOD_NOREPEAT 0x4000
#endif

namespace {

UINT windowsKeyCode(Qt::Key key) {
  if (key >= Qt::Key_A && key <= Qt::Key_Z) {
    return static_cast<UINT>('A' + (key - Qt::Key_A));
  }
  if (key >= Qt::Key_0 && key <= Qt::Key_9) {
    return static_cast<UINT>('0' + (key - Qt::Key_0));
  }
  if (key >= Qt::Key_F1 && key <= Qt::Key_F24) {
    return VK_F1 + static_cast<UINT>(key - Qt::Key_F1);
  }

  switch (key) {
  case Qt::Key_Space: return VK_SPACE;
  case Qt::Key_Tab: return VK_TAB;
  case Qt::Key_Backtab: return VK_TAB;
  case Qt::Key_Return: return VK_RETURN;
  case Qt::Key_Enter: return VK_RETURN;
  case Qt::Key_Escape: return VK_ESCAPE;
  case Qt::Key_Backspace: return VK_BACK;
  case Qt::Key_Delete: return VK_DELETE;
  case Qt::Key_Insert: return VK_INSERT;
  case Qt::Key_Home: return VK_HOME;
  case Qt::Key_End: return VK_END;
  case Qt::Key_PageUp: return VK_PRIOR;
  case Qt::Key_PageDown: return VK_NEXT;
  case Qt::Key_Left: return VK_LEFT;
  case Qt::Key_Right: return VK_RIGHT;
  case Qt::Key_Up: return VK_UP;
  case Qt::Key_Down: return VK_DOWN;
  case Qt::Key_Minus: return VK_OEM_MINUS;
  case Qt::Key_Equal: return VK_OEM_PLUS;
  case Qt::Key_BracketLeft: return VK_OEM_4;
  case Qt::Key_BracketRight: return VK_OEM_6;
  case Qt::Key_Backslash: return VK_OEM_5;
  case Qt::Key_Semicolon: return VK_OEM_1;
  case Qt::Key_Apostrophe: return VK_OEM_7;
  case Qt::Key_Comma: return VK_OEM_COMMA;
  case Qt::Key_Period: return VK_OEM_PERIOD;
  case Qt::Key_Slash: return VK_OEM_2;
  case Qt::Key_QuoteLeft: return VK_OEM_3;
  default: return 0;
  }
}

UINT windowsModifiers(Qt::KeyboardModifiers modifiers) {
  UINT result = 0;
  if (modifiers.testFlag(Qt::ControlModifier)) result |= MOD_CONTROL;
  if (modifiers.testFlag(Qt::AltModifier)) result |= MOD_ALT;
  if (modifiers.testFlag(Qt::ShiftModifier)) result |= MOD_SHIFT;
  if (modifiers.testFlag(Qt::MetaModifier)) result |= MOD_WIN;
  return result;
}

} // namespace

class GlobalHotkeyBackendWindows::Impl {
public:
  explicit Impl(GlobalHotkeyBackendWindows *owner) : owner(owner) {
    HINSTANCE instance = GetModuleHandleW(nullptr);

    WNDCLASSEXW windowClass = {};
    windowClass.cbSize = sizeof(windowClass);
    windowClass.lpfnWndProc = &Impl::windowProc;
    windowClass.hInstance = instance;
    windowClass.lpszClassName = L"YaMusicGlobalHotkeyWindow";
    if (RegisterClassExW(&windowClass) == 0 && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
      return;
    }

    window = CreateWindowExW(0, windowClass.lpszClassName, L"YaMusic hotkeys", 0, 0, 0, 0, 0,
                             HWND_MESSAGE, nullptr, instance, this);
  }

  ~Impl() {
    unregisterAll();
    if (window != nullptr) DestroyWindow(window);
  }

  static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam) {
    auto *self = reinterpret_cast<Impl *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    if (message == WM_NCCREATE) {
      auto *create = reinterpret_cast<CREATESTRUCTW *>(lParam);
      self = static_cast<Impl *>(create->lpCreateParams);
      SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
      return TRUE;
    }

    if (message == WM_HOTKEY && self != nullptr) {
      const QString actionId = self->idToAction.value(static_cast<int>(wParam));
      if (!actionId.isEmpty()) {
        GlobalHotkeyBackendWindows *backend = self->owner;
        QMetaObject::invokeMethod(
            backend, [backend, actionId]() { emit backend->activated(actionId); },
            Qt::QueuedConnection);
      }
      return 0;
    }

    return DefWindowProcW(hwnd, message, wParam, lParam);
  }

  RegisterResult registerHotkey(const QString &actionId, const QKeySequence &sequence) {
    unregisterHotkey(actionId);

    if (window == nullptr || sequence.isEmpty()) return RegisterResult::UnsupportedKey;

    const QKeyCombination combination = sequence[0];
    const UINT keyCode = windowsKeyCode(combination.key());
    if (keyCode == 0) return RegisterResult::UnsupportedKey;

    const UINT modifiers = windowsModifiers(combination.keyboardModifiers());
    if (modifiers == 0) return RegisterResult::UnsupportedKey;

    const int id = ++nextId;
    if (!RegisterHotKey(window, id, modifiers | MOD_NOREPEAT, keyCode)) {
      return RegisterResult::Conflict;
    }

    actionIds.insert(actionId, id);
    idToAction.insert(id, actionId);
    return RegisterResult::Ok;
  }

  void unregisterHotkey(const QString &actionId) {
    const auto it = actionIds.find(actionId);
    if (it == actionIds.end()) return;

    if (window != nullptr) UnregisterHotKey(window, it.value());
    idToAction.remove(it.value());
    actionIds.erase(it);
  }

  void unregisterAll() {
    if (window != nullptr) {
      const QList<int> ids = idToAction.keys();
      for (const int id : ids) UnregisterHotKey(window, id);
    }
    actionIds.clear();
    idToAction.clear();
  }

  GlobalHotkeyBackendWindows *owner = nullptr;
  HWND window = nullptr;
  int nextId = 0;
  QHash<QString, int> actionIds;
  QHash<int, QString> idToAction;
};

GlobalHotkeyBackendWindows::GlobalHotkeyBackendWindows(QObject *parent)
    : GlobalHotkeyBackend(parent), d(new Impl(this)) {}

GlobalHotkeyBackendWindows::~GlobalHotkeyBackendWindows() {
  delete d;
}

GlobalHotkeyBackend::RegisterResult GlobalHotkeyBackendWindows::registerHotkey(
    const QString &actionId, const QKeySequence &sequence) {
  return d->registerHotkey(actionId, sequence);
}

void GlobalHotkeyBackendWindows::unregisterHotkey(const QString &actionId) {
  d->unregisterHotkey(actionId);
}

void GlobalHotkeyBackendWindows::unregisterAll() {
  d->unregisterAll();
}
