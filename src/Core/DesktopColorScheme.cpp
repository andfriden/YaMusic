#include "DesktopColorScheme.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QStyleHints>

#if defined(Q_OS_LINUX)
#include "DesktopColorSchemeLinux.h"
#endif

DesktopColorScheme::DesktopColorScheme(QObject *parent) : QObject(parent) {
#if defined(Q_OS_LINUX)
  new DesktopColorSchemeLinux(this);
#endif
}

DesktopColorScheme &DesktopColorScheme::instance() {
  static DesktopColorScheme instance;
  return instance;
}

Qt::ColorScheme DesktopColorScheme::scheme() const {
  return m_scheme;
}

Qt::ColorScheme DesktopColorScheme::resolved() {
  Qt::ColorScheme qtScheme = Qt::ColorScheme::Unknown;

  if (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) != nullptr) {
    if (QStyleHints *hints = QGuiApplication::styleHints()) {
      qtScheme = hints->colorScheme();
    }
  }

  if (qtScheme != Qt::ColorScheme::Unknown) return qtScheme;

  return instance().scheme();
}

void DesktopColorScheme::setScheme(Qt::ColorScheme scheme) {
  if (m_scheme == scheme) return;

  m_scheme = scheme;
  emit changed();
}
