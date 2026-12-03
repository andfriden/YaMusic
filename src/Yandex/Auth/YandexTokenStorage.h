#pragma once

#include <QString>

class YandexTokenStorage {
public:
  static QString load();
  static bool saveToken(const QString &token);
  static bool clearToken();

  // Тесты: отдельные имена настроек и никаких обращений к настоящим
  // доменам macOS Preferences, иначе прогон тестов стирает токен.
  static void setTestMode(bool enabled);
};