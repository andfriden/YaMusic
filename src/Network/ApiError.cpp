#include "ApiError.h"

#include <QCoreApplication>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace {

QString translated(const char *text) {
  return QCoreApplication::translate("YaMusic", text);
}

} // namespace

QString Network::describeApiError(int statusCode, const QString &fallback) {
  if (statusCode == 401) {
    return translated("Сессия истекла — войдите заново");
  }
  if (statusCode == 403) {
    return translated("Нет доступа к этому действию");
  }
  if (statusCode == 404) {
    return translated("Яндекс Музыка не нашла запрошенное");
  }
  if (statusCode == 429) {
    return translated("Слишком много запросов — попробуйте позже");
  }
  if (statusCode >= 500 && statusCode <= 599) {
    return translated("Сервер Яндекс Музыки временно недоступен");
  }

  return fallback;
}

QString Network::describeReplyError(QNetworkReply *reply) {
  if (reply == nullptr) return {};

  const int statusCode =
      reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

  return describeApiError(statusCode, reply->errorString());
}
