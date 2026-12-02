#include "YandexTokenStorage.h"
#include <QSettings>

#if defined(Q_OS_MACOS)
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace {
constexpr const char *OrganizationName = "my.appyamusic";
constexpr const char *ApplicationName = "appYaMusic";
constexpr const char *TokenKey = "yandex/token";

// До версии 0.15 токен хранился настройками по умолчанию: на macOS это
// домен из bundle id и имени приложения, на Windows и Linux — программа
// без организации. После перехода на явные имена домен сменился, поэтому
// старый токен читаем отдельно и переносим в текущее хранилище.
#if defined(Q_OS_MACOS)
QString legacyTokenFromPreferences() {
  CFPropertyListRef value = CFPreferencesCopyValue(
      CFSTR("yandex.token"),
      CFSTR("my.appyamusic.appYaMusic"),
      kCFPreferencesCurrentUser,
      kCFPreferencesAnyHost);

  if (value == nullptr) return {};

  if (CFGetTypeID(value) != CFStringGetTypeID()) {
    CFRelease(value);
    return {};
  }

  const auto string = static_cast<CFStringRef>(value);
  const CFIndex capacity =
      CFStringGetMaximumSizeForEncoding(CFStringGetLength(string), kCFStringEncodingUTF8) + 1;
  QByteArray buffer(static_cast<int>(capacity), '\0');
  QString token;

  if (CFStringGetCString(string, buffer.data(), capacity, kCFStringEncodingUTF8))
    token = QString::fromUtf8(buffer.constData());

  CFRelease(value);
  return token;
}
#endif

QString loadLegacyToken() {
#if defined(Q_OS_MACOS)
  return legacyTokenFromPreferences();
#else
  QSettings settings(QString(), QStringLiteral("appYaMusic"));
  return settings.value(TokenKey).toString();
#endif
}

void clearLegacyToken() {
#if defined(Q_OS_MACOS)
  CFPreferencesSetValue(
      CFSTR("yandex.token"),
      nullptr,
      CFSTR("my.appyamusic.appYaMusic"),
      kCFPreferencesCurrentUser,
      kCFPreferencesAnyHost);
  CFPreferencesAppSynchronize(
      CFSTR("my.appyamusic.appYaMusic"));
#else
  QSettings settings(QString(), QStringLiteral("appYaMusic"));
  settings.remove(TokenKey);
  settings.sync();
#endif
}
} // namespace

QString YandexTokenStorage::load() {
  QSettings settings(OrganizationName, ApplicationName);
  QString token = settings.value(TokenKey).toString().trimmed();

  if (!token.isEmpty()) return token;

  token = loadLegacyToken().trimmed();

  if (token.isEmpty()) return {};

  saveToken(token);
  return token;
}

bool YandexTokenStorage::saveToken(const QString &token) {
  if (token.isEmpty()) {
    return false;
  }

  QSettings settings(OrganizationName, ApplicationName);
  settings.setValue(TokenKey, token);
  settings.sync();
  return settings.status() == QSettings::NoError;
}

bool YandexTokenStorage::clearToken() {
  QSettings settings(OrganizationName, ApplicationName);
  settings.remove(TokenKey);
  settings.sync();

  // Иначе при следующем запуске перенос вернул бы старый токен.
  clearLegacyToken();

  return settings.status() == QSettings::NoError;
}
