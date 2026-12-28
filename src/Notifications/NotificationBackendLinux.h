#pragma once

#include "NotificationBackend.h"

#include <QElapsedTimer>
#include <QSet>
#include <optional>

// Linux: org.freedesktop.Notifications через D-Bus (сессионная шина).
// Одно уведомление на смену трека с обложкой; повторный вызов заменяет
// показанное на месте вместо стопки уведомлений при быстром перелистывании.
class NotificationBackendLinux : public NotificationBackend {
  Q_OBJECT

public:
  explicit NotificationBackendLinux(QObject *parent = nullptr);

  void showTrack(const QString &title, const QString &artist, const QImage &cover) override;
  void updateTrackCover(const QString &title, const QString &artist,
                        const QImage &cover) override;

private slots:
  void onNotificationClosed(uint id, uint reason);
  void onActionInvoked(uint id, const QString &actionKey);

private:
  struct Request {
    QString title;
    QString body;
    QImage cover;
    int timeoutMs = 5000;
  };

  void send(const Request &request);

  uint m_id = 0;
  QElapsedTimer m_sentAt;
  bool m_pending = false;
  std::optional<Request> m_queued;
  QSet<uint> m_ownIds;
};
