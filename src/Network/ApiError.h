#pragma once

#include <QString>

class QNetworkReply;

// Понятные сообщения об ошибках API: код ответа важнее текста Qt, который
// пользователю ничего не говорит («Server replied: 500»).
namespace Network {

QString describeApiError(int statusCode, const QString &fallback);
QString describeReplyError(QNetworkReply *reply);

} // namespace Network
