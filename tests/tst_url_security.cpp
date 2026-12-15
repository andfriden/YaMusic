#include "../src/Yandex/YandexClient.h"
#include "../src/Ynison/YnisonClient.h"

#include <QNetworkRequest>
#include <QUrl>
#include <QtTest>

// Адреса из сетевых ответов не должны уводить OAuth-токен на чужой хост:
// проверяем разбор пути API, заголовок Authorization и allowlist для
// внешних URL, а также валидацию хоста редиректора Ynison.
class UrlSecurityTest : public QObject {
  Q_OBJECT

private slots:
  void apiPathAcceptsRelativeAndSameOrigin();
  void apiPathRejectsForeignHosts();
  void createRequestDoesNotLeakToken();
  void getRejectsForeignPath();
  void externalRequestHasNoToken();
  void externalUrlAllowlist();
  void ynisonHostAllowlist();
  void ynisonStateUrlValidated();
};

void UrlSecurityTest::apiPathAcceptsRelativeAndSameOrigin() {
  QCOMPARE(YandexClient::normalizeApiPath(QStringLiteral("/tracks?limit=1")),
           QStringLiteral("/tracks?limit=1"));
  QCOMPARE(YandexClient::normalizeApiPath(
               QStringLiteral("https://api.music.yandex.net/landing/block/x?a=1")),
           QStringLiteral("/landing/block/x?a=1"));
  QCOMPARE(YandexClient::normalizeApiPath(
               QStringLiteral("  https://api.music.yandex.net:443/landing  ")),
           QStringLiteral("/landing"));
  // Регистр хоста не должен ломать разбор: QUrl нормализует его к нижнему.
  QCOMPARE(YandexClient::normalizeApiPath(
               QStringLiteral("https://API.MUSIC.YANDEX.NET/tracks?limit=1")),
           QStringLiteral("/tracks?limit=1"));
  QCOMPARE(YandexClient::normalizeApiPath(QStringLiteral("/")), QStringLiteral("/"));
}

void UrlSecurityTest::apiPathRejectsForeignHosts() {
  const QStringList bad = {
      QString(),
      QStringLiteral("tracks/1"),
      QStringLiteral("//evil.example/x"),
      QStringLiteral("http://api.music.yandex.net/account/status"),
      QStringLiteral("https://evil.example/x"),
      QStringLiteral("https://api.music.yandex.net.evil.example/x"),
      QStringLiteral("https://api.music.yandex.net:8443/x"),
      QStringLiteral("https://api.music.yandex.net@evil.example/x"),
      QStringLiteral("https://user:pass@api.music.yandex.net/x"),
      QStringLiteral("/\\evil.example/x"),
      QStringLiteral("/tracks\n/1"),
  };

  for (const QString &value : bad) {
    QVERIFY2(YandexClient::normalizeApiPath(value).isEmpty(), qPrintable(value));
  }
}

void UrlSecurityTest::createRequestDoesNotLeakToken() {
  YandexClient client;
  client.setToken(QStringLiteral("secret-token"));

  const QNetworkRequest api = client.createRequest(QStringLiteral("/account/status"));
  QCOMPARE(api.url(), QUrl(QStringLiteral("https://api.music.yandex.net/account/status")));
  QCOMPARE(api.rawHeader("Authorization"), QByteArray("OAuth secret-token"));
  // Редирект API-запроса не должен уносить токен на другой origin.
  QCOMPARE(api.attribute(QNetworkRequest::RedirectPolicyAttribute).value<QNetworkRequest::RedirectPolicy>(),
           QNetworkRequest::SameOriginRedirectPolicy);

  const QStringList foreign = {
      QStringLiteral("https://evil.example/steal"),
      QStringLiteral("http://api.music.yandex.net/account/status"),
      QStringLiteral("//evil.example/steal"),
      QStringLiteral("/\\evil.example/steal"),
      QStringLiteral("https://user:pass@api.music.yandex.net/account/status"),
      QStringLiteral("https://api.music.yandex.net./account/status"),
      QStringLiteral("https://API.MUSIC.YANDEX.NET.EVIL.EXAMPLE/account/status"),
      QStringLiteral("https://127.0.0.1/account/status"),
  };

  for (const QString &path : foreign) {
    const QNetworkRequest request = client.createRequest(path);
    QVERIFY2(request.url().isEmpty(), qPrintable(path));
    QVERIFY2(request.rawHeader("Authorization").isEmpty(), qPrintable(path));
  }
}

void UrlSecurityTest::getRejectsForeignPath() {
  YandexClient client;
  client.setToken(QStringLiteral("secret-token"));

  QNetworkReply *reply = client.get(QStringLiteral("https://evil.example/steal"));
  QVERIFY(reply != nullptr);
  QVERIFY(reply->url().isEmpty());
  QVERIFY(reply->request().rawHeader("Authorization").isEmpty());

  if (!reply->isFinished()) {
    QSignalSpy finished(reply, &QNetworkReply::finished);
    QVERIFY(finished.wait(2000));
  }

  QVERIFY(reply->error() != QNetworkReply::NoError);
  QVERIFY(reply->request().rawHeader("Authorization").isEmpty());
  reply->deleteLater();
}

void UrlSecurityTest::externalRequestHasNoToken() {
  YandexClient client;
  client.setToken(QStringLiteral("secret-token"));

  const QUrl infoUrl(
      QStringLiteral("https://api.music.yandex.net/tracks/1/download-info/abc"));
  const QNetworkRequest trusted = client.createExternalRequest(infoUrl);
  QCOMPARE(trusted.url(), infoUrl);
  QVERIFY(trusted.rawHeader("Authorization").isEmpty());

  const QNetworkRequest untrusted =
      client.createExternalRequest(QUrl(QStringLiteral("https://evil.example/track")));
  QVERIFY(untrusted.url().isEmpty());
  QVERIFY(untrusted.rawHeader("Authorization").isEmpty());
}

void UrlSecurityTest::externalUrlAllowlist() {
  QVERIFY(YandexClient::isTrustedExternalUrl(
      QUrl(QStringLiteral("https://api.music.yandex.net/tracks/1/download-info"))));
  QVERIFY(YandexClient::isTrustedExternalUrl(
      QUrl(QStringLiteral("https://music.yandex.ru/api/v2.1/handlers/track/1"))));
  QVERIFY(YandexClient::isTrustedExternalUrl(
      QUrl(QStringLiteral("https://s268myt.storage.yandex.net/get-mp3/1"))));

  const QStringList bad = {
      QStringLiteral("http://api.music.yandex.net/tracks/1/download-info"),
      QStringLiteral("https://evil.example/tracks/1/download-info"),
      QStringLiteral("https://api.music.yandex.net.evil.example/x"),
      QStringLiteral("https://evil-yandex.net/x"),
      QStringLiteral("https://yandex.net.evil.example/x"),
      QStringLiteral("https://api.music.yandex.net:8443/x"),
      QStringLiteral("https://api.music.yandex.net@evil.example/x"),
      QStringLiteral("https://api.music.yandex.net./x"),
      QStringLiteral("https://127.0.0.1/x"),
  };

  for (const QString &value : bad) {
    QVERIFY2(!YandexClient::isTrustedExternalUrl(QUrl(value)), qPrintable(value));
  }
}

void UrlSecurityTest::ynisonHostAllowlist() {
  QVERIFY(YnisonClient::isTrustedRedirectHost(QStringLiteral("ynison.music.yandex.ru")));
  QVERIFY(YnisonClient::isTrustedRedirectHost(QStringLiteral("ynison-1.music.yandex.ru")));
  QVERIFY(YnisonClient::isTrustedRedirectHost(QStringLiteral("ynison.music.yandex.net")));

  const QStringList bad = {
      QStringLiteral("evil.example"),
      QStringLiteral("yandex.ru.evil.example"),
      QStringLiteral("evil-yandex.ru"),
      QStringLiteral("ynison.music.yandex.ru.evil.example"),
      QStringLiteral("ynison.music.yandex.ru@evil.example"),
      QStringLiteral("ynison.music.yandex.ru:443"),
      QStringLiteral(".yandex.ru"),
      QStringLiteral("yandex..ru"),
  };

  for (const QString &value : bad) {
    QVERIFY2(!YnisonClient::isTrustedRedirectHost(value), qPrintable(value));
  }
}

void UrlSecurityTest::ynisonStateUrlValidated() {
  const QString expected =
      QStringLiteral("wss://ynison.music.yandex.ru/ynison_state.YnisonStateService/PutYnisonState");
  const QUrl valid = YnisonClient::stateServiceUrl(QStringLiteral("ynison.music.yandex.ru"));
  QVERIFY(valid.isValid());
  QCOMPARE(valid.toString(), expected);
  QCOMPARE(YnisonClient::stateServiceUrl(QStringLiteral("ynison.music.yandex.ru:443")).toString(),
           expected);

  const QStringList bad = {
      QStringLiteral("evil.example"),
      QStringLiteral("ynison.music.yandex.ru/evil"),
      QStringLiteral("ynison.music.yandex.ru?x=1"),
      QStringLiteral("ynison.music.yandex.ru#frag"),
      QStringLiteral("ynison.music.yandex.ru@evil.example"),
      QStringLiteral("ynison.music.yandex.ru:8443"),
      QStringLiteral("http://ynison.music.yandex.ru"),
      QStringLiteral("ynison.music.yandex.ru\\@evil.example"),
      QStringLiteral("//evil.example"),
  };

  for (const QString &value : bad) {
    QVERIFY2(!YnisonClient::stateServiceUrl(value).isValid(), qPrintable(value));
  }
}

QTEST_GUILESS_MAIN(UrlSecurityTest)

#include "tst_url_security.moc"
