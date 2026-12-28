#pragma once

#include <QImage>
#include <QObject>
#include <QString>

class AppSettingsController;
class CoverCache;
class NotificationBackend;
class PlaybackController;
class QTimer;

class TrackNotificationService : public QObject {
  Q_OBJECT

public:
  TrackNotificationService(PlaybackController *playback, AppSettingsController *settings,
                           QObject *parent = nullptr);
  ~TrackNotificationService() override;

signals:
  // Нажали на уведомление — нужно поднять окно плеера.
  void activated();

private:
  void handleTrackChanged();
  void handleCoverReady(const QString &trackId);
  void handleCoverTimeout();
  void show(const QString &title, const QString &artist, const QImage &cover);

  PlaybackController *m_playback = nullptr;
  AppSettingsController *m_settings = nullptr;
  CoverCache *m_covers = nullptr;
  NotificationBackend *m_backend = nullptr;
  QTimer *m_coverTimer = nullptr;

  QString m_pendingTrackId;
  QString m_pendingTitle;
  QString m_pendingArtist;
  bool m_awaitingCover = false;
  bool m_waitingForCoverBeforeShow = false;
};
