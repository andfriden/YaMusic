#include "SleepTimerController.h"

#include <QtGlobal>
#include <algorithm>
#include <chrono>
#include <utility>

namespace {

// Монотонные часы процесса: системное время может уйти вперёд или назад,
// а срок таймера сна от этого зависеть не должен.
qint64 monotonicMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(
             std::chrono::steady_clock::now().time_since_epoch())
      .count();
}

} // namespace

SleepTimerController::SleepTimerController(QObject *parent) : QObject(parent) {
  // Тикаем раз в секунду только ради обратного отсчёта в интерфейсе.
  m_tickTimer.setInterval(1000);
  connect(&m_tickTimer, &QTimer::timeout, this, &SleepTimerController::updateRemaining);

  // Останавливаем воспроизведение отдельным таймером на точный срок:
  // секундный тик мог бы опоздать почти на секунду.
  m_expiryTimer.setSingleShot(true);
  connect(&m_expiryTimer, &QTimer::timeout, this, &SleepTimerController::expire);
}

void SleepTimerController::setTrackRemainingProvider(RemainingProvider provider) {
  m_remaining = std::move(provider);
}

bool SleepTimerController::isActive() const {
  return m_active;
}

int SleepTimerController::selectedMinutes() const {
  return m_selectedMinutes;
}

qint64 SleepTimerController::remainingMs() const {
  if (!m_active) return 0;

  return qMax<qint64>(0, m_deadlineMs - monotonicMs());
}

int SleepTimerController::remainingSeconds() const {
  // Округляем вверх: пока на часах «1 секунда», ждать действительно секунду.
  return static_cast<int>((remainingMs() + 999) / 1000);
}

QString SleepTimerController::remainingText() const {
  if (!m_active) return {};

  const int total = remainingSeconds();
  const int hours = total / 3600;
  const int minutes = (total % 3600) / 60;
  const int seconds = total % 60;

  const auto padded = [](int value) {
    return QStringLiteral("%1").arg(value, 2, 10, QLatin1Char('0'));
  };

  if (hours > 0) {
    return QStringLiteral("%1:%2:%3").arg(hours).arg(padded(minutes), padded(seconds));
  }

  return QStringLiteral("%1:%2").arg(minutes).arg(padded(seconds));
}

void SleepTimerController::startMinutes(int minutes) {
  const int bounded = qBound(1, minutes, kMaxMinutes);

  startWithTimeout(static_cast<qint64>(bounded) * 60 * 1000, bounded);
}

bool SleepTimerController::startEndOfTrack() {
  if (!m_remaining) return false;

  const qint64 left = m_remaining();

  // Трек уже доиграл или длительность неизвестна — ждать нечего.
  if (left <= 0) return false;

  startWithTimeout(left, 0);

  return true;
}

void SleepTimerController::startWithTimeout(qint64 milliseconds, int selectedMinutes) {
  m_active = true;
  m_selectedMinutes = selectedMinutes;
  m_deadlineMs = monotonicMs() + milliseconds;

  scheduleTimers(milliseconds);

  emit stateChanged();
}

void SleepTimerController::scheduleTimers(qint64 milliseconds) {
  m_tickTimer.start();
  m_expiryTimer.start(static_cast<int>(std::clamp<qint64>(milliseconds, 0, 24 * 60 * 60 * 1000)));
}

void SleepTimerController::updateRemaining() {
  if (!m_active) return;

  // Страховка на случай, если точный таймер сработал не вовремя.
  if (remainingMs() <= 0) {
    expire();
    return;
  }

  emit stateChanged();
}

void SleepTimerController::expire() {
  m_tickTimer.stop();
  m_expiryTimer.stop();

  m_active = false;
  m_selectedMinutes = -1;
  m_deadlineMs = 0;

  emit stateChanged();
  emit sleepRequested();
}

void SleepTimerController::stop() {
  if (!m_active) return;

  m_tickTimer.stop();
  m_expiryTimer.stop();

  m_active = false;
  m_selectedMinutes = -1;
  m_deadlineMs = 0;

  emit stateChanged();
}
