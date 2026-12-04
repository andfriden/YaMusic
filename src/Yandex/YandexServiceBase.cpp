#include "YandexServiceBase.h"
#include "../Network/ApiError.h"
#include "Auth/YandexAuth.h"
#include "Parsers.h"
#include "YandexClient.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkReply>

YandexServiceBase::YandexServiceBase(YandexAuth *auth, QObject *parent)
    : QObject(parent), m_auth(auth), m_yandexClient(new YandexClient(this)) {
  Q_ASSERT(m_auth);
}

// TODO(YM-2242): сообщать об отсутствии авторизации отдельным сигналом, а не только false.
bool YandexServiceBase::ensureAuthenticated() {
  if (!m_auth->isAuthenticated()) {
    return false;
  }

  m_yandexClient->setToken(m_auth->token());
  return true;
}

QJsonObject YandexServiceBase::readResultObject(QNetworkReply *reply, const QString &subject,
                                                QString *error) {
  const QByteArray data = reply->readAll();

  if (reply->error() != QNetworkReply::NoError) {
    if (error != nullptr) *error = Network::describeReplyError(reply);
    return {};
  }

  QJsonParseError parseError;
  const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

  if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
    if (error != nullptr) {
      *error = QCoreApplication::translate("YaMusic", "Некорректный ответ %1").arg(subject);
    }
    return {};
  }

  return unwrapResult(document);
}