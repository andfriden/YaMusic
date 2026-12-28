#include "AppController.h"
#include <QCoreApplication>
#include <QStringList>
#include "../Models/PersonalPlaylist.h"
#include "../Player/PlayerService.h"
#include "../Queue/QueueService.h"
#include "../Yandex/Account/AccountService.h"
#include "../Yandex/Auth/YandexAuth.h"
#include "../Yandex/Catalog/AlbumService.h"
#include "../Yandex/Catalog/ArtistService.h"
#include "../Yandex/Catalog/GenreService.h"
#include "../Yandex/Catalog/SearchService.h"
#include "../Yandex/Catalog/StationService.h"
#include "../Yandex/Catalog/LyricsService.h"
#include "../Yandex/Catalog/StreamService.h"
#include "../Yandex/Catalog/TrackService.h"
#include "../Yandex/YandexClient.h"
#include "../Download/DownloadService.h"
#include "../Yandex/Personal/LikesService.h"
#include "../Import/PlaylistSource.h"
#include "../Yandex/Personal/NewPlaylistsService.h"
#include "../Yandex/Personal/PinsService.h"
#include "../Models/Pin.h"
#include "../Yandex/Personal/PersonalLanding.h"
#include "../Yandex/Personal/PlaylistService.h"
#include "../Yandex/Personal/RecentListeningService.h"
#include "../Yandex/Personal/YandexPersonal.h"
#include "../Ynison/YnisonClient.h"
#include "../Ynison/YnisonReporter.h"
#include "PlayerAccentService.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonObject>

void AppController::connectAccount() {
  connect(m_accountService, &AccountService::accountReceived, this,
          [this](const Account &account) {
            m_accountUid = QString::number(account.uid);

            const QString displayName = account.displayName.trimmed();
            const QString firstName = account.firstName.trimmed();
            const QString name = !displayName.isEmpty()
                                     ? displayName
                                     : (!firstName.isEmpty() ? firstName
                                                             : account.login.trimmed());

            if (m_accountName != name) {
              m_accountName = name;
              emit accountChanged();
            }

            m_recentListeningService->setUserId(m_accountUid);
            m_recentListeningService->load(50, 10);
            m_yandexPersonal->loadExperiments();
            loadPins();
            m_libraryController->setUserId(m_accountUid);
            m_importController->setUserId(m_accountUid);

            // Списки дизлайков и лайков грузим сразу при входе: они нужны не
            // страницей, а состоянием кнопок на треках.
            m_likesService->loadDislikedTracks(m_accountUid);
            m_likesService->loadLikedTracks(m_accountUid);

            m_playbackController->setUidProvider(
                [this]() -> QString {
                  return m_accountUid;
                });

            // Подключаемся к Ynison: только активное устройство-плеер
            // в долгоживущей WebSocket-сессии заставляет сервер писать
            // в «Историю прослушивания».
            if (m_auth->isAuthenticated() && m_ynisonClient) {
              m_ynisonClient->setToken(m_auth->token());
              m_ynisonClient->connectToYnison();

              if (m_ynisonReporter)
                m_ynisonReporter->start();
            }

            // Список личных плейлистов нужен в пикере «Добавить в плейлист»
            // на всех страницах — грузим сразу при входе, а не только
            // при открытии Медиатеки.
            m_libraryController->loadUserPlaylists(m_accountUid);
            m_personalController->loadMyWave();
            m_personalController->loadRecommendations();

            emit statusChanged(
                QCoreApplication::translate("YaMusic", "Выполнен вход: %1 (uid: %2)")
                    .arg(account.displayName)
                    .arg(account.uid));
          });

  connect(m_accountService, &AccountService::errorOccurred, this,
          &AppController::statusChanged);
}

void AppController::connectSearch() {
  connect(m_searchController, &SearchController::statusChanged, this,
          &AppController::statusChanged);

  connect(m_searchController, &SearchController::searchingChanged, this,
          &AppController::searchingChanged);

  connect(m_searchController, &SearchController::artistClicked, this,
          [this](const QString &artistId) {
            loadArtist(artistId);
          });

  connect(m_searchController, &SearchController::albumClicked, this,
          [this](const QString &albumId) {
            loadAlbum(albumId);
          });

  connect(m_searchController, &SearchController::playlistClicked, this,
          [this](const QString &uid, int kind) {
            selectPersonalPlaylist(uid, kind);
          });
}

void AppController::connectLibrarySignals() {
  connect(m_libraryController,
          &LibraryController::loadingLibraryPlaylistsChanged,
          this,
          &AppController::loadingLibraryPlaylistsChanged);

  connect(m_libraryController,
          &LibraryController::loadingLikedTracksChanged,
          this,
          &AppController::loadingLikedTracksChanged);

  connect(m_libraryController,
          &LibraryController::loadingLikedAlbumsChanged,
          this,
          &AppController::loadingLikedAlbumsChanged);

  connect(m_libraryController,
          &LibraryController::loadingLikedArtistsChanged,
          this,
          &AppController::loadingLikedArtistsChanged);

  connect(m_libraryController,
          &LibraryController::loadingPlaylistChanged,
          this,
          &AppController::loadingPlaylistChanged);

  connect(m_libraryController,
          &LibraryController::loadingArtistChanged,
          this,
          &AppController::loadingArtistChanged);
}

void AppController::connectLibrary() {
  connect(m_libraryController, &LibraryController::statusChanged, this,
          &AppController::statusChanged);

  connectLibrarySignals();

  // Дизлайки живут только в LikesService, поэтому об изменении состояния
  // сообщаем QML счётчиком, по которому пересчитываются привязки.
  connect(m_likesService, &LikesService::dislikeChanged, this, [this](const QString &, bool) {
    ++m_dislikesRevision;
    emit dislikesChanged();
  });

  connect(m_likesService, &LikesService::dislikesLoaded, this, [this]() {
    ++m_dislikesRevision;
    emit dislikesChanged();
  });

  connect(m_libraryController, &LibraryController::currentPlaylistChanged, this,
          &AppController::currentPlaylistChanged);

  connect(m_libraryController, &LibraryController::similarPlaylistsChanged, this,
          &AppController::similarPlaylistsChanged);

  connect(m_libraryController, &LibraryController::currentArtistChanged, this,
          &AppController::currentArtistChanged);
}

void AppController::connectAlbum() {
  connect(m_albumController, &AlbumController::statusChanged, this,
          &AppController::statusChanged);

  connect(m_albumController, &AlbumController::loadingChanged, this,
          &AppController::loadingAlbumChanged);

  connect(m_albumController, &AlbumController::albumChanged, this, [this]() {
    emit currentAlbumChanged();

    if (!m_playAlbumAfterLoad) {
      return;
    }

    m_playAlbumAfterLoad = false;

    if (m_albumController->albumModel()->count() <= 0) {
      emit statusChanged(QCoreApplication::translate("YaMusic", "В альбоме нет треков"));
      return;
    }

    m_albumController->playAlbum();
  });
}

void AppController::connectPersonal() {
  connect(m_personalController, &PersonalController::statusChanged, this,
          &AppController::statusChanged);

  connect(m_personalController, &PersonalController::loadingMyWaveChanged, this,
          &AppController::loadingMyWaveChanged);

  connect(m_personalController, &PersonalController::loadingMoreMyWaveChanged, this,
          &AppController::loadingMoreMyWaveChanged);

  connect(m_personalController, &PersonalController::loadingRecommendationsChanged, this,
          &AppController::loadingRecommendationsChanged);

  connect(m_personalController, &PersonalController::recommendationsLoaded, this,
          &AppController::recommendationsLoaded);

  connect(m_personalController, &PersonalController::podcastsChanged, this,
          &AppController::podcastsChanged);

  connect(m_personalController, &PersonalController::wheelItemsChanged, this,
          &AppController::wheelItemsChanged);

  connect(m_personalController, &PersonalController::recommendationsLoaded, this,
          [this]() {
            ++m_recommendationsRevision;
            emit recommendationsRevisionChanged();
          });
}

void AppController::connectArtist() {
  connect(m_artistController, &ArtistController::statusChanged, this,
          &AppController::statusChanged);

  connect(m_artistController, &ArtistController::artistChanged, this,
          &AppController::currentArtistChanged);

  connect(m_artistController, &ArtistController::similarArtistSelected, this,
          [this](const QString &artistId) {
            loadArtist(artistId);
          });
}

void AppController::connectGenre() {
  connect(m_genreController, &GenreController::statusChanged, this,
          &AppController::statusChanged);
}

void AppController::connectStations() {
  connect(m_stationsController, &StationsController::statusChanged, this,
          &AppController::statusChanged);
}

void AppController::connectPlayback() {
  connect(m_playbackController, &PlaybackController::currentTrackChanged, this,
          [this]() {
            emit currentTrackChanged();

            // Автодизлайк/пропуск ИИ-треков (если включены в настройках).
            handleAiTrackPolicy();

            const Track track = m_playbackController->currentTrack();

            if (track.id.isEmpty()) {
              return;
            }

            m_trackService->loadSimilarTracks(track.id);

            QString artistName;
            QString artistId;

            if (!track.artists.isEmpty()) {
              artistName = track.artists.first().name;
              artistId = track.artists.first().id;
            }

            // Статистика прослушиваний: каждый начатый трек — одно
            // прослушивание с длительностью дорожки.
            if (m_statsController) {
              m_statsController->recordPlay(
                  track.id, track.title, artistName, artistId, track.coverUri,
                  track.durationMs);
            }

            const QString message =
                artistName.isEmpty()
                    ? QCoreApplication::translate("YaMusic", "Выбран трек: %1").arg(track.title)
                    : QCoreApplication::translate("YaMusic", "Выбран трек: %1 — %2")
                          .arg(track.title)
                          .arg(artistName);

            emit statusChanged(message);
          });

  connect(m_playbackController, &PlaybackController::stateChanged, this,
          &AppController::playbackStateChanged);

  connect(m_playbackController, &PlaybackController::positionChanged, this,
          &AppController::positionChanged);

  connect(m_playbackController, &PlaybackController::repeatModeChanged, this,
          &AppController::repeatModeChanged);

  connect(m_playbackController, &PlaybackController::shuffleChanged, this,
          &AppController::shuffleChanged);

  connect(m_playbackController, &PlaybackController::streamQualityInfoChanged, this,
          &AppController::streamQualityInfoChanged);

  connect(m_playbackController, &PlaybackController::playbackError, this,
          &AppController::statusChanged);

  // Команда «далее» с системного пульта идёт тем же путём, что и кнопка
  // в интерфейсе, — через AppController::next().
  connect(m_playbackController, &PlaybackController::nextRequested, this,
          &AppController::next);

  connect(m_playbackController, &PlaybackController::playlistExhausted, this,
          [this](const QString &sourceType, const QString &) {
            /*
             * My Wave:
             *
             * PlaybackController самостоятельно проходит очередь.
             * Когда текущая очередь закончилась, он сообщает
             * playlistExhausted. Только здесь My Wave должна
             * запросить следующую партию.
             */ 
            if (sourceType == "myWave") {
              m_personalController->handleMyWavePlaybackFinished();
              return;
            }

            if (sourceType == "artistRadio") {
              m_artistController->handleArtistRadioExhausted();
              return;
            }

            if (sourceType == "station") {
              m_stationsController->handleStationPlaylistExhausted();
              return;
            }

            if (sourceType == "playlist") {
              const QVariantList similar =
                  m_libraryController->similarPlaylists();

              for (const QVariant &item : similar) {
                const QVariantMap map = item.toMap();
                const QString uid = map.value("uid").toString();
                const int kind = map.value("kind").toInt();

                if (uid.isEmpty() || kind <= 0) {
                  continue;
                }

                selectPersonalPlaylist(uid, kind);
                emit statusChanged(QCoreApplication::translate("YaMusic", "Похожий плейлист"));
                return;
              }

            } else if (sourceType == "artist") {
              const SimilarArtistsModel *similar =
                  m_artistController->similarArtistsModel();

              if (similar->count() <= 0) {
                return;
              }

              const Artist first =
                  similar->artistAt(0);

              if (first.id.isEmpty()) {
                return;
              }

              loadArtist(first.id);

              emit statusChanged(
                  QCoreApplication::translate("YaMusic", "Похожий исполнитель: %1")
                      .arg(first.name));

            } else if (sourceType == "album") {
              const QString artistId = m_albumController->currentArtistId();

              if (artistId.isEmpty()) {
                return;
              }

              const QString artistName = m_albumController->currentArtistName();
              const QStringList playedTrackIds = m_albumController->currentAlbumTrackIds();
              m_artistController->continueFromAlbumRadio(artistId, artistName, playedTrackIds);
              emit statusChanged(QCoreApplication::translate("YaMusic", "Продолжение по альбомам исполнителя"));
            }
          });
}

void AppController::connectPlayer() {
  connect(m_playerService, &PlayerService::playingChanged, this, [this]() {
    emit playingChanged();

    if (m_playerService->isPlaying()) {
      emit statusChanged(QCoreApplication::translate("YaMusic", "Воспроизведение"));
    }
  });

  connect(m_playerService, &PlayerService::positionChanged, this,
          [this](qint64) {
            emit positionChanged();

            m_playbackController
                ->systemMediaControls()
                ->setPosition(
                    m_playerService->position());
          });

  connect(m_playerService, &PlayerService::durationChanged, this,
          [this](qint64) {
            emit durationChanged();
          });

  connect(m_playerService, &PlayerService::volumeChanged, this,
          &AppController::volumeChanged);

  connect(m_playerService, &PlayerService::mutedChanged, this,
          &AppController::mutedChanged);

  connect(m_playerService, &PlayerService::quietChanged, this,
          &AppController::quietModeChanged);

  connect(m_playerService, &PlayerService::playbackPaused, this,
          [this]() {
            emit statusChanged(QCoreApplication::translate("YaMusic", "Пауза"));
          });

  connect(m_playerService, &PlayerService::playbackStopped, this,
          [this]() {
            emit statusChanged(QCoreApplication::translate("YaMusic", "Остановлено"));
          });

  connect(m_playerService, &PlayerService::errorOccurred, this,
          [this](const QString &message) {
            emit statusChanged(
                QCoreApplication::translate("YaMusic", "Ошибка воспроизведения: %1")
                    .arg(message));
          });
}
