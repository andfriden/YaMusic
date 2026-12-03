#include "YandexTokenStorage.h"

#include "../../Security/SecretStore.h"

#include <QSettings>

#if defined(Q_OS_MACOS)
#include <CoreFoundation/CoreFoundation.h>
#endif

namespace {
constexpr const char *OrganizationName = "my.appyamusic";
constexpr const char *ApplicationName = "appYaMusic";
constexpr const char *TokenKey = "yandex/token";

// Тестовый режим: QSettings уходят в отдельные имена, а macOS Preferences
// (перенос и очистка старых доменов) не трогаются вовсе.
bool g_testMode = false;

QString organizationName() {
  return g_testMode ? QStringLiteral("YaMusicTokenTests")
                    : QString::fromLatin1(OrganizationName);
}

QString applicationName() {
  return g_testMode ? QStringLiteral("appYaMusicTests")
                    : QString::fromLatin1(ApplicationName);
}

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
  if (g_testMode) return {};
#if defined(Q_OS_MACOS)
  return legacyTokenFromPreferences();
#else
  QSettings settings(QString(), QStringLiteral("appYaMusic"));
  return settings.value(TokenKey).toString();
#endif
}

void clearLegacyToken() {
  if (g_testMode) return;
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

void YandexTokenStorage::setTestMode(bool enabled) {
  g_testMode = enabled;
}

QString YandexTokenStorage::load() {
  if (!g_testMode) {
    QString token = SecretStore::read(QString::fromLatin1(TokenKey)).trimmed();
    if (!token.isEmpty()) return token;

    // Миграция из прежнего хранилища QSettings: токен лежал в явном
    // домене настроек и переносится в SecretStore.
    QSettings settings(organizationName(), applicationName());
    token = settings.value(TokenKey).toString().trimmed();

    if (!token.isEmpty()) {
      saveToken(token);
      settings.remove(TokenKey);
      settings.sync();
      return token;
    }

    token = loadLegacyToken().trimmed();
    if (token.isEmpty()) return {};

    saveToken(token);
    return token;
  }

  QSettings settings(organizationName(), applicationName());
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

  if (!g_testMode) return SecretStore::write(QString::fromLatin1(TokenKey), token);

  QSettings settings(organizationName(), applicationName());
  settings.setValue(TokenKey, token);
  settings.sync();
  return settings.status() == QSettings::NoError;
}

bool YandexTokenStorage::clearToken() {
  if (!g_testMode) {
    SecretStore::remove(QString::fromLatin1(TokenKey));

    // Подчищаем копии прежних версий, иначе миграция вернёт токен.
    QSettings settings(organizationName(), applicationName());
    settings.remove(TokenKey);
    settings.sync();

    clearLegacyToken();
    return settings.status() == QSettings::NoError;
  }

  QSettings settings(organizationName(), applicationName());
  settings.remove(TokenKey);
  settings.sync();

  // Иначе при следующем запуске перенос вернул бы старый токен.
  clearLegacyToken();

  return settings.status() == QSettings::NoError;
}
