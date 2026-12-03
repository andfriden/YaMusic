#include "../src/Player/CrossfadePolicy.h"

#include <QtTest>

// Когда можно сшивать треки и когда пора готовить/начинать переход.
class CrossfadePolicyTest : public QObject {
  Q_OBJECT

private slots:
  void disabledWithoutFade();
  void shortTracksAreSkipped();
  void prepareStartsWithNetworkLead();
  void startBeginsAtFadeBoundary();
  void invalidDurations();
};

void CrossfadePolicyTest::disabledWithoutFade() {
  QVERIFY(!Playback::isCrossfadePossible(200000, 0));
  QVERIFY(!Playback::isCrossfadePrepareDue(199000, 200000, 0));
  QVERIFY(!Playback::isCrossfadeStartDue(199000, 200000, 0));
}

void CrossfadePolicyTest::shortTracksAreSkipped() {
  QVERIFY(!Playback::isCrossfadePossible(5000, 3000));
  QVERIFY(!Playback::isCrossfadePossible(5000, 5000));
  QVERIFY(Playback::isCrossfadePossible(6000, 3000));
}

void CrossfadePolicyTest::prepareStartsWithNetworkLead() {
  const qint64 duration = 200000;
  const int fade = 3000;
  const qint64 boundary = duration - fade - Playback::kCrossfadeLeadMs;

  QVERIFY(!Playback::isCrossfadePrepareDue(boundary - 1, duration, fade));
  QVERIFY(Playback::isCrossfadePrepareDue(boundary, duration, fade));
  QVERIFY(Playback::isCrossfadePrepareDue(boundary + 1000, duration, fade));
}

void CrossfadePolicyTest::startBeginsAtFadeBoundary() {
  const qint64 duration = 200000;
  const int fade = 3000;
  const qint64 boundary = duration - fade;

  QVERIFY(!Playback::isCrossfadeStartDue(boundary - 1, duration, fade));
  QVERIFY(Playback::isCrossfadeStartDue(boundary, duration, fade));
  QVERIFY(Playback::isCrossfadeStartDue(duration, duration, fade));
}

void CrossfadePolicyTest::invalidDurations() {
  QVERIFY(!Playback::isCrossfadePossible(0, 3000));
  QVERIFY(!Playback::isCrossfadePrepareDue(-1, 200000, 3000));
  QVERIFY(!Playback::isCrossfadeStartDue(0, 0, 3000));
  QVERIFY(!Playback::isCrossfadeStartDue(1000, -1, 3000));
}

QTEST_GUILESS_MAIN(CrossfadePolicyTest)

#include "tst_crossfade_policy.moc"
