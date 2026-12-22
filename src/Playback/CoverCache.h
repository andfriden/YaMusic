#pragma once

#include "../Models/Track.h"

#include <QImage>
#include <QObject>
#include <QSet>
#include <QString>

class QNetworkAccessManager;

// Кэш обложек треков в CacheLocation/covers/<id>.jpg: единственное место,
// где обложка трека скачивается с сервера. Им пользуются системные
// медиа-контролы, уведомления о смене трека и обложка на иконке Dock.
class CoverCache : public QObject {
  Q_OBJECT

public:
  explicit CoverCache(QObject *parent = nullptr);

  // Полный URL обложки по coverUri из API (без схемы и с %%).
  static QString normalizedUri(const QString &coverUri);

  // Путь к файлу обложки на диске; файла может не быть.
  static QString pathFor(const QString &trackId);

  // Обложка из кэша; пустое изображение, если она ещё не скачана.
  QImage image(const QString &trackId) const;

  // Начинает скачивание обложки, если её ещё нет в кэше. Когда файл
  // готов, приходит coverReady(trackId).
  void ensure(const Track &track);

signals:
  void coverReady(const QString &trackId);

private:
  QNetworkAccessManager *m_network = nullptr;
  QSet<QString> m_pending;
};
