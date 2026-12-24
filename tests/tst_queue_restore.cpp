#include "../src/Queue/QueueService.h"

#include <QtTest>

// Восстановление партии «Моей волны» и идентификатор источника: очередь
// не должна перемешиваться заново, а индекс обязан остаться в границах.
class QueueRestoreTest : public QObject {
  Q_OBJECT

private slots:
  void sourceIdIsStored();
  void sourceChangedOnlyOnce();
  void clearSourceResetsId();
  void restoreKeepsOrder();
  void restoreClampsIndex();
  void restoreEmptyQueue();
  void appendKeepsCurrentIndexWithShuffle();
};

namespace {

Track makeTrack(const QString &id) {
  Track track;
  track.id = id;
  track.title = id;
  return track;
}

QList<Track> makeTracks(const QStringList &ids) {
  QList<Track> tracks;
  for (const QString &id : ids) tracks.append(makeTrack(id));
  return tracks;
}

} // namespace

void QueueRestoreTest::sourceIdIsStored() {
  QueueService queue;

  queue.setSource(QStringLiteral("Моя волна"), QStringLiteral("myWave"),
                  QStringLiteral("user:onyourwave"));

  QCOMPARE(queue.sourceTitle(), QStringLiteral("Моя волна"));
  QCOMPARE(queue.sourceType(), QStringLiteral("myWave"));
  QCOMPARE(queue.sourceId(), QStringLiteral("user:onyourwave"));
}

void QueueRestoreTest::sourceChangedOnlyOnce() {
  QueueService queue;
  QSignalSpy spy(&queue, &QueueService::queueChanged);

  queue.setSource(QStringLiteral("Альбом"), QStringLiteral("album"), QStringLiteral("123"));
  queue.setSource(QStringLiteral("Альбом"), QStringLiteral("album"), QStringLiteral("123"));
  queue.setSource(QStringLiteral("Альбом"), QStringLiteral("album"), QStringLiteral("456"));

  QCOMPARE(spy.count(), 2);
}

void QueueRestoreTest::clearSourceResetsId() {
  QueueService queue;

  queue.setSource(QStringLiteral("Радио"), QStringLiteral("station"),
                  QStringLiteral("genre:rock"));
  queue.clearSource();

  QVERIFY(queue.sourceTitle().isEmpty());
  QVERIFY(queue.sourceType().isEmpty());
  QVERIFY(queue.sourceId().isEmpty());
}

void QueueRestoreTest::restoreKeepsOrder() {
  QueueService queue;

  queue.addTracks(makeTracks({QStringLiteral("a"), QStringLiteral("b"),
                              QStringLiteral("c"), QStringLiteral("d")}));
  queue.restoreTracks(makeTracks({QStringLiteral("d"), QStringLiteral("b"),
                                  QStringLiteral("a"), QStringLiteral("c")}),
                      2);

  QCOMPARE(queue.count(), 4);
  QCOMPARE(queue.trackAt(0).id, QStringLiteral("d"));
  QCOMPARE(queue.trackAt(1).id, QStringLiteral("b"));
  QCOMPARE(queue.trackAt(2).id, QStringLiteral("a"));
  QCOMPARE(queue.trackAt(3).id, QStringLiteral("c"));
  QCOMPARE(queue.currentIndex(), 2);
  QCOMPARE(queue.currentTrack().id, QStringLiteral("a"));
}

void QueueRestoreTest::restoreClampsIndex() {
  QueueService queue;

  const QList<Track> tracks =
      makeTracks({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")});

  queue.restoreTracks(tracks, 10);
  QCOMPARE(queue.currentIndex(), 2);

  queue.restoreTracks(tracks, -5);
  QCOMPARE(queue.currentIndex(), 0);
}

void QueueRestoreTest::restoreEmptyQueue() {
  QueueService queue;

  queue.addTracks(makeTracks({QStringLiteral("a")}));
  queue.restoreTracks({}, 0);

  QCOMPARE(queue.count(), 0);
  QCOMPARE(queue.currentIndex(), -1);
  QVERIFY(queue.currentTrack().id.isEmpty());
}

void QueueRestoreTest::appendKeepsCurrentIndexWithShuffle() {
  QueueService queue;

  queue.addTracks(makeTracks({QStringLiteral("a"), QStringLiteral("b"),
                              QStringLiteral("c"), QStringLiteral("d")}));
  queue.setShuffleEnabled(true);
  QVERIFY(queue.setCurrentIndex(2));

  const int indexBefore = queue.currentIndex();
  const QString currentId = queue.currentTrack().id;

  queue.addTrack(makeTrack(QStringLiteral("e")));

  QCOMPARE(queue.count(), 5);
  QCOMPARE(queue.currentIndex(), indexBefore);
  QCOMPARE(queue.currentTrack().id, currentId);
  QCOMPARE(queue.trackAt(4).id, QStringLiteral("e"));
}

QTEST_GUILESS_MAIN(QueueRestoreTest)

#include "tst_queue_restore.moc"
