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
}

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

QNetworkRequest YandexClient::createRequest(
    const QString &path) const {
  QUrl url;

  if (path.startsWith("http://") ||
      path.startsWith("https://")) {
    url = QUrl(path);
  } else {
    url = QUrl(
        QString(YandexApiBaseUrl) + path);
  }

  QNetworkRequest request{url};
  request.setTransferTimeout(Network::kApiTransferTimeoutMs);

  request.setHeader(
      QNetworkRequest::ContentTypeHeader,
      "application/json");

  request.setAttribute(
      QNetworkRequest::Http2AllowedAttribute,
      false);

  if (hasToken()) {
    request.setRawHeader(
        "Authorization",
        QByteArray("OAuth ") +
            m_token.toUtf8());
  }

  request.setRawHeader(
      "X-Yandex-Music-Client",
      "YandexMusicAndroid/24023621");

  if (s_lessAiEnabled && path.startsWith(QLatin1String("/rotor/"))) {
    request.setRawHeader(
        "X-Yandex-Music-AI-Content-Rate",
        "reduced");
  }

  return request;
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
