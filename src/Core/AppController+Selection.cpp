#include "AppController.h"
#include "../Yandex/Auth/YandexAuth.h"
#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include "../Yandex/Personal/PersonalLanding.h"
#include "../Yandex/Personal/PlaylistLink.h"

void AppController::selectSearchResult(int index) {
  m_searchController->selectResult(index);
}

void AppController::selectSearchArtist(int index) {
  m_searchController->selectArtistResult(index);
}

void AppController::selectSearchAlbum(int index) {
  m_searchController->selectAlbumResult(index);
}

void AppController::selectSearchPlaylist(int index) {
  m_searchController->selectPlaylistResult(index);
}

void AppController::selectMyWaveTrack(int index) {
  m_personalController->selectMyWaveTrack(index);
}

void AppController::selectPersonalPlaylist(const QString &uid, int kind) {
  const QString playlistUid = uid.trimmed();

  if (playlistUid.isEmpty() || kind <= 0) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Некорректный плейлист"));
    return;
  }

  m_personalController->deactivateMyWave();
  emit playlistPageRequested();
  m_libraryController->loadPlaylist(playlistUid, kind);

  // Для персональных подборок («Собираем для вас»: Премьера,
  // Дежавю, Тайник, Плейлист дня) сервер не отдаёт
  // similar-entities, поэтому подставляем остальные плейлисты
  // из того же раздела лендинга.

  m_libraryController->setSimilarPlaylistsFallback(
      m_personalController->recommendationPlaylistsData(playlistUid, kind));
}

void AppController::openPersonalPlaylist(const QString &id, const QString &uid, int kind) {
  const QString specialId = id.trimmed();

  if (specialId == SpecialPlaylistId::Likes) {
    openLikesPage();
    return;
  }

  if (specialId == SpecialPlaylistId::History) {
    openHistoryPage();
    return;
  }

  const QString playlistUid = uid.trimmed();

  // Невалидные uid/kind игнорируются молча: карточки приходят из разных
  // источников, и статус об ошибке здесь был бы шумом.
  if (playlistUid.isEmpty() || kind <= 0) {
    return;
  }

  selectPersonalPlaylist(playlistUid, kind);
}

void AppController::copyPersonalPlaylistLink(const QString &id, const QString &uid,
                                             int kind) {
  const QString specialId = id.trimmed();
  QString link;

  if (specialId == SpecialPlaylistId::Likes) {
    if (!m_accountUid.trimmed().isEmpty()) {
      link = QStringLiteral("https://music.yandex.ru/users/%1/likes")
                 .arg(m_accountUid.trimmed());
    }
  } else if (specialId != SpecialPlaylistId::History && !uid.trimmed().isEmpty() &&
             kind > 0) {
    link = QStringLiteral("https://music.yandex.ru/users/%1/playlists/%2")
               .arg(uid.trimmed())
               .arg(kind);
  }

  if (link.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Ссылка недоступна"));
    return;
  }

  QGuiApplication::clipboard()->setText(link);
  emit statusChanged(
      QCoreApplication::translate("YaMusic", "Скопировано: %1").arg(link));
}

bool AppController::openPlaylistUrl(const QString &link) {
  if (m_auth == nullptr || !m_auth->isAuthenticated()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Пользователь не авторизован"));
    return false;
  }

  const PlaylistLink parsed = PlaylistLink::parse(link);

  if (parsed.type == PlaylistLink::Type::Invalid) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Не удалось разобрать ссылку на плейлист"));
    return false;
  }

  m_personalController->deactivateMyWave();
  emit playlistPageRequested();

  if (parsed.type == PlaylistLink::Type::Uuid) {
    m_libraryController->loadPlaylistByUuid(parsed.uuid);
    return true;
  }

  // Кэш не используем: ключ такой загрузки — логин, а изменения
  // плейлиста инвалидируют запись по числовому uid.
  m_libraryController->loadPlaylist(parsed.login, parsed.kind, false);
  return true;
}

void AppController::selectPlaylistTrack(int index) {
  m_personalController->deactivateMyWave();
  m_libraryController->selectPlaylistTrack(index);
}

void AppController::selectRecentListening(int index) {
  m_personalController->selectRecentListening(index);
}

void AppController::selectAlbumTrack(int index) {
  m_personalController->deactivateMyWave();
  m_albumController->selectAlbumTrack(index);
}

void AppController::selectArtistTrack(int index) {
  m_personalController->deactivateMyWave();
  m_artistController->selectTrack(index);
}

void AppController::selectSimilarArtist(int index) {
  m_artistController->selectSimilarArtist(index);
}

void AppController::selectSimilarTrack(int index) {
  m_personalController->deactivateMyWave();

  const Track track = m_similarTracksModel->trackAt(index);

  if (track.id.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Некорректный трек"));
    return;
  }

  const QList<Track> tracks = m_similarTracksModel->tracks();

  if (tracks.isEmpty()) {
    return;
  }

  m_playbackController->playFromSource(tracks, index, QCoreApplication::translate("YaMusic", "Похожие треки"), "similar");
}

void AppController::loadMoreGenreStation() {
  m_genreController->loadMoreGenreStation();
}

void AppController::selectGenreStationTrack(int index) {
  m_genreController->selectStationTrack(index);
}

void AppController::createPlaylist(const QString &title) {
  m_libraryController->createPlaylist(title);
}

void AppController::deleteCurrentPlaylist() {
  m_libraryController->deleteCurrentPlaylist();
}

void AppController::renameCurrentPlaylist(const QString &newTitle) {
  m_libraryController->renameCurrentPlaylist(newTitle);
}

void AppController::deletePlaylist(const QString &uid, int kind) {
  m_libraryController->deletePlaylist(uid, kind);
}

void AppController::renamePlaylist(const QString &uid, int kind, const QString &newTitle) {
  m_libraryController->renamePlaylist(uid, kind, newTitle);
}

void AppController::removeTrackFromPlaylist(int index) {
  m_libraryController->removeTrackFromPlaylist(index);
}

void AppController::addTrackToPlaylist(int kind, const QString &trackId, const QString &albumId,
                                       int revision) {
  if (isLocalTrackId(trackId.trimmed())) {
    emit statusChanged(QCoreApplication::translate(
        "YaMusic", "Локальные треки не добавляются в плейлисты Яндекс Музыки"));
    return;
  }

  m_libraryController->addTrackToPlaylist(kind, trackId, albumId, revision);
}