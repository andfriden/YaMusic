#pragma once

#include "GlobalHotkeyBackend.h"

// Linux: XGrabKey на отдельном X11-подключении (X11-сессия). В Wayland
// глобальные сочетания недоступны — бэкенд честно сообщает об этом.
class GlobalHotkeyBackendLinux : public GlobalHotkeyBackend {
  Q_OBJECT

public:
  explicit GlobalHotkeyBackendLinux(QObject *parent = nullptr);
  ~GlobalHotkeyBackendLinux() override;

  bool isSupported() const override;
  QString unavailableReason() const override;

  RegisterResult registerHotkey(const QString &actionId,
                                const QKeySequence &sequence) override;
  void unregisterHotkey(const QString &actionId) override;
  void unregisterAll() override;

private:
  class Impl;
  Impl *d = nullptr;
};
