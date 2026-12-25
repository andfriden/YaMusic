#pragma once

#include "GlobalHotkeyBackend.h"

// Windows: RegisterHotKey на скрытом message-only окне. Окно получает
// WM_HOTKEY и досылает действие в поток Qt.
class GlobalHotkeyBackendWindows : public GlobalHotkeyBackend {
  Q_OBJECT

public:
  explicit GlobalHotkeyBackendWindows(QObject *parent = nullptr);
  ~GlobalHotkeyBackendWindows() override;

  RegisterResult registerHotkey(const QString &actionId,
                                const QKeySequence &sequence) override;
  void unregisterHotkey(const QString &actionId) override;
  void unregisterAll() override;

private:
  class Impl;
  Impl *d = nullptr;
};
