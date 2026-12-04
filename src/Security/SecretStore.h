#pragma once

#include <QString>

// Секреты приложения (токен Яндекса, пароль прокси).
//
// macOS: Keychain для сборок со стабильной подписью. Windows: DPAPI под
// текущим пользователем. Ad-hoc и неподписанные сборки macOS, а также Linux
// используют QSettings: Keychain привязан к подписи, и после каждой
// пересборки доступ к нему пришлось бы выдавать заново. Тесты принудительно
// работают через QSettings.
namespace SecretStore {

bool keychainAvailable();

QString read(const QString &account);
bool write(const QString &account, const QString &secret);
bool remove(const QString &account);

// Тесты: не трогать настоящий Keychain.
void setTestMode(bool enabled);

} // namespace SecretStore
