#pragma once

#include <QObject>
#include <QString>

class ThemeController : public QObject {
  Q_OBJECT

  Q_PROPERTY(QString themeMode READ themeMode WRITE setThemeMode NOTIFY themeModeChanged)
  Q_PROPERTY(bool darkTheme READ darkTheme WRITE setDarkTheme NOTIFY darkThemeChanged)

public:
  explicit ThemeController(QObject *parent = nullptr);

  QString themeMode() const;
  bool darkTheme() const;

  Q_INVOKABLE void setThemeMode(const QString &mode);
  Q_INVOKABLE void setDarkTheme(bool dark);

signals:
  void themeModeChanged();
  void darkThemeChanged();

private:
  void updateFromSystemTheme();
  bool resolveDarkTheme() const;

  QString m_themeMode = QStringLiteral("system");
  bool m_darkTheme = false;
};
