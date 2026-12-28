#include "MediaControlsController.h"

#include "../MediaControls/MediaControlsFactory.h"
#include "../MediaControls/SystemMediaControls.h"
#include "../Player/PlayerService.h"
#include "../Queue/QueueService.h"
#include "CoverCache.h"
#include "PlaybackController.h"

#include <QFile>
#include <QUrl>

namespace {

QString mprisLoopStatus(QueueService::RepeatMode mode) {
  switch (mode) {
  case QueueService::RepeatOff:
    return QStringLiteral("None");
  case QueueService::RepeatOne:
    return QStringLiteral("Track");
  case QueueService::RepeatAll:
    return QStringLiteral("Playlist");
  }

  return QStringLiteral("None");
}

} // namespace

MediaControlsController::MediaControlsController(PlaybackController *playback,
                                                 PlayerService *player,
                                                 QueueService *queue, CoverCache *covers,
                                                 QObject *parent)
    : QObject(parent),
      m_playback(playback),
      m_player(player),
      m_queue(queue),
      m_covers(covers),
      m_controls(MediaControlsFactory::create(this)) {
  if (m_controls == nullptr) return;

  connect(m_controls.get(), &SystemMediaControls::playRequested, this,
          [this]() { m_playback->resume(); });

  connect(m_controls.get(), &SystemMediaControls::pauseRequested, this,
          [this]() { m_playback->pause(); });

  connect(m_controls.get(), &SystemMediaControls::togglePlayPauseRequested, this,
          [this]() {
            if (m_playback->state() == PlaybackController::Playing) {
              m_playback->pause();
            } else {
              m_playback->resume();
            }
          });

  // Системная кнопка «далее» должна идти через AppController::next(),
  // чтобы сработали фидбек станции, добор партии и пропуск «Моей волны».
  connect(m_controls.get(), &SystemMediaControls::nextRequested, m_playback,
          &PlaybackController::nextRequested);

  connect(m_controls.get(), &SystemMediaControls::previousRequested, this,
          [this]() { m_playback->previous(); });

  connect(m_controls.get(), &SystemMediaControls::seekRequested, this,
          [this](qint64 positionMs) { m_playback->seek(positionMs); });

  connect(m_playback, &PlaybackController::currentTrackChanged, this, [this]() {
    if (!m_controls->isEnabled()) m_controls->setEnabled(true);

    const Track track = m_playback->currentTrack();
    const auto metadata = metadataFor(track);

    m_controls->setMetadata(metadata);
    m_controls->setDuration(metadata.durationMs);

    if (m_covers != nullptr) m_covers->ensure(track);
  });

  if (m_covers != nullptr) {
    // Обложка докачалась: обновляем метаданные, если трек всё ещё играет.
    connect(m_covers, &CoverCache::coverReady, this, [this](const QString &trackId) {
      if (m_controls == nullptr) return;

      const Track track = m_playback->currentTrack();
      if (track.id != trackId) return;

      m_controls->setMetadata(metadataFor(track));
    });
  }

  connect(m_playback, &PlaybackController::stateChanged, this, [this]() {
    switch (m_playback->state()) {
    case PlaybackController::Playing:
      m_controls->setPlaybackStatus(SystemMediaControls::PlaybackStatus::Playing);
      break;
    case PlaybackController::Paused:
      m_controls->setPlaybackStatus(SystemMediaControls::PlaybackStatus::Paused);
      break;
    default:
      m_controls->setPlaybackStatus(SystemMediaControls::PlaybackStatus::Stopped);
      break;
    }
  });

  connect(m_playback, &PlaybackController::repeatModeChanged, this, [this]() {
    m_controls->setLoopStatus(mprisLoopStatus(m_queue->repeatMode()));
  });

  connect(m_playback, &PlaybackController::shuffleChanged, this, [this]() {
    m_controls->setShuffle(m_queue->shuffleEnabled());
  });

  m_controls->setEnabled(true);
}

MediaControlsController::~MediaControlsController() = default;

SystemMediaControls *MediaControlsController::controls() const {
  return m_controls.get();
}

SystemMediaControls::Metadata MediaControlsController::metadataFor(const Track &track) const {
  SystemMediaControls::Metadata metadata;

  metadata.title = track.title;
  metadata.artist =
      track.artists.isEmpty() ? QString() : track.artists.first().name;
  metadata.album =
      track.albums.isEmpty() ? QString() : track.albums.first().title;
  metadata.durationMs = track.durationMs;
  metadata.trackId = track.id;

  const QString cached = m_covers != nullptr ? m_covers->pathFor(track.id) : QString();

  if (!cached.isEmpty() && QFile::exists(cached)) {
    metadata.coverUrl = QUrl::fromLocalFile(cached).toString();
  } else {
    metadata.coverUrl = CoverCache::normalizedUri(track.coverUri);
  }

  return metadata;
}
