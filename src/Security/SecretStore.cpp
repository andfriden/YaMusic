// glib/libsecret объявляют поле signals, а Qt определяет signals как макрос.
// Поэтому glib-заголовки включаем раньше Qt.
#if defined(YAMUSIC_HAVE_LIBSECRET)
#include <libsecret/secret.h>
#endif

#include "SecretStore.h"

#include <QSettings>

#if defined(Q_OS_MACOS)
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
#endif

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
// windows.h даёт базовые типы, wincrypt.h — DATA_BLOB для DPAPI.
#include <windows.h>
#include <wincrypt.h>
#include <dpapi.h>
#endif

namespace {

constexpr auto kService = "YaMusic";
bool g_testMode = false;

QString settingsKey(const QString &account) {
  return QStringLiteral("secrets/") + account;
}

QString settingsRead(const QString &account) {
  QSettings settings;
  return settings.value(settingsKey(account)).toString();
}

bool settingsWrite(const QString &account, const QString &secret) {
  QSettings settings;
  settings.setValue(settingsKey(account), secret);
  settings.sync();
  return settings.status() == QSettings::NoError;
}

bool settingsRemove(const QString &account) {
  QSettings settings;
  settings.remove(settingsKey(account));
  settings.sync();
  return settings.status() == QSettings::NoError;
}

#if defined(Q_OS_WIN)
// DPAPI шифрует данные ключом текущего пользователя: расшифровать их
// может только он же на этой машине. Шифротекст (QByteArray) QSettings
// хранит в реестре как REG_BINARY, в INI — в base64.
QByteArray dpapiProtect(const QByteArray &plain) {
  DATA_BLOB input{static_cast<DWORD>(plain.size()),
                  reinterpret_cast<BYTE *>(const_cast<char *>(plain.constData()))};
  DATA_BLOB output{};

  if (!CryptProtectData(&input, L"YaMusic", nullptr, nullptr, nullptr,
                        CRYPTPROTECT_UI_FORBIDDEN, &output)) {
    return {};
  }

  const QByteArray cipher(reinterpret_cast<const char *>(output.pbData), int(output.cbData));
  LocalFree(output.pbData);
  return cipher;
}

QByteArray dpapiUnprotect(const QByteArray &cipher) {
  if (cipher.isEmpty()) return {};

  DATA_BLOB input{static_cast<DWORD>(cipher.size()),
                  reinterpret_cast<BYTE *>(const_cast<char *>(cipher.constData()))};
  DATA_BLOB output{};

  if (!CryptUnprotectData(&input, nullptr, nullptr, nullptr, nullptr,
                          CRYPTPROTECT_UI_FORBIDDEN, &output)) {
    return {};
  }

  const QByteArray plain(reinterpret_cast<const char *>(output.pbData), int(output.cbData));
  LocalFree(output.pbData);
  return plain;
}

QString dpapiRead(const QString &account) {
  const QByteArray stored = QSettings().value(settingsKey(account)).toByteArray();
  return QString::fromUtf8(dpapiUnprotect(stored));
}

bool dpapiWrite(const QString &account, const QString &secret) {
  const QByteArray cipher = dpapiProtect(secret.toUtf8());

  if (cipher.isEmpty()) return false;

  QSettings settings;
  settings.setValue(settingsKey(account), cipher);
  settings.sync();
  return settings.status() == QSettings::NoError;
}
#endif

#if defined(Q_OS_MACOS)
// Keychain привязан к подписи приложения: у ad-hoc сборки она меняется
// при каждой пересборке, и чтение потребовало бы подтверждения.
bool hasStableSignature() {
  SecCodeRef self = nullptr;
  if (SecCodeCopySelf(kSecCSDefaultFlags, &self) != errSecSuccess) return false;

  bool stable = false;
  CFDictionaryRef information = nullptr;

  if (SecCodeCopySigningInformation(self, kSecCSSigningInformation, &information) ==
      errSecSuccess) {
    const auto flags = static_cast<CFNumberRef>(
        CFDictionaryGetValue(information, kSecCodeInfoFlags));
    uint32_t value = 0;

    if (flags != nullptr && CFNumberGetValue(flags, kCFNumberSInt32Type, &value)) {
      stable = (value & kSecCodeSignatureAdhoc) == 0;
    }

    CFRelease(information);
  }

  CFRelease(self);
  return stable;
}

CFDictionaryRef keychainQuery(const CFStringRef service, const CFStringRef accountRef) {
  const void *keys[] = {kSecClass, kSecAttrService, kSecAttrAccount};
  const void *values[] = {kSecClassGenericPassword, service, accountRef};

  return CFDictionaryCreate(nullptr, keys, values, 3, &kCFTypeDictionaryKeyCallBacks,
                            &kCFTypeDictionaryValueCallBacks);
}

QString keychainRead(const QString &account) {
  const CFStringRef service = QString::fromLatin1(kService).toCFString();
  const CFStringRef accountRef = account.toCFString();

  const void *keys[] = {kSecClass, kSecAttrService, kSecAttrAccount, kSecReturnData,
                        kSecMatchLimit};
  const void *values[] = {kSecClassGenericPassword, service, accountRef, kCFBooleanTrue,
                          kSecMatchLimitOne};
  CFDictionaryRef query = CFDictionaryCreate(nullptr, keys, values, 5,
                                             &kCFTypeDictionaryKeyCallBacks,
                                             &kCFTypeDictionaryValueCallBacks);

  CFTypeRef result = nullptr;
  const OSStatus status = SecItemCopyMatching(query, &result);

  CFRelease(query);
  CFRelease(service);
  CFRelease(accountRef);

  if (status != errSecSuccess || result == nullptr) {
    if (result != nullptr) CFRelease(result);
    return {};
  }

  QString secret;

  if (CFGetTypeID(result) == CFDataGetTypeID()) {
    const auto data = static_cast<CFDataRef>(result);
    secret = QString::fromUtf8(reinterpret_cast<const char *>(CFDataGetBytePtr(data)),
                               int(CFDataGetLength(data)));
  }

  CFRelease(result);
  return secret;
}

bool keychainWrite(const QString &account, const QString &secret) {
  const QByteArray bytes = secret.toUtf8();
  const CFDataRef data = CFDataCreate(
      nullptr, reinterpret_cast<const UInt8 *>(bytes.constData()), bytes.size());
  const CFStringRef service = QString::fromLatin1(kService).toCFString();
  const CFStringRef accountRef = account.toCFString();

  CFDictionaryRef query = keychainQuery(service, accountRef);

  const void *addKeys[] = {kSecClass, kSecAttrService, kSecAttrAccount, kSecValueData};
  const void *addValues[] = {kSecClassGenericPassword, service, accountRef, data};
  CFDictionaryRef attributes = CFDictionaryCreate(nullptr, addKeys, addValues, 4,
                                                  &kCFTypeDictionaryKeyCallBacks,
                                                  &kCFTypeDictionaryValueCallBacks);

  OSStatus status = SecItemAdd(attributes, nullptr);

  if (status == errSecDuplicateItem) {
    const void *updateKeys[] = {kSecValueData};
    const void *updateValues[] = {data};
    CFDictionaryRef update = CFDictionaryCreate(nullptr, updateKeys, updateValues, 1,
                                                &kCFTypeDictionaryKeyCallBacks,
                                                &kCFTypeDictionaryValueCallBacks);

    status = SecItemUpdate(query, update);
    CFRelease(update);
  }

  CFRelease(attributes);
  CFRelease(query);
  CFRelease(data);
  CFRelease(service);
  CFRelease(accountRef);

  return status == errSecSuccess;
}

bool keychainRemove(const QString &account) {
  const CFStringRef service = QString::fromLatin1(kService).toCFString();
  const CFStringRef accountRef = account.toCFString();
  CFDictionaryRef query = keychainQuery(service, accountRef);

  const OSStatus status = SecItemDelete(query);

  CFRelease(query);
  CFRelease(service);
  CFRelease(accountRef);

  return status == errSecSuccess || status == errSecItemNotFound;
}
#else
// На остальных платформах Keychain нет: эти функции не вызываются
// (useSystemStore() туда не доходит), но должны существовать для сборки.
QString keychainRead(const QString &) {
  return {};
}

bool keychainWrite(const QString &, const QString &) {
  return false;
}

bool keychainRemove(const QString &) {
  return true;
}
#endif

#if defined(YAMUSIC_HAVE_LIBSECRET)
// libsecret работает через Secret Service (GNOME Keyring, KWallet).
// Если сервис не запущен, вызовы возвращают ошибку — тогда SecretStore
// откатывается на настройки, как на платформах без хранилища.
const SecretSchema *libsecretSchema() {
  static const SecretSchema schema = {
      "org.yamusic.Secret",
      SECRET_SCHEMA_NONE,
      {
          {"account", SECRET_SCHEMA_ATTRIBUTE_STRING},
          {nullptr, SECRET_SCHEMA_ATTRIBUTE_STRING},
      },
  };

  return &schema;
}

QString libsecretRead(const QString &account) {
  GError *error = nullptr;
  gchar *value = secret_password_lookup_sync(libsecretSchema(), nullptr, &error, "account",
                                             account.toUtf8().constData(), nullptr);

  if (error != nullptr) g_error_free(error);
  if (value == nullptr) return {};

  const QString secret = QString::fromUtf8(value);
  secret_password_free(value);
  return secret;
}

bool libsecretWrite(const QString &account, const QString &secret) {
  GError *error = nullptr;
  const gboolean stored = secret_password_store_sync(
      libsecretSchema(), SECRET_COLLECTION_DEFAULT, "YaMusic", secret.toUtf8().constData(),
      nullptr, &error, "account", account.toUtf8().constData(), nullptr);

  if (error != nullptr) g_error_free(error);
  return stored;
}

bool libsecretRemove(const QString &account) {
  GError *error = nullptr;
  const gboolean removed = secret_password_clear_sync(
      libsecretSchema(), nullptr, &error, "account", account.toUtf8().constData(), nullptr);

  if (error != nullptr) g_error_free(error);
  return removed;
}
#endif

// Системное хранилище секретов: Keychain на macOS, DPAPI на Windows,
// libsecret на Linux.
bool useSystemStore() {
  if (g_testMode) return false;
#if defined(Q_OS_MACOS)
  return SecretStore::keychainAvailable();
#elif defined(Q_OS_WIN) || defined(YAMUSIC_HAVE_LIBSECRET)
  return true;
#else
  return false;
#endif
}

QString systemStoreRead(const QString &account) {
#if defined(Q_OS_MACOS)
  return keychainRead(account);
#elif defined(Q_OS_WIN)
  return dpapiRead(account);
#elif defined(YAMUSIC_HAVE_LIBSECRET)
  return libsecretRead(account);
#else
  return {};
#endif
}

bool systemStoreWrite(const QString &account, const QString &secret) {
#if defined(Q_OS_MACOS)
  return keychainWrite(account, secret);
#elif defined(Q_OS_WIN)
  return dpapiWrite(account, secret);
#elif defined(YAMUSIC_HAVE_LIBSECRET)
  return libsecretWrite(account, secret);
#else
  return false;
#endif
}

bool systemStoreRemove(const QString &account) {
#if defined(Q_OS_MACOS)
  return keychainRemove(account);
#elif defined(YAMUSIC_HAVE_LIBSECRET)
  return libsecretRemove(account);
#else
  // Шифротекст и открытые значения хранятся в тех же настройках:
  // удаляет settingsRemove.
  return true;
#endif
}

} // namespace

bool SecretStore::keychainAvailable() {
#if defined(Q_OS_MACOS)
  static const bool available = hasStableSignature();
  return available;
#else
  return false;
#endif
}

void SecretStore::setTestMode(bool enabled) {
  g_testMode = enabled;
}

QString SecretStore::read(const QString &account) {
  if (useSystemStore()) {
    QString secret = systemStoreRead(account);
    if (!secret.isEmpty()) return secret;

    // Перенос из открытых настроек: после успешной записи в системное
    // хранилище открытая копия удаляется.
    secret = settingsRead(account);
    if (!secret.isEmpty() && systemStoreWrite(account, secret)) {
      settingsRemove(account);
      return secret;
    }
    return secret;
  }

  return settingsRead(account);
}

bool SecretStore::write(const QString &account, const QString &secret) {
  if (useSystemStore() && systemStoreWrite(account, secret)) {
    settingsRemove(account);
    return true;
  }

  return settingsWrite(account, secret);
}

bool SecretStore::remove(const QString &account) {
  bool ok = true;

  if (useSystemStore()) ok = systemStoreRemove(account);

  return settingsRemove(account) && ok;
}
