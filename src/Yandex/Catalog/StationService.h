#pragma once

#include "../../Models/Station.h"
#include "../../Models/Track.h"
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

class YandexAuth;
class YandexClient;

class StationService : public QObject {
  Q_OBJECT

public:
  explicit StationService(YandexAuth *auth, QObject *parent = nullptr);

  void loadStations();

  void loadStationTracks(const QString &stationType, const QString &stationId,
                         const QString &queueTrackId = {});

  void loadMoreStationTracks(const QString &stationType, const QString &stationId,
                             const QString &queueTrackId);

  // Сессионный ротор: POST /rotor/session/new и /rotor/session/<id>/tracks.
  void startStationSession(const QString &stationType, const QString &stationTag);

  // «Волна по треку»: та же сессия ротора, но с сидом track:<trackId>
  // и без настроек персональной волны (settings2).
  void startTrackWaveSession(const QString &trackId);

  // queueTokens — накопленная очередь вида "<trackId>:<albumId>" всех сыгранных
  // треков. Ротор не возвращает их повторно, если передать очередь целиком.
  void loadMoreStationSession(const QStringList &queueTokens);

  // Закрытие станции: активная сессия больше не нужна, а её незавершённые
  // ответы должны быть отброшены.
  void cancelSession();

  // Событие ротора для активной сессии: trackStarted / trackFinished / skip /
  // like / unlike (POST /rotor/session/<id>/feedback).
  void sendStationFeedback(const QString &type, const QString &trackId,
                           qint64 totalPlayedSeconds = 0);

  void sendFeedback(const QString &stationType, const QString &stationId, const QString &event,
                    const QString &trackId, const QString &batchId, qint64 totalPlayedSeconds = 0);

signals:
  void stationsReceived(const QList<Station> &stations);
  void stationTracksReceived(const QList<Track> &tracks, const QString &batchId);
  void sessionStarted(const QString &sessionId, const QString &batchId,
                      const QList<Track> &tracks);
  void moreSessionTracksReceived(const QString &batchId, const QList<Track> &tracks);
  void feedbackSent(const QString &event);
  void errorOccurred(const QString &message);

private:
  void startSession(const QString &seed, bool withSettings);

  Track parseTrack(const QJsonObject &object) const;

  static QList<Track> parseSessionSequence(const QJsonArray &sequence,
                                           const StationService *self);

  YandexAuth *m_auth = nullptr;
  YandexClient *m_yandexClient = nullptr;
  bool m_loading = false;
  QString m_sessionId;
  QString m_batchId;
  // Номер последнего запроса сессии: ответы устаревших запросов
  // не должны перезаписывать новую сессию.
  quint64 m_sessionGeneration = 0;
};