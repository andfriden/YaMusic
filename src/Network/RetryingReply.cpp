#include "RetryingReply.h"

#include <QNetworkAccessManager>
#include <QTimer>

RetryingReply::RetryingReply(QNetworkAccessManager *manager, const QNetworkRequest &request,
                             int maxRetries, int retryDelayMs, QObject *parent)
    : QNetworkReply(parent),
      m_manager(manager),
      m_request(request),
      m_maxRetries(qMax(0, maxRetries)),
      m_retryDelayMs(qMax(0, retryDelayMs)) {
  setRequest(request);
  setUrl(request.url());
  setOperation(QNetworkAccessManager::GetOperation);
  open(QIODevice::ReadOnly | QIODevice::Unbuffered);

  // Запускаем после возврата из конструктора: вызывающий успевает
  // подключить finished и прочитать заголовки.
  QTimer::singleShot(0, this, &RetryingReply::start);
}

RetryingReply::~RetryingReply() {
  if (m_current != nullptr) {
    disconnect(m_current, nullptr, this, nullptr);
    m_current->abort();
    m_current->deleteLater();
  }
}

void RetryingReply::abort() {
  if (m_finished) return;

  m_finished = true;

  if (m_current != nullptr) {
    disconnect(m_current, nullptr, this, nullptr);
    m_current->abort();
    m_current->deleteLater();
    m_current = nullptr;
  }

  setError(OperationCanceledError, QStringLiteral("Operation canceled"));
  setFinished(true);
  emit finished();
}

qint64 RetryingReply::bytesAvailable() const {
  return m_buffer.size() - m_offset;
}

qint64 RetryingReply::readData(char *data, qint64 maxSize) {
  const qint64 available = m_buffer.size() - m_offset;
  const qint64 count = qMin(maxSize, available);

  if (count <= 0) return -1;

  memcpy(data, m_buffer.constData() + m_offset, size_t(count));
  m_offset += count;
  return count;
}

bool RetryingReply::isRetryable(QNetworkReply *reply) {
  const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  if (status == 429 || (status >= 500 && status <= 599)) return true;

  switch (reply->error()) {
  case QNetworkReply::TimeoutError:
  case QNetworkReply::ConnectionRefusedError:
  case QNetworkReply::RemoteHostClosedError:
  case QNetworkReply::HostNotFoundError:
  case QNetworkReply::TemporaryNetworkFailureError:
  case QNetworkReply::NetworkSessionFailedError:
  case QNetworkReply::ProxyConnectionRefusedError:
  case QNetworkReply::ProxyConnectionClosedError:
  case QNetworkReply::ProxyTimeoutError:
    return true;
  default:
    return false;
  }
}

void RetryingReply::start() {
  if (m_finished || m_manager == nullptr) return;

  m_current = m_manager->get(m_request);

  connect(m_current, &QNetworkReply::finished, this,
          [this]() {
            QNetworkReply *reply = m_current;
            if (reply == nullptr) return;

            m_current = nullptr;
            finishWith(reply);
          });
}

void RetryingReply::finishWith(QNetworkReply *reply) {
  const QByteArray data = reply->readAll();
  const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  const QString reason = reply->attribute(QNetworkRequest::HttpReasonPhraseAttribute).toString();
  const QVariant contentType = reply->header(QNetworkRequest::ContentTypeHeader);

  if (!m_finished && m_attempt < m_maxRetries && isRetryable(reply)) {
    ++m_attempt;
    reply->deleteLater();

    QTimer::singleShot(m_retryDelayMs * m_attempt, this, &RetryingReply::start);
    return;
  }

  if (m_finished) {
    reply->deleteLater();
    return;
  }

  m_finished = true;
  m_buffer = data;
  m_offset = 0;

  if (status > 0) {
    setAttribute(QNetworkRequest::HttpStatusCodeAttribute, status);
    if (!reason.isEmpty()) {
      setAttribute(QNetworkRequest::HttpReasonPhraseAttribute, reason);
    }
  }

  if (contentType.isValid()) {
    setHeader(QNetworkRequest::ContentTypeHeader, contentType);
  }

  if (reply->error() != QNetworkReply::NoError) {
    setError(reply->error(), reply->errorString());
  }

  reply->deleteLater();

  emit metaDataChanged();
  setFinished(true);
  emit finished();
}
