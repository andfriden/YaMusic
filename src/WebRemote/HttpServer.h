#pragma once

#include <QByteArray>
#include <QHash>
#include <QHostAddress>
#include <QList>
#include <QObject>
#include <QPair>
#include <QPointer>
#include <QString>
#include <QTimer>
#include <QUrlQuery>

#include <functional>

class QTcpServer;
class QTcpSocket;

namespace WebRemote {

class HttpServer;

struct Request {
  QByteArray method; // в верхнем регистре
  QString path;      // декодированный, без query
  QUrlQuery query;
  QHash<QByteArray, QByteArray> headers; // имена в нижнем регистре
  QByteArray body;
  QHostAddress peer;
  // Адрес этого устройства, по которому пришёл клиент: та сеть, что работает.
  QHostAddress local;
  quint16 localPort = 0;
};

struct Response {
  int status = 200;
  QByteArray contentType = "application/json";
  QByteArray body{};
  QList<QPair<QByteArray, QByteArray>> headers{};
};

// Один запрос и его ответ, который может прийти позже: либо respond(), либо
// startEvents() и затем любое число sendEvent() (text/event-stream). Живёт
// вместе с соединением, поэтому отвечающий позже держит его через QPointer.
class Exchange : public QObject {
  Q_OBJECT

public:
  const Request &request() const { return request_; }
  bool isOpen() const { return !socket_.isNull(); }
  bool isHeadRequest() const { return headOnly_; }
  // Завершает обмен; повторный ответ игнорируется.
  void respond(const Response &response);
  void startEvents(const QList<QPair<QByteArray, QByteArray>> &headers = {});
  // `data`: одна строка (компактный JSON). Клиент, который не читает
  // отправляемое, отключается после kMaxQueuedBytes в очереди.
  void sendEvent(const QByteArray &name, const QByteArray &data);
  // Останавливает поток событий и даёт буферу дописаться перед закрытием.
  void closeGracefully();
  bool isStreaming() const { return streaming_; }

signals:
  // Клиент ушёл или был отключён.
  void closed();

private:
  friend class HttpServer;
  Exchange(QTcpSocket *socket, HttpServer *server);
  void onClientData();
  int parseHead(QByteArrayView head);
  bool write(const QByteArray &bytes);
  bool writeEvent(const QByteArray &bytes);
  void finish();

  Request request_;
  QPointer<QTcpSocket> socket_;
  QPointer<HttpServer> server_;
  QTimer requestTimer_{this};
  QTimer keepAlive_{this};
  QByteArray head_;
  qsizetype bodyLength_ = -1;
  bool dispatched_ = false;
  bool headOnly_ = false;
  bool answered_ = false;
  bool streaming_ = false;
};

// Небольшой HTTP/1.1-сервер для устройств локальной сети:
// одно соединение — один запрос, тело известно по длине, потоки событий
// поддерживаются комментариями. Без TLS и без знания о том, что он отдаёт:
// обработчик отвечает на каждый запрос, включая проверку ключа.
class HttpServer : public QObject {
  Q_OBJECT

public:
  static constexpr int kMaxHeadBytes = 16 * 1024;
  static constexpr int kMaxBodyBytes = 64 * 1024;
  static constexpr int kMaxConnections = 128;
  static constexpr int kMaxQueuedBytes = 1024 * 1024;
  // На приём всего запроса.
  static constexpr int kRequestTimeoutMs = 15000;
  static constexpr int kKeepAliveMs = 15000;

  using Handler = std::function<void(Exchange *exchange)>;
  // С кем вообще разговаривать (см. isLocalPeer()): соединение с другим
  // адресом закрывается без ответа.
  using PeerFilter = std::function<bool(const QHostAddress &peer)>;

  explicit HttpServer(QObject *parent = nullptr);
  ~HttpServer() override;

  void setHandler(Handler handler) { handler_ = std::move(handler); }
  void setPeerFilter(PeerFilter filter) { peerFilter_ = std::move(filter); }

  // На всех интерфейсах (IPv4). `preferredPort`, либо любой свободный, если
  // он занят. false — с текстом в errorString().
  bool listen(quint16 preferredPort);
  void close();           // и все соединения вместе с ним
  void dropConnections(); // продолжает слушать
  bool isListening() const;
  quint16 port() const;
  QString errorString() const;

private:
  friend class Exchange;
  void setTimeoutsForTest(int requestMs, int keepAliveMs) {
    requestTimeoutMs_ = requestMs;
    keepAliveMs_ = keepAliveMs;
  }
  void onNewConnection();

  QTcpServer *server_ = nullptr;
  Handler handler_;
  PeerFilter peerFilter_;
  QList<QPointer<Exchange>> connections_;
  int requestTimeoutMs_ = kRequestTimeoutMs;
  int keepAliveMs_ = kKeepAliveMs;
  bool shuttingDown_ = false;
};

} // namespace WebRemote
