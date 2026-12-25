#pragma once

#include "GlobalHotkeyBackend.h"

// macOS: Carbon RegisterEventHotKey. Регистрация глобальных сочетаний
// через Carbon не требует разрешения Accessibility — система сама
// присылает kEventHotKeyPressed, даже когда окно не в фокусе.
class GlobalHotkeyBackendMacOS : public GlobalHotkeyBackend {
  Q_OBJECT

public:
  explicit GlobalHotkeyBackendMacOS(QObject *parent = nullptr);
  ~GlobalHotkeyBackendMacOS() override;

  RegisterResult registerHotkey(const QString &actionId,
                                const QKeySequence &sequence) override;
  void unregisterHotkey(const QString &actionId) override;
  void unregisterAll() override;

private:
  class Impl;
  Impl *d = nullptr;
};
