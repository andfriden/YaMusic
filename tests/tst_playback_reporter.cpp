#include "../src/Playback/PlaybackReporter.h"

#include <QtTest>

// Правила отчёта о прослушивании: порог, полное прослушивание,
// контекст источника и однократная отправка.
class PlaybackReporterTest : public QObject {
  Q_OBJECT

private slots:
  void rejectsEarlySkip();
  void reportsAfterThreshold();
  void reportsFinishedTrack();
  void mapsPlaylistContext();
  void reportsOnlyOnce();
  void requiresUid();

private:
  static Track makeTrack();
  static void prepare(PlaybackReporter &reporter);
};

Track PlaybackReporterTest::makeTrack() {
  Track track;
  track.id = QStringLiteral("track-1");
  Album album;
  album.id = QStringLiteral("album-1");
  track.albums.append(album);
  return track;
}

void PlaybackReporterTest::prepare(PlaybackReporter &reporter) {
  reporter.setUidProvider([]() { return QStringLiteral("42"); });
  reporter.begin();
}

void PlaybackReporterTest::rejectsEarlySkip() {
  PlaybackReporter reporter;
  prepare(reporter);

  QVERIFY(!reporter.build(makeTrack(), QStringLiteral("skip"), QStringLiteral("playlist"),
                          QStringLiteral("1:2"), 5000, 200000, QString())
               .has_value());
}

void PlaybackReporterTest::reportsAfterThreshold() {
  PlaybackReporter reporter;
  prepare(reporter);

  const auto report = reporter.build(makeTrack(), QStringLiteral("skip"),
                                     QStringLiteral("playlist"), QStringLiteral("1:2"),
                                     15000, 200000, QStringLiteral("Динамик"));
  QVERIFY(report.has_value());
  QCOMPARE(report->totalPlayedSeconds, 15.0);
  QCOMPARE(report->endPositionSeconds, 15.0);
  QCOMPARE(report->trackLengthSeconds, 200.0);
  QCOMPARE(report->changeReason, QStringLiteral("skip"));
  QCOMPARE(report->albumId, QStringLiteral("album-1"));
  QCOMPARE(report->audioOutputName, QStringLiteral("Динамик"));
}

void PlaybackReporterTest::reportsFinishedTrack() {
  PlaybackReporter reporter;
  prepare(reporter);

  const auto report = reporter.build(makeTrack(), QStringLiteral("finish"),
                                     QStringLiteral("album"), QStringLiteral("album-1"),
                                     200000, 200000, QString());
  QVERIFY(report.has_value());
  QCOMPARE(report->totalPlayedSeconds, 200.0);
  QCOMPARE(report->endPositionSeconds, 200.0);
  QCOMPARE(report->context, QStringLiteral("album"));
}

void PlaybackReporterTest::mapsPlaylistContext() {
  PlaybackReporter reporter;
  prepare(reporter);

  const auto report = reporter.build(makeTrack(), QStringLiteral("finish"),
                                     QStringLiteral("playlist"), QStringLiteral("7:1005"),
                                     200000, 200000, QString());
  QVERIFY(report.has_value());
  QCOMPARE(report->context, QStringLiteral("playlist"));
  QCOMPARE(report->contextItem, QStringLiteral("7:1005"));
  QCOMPARE(report->playlistId, QStringLiteral("7:1005"));
}

void PlaybackReporterTest::reportsOnlyOnce() {
  PlaybackReporter reporter;
  prepare(reporter);

  QVERIFY(reporter.build(makeTrack(), QStringLiteral("finish"), QStringLiteral("album"),
                         QString(), 200000, 200000, QString())
              .has_value());
  QVERIFY(!reporter.build(makeTrack(), QStringLiteral("skip"), QStringLiteral("album"),
                          QString(), 200000, 200000, QString())
               .has_value());
}

void PlaybackReporterTest::requiresUid() {
  PlaybackReporter reporter;
  reporter.begin();

  QVERIFY(!reporter.build(makeTrack(), QStringLiteral("finish"), QStringLiteral("album"),
                          QString(), 200000, 200000, QString())
               .has_value());
}

QTEST_GUILESS_MAIN(PlaybackReporterTest)

#include "tst_playback_reporter.moc"
