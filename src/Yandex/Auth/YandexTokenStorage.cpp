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
// домен из bundle id, на Windows и Linux — программа без организации.
// После перехода на явные имена домен сменился, поэтому старый токен
// читаем отдельно и переносим в текущее хранилище. Домен зависит от того,
// как назывался бандл: у сборок до 0.15 это "YaMusic", у промежуточных —
// имя цели или вариант, который подставляет Qt.
#if defined(Q_OS_MACOS)
QStringList legacyPreferenceDomains() {
  return {
      QStringLiteral("YaMusic"),
      QStringLiteral("appYaMusic"),
      QStringLiteral("com.yourcompany.appYaMusic"),
      QStringLiteral("my.appyamusic.appYaMusic"),
  };
}

QString preferenceString(const QString &domain, const char *key) {
  const CFStringRef cfKey = CFStringCreateWithCString(
      kCFAllocatorDefault, key, kCFStringEncodingUTF8);
  const CFStringRef cfDomain = domain.toCFString();

  CFPropertyListRef value = CFPreferencesCopyValue(
      cfKey, cfDomain, kCFPreferencesCurrentUser, kCFPreferencesAnyHost);

  CFRelease(cfKey);
  CFRelease(cfDomain);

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

// Пустая строка или заглушка вроде "-" токеном не считаются.
bool looksLikeToken(const QString &token) {
  const QString value = token.trimmed();
  return value.size() >= 16 && !value.contains(QLatin1Char(' '));
}

QString legacyTokenFromPreferences() {
  for (const QString &domain : legacyPreferenceDomains()) {
    // Qt пишет ключ "yandex/token" в plist как "yandex.token";
    // второй вариант мог остаться от ручной записи через defaults.
    for (const char *key : {"yandex.token", "yandex/token"}) {
      const QString token = preferenceString(domain, key).trimmed();
      if (looksLikeToken(token)) return token;
    }
  }
  return {};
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
  for (const QString &domain : legacyPreferenceDomains()) {
    const CFStringRef cfDomain = domain.toCFString();

    for (const char *key : {"yandex.token", "yandex/token"}) {
      const CFStringRef cfKey =
          CFStringCreateWithCString(kCFAllocatorDefault, key, kCFStringEncodingUTF8);
      CFPreferencesSetValue(cfKey, nullptr, cfDomain, kCFPreferencesCurrentUser,
                            kCFPreferencesAnyHost);
      CFRelease(cfKey);
    }

    CFPreferencesAppSynchronize(cfDomain);
    CFRelease(cfDomain);
  }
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
