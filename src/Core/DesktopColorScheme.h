#pragma once

#include <QObject>
#include <Qt>

class DesktopColorScheme : public QObject {
  Q_OBJECT

public:
  static DesktopColorScheme &instance();

  Qt::ColorScheme scheme() const;
  static Qt::ColorScheme resolved();

  void setScheme(Qt::ColorScheme scheme);

signals:
  void changed();

private:
  explicit DesktopColorScheme(QObject *parent = nullptr);

  Qt::ColorScheme m_scheme = Qt::ColorScheme::Unknown;
};
