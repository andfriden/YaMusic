#pragma once

#include "NotificationBackend.h"

class NotificationBackendWindows : public NotificationBackend {
  Q_OBJECT

public:
  explicit NotificationBackendWindows(QObject *parent = nullptr);
  ~NotificationBackendWindows() override;

  bool updatesCoverInPlace() const override { return false; }

  void showTrack(const QString &title, const QString &artist, const QImage &cover) override;
  void updateTrackCover(const QString &title, const QString &artist,
                        const QImage &cover) override;

private:
  void showBalloon(const QString &title, const QString &artist, const QImage &cover);

  void *m_balloonIcon = nullptr; // HICON, живёт до следующего balloon
};
