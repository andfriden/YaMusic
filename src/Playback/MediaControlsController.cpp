#include "MediaControlsController.h"

#include "../MediaControls/MediaControlsFactory.h"
#include "../Player/PlayerService.h"
#include "../Queue/QueueService.h"
#include "PlaybackController.h"

#include <QDir>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>

namespace {

QString coverCacheDir() {
  return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
         QStringLiteral("/covers");
}

QString coverFilePath(const QString &trackId) {
  return coverCacheDir() + QStringLiteral("/") + trackId + QStringLiteral(".jpg");
}

QString normalizeCoverUri(const QString &uri) {
  if (uri.isEmpty()) return {};

  QString result = uri;

  result.replace(QStringLiteral("%%"), QStringLiteral("1000x1000"));

  if (!result.contains(QStringLiteral("://"))) {
    result.prepend(QStringLiteral("https://"));
  }

  return result;
}

SystemMediaControls::Metadata makeMediaMetadata(const Track &track) {
  SystemMediaControls::Metadata metadata;

  metadata.title = track.title;
  metadata.artist =
      track.artists.isEmpty() ? QString() : track.artists.first().name;
  metadata.album =
      track.albums.isEmpty() ? QString() : track.albums.first().title;
  metadata.durationMs = track.durationMs;
  metadata.trackId = track.id;

  const QString cached = coverFilePath(track.id);

  if (QFile::exists(cached)) {
    metadata.coverUrl = QUrl::fromLocalFile(cached).toString();
  } else {
    metadata.coverUrl = normalizeCoverUri(track.coverUri);
  }

  return metadata;
}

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
                                                 QueueService *queue, QObject *parent)
    : QObject(parent),
      m_playback(playback),
      m_player(player),
      m_queue(queue),
      m_controls(MediaControlsFactory::create(this)),
      m_coverNetwork(new QNetworkAccessManager(this)) {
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
    const auto metadata = makeMediaMetadata(track);

    m_controls->setMetadata(metadata);
    m_controls->setDuration(metadata.durationMs);

    fetchCover(track);
  });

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

void MediaControlsController::fetchCover(const Track &track) {
  if (m_controls == nullptr || track.id.isEmpty() || track.coverUri.isEmpty()) {
    return;
  }

  if (QFile::exists(coverFilePath(track.id))) return;

  QNetworkRequest request{QUrl(normalizeCoverUri(track.coverUri))};

  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("YaMusic/1.0 (Qt)"));
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);

  QNetworkReply *reply = m_coverNetwork->get(request);

  connect(reply, &QNetworkReply::finished, this, [this, reply, track]() {
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) return;

    const QByteArray data = reply->readAll();
    if (data.isEmpty()) return;

    QDir dir;

    if (!dir.mkpath(coverCacheDir())) return;

    QFile file(coverFilePath(track.id));
    if (!file.open(QIODevice::WriteOnly)) return;

    file.write(data);
    file.close();

    m_controls->setMetadata(makeMediaMetadata(track));
  });
}
