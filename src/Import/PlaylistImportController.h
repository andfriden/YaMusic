#pragma once

#include "ImportedPlaylist.h"
#include "TrackMatcher.h"

#include <QObject>
#include <QString>
#include <QVariantList>

class PlaylistService;
class PlaylistSource;
class SearchService;

// Импорт плейлиста Spotify, Apple Music или YouTube Music в Яндекс Музыку.
//
// Порядок работы:
//   1. begin(ссылка)      — разбор ссылки и загрузка страницы;
//   2. startImport()      — поиск каждого трека и создание плейлиста.
// Оба шага асинхронные, состояние видно в QML через state/progress*.
// Ненайденные треки не мешают импорту: они попадают в отчёт unmatchedTracks.
class PlaylistImportController : public QObject {
  Q_OBJECT

  Q_PROPERTY(int state READ stateValue NOTIFY stateChanged)
  Q_PROPERTY(bool busy READ isBusy NOTIFY stateChanged)
  Q_PROPERTY(QString sourceName READ sourceName NOTIFY playlistChanged)
  Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
  Q_PROPERTY(int totalTracks READ totalTracks NOTIFY playlistChanged)
  Q_PROPERTY(int progressDone READ progressDone NOTIFY progressChanged)
  Q_PROPERTY(int progressTotal READ progressTotal NOTIFY progressChanged)
  Q_PROPERTY(int matchedTracks READ matchedTracks NOTIFY progressChanged)
  Q_PROPERTY(QString errorText READ errorText NOTIFY errorTextChanged)
  Q_PROPERTY(QString summary READ summary NOTIFY reportChanged)
  Q_PROPERTY(QVariantList matchedTracksList READ matchedTracksList NOTIFY reportChanged)
  Q_PROPERTY(QVariantList unmatchedTracks READ unmatchedTracks NOTIFY reportChanged)

public:
  enum State {
    Idle = 0,
    Fetching,
    Ready,
    Matching,
    Creating,
    Adding,
    Completed,
    Failed,
  };
  Q_ENUM(State)

  PlaylistImportController(PlaylistSource *source, SearchService *searchService,
                           PlaylistService *playlistService, QObject *parent = nullptr);

  void setUserId(const QString &uid);

  int stateValue() const { return static_cast<int>(m_state); }
  bool isBusy() const;
  QString sourceName() const;
  QString title() const;
  void setTitle(const QString &title);
  int totalTracks() const { return m_playlist.tracks.size(); }
  int progressDone() const { return m_progressDone; }
  int progressTotal() const { return m_progressTotal; }
  int matchedTracks() const { return m_matchedTracks; }
  QString errorText() const { return m_errorText; }
  QString summary() const { return m_summary; }
  QVariantList matchedTracksList() const;
  QVariantList unmatchedTracks() const;

  // Возвращает false, если ссылка не распознана (сообщение — в errorText).
  Q_INVOKABLE bool begin(const QString &link);
  Q_INVOKABLE void startImport();
  Q_INVOKABLE void cancel();
  Q_INVOKABLE void reset();

signals:
  void stateChanged();
  void playlistChanged();
  void titleChanged();
  void progressChanged();
  void errorTextChanged();
  void reportChanged();
  void finished();
  void statusChanged(const QString &message);

private:
  void setState(State state);
  void fail(const QString &message);
  void startMatching();
  void createPlaylistForMatches();
  void addMatchedTracks();

  PlaylistSource *m_source = nullptr;
  SearchService *m_searchService = nullptr;
  PlaylistService *m_playlistService = nullptr;
  TrackMatcher *m_matcher = nullptr;

  QString m_userId;
  ImportedPlaylist m_playlist;
  QList<TrackMatch> m_matches;

  State m_state = State::Idle;
  QString m_title;
  QString m_errorText;
  QString m_summary;
  int m_progressDone = 0;
  int m_progressTotal = 0;
  int m_matchedTracks = 0;
  int m_createdKind = 0;
  int m_createdRevision = 1;
};
