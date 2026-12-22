#pragma once

#include "../MediaControls/SystemMediaControls.h"
#include "../Models/Track.h"

#include <QObject>
#include <QString>
#include <memory>

class CoverCache;
class PlaybackController;
class PlayerService;
class QueueService;
class SystemMediaControls;

// Системные медиа-контролы (Now Playing, MPRIS, медиаклавиши) и обложка
// для них. PlaybackController отвечает только за звук, здесь — вся
// интеграция с ОС и общий кэш обложек.
class MediaControlsController : public QObject {
  Q_OBJECT

public:
  MediaControlsController(PlaybackController *playback, PlayerService *player,
                          QueueService *queue, CoverCache *covers, QObject *parent = nullptr);
  ~MediaControlsController() override;

  SystemMediaControls *controls() const;

private:
  SystemMediaControls::Metadata metadataFor(const Track &track) const;

  PlaybackController *m_playback = nullptr;
  PlayerService *m_player = nullptr;
  QueueService *m_queue = nullptr;
  CoverCache *m_covers = nullptr;
  std::unique_ptr<SystemMediaControls> m_controls;
};
