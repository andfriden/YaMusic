#pragma once

#include <QByteArray>
#include <QString>

namespace WebRemote {

// 128 случайных бит из системного генератора, base64url без выравнивания.
// Ключ никогда не пишется в журнал.
QString newKey();

// Проверяет заголовок Authorization ("Bearer <key>") за время, не зависящее
// от того, в каком месте строки они различаются. Для пустого ключа — false.
bool authorizes(const QByteArray &authorization, const QString &key);

} // namespace WebRemote
