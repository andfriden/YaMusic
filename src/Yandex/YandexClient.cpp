#include "YandexClient.h"
#include <QCoreApplication>

#include "AccountParser.h"
#include "Catalog/SearchParser.h"
#include "Parsers.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>

#include "../Network/ApiError.h"
#include "../Network/RetryingReply.h"
#include "../Network/NetworkTimeouts.h"
#include <QRandomGenerator>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace {
constexpr auto YandexApiBaseUrl = "https://api.music.yandex.net";
constexpr auto YandexApiHost = "api.music.yandex.net";

bool hasUnsafeUrlChars(const QString &value) {
  for (const QChar ch : value) {
    const ushort code = ch.unicode();
    if (code < 0x20 || code == 0x7f || ch == QLatin1Char('\\')) return true;
  }
  return false;
}

bool isYandexDomain(const QString &host) {
  const QString lower = host.toLower();

  if (lower.isEmpty()) return false;

  const auto inZone = [&lower](const char *zone) {
    const QString suffix = QString::fromLatin1(zone);
    return lower == suffix || lower.endsWith(QLatin1Char('.') + suffix);
  };

  return inZone("yandex.net") || inZone("yandex.ru");
}

bool isApiUrl(const QUrl &url) {
  return url.isValid() &&
         url.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) == 0 &&
         url.host().compare(QLatin1String(YandexApiHost), Qt::CaseInsensitive) == 0 &&
         (url.port() == -1 || url.port() == 443) &&
         url.userInfo().isEmpty();
}
} // namespace

bool YandexClient::s_lessAiEnabled = false;

// TODO(YM-2241): вынести общий разбор ответа (сетевая ошибка + JSON) в один колбэк.
YandexClient::YandexClient(QObject *parent) : QObject(parent) {}

void YandexClient::setToken(const QString &token) {
  m_token = token.trimmed();
}

bool YandexClient::hasToken() const {
  return !m_token.isEmpty();
}

void YandexClient::setLessAiEnabled(bool enabled) {
  s_lessAiEnabled = enabled;
}

bool YandexClient::lessAiEnabled() {
  return s_lessAiEnabled;
}

QString YandexClient::normalizeApiPath(const QString &pathOrUrl) {
  const QString input = pathOrUrl.trimmed();

  if (input.isEmpty() || hasUnsafeUrlChars(input)) return {};
  if (input.startsWith(QLatin1Char('/'))) {
    if (input.startsWith(QStringLiteral("//"))) return {};

    const QUrl url(QString::fromLatin1(YandexApiBaseUrl) + input);
    if (!isApiUrl(url)) return {};

    return input;
  }

  // Не начинается с "/": допустим только абсолютный URL нашего API.
  // Строку без схемы (например, "tracks") не склеиваем с базовым адресом:
  // так можно было бы получить чужой хост вроде api.music.yandex.net.evil.
  const QUrl url(input);
  if (!isApiUrl(url)) return {};

  QString path = url.path(QUrl::FullyEncoded);
  if (path.isEmpty()) path = QStringLiteral("/");
  if (!path.startsWith(QLatin1Char('/')) || path.startsWith(QStringLiteral("//"))) return {};

  const QString query = url.query(QUrl::FullyEncoded);
  if (!query.isEmpty()) path += QLatin1Char('?') + query;

  return path;
}

bool YandexClient::isTrustedExternalUrl(const QUrl &url) {
  return url.isValid() && url.userInfo().isEmpty() &&
         url.scheme().compare(QLatin1String("https"), Qt::CaseInsensitive) == 0 &&
         (url.port() == -1 || url.port() == 443) && isYandexDomain(url.host());
}

QNetworkRequest YandexClient::createRequest(
    const QString &path) const {
  const QString normalizedPath = normalizeApiPath(path);
  QUrl url;

  if (!normalizedPath.isEmpty())
    url = QUrl(QString::fromLatin1(YandexApiBaseUrl) + normalizedPath);

  QNetworkRequest request{url};

  // Недопустимый адрес не превращаем в запрос с токеном: пустой URL
  // гарантирует ошибку до отправки, заголовок Authorization не ставим.
  if (url.isEmpty() || !isApiUrl(url)) return request;

  request.setTransferTimeout(Network::kApiTransferTimeoutMs);

  request.setHeader(
      QNetworkRequest::ContentTypeHeader,
      "application/json");

  request.setAttribute(
      QNetworkRequest::Http2AllowedAttribute,
      false);

  // Заголовок Authorization несёт токен: редирект допустим только на тот же
  // origin, иначе Qt перенесёт токен на хост из Location.
  request.setAttribute(
      QNetworkRequest::RedirectPolicyAttribute,
      QNetworkRequest::SameOriginRedirectPolicy);

  if (hasToken()) {
    request.setRawHeader(
        "Authorization",
        QByteArray("OAuth ") +
            m_token.toUtf8());
  }

  // Веб-клиент: сервер отдаёт полные треки вместо рекламной заглушки,
  // которую подставляет мобильному клиенту.
  request.setRawHeader(
      "X-Yandex-Music-Client",
      "Web");

  if (s_lessAiEnabled && normalizedPath.startsWith(QLatin1String("/rotor/"))) {
    request.setRawHeader(
        "X-Yandex-Music-AI-Content-Rate",
        "reduced");
  }

  return request;
}

QNetworkRequest YandexClient::createExternalRequest(const QUrl &url) const {
  if (!isTrustedExternalUrl(url)) return QNetworkRequest();

  QNetworkRequest request{url};
  request.setTransferTimeout(Network::kApiTransferTimeoutMs);
  request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
  request.setAttribute(QNetworkRequest::Http2AllowedAttribute, false);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  request.setRawHeader("X-Yandex-Music-Client", "Web");

  // Authorization намеренно не ставится: внешний адрес пришёл из ответа API,
  // ему нельзя доверять токен.
  return request;
}

QNetworkReply *YandexClient::getExternal(const QUrl &url) {
  return new RetryingReply(&m_networkManager, createExternalRequest(url));
}

QNetworkReply *YandexClient::get(
    const QString &path) {
  // GET идемпотентен: временные сбои и 429/5xx повторяются автоматически.
  return new RetryingReply(&m_networkManager, createRequest(path));
}

QNetworkReply *YandexClient::post(
    const QString &path,
    const QJsonObject &body) {
  const QJsonDocument document(body);

  return m_networkManager.post(
      createRequest(path),
      document.toJson(
          QJsonDocument::Compact));
}

QNetworkReply *YandexClient::put(
    const QString &path,
    const QJsonObject &body) {
  const QJsonDocument document(body);

  return m_networkManager.put(
      createRequest(path),
      document.toJson(
          QJsonDocument::Compact));
}

QNetworkReply *YandexClient::sendJsonRequest(
    const QByteArray &verb,
    const QString &path,
    const QJsonObject &body) {
  return m_networkManager.sendCustomRequest(
      createRequest(path),
      verb,
      QJsonDocument(body).toJson(
          QJsonDocument::Compact));
}

QNetworkReply *YandexClient::postForm(
    const QString &path,
    const QUrlQuery &body) {
  QNetworkRequest request =
      createRequest(path);

  request.setHeader(
      QNetworkRequest::ContentTypeHeader,
      "application/x-www-form-urlencoded");

  return m_networkManager.post(
      request,
      body.query(
          QUrl::FullyEncoded)
          .toUtf8());
}

QNetworkReply *YandexClient::rawPost(
    const QNetworkRequest &request,
    const QByteArray &data) {
  return m_networkManager.post(
      request,
      data);
}
