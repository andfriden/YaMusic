#include "PlaylistImportController.h"

#include "ImportPlaylistLink.h"
#include "PlaylistSource.h"
#include "../Models/Playlist.h"
#include "../Yandex/Catalog/SearchService.h"
#include "../Yandex/Personal/PlaylistService.h"

#include <QCoreApplication>

namespace {

QString sourceLabel(ImportPlaylistLink::Source source) {
  switch (source) {
  case ImportPlaylistLink::Source::Spotify:
    return QStringLiteral("Spotify");
  case ImportPlaylistLink::Source::AppleMusic:
    return QStringLiteral("Apple Music");
  case ImportPlaylistLink::Source::YouTube:
    return QStringLiteral("YouTube Music");
  case ImportPlaylistLink::Source::Invalid:
    break;
  }

  return QString();
}

QString artistsOf(const Track &track) {
  QStringList names;

  for (const Artist &artist : track.artists) {
    if (!artist.name.trimmed().isEmpty()) names.append(artist.name);
  }

  return names.join(QStringLiteral(", "));
}

} // namespace

PlaylistImportController::PlaylistImportController(PlaylistSource *source,
                                                   SearchService *searchService,
                                                   PlaylistService *playlistService,
                                                   QObject *parent)
    : QObject(parent), m_source(source), m_searchService(searchService),
      m_playlistService(playlistService), m_matcher(new TrackMatcher(searchService, this)) {
  Q_ASSERT(m_source);
  Q_ASSERT(m_searchService);
  Q_ASSERT(m_playlistService);

  connect(m_source, &PlaylistSource::fetched, this, [this](const ImportedPlaylist &playlist) {
    if (m_state != State::Fetching) return;

    m_playlist = playlist;
    m_playlist.source = playlist.source;

    if (m_title.trimmed().isEmpty()) {
      const QString parsedTitle = playlist.title.trimmed();
      m_title = parsedTitle.isEmpty()
                    ? QCoreApplication::translate("YaMusic", "Импорт из %1").arg(sourceName())
                    : parsedTitle;
      emit titleChanged();
    }

    m_progressDone = 0;
    m_progressTotal = playlist.tracks.size();
    m_matchedTracks = 0;
    m_matches.clear();
    m_summary.clear();

    emit playlistChanged();
    emit progressChanged();
    emit reportChanged();
    setState(State::Ready);
  });

  connect(m_source, &PlaylistSource::failed, this, [this](const QString &message) {
    if (m_state != State::Fetching) return;

    fail(message);
  });

  connect(m_matcher, &TrackMatcher::progress, this, [this](int done, int total, int found) {
    m_progressDone = done;
    m_progressTotal = total;
    m_matchedTracks = found;
    emit progressChanged();
  });

  connect(m_matcher, &TrackMatcher::finished, this, [this](const QList<TrackMatch> &matches) {
    if (m_state != State::Matching) return;

    m_matches = matches;

    int found = 0;

    for (const TrackMatch &match : matches) {
      if (match.found()) ++found;
    }

    m_matchedTracks = found;
    m_progressDone = matches.size();
    m_progressTotal = matches.size();
    emit progressChanged();

    if (found == 0) {
      fail(QCoreApplication::translate(
          "YaMusic", "Ни один трек не найден в Яндекс Музыке — плейлист не создан"));
      return;
    }

    createPlaylistForMatches();
  });

  connect(m_matcher, &TrackMatcher::failed, this, [this](const QString &message) {
    if (m_state != State::Matching) return;

    fail(message);
  });

  connect(m_playlistService, &PlaylistService::playlistCreatedWithKind, this,
          [this](const Playlist &playlist) {
            if (m_state != State::Creating) return;

            m_createdKind = playlist.kind;
            m_createdRevision = playlist.revision > 0 ? playlist.revision : 1;
            addMatchedTracks();
          });

  connect(m_playlistService, &PlaylistService::tracksAdded, this, [this](int kind, int count) {
    if (m_state != State::Adding || kind != m_createdKind) return;

    m_matchedTracks = count;
    m_summary = QCoreApplication::translate("YaMusic",
                                            "Импортировано %1 из %2 треков в плейлист «%3»")
                    .arg(count)
                    .arg(m_matches.size())
                    .arg(m_title);

    emit progressChanged();
    emit reportChanged();
    setState(State::Completed);
    emit statusChanged(m_summary);
    emit finished();
  });

  connect(m_playlistService, &PlaylistService::errorOccurred, this,
          [this](const QString &message) {
            if (m_state != State::Creating && m_state != State::Adding) return;

            fail(message);
          });
}

void PlaylistImportController::setUserId(const QString &uid) { m_userId = uid.trimmed(); }

bool PlaylistImportController::isBusy() const {
  switch (m_state) {
  case State::Fetching:
  case State::Matching:
  case State::Creating:
  case State::Adding:
    return true;
  case State::Idle:
  case State::Ready:
  case State::Completed:
  case State::Failed:
    break;
  }

  return false;
}

QString PlaylistImportController::sourceName() const { return sourceLabel(m_playlist.source); }

QString PlaylistImportController::title() const { return m_title; }

void PlaylistImportController::setTitle(const QString &title) {
  if (m_title == title) return;

  m_title = title;
  emit titleChanged();
}

QVariantList PlaylistImportController::matchedTracksList() const {
  QVariantList list;

  for (const TrackMatch &match : m_matches) {
    if (!match.found()) continue;

    QVariantMap item;
    item.insert(QStringLiteral("title"), match.imported.title);
    item.insert(QStringLiteral("artist"), match.imported.artist);
    item.insert(QStringLiteral("yandexTitle"), match.track.title);
    item.insert(QStringLiteral("yandexArtist"), artistsOf(match.track));
    item.insert(QStringLiteral("score"), match.score);
    list.append(item);
  }

  return list;
}

QVariantList PlaylistImportController::unmatchedTracks() const {
  QVariantList list;

  for (const TrackMatch &match : m_matches) {
    if (match.found()) continue;

    QVariantMap item;
    item.insert(QStringLiteral("title"), match.imported.title);
    item.insert(QStringLiteral("artist"), match.imported.artist);
    item.insert(QStringLiteral("score"), match.score);
    list.append(item);
  }

  return list;
}

bool PlaylistImportController::begin(const QString &link) {
  reset();

  const ImportPlaylistLink parsed = ImportPlaylistLink::parse(link);

  if (parsed.source == ImportPlaylistLink::Source::Invalid) {
    fail(QCoreApplication::translate(
        "YaMusic", "Не удалось разобрать ссылку. Нужна ссылка на плейлист Spotify, "
                   "Apple Music или YouTube Music"));
    return false;
  }

  m_playlist = ImportedPlaylist();
  m_playlist.source = parsed.source;

  m_errorText.clear();
  m_summary.clear();
  emit errorTextChanged();
  emit playlistChanged();
  emit reportChanged();

  setState(State::Fetching);
  m_source->fetch(parsed);
  return true;
}

void PlaylistImportController::startImport() {
  if (m_state != State::Ready) return;

  if (m_userId.isEmpty()) {
    fail(QCoreApplication::translate("YaMusic", "Пользователь не авторизован"));
    return;
  }

  if (m_playlist.tracks.isEmpty()) {
    fail(QCoreApplication::translate("YaMusic", "В плейлисте нет треков"));
    return;
  }

  m_errorText.clear();
  m_summary.clear();
  m_matches.clear();
  m_progressDone = 0;
  m_progressTotal = m_playlist.tracks.size();
  m_matchedTracks = 0;

  emit errorTextChanged();
  emit reportChanged();
  emit progressChanged();

  setState(State::Matching);
  m_matcher->start(m_playlist.tracks);
}

void PlaylistImportController::cancel() {
  switch (m_state) {
  case State::Fetching:
    m_source->abort();
    setState(State::Idle);
    break;
  case State::Matching:
    m_matcher->cancel();
    setState(State::Idle);
    break;
  case State::Idle:
  case State::Ready:
  case State::Completed:
  case State::Failed:
    setState(State::Idle);
    break;
  case State::Creating:
  case State::Adding:
    // Плейлист уже создаётся на сервере — отменить нечего.
    return;
  }
}

void PlaylistImportController::reset() {
  if (m_state == State::Fetching || m_state == State::Matching) cancel();

  m_playlist = ImportedPlaylist();
  m_matches.clear();
  m_title.clear();
  m_errorText.clear();
  m_summary.clear();
  m_progressDone = 0;
  m_progressTotal = 0;
  m_matchedTracks = 0;
  m_createdKind = 0;
  m_createdRevision = 1;

  emit playlistChanged();
  emit titleChanged();
  emit errorTextChanged();
  emit reportChanged();
  emit progressChanged();
  setState(State::Idle);
}

void PlaylistImportController::setState(State state) {
  if (m_state == state) return;

  m_state = state;
  emit stateChanged();
}

void PlaylistImportController::fail(const QString &message) {
  m_errorText = message;
  emit errorTextChanged();

  setState(State::Failed);
  emit statusChanged(message);
}

void PlaylistImportController::createPlaylistForMatches() {
  if (m_userId.isEmpty()) {
    fail(QCoreApplication::translate("YaMusic", "Пользователь не авторизован"));
    return;
  }

  if (m_title.trimmed().isEmpty()) {
    m_title = QCoreApplication::translate("YaMusic", "Импорт из %1").arg(sourceName());
    emit titleChanged();
  }

  setState(State::Creating);
  m_playlistService->createPlaylist(m_userId, m_title.trimmed());
}

void PlaylistImportController::addMatchedTracks() {
  QStringList trackIds;
  QStringList albumIds;

  for (const TrackMatch &match : m_matches) {
    if (!match.found()) continue;

    QString albumId;

    if (!match.track.albums.isEmpty()) albumId = match.track.albums.first().id;

    if (match.track.id.isEmpty() || albumId.isEmpty()) continue;

    trackIds.append(match.track.id);
    albumIds.append(albumId);
  }

  if (trackIds.isEmpty()) {
    fail(QCoreApplication::translate("YaMusic", "Не удалось подготовить треки для добавления"));
    return;
  }

  setState(State::Adding);
  m_playlistService->addTracksToPlaylist(m_userId, m_createdKind, trackIds, albumIds,
                                         m_createdRevision);
}
