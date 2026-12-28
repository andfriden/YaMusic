#pragma once

#include <QImage>
#include <QObject>
#include <QString>

class AppSettingsController;
class CoverCache;
class PlaybackController;

// macOS Dock: меню по правому клику на иконке (текущий трек, play/pause,
// следующий и предыдущий), обложка трека на иконке Dock и возврат окна по
// клику на иконку. На остальных платформах create() возвращает nullptr.
class DockController : public QObject {
  Q_OBJECT

public:
  struct MenuState {
    QString title;
    QString details;
    QString playPauseLabel;
    QString nextLabel;
    QString previousLabel;
    bool hasTrack = false;
    bool playing = false;
    bool canSkip = false;
  };

  DockController(PlaybackController *playback, AppSettingsController *settings,
                 QObject *parent = nullptr);
  ~DockController() override;

  static DockController *create(PlaybackController *playback, AppSettingsController *settings,
                                QObject *parent = nullptr);

  // Команды меню Dock.
  void playPause();
  void next();
  void previous();
  // Клик по иконке Dock или повторный запуск приложения: окно нужно поднять.
  void requestRaise();

signals:
  void raiseWindowRequested();

protected:
  void initialize();
  QImage composeCoverIcon(const QImage &cover) const;

  virtual void platformUpdateMenu(const MenuState &state) = 0;
  // composite пустое — вернуть значок приложения (обложка выключена или
  // трека нет).
  virtual void platformSetCover(const QImage &composite) = 0;
  virtual void platformWatchReopen() {}

private:
  void refreshMenu();
  void refreshCover();
  void handleCoverReady(const QString &trackId);

  PlaybackController *m_playback = nullptr;
  AppSettingsController *m_settings = nullptr;
  CoverCache *m_covers = nullptr;
};
