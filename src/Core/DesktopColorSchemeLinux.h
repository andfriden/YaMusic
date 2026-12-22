#pragma once

#include <QObject>
#include <QString>
#include <QVariant>

class QDBusVariant;

class DesktopColorSchemeLinux : public QObject {
  Q_OBJECT

public:
  explicit DesktopColorSchemeLinux(QObject *parent = nullptr);

private slots:
  void onSettingChanged(const QString &ns, const QString &key, const QDBusVariant &value);

private:
  void read(const QString &method);
  void set(const QVariant &value);
};
