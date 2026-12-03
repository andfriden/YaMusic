#include "../src/Network/RetryingReply.h"

#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QTcpSocket>
#include <QSignalSpy>
#include <QtTest>

// Повтор GET: временные ответы 5xx и 429 повторяются, 4xx — нет.
class RetryingReplyTest : public QObject {
  Q_OBJECT

private slots:
  void retriesServerError();
  void stopsAfterMaxRetries();
  void doesNotRetryUnauthorized();
  void returnsFirstSuccess();
  void retriesRateLimit();

private:
  void startServer(const QList<QPair<int, QByteArray>> &responses);
  QUrl url() const;

  QTcpServer m_server;
  QList<QPair<int, QByteArray>> m_planned;
  int m_requests = 0;
};

void RetryingReplyTest::startServer(const QList<QPair<int, QByteArray>> &responses) {
  m_planned = responses;
  m_requests = 0;

  m_server.close();
  disconnect(&m_server, nullptr, this, nullptr);

  connect(&m_server, &QTcpServer::newConnection, this, [this]() {
    while (m_server.hasPendingConnections()) {
      QTcpSocket *socket = m_server.nextPendingConnection();

      connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
        QByteArray buffer = socket->property("buffer").toByteArray();
        buffer += socket->readAll();
        socket->setProperty("buffer", buffer);

        if (!buffer.contains("\r\n\r\n")) return;
        if (socket->property("answered").toBool()) return;

        socket->setProperty("answered", true);
        ++m_requests;

        int status = 500;
        QByteArray body;

        if (!m_planned.isEmpty()) {
          status = m_planned.first().first;
          body = m_planned.first().second;
          m_planned.removeFirst();
        }

        const QByteArray response =
            "HTTP/1.1 " + QByteArray::number(status) +
            " X\r\nContent-Type: application/json\r\nContent-Length: " +
            QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body;

        socket->write(response);
        socket->disconnectFromHost();
      });

      connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }
  });

  QVERIFY(m_server.listen(QHostAddress::LocalHost, 0));
}

QUrl RetryingReplyTest::url() const {
  return QUrl(QStringLiteral("http://127.0.0.1:%1/test").arg(m_server.serverPort()));
}

void RetryingReplyTest::retriesServerError() {
  startServer({{503, "busy"}, {200, "{\"ok\":true}"}});

  QNetworkAccessManager manager;
  auto *reply = new RetryingReply(&manager, QNetworkRequest(url()), 2, 10);
  QSignalSpy finished(reply, &QNetworkReply::finished);

  QVERIFY(finished.wait(5000));
  QCOMPARE(m_requests, 2);
  QCOMPARE(reply->error(), QNetworkReply::NoError);
  QCOMPARE(reply->readAll(), QByteArray("{\"ok\":true}"));

  reply->deleteLater();
}

void RetryingReplyTest::stopsAfterMaxRetries() {
  startServer({{503, "busy"}, {503, "busy"}, {503, "busy"}, {503, "busy"}});

  QNetworkAccessManager manager;
  auto *reply = new RetryingReply(&manager, QNetworkRequest(url()), 2, 10);
  QSignalSpy finished(reply, &QNetworkReply::finished);

  QVERIFY(finished.wait(5000));
  QCOMPARE(m_requests, 3);
  QVERIFY(reply->error() != QNetworkReply::NoError);
  QCOMPARE(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 503);

  reply->deleteLater();
}

void RetryingReplyTest::doesNotRetryUnauthorized() {
  startServer({{401, ""}, {200, "{}"}});

  QNetworkAccessManager manager;
  auto *reply = new RetryingReply(&manager, QNetworkRequest(url()), 2, 10);
  QSignalSpy finished(reply, &QNetworkReply::finished);

  QVERIFY(finished.wait(5000));
  QCOMPARE(m_requests, 1);
  QVERIFY(reply->error() != QNetworkReply::NoError);
  QCOMPARE(reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), 401);

  reply->deleteLater();
}

void RetryingReplyTest::returnsFirstSuccess() {
  startServer({{200, "data"}});

  QNetworkAccessManager manager;
  auto *reply = new RetryingReply(&manager, QNetworkRequest(url()), 2, 10);
  QSignalSpy finished(reply, &QNetworkReply::finished);

  QVERIFY(finished.wait(5000));
  QCOMPARE(m_requests, 1);
  QCOMPARE(reply->error(), QNetworkReply::NoError);
  QCOMPARE(reply->readAll(), QByteArray("data"));

  reply->deleteLater();
}

void RetryingReplyTest::retriesRateLimit() {
  startServer({{429, "slow down"}, {200, "{}"}});

  QNetworkAccessManager manager;
  auto *reply = new RetryingReply(&manager, QNetworkRequest(url()), 2, 10);
  QSignalSpy finished(reply, &QNetworkReply::finished);

  QVERIFY(finished.wait(5000));
  QCOMPARE(m_requests, 2);
  QCOMPARE(reply->error(), QNetworkReply::NoError);

  reply->deleteLater();
}

QTEST_GUILESS_MAIN(RetryingReplyTest)

#include "tst_retrying_reply.moc"
