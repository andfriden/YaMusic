#include "../src/Core/SingleInstanceGuard.h"

#include <QSignalSpy>
#include <QUuid>
#include <QtTest>

class SingleInstanceTest : public QObject {
  Q_OBJECT

private slots:
  void firstInstanceIsPrimaryAndSecondRaisesIt();
  void serverCanBeReusedAfterFirstInstanceCloses();
};

void SingleInstanceTest::firstInstanceIsPrimaryAndSecondRaisesIt() {
  const QString key = QStringLiteral("test-") +
      QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);

  SingleInstanceGuard first(key);
  QVERIFY(first.isPrimary());

  QSignalSpy spy(&first, &SingleInstanceGuard::raiseRequested);

  SingleInstanceGuard second(key);
  QVERIFY(!second.isPrimary());

  QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 2000);
}

void SingleInstanceTest::serverCanBeReusedAfterFirstInstanceCloses() {
  const QString key = QStringLiteral("test-") +
      QUuid::createUuid().toString(QUuid::WithoutBraces).left(8);

  {
    SingleInstanceGuard first(key);
    QVERIFY(first.isPrimary());
  }

  SingleInstanceGuard second(key);
  QVERIFY(second.isPrimary());
}

QTEST_GUILESS_MAIN(SingleInstanceTest)

#include "tst_single_instance.moc"
