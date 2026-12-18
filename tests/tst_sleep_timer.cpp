#include "../src/Core/SleepTimerController.h"

#include <QSignalSpy>
#include <QtTest>

// Таймер сна не связан с плеером: по истечении срока он только сообщает
// sleepRequested(), а паузу ставит AppController. Поэтому таймер можно
// проверить без звукового устройства.
class SleepTimerTest : public QObject {
  Q_OBJECT

private slots:
  void startsInactive();
  void startMinutesSetsRemaining();
  void startMinutesClampsRange();
  void stopResetsState();
  void endOfTrackWithoutProviderFails();
  void endOfTrackWithUnknownDurationFails();
  void endOfTrackRequestsSleepInTime();
  void restartReplacesDeadline();
};

void SleepTimerTest::startsInactive() {
  SleepTimerController timer;

  QVERIFY(!timer.isActive());
  QCOMPARE(timer.remainingSeconds(), 0);
  QCOMPARE(timer.selectedMinutes(), -1);
  QVERIFY(timer.remainingText().isEmpty());
}

void SleepTimerTest::startMinutesSetsRemaining() {
  SleepTimerController timer;

  timer.startMinutes(15);

  QVERIFY(timer.isActive());
  QCOMPARE(timer.selectedMinutes(), 15);
  // Отсчёт округляется вверх, поэтому ровно 900 секунд или на секунду меньше.
  QVERIFY(timer.remainingSeconds() >= 899);
  QVERIFY(timer.remainingSeconds() <= 900);
  QVERIFY(!timer.remainingText().isEmpty());
}

void SleepTimerTest::startMinutesClampsRange() {
  SleepTimerController timer;

  timer.startMinutes(0);
  QCOMPARE(timer.selectedMinutes(), 1);

  timer.startMinutes(5000);
  QCOMPARE(timer.selectedMinutes(), 600);
}

void SleepTimerTest::stopResetsState() {
  SleepTimerController timer;
  QSignalSpy stateSpy(&timer, &SleepTimerController::stateChanged);

  timer.startMinutes(30);
  stateSpy.clear();

  timer.stop();

  QVERIFY(!timer.isActive());
  QCOMPARE(timer.selectedMinutes(), -1);
  QCOMPARE(timer.remainingSeconds(), 0);
  QCOMPARE(stateSpy.count(), 1);

  // Повторная остановка ничего не рассылает.
  timer.stop();
  QCOMPARE(stateSpy.count(), 1);
}

void SleepTimerTest::endOfTrackWithoutProviderFails() {
  SleepTimerController timer;

  QVERIFY(!timer.startEndOfTrack());
  QVERIFY(!timer.isActive());
}

void SleepTimerTest::endOfTrackWithUnknownDurationFails() {
  SleepTimerController timer;
  timer.setTrackRemainingProvider([]() { return qint64(-1); });

  QVERIFY(!timer.startEndOfTrack());
  QVERIFY(!timer.isActive());
}

void SleepTimerTest::endOfTrackRequestsSleepInTime() {
  SleepTimerController timer;
  QSignalSpy sleepSpy(&timer, &SleepTimerController::sleepRequested);

  // Вместо реального трека — короткий остаток: проверяем сам срок, не звук.
  timer.setTrackRemainingProvider([]() { return qint64(200); });

  QVERIFY(timer.startEndOfTrack());
  QVERIFY(timer.isActive());
  QCOMPARE(timer.selectedMinutes(), 0);

  QVERIFY(sleepSpy.wait(3000));
  QCOMPARE(sleepSpy.count(), 1);
  QVERIFY(!timer.isActive());
  QCOMPARE(timer.selectedMinutes(), -1);
}

void SleepTimerTest::restartReplacesDeadline() {
  SleepTimerController timer;

  timer.startMinutes(15);
  const int shortRemaining = timer.remainingSeconds();

  timer.startMinutes(90);

  QVERIFY(timer.remainingSeconds() > shortRemaining);
  QCOMPARE(timer.selectedMinutes(), 90);
}

QTEST_GUILESS_MAIN(SleepTimerTest)

#include "tst_sleep_timer.moc"
