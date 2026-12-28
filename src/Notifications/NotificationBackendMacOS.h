#pragma once

#include "NotificationBackend.h"

class NotificationBackendMacOS : public NotificationBackend {
  Q_OBJECT

public:
  explicit NotificationBackendMacOS(QObject *parent = nullptr);
  ~NotificationBackendMacOS() override;

  void showTrack(const QString &title, const QString &artist, const QImage &cover) override;
  void updateTrackCover(const QString &title, const QString &artist,
                        const QImage &cover) override;

private:
  void send(const QString &title, const QString &artist, const QImage &cover);

  class Impl;
  Impl *d = nullptr;
};
