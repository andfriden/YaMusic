#include "AppController.h"
#include <QCoreApplication>
#include <QStringList>
#include "../Models/PersonalPlaylist.h"
#include "../Player/PlayerService.h"
#include "../Queue/QueueService.h"
#include "../Yandex/Account/AccountService.h"
#include "../Yandex/Auth/YandexAuth.h"
#include "../Yandex/Catalog/AlbumService.h"
#include "../Yandex/Catalog/AiService.h"
#include "../Yandex/Catalog/ArtistService.h"
#include "../Yandex/Catalog/CensorService.h"
#include "../Yandex/Catalog/GenreService.h"
#include "../Yandex/Catalog/SearchService.h"
#include "../Yandex/Catalog/StationService.h"
#include "../Yandex/Catalog/TrackListModelBase.h"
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
#include <QSettings>

AppController::AppController(YandexAuth *auth, AccountService *accountService, QObject *parent)
    : QObject(parent), m_auth(auth), m_accountService(accountService),
      m_searchService(new SearchService(m_auth, this)),
      m_trackService(new TrackService(m_auth, this)),
      m_yandexPersonal(new YandexPersonal(m_auth, this)),
      m_personalLanding(new PersonalLanding(m_auth, this)),
      m_recentListeningService(new RecentListeningService(m_auth, this)),
      m_playlistService(new PlaylistService(m_auth, this)),
      m_newPlaylistsService(new NewPlaylistsService(m_auth, m_playlistService, this)),
      m_likesService(new LikesService(m_auth, this)),
      m_pinsService(new PinsService(m_auth, this)),
      m_albumService(new AlbumService(m_auth, this)),
      m_artistRadioAlbumService(new AlbumService(m_auth, this)),
      m_artistService(new ArtistService(m_auth, this)),
      m_genreService(new GenreService(m_auth, this)),
      m_stationService(new StationService(m_auth, this)), m_playerService(new PlayerService(this)),
      m_queueService(new QueueService(this)), m_playerAccentService(new PlayerAccentService(this)),
      m_audioQualityController(new AudioQualityController(this)),
      m_networkProxyController(new NetworkProxyController(this)),
      m_censorService(new CensorService(this)),
      m_aiService(new AiService(this)),
      m_playbackController(
          new PlaybackController(m_trackService, m_playerService, m_queueService,
                                 m_audioQualityController, m_censorService, this)),
      m_libraryController(new LibraryController(m_playlistService, m_artistService, m_likesService,
                                                m_playbackController, this)),
      m_personalController(new PersonalController(m_yandexPersonal, m_personalLanding,
                                                  m_newPlaylistsService, m_recentListeningService,
                                                  m_playbackController, m_playerService, this)),
      m_searchController(new SearchController(m_searchService, m_playbackController, this)),
      m_similarTracksModel(new SimilarTracksModel(this)),
      m_albumController(new AlbumController(m_albumService, m_artistService, m_playbackController,
                                            m_likesService, this)),
      m_artistController(new ArtistController(m_artistService, m_artistRadioAlbumService,
                                              m_playbackController, this)),
      m_genreController(new GenreController(m_genreService, m_playlistService, m_stationService,
                                            m_playbackController, this)),
      m_stationsController(new StationsController(m_stationService, m_playbackController,
                                                  m_playerService, this)),
      m_lyricsController(
          new LyricsController(m_trackService, m_playbackController, m_playerService, this)),
      m_themeController(new ThemeController(this)),
      m_accentController(new AccentController(m_playerAccentService, m_playbackController, this)),
      m_downloadService(new DownloadService(m_trackService, this)),
      m_updateController(new UpdateController(this)),
      m_crashReporter(new CrashReporter(this)),
      m_preloadController(new PreloadController(m_playbackController->trackCache(),
                                                m_playbackController->preloader(), this)),
      m_playbackSettingsController(new PlaybackSettingsController(m_playerService, this)),
      m_waveSettingsController(new WaveSettingsController(this)),
      m_ynisonClient(new YnisonClient(this)),
      m_ynisonReporter(new YnisonReporter(m_ynisonClient, m_playerService, m_queueService, this)) {
  Q_ASSERT(m_auth != nullptr);
  Q_ASSERT(m_accountService != nullptr);

  m_yandexPersonal->setWaveSettings(m_waveSettingsController);

  connect(m_yandexPersonal, &YandexPersonal::experimentsLoaded, this,
          [this](const QStringList &enabled) {
            m_serverExperiments = enabled;
            emit serverExperimentsChanged();
          });

  connect(m_pinsService, &PinsService::pinsReceived, this,
          [this](const QList<PinItem> &items) {
            m_pins.clear();
            for (const PinItem &pin : items) {
              QVariantMap map;
              map.insert(QStringLiteral("title"), pin.title);
              map.insert(QStringLiteral("subtitle"), pin.subtitle);
              map.insert(QStringLiteral("coverUri"), pin.coverUri);
              map.insert(QStringLiteral("target"), pin.target);
              map.insert(QStringLiteral("round"), pin.round);
              m_pins.append(map);
            }
            emit pinsChanged();
          });

  connect(m_pinsService, &PinsService::pinChanged, this,
          [this](const QString &, bool) { loadPins(); });

  connect(m_pinsService, &PinsService::errorOccurred, this,
          [this](const QString &message) { emit statusChanged(message); });

  connect(m_personalController, &PersonalController::landingTabsChanged,
          this, &AppController::landingTabsChanged);

  connect(m_personalLanding, &PersonalLanding::blockEntitiesReceived, this,
          [this](const QString &, const QJsonArray &items) {
            m_entities.clear();

            auto coverOf = [](const QJsonObject &object) {
              return object.value(QStringLiteral("cover")).toObject()
                  .value(QStringLiteral("uri")).toString();
            };

            for (const QJsonValue &value : items) {
              if (!value.isObject()) continue;
              const QJsonObject item = value.toObject();
              const QString type = item.value(QStringLiteral("type")).toString();
              const QJsonObject itemData = item.value(QStringLiteral("data")).toObject();

              QVariantMap card;

              if (type == QLatin1String("album_item")) {
                const QJsonObject album = itemData.value(QStringLiteral("album")).toObject();
                const QString id = album.value(QStringLiteral("id")).toString();
                if (id.isEmpty()) continue;

                QStringList artists;
                for (const QJsonValue &artist : itemData.value(QStringLiteral("artists")).toArray()) {
                  const QString name = artist.toObject().value(QStringLiteral("name")).toString();
                  if (!name.isEmpty()) artists.append(name);
                }

                card.insert(QStringLiteral("title"), album.value(QStringLiteral("title")).toString());
                card.insert(QStringLiteral("subtitle"), artists.join(QStringLiteral(", ")));
                card.insert(QStringLiteral("coverUri"), coverOf(album));
                card.insert(QStringLiteral("target"), QStringLiteral("album:") + id);
              } else if (type == QLatin1String("playlist_item") ||
                         type == QLatin1String("personal_playlist_item") ||
                         type == QLatin1String("liked_playlist_item")) {
                const QJsonObject playlist = itemData.value(QStringLiteral("playlist")).toObject();
                const QJsonValue uidValue = playlist.value(QStringLiteral("uid"));
                const QString uid = uidValue.isString()
                    ? uidValue.toString()
                    : QString::number(uidValue.toInteger());
                const int kind = playlist.value(QStringLiteral("kind")).toInt();
                if (uid.isEmpty() || kind <= 0) continue;

                card.insert(QStringLiteral("title"), playlist.value(QStringLiteral("title")).toString());
                card.insert(QStringLiteral("subtitle"),
                            itemData.value(QStringLiteral("description")).toString());
                card.insert(QStringLiteral("coverUri"), coverOf(playlist));
                card.insert(QStringLiteral("target"),
                            QStringLiteral("playlist:%1:%2").arg(uid).arg(kind));
              } else if (type == QLatin1String("artist_item")) {
                const QJsonObject artist = itemData.value(QStringLiteral("artist")).toObject();
                const QString id = artist.value(QStringLiteral("id")).toString();
                if (id.isEmpty()) continue;

                card.insert(QStringLiteral("title"), artist.value(QStringLiteral("name")).toString());
                card.insert(QStringLiteral("subtitle"),
                            QCoreApplication::translate("YaMusic", "Артист"));
                card.insert(QStringLiteral("coverUri"), coverOf(artist));
                card.insert(QStringLiteral("target"), QStringLiteral("artist:") + id);
                card.insert(QStringLiteral("round"), true);
              } else {
                continue;
              }

              m_entities.append(card);
            }

            m_entitiesLoading = false;
            emit entitiesChanged();
          });

  // Скрытие AI-треков: настройка хранится между запусками, а общий
  // фильтр моделей пересобирает все списки сразу.
  QSettings settings;
  m_hideAiTracks = settings.value(QStringLiteral("content/hideAiTracks"), false).toBool();
  m_autoDislikeAiTracks =
      settings.value(QStringLiteral("content/autoDislikeAi"), false).toBool();
  m_skipAiTracks = settings.value(QStringLiteral("content/skipAi"), false).toBool();
  m_lessAi = settings.value(QStringLiteral("content/lessAi"), false).toBool();
  YandexClient::setLessAiEnabled(m_lessAi);
  m_closeToTray = settings.value(QStringLiteral("window/closeToTray"), true).toBool();
  m_showStatusMessages =
      settings.value(QStringLiteral("interface/showStatusMessages"), false).toBool();

  TrackListModelBase::setTrackFilter([this](const Track &track) {
    if (!m_hideAiTracks) {
      return true;
    }

    return !isAiTrack(track);
  });

  m_statsController = new StatsController(this);
  m_podcastsController = new PodcastsController(m_auth, this);
  connect(m_podcastsController, &PodcastsController::albumRequested, this,
          &AppController::loadAlbum);
  connect(m_podcastsController, &PodcastsController::playlistRequested, this,
          &AppController::selectPersonalPlaylist);
  connect(m_podcastsController, &PodcastsController::statusChanged, this,
          &AppController::statusChanged);
  connect(m_podcastsController, &PodcastsController::playRequested, this,
          [this](const QList<Track> &tracks, int index, const QString &title) {
            m_personalController->deactivateMyWave();
            m_playbackController->playFromSource(tracks, index, title, "podcast");
          });
  m_importController = new PlaylistImportController(new PlaylistSource(this), m_searchService,
                                                    m_playlistService, this);
  connect(m_importController, &PlaylistImportController::statusChanged, this,
          &AppController::statusChanged);

  connectAccount();
  connectSearch();
  connectLibrary();
  connectAlbum();
  connectPersonal();
  connectArtist();
  connectGenre();
  connectStations();
  connectPlayback();
  connectPlayer();

  // Тихая проверка обновлений: результат только подсвечивается в окне,
  // ничего не открывая само.
  m_updateController->checkOnStartup();

  connect(m_queueService, &QueueService::queueChanged, this, [this]() {
    emit queueChanged();
    emit playbackSourceChanged();
  });

  connect(m_queueService, &QueueService::currentChanged, this,
          &AppController::queueChanged);

  // Ревизии бейджей: QML пересчитывает привязки после загрузки списков.
  connect(m_aiService, &AiService::listChanged, this, [this]() {
    ++m_aiRevision;
    // Список ИИ-артистов пришёл — пересобираем отфильтрованные списки.
    TrackListModelBase::refreshTrackFilters();
    emit aiChanged();
  });

  // База ИИ-артистов: поднимаем дисковый кэш и обновляем из сети при запуске.
  m_aiService->refresh();
  connect(m_censorService, &CensorService::listChanged, this, [this]() {
    ++m_censorRevision;
    emit censorChanged();
  });

  connect(
      m_downloadService,
      &DownloadService::statusChanged,
      this,
      &AppController::statusChanged);

  // Статус отчётов уходит в общую строку состояния: у контроллера он без
  // текста, поэтому строку берём у него самого.
  connect(m_crashReporter, &CrashReporter::statusChanged, this,
          [this]() { emit statusChanged(m_crashReporter->status()); });

  connect(m_likesService, &LikesService::likeChanged, this,
          [this](const QString &trackId, bool) {
            if (trackId == currentTrackId()) {
              emit currentTrackChanged();
            }
          });

  connect(m_likesService, &LikesService::albumLikeChanged, this,
          [this](const QString &, bool) {
            emit currentAlbumChanged();
          });

  connect(m_likesService, &LikesService::artistLikeChanged, this,
          [this](const QString &, bool) {
            emit currentArtistChanged();
          });

  connect(m_trackService, &TrackService::similarTracksReceived, this,
          [this](const QList<Track> &tracks) {
            m_similarTracksModel->setSimilarTracks(tracks);
          });

  // TODO(#482): вынести uid-провайдер в PlaybackController
  m_accountService->loadAccount();
}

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

  connect(m_personalController, &PersonalController::personalPlaylistSelected, this,
          [this](const PersonalPlaylist &playlist) {
            m_libraryController->loadPlaylist(playlist.uid, playlist.kind);

            // Для персональных подборок («Собираем для вас»)
            // сервер не отдаёт similar-entities, поэтому
            // подставляем остальные плейлисты из того же раздела.

            m_libraryController->setSimilarPlaylistsFallback(
                m_personalController->recommendationPlaylistsData(
                    playlist.uid,
                    playlist.kind));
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

  connect(m_playbackController, &PlaybackController::repeatModeChanged, this,
          &AppController::repeatModeChanged);

  connect(m_playbackController, &PlaybackController::shuffleChanged, this,
          &AppController::shuffleChanged);

  connect(m_playbackController, &PlaybackController::streamQualityInfoChanged, this,
          &AppController::streamQualityInfoChanged);

  connect(m_playbackController, &PlaybackController::playbackError, this,
          &AppController::statusChanged);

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

void AppController::toggleLike(const QString &trackId, bool liked) {
  if (m_accountUid.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Пользователь не авторизован"));
    return;
  }

  const QString id = trackId.trimmed();

  if (id.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "ID трека не указан"));
    return;
  }

  const bool wasLiked = liked;

  if (wasLiked) {
    m_likesService->removeLike(m_accountUid, id);
  } else {
    m_likesService->addLike(m_accountUid, id);
  }

  // Фидбек ротора: станция запоминает, что трек понравился/не понравился.
  if (m_playbackController->queueService()->sourceType() == "station") {
    m_stationsController->reportStationLikeChanged(id, !wasLiked);
  }
}

void AppController::toggleDislike(const QString &trackId, bool disliked) {
  if (m_accountUid.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Пользователь не авторизован"));
    return;
  }

  const QString id = trackId.trimmed();

  if (id.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "ID трека не указан"));
    return;
  }

  const bool wasDisliked = disliked;

  if (wasDisliked) {
    m_likesService->removeDislike(m_accountUid, id);
  } else {
    m_likesService->addDislike(m_accountUid, id);
  }

  // Фидбек ротора: станция и Моя волна запоминают дизлайк.
  if (m_playbackController->queueService()->sourceType() == "station") {
    m_stationsController->reportStationDislike(id, !wasDisliked);
  }

  m_personalController->reportMyWaveDislike(id, !wasDisliked);
}

bool AppController::isTrackDisliked(const QString &trackId) const {
  return m_likesService->isDisliked(trackId);
}

int AppController::dislikesRevision() const {
  return m_dislikesRevision;
}

bool AppController::isAiArtist(const QString &artistId) const {
  return m_aiService->isAiArtist(artistId);
}

bool AppController::hideAiTracks() const {
  return m_hideAiTracks;
}

void AppController::setHideAiTracks(bool enabled) {
  if (m_hideAiTracks == enabled) return;

  m_hideAiTracks = enabled;

  QSettings settings;
  settings.setValue(QStringLiteral("content/hideAiTracks"), enabled);

  TrackListModelBase::refreshTrackFilters();

  emit hideAiTracksChanged();
}

bool AppController::showStatusMessages() const {
  return m_showStatusMessages;
}

void AppController::setShowStatusMessages(bool enabled) {
  if (m_showStatusMessages == enabled) return;

  m_showStatusMessages = enabled;

  QSettings().setValue(QStringLiteral("interface/showStatusMessages"), enabled);

  emit showStatusMessagesChanged();
}

bool AppController::autoDislikeAiTracks() const {
  return m_autoDislikeAiTracks;
}

void AppController::setAutoDislikeAiTracks(bool enabled) {
  if (m_autoDislikeAiTracks == enabled) return;

  m_autoDislikeAiTracks = enabled;

  QSettings settings;
  settings.setValue(QStringLiteral("content/autoDislikeAi"), enabled);

  emit autoDislikeAiTracksChanged();
}

bool AppController::skipAiTracks() const {
  return m_skipAiTracks;
}

void AppController::setSkipAiTracks(bool enabled) {
  if (m_skipAiTracks == enabled) return;

  m_skipAiTracks = enabled;
  m_aiSkipStreak = 0;

  QSettings settings;
  settings.setValue(QStringLiteral("content/skipAi"), enabled);

  emit skipAiTracksChanged();
}

bool AppController::lessAi() const {
  return m_lessAi;
}

void AppController::setLessAi(bool enabled) {
  if (m_lessAi == enabled) return;

  m_lessAi = enabled;
  YandexClient::setLessAiEnabled(enabled);

  QSettings settings;
  settings.setValue(QStringLiteral("content/lessAi"), enabled);

  emit lessAiChanged();
}

QStringList AppController::serverExperiments() const {
  return m_serverExperiments;
}

QVariantList AppController::pins() const {
  return m_pins;
}

void AppController::loadPins() {
  if (m_auth->isAuthenticated()) m_pinsService->load();
}

void AppController::setPinned(const QString &target, bool pinned) {
  m_pinsService->setPinned(target, pinned);
}

QVariantList AppController::entities() const {
  return m_entities;
}

QString AppController::entitiesTitle() const {
  return m_entitiesTitle;
}

bool AppController::entitiesLoading() const {
  return m_entitiesLoading;
}

void AppController::openViewAll(const QString &target, const QString &title) {
  const QString trimmed = target.trimmed();
  const QStringList parts = trimmed.split(QLatin1Char('/'), Qt::SkipEmptyParts);

  // /entities/<тип>/<id> — страница блока; /chart и прочее пока не открываем.
  if (parts.size() < 3 || parts.first() != QLatin1String("entities")) return;

  m_entitiesTitle = title.trimmed();
  m_entities.clear();
  m_entitiesLoading = true;
  emit entitiesTitleChanged();
  emit entitiesChanged();

  m_personalLanding->loadBlockEntities(parts.last());
  emit entitiesPageRequested();
}

void AppController::openEntity(int index) {
  if (index < 0 || index >= m_entities.size()) return;

  const QString target =
      m_entities.at(index).toMap().value(QStringLiteral("target")).toString();
  const QStringList parts = target.split(QLatin1Char(':'));
  if (parts.size() < 2) return;

  if (parts.first() == QLatin1String("album")) {
    loadAlbum(parts.at(1));
  } else if (parts.first() == QLatin1String("artist")) {
    loadArtist(parts.at(1));
  } else if (parts.size() == 3 && parts.first() == QLatin1String("playlist")) {
    m_libraryController->loadPlaylist(parts.at(1), parts.at(2).toInt());
    emit playlistPageRequested();
  }
}

void AppController::openHistoryPage() {
  if (m_recentListeningService != nullptr) {
    m_recentListeningService->load(50, 10);
  }
  emit historyPageRequested();
}

void AppController::openLikesPage() {
  emit likesPageRequested();
}

QStringList AppController::landingTabs() const {
  return m_personalController->landingTabs();
}

int AppController::landingTabIndex() const {
  return m_personalController->landingTabIndex();
}

void AppController::selectLandingTab(int index) {
  m_personalController->selectLandingTab(index);
}

void AppController::openPin(const QString &target) {
  const QStringList parts = target.split(QLatin1Char(':'));
  if (parts.size() < 2) return;

  if (parts.first() == QLatin1String("album")) {
    loadAlbum(parts.at(1));
    return;
  }
  if (parts.first() == QLatin1String("artist")) {
    loadArtist(parts.at(1));
    return;
  }
  if (parts.size() == 3 && parts.first() == QLatin1String("playlist")) {
    m_libraryController->loadPlaylist(parts.at(1), parts.at(2).toInt());
    emit playlistPageRequested();
    return;
  }
  if (target == QLatin1String("station:user:onyourwave")) {
    loadMyWave();
  }
}

bool AppController::isAiTrack(const Track &track) const {
  for (const Artist &artist : track.artists) {
    if (!artist.id.trimmed().isEmpty() && m_aiService->isAiArtist(artist.id)) {
      return true;
    }
  }

  return false;
}

bool AppController::currentTrackIsAi() const {
  return isAiTrack(m_playbackController->currentTrack());
}

void AppController::handleAiTrackPolicy() {
  if (!m_autoDislikeAiTracks && !m_skipAiTracks) return;

  const Track track = m_playbackController->currentTrack();
  if (track.id.isEmpty()) return;

  if (!isAiTrack(track)) {
    m_aiSkipStreak = 0;
    return;
  }

  if (m_autoDislikeAiTracks && !m_accountUid.isEmpty() &&
      !m_likesService->isDisliked(track.id)) {
    toggleDislike(track.id, true);
  }

  // Пропускаем не больше 30 треков подряд: защита от зацикливания,
  // если вся очередь состоит из ИИ-треков.
  if (m_skipAiTracks && m_aiSkipStreak < 30) {
    ++m_aiSkipStreak;
    QMetaObject::invokeMethod(this, [this]() { next(); }, Qt::QueuedConnection);
  }
}

bool AppController::isTrackUncensored(const QString &trackId) const {
  return !m_censorService->replacementUrl(trackId).isEmpty();
}

int AppController::aiRevision() const {
  return m_aiRevision;
}

int AppController::censorRevision() const {
  return m_censorRevision;
}

void AppController::toggleAlbumLike() {
  const QString albumId = m_albumController->albumId();

  // почему-то accountReceived иногда приходит дважды — завёл баг
  if (m_accountUid.isEmpty() || albumId.isEmpty()) {
    return;
  }

  if (m_likesService->isAlbumLiked(albumId)) {
    m_likesService->removeAlbumLike(m_accountUid, albumId);
  } else {
    m_likesService->addAlbumLike(m_accountUid, albumId);
  }
}

void AppController::toggleArtistLike() {
  const QString artistId = m_artistController->artistId();

  if (m_accountUid.isEmpty() || artistId.isEmpty()) {
    return;
  }

  if (m_likesService->isArtistLiked(artistId)) {
    m_likesService->removeArtistLike(m_accountUid, artistId);
  } else {
    m_likesService->addArtistLike(m_accountUid, artistId);
  }
}

QString AppController::playbackSourceTitle() const {
  return m_queueService->sourceTitle();
}

QString AppController::playbackSourceType() const {
  return m_queueService->sourceType();
}

QString AppController::currentCodec() const {
  return m_playbackController->currentCodec();
}

int AppController::currentBitrate() const {
  return m_playbackController->currentBitrate();
}

int AppController::queueCount() const {
  return m_queueService->count();
}

int AppController::queueCurrentIndex() const {
  return m_queueService->currentIndex();
}

QVariantMap AppController::queueTrackData(int index) const {
  QVariantMap result;

  const Track track =
      m_queueService->trackAt(index);

  if (track.id.isEmpty()) {
    return result;
  }

  result.insert("id", track.id);
  result.insert("title", track.title);
  result.insert("coverUri", track.coverUri);
  result.insert(
      "durationMs",
      static_cast<qlonglong>(track.durationMs));

  if (!track.artists.isEmpty()) {
    result.insert(
        "artist",
        track.artists.first().name);

    result.insert(
        "artistId",
        track.artists.first().id);
  } else {
    result.insert("artist", "");
    result.insert("artistId", "");
  }

  return result;
}

SearchModel *AppController::searchModel() const {
  return m_searchController->model();
}

SearchArtistsModel *AppController::searchArtistsModel() const {
  return m_searchController->artistsModel();
}

SearchAlbumsModel *AppController::searchAlbumsModel() const {
  return m_searchController->albumsModel();
}

SearchPlaylistsModel *AppController::searchPlaylistsModel() const {
  return m_searchController->playlistsModel();
}

SearchController *AppController::searchController() const {
  return m_searchController;
}

SimilarTracksModel *AppController::similarTracksModel() const {
  return m_similarTracksModel;
}

MyWaveModel *AppController::myWaveModel() const {
  return m_personalController->myWaveModel();
}

PersonalPlaylistsModel *AppController::personalPlaylistsModel() const {
  return m_personalController->personalPlaylistsModel();
}

PlaylistModel *AppController::playlistModel() const {
  return m_libraryController->playlistModel();
}

RecentListeningModel *AppController::recentListeningModel() const {
  return m_personalController->recentListeningModel();
}

AlbumController *AppController::albumController() const {
   return m_albumController;
 }

ArtistController *AppController::artistController() const {
   return m_artistController;
 }

PersonalController *AppController::personalController() const {
   return m_personalController;
 }

GenreController *AppController::genreController() const {
return m_genreController;
}

StationsController *AppController::stationsController() const {
  return m_stationsController;
}

LyricsController *AppController::lyricsController() const {
  return m_lyricsController;
}

ThemeController *AppController::themeController() const {
  return m_themeController;
}

UpdateController *AppController::updateController() const {
  return m_updateController;
}

CrashReporter *AppController::crashReporter() const {
  return m_crashReporter;
}

PreloadController *AppController::preloadController() const {
  return m_preloadController;
}

PlaybackSettingsController *AppController::playbackSettingsController() const {
  return m_playbackSettingsController;
}

WaveSettingsController *AppController::waveSettingsController() const {
  return m_waveSettingsController;
}

AccentController *AppController::accentController() const {
  return m_accentController;
}

AudioQualityController *AppController::audioQualityController() const {
  return m_audioQualityController;
}

NetworkProxyController *AppController::networkProxyController() const {
  return m_networkProxyController;
}

StatsController *AppController::statsController() const {
  return m_statsController;
}

PodcastsController *AppController::podcastsController() const {
  return m_podcastsController;
}

PlaylistImportController *AppController::importController() const {
  return m_importController;
}

bool AppController::isSearching() const {
  return m_searchController->isSearching();
}

bool AppController::isPlaying() const {
  return m_playerService->isPlaying();
}

bool AppController::isLoadingMyWave() const {
  return m_personalController->isLoadingMyWave();
}

bool AppController::isLoadingMoreMyWave() const {
  return m_personalController->isLoadingMoreMyWave();
}

bool AppController::isLoadingRecommendations() const {
  return m_personalController->isLoadingRecommendations();
}

bool AppController::isLoadingPlaylist() const {
  return m_libraryController->isLoadingPlaylist();
}

bool AppController::isLoadingAlbum() const {
  return m_albumController->isLoading();
}

bool AppController::isLoadingArtist() const {
  return m_artistController->isLoading();
}

QString AppController::currentPlaylistTitle() const {
  return m_libraryController->currentPlaylistTitle();
}

QString AppController::currentPlaylistCoverUri() const {
  return m_libraryController->currentPlaylistCoverUri();
}

int AppController::currentPlaylistTrackCount() const {
  return m_libraryController->currentPlaylistTrackCount();
}

int AppController::currentPlaylistKind() const {
  return m_libraryController->currentPlaylistKind();
}

QVariantList AppController::similarPlaylists() const {
  return m_libraryController->similarPlaylists();
}

QVariantList AppController::podcasts() const {
  return m_personalController->podcasts();
}

QString AppController::currentAlbumTitle() const {
  return m_albumController->albumTitle();
}

int AppController::currentAlbumTrackCount() const {
  return m_albumController->albumTrackCount();
}

QString AppController::currentAlbumCoverUri() const {
  return m_albumController->albumCoverUri();
}

bool AppController::currentAlbumLiked() const {
  const QString albumId =
      m_albumController->albumId();

  if (albumId.isEmpty()) {
    return false;
  }

  return m_likesService->isAlbumLiked(albumId);
}

QString AppController::currentArtistName() const {
  return m_artistController->artistName();
}

QString AppController::uiLanguage() const {
  return m_uiLanguage;
}

void AppController::setUiLanguage(const QString &language) {
  const QString value =
      language == QStringLiteral("en") ? QStringLiteral("en") : QStringLiteral("ru");

  if (m_uiLanguage == value) return;

  m_uiLanguage = value;
  QSettings().setValue(QStringLiteral("ui/language"), value);
  emit uiLanguageChanged();
  emit statusChanged(QCoreApplication::translate("YaMusic", "Язык применится после перезапуска приложения"));
}

bool AppController::closeToTray() const {
  return m_closeToTray;
}

void AppController::setCloseToTray(bool enabled) {
  if (m_closeToTray == enabled) return;

  m_closeToTray = enabled;
  QSettings().setValue(QStringLiteral("window/closeToTray"), enabled);
  emit closeToTrayChanged();
}

QString AppController::accountName() const {
  return m_accountName;
}

QString AppController::currentArtistCoverUri() const {
  return m_artistController->artistCoverUri();
}

QString AppController::currentArtistGenres() const {
  return m_artistController->artistGenres();
}

int AppController::currentArtistTrackCount() const {
  return m_artistController->artistModel()->count();
}

bool AppController::currentArtistLiked() const {
  const QString artistId =
      m_artistController->artistId();

  if (artistId.isEmpty()) {
    return false;
  }

  return m_likesService->isArtistLiked(artistId);
}

QString AppController::currentTrackId() const {
  return m_playbackController->currentTrack().id;
}

bool AppController::currentTrackLiked() const {
  const QString trackId =
      currentTrackId();

  if (trackId.isEmpty()) {
    return false;
  }

  return m_likesService->isLiked(trackId);
}

QString AppController::currentTrackTitle() const {
  return m_playbackController->currentTrack().title;
}

QString AppController::currentTrackArtist() const {
  const Track track =
      m_playbackController->currentTrack();

  return track.artists.isEmpty()
             ? QString()
             : track.artists.first().name;
}

QString AppController::currentTrackArtistId() const {
  const Track track =
      m_playbackController->currentTrack();

  return track.artists.isEmpty()
             ? QString()
             : track.artists.first().id;
}

QVariantList AppController::currentTrackArtists() const {
  return artistsToVariantList(m_playbackController->currentTrack().artists);
}

QString AppController::currentTrackAlbumTitle() const {
  const Track track =
      m_playbackController->currentTrack();

  return track.albums.isEmpty()
             ? QString()
             : track.albums.first().title;
}

QString AppController::currentTrackAlbumId() const {
  const Track track =
      m_playbackController->currentTrack();

  return track.albums.isEmpty()
             ? QString()
             : track.albums.first().id;
}

void AppController::copyTrack(const QString &title,
                              const QString &artist) {
  if (title.trimmed().isEmpty()) {
    return;
  }

  QString text;

  if (artist.trimmed().isEmpty()) {
    text = title.trimmed();
  } else {
    text = artist.trimmed() + " - " + title.trimmed();
  }

  QGuiApplication::clipboard()->setText(text);

  emit statusChanged(
      QCoreApplication::translate("YaMusic", "Скопировано: %1").arg(text));
}

QString AppController::currentTrackCoverUri() const {
  return m_playbackController->currentTrack().coverUri;
}

void AppController::downloadCurrentTrack() {
  const Track track =
      m_playbackController->currentTrack();

  if (track.id.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Нет трека для скачивания"));
    return;
  }

  m_downloadService->downloadCurrentTrack(track);
}

void AppController::downloadTrack(const QString &trackId, const QString &title,
                                  const QString &artist, const QString &album,
                                  const QString &coverUri, int durationMs) {
  const QString id = trackId.trimmed();

  if (id.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Нет трека для скачивания"));
    return;
  }

  Track track;
  track.id = id;
  track.title = title;
  track.coverUri = coverUri;
  track.durationMs = durationMs;

  if (!artist.trimmed().isEmpty()) {
    Artist trackArtist;
    trackArtist.name = artist.trimmed();
    track.artists.append(trackArtist);
  }

  if (!album.trimmed().isEmpty()) {
    Album trackAlbum;
    trackAlbum.title = album.trimmed();
    track.albums.append(trackAlbum);
  }

  m_downloadService->downloadCurrentTrack(track);
}

DownloadService *AppController::downloadService() const {
  return m_downloadService;
}

qint64 AppController::position() const {
  return m_playerService->position();
}

qint64 AppController::duration() const {
  return m_playerService->duration();
}

PlaybackController::PlaybackState AppController::playbackState() const {
  return m_playbackController->state();
}

int AppController::repeatMode() const {
  return static_cast<int>(
      m_playbackController->repeatMode());
}

bool AppController::shuffleEnabled() const {
  return m_playbackController->shuffleEnabled();
}

float AppController::volume() const {
  return m_playerService->volume();
}

void AppController::setVolume(float volume) {
  m_playerService->setVolume(volume);
}

void AppController::loadGenres() {
  m_genreController->loadGenres();
}