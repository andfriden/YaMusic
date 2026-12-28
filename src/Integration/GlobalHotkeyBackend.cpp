#include "GlobalHotkeyBackend.h"

#if defined(Q_OS_MACOS)
#include "GlobalHotkeyBackendMacOS.h"
#elif defined(Q_OS_WIN)
#include "GlobalHotkeyBackendWindows.h"
#elif defined(Q_OS_LINUX)
#include "GlobalHotkeyBackendLinux.h"
#endif

GlobalHotkeyBackend::GlobalHotkeyBackend(QObject *parent) : QObject(parent) {}

GlobalHotkeyBackend::~GlobalHotkeyBackend() = default;

GlobalHotkeyBackend *GlobalHotkeyBackend::create(QObject *parent) {
#if defined(Q_OS_MACOS)
  return new GlobalHotkeyBackendMacOS(parent);
#elif defined(Q_OS_WIN)
  return new GlobalHotkeyBackendWindows(parent);
#elif defined(Q_OS_LINUX)
  return new GlobalHotkeyBackendLinux(parent);
#else
  (void)parent;
  return nullptr;
#endif
}
