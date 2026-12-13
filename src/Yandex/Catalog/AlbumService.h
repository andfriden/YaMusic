#pragma once

#include "../../Models/Track.h"
#include "../MemoryCache.h"
#include "../YandexServiceBase.h"
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>

constexpr qint64 kAlbumCacheTtlMs = 5 * 60 * 1000;

struct AlbumDetails {
  Album album;
  QString description;
  int trackCount = 0;
  QList<Track> tracks;

  // Тип релиза из API: "album", "single", "audiobook", "podcast", ...
  QString type;

  // Кнопка перехода во внешний сервис (у книг — «Читать в Яндекс Книгах»).
  QString actionButtonText;
  QString actionButtonUrl;
};

class AlbumService : public YandexServiceBase {
  Q_OBJECT

public:
  explicit AlbumService(YandexAuth *auth, QObject *parent = nullptr);

  void loadAlbum(const QString &id);

signals:
  void albumReceived(const AlbumDetails &album);
  void errorOccurred(const QString &message);

private:
  MemoryCache<AlbumDetails> m_cache;
  QTimer m_cacheTimer;
};