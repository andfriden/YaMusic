#include "LyricsController.h"
#include "../Playback/PlaybackController.h"
#include "../Player/PlayerService.h"
#include "../Yandex/Catalog/LyricsService.h"
#include "../Yandex/Catalog/TrackService.h"

#include <QVariantMap>

LyricsController::LyricsController(TrackService *trackService,
                                   LyricsService *lyricsService,
                                   PlaybackController *playbackController,
                                   PlayerService *playerService, QObject *parent)
    : QObject(parent), m_trackService(trackService), m_lyricsService(lyricsService),
      m_playbackController(playbackController), m_playerService(playerService) {
  Q_ASSERT(m_trackService != nullptr);
  Q_ASSERT(m_lyricsService != nullptr);
  Q_ASSERT(m_playbackController != nullptr);
  Q_ASSERT(m_playerService != nullptr);

  connect(m_playbackController, &PlaybackController::currentTrackChanged, this, [this]() {
    m_supplementary = {};
    m_currentLyricLine = -1;
    emit lyricsChanged();
    emit currentLyricLineChanged();
  });

  connect(m_lyricsService, &LyricsService::supplementReceived, this,
          [this](const TrackSupplementary &supplement) {
            m_supplementary = supplement;
            m_currentLyricLine = -1;
            emit lyricsChanged();
            emit currentLyricLineChanged();
          });

  connect(m_playerService, &PlayerService::positionChanged, this,
          [this]() { updateCurrentLyricLine(); });

  connect(m_trackService, &TrackService::trackAboutReceived, this,
          [this](const QString &, const QList<QPair<QString, QString>> &credits,
                 const QString &description, const QString &albumTitle) {
            m_trackDescription = description;
            if (!albumTitle.isEmpty()) {
              if (!m_trackDescription.isEmpty()) m_trackDescription += QStringLiteral("\n\n");
              m_trackDescription += albumTitle;
            }

            m_trackCredits.clear();
            for (const QPair<QString, QString> &pair : credits) {
              QVariantMap item;
              item.insert(QStringLiteral("role"), pair.first);
              item.insert(QStringLiteral("value"), pair.second);
              m_trackCredits.append(item);
            }

            m_trackAboutLoading = false;
            emit trackAboutChanged();
          });
}

void LyricsController::loadTrackAbout(const QString &trackId, const QString &albumId) {
  const QString id = trackId.trimmed();
  if (id.isEmpty()) return;

  m_trackDescription.clear();
  m_trackCredits.clear();
  m_trackAboutLoading = true;
  emit trackAboutChanged();

  m_trackService->loadTrackAbout(id, albumId);
}

QString LyricsController::trackDescription() const {
  return m_trackDescription;
}

QVariantList LyricsController::trackCredits() const {
  return m_trackCredits;
}

bool LyricsController::trackAboutLoading() const {
  return m_trackAboutLoading;
}

void LyricsController::loadLyrics() {
  const Track track = m_playbackController->currentTrack();
  const QString id = track.id;
  if (id.isEmpty()) return;
  m_supplementary = {};
  m_currentLyricLine = -1;
  emit lyricsChanged();
  emit currentLyricLineChanged();

  QString artist;
  if (!track.artists.isEmpty()) {
    artist = track.artists.first().name;
  }
  // Сначала подписанный LRC Яндекса, при неудаче — публичная база LRCLIB.
  m_lyricsService->loadSyncLyrics(id, track.title, artist, track.durationMs);
}

QString LyricsController::lyricsText() const {
  if (m_supplementary.hasTimedLines()) {
    QString result;

    for (const LyricLine &line : m_supplementary.lines)
      result += line.text + "\n";
    return result.trimmed();
  }
  return m_supplementary.fullText;
}

int LyricsController::lyricsLineCount() const {
  return m_supplementary.lines.size();
}

bool LyricsController::lyricsAvailable() const {
  return !m_supplementary.fullText.isEmpty() || !m_supplementary.lines.isEmpty();
}

int LyricsController::currentLyricLine() const {
  return m_currentLyricLine;
}

QString LyricsController::lyricLineText(int index) const {
  if (index < 0 || index >= m_supplementary.lines.size()) return {};
  return m_supplementary.lines.at(index).text;
}

void LyricsController::updateCurrentLyricLine() {
  if (!m_supplementary.hasTimedLines()) {
    if (m_currentLyricLine != -1) {
      m_currentLyricLine = -1;
      emit currentLyricLineChanged();
    }
    return;
  }

  const qint64 pos = m_playerService->position();
  const QList<LyricLine> &lines = m_supplementary.lines;
  int index = 0;

  while (index < lines.size() - 1 && lines.at(index + 1).timestampMs <= pos)
    ++index;

  if (index != m_currentLyricLine) {
    m_currentLyricLine = index;
    emit currentLyricLineChanged();
  }
}