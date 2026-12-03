#pragma once

#include "../Models/Track.h"

#include <QObject>
#include <QString>
#include <memory>

class PlaybackController;
class PlayerService;
class QueueService;
class QNetworkAccessManager;
class SystemMediaControls;

// Системные медиа-контролы (Now Playing, MPRIS, медиаклавиши) и обложка
// для них. PlaybackController отвечает только за звук, здесь — вся
// интеграция с ОС и кэш обложек.
class MediaControlsController : public QObject {
  Q_OBJECT

public:
  MediaControlsController(PlaybackController *playback, PlayerService *player,
                          QueueService *queue, QObject *parent = nullptr);
  ~MediaControlsController() override;

  SystemMediaControls *controls() const;

private:
  void fetchCover(const Track &track);

  PlaybackController *m_playback = nullptr;
  PlayerService *m_player = nullptr;
  QueueService *m_queue = nullptr;
  std::unique_ptr<SystemMediaControls> m_controls;
  QNetworkAccessManager *m_coverNetwork = nullptr;
};
