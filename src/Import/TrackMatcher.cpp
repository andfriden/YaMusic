#include "TrackMatcher.h"

#include "../Yandex/Catalog/SearchResult.h"
#include "../Yandex/Catalog/SearchService.h"
#include "TrackSimilarity.h"

#include <QCoreApplication>

namespace {
constexpr int MaxErrorStreak = 3;
}

TrackMatcher::TrackMatcher(SearchService *searchService, QObject *parent)
    : QObject(parent), m_searchService(searchService) {
  Q_ASSERT(m_searchService);

  connect(m_searchService, &SearchService::searchReceived, this,
          [this](const SearchResults &results) {
            if (!m_waiting || results.query != m_currentQuery) return;

            m_waiting = false;
            m_errorStreak = 0;
            handleResults(results.tracks);
          });

  connect(m_searchService, &SearchService::errorOccurred, this, [this](const QString &message) {
    if (!m_running) return;

    // Ошибка на первом же запросе — это отсутствие авторизации или сети,
    // продолжать бессмысленно.
    if (++m_errorStreak >= MaxErrorStreak || m_index == 0) {
      m_running = false;
      m_waiting = false;
      emit failed(message);
      return;
    }

    if (!m_waiting) return;

    m_waiting = false;
    recordCurrent(Track(), 0);
  });
}

QString TrackMatcher::queryFor(const ImportedTrack &track) {
  const QString artist = track.artist.trimmed();
  const QString title = track.title.trimmed();

  const QString query = artist.isEmpty() ? title : artist + QLatin1Char(' ') + title;

  return query.left(120);
}

void TrackMatcher::start(const QList<ImportedTrack> &tracks) {
  if (m_running) cancel();

  m_pending = tracks;
  m_results.clear();
  m_results.reserve(tracks.size());
  m_cache.clear();
  m_index = 0;
  m_errorStreak = 0;
  m_waiting = false;
  m_currentQuery.clear();
  m_running = !tracks.isEmpty();

  if (!m_running) {
    emit finished({});
    return;
  }

  requestNext();
}

void TrackMatcher::cancel() {
  m_running = false;
  m_waiting = false;
  m_pending.clear();
  m_currentQuery.clear();
}

void TrackMatcher::recordCurrent(const Track &track, int score) {
  TrackMatch match;
  match.imported = m_pending.at(m_index);
  match.track = track;
  match.score = score;
  m_results.append(match);

  ++m_index;
  int found = 0;

  for (const TrackMatch &match : m_results) {
    if (match.found()) ++found;
  }

  emit progress(m_index, m_pending.size(), found);

  if (m_index >= m_pending.size()) {
    m_running = false;
    const QList<TrackMatch> results = m_results;
    m_results.clear();
    m_pending.clear();
    emit finished(results);
    return;
  }

  requestNext();
}

void TrackMatcher::requestNext() {
  const QString query = queryFor(m_pending.at(m_index));
  m_currentQuery = query;

  if (m_cache.contains(query)) {
    handleResults(m_cache.value(query));
    return;
  }

  m_waiting = true;
  m_searchService->search(query);
}

void TrackMatcher::handleResults(const QList<Track> &tracks) {
  if (tracks.isEmpty()) {
    m_cache.insert(m_currentQuery, {});
    recordCurrent(Track(), 0);
    return;
  }

  m_cache.insert(m_currentQuery, tracks);

  int bestScore = 0;
  Track best;

  for (const Track &candidate : tracks) {
    const int score = TrackSimilarity::score(m_pending.at(m_index), candidate);

    if (score > bestScore) {
      bestScore = score;
      best = candidate;
    }
  }

  if (bestScore < TrackSimilarity::ConfidentScore) {
    // Слабые совпадения не берём: в плейлист попали бы чужие треки.
    // Кандидат остаётся в отчёте, чтобы пользователь мог искать вручную.
    recordCurrent(Track(), bestScore);
    return;
  }

  recordCurrent(best, bestScore);
}
