#pragma once

#include "DockController.h"

// macOS: NSMenu как меню Dock, NSApplication.applicationIconImage для
// обложки и обработчик Apple Event kAEReopenApplication для возврата окна.
class DockControllerMacOS : public DockController {
  Q_OBJECT

public:
  DockControllerMacOS(PlaybackController *playback, AppSettingsController *settings,
                      QObject *parent = nullptr);
  ~DockControllerMacOS() override;

protected:
  void platformUpdateMenu(const MenuState &state) override;
  void platformSetCover(const QImage &composite) override;
  void platformWatchReopen() override;

private:
  class Impl;
  Impl *d = nullptr;
};
