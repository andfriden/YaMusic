#include "../src/Yandex/Catalog/LyricsParser.h"

#include <QtTest>

// Разбор LRC: тайминги, доли секунды, строки без времени и мусор.
class LyricsParserTest : public QObject {
  Q_OBJECT

private slots:
  void parsesTimestamps();
  void padsFraction();
  void keepsPlainLines();
  void ignoresMalformedLines();
  void skipsEmptyLyricText();
  void handlesEmptyInput();
};

void LyricsParserTest::parsesTimestamps() {
  const TrackSupplementary parsed = Lyrics::parseLrc(
      QStringLiteral("[00:12.34]Первая\n[01:02.50]Вторая"));

  QCOMPARE(parsed.lines.size(), 2);
  QCOMPARE(parsed.lines.at(0).timestampMs, qint64(12340));
  QCOMPARE(parsed.lines.at(0).text, QStringLiteral("Первая"));
  QCOMPARE(parsed.lines.at(1).timestampMs, qint64(62500));
  QCOMPARE(parsed.lines.at(1).text, QStringLiteral("Вторая"));
  QCOMPARE(parsed.fullText, QStringLiteral("Первая\nВторая"));
}

void LyricsParserTest::padsFraction() {
  const TrackSupplementary parsed =
      Lyrics::parseLrc(QStringLiteral("[00:05.7]Строка"));

  QCOMPARE(parsed.lines.size(), 1);
  QCOMPARE(parsed.lines.at(0).timestampMs, qint64(5700));
}

void LyricsParserTest::keepsPlainLines() {
  const TrackSupplementary parsed =
      Lyrics::parseLrc(QStringLiteral("Просто текст\n\nЕщё строка"));

  QVERIFY(parsed.lines.isEmpty());
  QCOMPARE(parsed.fullText, QStringLiteral("Просто текст\nЕщё строка"));
}

void LyricsParserTest::ignoresMalformedLines() {
  const TrackSupplementary parsed =
      Lyrics::parseLrc(QStringLiteral("[bad]мусор\n[99:99.99]Тоже строка"));

  QCOMPARE(parsed.lines.size(), 1);
  QCOMPARE(parsed.lines.at(0).text, QStringLiteral("Тоже строка"));
  QVERIFY(!parsed.fullText.contains(QStringLiteral("мусор")));
}

void LyricsParserTest::skipsEmptyLyricText() {
  const TrackSupplementary parsed =
      Lyrics::parseLrc(QStringLiteral("[00:01.00]\n[00:02.00]Текст"));

  QCOMPARE(parsed.lines.size(), 1);
  QCOMPARE(parsed.lines.at(0).text, QStringLiteral("Текст"));
}

void LyricsParserTest::handlesEmptyInput() {
  const TrackSupplementary parsed = Lyrics::parseLrc(QString());

  QVERIFY(parsed.lines.isEmpty());
  QVERIFY(parsed.fullText.isEmpty());
}

QTEST_GUILESS_MAIN(LyricsParserTest)

#include "tst_lyrics_parser.moc"
