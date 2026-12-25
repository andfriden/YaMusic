#include "GlobalHotkeyBackendMacOS.h"

#include <QHash>
#include <QMetaObject>

#include <Carbon/Carbon.h>

namespace {

// Qt::Key -> аппаратный виртуальный код macOS (Carbon). Нужны только
// клавиши, которые реально можно записать в настройках.
bool macKeyCode(Qt::Key key, UInt32 *out) {
  UInt32 code = 0;

  switch (key) {
  case Qt::Key_A: code = kVK_ANSI_A; break;
  case Qt::Key_B: code = kVK_ANSI_B; break;
  case Qt::Key_C: code = kVK_ANSI_C; break;
  case Qt::Key_D: code = kVK_ANSI_D; break;
  case Qt::Key_E: code = kVK_ANSI_E; break;
  case Qt::Key_F: code = kVK_ANSI_F; break;
  case Qt::Key_G: code = kVK_ANSI_G; break;
  case Qt::Key_H: code = kVK_ANSI_H; break;
  case Qt::Key_I: code = kVK_ANSI_I; break;
  case Qt::Key_J: code = kVK_ANSI_J; break;
  case Qt::Key_K: code = kVK_ANSI_K; break;
  case Qt::Key_L: code = kVK_ANSI_L; break;
  case Qt::Key_M: code = kVK_ANSI_M; break;
  case Qt::Key_N: code = kVK_ANSI_N; break;
  case Qt::Key_O: code = kVK_ANSI_O; break;
  case Qt::Key_P: code = kVK_ANSI_P; break;
  case Qt::Key_Q: code = kVK_ANSI_Q; break;
  case Qt::Key_R: code = kVK_ANSI_R; break;
  case Qt::Key_S: code = kVK_ANSI_S; break;
  case Qt::Key_T: code = kVK_ANSI_T; break;
  case Qt::Key_U: code = kVK_ANSI_U; break;
  case Qt::Key_V: code = kVK_ANSI_V; break;
  case Qt::Key_W: code = kVK_ANSI_W; break;
  case Qt::Key_X: code = kVK_ANSI_X; break;
  case Qt::Key_Y: code = kVK_ANSI_Y; break;
  case Qt::Key_Z: code = kVK_ANSI_Z; break;

  case Qt::Key_0: code = kVK_ANSI_0; break;
  case Qt::Key_1: code = kVK_ANSI_1; break;
  case Qt::Key_2: code = kVK_ANSI_2; break;
  case Qt::Key_3: code = kVK_ANSI_3; break;
  case Qt::Key_4: code = kVK_ANSI_4; break;
  case Qt::Key_5: code = kVK_ANSI_5; break;
  case Qt::Key_6: code = kVK_ANSI_6; break;
  case Qt::Key_7: code = kVK_ANSI_7; break;
  case Qt::Key_8: code = kVK_ANSI_8; break;
  case Qt::Key_9: code = kVK_ANSI_9; break;

  case Qt::Key_Space: code = kVK_Space; break;
  case Qt::Key_Tab: code = kVK_Tab; break;
  case Qt::Key_Backtab: code = kVK_Tab; break;
  case Qt::Key_Return: code = kVK_Return; break;
  case Qt::Key_Enter: code = kVK_ANSI_KeypadEnter; break;
  case Qt::Key_Escape: code = kVK_Escape; break;
  case Qt::Key_Backspace: code = kVK_Delete; break;
  case Qt::Key_Delete: code = kVK_ForwardDelete; break;
  case Qt::Key_Insert: code = kVK_Help; break;
  case Qt::Key_Home: code = kVK_Home; break;
  case Qt::Key_End: code = kVK_End; break;
  case Qt::Key_PageUp: code = kVK_PageUp; break;
  case Qt::Key_PageDown: code = kVK_PageDown; break;
  case Qt::Key_Left: code = kVK_LeftArrow; break;
  case Qt::Key_Right: code = kVK_RightArrow; break;
  case Qt::Key_Up: code = kVK_UpArrow; break;
  case Qt::Key_Down: code = kVK_DownArrow; break;

  case Qt::Key_F1: code = kVK_F1; break;
  case Qt::Key_F2: code = kVK_F2; break;
  case Qt::Key_F3: code = kVK_F3; break;
  case Qt::Key_F4: code = kVK_F4; break;
  case Qt::Key_F5: code = kVK_F5; break;
  case Qt::Key_F6: code = kVK_F6; break;
  case Qt::Key_F7: code = kVK_F7; break;
  case Qt::Key_F8: code = kVK_F8; break;
  case Qt::Key_F9: code = kVK_F9; break;
  case Qt::Key_F10: code = kVK_F10; break;
  case Qt::Key_F11: code = kVK_F11; break;
  case Qt::Key_F12: code = kVK_F12; break;

  case Qt::Key_Minus: code = kVK_ANSI_Minus; break;
  case Qt::Key_Equal: code = kVK_ANSI_Equal; break;
  case Qt::Key_BracketLeft: code = kVK_ANSI_LeftBracket; break;
  case Qt::Key_BracketRight: code = kVK_ANSI_RightBracket; break;
  case Qt::Key_Backslash: code = kVK_ANSI_Backslash; break;
  case Qt::Key_Semicolon: code = kVK_ANSI_Semicolon; break;
  case Qt::Key_Apostrophe: code = kVK_ANSI_Quote; break;
  case Qt::Key_Comma: code = kVK_ANSI_Comma; break;
  case Qt::Key_Period: code = kVK_ANSI_Period; break;
  case Qt::Key_Slash: code = kVK_ANSI_Slash; break;
  case Qt::Key_QuoteLeft: code = kVK_ANSI_Grave; break;

  default:
    return false;
  }

  *out = code;
  return true;
}

UInt32 macModifiers(Qt::KeyboardModifiers modifiers) {
  UInt32 result = 0;

  // В Qt на macOS ControlModifier — это Command (⌘), а MetaModifier —
  // физический Control (⌃): так же раскладывает сочетания QKeySequence.
  if (modifiers.testFlag(Qt::ControlModifier)) result |= cmdKey;
  if (modifiers.testFlag(Qt::AltModifier)) result |= optionKey;
  if (modifiers.testFlag(Qt::ShiftModifier)) result |= shiftKey;
  if (modifiers.testFlag(Qt::MetaModifier)) result |= controlKey;

  return result;
}

} // namespace

class GlobalHotkeyBackendMacOS::Impl {
public:
  explicit Impl(GlobalHotkeyBackendMacOS *owner) : owner(owner) {
    EventTypeSpec eventType = {kEventClassKeyboard, kEventHotKeyPressed};
    handlerUpp = NewEventHandlerUPP(&Impl::eventHandler);
    InstallApplicationEventHandler(handlerUpp, 1, &eventType, this, &handlerRef);
  }

  ~Impl() {
    unregisterAll();
    if (handlerRef != nullptr) RemoveEventHandler(handlerRef);
    if (handlerUpp != nullptr) DisposeEventHandlerUPP(handlerUpp);
  }

  struct Entry {
    UInt32 id = 0;
    EventHotKeyRef ref = nullptr;
  };

  static OSStatus eventHandler(EventHandlerCallRef, EventRef event, void *userData) {
    auto *self = static_cast<Impl *>(userData);

    EventHotKeyID hotkeyId{};
    if (GetEventParameter(event, kEventParamDirectObject, typeEventHotKeyID, nullptr,
                          sizeof(hotkeyId), nullptr, &hotkeyId) != noErr) {
      return noErr;
    }

    const QString actionId = self->idToAction.value(hotkeyId.id);
    if (!actionId.isEmpty()) {
      GlobalHotkeyBackendMacOS *owner = self->owner;
      QMetaObject::invokeMethod(
          owner, [owner, actionId]() { emit owner->activated(actionId); }, Qt::QueuedConnection);
    }
    return noErr;
  }

  RegisterResult registerHotkey(const QString &actionId, const QKeySequence &sequence) {
    unregisterHotkey(actionId);

    if (sequence.isEmpty()) return RegisterResult::UnsupportedKey;

    const QKeyCombination combination = sequence[0];
    UInt32 keyCode = 0;
    if (!macKeyCode(combination.key(), &keyCode)) return RegisterResult::UnsupportedKey;

    const UInt32 modifiers = macModifiers(combination.keyboardModifiers());
    if (modifiers == 0) return RegisterResult::UnsupportedKey;

    const UInt32 id = ++nextId;
    EventHotKeyID hotkeyId{};
    hotkeyId.signature = 'YMHK';
    hotkeyId.id = id;

    EventHotKeyRef ref = nullptr;
    const OSStatus status = RegisterEventHotKey(keyCode, modifiers, hotkeyId,
                                                GetApplicationEventTarget(), 0, &ref);
    if (status != noErr || ref == nullptr) {
      return RegisterResult::Conflict;
    }

    entries.insert(actionId, {id, ref});
    idToAction.insert(id, actionId);
    return RegisterResult::Ok;
  }

  void unregisterHotkey(const QString &actionId) {
    const auto it = entries.find(actionId);
    if (it == entries.end()) return;

    if (it->ref != nullptr) UnregisterEventHotKey(it->ref);
    idToAction.remove(it->id);
    entries.erase(it);
  }

  void unregisterAll() {
    for (const Entry &entry : std::as_const(entries)) {
      if (entry.ref != nullptr) UnregisterEventHotKey(entry.ref);
    }
    entries.clear();
    idToAction.clear();
  }

  GlobalHotkeyBackendMacOS *owner = nullptr;
  EventHandlerRef handlerRef = nullptr;
  EventHandlerUPP handlerUpp = nullptr;
  UInt32 nextId = 0;
  QHash<QString, Entry> entries;
  QHash<UInt32, QString> idToAction;
};

GlobalHotkeyBackendMacOS::GlobalHotkeyBackendMacOS(QObject *parent)
    : GlobalHotkeyBackend(parent), d(new Impl(this)) {}

GlobalHotkeyBackendMacOS::~GlobalHotkeyBackendMacOS() {
  delete d;
}

GlobalHotkeyBackend::RegisterResult GlobalHotkeyBackendMacOS::registerHotkey(
    const QString &actionId, const QKeySequence &sequence) {
  return d->registerHotkey(actionId, sequence);
}

void GlobalHotkeyBackendMacOS::unregisterHotkey(const QString &actionId) {
  d->unregisterHotkey(actionId);
}

void GlobalHotkeyBackendMacOS::unregisterAll() {
  d->unregisterAll();
}
