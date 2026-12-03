#include "../src/Yandex/Personal/PinsParser.h"

#include <QtTest>

// Разбор /pins: типы элементов, цель для навигации и обложка.
class PinsParserTest : public QObject {
  Q_OBJECT

private slots:
  void parsesRootPins();
  void parsesResultPins();
  void mapsEveryType();
  void skipsUnknownAndEmpty();
  void coverFallsBackToBackground();
};

namespace {

QJsonObject parseObject(const QByteArray &json) {
  return QJsonDocument::fromJson(json).object();
}

} // namespace

void PinsParserTest::parsesRootPins() {
  const QJsonObject root = parseObject(R"({
    "pins": [
      {"type": "album_item", "data": {"id": "42", "title": "Альбом"}}
    ]
  })");

  const QList<PinItem> pins = parsePins(root);

  QCOMPARE(pins.size(), 1);
  QCOMPARE(pins.at(0).title, QStringLiteral("Альбом"));
  QCOMPARE(pins.at(0).target, QStringLiteral("album:42"));
  QVERIFY(!pins.at(0).round);
}

void PinsParserTest::parsesResultPins() {
  const QJsonObject root = parseObject(R"({
    "result": {
      "pins": [
        {"type": "artist_item", "data": {"id": "7", "name": "Артист"}}
      ]
    }
  })");

  const QList<PinItem> pins = parsePins(root);

  QCOMPARE(pins.size(), 1);
  QCOMPARE(pins.at(0).title, QStringLiteral("Артист"));
  QCOMPARE(pins.at(0).target, QStringLiteral("artist:7"));
  QVERIFY(pins.at(0).round);
}

void PinsParserTest::mapsEveryType() {
  const QJsonObject root = parseObject(R"({
    "pins": [
      {"type": "album_item", "data": {"id": "1", "title": "A"}},
      {"type": "artist_item", "data": {"id": "2", "name": "B"}},
      {"type": "playlist_item", "data": {"uid": 3, "kind": 1005, "title": "C"}},
      {"type": "wave_item", "data": {"stationId": "user:onyourwave",
                                     "title": "D", "header": "Волна"}}
    ]
  })");

  const QList<PinItem> pins = parsePins(root);

  QCOMPARE(pins.size(), 4);
  QCOMPARE(pins.at(0).target, QStringLiteral("album:1"));
  QCOMPARE(pins.at(1).target, QStringLiteral("artist:2"));
  QCOMPARE(pins.at(2).target, QStringLiteral("playlist:3:1005"));
  QCOMPARE(pins.at(2).subtitle, QStringLiteral("Плейлист"));
  QCOMPARE(pins.at(3).target, QStringLiteral("station:user:onyourwave"));
  QCOMPARE(pins.at(3).subtitle, QStringLiteral("Волна"));
}

void PinsParserTest::skipsUnknownAndEmpty() {
  const QJsonObject root = parseObject(R"({
    "pins": [
      {"type": "podcast_item", "data": {"id": "1", "title": "Подкаст"}},
      {"type": "album_item", "data": {"title": "Без id"}},
      {"type": "album_item", "data": {"id": "2"}},
      {"type": "playlist_item", "data": {"uid": 4, "kind": 0, "title": "Нулевой kind"}},
      {"type": "album_item"}
    ]
  })");

  QVERIFY(parsePins(root).isEmpty());
}

void PinsParserTest::coverFallsBackToBackground() {
  const QJsonObject root = parseObject(R"({
    "pins": [
      {"type": "album_item",
       "data": {"id": "1", "title": "A", "cover": {"uri": "avatars/a/%%"}}},
      {"type": "artist_item",
       "data": {"id": "2", "name": "B",
                "backgroundImageUrl": "https://example.test/b.jpg"}}
    ]
  })");

  const QList<PinItem> pins = parsePins(root);

  QCOMPARE(pins.size(), 2);
  QCOMPARE(pins.at(0).coverUri, QStringLiteral("avatars/a/%%"));
  QCOMPARE(pins.at(1).coverUri, QStringLiteral("https://example.test/b.jpg"));
}

QTEST_GUILESS_MAIN(PinsParserTest)

#include "tst_pins_parser.moc"
