#include "HttpServer.h"

#include <QNetworkProxy>
#include <QTcpServer>
#include <QTcpSocket>

#include <algorithm>
#include <utility>

namespace WebRemote {

namespace {

bool isToken(QByteArrayView value) {
  static constexpr QByteArrayView punctuation("!#$%&'*+-.^_`|~");
  return !value.isEmpty() &&
         std::all_of(value.begin(), value.end(), [](char byte) {
           return (byte >= 'a' && byte <= 'z') ||
                  (byte >= 'A' && byte <= 'Z') ||
                  (byte >= '0' && byte <= '9') ||
                  punctuation.contains(byte);
         });
}

bool isHeaderValue(QByteArrayView value) {
  return std::all_of(value.begin(), value.end(), [](unsigned char byte) {
    return byte == '\t' || (byte >= 0x20 && byte != 0x7f);
  });
}

bool isHexDigit(char byte) {
  return (byte >= '0' && byte <= '9') || (byte >= 'a' && byte <= 'f') ||
         (byte >= 'A' && byte <= 'F');
}

bool decodePath(QByteArrayView encoded, QString &path) {
  for (qsizetype i = 0; i < encoded.size(); ++i) {
    if (encoded[i] == '%') {
      if (i + 2 >= encoded.size() || !isHexDigit(encoded[i + 1]) ||
          !isHexDigit(encoded[i + 2])) {
        return false;
      }
      i += 2;
    }
  }
  const QByteArray bytes = QByteArray::fromPercentEncoding(encoded.toByteArray());
  if (bytes.contains('\0') || !QByteArrayView(bytes).isValidUtf8()) return false;
  path = QString::fromUtf8(bytes);
  return true;
}

const char *reason(int status) {
  switch (status) {
  case 100:
    return "Continue";
  case 200:
    return "OK";
  case 204:
    return "No Content";
  case 304:
    return "Not Modified";
  case 400:
    return "Bad Request";
  case 401:
    return "Unauthorized";
  case 403:
    return "Forbidden";
  case 404:
    return "Not Found";
  case 405:
    return "Method Not Allowed";
  case 408:
    return "Request Timeout";
  case 409:
    return "Conflict";
  case 410:
    return "Gone";
  case 413:
    return "Content Too Large";
  case 429:
    return "Too Many Requests";
  case 431:
    return "Request Header Fields Too Large";
  case 500:
    return "Internal Server Error";
  case 501:
    return "Not Implemented";
  case 502:
    return "Bad Gateway";
  case 503:
    return "Service Unavailable";
  default:
    return "";
  }
}

QByteArray responseHead(const Response &response, qsizetype bodyLength) {
  QByteArray head = "HTTP/1.1 " + QByteArray::number(response.status) + ' ' +
                    reason(response.status) + "\r\n";
  head += "X-Content-Type-Options: nosniff\r\nReferrer-Policy: no-referrer\r\n";
  if (response.status >= 200) head += "Connection: close\r\n";
  if (!response.contentType.isEmpty() && isHeaderValue(response.contentType)) {
    head += "Content-Type: " + response.contentType + "\r\n";
  }
  if (bodyLength >= 0) {
    head += "Content-Length: " + QByteArray::number(bodyLength) + "\r\n";
  }

  bool hasCacheControl = false;
  for (const auto &[name, value] : response.headers) {
    if (!isToken(name) || !isHeaderValue(value)) continue;
    const QByteArray lower = name.toLower();
    // Сервер сам отвечает за рамку ответа и заголовки безопасности.
    if (lower == "content-length" || lower == "transfer-encoding" ||
        lower == "connection" || lower == "content-type" ||
        lower == "x-content-type-options" || lower == "referrer-policy") {
      continue;
    }
    hasCacheControl |= lower == "cache-control";
    head += name + ": " + value + "\r\n";
  }
  if (!hasCacheControl) head += "Cache-Control: no-store\r\n";
  return head + "\r\n";
}

QByteArrayView takeLine(QByteArrayView &head) {
  const qsizetype end = head.indexOf("\r\n");
  if (end < 0) return std::exchange(head, {});
  const auto line = head.first(end);
  head = head.sliced(end + 2);
  return line;
}

} // namespace

Exchange::Exchange(QTcpSocket *socket, HttpServer *server)
    : QObject(socket), socket_(socket), server_(server) {
  request_.peer = socket->peerAddress();
  request_.local = socket->localAddress();
  request_.localPort = socket->localPort();
  socket->setReadBufferSize(HttpServer::kMaxHeadBytes);
  connect(socket, &QTcpSocket::readyRead, this, &Exchange::onClientData);
  connect(socket, &QTcpSocket::disconnected, this, &Exchange::finish);

  requestTimer_.setSingleShot(true);
  requestTimer_.setTimerType(Qt::PreciseTimer);
  connect(&requestTimer_, &QTimer::timeout, this, [this]() { respond({408, {}}); });
  requestTimer_.start(server->requestTimeoutMs_);

  keepAlive_.setInterval(server->keepAliveMs_);
  connect(&keepAlive_, &QTimer::timeout, this, [this]() { writeEvent(": \n\n"); });
}

int Exchange::parseHead(QByteArrayView head) {
  const auto line = takeLine(head);
  const qsizetype methodEnd = line.indexOf(' ');
  const qsizetype targetEnd = line.lastIndexOf(' ');
  if (methodEnd <= 0 || targetEnd <= methodEnd + 1 ||
      !isToken(line.first(methodEnd))) {
    return 400;
  }
  const auto version = line.sliced(targetEnd + 1);
  if (version != "HTTP/1.1" && version != "HTTP/1.0") return 400;

  const auto target = line.sliced(methodEnd + 1, targetEnd - methodEnd - 1);
  if (!target.startsWith('/') ||
      std::any_of(target.begin(), target.end(), [](unsigned char byte) {
        return byte <= 0x20 || byte == 0x7f || byte == '#';
      })) {
    return 400;
  }

  request_.method = line.first(methodEnd).toByteArray().toUpper();
  headOnly_ = request_.method == "HEAD";
  if (headOnly_) request_.method = "GET";

  const qsizetype queryStart = target.indexOf('?');
  const auto path = queryStart < 0 ? target : target.first(queryStart);
  if (!decodePath(path, request_.path)) return 400;
  if (queryStart >= 0) {
    request_.query = QUrlQuery(QString::fromUtf8(target.sliced(queryStart + 1)));
  }

  bodyLength_ = 0;
  while (!head.isEmpty()) {
    const auto header = takeLine(head);
    const qsizetype colon = header.indexOf(':');
    if (colon <= 0 || !isToken(header.first(colon)) ||
        !isHeaderValue(header.sliced(colon + 1))) {
      return 400;
    }

    const QByteArray name = header.first(colon).toByteArray().toLower();
    const QByteArray value = header.sliced(colon + 1).trimmed().toByteArray();
    auto existing = request_.headers.find(name);
    if (name == "content-length") {
      if (existing != request_.headers.end() || value.isEmpty()) return 400;
      for (const char digit : value) {
        if (digit < '0' || digit > '9') return 400;
        // Продолжаем проверять синтаксис даже после превышения лимита.
        if (bodyLength_ <= HttpServer::kMaxBodyBytes) {
          bodyLength_ = bodyLength_ * 10 + (digit - '0');
        }
      }
    }
    if (existing == request_.headers.end()) {
      request_.headers.insert(name, value);
    } else {
      existing.value() += ", " + value;
    }
  }
  if (request_.headers.contains("transfer-encoding")) return 501;
  if (bodyLength_ > HttpServer::kMaxBodyBytes) return 413;
  return 0;
}

void Exchange::onClientData() {
  if (!socket_) return;
  if (dispatched_ || answered_) {
    socket_->readAll();
    return;
  }

  if (bodyLength_ < 0) {
    const qsizetype previousSize = head_.size();
    head_ += socket_->read(HttpServer::kMaxHeadBytes - previousSize);
    const qsizetype end = head_.indexOf("\r\n\r\n", qMax<qsizetype>(0, previousSize - 3));
    if (end < 0) {
      if (head_.size() == HttpServer::kMaxHeadBytes) {
        // Клиент ещё шлёт заголовок: вычитываем его до ответа, иначе
        // Windows закрывает сокет с непрочитанными данными через RST и
        // ответ 431 может не дойти.
        socket_->readAll();
        respond({431, {}});
        if (socket_) socket_->readAll();
      }
      return;
    }
    const int error = parseHead(QByteArrayView(head_).first(end));
    if (error != 0) {
      respond({error, {}});
      return;
    }

    request_.body = head_.mid(end + 4, bodyLength_);
    head_.clear();
    if (request_.headers.value("expect").compare("100-continue", Qt::CaseInsensitive) == 0 &&
        !write(responseHead({100, {}}, -1))) {
      return;
    }
  }

  const qsizetype remaining = bodyLength_ - request_.body.size();
  if (remaining > 0) request_.body += socket_->read(remaining);
  if (request_.body.size() != bodyLength_) return;

  dispatched_ = true;
  requestTimer_.stop();
  socket_->readAll(); // Второго запроса не будет, даже если он уже пришёл.
  const auto handler = server_->handler_;
  if (handler) {
    handler(this);
  } else {
    respond({404, {}});
  }
}

bool Exchange::write(const QByteArray &bytes) {
  // Ошибка сокета может синхронно разорвать соединение во время записи Qt.
  const QPointer<Exchange> self(this);
  const qint64 size = socket_->write(bytes);
  if (!self || !self->socket_) return false;
  if (size != bytes.size()) {
    finish();
    return false;
  }
  return true;
}

void Exchange::respond(const Response &response) {
  if (answered_ || !socket_) return;

  answered_ = true;
  requestTimer_.stop();
  const bool withBody =
      response.status >= 200 && response.status != 204 && response.status != 304;
  if (!write(responseHead(response, withBody ? response.body.size() : -1))) return;
  if (withBody && !headOnly_ && !response.body.isEmpty() &&
      !write(response.body)) {
    return;
  }
  if (response.status >= 400) {
    // На ошибках клиент мог ещё слать заголовок или тело. Даём ответу
    // уйти и вычитываем входящие данные, иначе Windows закрывает сокет
    // с непрочитанным буфером через RST и ответ может не дойти.
    socket_->flush();
    QTimer::singleShot(50, this, [this]() {
      if (!socket_) return;
      socket_->readAll();
      socket_->disconnectFromHost();
    });
  } else {
    socket_->disconnectFromHost(); // Сначала отправит весь буфер записи Qt.
  }
}

void Exchange::startEvents(const QList<QPair<QByteArray, QByteArray>> &headers) {
  if (answered_ || !socket_) return;

  answered_ = true;
  const QByteArray head =
      responseHead({200, "text/event-stream", {}, headers}, -1);
  if (headOnly_) {
    if (write(head)) socket_->disconnectFromHost();
    return;
  }
  streaming_ = true;
  if (writeEvent(head)) keepAlive_.start();
}

void Exchange::sendEvent(const QByteArray &name, const QByteArray &data) {
  if (!streaming_ || name.contains('\r') || name.contains('\n') ||
      data.contains('\r') || data.contains('\n')) {
    return;
  }
  writeEvent("event: " + name + "\ndata: " + data + "\n\n");
}

void Exchange::closeGracefully() {
  if (!socket_) return;
  streaming_ = false;
  requestTimer_.stop();
  keepAlive_.stop();
  socket_->disconnectFromHost();
  if (socket_ && socket_->state() != QAbstractSocket::UnconnectedState) {
    QTimer::singleShot(1000, this, [this]() { finish(); });
  }
}

bool Exchange::writeEvent(const QByteArray &bytes) {
  if (!streaming_) return false;
  if (bytes.size() > HttpServer::kMaxQueuedBytes - socket_->bytesToWrite()) {
    finish();
    return false;
  }
  return write(bytes);
}

void Exchange::finish() {
  if (!socket_) return;

  const auto socket = std::exchange(socket_, {});
  streaming_ = false;
  requestTimer_.stop();
  keepAlive_.stop();
  // Закрытый слот может закрыть или удалить сервер. Держим этот сокет и
  // обмен живыми, пока Qt не размотает текущий сигнал.
  socket->setParent(nullptr);
  socket->abort();
  emit closed();
  if (socket) socket->deleteLater();
}

HttpServer::HttpServer(QObject *parent)
    : QObject(parent), server_(new QTcpServer(this)) {
  server_->setProxy(QNetworkProxy::NoProxy);
  connect(server_, &QTcpServer::newConnection, this, &HttpServer::onNewConnection);
}

HttpServer::~HttpServer() {
  shuttingDown_ = true;
  close();
}

bool HttpServer::listen(quint16 preferredPort) {
  if (shuttingDown_) return false;
  if (isListening()) return true;
  if (server_->listen(QHostAddress::AnyIPv4, preferredPort)) return true;
  return preferredPort != 0 && server_->listen(QHostAddress::AnyIPv4, 0);
}

void HttpServer::close() {
  server_->close();
  dropConnections();
}

void HttpServer::dropConnections() {
  const auto connections = connections_;
  for (const auto &exchange : connections) {
    if (exchange) exchange->finish();
  }
}

bool HttpServer::isListening() const {
  return server_->isListening();
}

quint16 HttpServer::port() const {
  return server_->serverPort();
}

QString HttpServer::errorString() const {
  return server_->errorString();
}

void HttpServer::onNewConnection() {
  const QPointer<HttpServer> self(this);
  while (self && isListening() && server_->hasPendingConnections()) {
    QPointer<QTcpSocket> socket = server_->nextPendingConnection();
    const auto filter = peerFilter_;
    const bool accepted = connections_.size() < kMaxConnections &&
                          (!filter || filter(socket->peerAddress()));
    if (!self || !socket) return;
    if (!accepted || !isListening() || connections_.size() >= kMaxConnections) {
      socket->abort();
      socket->deleteLater();
      continue;
    }

    auto *exchange = new Exchange(socket, this);
    connections_.append(exchange);
    connect(exchange, &Exchange::closed, this,
            [this, exchange]() { connections_.removeOne(exchange); });
    if (socket->bytesAvailable() > 0) exchange->onClientData();
  }
}

} // namespace WebRemote
