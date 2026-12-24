#include "../Playback/PlaybackController.h"
#include <QClipboard>
#include <QCoreApplication>
#include <QGuiApplication>
#include <QSet>
#include <QTimer>
#include "../Player/PlayerService.h"
#include "../Queue/QueueService.h"
#include "../Yandex/Personal/YandexPersonal.h"
#include "PersonalController.h"

void PersonalController::connectMyWave() {
  connect(m_yandexPersonal, &YandexPersonal::myWaveReceived, this,
          [this](const QList<Track> &tracks, const QString &batchId) {
            handleMyWaveReceived(tracks, batchId);
          });

  connect(m_yandexPersonal, &YandexPersonal::errorOccurred, this, [this](const QString &message) {
    const bool discarded = m_discardMyWaveReply;
    m_discardMyWaveReply = false;
    m_loadingMyWave = false;
    m_loadingMoreMyWave = false;
    m_replaceMyWaveQueue = false;
    emit loadingMyWaveChanged();
    emit loadingMoreMyWaveChanged();
    if (discarded) {
      if (m_myWaveQueueActive && m_waitingForMoreMyWave) loadMoreMyWave();
      return;
    }
    m_waitingForMoreMyWave = false;
    emit statusChanged(message);
  });

  connect(m_yandexPersonal, &YandexPersonal::waveLiked, this, [this](bool liked) {
    emit statusChanged(liked
                           ? QCoreApplication::translate("YaMusic", "Волна добавлена в коллекцию")
                           : QCoreApplication::translate("YaMusic", "Волна убрана из коллекции"));
  });

  connect(m_yandexPersonal, &YandexPersonal::waveShared, this, [this](const QString &url) {
    QGuiApplication::clipboard()->setText(url);
    emit statusChanged(QCoreApplication::translate("YaMusic", "Ссылка на волну скопирована: %1").arg(url));
  });
}

bool PersonalController::hasForeignQueue() const {
  QueueService *queue = m_playbackController->queueService();

  if (queue == nullptr) return false;
  if (queue->sourceType() == QStringLiteral("myWave")) return false;

  return queue->count() > 0 || !queue->sourceType().isEmpty();
}

void PersonalController::loadMyWave() {
  if (m_loadingMyWave || m_loadingMoreMyWave) {
    return;
  }

  // Загрузка списка «Моей волны» не должна забирать очередь у активной
  // станции или другого источника: очередь переключится только при явном
  // запуске трека волны.
  QueueService *queue = m_playbackController->queueService();
  const bool foreignQueue = hasForeignQueue();

  // Пока звучит волна, не сбрасываем привязку треков к партиям до ответа:
  // иначе фидбек по ещё играющему треку потеряет batchId. Новый список
  // всё равно перезапишет привязки в installMyWaveBatch().
  const bool keepBatchMapping =
      queue != nullptr && queue->sourceType() == QStringLiteral("myWave");

  m_myWavePast.clear();
  m_myWaveFuture.clear();
  if (!keepBatchMapping) {
    m_myWaveBatchId.clear();
    m_myWaveTrackBatches.clear();
  }
  m_discardMyWaveReply = false;
  m_pendingMyWaveTracks.clear();
  m_pendingMyWaveBatchId.clear();
  m_myWaveQueueActive = !foreignQueue;
  m_waitingForMoreMyWave = false;
  m_currentMyWaveTrackId.clear();
  m_myWaveTrackStarted = false;
  m_replaceMyWaveQueue = false;
  m_loadingMyWave = true;
  emit loadingMyWaveChanged();
  m_myWaveModel->clear();
  // Новая сессия волны: недавно сыгранное больше не ограничение.
  m_recentMyWaveTrackIds.clear();
  m_recentMyWaveOrder.clear();

  emit statusChanged(QCoreApplication::translate("YaMusic", "Загрузка моей волны..."));
  m_yandexPersonal->loadMyWave();
}

void PersonalController::likeMyWave(bool liked) {
  m_yandexPersonal->likeWave(liked);
}

void PersonalController::shareMyWave() {
  m_yandexPersonal->shareWave();
}

void PersonalController::loadMoreMyWave() {
  if (!m_myWaveQueueActive || m_loadingMyWave || m_loadingMoreMyWave
      || !m_pendingMyWaveTracks.isEmpty() || !m_myWaveFuture.isEmpty()) {
    return;
  }

  const Track lastTrack = m_myWaveModel->lastTrack();

  if (lastTrack.id.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Нет трека для продолжения My Wave"));
    return;
  }

  m_discardMyWaveReply = false;
  m_loadingMoreMyWave = true;
  emit loadingMoreMyWaveChanged();
  emit statusChanged(QCoreApplication::translate("YaMusic", "Загрузка следующей части моей волны..."));
  m_yandexPersonal->loadMoreMyWave(lastTrack.id);
}

void PersonalController::handleMyWaveReceived(const QList<Track> &tracks, const QString &batchId) {
  const bool isMoreBatch = m_loadingMoreMyWave;
  const bool replaceNow = m_replaceMyWaveQueue;
  const bool discarded = m_discardMyWaveReply;
  m_loadingMyWave = false;
  m_loadingMoreMyWave = false;
  m_replaceMyWaveQueue = false;
  m_discardMyWaveReply = false;
  emit loadingMyWaveChanged();
  emit loadingMoreMyWaveChanged();

  // Если очередь занята другим источником или волна деактивирована, ответ
  // не должен её менять: обновляем только список в модели, чтобы вкладка
  // «Моя волна» показывала актуальные треки.
  const bool foreignQueue = hasForeignQueue();
  const bool modelOnly = foreignQueue || !m_myWaveQueueActive;

  if (discarded && !modelOnly) {
    // Пока старый запрос завершался, сохранённая партия могла уже доиграть.
    if (m_myWaveQueueActive && m_waitingForMoreMyWave) loadMoreMyWave();
    return;
  }

  QList<Track> validTracks;
  QList<Track> freshTracks;
  QSet<QString> ids;
  for (const Track &track : tracks) {
    if (track.id.isEmpty() || ids.contains(track.id)) continue;
    ids.insert(track.id);
    validTracks.append(track);
    if (!m_recentMyWaveTrackIds.contains(track.id)) freshTracks.append(track);
  }

  if (validTracks.isEmpty()) {
    m_waitingForMoreMyWave = false;
    emit statusChanged(isMoreBatch
                           ? QCoreApplication::translate("YaMusic", "Моя волна вернула пустую следующую партию")
                           : QCoreApplication::translate("YaMusic", "Моя волна вернула пустую партию"));
    return;
  }

  // Не обрываем волну, если ротор вернул только недавно сыгранные треки.
  const QList<Track> batch = isMoreBatch && !freshTracks.isEmpty() ? freshTracks : validTracks;

  if (modelOnly) {
    // Очередь не трогаем: ответ мог прийти после переключения на станцию,
    // плейлист или после деактивации волны. Модель при этом обновляем,
    // чтобы пользователь не потерял свежий список треков.
    const QString trimmedBatchId = batchId.trimmed();

    if (!isMoreBatch || replaceNow) {
      m_myWaveModel->setTracks(batch);
      m_myWaveBatchId = trimmedBatchId;
      m_myWaveTrackBatches.clear();
    } else {
      m_myWaveModel->appendTracks(batch);
      if (!trimmedBatchId.isEmpty()) m_myWaveBatchId = trimmedBatchId;
    }

    // Сохраняем привязку треков к партии ротора: если пользователь позже
    // явно выберет трек волны, фидбек trackStarted/skip/trackFinished
    // должен уйти с правильным batchId.
    if (!trimmedBatchId.isEmpty()) {
      for (const Track &track : batch) {
        m_myWaveTrackBatches.insert(track.id, trimmedBatchId);
      }
    }

    m_myWaveQueueActive = false;
    m_waitingForMoreMyWave = false;
    m_pendingMyWaveTracks.clear();
    m_pendingMyWaveBatchId.clear();
    return;
  }

  if (!isMoreBatch || replaceNow) {
    if (replaceNow) {
      saveMyWaveHistory(true);
      m_myWaveFuture.clear();
    }
    installMyWaveBatch(batch, batchId, replaceNow);
    return;
  }

  // Не меняем текущую очередь при раннем запросе следующей партии.
  m_pendingMyWaveTracks = batch;
  m_pendingMyWaveBatchId = batchId.trimmed();
  playPendingMyWaveBatch();
}

void PersonalController::installMyWaveBatch(const QList<Track> &tracks,
                                            const QString &batchId, bool startPlayback) {
  m_myWaveQueueActive = true;
  m_waitingForMoreMyWave = false;
  m_pendingMyWaveTracks.clear();
  m_pendingMyWaveBatchId.clear();
  m_currentMyWaveTrackId.clear();
  m_myWaveTrackStarted = false;
  m_myWaveTrackBatches.clear();
  const QString trimmedBatchId = batchId.trimmed();
  m_myWaveBatchId = trimmedBatchId;
  for (const Track &track : tracks) {
    if (!trimmedBatchId.isEmpty()) m_myWaveTrackBatches.insert(track.id, trimmedBatchId);
  }

  // Модель и очередь хранят только одну партию, независимо от её размера.
  m_myWaveModel->setTracks(tracks);
  QueueService *queue = m_playbackController->queueService();
  queue->clear();
  queue->addTracks(tracks);
  queue->setSource(QCoreApplication::translate("YaMusic", "Моя волна"), "myWave", QStringLiteral("user:onyourwave"));
  emit statusChanged(QCoreApplication::translate("YaMusic", "Моя волна: %1 треков")
                         .arg(m_myWaveModel->count()));

  if (!startPlayback) return;
  // addTracks учитывает shuffle: играем именно первый трек готовой очереди.
  if (!queue->setCurrentIndex(0)) return;
  const Track firstTrack = queue->currentTrack();
  if (firstTrack.id.isEmpty()) return;
  m_currentMyWaveTrackId = firstTrack.id;
  markMyWaveTrackPlayed(firstTrack.id);
  m_playbackController->playTrack(firstTrack);
}

void PersonalController::playPendingMyWaveBatch() {
  if (!m_myWaveQueueActive || !m_waitingForMoreMyWave || m_pendingMyWaveTracks.isEmpty()
      || !m_myWaveFuture.isEmpty())
    return;
  // Копируем: installMyWaveBatch очищает отложенную партию.
  const QList<Track> tracks = m_pendingMyWaveTracks;
  const QString batchId = m_pendingMyWaveBatchId;
  saveMyWaveHistory();
  installMyWaveBatch(tracks, batchId, true);
}

void PersonalController::saveMyWaveHistory(bool keepOnlyPlayedPrefix) {
  QueueService *queue = m_playbackController->queueService();
  if (queue->sourceType() != QStringLiteral("myWave")) return;
  QList<Track> tracks = queue->tracks();
  if (keepOnlyPlayedPrefix) tracks = tracks.mid(0, queue->currentIndex() + 1);
  if (tracks.isEmpty()) return;
  m_myWavePast.append({tracks, m_myWaveBatchId});
  trimMyWaveHistory(kMyWaveHistoryLimit);
}

void PersonalController::trimMyWaveHistory(int limit) {
  int count = 0;
  for (const MyWaveBatch &batch : m_myWavePast) count += batch.tracks.size();
  while (count > limit && !m_myWavePast.isEmpty()) {
    const int remove = qMin(count - limit, int(m_myWavePast.first().tracks.size()));
    m_myWavePast.first().tracks.remove(0, remove);
    count -= remove;
    if (m_myWavePast.first().tracks.isEmpty()) m_myWavePast.removeFirst();
  }
}

void PersonalController::restoreMyWaveBatch(const QList<Track> &tracks,
                                            const QString &batchId, int index) {
  m_waitingForMoreMyWave = false;
  m_currentMyWaveTrackId.clear();
  m_myWaveTrackStarted = false;
  m_myWaveBatchId = batchId;
  m_myWaveTrackBatches.clear();
  for (const Track &track : tracks) m_myWaveTrackBatches.insert(track.id, batchId);
  m_myWaveModel->setTracks(tracks);
  QueueService *queue = m_playbackController->queueService();
  // История сохраняет фактический порядок, в том числе после shuffle.
  queue->restoreTracks(tracks, index);
  m_currentMyWaveTrackId = queue->currentTrack().id;
  markMyWaveTrackPlayed(m_currentMyWaveTrackId);
  m_playbackController->playTrack(queue->currentTrack());
}

bool PersonalController::restoreMyWaveHistory(bool forward) {
  QueueService *queue = m_playbackController->queueService();
  if (!m_myWaveQueueActive || queue->sourceType() != QStringLiteral("myWave")) return false;
  if (forward ? m_myWaveFuture.isEmpty() : m_myWavePast.isEmpty()) return false;
  stopCurrentMyWaveTrack("skip");
  // Дизлайк относился к прежнему месту истории; его поздний ответ уже не актуален.
  if (m_replaceMyWaveQueue && m_loadingMoreMyWave) m_discardMyWaveReply = true;
  MyWaveBatch target;
  if (forward) {
    saveMyWaveHistory();
    target = m_myWaveFuture.takeFirst();
  } else {
    m_myWaveFuture.prepend({queue->tracks(), m_myWaveBatchId});
    target = m_myWavePast.takeLast();
  }
  restoreMyWaveBatch(target.tracks, target.batchId, forward ? 0 : target.tracks.size() - 1);
  return true;
}

void PersonalController::selectMyWaveTrack(int index) {
  const Track track = m_myWaveModel->trackAt(index);

  if (track.id.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Некорректный трек моей волны"));
    return;
  }

  if (m_replaceMyWaveQueue && m_loadingMoreMyWave) m_discardMyWaveReply = true;

  if (m_myWaveQueueActive && m_myWaveTrackStarted) {
    stopCurrentMyWaveTrack("skip");
  }

  startMyWaveQueue(index);

  if (!m_myWaveQueueActive) {
    return;
  }

  markMyWaveTrackPlayed(track.id);
  emit myWaveTrackSelected(track);
  emit statusChanged(QCoreApplication::translate("YaMusic", "Выбран трек: %1").arg(track.title));
  m_playbackController->playTrack(track);
}

void PersonalController::startMyWaveQueue(int index) {
  QueueService *queue = m_playbackController->queueService();

  const QList<Track> tracks = m_myWaveModel->tracks();

  if (tracks.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Моя волна пока пуста"));
    return;
  }

  if (index < 0 || index >= tracks.size()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Некорректный индекс трека My Wave"));
    return;
  }

  // Выбор карточки не должен уничтожать историю или менять порядок очереди.
  if (!m_myWaveQueueActive || queue->sourceType() != QStringLiteral("myWave")) {
    queue->clear();
    queue->addTracks(tracks);
    queue->setSource(QCoreApplication::translate("YaMusic", "Моя волна"), "myWave",
                     QStringLiteral("user:onyourwave"));
  }

  int queueIndex = -1;
  for (int i = 0; i < queue->count(); ++i) {
    if (queue->trackAt(i).id == tracks.at(index).id) {
      queueIndex = i;
      break;
    }
  }

  if (!queue->setCurrentIndex(queueIndex)) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Не удалось выбрать трек My Wave"));
    return;
  }

  m_myWaveQueueActive = true;
  m_waitingForMoreMyWave = false;
  m_currentMyWaveTrackId = queue->currentTrack().id;
  m_myWaveTrackStarted = false;
}

void PersonalController::handleMyWavePlaybackFinished() {
  if (!m_myWaveQueueActive) {
    return;
  }

  QueueService *queue = m_playbackController->queueService();

  if (queue->hasNext()) {
    queue->next();
    const Track nextTrack = queue->currentTrack();

    if (nextTrack.id.isEmpty()) {
      return;
    }

    m_currentMyWaveTrackId = nextTrack.id;
    m_myWaveTrackStarted = false;
    markMyWaveTrackPlayed(nextTrack.id);
    m_playbackController->playTrack(nextTrack);
    return;
  }

  m_waitingForMoreMyWave = true;
  if (!m_myWaveFuture.isEmpty()) {
    // Сначала завершается feedback старого трека, потом восстанавливается партия.
    QTimer::singleShot(0, this, [this]() {
      if (m_myWaveQueueActive && m_waitingForMoreMyWave) restoreMyWaveHistory(true);
    });
    return;
  }
  if (!m_pendingMyWaveTracks.isEmpty()) {
    // playlistExhausted приходит внутри playbackFinished. Дадим обработчику
    // feedback отправить завершение старого трека с прежним batchId.
    QTimer::singleShot(0, this, [this]() { playPendingMyWaveBatch(); });
    return;
  }
  loadMoreMyWave();
}

QString PersonalController::batchIdForTrack(const QString &trackId) const {
  return m_myWaveTrackBatches.value(trackId);
}

void PersonalController::reportMyWaveDislike(const QString &trackId, bool disliked) {
  if (!m_myWaveQueueActive) {
    return;
  }

  const QString id = trackId.trimmed();

  if (id.isEmpty() || id != m_currentMyWaveTrackId) {
    return;
  }

  sendMyWaveFeedback(disliked ? "dislike" : "undislike", id, 0);

  // Дизлайк пересчитывает последовательность: оставшуюся очередь
  // заменяем свежей партией, как и на пропуске.
  if (disliked && !m_loadingMyWave && !m_loadingMoreMyWave) {
    replaceMyWaveQueue(id);
  }
}

void PersonalController::deactivateMyWave() {
  m_myWavePast.clear();
  m_myWaveFuture.clear();
  m_discardMyWaveReply = m_loadingMyWave || m_loadingMoreMyWave;
  m_pendingMyWaveTracks.clear();
  m_pendingMyWaveBatchId.clear();
  m_myWaveQueueActive = false;
  m_waitingForMoreMyWave = false;
  m_replaceMyWaveQueue = false;
  m_currentMyWaveTrackId.clear();
  m_myWaveTrackStarted = false;
}

bool PersonalController::skipMyWaveTrack() {
  if (!m_myWaveQueueActive) {
    return false;
  }

  // «Далее» принадлежит волне только пока играет её очередь.
  QueueService *queue = m_playbackController->queueService();

  if (queue == nullptr || queue->sourceType() != QStringLiteral("myWave")) {
    return false;
  }

  // Запрос уже в пути: очередь сейчас пересобирается, лишний фидбек
  // исказил бы ответ ротора.
  if (m_loadingMyWave || m_loadingMoreMyWave) {
    return false;
  }

  // Только фидбек: очередь остаётся прежней, следующий трек берётся
  // из уже загруженной партии (обычный переход PlaybackController).
  stopCurrentMyWaveTrack("skip");
  return true;
}

void PersonalController::replaceMyWaveQueue(const QString &fromTrackId) {
  const QString id = fromTrackId.trimmed();

  if (id.isEmpty()) {
    return;
  }

  // Отложенная партия рассчитана до дизлайка и больше не подходит.
  m_pendingMyWaveTracks.clear();
  m_pendingMyWaveBatchId.clear();
  m_replaceMyWaveQueue = true;
  m_discardMyWaveReply = false;
  m_loadingMoreMyWave = true;
  emit loadingMoreMyWaveChanged();
  m_waitingForMoreMyWave = true;
  emit statusChanged(QCoreApplication::translate("YaMusic", "Моя волна: обновление очереди..."));
  m_yandexPersonal->loadMoreMyWave(id);
}

void PersonalController::markMyWaveTrackPlayed(const QString &trackId) {
  const QString id = trackId.trimmed();

  if (id.isEmpty()) {
    return;
  }

  if (m_recentMyWaveTrackIds.contains(id)) {
    m_recentMyWaveOrder.removeAll(id);
  }

  m_recentMyWaveTrackIds.insert(id);
  m_recentMyWaveOrder.append(id);

  while (m_recentMyWaveOrder.size() > kRecentTrackLimit) {
    m_recentMyWaveTrackIds.remove(m_recentMyWaveOrder.takeFirst());
  }
}

void PersonalController::stopCurrentMyWaveTrack(const QString &event) {
  if (m_currentMyWaveTrackId.isEmpty()) {
    return;
  }

  if (!m_myWaveTrackStarted) {
    m_currentMyWaveTrackId.clear();
    return;
  }

  const qint64 playedSeconds = m_playerService->position() / 1000;
  sendMyWaveFeedback(event, m_currentMyWaveTrackId, playedSeconds);
  m_currentMyWaveTrackId.clear();
  m_myWaveTrackStarted = false;
}

void PersonalController::sendMyWaveFeedback(const QString &event, const QString &trackId,
                                            qint64 totalPlayedSeconds) {
  const QString batchId = batchIdForTrack(trackId);

  if (batchId.isEmpty()) {
    return;
  }

  m_yandexPersonal->sendMyWaveFeedback(event, trackId, batchId, totalPlayedSeconds);
}