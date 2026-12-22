#pragma once

#include <QHostAddress>
#include <QList>
#include <QString>
#include <QStringList>

namespace WebRemote {

// Адреса этого устройства, по которым другая машина в локальной сети может
// к нему подключиться, начиная с самых вероятных. Интерфейсов бывает
// несколько (Wi-Fi, точка доступа, кабель, VPN), и заранее неизвестно, в
// каком из них находится телефон гостя: интерфейс показывает один адрес и
// даёт перейти к следующему.
struct Interface {
  enum class Kind { Wifi, Ethernet, Other, Virtual };
  QString name;
  Kind kind = Kind::Other;
  bool up = true;
  bool loopback = false;
  QList<QPair<QHostAddress, int>> addresses; // с длиной префикса
};

QList<Interface> interfaces();

// Частные IPv4-адреса: сначала Wi-Fi и Ethernet, виртуальные (VPN, контейнеры,
// мосты) в конце, остальные в порядке системы.
QStringList rank(const QList<Interface> &interfaces);

// `hosts`, в котором `worked` идёт первым, если он ещё среди них.
QStringList withWorkedFirst(QStringList hosts, const QString &worked);

// Адрес локальной сети: петлевой, частный, link-local или из подсети, на
// которой это устройство находится само. IPv4 в оболочке IPv6 тоже считается.
bool isLocalPeer(const QHostAddress &peer, const QList<Interface> &interfaces);

} // namespace WebRemote
