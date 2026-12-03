#include "TrayController.h"

#include <QString>
#include <memory>

#if defined(YAMUSIC_TRAY_DBUS)
#include "LinuxTray.h"
#endif

// Вся Linux-логика (StatusNotifierItem + DBusMenu) вынесена в LinuxTray
// (см. LinuxTray.h/.cpp). Здесь остаётся только pimpl-фасад: состояние,
// по которому QML собирает подписи меню, и мост к QML-сигналам.

class TrayController::Private {
public:
  explicit Private(TrayController *owner) : q(owner) {}

  TrayController *q = nullptr;

  bool available = false;
  bool windowVisible = true;
  bool playing = false;
  bool hasTrack = false;
  bool canSkip = false;
  QString tooltip;

#if defined(YAMUSIC_TRAY_DBUS)
  std::unique_ptr<LinuxTray> linuxTray;
#endif
};

TrayController::TrayController(QObject *parent)
    : QObject(parent), m_private(std::make_unique<Private>(this)) {
#if defined(YAMUSIC_TRAY_DBUS)
  m_private->linuxTray = std::make_unique<LinuxTray>(this);

  connect(m_private->linuxTray.get(), &LinuxTray::availableChanged, this,
          [this](bool available) {
            m_private->available = available;
            emit availableChanged();
          });
#endif
}

TrayController::~TrayController() = default;

bool TrayController::isAvailable() const {
  return m_private->available;
}

bool TrayController::windowVisible() const {
  return m_private->windowVisible;
}

void TrayController::setWindowVisible(bool visible) {
  if (m_private->windowVisible == visible) return;

  m_private->windowVisible = visible;
  emit windowVisibleChanged();

#if defined(YAMUSIC_TRAY_DBUS)
  if (m_private->linuxTray) m_private->linuxTray->updateMenu();
#endif
}

bool TrayController::playing() const {
  return m_private->playing;
}

void TrayController::setPlaying(bool playing) {
  if (m_private->playing == playing) return;

  m_private->playing = playing;
  emit playingChanged();

#if defined(YAMUSIC_TRAY_DBUS)
  if (m_private->linuxTray) m_private->linuxTray->updateMenu();
#endif
}

bool TrayController::hasTrack() const {
  return m_private->hasTrack;
}

void TrayController::setHasTrack(bool hasTrack) {
  if (m_private->hasTrack == hasTrack) return;

  m_private->hasTrack = hasTrack;
  emit hasTrackChanged();

#if defined(YAMUSIC_TRAY_DBUS)
  if (m_private->linuxTray) m_private->linuxTray->updateMenu();
#endif
}

bool TrayController::canSkip() const {
  return m_private->canSkip;
}

void TrayController::setCanSkip(bool canSkip) {
  if (m_private->canSkip == canSkip) return;

  m_private->canSkip = canSkip;
  emit canSkipChanged();

#if defined(YAMUSIC_TRAY_DBUS)
  if (m_private->linuxTray) m_private->linuxTray->updateMenu();
#endif
}

QString TrayController::tooltip() const {
  return m_private->tooltip;
}

void TrayController::setTooltip(const QString &tooltip) {
  if (m_private->tooltip == tooltip) return;

  m_private->tooltip = tooltip;
  emit tooltipChanged();

#if defined(YAMUSIC_TRAY_DBUS)
  if (m_private->linuxTray) m_private->linuxTray->updateToolTip();
#endif
}