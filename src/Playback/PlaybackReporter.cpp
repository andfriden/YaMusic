#include "PlaybackReporter.h"

#include <QDateTime>
#include <QRandomGenerator>

namespace {

// Случайный сдвиг позиции в начале трека в историю не пишем: отчёт
// о пропуске имеет смысл, только если трек успели послушать.
constexpr double kSkipReportMinSeconds = 10.0;

} // namespace

void PlaybackReporter::setUidProvider(const std::function<QString()> &provider) {
  m_uidProvider = provider;
}

void PlaybackReporter::begin() {
  const QDateTime now = QDateTime::currentDateTimeUtc();

  m_startTimestamp = now.toString(QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'"));
  m_addTime = QStringLiteral("%1-%2")
                  .arg(QRandomGenerator::global()->generate64() % 10000000000000000ULL,
                       16, 10, QLatin1Char('0'))
                  .arg(now.toSecsSinceEpoch());
  m_repeated = false;
  m_submitted = false;
}

void PlaybackReporter::reset() {
  m_submitted = false;
}

std::optional<PlayReport> PlaybackReporter::build(
    const Track &track, const QString &reason, const QString &sourceType,
    const QString &sourceId, qint64 positionMs, qint64 durationMs,
    const QString &audioOutputName) {
  if (m_submitted || track.id.isEmpty()) return std::nullopt;
  // Локальные треки не отправляются в API Яндекса.
  if (track.isLocal()) return std::nullopt;
  if (!m_uidProvider) return std::nullopt;

  const QString uid = m_uidProvider();
  if (uid.isEmpty()) return std::nullopt;

  if (durationMs <= 0) return std::nullopt;

  const bool finished = reason == QLatin1String("finish");
  const double lengthSeconds = durationMs / 1000.0;
  const double playedSeconds =
      finished ? lengthSeconds : qMin(positionMs / 1000.0, lengthSeconds);
  const double endSeconds = finished ? lengthSeconds : playedSeconds;

  if (!finished && playedSeconds < kSkipReportMinSeconds) return std::nullopt;

  m_submitted = true;

  PlayReport report;
  report.trackId = track.id;
  report.uid = uid;
  report.changeReason = reason;
  report.trackLengthSeconds = lengthSeconds;
  report.totalPlayedSeconds = playedSeconds;
  report.endPositionSeconds = endSeconds;
  report.startTimestamp = m_startTimestamp;
  report.addTracksToPlayerTime = m_addTime;
  report.repeated = m_repeated;
  report.audioOutputName = audioOutputName;
  report.audioOutputType = QStringLiteral("Speaker");

  if (!track.albums.isEmpty()) report.albumId = track.albums.first().id;

  // Контекст источника — как у официального клиента. От него зависит,
  // куда сервер запишет прослушивание и что учтёт в рекомендациях.
  if (sourceType == QLatin1String("myWave")) {
    report.context = QStringLiteral("radio");
    report.from = QStringLiteral("desktop-wave_landing_screen-my_wave-radio-default");
    report.contextItem = QStringLiteral("user:onyourwave");
    report.seek = true;
  } else if (sourceType == QLatin1String("station") ||
             sourceType == QLatin1String("artistRadio")) {
    report.context = QStringLiteral("radio");
    report.contextItem = sourceId;
    report.seek = true;
    if (sourceId.isEmpty()) {
      report.from = QStringLiteral("desktop-radio-unknown-default");
    } else {
      QString slug = sourceId;
      slug.replace(QLatin1Char(':'), QLatin1Char('-'));
      report.from = QStringLiteral("desktop-radio-%1-default").arg(slug);
    }
  } else if (sourceType == QLatin1String("album")) {
    report.context = QStringLiteral("album");
    report.from = QStringLiteral("desktop-album-album-default");
    report.contextItem = sourceId;
  } else if (sourceType == QLatin1String("artist")) {
    report.context = QStringLiteral("artist");
    report.from = QStringLiteral("desktop-artist-artist-default");
    report.contextItem = sourceId;
  } else if (sourceType == QLatin1String("playlist")) {
    report.context = QStringLiteral("playlist");
    report.from = QStringLiteral("desktop-playlist-playlist-default");
    report.contextItem = sourceId;
    report.playlistId = sourceId;
  } else if (sourceType == QLatin1String("likes")) {
    report.context = QStringLiteral("playlist");
    report.from = QStringLiteral("desktop-playlist-playlist-default");
    report.contextItem = uid + QStringLiteral(":3");
    report.playlistId = report.contextItem;
  } else if (sourceType == QLatin1String("search")) {
    report.context = QStringLiteral("search");
    report.from = QStringLiteral("desktop-search-search-default");
  } else {
    report.context = QStringLiteral("other");
    report.from = QStringLiteral("desktop-other-other-default");
  }

  return report;
}
