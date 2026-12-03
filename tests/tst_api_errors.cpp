#include "../src/Network/ApiError.h"

#include <QtTest>

// Коды ответов API превращаются в понятные сообщения, а не в текст Qt.
class ApiErrorsTest : public QObject {
  Q_OBJECT

private slots:
  void unauthorized();
  void forbidden();
  void notFound();
  void rateLimited();
  void serverErrors();
  void unknownKeepsFallback();
};

void ApiErrorsTest::unauthorized() {
  QVERIFY(Network::describeApiError(401, QStringLiteral("raw"))
              .contains(QStringLiteral("Сессия")));
}

void ApiErrorsTest::forbidden() {
  QVERIFY(Network::describeApiError(403, QStringLiteral("raw"))
              .contains(QStringLiteral("доступа")));
}

void ApiErrorsTest::notFound() {
  QVERIFY(Network::describeApiError(404, QStringLiteral("raw"))
              .contains(QStringLiteral("не нашла")));
}

void ApiErrorsTest::rateLimited() {
  QVERIFY(Network::describeApiError(429, QStringLiteral("raw"))
              .contains(QStringLiteral("Слишком много")));
}

void ApiErrorsTest::serverErrors() {
  QVERIFY(Network::describeApiError(500, QStringLiteral("raw"))
              .contains(QStringLiteral("недоступен")));
  QVERIFY(Network::describeApiError(599, QStringLiteral("raw"))
              .contains(QStringLiteral("недоступен")));
}

void ApiErrorsTest::unknownKeepsFallback() {
  QCOMPARE(Network::describeApiError(418, QStringLiteral("raw fallback")),
           QStringLiteral("raw fallback"));
  QCOMPARE(Network::describeApiError(0, QStringLiteral("raw fallback")),
           QStringLiteral("raw fallback"));
}

QTEST_GUILESS_MAIN(ApiErrorsTest)

#include "tst_api_errors.moc"
