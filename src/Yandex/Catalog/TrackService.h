#pragma once

#include "../../Models/Track.h"
#include "../PlayReport.h"
#include "../YandexServiceBase.h"
#include <QList>
#include <QPair>
#include <QString>

class YandexClient;

class TrackService : public YandexServiceBase {
  Q_OBJECT

public:
  explicit TrackService(YandexAuth *auth, QObject *parent = nullptr);

  void loadSimilarTracks(const QString &trackId);

  // Участники записи (/tracks/{id}/credits) и описание выпуска
  // (/tracks/{id}/full-info) для окна «О треке».
  void loadTrackAbout(const QString &trackId, const QString &albumId = {});

  // Отправляет факт прослушивания трека на сервер (POST /plays), чтобы трек
  // попал в «Недавно прослушаны» и рекомендации. Контекст источника
  // (альбом, плейлист, волна) заполняет PlaybackController.
  void reportPlayback(const PlayReport &report);

signals:
  void similarTracksReceived(const QList<Track> &tracks);

  void trackAboutReceived(const QString &trackId,
                          const QList<QPair<QString, QString>> &credits,
                          const QString &description,
                          const QString &albumTitle);

  void errorOccurred(const QString &message);

  // true — сервер принял факт прослушивания.
  void playbackReported(bool ok);

private:
};