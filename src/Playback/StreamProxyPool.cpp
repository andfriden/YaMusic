#include "StreamProxyPool.h"

#include "../Player/StreamProxy.h"

#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

namespace {

// Запрос аудио-потока: играющий трек и трек, готовящийся к переходу,
// ходят одним и тем же путём.
QNetworkRequest makeStreamRequest(const QString &streamUrl) {
  QNetworkRequest request{QUrl(streamUrl)};

  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("YaMusic/1.0 (Qt)"));
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);

  // Долгие аудио-стримы надёжнее по HTTP/1.1: на HTTP/2 сервер
  // Яндекса сбрасывает соединение («Server refused a stream»),
  // что приводит к обрыву SSL и чтению из закрытого сокета.
  request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);

  return request;
}

} // namespace

StreamProxyPool::StreamProxyPool(QObject *parent)
    : QObject(parent), m_network(new QNetworkAccessManager(this)) {}

StreamProxyPool::~StreamProxyPool() {
  for (StreamProxy *proxy : std::as_const(m_stale)) {
    proxy->abort();
  }
}

QNetworkAccessManager *StreamProxyPool::network() const {
  return m_network;
}

StreamProxy *StreamProxyPool::open(const QString &streamUrl) {
  if (streamUrl.trimmed().isEmpty()) return nullptr;

  QNetworkReply *reply = m_network->get(makeStreamRequest(streamUrl));
  reply->setReadBufferSize(1024 * 1024);

  auto *proxy = new StreamProxy(this);
  proxy->setReply(reply);

  return proxy;
}

void StreamProxyPool::retire(StreamProxy *&proxy) {
  if (proxy == nullptr) return;

  proxy->abort();
  m_stale.append(proxy);
  proxy = nullptr;
}

void StreamProxyPool::releaseStale() {
  for (StreamProxy *proxy : std::as_const(m_stale)) proxy->deleteLater();

  m_stale.clear();
}
