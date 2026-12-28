#include "../Player/PlayerService.h"
#include <QCoreApplication>
#include "../Queue/QueueService.h"
#include "AppController.h"

void AppController::play() {
  m_playbackController->resume();
}

void AppController::pause() {
  m_playbackController->pause();
}

void AppController::stop() {
  m_playbackController->stop();
}

void AppController::next() {
  const bool stationActive = m_stationsController->isStationActive() &&
                             m_stationsController->isStationSource();

  // Пропуск текущего трека станции (если играет станция) — фидбек ротора.
  if (stationActive) {
    m_stationsController->reportStationSkip();
  }

  // В «Моей волне» пропуск только сообщает ротору о skip: играет
  // следующий трек уже загруженной партии, список не пересобирается.
  const bool myWaveActive = m_personalController->skipMyWaveTrack();

  if (!m_playbackController->next()) {
    // Очередь волны закончилась — добираем следующую партию.
    if (myWaveActive) {
      m_personalController->handleMyWavePlaybackFinished();
      return;
    }

    // Последний трек загруженной партии станции: кнопка «дальше» должна
    // догрузить следующую партию, как при естественном окончании трека.
    if (stationActive) {
      const bool requested = m_stationsController->requestNextStationBatch();

      // Если запрос не запущен, но станция перестала быть активной
      // (например, у неё не осталось токенов), её сообщение уже показано —
      // не затираем его общим «Следующего трека нет».
      if (requested || !m_stationsController->isStationActive()) {
        return;
      }
    }

    emit statusChanged(QCoreApplication::translate("YaMusic", "Следующего трека нет"));
  }
}

void AppController::previous() {
  if (!m_playbackController->previous()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Предыдущего трека нет"));
  }
}

void AppController::cycleRepeat() {
  m_playbackController->cycleRepeatMode();
}

void AppController::setRepeatMode(int mode) {
  if (mode < QueueService::RepeatOff || mode > QueueService::RepeatOne) {
    return;
  }

  m_playbackController->setRepeatMode(static_cast<QueueService::RepeatMode>(mode));
}

void AppController::toggleShuffle() {
  m_playbackController->toggleShuffle();
}

void AppController::setShuffle(bool enabled) {
  m_playbackController->setShuffleEnabled(enabled);
}

void AppController::seek(qint64 position) {
  m_playbackController->seek(position);
}