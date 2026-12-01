#pragma once

#include "../Models/Track.h"
#include "ImportedPlaylist.h"

#include <QHash>
#include <QList>
#include <QObject>
#include <QString>

class SearchService;

struct TrackMatch {
  ImportedTrack imported;
  Track track;
  int score = 0;

  bool found() const { return !track.id.isEmpty(); }
  bool confident() const { return track.id.isEmpty() ? false : score >= 70; }
};

// Ищет каждый трек внешнего плейлиста в Яндекс Музыке.
//
// Поиск идёт последовательно: YandexClient::search() отменяет предыдущий
// запрос, поэтому параллельные вызовы вернули бы только последний ответ.
// Одинаковые запросы кэшируются, чтобы не искать один и тот же трек дважды.
class TrackMatcher : public QObject {
  Q_OBJECT

public:
  explicit TrackMatcher(SearchService *searchService, QObject *parent = nullptr);

  void start(const QList<ImportedTrack> &tracks);
  void cancel();

  bool isRunning() const { return m_running; }

signals:
  void progress(int done, int total, int found);
  void finished(const QList<TrackMatch> &matches);
  void failed(const QString &message);

private:
  void requestNext();
  void handleResults(const QList<Track> &tracks);
  void recordCurrent(const Track &track, int score);

  static QString queryFor(const ImportedTrack &track);

  SearchService *m_searchService = nullptr;

  QList<ImportedTrack> m_pending;
  QList<TrackMatch> m_results;
  QHash<QString, QList<Track>> m_cache;

  int m_index = 0;
  int m_errorStreak = 0;
  bool m_running = false;
  bool m_waiting = false;
  QString m_currentQuery;
};
