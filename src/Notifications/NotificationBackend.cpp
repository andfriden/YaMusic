#include "NotificationBackend.h"

#if defined(Q_OS_MACOS)
#include "NotificationBackendMacOS.h"
#elif defined(Q_OS_LINUX)
#include "NotificationBackendLinux.h"
#elif defined(Q_OS_WIN)
#include "NotificationBackendWindows.h"
#endif

NotificationBackend::NotificationBackend(QObject *parent) : QObject(parent) {}

NotificationBackend::~NotificationBackend() = default;

NotificationBackend *NotificationBackend::create(QObject *parent) {
#if defined(Q_OS_MACOS)
  return new NotificationBackendMacOS(parent);
#elif defined(Q_OS_LINUX)
  return new NotificationBackendLinux(parent);
#elif defined(Q_OS_WIN)
  return new NotificationBackendWindows(parent);
#else
  (void)parent;
  return nullptr;
#endif
}
