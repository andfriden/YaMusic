#include "AppController.h"
#include <utility>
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

AppController::AppController(YandexAuth *auth, AccountService *accountService, QObject *parent)
    : QObject(parent), m_auth(auth), m_accountService(accountService),
      m_searchService(new SearchService(m_auth, this)),
      m_trackService(new TrackService(m_auth, this)),
      m_streamService(new StreamService(m_auth, this)),
      m_lyricsService(new LyricsService(m_auth, this)),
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
      m_contentFilters(new ContentFilterController(this)),
      m_playbackController(
          new PlaybackController(m_trackService, m_streamService, m_playerService, m_queueService,
                                 m_audioQualityController, m_contentFilters->censorService(), this)),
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
          new LyricsController(m_trackService, m_lyricsService, m_playbackController,
                               m_playerService, this)),
      m_themeController(new ThemeController(this)),
      m_accentController(new AccentController(m_playerAccentService, m_playbackController, this)),
      m_connectivity(new ConnectivityMonitor(this)),
      m_downloadService(new DownloadService(m_streamService, m_connectivity, this)),
      m_updateController(new UpdateController(this)),
      m_crashReporter(new CrashReporter(this)),
      m_preloadController(new PreloadController(m_playbackController->trackCache(),
                                                m_playbackController->preloader(), this)),
      m_playbackSettingsController(new PlaybackSettingsController(m_playerService, this)),
      m_sleepTimerController(new SleepTimerController(this)),
      m_waveSettingsController(new WaveSettingsController(this)),
      m_ynisonClient(new YnisonClient(this)),
      m_ynisonReporter(new YnisonReporter(m_ynisonClient, m_playerService, m_queueService, this)) {
  Q_ASSERT(m_auth != nullptr);
  Q_ASSERT(m_accountService != nullptr);

  // Таймер сна сам паузу не ставит и о плеере ничего не знает: срок
  // «до конца трека» считаем здесь по текущей позиции, паузу тоже ставим здесь.
  m_sleepTimerController->setTrackRemainingProvider([this]() -> qint64 {
    const qint64 duration = m_playbackController->duration();

    if (duration <= 0) return -1;

    return qMax<qint64>(0, duration - m_playbackController->position());
  });

  connect(m_sleepTimerController, &SleepTimerController::sleepRequested, this,
          [this]() { pause(); });

  m_yandexPersonal->setWaveSettings(m_waveSettingsController);

  connect(m_yandexPersonal, &YandexPersonal::experimentsLoaded, this,
          [this](const QStringList &enabled) {
            m_serverExperiments = enabled;
            emit serverExperimentsChanged();
          });

  m_homeFeed = new HomeFeedController(m_auth, m_pinsService, m_personalLanding,
                                      m_personalController, this);

  connect(m_homeFeed, &HomeFeedController::pinsChanged, this,
          &AppController::pinsChanged);
  connect(m_homeFeed, &HomeFeedController::entitiesChanged, this,
          &AppController::entitiesChanged);
  connect(m_homeFeed, &HomeFeedController::entitiesTitleChanged, this,
          &AppController::entitiesTitleChanged);
  connect(m_homeFeed, &HomeFeedController::landingTabsChanged, this,
          &AppController::landingTabsChanged);
  connect(m_homeFeed, &HomeFeedController::entitiesPageRequested, this,
          &AppController::entitiesPageRequested);
  connect(m_homeFeed, &HomeFeedController::statusChanged, this,
          &AppController::statusChanged);

  connect(m_homeFeed, &HomeFeedController::albumRequested, this,
          [this](const QString &albumId) { loadAlbum(albumId); });
  connect(m_homeFeed, &HomeFeedController::artistRequested, this,
          [this](const QString &artistId) { loadArtist(artistId); });
  connect(m_homeFeed, &HomeFeedController::playlistRequested, this,
          [this](const QString &uid, int kind) {
            m_libraryController->loadPlaylist(uid, kind);
            emit playlistPageRequested();
          });
  connect(m_homeFeed, &HomeFeedController::myWaveRequested, this,
          [this]() { loadMyWave(); });

  m_settings = new AppSettingsController(this);
  connect(m_settings, &AppSettingsController::uiLanguageChanged, this,
          &AppController::uiLanguageChanged);
  connect(m_settings, &AppSettingsController::closeToTrayChanged, this,
          &AppController::closeToTrayChanged);
  connect(m_settings, &AppSettingsController::showStatusMessagesChanged, this,
          &AppController::showStatusMessagesChanged);

  // Интеграция с ОС: уведомления о смене трека, Dock и автозапуск.
  m_systemIntegrationController =
      new SystemIntegrationController(m_playbackController, m_settings, this);
  connect(m_systemIntegrationController, &SystemIntegrationController::raiseWindowRequested, this,
          &AppController::raiseWindowRequested);

  // Глобальные горячие клавиши: действия плеера доступны, даже когда окно
  // не в фокусе. Сочетания хранятся и проверяются в HotkeysController.
  m_hotkeysController = new HotkeysController(nullptr, this);
  m_hotkeysController->setActionHandler([this](const QString &actionId) {
    if (actionId == QLatin1String("playPause")) {
      if (isPlaying()) {
        pause();
      } else {
        play();
      }
    } else if (actionId == QLatin1String("next")) {
      next();
    } else if (actionId == QLatin1String("previous")) {
      previous();
    } else if (actionId == QLatin1String("volumeUp")) {
      setVolume(qMin(1.0f, volume() + 0.05f));
    } else if (actionId == QLatin1String("volumeDown")) {
      setVolume(qMax(0.0f, volume() - 0.05f));
    } else if (actionId == QLatin1String("showWindow")) {
      emit raiseWindowRequested();
    } else if (actionId == QLatin1String("like")) {
      const QString trackId = currentTrackId();
      if (!trackId.isEmpty()) toggleLike(trackId, currentTrackLiked());
    } else if (actionId == QLatin1String("dislike")) {
      const QString trackId = currentTrackId();
      if (!trackId.isEmpty()) toggleDislike(trackId, isTrackDisliked(trackId));
    } else if (actionId == QLatin1String("download")) {
      downloadCurrentTrack();
    }
  });

  // Локальная музыка: выбранные папки, фоновый скан и индекс. Локальные
  // треки играют через общую очередь и плеер, но не уходят в API Яндекса.
  m_localMusicController = new LocalMusicController(this);
  connect(m_localMusicController, &LocalMusicController::playRequested, this,
          [this](const QList<Track> &tracks, int index) {
            m_personalController->deactivateMyWave();
            m_playbackController->playFromSource(
                tracks, index, QCoreApplication::translate("YaMusic", "Локальная музыка"),
                QStringLiteral("local"));
          });
  connect(m_localMusicController, &LocalMusicController::statusChanged, this,
          &AppController::statusChanged);

  // Офлайн: состояние сети, очередь отложенных операций и скачанные треки.
  m_downloadAlbumService = new AlbumService(m_auth, this);
  m_outbox = new OutboxService(this);
  m_outbox->setOnline(m_connectivity->isOnline());

  connect(m_connectivity, &ConnectivityMonitor::onlineChanged, this, [this]() {
    if (m_outbox != nullptr) m_outbox->setOnline(m_connectivity->isOnline());
  });

  m_playbackController->setDownloadService(m_downloadService);
  m_playbackController->setConnectivityMonitor(m_connectivity);
  m_playbackController->setPlayReportSink([this](const PlayReport &report) {
    if (m_outbox != nullptr) {
      m_outbox->enqueue(QStringLiteral("play_report"),
                        OutboxService::playReportToJson(report));
    }
  });

  m_outbox->setExecutor([this](const OutboxOperation &operation, OutboxCallback callback) {
    executeOutboxOperation(operation, std::move(callback));
  });

  connect(m_likesService, &LikesService::mutationFinished, this,
          [this](const QString &operation, const QString &targetId, bool ok,
                 const QString &error, int httpStatus) {
            if (operation != m_outboxPendingOperation) return;
            if (!m_outboxPendingTarget.isEmpty() && targetId != m_outboxPendingTarget) return;
            finishOutboxOperation(outboxResultFor(ok, httpStatus, error),
                                  ok ? QString() : error);
          });

  connect(m_playlistService, &PlaylistService::mutationFinished, this,
          [this](const QString &operation, bool ok, const QString &error, int httpStatus) {
            if (operation != m_outboxPendingOperation) return;

            QString message = error;
            if (!ok && httpStatus == 409 && operation.startsWith(QLatin1String("playlist_"))) {
              message = QCoreApplication::translate(
                  "YaMusic", "Плейлист изменён на другом устройстве — изменение не применено");
            }

            finishOutboxOperation(outboxResultFor(ok, httpStatus, error),
                                  ok ? QString() : message);
          });

  connect(m_trackService, &TrackService::playbackReported, this, [this](bool ok) {
    if (m_outboxPendingOperation != QLatin1String("play_report")) return;
    finishOutboxOperation(
        ok ? OutboxResult::Success : OutboxResult::RetryableError,
        ok ? QString()
           : QCoreApplication::translate("YaMusic",
                                          "Не удалось отправить отчёт о прослушивании"));
  });

  connect(m_downloadAlbumService, &AlbumService::albumReceived, this,
          [this](const AlbumDetails &album) {
            if (m_downloadAlbumPendingId.isEmpty()) return;
            m_downloadAlbumPendingId.clear();

            QList<Track> tracks;
            for (const Track &track : album.tracks) {
              if (!track.id.isEmpty() && track.available) tracks.append(track);
            }

            if (tracks.isEmpty()) {
              emit statusChanged(
                  QCoreApplication::translate("YaMusic", "В альбоме нет треков для скачивания"));
              return;
            }

            m_downloadService->enqueueTracks(tracks, QStringLiteral("album"), album.album.title);
          });

  connect(m_downloadAlbumService, &AlbumService::errorOccurred, this,
          [this](const QString &message) {
            if (m_downloadAlbumPendingId.isEmpty()) return;
            m_downloadAlbumPendingId.clear();
            emit statusChanged(
                QCoreApplication::translate("YaMusic", "Не удалось загрузить альбом: %1")
                    .arg(message));
          });

  if (m_outbox->count() > 0) m_outbox->flush();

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

  // Web remote: свой экземпляр поиска, чтобы пульт не перебивал поиск окна.
  m_webRemoteSearchService = new SearchService(m_auth, this);
  WebRemoteController::Backend remoteBackend;
  remoteBackend.currentTrack = [this]() { return m_playbackController->currentTrack(); };
  remoteBackend.playing = [this]() { return m_playerService->isPlaying(); };
  remoteBackend.loading = [this]() {
    return m_playbackController->state() == PlaybackController::Loading;
  };
  remoteBackend.positionMs = [this]() { return m_playbackController->position(); };
  remoteBackend.durationMs = [this]() { return m_playbackController->duration(); };
  remoteBackend.shuffle = [this]() { return m_playbackController->shuffleEnabled(); };
  remoteBackend.repeatMode = [this]() { return int(m_playbackController->repeatMode()); };
  remoteBackend.volume = [this]() { return qRound(m_playerService->volume() * 100.0f); };
  remoteBackend.play = [this]() {
    if (m_playbackController->currentTrack().id.isEmpty() && m_queueService->count() > 0) {
      m_playbackController->playQueue();
    } else {
      m_playbackController->resume();
    }
  };
  remoteBackend.pause = [this]() { m_playbackController->pause(); };
  remoteBackend.next = [this]() { next(); };
  remoteBackend.previous = [this]() { previous(); };
  remoteBackend.seek = [this](qint64 position) { m_playbackController->seek(position); };
  remoteBackend.setVolume = [this](int volume) {
    m_playerService->setVolume(qBound(0, volume, 100) / 100.0f);
  };
  remoteBackend.setShuffle = [this](bool on) { m_playbackController->setShuffleEnabled(on); };
  remoteBackend.setRepeat = [this](int mode) {
    if (mode < QueueService::RepeatOff || mode > QueueService::RepeatAll) return;
    m_playbackController->setRepeatMode(static_cast<QueueService::RepeatMode>(mode));
  };
  remoteBackend.playIndex = [this](int index) -> bool {
    if (index < 0 || index >= m_queueService->count()) return false;
    m_queueService->setCurrentIndex(index);
    m_playbackController->playQueue();
    return true;
  };
  remoteBackend.search = [this](const QString &query) { m_webRemoteSearchService->search(query); };

  m_webRemoteController =
      new WebRemoteController(m_queueService, std::move(remoteBackend), this);
  connect(m_webRemoteSearchService, &SearchService::searchReceived, m_webRemoteController,
          &WebRemoteController::deliverSearchResults);
  connect(m_webRemoteSearchService, &SearchService::errorOccurred, m_webRemoteController,
          &WebRemoteController::deliverSearchError);
  connect(m_playbackController, &PlaybackController::currentTrackChanged, m_webRemoteController,
          [this]() { m_webRemoteController->notifyPlayerChanged(true); });
  connect(m_playbackController, &PlaybackController::stateChanged, m_webRemoteController,
          [this]() { m_webRemoteController->notifyPlayerChanged(true); });
  connect(m_playbackController, &PlaybackController::repeatModeChanged, m_webRemoteController,
          [this]() { m_webRemoteController->notifyPlayerChanged(true); });
  connect(m_playbackController, &PlaybackController::shuffleChanged, m_webRemoteController,
          [this]() { m_webRemoteController->notifyPlayerChanged(true); });
  connect(m_playbackController, &PlaybackController::positionChanged, m_webRemoteController,
          [this]() { m_webRemoteController->notifyPositionChanged(); });
  connect(m_playerService, &PlayerService::playingChanged, m_webRemoteController,
          [this]() { m_webRemoteController->notifyPlayerChanged(false); });
  connect(m_playerService, &PlayerService::volumeChanged, m_webRemoteController,
          [this]() { m_webRemoteController->notifyPlayerChanged(false); });
  connect(m_playerService, &PlayerService::mutedChanged, m_webRemoteController,
          [this]() { m_webRemoteController->notifyPlayerChanged(false); });
  connect(m_playerService, &PlayerService::durationChanged, m_webRemoteController,
          [this]() { m_webRemoteController->notifyPlayerChanged(false); });
  connect(m_playerService, &PlayerService::positionChanged, m_webRemoteController,
          [this](qint64) { m_webRemoteController->notifyPositionChanged(); });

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

  if (m_playbackSettingsController->autoplayOnStartup() &&
      m_playbackController->hasRestoredState()) {
    m_playbackController->resume();
  }

  // Бейджи и фильтры контента живут в отдельном контроллере; AppController
  // остаётся фасадом для QML.
  connect(m_contentFilters, &ContentFilterController::hideAiTracksChanged, this,
          &AppController::hideAiTracksChanged);
  connect(m_contentFilters, &ContentFilterController::autoDislikeAiTracksChanged, this,
          &AppController::autoDislikeAiTracksChanged);
  connect(m_contentFilters, &ContentFilterController::skipAiTracksChanged, this,
          &AppController::skipAiTracksChanged);
  connect(m_contentFilters, &ContentFilterController::lessAiChanged, this,
          &AppController::lessAiChanged);
  connect(m_contentFilters, &ContentFilterController::aiChanged, this,
          &AppController::aiChanged);
  connect(m_contentFilters, &ContentFilterController::censorChanged, this,
          &AppController::censorChanged);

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

void AppController::toggleLike(const QString &trackId, bool liked) {
  const QString id = trackId.trimmed();

  if (isLocalTrackId(id)) {
    emit statusChanged(QCoreApplication::translate(
        "YaMusic", "Локальные треки не синхронизируются с Яндекс Музыкой"));
    return;
  }

  if (m_accountUid.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Пользователь не авторизован"));
    return;
  }

  if (id.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "ID трека не указан"));
    return;
  }

  const bool wasLiked = liked;
  const bool nowLiked = !wasLiked;

  m_likesService->applyTrackLikedLocally(id, nowLiked);

  QJsonObject payload;
  payload.insert(QStringLiteral("uid"), m_accountUid);
  payload.insert(QStringLiteral("trackId"), id);
  payload.insert(QStringLiteral("liked"), nowLiked);
  enqueueOutboxOperation(QStringLiteral("like_track"), payload);

  // Фидбек ротора: станция запоминает, что трек понравился/не понравился.
  if (m_playbackController->queueService()->sourceType() == "station") {
    m_stationsController->reportStationLikeChanged(id, !wasLiked);
  }
}

void AppController::toggleDislike(const QString &trackId, bool disliked) {
  const QString id = trackId.trimmed();

  if (isLocalTrackId(id)) {
    emit statusChanged(QCoreApplication::translate(
        "YaMusic", "Локальные треки не синхронизируются с Яндекс Музыкой"));
    return;
  }

  if (m_accountUid.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Пользователь не авторизован"));
    return;
  }

  if (id.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "ID трека не указан"));
    return;
  }

  const bool wasDisliked = disliked;
  const bool nowDisliked = !wasDisliked;

  m_likesService->applyTrackDislikedLocally(id, nowDisliked);

  QJsonObject payload;
  payload.insert(QStringLiteral("uid"), m_accountUid);
  payload.insert(QStringLiteral("trackId"), id);
  payload.insert(QStringLiteral("disliked"), nowDisliked);
  enqueueOutboxOperation(QStringLiteral("dislike_track"), payload);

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
  return m_contentFilters->isAiArtist(artistId);
}

bool AppController::hideAiTracks() const {
  return m_contentFilters->hideAiTracks();
}

void AppController::setHideAiTracks(bool enabled) {
  m_contentFilters->setHideAiTracks(enabled);
}

bool AppController::showStatusMessages() const {
  return m_settings->showStatusMessages();
}

void AppController::setShowStatusMessages(bool enabled) {
  m_settings->setShowStatusMessages(enabled);
}

bool AppController::autoDislikeAiTracks() const {
  return m_contentFilters->autoDislikeAiTracks();
}

void AppController::setAutoDislikeAiTracks(bool enabled) {
  m_contentFilters->setAutoDislikeAiTracks(enabled);
}

bool AppController::skipAiTracks() const {
  return m_contentFilters->skipAiTracks();
}

void AppController::setSkipAiTracks(bool enabled) {
  m_aiSkipStreak = 0;
  m_contentFilters->setSkipAiTracks(enabled);
}

bool AppController::lessAi() const {
  return m_contentFilters->lessAi();
}

void AppController::setLessAi(bool enabled) {
  m_contentFilters->setLessAi(enabled);
}

QStringList AppController::serverExperiments() const {
  return m_serverExperiments;
}

QVariantList AppController::pins() const {
  return m_homeFeed->pins();
}

void AppController::loadPins() {
  m_homeFeed->loadPins();
}

void AppController::setPinned(const QString &target, bool pinned) {
  m_homeFeed->setPinned(target, pinned);
}

QVariantList AppController::entities() const {
  return m_homeFeed->entities();
}

QString AppController::entitiesTitle() const {
  return m_homeFeed->entitiesTitle();
}

bool AppController::entitiesLoading() const {
  return m_homeFeed->entitiesLoading();
}

void AppController::openViewAll(const QString &target, const QString &title) {
  m_homeFeed->openViewAll(target, title);
}

void AppController::openEntity(int index) {
  m_homeFeed->openEntity(index);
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
  return m_homeFeed->landingTabs();
}

int AppController::landingTabIndex() const {
  return m_homeFeed->landingTabIndex();
}

void AppController::selectLandingTab(int index) {
  m_homeFeed->selectLandingTab(index);
}

void AppController::openPin(const QString &target) {
  m_homeFeed->openPin(target);
}

bool AppController::isAiTrack(const Track &track) const {
  return m_contentFilters->isAiTrack(track);
}

bool AppController::currentTrackIsAi() const {
  return isAiTrack(m_playbackController->currentTrack());
}

void AppController::handleAiTrackPolicy() {
  if (!m_contentFilters->autoDislikeAiTracks() && !m_contentFilters->skipAiTracks()) return;

  const Track track = m_playbackController->currentTrack();
  if (track.id.isEmpty()) return;

  if (!isAiTrack(track)) {
    m_aiSkipStreak = 0;
    return;
  }

  if (m_contentFilters->autoDislikeAiTracks() && !m_accountUid.isEmpty() &&
      !m_likesService->isDisliked(track.id)) {
    toggleDislike(track.id, true);
  }

  // Пропускаем не больше 30 треков подряд: защита от зацикливания,
  // если вся очередь состоит из ИИ-треков.
  if (m_contentFilters->skipAiTracks() && m_aiSkipStreak < 30) {
    ++m_aiSkipStreak;
    QMetaObject::invokeMethod(this, [this]() { next(); }, Qt::QueuedConnection);
  }
}

bool AppController::isTrackUncensored(const QString &trackId) const {
  return m_contentFilters->isTrackUncensored(trackId);
}

int AppController::aiRevision() const {
  return m_contentFilters->aiRevision();
}

int AppController::censorRevision() const {
  return m_contentFilters->censorRevision();
}

void AppController::toggleAlbumLike() {
  const QString albumId = m_albumController->albumId();

  // почему-то accountReceived иногда приходит дважды — завёл баг
  if (m_accountUid.isEmpty() || albumId.isEmpty()) {
    return;
  }

  const bool nowLiked = !m_likesService->isAlbumLiked(albumId);
  m_likesService->applyAlbumLikedLocally(albumId, nowLiked);

  QJsonObject payload;
  payload.insert(QStringLiteral("uid"), m_accountUid);
  payload.insert(QStringLiteral("albumId"), albumId);
  payload.insert(QStringLiteral("liked"), nowLiked);
  enqueueOutboxOperation(QStringLiteral("like_album"), payload);
}

void AppController::toggleArtistLike() {
  const QString artistId = m_artistController->artistId();

  if (m_accountUid.isEmpty() || artistId.isEmpty()) {
    return;
  }

  const bool nowLiked = !m_likesService->isArtistLiked(artistId);
  m_likesService->applyArtistLikedLocally(artistId, nowLiked);

  QJsonObject payload;
  payload.insert(QStringLiteral("uid"), m_accountUid);
  payload.insert(QStringLiteral("artistId"), artistId);
  payload.insert(QStringLiteral("liked"), nowLiked);
  enqueueOutboxOperation(QStringLiteral("like_artist"), payload);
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

SleepTimerController *AppController::sleepTimerController() const {
  return m_sleepTimerController;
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

SystemIntegrationController *AppController::systemIntegrationController() const {
  return m_systemIntegrationController;
}

HotkeysController *AppController::hotkeysController() const {
  return m_hotkeysController;
}

LocalMusicController *AppController::localMusicController() const {
  return m_localMusicController;
}

bool AppController::currentTrackIsLocal() const {
  return m_playbackController->currentTrack().isLocal();
}

bool AppController::isLocalTrack(const QString &trackId) const {
  return isLocalTrackId(trackId.trimmed());
}

WebRemoteController *AppController::webRemoteController() const {
  return m_webRemoteController;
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
  return m_settings->uiLanguage();
}

void AppController::setUiLanguage(const QString &language) {
  const QString before = m_settings->uiLanguage();
  m_settings->setUiLanguage(language);

  if (m_settings->uiLanguage() != before) {
    emit statusChanged(
        QCoreApplication::translate("YaMusic", "Язык применится после перезапуска приложения"));
  }
}

bool AppController::closeToTray() const {
  return m_settings->closeToTray();
}

void AppController::setCloseToTray(bool enabled) {
  m_settings->setCloseToTray(enabled);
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

  if (track.isLocal()) {
    emit statusChanged(
        QCoreApplication::translate("YaMusic", "Локальный трек уже находится на диске"));
    return;
  }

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

  if (isLocalTrackId(id)) {
    emit statusChanged(
        QCoreApplication::translate("YaMusic", "Локальный трек уже находится на диске"));
    return;
  }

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

ConnectivityMonitor *AppController::connectivity() const {
  return m_connectivity;
}

OutboxService *AppController::outbox() const {
  return m_outbox;
}

void AppController::downloadCurrentAlbum() {
  if (m_albumController->albumId().isEmpty() || m_albumController->albumModel() == nullptr) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Альбом не загружен"));
    return;
  }

  QList<Track> tracks;

  for (const Track &track : m_albumController->albumModel()->sourceTracks()) {
    if (!track.id.isEmpty() && track.available) tracks.append(track);
  }

  if (tracks.isEmpty()) {
    emit statusChanged(
        QCoreApplication::translate("YaMusic", "В альбоме нет треков для скачивания"));
    return;
  }

  m_downloadService->enqueueTracks(tracks, QStringLiteral("album"),
                                   m_albumController->albumTitle());
}

void AppController::downloadCurrentPlaylist() {
  PlaylistModel *model = m_libraryController->playlistModel();

  if (model == nullptr || m_libraryController->currentPlaylistKind() <= 0) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Плейлист не загружен"));
    return;
  }

  QList<Track> tracks;

  for (const Track &track : model->sourceTracks()) {
    if (!track.id.isEmpty() && track.available) tracks.append(track);
  }

  if (tracks.isEmpty()) {
    emit statusChanged(
        QCoreApplication::translate("YaMusic", "В плейлисте нет треков для скачивания"));
    return;
  }

  m_downloadService->enqueueTracks(tracks, QStringLiteral("playlist"),
                                   m_libraryController->currentPlaylistTitle());
}

void AppController::downloadAlbum(const QString &albumId) {
  const QString id = albumId.trimmed();
  if (id.isEmpty()) return;

  if (m_albumController != nullptr && m_albumController->albumId() == id &&
      m_albumController->albumModel() != nullptr &&
      !m_albumController->albumModel()->sourceTracks().isEmpty()) {
    downloadCurrentAlbum();
    return;
  }

  if (!m_downloadAlbumPendingId.isEmpty()) return;

  m_downloadAlbumService->loadAlbum(id);
  m_downloadAlbumPendingId = id;
}

QString AppController::enqueueOutboxOperation(const QString &type, const QJsonObject &payload) {
  if (m_outbox == nullptr) return {};

  if (m_connectivity != nullptr && !m_connectivity->isOnline()) {
    emit statusChanged(QCoreApplication::translate(
        "YaMusic", "Нет сети — действие сохранено и отправится после подключения"));
  }

  return m_outbox->enqueue(type, payload);
}

void AppController::executeOutboxOperation(const OutboxOperation &operation,
                                           OutboxCallback callback) {
  m_outboxCallback = std::move(callback);
  m_outboxPendingOperation = operation.type;
  m_outboxPendingTarget.clear();

  const QJsonObject payload = operation.payload;

  if (operation.type == QLatin1String("like_track") ||
      operation.type == QLatin1String("dislike_track")) {
    const QString uid = payload.value(QStringLiteral("uid")).toString();
    const QString trackId = payload.value(QStringLiteral("trackId")).toString();
    m_outboxPendingTarget = trackId;

    if (operation.type == QLatin1String("like_track")) {
      if (payload.value(QStringLiteral("liked")).toBool()) {
        m_likesService->addLike(uid, trackId);
      } else {
        m_likesService->removeLike(uid, trackId);
      }
    } else {
      if (payload.value(QStringLiteral("disliked")).toBool()) {
        m_likesService->addDislike(uid, trackId);
      } else {
        m_likesService->removeDislike(uid, trackId);
      }
    }
    return;
  }

  if (operation.type == QLatin1String("like_album")) {
    const QString uid = payload.value(QStringLiteral("uid")).toString();
    const QString albumId = payload.value(QStringLiteral("albumId")).toString();
    m_outboxPendingTarget = albumId;

    if (payload.value(QStringLiteral("liked")).toBool()) {
      m_likesService->addAlbumLike(uid, albumId);
    } else {
      m_likesService->removeAlbumLike(uid, albumId);
    }
    return;
  }

  if (operation.type == QLatin1String("like_artist")) {
    const QString uid = payload.value(QStringLiteral("uid")).toString();
    const QString artistId = payload.value(QStringLiteral("artistId")).toString();
    m_outboxPendingTarget = artistId;

    if (payload.value(QStringLiteral("liked")).toBool()) {
      m_likesService->addArtistLike(uid, artistId);
    } else {
      m_likesService->removeArtistLike(uid, artistId);
    }
    return;
  }

  if (operation.type == QLatin1String("play_report")) {
    const PlayReport report = OutboxService::playReportFromJson(payload);

    if (report.trackId.trimmed().isEmpty() || report.uid.trimmed().isEmpty() ||
        m_auth == nullptr || !m_auth->isAuthenticated()) {
      finishOutboxOperation(
          OutboxResult::Conflict,
          QCoreApplication::translate(
              "YaMusic", "Отчёт о прослушивании не отправлен: требуется вход"));
      return;
    }

    m_trackService->reportPlayback(report);
    return;
  }

  const QString uid = payload.value(QStringLiteral("uid")).toString().trimmed();
  const int kind = payload.value(QStringLiteral("kind")).toInt();

  if (operation.type == QLatin1String("playlist_add_track")) {
    m_playlistService->addTracksToPlaylist(
        uid, kind, {payload.value(QStringLiteral("trackId")).toString()},
        {payload.value(QStringLiteral("albumId")).toString()},
        payload.value(QStringLiteral("revision")).toInt(1));
    return;
  }

  if (operation.type == QLatin1String("playlist_remove_track")) {
    m_playlistService->removeTrackFromPlaylist(
        uid, kind, payload.value(QStringLiteral("trackIndex")).toInt(-1),
        payload.value(QStringLiteral("revision")).toInt(1));
    return;
  }

  if (operation.type == QLatin1String("playlist_create")) {
    m_playlistService->createPlaylist(uid, payload.value(QStringLiteral("title")).toString());
    return;
  }

  if (operation.type == QLatin1String("playlist_rename")) {
    m_playlistService->renamePlaylist(uid, kind,
                                      payload.value(QStringLiteral("title")).toString());
    return;
  }

  if (operation.type == QLatin1String("playlist_delete")) {
    m_playlistService->deletePlaylist(uid, kind);
    return;
  }

  finishOutboxOperation(OutboxResult::Conflict,
                        QCoreApplication::translate("YaMusic", "Неизвестная операция очереди"));
}

void AppController::finishOutboxOperation(OutboxResult result, const QString &error) {
  OutboxCallback callback = std::move(m_outboxCallback);
  m_outboxCallback = nullptr;
  m_outboxPendingOperation.clear();
  m_outboxPendingTarget.clear();

  if (callback) callback(result, error);
}

OutboxResult AppController::outboxResultFor(bool ok, int httpStatus,
                                            const QString &error) const {
  Q_UNUSED(error);

  if (ok) return OutboxResult::Success;

  // Сеть/таймаут/серверные ошибки и лимиты — можно повторить.
  if (httpStatus == 0 || httpStatus == 408 || httpStatus == 429 || httpStatus >= 500) {
    return OutboxResult::RetryableError;
  }

  // Постоянный отказ (в том числе 409 — конфликт ревизии плейлиста):
  // не повторяем автоматически, ждём решения пользователя.
  return OutboxResult::Conflict;
}

qint64 AppController::position() const {
  return m_playbackController->position();
}

qint64 AppController::duration() const {
  return m_playbackController->duration();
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

bool AppController::muted() const {
  return m_playerService->isMuted();
}

void AppController::setMuted(bool muted) {
  m_playerService->setMuted(muted);
}

void AppController::toggleMute() {
  m_playerService->toggleMute();
}

bool AppController::quietMode() const {
  return m_playerService->isQuiet();
}

void AppController::setQuietMode(bool quiet) {
  m_playerService->setQuiet(quiet);
}

void AppController::toggleQuietMode() {
  m_playerService->setQuiet(!m_playerService->isQuiet());
}

void AppController::loadGenres() {
  m_genreController->loadGenres();
}