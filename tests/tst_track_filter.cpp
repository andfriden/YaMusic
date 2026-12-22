#include "../src/Yandex/Catalog/TrackListModelBase.h"

#include <QtTest>

class TestTrackModel : public TrackListModelBase {
public:
  using TrackListModelBase::TrackListModelBase;

  QVariant data(const QModelIndex &, int) const override {
    return {};
  }
};

class TrackFilterTest : public QObject {
  Q_OBJECT

private slots:
  void init();
  void cleanup();

  void filtersByTitleArtistAndAlbum();
  void emptyQueryRestoresAllTracks();
  void sourceIndexMapsFilteredRows();
  void combinesWithGlobalFilter();

private:
  static QList<Track> makeTracks();
};

QList<Track> TrackFilterTest::makeTracks() {
  Track first;
  first.id = QStringLiteral("1");
  first.title = QStringLiteral("Yesterday");
  first.artists.append({QStringLiteral("a1"), QStringLiteral("The Beatles"), {}});
  first.albums.append({QStringLiteral("al1"), QStringLiteral("Help!"), {}, 1965});

  Track second;
  second.id = QStringLiteral("2");
  second.title = QStringLiteral("Billie Jean");
  second.artists.append({QStringLiteral("a2"), QStringLiteral("Michael Jackson"), {}});
  second.albums.append({QStringLiteral("al2"), QStringLiteral("Thriller"), {}, 1982});

  Track third;
  third.id = QStringLiteral("3");
  third.title = QStringLiteral("Полёт");
  third.artists.append({QStringLiteral("a3"), QStringLiteral("Земфира"), {}});
  third.albums.append({QStringLiteral("al3"), QStringLiteral("Вендетта"), {}, 2005});

  return {first, second, third};
}

void TrackFilterTest::init() {
  TrackListModelBase::setTrackFilter({});
}

void TrackFilterTest::cleanup() {
  TrackListModelBase::setTrackFilter({});
}

void TrackFilterTest::filtersByTitleArtistAndAlbum() {
  TestTrackModel model;
  model.setTracks(makeTracks());
  QCOMPARE(model.count(), 3);

  model.setFilterText(QStringLiteral("jean"));
  QCOMPARE(model.count(), 1);
  QCOMPARE(model.trackAt(0).id, QStringLiteral("2"));

  model.setFilterText(QStringLiteral("beatles"));
  QCOMPARE(model.count(), 1);
  QCOMPARE(model.trackAt(0).id, QStringLiteral("1"));

  model.setFilterText(QStringLiteral("вендетта"));
  QCOMPARE(model.count(), 1);
  QCOMPARE(model.trackAt(0).id, QStringLiteral("3"));

  model.setFilterText(QStringLiteral("земф"));
  QCOMPARE(model.count(), 1);
  QCOMPARE(model.trackAt(0).id, QStringLiteral("3"));
}

void TrackFilterTest::emptyQueryRestoresAllTracks() {
  TestTrackModel model;
  model.setTracks(makeTracks());

  model.setFilterText(QStringLiteral("нет такого трека"));
  QCOMPARE(model.count(), 0);

  model.setFilterText(QString());
  QCOMPARE(model.count(), 3);
}

void TrackFilterTest::sourceIndexMapsFilteredRows() {
  TestTrackModel model;
  model.setTracks(makeTracks());

  model.setFilterText(QStringLiteral("земфира"));
  QCOMPARE(model.count(), 1);
  QCOMPARE(model.sourceIndex(0), 2);
}

void TrackFilterTest::combinesWithGlobalFilter() {
  TrackListModelBase::setTrackFilter([](const Track &track) {
    return track.title != QStringLiteral("Billie Jean");
  });

  TestTrackModel model;
  model.setTracks(makeTracks());
  QCOMPARE(model.count(), 2);

  model.setFilterText(QStringLiteral("beatles"));
  QCOMPARE(model.count(), 1);
  QCOMPARE(model.trackAt(0).id, QStringLiteral("1"));
}

QTEST_GUILESS_MAIN(TrackFilterTest)

#include "tst_track_filter.moc"
