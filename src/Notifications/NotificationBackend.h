#pragma once

#include <QImage>
#include <QObject>
#include <QString>

// Платформенный показ системного уведомления о смене трека.
// В отличие от Now Playing / MPRIS / SMTC это отдельное всплывающее
// уведомление с названием, исполнителем и обложкой.
class NotificationBackend : public QObject {
  Q_OBJECT

public:
  explicit NotificationBackend(QObject *parent = nullptr);
  ~NotificationBackend() override;

  // true — обложку можно дослать обновлением уже показанного уведомления.
  // false — Windows: всплывающую подсказку трея нельзя обновить на месте,
  // её отправляют один раз.
  virtual bool updatesCoverInPlace() const { return true; }

  virtual void showTrack(const QString &title, const QString &artist, const QImage &cover) = 0;
  virtual void updateTrackCover(const QString &title, const QString &artist,
                                const QImage &cover) = 0;

  // Создаёт платформенный бэкенд; nullptr, если платформа не поддерживается.
  static NotificationBackend *create(QObject *parent = nullptr);

signals:
  void activated();
};
