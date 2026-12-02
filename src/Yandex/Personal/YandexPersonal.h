#pragma once

#include "../../Models/Track.h"
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>

class YandexAuth;
class YandexClient;
class WaveSettingsController;

class YandexPersonal : public QObject {
  Q_OBJECT

public:
  explicit YandexPersonal(YandexAuth *auth, QObject *parent = nullptr);
  void loadMyWave();
  void loadMoreMyWave(const QString &queueTrackId);
  void sendMyWaveFeedback(const QString &event, const QString &trackId, const QString &batchId,
                          qint64 totalPlayedSeconds = 0);

  // Включённые серверные эксперименты аккаунта.
  void loadExperiments();

  // «Нравится» у волны (collection/v1/waves/like|unlike) и ссылка на неё
  // (PUT wave/v1/shares → music.yandex.ru/myvibe/<id>).
  void likeWave(bool like);
  void shareWave();

  // Настройки «Моей волны»: перед новой волной отправляются на сервер.
  // Указатель не переходит во владение.
  void setWaveSettings(WaveSettingsController *settings);

signals:
  void myWaveReceived(const QList<Track> &tracks, const QString &batchId);
  void experimentsLoaded(const QStringList &enabled);
  void waveLiked(bool liked);
  void waveShared(const QString &url);
  void feedbackSent(const QString &event);
  void feedbackError(const QString &message);
  void errorOccurred(const QString &message);

private:
  void loadMyWaveInternal(const QString &queueTrackId);
  void requestMyWaveTracks(const QString &queueTrackId, bool allowRestart = true);
  void applyWaveSettings();
  // Один раз за запуск: варианты настроек и выбор из другого клиента.
  void fetchWaveSettings(const QString &queueTrackId);
  // Событие сессионного ротора: type, trackId, batchId, прослушанное время.
  QJsonObject sessionEvent(const QString &type, const QString &trackId,
                           const QString &batchId, qint64 totalPlayedSeconds) const;
  void postSessionFeedback(const QJsonObject &body);
  void saveWaveSession();
  QStringList waveSeeds() const;
  Track parseTrack(const QJsonObject &object) const;

  YandexAuth *m_auth = nullptr;
  YandexClient *m_yandexClient = nullptr;
  WaveSettingsController *m_waveSettings = nullptr;
  bool m_loading = false;
  bool m_waveSettingsLoaded = false;
  QString m_waveSessionId;
  bool m_clonePending = false;
  QJsonArray m_deferredFeedbacks;
};