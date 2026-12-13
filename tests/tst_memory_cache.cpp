#include "../src/Yandex/MemoryCache.h"
#include <QtTest>

// Cтабильный TTL на время теста: достаточно большой, чтобы «свежая»
// запись успела попасть в кэш и не истекла между операциями, и в то же
// время маленький, чтобы ожидание истечения не растягивало прогон.
constexpr qint64 kTestTtlMs = 60;

// L1-кэш с TTL: срок жизни записей, ленивое истечение и активная очистка
// removeExpired() — её вызывает таймер в AlbumService (TODO(#141)).
class MemoryCacheTest : public QObject {
  Q_OBJECT

private slots:
  void freshEntryIsReturned();
  void expiredEntryIsNotReturned();
  void removeExpiredDropsOnlyStale();
  void removeExpiredKeepsEmptyCache();
};

void MemoryCacheTest::freshEntryIsReturned() {
  MemoryCache<QString> cache(kTestTtlMs);
  cache.put("album-1", "value");

  QString value;
  QVERIFY(cache.get("album-1", value));
  QCOMPARE(value, QStringLiteral("value"));
}

void MemoryCacheTest::expiredEntryIsNotReturned() {
  MemoryCache<QString> cache(kTestTtlMs);
  cache.put("album-1", "value");

  QTest::qWait(kTestTtlMs + 20);

  QString value;
  QVERIFY(!cache.get("album-1", value));
}

void MemoryCacheTest::removeExpiredDropsOnlyStale() {
  MemoryCache<QString> cache(kTestTtlMs);
  cache.put("album-old", "old");

  QTest::qWait(kTestTtlMs + 20);

  cache.put("album-new", "new");
  cache.removeExpired();

  QString value;
  QVERIFY(!cache.get("album-old", value));
  QVERIFY(cache.get("album-new", value));
  QCOMPARE(value, QStringLiteral("new"));
}

void MemoryCacheTest::removeExpiredKeepsEmptyCache() {
  MemoryCache<QString> cache(kTestTtlMs);
  cache.removeExpired();
  cache.removeExpired();

  QString value;
  QVERIFY(!cache.get("album-1", value));
}

QTEST_GUILESS_MAIN(MemoryCacheTest)

#include "tst_memory_cache.moc"