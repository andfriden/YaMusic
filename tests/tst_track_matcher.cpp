#include "../src/Import/TrackSimilarity.h"

#include <QtTest>

// Сопоставление трека из внешнего плейлиста с кандидатом из поиска
// Яндекс Музыки: нормализация строк, вес названия, исполнителя и длительности.
class TrackSimilarityTest : public QObject {
  Q_OBJECT

private slots:
  void normalize_data();
  void normalize();

  void exactMatchIsConfident();
  void featuringAndBracketsDoNotBreakMatch();
  void durationDisambiguates();
  void differentSongIsNotConfident();
  void unavailableCandidateIsRejected();
};

namespace {

ImportedTrack imported(const QString &artist, const QString &title, int durationMs) {
  ImportedTrack track;
  track.artist = artist;
  track.title = title;
  track.durationMs = durationMs;
  return track;
}

Track candidate(const QString &id, const QString &artist, const QString &title, int durationMs) {
  Track track;
  track.id = id;
  track.title = title;

  Artist a;
  a.name = artist;
  track.artists.append(a);

  track.durationMs = durationMs;
  return track;
}

} // namespace

void TrackSimilarityTest::normalize_data() {
  QTest::addColumn<QString>("input");
  QTest::addColumn<QString>("expected");

  QTest::newRow("регистр и пробелы") << QStringLiteral("  Blinding  LIGHTS ") << QStringLiteral(
      "blinding lights");
  QTest::newRow("ё") << QStringLiteral("Всё идёт по плану") << QStringLiteral("все идет по плану");
  QTest::newRow("скобки") << QStringLiteral("Song (Remastered 2011)") << QStringLiteral("song");
  QTest::newRow("feat") << QStringLiteral("Song feat. Someone") << QStringLiteral("song");
  QTest::newRow("пунктуация") << QStringLiteral("Don't Stop, Me Now!") << QStringLiteral(
      "dont stop me now");
}

void TrackSimilarityTest::normalize() {
  QFETCH(QString, input);
  QFETCH(QString, expected);

  QCOMPARE(TrackSimilarity::normalize(input), expected);
}

void TrackSimilarityTest::exactMatchIsConfident() {
  const int score = TrackSimilarity::score(
      imported(QStringLiteral("The Weeknd"), QStringLiteral("Blinding Lights"), 200000),
      candidate(QStringLiteral("1"), QStringLiteral("The Weeknd"),
                QStringLiteral("Blinding Lights"), 200400));

  QVERIFY2(score >= TrackSimilarity::ConfidentScore, qPrintable(QString::number(score)));
}

void TrackSimilarityTest::featuringAndBracketsDoNotBreakMatch() {
  const int score = TrackSimilarity::score(
      imported(QStringLiteral("Daft Punk, Pharrell Williams"),
               QStringLiteral("Get Lucky (feat. Pharrell Williams) [Radio Edit]"), 248000),
      candidate(QStringLiteral("2"), QStringLiteral("Daft Punk"),
                QStringLiteral("Get Lucky (feat. Pharrell Williams)"), 248000));

  QVERIFY2(score >= TrackSimilarity::ConfidentScore, qPrintable(QString::number(score)));
}

void TrackSimilarityTest::durationDisambiguates() {
  const ImportedTrack source = imported(QStringLiteral("Nirvana"), QStringLiteral("Lithium"),
                                        256000);

  const int sameSong = TrackSimilarity::score(
      source, candidate(QStringLiteral("3"), QStringLiteral("Nirvana"), QStringLiteral("Lithium"),
                        257000));
  const int otherVersion = TrackSimilarity::score(
      source, candidate(QStringLiteral("4"), QStringLiteral("Nirvana"), QStringLiteral("Lithium"),
                        425000));

  QVERIFY(sameSong > otherVersion);
}

void TrackSimilarityTest::differentSongIsNotConfident() {
  const int score = TrackSimilarity::score(
      imported(QStringLiteral("Nirvana"), QStringLiteral("Lithium"), 256000),
      candidate(QStringLiteral("5"), QStringLiteral("Nirvana"), QStringLiteral("Come as You Are"),
                219000));

  QVERIFY2(score < TrackSimilarity::ConfidentScore, qPrintable(QString::number(score)));
}

void TrackSimilarityTest::unavailableCandidateIsRejected() {
  Track track = candidate(QStringLiteral("6"), QStringLiteral("Nirvana"), QStringLiteral("Lithium"),
                          256000);
  track.available = false;

  QCOMPARE(TrackSimilarity::score(imported(QStringLiteral("Nirvana"), QStringLiteral("Lithium"),
                                           256000),
                                  track),
           0);
}

QTEST_APPLESS_MAIN(TrackSimilarityTest)

#include "tst_track_matcher.moc"
