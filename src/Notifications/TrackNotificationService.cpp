#include "TrackNotificationService.h"

#include "../Core/AppSettingsController.h"
#include "../Playback/CoverCache.h"
#include "../Playback/PlaybackController.h"
#include "NotificationBackend.h"

#include <QStringList>
#include <QTimer>

namespace {

// Сколько Windows ждёт обложку перед показом всплывающей подсказки:
// обновить её на месте нельзя, поэтому лучше показать сразу с обложкой,
// если та успела скачаться.
constexpr int kCoverWaitMs = 700;

QString trackArtistLine(const Track &track) {
  QStringList names;
  names.reserve(track.artists.size());

  for (const Artist &artist : track.artists) {
    const QString name = artist.name.trimmed();
    if (!name.isEmpty()) names.append(name);
  }

  return names.join(QStringLiteral(", "));
}

} // namespace

TrackNotificationService::TrackNotificationService(PlaybackController *playback,
                                                   AppSettingsController *settings,
                                                   QObject *parent)
    : QObject(parent),
      m_playback(playback),
      m_settings(settings),
      m_backend(NotificationBackend::create(this)) {
  Q_ASSERT(m_playback != nullptr);
  Q_ASSERT(m_settings != nullptr);

  if (m_backend == nullptr) return;

  m_covers = m_playback->coverCache();

  m_coverTimer = new QTimer(this);
  m_coverTimer->setSingleShot(true);
  m_coverTimer->setInterval(kCoverWaitMs);

  connect(m_coverTimer, &QTimer::timeout, this, &TrackNotificationService::handleCoverTimeout);

  connect(m_backend, &NotificationBackend::activated, this,
          &TrackNotificationService::activated);

  connect(m_playback, &PlaybackController::currentTrackChanged, this,
          &TrackNotificationService::handleTrackChanged);

  if (m_covers != nullptr) {
    connect(m_covers, &CoverCache::coverReady, this,
            &TrackNotificationService::handleCoverReady);
  }

  connect(m_settings, &AppSettingsController::trackNotificationsChanged, this, [this]() {
    if (!m_settings->trackNotifications()) {
      m_coverTimer->stop();
      m_awaitingCover = false;
      m_waitingForCoverBeforeShow = false;
    }
  });
}

TrackNotificationService::~TrackNotificationService() = default;

void TrackNotificationService::handleTrackChanged() {
  if (m_backend == nullptr || !m_settings->trackNotifications()) return;

  const Track track = m_playback->currentTrack();
  if (track.id.isEmpty()) return;

  const QString artist = trackArtistLine(track);
  QString title = track.title.trimmed();
  if (title.isEmpty()) title = artist;
  if (title.isEmpty()) return;

  m_pendingTrackId = track.id;
  m_pendingTitle = title;
  m_pendingArtist = title == artist ? QString() : artist;
  m_awaitingCover = false;
  m_waitingForCoverBeforeShow = false;
  m_coverTimer->stop();

  if (m_covers != nullptr) m_covers->ensure(track);

  const QImage cover = m_covers != nullptr ? m_covers->image(track.id) : QImage();
  if (!cover.isNull()) {
    show(m_pendingTitle, m_pendingArtist, cover);
    return;
  }

  if (!track.coverUri.isEmpty() && !m_backend->updatesCoverInPlace()) {
    m_waitingForCoverBeforeShow = true;
    m_coverTimer->start();
    return;
  }

  // Показываем сразу: обложка досылается обновлением, если ещё успеет.
  m_awaitingCover = !track.coverUri.isEmpty();
  show(m_pendingTitle, m_pendingArtist, QImage());
}

void TrackNotificationService::handleCoverReady(const QString &trackId) {
  if (m_backend == nullptr || !m_settings->trackNotifications()) return;
  if (trackId != m_pendingTrackId) return;

  const QImage cover = m_covers != nullptr ? m_covers->image(trackId) : QImage();
  if (cover.isNull()) return;

  if (m_waitingForCoverBeforeShow) {
    m_coverTimer->stop();
    m_waitingForCoverBeforeShow = false;
    show(m_pendingTitle, m_pendingArtist, cover);
    return;
  }

  if (m_awaitingCover) {
    m_awaitingCover = false;
    m_backend->updateTrackCover(m_pendingTitle, m_pendingArtist, cover);
  }
}

void TrackNotificationService::handleCoverTimeout() {
  if (m_backend == nullptr || !m_settings->trackNotifications()) return;
  if (!m_waitingForCoverBeforeShow) return;

  m_waitingForCoverBeforeShow = false;

  const QImage cover = m_covers != nullptr ? m_covers->image(m_pendingTrackId) : QImage();
  show(m_pendingTitle, m_pendingArtist, cover);
}

void TrackNotificationService::show(const QString &title, const QString &artist,
                                    const QImage &cover) {
  if (m_backend == nullptr || !m_settings->trackNotifications()) return;

  m_backend->showTrack(title, artist, cover);
}
