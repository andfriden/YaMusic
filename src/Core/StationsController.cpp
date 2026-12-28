#include "StationsController.h"
#include <QCoreApplication>
#include "../Playback/PlaybackController.h"
#include "../Player/PlayerService.h"
#include "../Queue/QueueService.h"
#include "../Yandex/Catalog/StationService.h"

StationsController::StationsController(StationService *stationService,
                                       PlaybackController *playbackController,
                                       PlayerService *playerService, QObject *parent)
    : QObject(parent), m_stationService(stationService),
      m_playbackController(playbackController), m_playerService(playerService),
      m_tracksModel(new GenreStationModel(this)) {
  Q_ASSERT(m_stationService != nullptr);
  Q_ASSERT(m_playbackController != nullptr);
  Q_ASSERT(m_playerService != nullptr);

  connect(m_stationService, &StationService::stationsReceived, this,
          [this](const QList<Station> &stations) {
            m_loading = false;
            emit loadingChanged();
            rebuildGroups(stations);
          });

  connect(m_stationService, &StationService::sessionStarted, this,
          [this](const QString &, const QString &, const QList<Track> &tracks) {
            m_stationLoading = false;
            m_stationActive = true;
            emit stationLoadingChanged();
            QueueService *queue = m_playbackController->queueService();
            queue->clear();
            queue->clearSource();
            queue->setRepeatMode(QueueService::RepeatOff);
            m_queuedTrackIds.clear();
            m_queueTokens.clear();
            m_currentStationTrackId.clear();
            m_stationTrackStarted = false;
            m_stationPlaying = false;
            m_stationNeedsResume = false;
            m_tracksModel->clear();
            appendTrackBatch(tracks);
          });

  connect(m_stationService, &StationService::moreSessionTracksReceived, this,
          [this](const QString &, const QList<Track> &tracks) {
            m_stationLoading = false;
            emit stationLoadingChanged();
            appendTrackBatch(tracks);
          });

  connect(m_stationService, &StationService::errorOccurred, this,
          [this](const QString &message) {
            m_loading = false;
            m_stationLoading = false;
            emit loadingChanged();
            emit stationLoadingChanged();
            emit statusChanged(message);
          });

  // Фидбек ротора: trackStarted / trackFinished по границам трека.
  connect(m_playerService, &PlayerService::playbackStarted, this, [this]() {
    if (!m_stationActive || !isStationSource()) return;
    if (m_currentStationTrackId.isEmpty()) return;
    if (m_stationTrackStarted) return;
    m_stationTrackStarted = true;
    m_stationService->sendStationFeedback("trackStarted", m_currentStationTrackId, 0);
  });

  connect(m_playbackController, &PlaybackController::currentTrackChanged, this, [this]() {
    if (!m_stationActive || !isStationSource()) return;
    const Track current = m_playbackController->queueService()->currentTrack();
    if (current.id.isEmpty()) return;
    if (m_currentStationTrackId == current.id) return;
    m_currentStationTrackId = current.id;
    m_stationTrackStarted = false;
  });

  connect(m_playerService, &PlayerService::playbackFinished, this, [this]() {
    if (!m_stationActive || !isStationSource()) return;
    const QString finishedId = m_currentStationTrackId;
    const bool wasStarted = m_stationTrackStarted;
    const qint64 playedSeconds = m_playerService->position() / 1000;
    if (wasStarted) {
      m_stationService->sendStationFeedback("trackFinished", finishedId, playedSeconds);
    }
    m_stationTrackStarted = false;
  });
}

bool StationsController::isStationSource() const {
  QueueService *queue = m_playbackController->queueService();
  if (queue->sourceType() != QStringLiteral("station")) return false;
  if (m_stationType.isEmpty() || m_stationTag.isEmpty()) return false;
  return queue->sourceId() ==
         QStringLiteral("%1:%2").arg(m_stationType, m_stationTag);
}

QString StationsController::labelForType(const QString &type) {
  const QString t = type.trimmed();
  if (t == "user") return QCoreApplication::translate("YaMusic", "Мои станции");
  if (t == "genre") return QCoreApplication::translate("YaMusic", "Жанры");
  if (t == "editorial") return QCoreApplication::translate("YaMusic", "Подборки");
  if (t == "personal") return QCoreApplication::translate("YaMusic", "Персональное");
  if (t == "mood") return QCoreApplication::translate("YaMusic", "Настроение");
  if (t == "mix-by-mood") return QCoreApplication::translate("YaMusic", "Миксы по настроению");
  if (t == "activity") return QCoreApplication::translate("YaMusic", "Активность");
  if (t == "mix-by-activity") return QCoreApplication::translate("YaMusic", "Миксы по активности");
  if (t == "epoch") return QCoreApplication::translate("YaMusic", "Эпохи");
  if (t == "decade") return QCoreApplication::translate("YaMusic", "Десятилетия");
  if (t == "language") return QCoreApplication::translate("YaMusic", "Язык");
  if (t == "local-language") return QCoreApplication::translate("YaMusic", "Языки");
  if (t == "tempo") return QCoreApplication::translate("YaMusic", "Темп");
  if (t == "mix-by-tempo") return QCoreApplication::translate("YaMusic", "Миксы по темпу");
  if (t == "mix-by-genre") return QCoreApplication::translate("YaMusic", "Миксы по жанрам");
  if (t == "mix-by-micro-genre") return QCoreApplication::translate("YaMusic", "Миксы по микрожанрам");
  if (t == "micro-genre") return QCoreApplication::translate("YaMusic", "Микрожанры");
  if (t == "author") return QCoreApplication::translate("YaMusic", "Авторы");
  if (t == "diversity") return QCoreApplication::translate("YaMusic", "Разнообразие");
  return t;
}

int StationsController::typeOrder(const QString &type) {
  const QString t = type.trimmed();
  if (t == "user") return 0;
  if (t == "genre") return 1;
  if (t == "editorial") return 2;
  if (t == "personal") return 3;
  if (t == "mood") return 4;
  if (t == "activity") return 5;
  if (t == "epoch") return 6;
  if (t == "decade") return 7;
  if (t == "language" || t == "local-language") return 8;
  if (t == "tempo") return 9;
  if (t == "mix-by-mood") return 10;
  if (t == "mix-by-genre") return 11;
  if (t == "mix-by-micro-genre") return 12;
  if (t == "mix-by-activity") return 13;
  if (t == "mix-by-tempo") return 14;
  if (t == "micro-genre") return 15;
  if (t == "author") return 16;
  if (t == "diversity") return 17;
  return 100;
}

QVariantMap StationsController::stationToMap(const Station &station) const {
  QVariantMap map;
  map.insert("type", station.type);
  map.insert("tag", station.tag);
  map.insert("title", station.name);
  map.insert("imageUrl", station.imageUrl);
  map.insert("backgroundColor", station.backgroundColor);
  return map;
}

void StationsController::rebuildGroups(const QList<Station> &stations) {
  QMap<QString, QList<Station>> byType;

  for (const Station &station : stations) {
    if (byType.contains(station.type)) {
      byType[station.type].append(station);
    } else {
      byType.insert(station.type, {station});
    }
  }

  QStringList types = byType.keys();
  std::sort(types.begin(), types.end(), [](const QString &a, const QString &b) {
    const int orderA = typeOrder(a);
    const int orderB = typeOrder(b);
    if (orderA != orderB) return orderA < orderB;
    return a < b;
  });

  QVariantList groups;

  for (const QString &type : types) {
    QVariantMap group;
    group.insert("type", type);
    group.insert("label", labelForType(type));

    QVariantList items;
    for (const Station &station : byType.value(type)) {
      items.append(stationToMap(station));
    }
    group.insert("items", items);
    groups.append(group);
  }

  m_groups = groups;
  emit groupsChanged();
  emit statusChanged(QCoreApplication::translate("YaMusic", "Станции: %1").arg(stations.size()));
}

void StationsController::loadStations() {
  if (m_loading) {
    return;
  }

  m_loading = true;
  emit loadingChanged();
  emit statusChanged(QCoreApplication::translate("YaMusic", "Загрузка станций..."));
  m_stationService->loadStations();
}

void StationsController::selectStation(const QString &type, const QString &tag,
                                       const QString &title) {
  const QString stationType = type.trimmed();
  const QString stationTag = tag.trimmed();

  if (stationType.isEmpty() || stationTag.isEmpty()) {
    return;
  }

  m_stationActive = false;
  m_stationLoading = true;
  m_stationTitle = title;
  m_stationType = stationType;
  m_stationTag = stationTag;
  m_trackWave = false;
  m_trackWaveSeedId.clear();
  emit stationLoadingChanged();
  emit statusChanged(QCoreApplication::translate("YaMusic", "Запуск станции: %1").arg(title));
  m_stationService->startStationSession(stationType, stationTag);
}

void StationsController::startTrackWave(const QString &trackId, const QString &title) {
  const QString id = trackId.trimmed();

  if (id.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Некорректный трек для волны"));
    return;
  }

  m_stationActive = false;
  m_stationLoading = true;
  m_trackWave = true;
  m_trackWaveSeedId = id;
  m_stationTitle = title.trimmed();
  m_stationType = QStringLiteral("track");
  m_stationTag = id;
  emit stationLoadingChanged();
  emit statusChanged(QCoreApplication::translate("YaMusic", "Запуск волны по треку: %1").arg(m_stationTitle));
  m_stationService->startTrackWaveSession(id);
}

QString StationsController::sourceLabel() const {
  if (m_trackWave) {
    return QCoreApplication::translate("YaMusic", "Волна по «%1»").arg(m_stationTitle);
  }

  return QCoreApplication::translate("YaMusic", "Станция: %1").arg(m_stationTitle);
}

void StationsController::appendTrackBatch(const QList<Track> &tracks) {
  QueueService *queue = m_playbackController->queueService();
  QList<Track> toAdd;

  for (const Track &track : tracks) {
    if (track.id.isEmpty()) continue;
    if (m_trackWave && track.id == m_trackWaveSeedId) continue;
    if (m_queuedTrackIds.contains(track.id)) continue;
    m_queuedTrackIds.insert(track.id);

    const QString albumId =
        track.albums.isEmpty() ? QString() : track.albums.first().id;
    const QString token =
        albumId.isEmpty() ? track.id : QStringLiteral("%1:%2").arg(track.id, albumId);
    m_queueTokens.append(token);

    toAdd.append(track);
  }

  if (toAdd.isEmpty()) {
    return;
  }

  for (const Track &track : toAdd) {
    queue->addTrack(track);
  }
  queue->setSource(sourceLabel(), "station",
                   m_stationType.isEmpty() || m_stationTag.isEmpty()
                       ? QString()
                       : QStringLiteral("%1:%2").arg(m_stationType, m_stationTag));
  m_tracksModel->appendTracks(toAdd);
  tryAdvanceStation();
}

void StationsController::tryAdvanceStation() {
  QueueService *queue = m_playbackController->queueService();

  if (!m_stationPlaying) {
    if (queue->count() <= 0) {
      return;
    }
    m_stationPlaying = true;
    m_stationNeedsResume = false;
    if (!queue->setCurrentIndex(0)) {
      m_stationPlaying = false;
      return;
    }
    const Track first = queue->currentTrack();
    if (first.id.isEmpty()) {
      m_stationPlaying = false;
      return;
    }
    m_playbackController->playTrack(first);
    emit statusChanged(m_trackWave
                           ? QCoreApplication::translate("YaMusic", "Играет волна по «%1»").arg(m_stationTitle)
                           : QCoreApplication::translate("YaMusic", "Играет станция: %1").arg(m_stationTitle));
    return;
  }

  if (!m_stationNeedsResume) {
    return;
  }

  m_stationNeedsResume = false;

  // При повторе одного трека не перескакиваем на следующий и не просим
  // новую партию, пока пользователь сам не выключит этот режим.
  if (queue->repeatMode() == QueueService::RepeatOne) {
    return;
  }

  if (queue->hasNext()) {
    queue->next();
    const Track next = queue->currentTrack();
    if (!next.id.isEmpty()) {
      m_playbackController->playTrack(next);
    }
    return;
  }

  m_stationNeedsResume = true;
}

void StationsController::handleStationPlaylistExhausted() {
  requestMoreStationTracks(
      QCoreApplication::translate("YaMusic", "Загрузка следующих треков станции..."));
}

bool StationsController::requestNextStationBatch() {
  const QString loadingStatus =
      m_trackWave
          ? QCoreApplication::translate("YaMusic", "Загрузка следующей партии волны...")
          : QCoreApplication::translate("YaMusic", "Загрузка следующей партии станции...");
  return requestMoreStationTracks(loadingStatus);
}

bool StationsController::requestMoreStationTracks(const QString &loadingStatus) {
  if (!m_stationActive || !isStationSource()) {
    return false;
  }

  QueueService *queue = m_playbackController->queueService();
  if (queue != nullptr && queue->repeatMode() == QueueService::RepeatOne) {
    return false;
  }

  if (m_stationLoading) {
    m_stationNeedsResume = true;
    return true;
  }

  if (m_queueTokens.isEmpty()) {
    m_stationActive = false;
    emit statusChanged(QCoreApplication::translate("YaMusic", "Станция не дала треков"));
    return false;
  }

  m_stationNeedsResume = true;
  m_stationLoading = true;
  emit stationLoadingChanged();
  if (!loadingStatus.isEmpty()) {
    emit statusChanged(loadingStatus);
  }
  m_stationService->loadMoreStationSession(m_queueTokens);
  return true;
}

bool StationsController::loading() const {
  return m_loading;
}

QVariantList StationsController::groups() const {
  return m_groups;
}

bool StationsController::stationLoading() const {
  return m_stationLoading;
}

bool StationsController::isStationActive() const {
  return m_stationActive;
}

void StationsController::reportStationSkip() {
  if (!m_stationActive) return;
  // Следующая партия уже запрошена (трек доиграл или был пропущен):
  // повторный skip исказил бы выборку ротора.
  if (m_stationLoading) return;
  const QString id = m_currentStationTrackId;
  if (id.isEmpty()) return;
  const qint64 playedSeconds = m_playerService ? m_playerService->position() / 1000 : 0;
  m_stationService->sendStationFeedback("skip", id, playedSeconds);
  // Трек уже пропущен: если он доиграет до прихода следующей партии,
  // не шлём про него ещё и trackFinished.
  m_stationTrackStarted = false;
}

void StationsController::reportStationLikeChanged(const QString &trackId, bool liked) {
  if (!m_stationActive) return;
  const QString id = trackId.trimmed();
  if (id.isEmpty()) return;
  m_stationService->sendStationFeedback(liked ? "like" : "unlike", id, 0);
}

void StationsController::reportStationDislike(const QString &trackId, bool disliked) {
  if (!m_stationActive) return;
  const QString id = trackId.trimmed();
  if (id.isEmpty()) return;
  m_stationService->sendStationFeedback(disliked ? "dislike" : "undislike", id, 0);
}

GenreStationModel *StationsController::tracksModel() const {
  return m_tracksModel;
}

void StationsController::selectStationTrack(int index) {
  if (!m_stationActive) {
    return;
  }

  QueueService *queue = m_playbackController->queueService();

  if (!isStationSource()) {
    return;
  }

  const QList<Track> tracks = m_tracksModel->tracks();

  if (index < 0 || index >= tracks.size()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Некорректный индекс трека станции"));
    return;
  }

  const Track track = tracks.at(index);
  if (track.id.isEmpty()) {
    return;
  }

  // Индексы модели и очереди совпадают: appendTrackBatch добавляет
  // треки в queue и модель в одном порядке. Переходим на выбранный
  // трек в существующей очереди станции, не сбрасывая её —
  // тогда «далее» идёт по трекам станции, а не мимо.
  if (!queue->setCurrentIndex(index)) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Не удалось выбрать трек станции"));
    return;
  }

  m_stationPlaying = true;
  m_currentStationTrackId = track.id;
  m_stationTrackStarted = false;
  m_stationNeedsResume = false;

  emit statusChanged(m_trackWave ? QCoreApplication::translate("YaMusic", "Выбран трек волны: %1").arg(track.title)
                                 : QCoreApplication::translate("YaMusic", "Выбран трек станции: %1").arg(track.title));
  m_playbackController->playTrack(track);
}
