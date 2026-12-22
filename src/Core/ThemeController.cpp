#include "ThemeController.h"

#include "DesktopColorScheme.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QSettings>
#include <QStyleHints>

namespace {

const char kModeKey[] = "theme/mode";
const char kLegacyDarkKey[] = "theme/dark";

QString normalizeMode(const QString &mode) {
  const QString value = mode.trimmed().toLower();

  if (value == QLatin1String("light") || value == QLatin1String("dark") ||
      value == QLatin1String("system")) {
    return value;
  }

  return QStringLiteral("system");
}

} // namespace

ThemeController::ThemeController(QObject *parent) : QObject(parent) {
  QSettings settings;
  const QString storedMode = settings.value(QString::fromLatin1(kModeKey)).toString();

  if (settings.contains(QString::fromLatin1(kModeKey)) && !storedMode.trimmed().isEmpty()) {
    m_themeMode = normalizeMode(storedMode);
  } else if (settings.contains(QString::fromLatin1(kLegacyDarkKey))) {
    m_themeMode = settings.value(QString::fromLatin1(kLegacyDarkKey)).toBool()
                      ? QStringLiteral("dark")
                      : QStringLiteral("light");
  } else {
    m_themeMode = QStringLiteral("system");
  }

  m_darkTheme = resolveDarkTheme();

  if (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr) {
    if (QStyleHints *hints = QGuiApplication::styleHints()) {
      connect(hints, &QStyleHints::colorSchemeChanged, this,
              [this]() { updateFromSystemTheme(); });
    }
  }

  connect(&DesktopColorScheme::instance(), &DesktopColorScheme::changed, this,
          [this]() { updateFromSystemTheme(); });
}

QString ThemeController::themeMode() const {
  return m_themeMode;
}

bool ThemeController::darkTheme() const {
  return m_darkTheme;
}

void ThemeController::setThemeMode(const QString &mode) {
  const QString value = normalizeMode(mode);
  if (m_themeMode == value) return;

  const bool previousDark = m_darkTheme;
  m_themeMode = value;
  m_darkTheme = resolveDarkTheme();

  QSettings settings;
  settings.setValue(QString::fromLatin1(kModeKey), m_themeMode);
  settings.setValue(QString::fromLatin1(kLegacyDarkKey), m_darkTheme);

  emit themeModeChanged();

  if (m_darkTheme != previousDark) emit darkThemeChanged();
}

void ThemeController::setDarkTheme(bool dark) {
  const QString mode = dark ? QStringLiteral("dark") : QStringLiteral("light");
  if (m_themeMode == mode) return;

  setThemeMode(mode);
}

void ThemeController::updateFromSystemTheme() {
  if (m_themeMode != QLatin1String("system")) return;

  const bool dark = resolveDarkTheme();
  if (m_darkTheme == dark) return;

  m_darkTheme = dark;

  QSettings settings;
  settings.setValue(QString::fromLatin1(kLegacyDarkKey), m_darkTheme);

  emit darkThemeChanged();
}

bool ThemeController::resolveDarkTheme() const {
  if (m_themeMode == QLatin1String("dark")) return true;
  if (m_themeMode == QLatin1String("light")) return false;

  return DesktopColorScheme::resolved() == Qt::ColorScheme::Dark;
}
