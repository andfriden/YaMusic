#include "SecretStore.h"

#include <QSettings>

#if defined(Q_OS_MACOS)
#include <CoreFoundation/CoreFoundation.h>
#include <Security/Security.h>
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
// (useKeychain() всегда false), но должны существовать для сборки.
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

bool useKeychain() {
  if (g_testMode) return false;
#if defined(Q_OS_MACOS)
  return SecretStore::keychainAvailable();
#else
  return false;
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
  if (useKeychain()) {
    QString secret = keychainRead(account);
    if (!secret.isEmpty()) return secret;

    // Перенос из QSettings: после успешной записи в Keychain открытая
    // копия удаляется.
    secret = settingsRead(account);
    if (!secret.isEmpty() && keychainWrite(account, secret)) {
      settingsRemove(account);
      return secret;
    }
    return secret;
  }

  return settingsRead(account);
}

bool SecretStore::write(const QString &account, const QString &secret) {
  if (useKeychain() && keychainWrite(account, secret)) {
    settingsRemove(account);
    return true;
  }

  return settingsWrite(account, secret);
}

bool SecretStore::remove(const QString &account) {
  bool ok = true;

  if (useKeychain()) ok = keychainRemove(account);

  return settingsRemove(account) && ok;
}
