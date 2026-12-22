#include "DesktopColorSchemeLinux.h"

#include "DesktopColorScheme.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusVariant>
#include <QGuiApplication>
#include <QVariant>

namespace {

const QString kService = QStringLiteral("org.freedesktop.portal.Desktop");
const QString kPath = QStringLiteral("/org/freedesktop/portal/desktop");
const QString kInterface = QStringLiteral("org.freedesktop.portal.Settings");
const QString kNamespace = QStringLiteral("org.freedesktop.appearance");
const QString kKey = QStringLiteral("color-scheme");

} // namespace

DesktopColorSchemeLinux::DesktopColorSchemeLinux(QObject *parent) : QObject(parent) {
  if (qobject_cast<QGuiApplication *>(QCoreApplication::instance()) == nullptr) return;

  const QString platform = QGuiApplication::platformName();
  if (platform == QLatin1String("offscreen") || platform == QLatin1String("minimal")) return;

  QDBusConnection bus = QDBusConnection::sessionBus();
  if (!bus.isConnected()) return;

  bus.connect(kService, kPath, kInterface, QStringLiteral("SettingChanged"), this,
              SLOT(onSettingChanged(QString,QString,QDBusVariant)));
  read(QStringLiteral("ReadOne"));
}

void DesktopColorSchemeLinux::onSettingChanged(const QString &ns, const QString &key,
                                               const QDBusVariant &value) {
  if (ns == kNamespace && key == kKey) set(value.variant());
}

void DesktopColorSchemeLinux::read(const QString &method) {
  QDBusMessage call = QDBusMessage::createMethodCall(kService, kPath, kInterface, method);
  call << kNamespace << kKey;

  auto *watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(call), this);

  connect(watcher, &QDBusPendingCallWatcher::finished, this,
          [this, method](QDBusPendingCallWatcher *done) {
            done->deleteLater();

            const QDBusPendingReply<QDBusVariant> reply = *done;
            if (reply.isError()) {
              if (method == QLatin1String("ReadOne")) read(QStringLiteral("Read"));
              return;
            }

            QVariant value = reply.value().variant();
            if (value.canConvert<QDBusVariant>()) {
              value = value.value<QDBusVariant>().variant();
            }
            set(value);
          });
}

void DesktopColorSchemeLinux::set(const QVariant &value) {
  const uint code = value.toUInt();
  const Qt::ColorScheme scheme = code == 1 ? Qt::ColorScheme::Dark
                                            : code == 2 ? Qt::ColorScheme::Light
                                                        : Qt::ColorScheme::Unknown;
  DesktopColorScheme::instance().setScheme(scheme);
}
