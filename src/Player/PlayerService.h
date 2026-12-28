#pragma once

#include <QAudioOutput>
#include <QIODevice>
#include <QMediaDevices>
#include <QMediaPlayer>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUrl>
#include <QVariantAnimation>

// Воспроизведение трека.
//
// Держит два голоса (плеер + выход): один играет, второй нужен, чтобы
// перейти в следующий трек перекрёстным затуханием, не обрывая текущий.
// Сигналы и позиция относятся только к активному голосу; затухающий
// молчит для внешнего мира, его глушат и останавливают в конце перехода.
class PlayerService : public QObject {
  Q_OBJECT

public:
  explicit PlayerService(QObject *parent = nullptr);
  ~PlayerService() override;

  bool isPlaying() const;
  QString currentUrl() const;
  qint64 position() const;
  qint64 duration() const;
  float volume() const;
  float quietVolume() const;
  bool isMuted() const;
  bool isQuiet() const;

  // Описание активного устройства вывода: уходит в отчёт о прослушивании.
  QString audioOutputName() const;

  // Явный выбор устройства вывода; пустой id — системное устройство по
  // умолчанию. Предпочтение помнится, даже если устройства сейчас нет:
  // когда оно появится, выход перейдёт на него.
  void setPreferredAudioOutput(const QByteArray &id);

  // Длительность перекрёстного затухания: 0 — переход встык, как раньше.
  int crossfadeMs() const;
  void setCrossfadeMs(int milliseconds);

  bool isCrossfading() const;

  // Бесшовный переход: следующий трек готовится на свободном голосе
  // заранее, а в конце текущего стартует без паузы на загрузку.
  bool gaplessEnabled() const;
  void setGaplessEnabled(bool enabled);

  bool prepareNextUrl(const QString &url);
  bool prepareNextDevice(QIODevice *device);
  bool hasPreparedNext() const;
  bool playPreparedNext();
  void clearPreparedNext();

public slots:
  void play();
  void playUrl(const QString &url);
  void playDevice(QIODevice *device);

  // Плавный переход в другой источник: уходящий голос гаснет, приходящий
  // набирает громкость за crossfadeMs. Активным приходящий становится
  // сразу, поэтому интерфейс показывает уже следующий трек.
  void playUrlFading(const QString &url);
  void playDeviceFading(QIODevice *device);

  void setTrackDuration(qint64 durationMs);
  void pause();
  void resume();
  void stop();
  void togglePlayback();
  void seek(qint64 position);
  void setVolume(float volume);
  void setMuted(bool muted);
  void toggleMute();
  void setQuiet(bool quiet);
  void toggleQuiet();

signals:
  void playingChanged();
  void playbackStarted();
  void playbackPaused();
  void playbackStopped();
  void playbackFinished();
  void currentUrlChanged();
  void positionChanged(qint64 position);
  void durationChanged(qint64 duration);
  void errorOccurred(const QString &message);
  void volumeChanged();
  void mutedChanged();
  void quietChanged();

  // Переход закончился: уходящий голос остановлен.
  void crossfadeFinished();

  // Устройства вывода пересмотрены: после успокоения событий или смены
  // предпочтения. К этому моменту кэш списка устройств уже обновлён.
  void audioOutputsChanged();

private:
  void saveVolume();
  void applyVolume();
  void fadeToVolume(float target);
  float activeVolume() const;
  void applyAudioOutput();
  void applyPendingAudioOutput();
  bool prepareNextSource(const QString &url, QIODevice *device);
  void discardPrepared();
  void startFade();
  void finishFade();
  void cancelFade();
  void stopVoice(bool second, bool clearSource);
  void playOnActiveVoice(const QString &url, QIODevice *device);

  // Голос, который сейчас играет, и голос, который молчит и ждёт перехода.
  QMediaPlayer &activePlayer();
  QAudioOutput &activeOutput();
  QMediaPlayer &idlePlayer();
  QAudioOutput &idleOutput();

  // Создан до голосов: устройства нужны, пока живы выходы.
  QMediaDevices m_mediaDevices;

  QMediaPlayer m_player;
  QAudioOutput m_audioOutput;
  QMediaPlayer m_secondPlayer;
  QAudioOutput m_secondOutput;

  QTimer m_fadeTimer;
  QTimer m_volumeSaveTimer;
  QTimer m_audioOutputTimer;

  // Какой голос считается активным и идёт ли сейчас переход.
  bool m_secondVoiceActive = false;
  bool m_fading = false;
  bool m_fadeFromSecond = false;
  qint64 m_fadeElapsedMs = 0;
  int m_crossfadeMs = 0;
  bool m_gaplessEnabled = true;

  // Подготовленный следующий трек на молчащем голосе.
  bool m_prepared = false;
  bool m_preparedSecond = false;
  QString m_preparedUrl;
  QPointer<QIODevice> m_preparedDevice;

  // Пусто — системное устройство по умолчанию.
  QByteArray m_preferredAudioOutputId;

  float m_volume = 1.0f;
  float m_quietVolume = 0.30f;
  float m_outputVolume = 1.0f;
  bool m_muted = false;
  bool m_quiet = false;
  QVariantAnimation m_volumeFade;

  QString m_currentUrl;
  qint64 m_trackDurationMs = -1;

  // Устройства источников: держим их, пока трек играет.
  QPointer<QIODevice> m_sourceDevice;
  QPointer<QIODevice> m_secondSourceDevice;
};
