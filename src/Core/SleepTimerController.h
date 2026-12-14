#pragma once

#include <QObject>
#include <QString>
#include <QTimer>
#include <functional>

// Таймер сна: через выбранное время останавливает воспроизведение.
//
// О плеере контроллер ничего не знает. Когда срок выходит, он лишь
// сообщает сигналом sleepRequested(), а паузу ставит AppController.
// Благодаря этому таймер проверяется тестом без звукового устройства.
class SleepTimerController : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool active READ isActive NOTIFY stateChanged)

  // Сколько осталось до остановки, в секундах. Ноль, когда таймер выключен.
  Q_PROPERTY(int remainingSeconds READ remainingSeconds NOTIFY stateChanged)

  // Выбранный срок в минутах: 0 — «до конца трека», -1 — таймер выключен.
  Q_PROPERTY(int selectedMinutes READ selectedMinutes NOTIFY stateChanged)

  // Готовый обратный отсчёт для подписи: «14:59» или пустая строка.
  Q_PROPERTY(QString remainingText READ remainingText NOTIFY stateChanged)

public:
  explicit SleepTimerController(QObject *parent = nullptr);

  // Сколько миллисекунд осталось до конца текущего трека; -1 — неизвестно.
  // Источник данных ставит AppController: у контроллера нет ссылки на плеер.
  using RemainingProvider = std::function<qint64()>;

  void setTrackRemainingProvider(RemainingProvider provider);

  bool isActive() const;
  int remainingSeconds() const;
  int selectedMinutes() const;
  QString remainingText() const;

  // Запускает таймер на minutes минут. Повторный вызов заменяет прежний срок.
  Q_INVOKABLE void startMinutes(int minutes);

  // Останавливает воспроизведение в конце текущего трека. Возвращает false,
  // если длительность трека неизвестна и ждать нечего.
  Q_INVOKABLE bool startEndOfTrack();

  Q_INVOKABLE void stop();

signals:
  void stateChanged();

  // Срок вышел: пора ставить паузу.
  void sleepRequested();

private:
  // Больше десяти часов таймер сна не ставят, а на огромных сроках
  // QTimer переполняется.
  static constexpr int kMaxMinutes = 600;

  void startWithTimeout(qint64 milliseconds, int selectedMinutes);
  void scheduleTimers(qint64 milliseconds);
  void updateRemaining();
  void expire();

  qint64 remainingMs() const;

  RemainingProvider m_remaining;

  QTimer m_tickTimer;
  QTimer m_expiryTimer;

  bool m_active = false;
  int m_selectedMinutes = -1;

  // Момент окончания по монотонным часам: перевод системного времени
  // срок не сдвигает.
  qint64 m_deadlineMs = 0;
};
