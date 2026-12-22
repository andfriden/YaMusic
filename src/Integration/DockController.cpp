#include "DockController.h"

#include "../Core/AppSettingsController.h"
#include "../Playback/CoverCache.h"
#include "../Playback/PlaybackController.h"
#include "../Queue/QueueService.h"

#include <QBrush>
#include <QPainter>
#include <QPainterPath>
#include <QStringList>
#include <QSvgRenderer>
#include <QTransform>

#if defined(Q_OS_MACOS)
#include "DockControllerMacOS.h"
#endif

namespace {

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

DockController::DockController(PlaybackController *playback, AppSettingsController *settings,
                               QObject *parent)
    : QObject(parent),
      m_playback(playback),
      m_settings(settings),
      m_covers(playback != nullptr ? playback->coverCache() : nullptr) {
  Q_ASSERT(m_playback != nullptr);
  Q_ASSERT(m_settings != nullptr);
}

DockController::~DockController() = default;

DockController *DockController::create(PlaybackController *playback,
                                       AppSettingsController *settings, QObject *parent) {
#if defined(Q_OS_MACOS)
  return new DockControllerMacOS(playback, settings, parent);
#else
  (void)playback;
  (void)settings;
  (void)parent;
  return nullptr;
#endif
}

void DockController::initialize() {
  connect(m_playback, &PlaybackController::currentTrackChanged, this, [this]() {
    refreshMenu();
    refreshCover();
  });

  connect(m_playback, &PlaybackController::stateChanged, this,
          [this]() { refreshMenu(); });

  if (QueueService *queue = m_playback->queueService()) {
    connect(queue, &QueueService::queueChanged, this, [this]() { refreshMenu(); });
  }

  connect(m_settings, &AppSettingsController::dockShowsCoverChanged, this,
          [this]() { refreshCover(); });

  if (m_covers != nullptr) {
    connect(m_covers, &CoverCache::coverReady, this, &DockController::handleCoverReady);
  }

  platformWatchReopen();

  refreshMenu();
  refreshCover();
}

void DockController::playPause() {
  if (m_playback->state() == PlaybackController::Playing) {
    m_playback->pause();
  } else {
    m_playback->resume();
  }
}

void DockController::next() {
  m_playback->next();
}

void DockController::previous() {
  m_playback->previous();
}

void DockController::requestRaise() {
  emit raiseWindowRequested();
}

void DockController::refreshMenu() {
  const Track track = m_playback->currentTrack();

  MenuState state;
  state.hasTrack = !track.id.isEmpty();
  state.title = track.title;

  const QString artist = trackArtistLine(track);
  const QString album = track.albums.isEmpty() ? QString() : track.albums.first().title;
  if (!artist.isEmpty() && !album.isEmpty()) {
    state.details = artist + QStringLiteral(" — ") + album;
  } else {
    state.details = artist.isEmpty() ? album : artist;
  }

  state.playing = m_playback->state() == PlaybackController::Playing;
  state.canSkip = m_playback->queueService() != nullptr && m_playback->queueService()->count() > 0;
  state.playPauseLabel = state.playing ? tr("Пауза") : tr("Воспроизвести");
  state.nextLabel = tr("Следующий трек");
  state.previousLabel = tr("Предыдущий трек");

  platformUpdateMenu(state);
}

void DockController::refreshCover() {
  if (!m_settings->dockShowsCover()) {
    platformSetCover(QImage());
    return;
  }

  const Track track = m_playback->currentTrack();
  if (track.id.isEmpty()) {
    platformSetCover(QImage());
    return;
  }

  const QImage cover = m_covers != nullptr ? m_covers->image(track.id) : QImage();
  if (cover.isNull()) {
    // Пока новая обложка скачивается, остаётся предыдущая (или значок
    // приложения), а не мигает логотип.
    if (m_covers != nullptr && !track.coverUri.isEmpty()) m_covers->ensure(track);
    return;
  }

  platformSetCover(composeCoverIcon(cover));
}

void DockController::handleCoverReady(const QString &trackId) {
  if (!m_settings->dockShowsCover()) return;

  const Track track = m_playback->currentTrack();
  if (track.id != trackId) return;

  const QImage cover = m_covers != nullptr ? m_covers->image(trackId) : QImage();
  if (cover.isNull()) return;

  platformSetCover(composeCoverIcon(cover));
}

QImage DockController::composeCoverIcon(const QImage &cover) const {
  constexpr int canvas = 1024;
  constexpr int margin = 100;

  QImage image(canvas, canvas, QImage::Format_ARGB32_Premultiplied);
  image.fill(Qt::transparent);

  QPainter painter(&image);
  painter.setRenderHint(QPainter::Antialiasing);
  painter.setRenderHint(QPainter::SmoothPixmapTransform);

  // Скруглённый квадрат, как у соседних иконок Dock (угол Apple ~22%).
  const int side = canvas - 2 * margin;
  const QRectF tile(margin, margin, side, side);
  QPainterPath shape;
  shape.addRoundedRect(tile, side * 0.2237, side * 0.2237);

  QBrush brush(cover.scaled(side, side, Qt::IgnoreAspectRatio, Qt::SmoothTransformation));
  brush.setTransform(QTransform::fromTranslate(margin, margin));
  painter.setPen(Qt::NoPen);
  painter.setBrush(brush);
  painter.drawPath(shape);

  // Логотип в правом нижнем углу поверх края — как бейдж на иконке:
  // чья это обложка.
  const int badge = side * 3 / 8;
  const int offset = canvas - margin - badge + margin / 2;
  QSvgRenderer renderer(QStringLiteral(":/qt/qml/YaMusic/assets/tray-icon-color.svg"));
  if (renderer.isValid()) {
    renderer.render(&painter, QRectF(offset, offset, badge, badge));
  }

  painter.end();
  return image;
}
