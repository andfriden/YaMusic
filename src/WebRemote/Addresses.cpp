#include "Addresses.h"

#include <QNetworkInterface>
#include <QSet>

#include <algorithm>

namespace WebRemote {

namespace {

bool isMapped(const QHostAddress &address) {
  if (address.protocol() != QAbstractSocket::IPv6Protocol) return false;
  const Q_IPV6ADDR ip = address.toIPv6Address();
  return std::all_of(ip.c, ip.c + 10, [](quint8 byte) { return byte == 0; }) &&
         ip[10] == 0xff && ip[11] == 0xff;
}

bool hasVirtualName(const QString &name) {
  for (const char *prefix : {"docker", "br-", "veth", "virbr", "vmnet", "vboxnet",
                             "vEthernet", "tun", "tap", "wg", "utun", "tailscale",
                             "zt", "ppp"}) {
    if (name.startsWith(QLatin1StringView(prefix), Qt::CaseInsensitive)) return true;
  }
  return false;
}

Interface::Kind kindOf(const QNetworkInterface &device) {
  if (device.type() == QNetworkInterface::Virtual ||
      device.type() == QNetworkInterface::Ppp ||
      hasVirtualName(device.name()) || hasVirtualName(device.humanReadableName())) {
    return Interface::Kind::Virtual;
  }
  if (device.type() == QNetworkInterface::Wifi) return Interface::Kind::Wifi;
  if (device.type() == QNetworkInterface::Ethernet) return Interface::Kind::Ethernet;
  return Interface::Kind::Other;
}

int priority(Interface::Kind kind) {
  if (kind == Interface::Kind::Wifi || kind == Interface::Kind::Ethernet) return 0;
  if (kind == Interface::Kind::Virtual) return 2;
  return 1;
}

} // namespace

QList<Interface> interfaces() {
  QList<Interface> result;
  for (const auto &device : QNetworkInterface::allInterfaces()) {
    const auto flags = device.flags();
    Interface interface{device.name(), kindOf(device), flags.testFlag(QNetworkInterface::IsUp),
                        flags.testFlag(QNetworkInterface::IsLoopBack) ||
                            device.type() == QNetworkInterface::Loopback,
                        {}};
    for (const auto &entry : device.addressEntries()) {
      interface.addresses.append({entry.ip(), entry.prefixLength()});
    }
    result.append(std::move(interface));
  }
  return result;
}

QStringList rank(const QList<Interface> &interfaces) {
  QStringList groups[3];
  for (const auto &interface : interfaces) {
    if (!interface.up || interface.loopback) continue;
    auto &group = groups[priority(interface.kind)];
    for (const auto &[address, prefix] : interface.addresses) {
      Q_UNUSED(prefix);
      if (address.protocol() == QAbstractSocket::IPv4Protocol && address.isPrivateUse()) {
        group.append(address.toString());
      }
    }
  }

  QStringList result;
  QSet<QString> seen;
  for (const auto &group : groups) {
    for (const auto &host : group) {
      if (seen.contains(host)) continue;
      seen.insert(host);
      result.append(host);
    }
  }
  return result;
}

QStringList withWorkedFirst(QStringList hosts, const QString &worked) {
  const qsizetype index = hosts.indexOf(worked);
  if (index > 0) hosts.move(index, 0);
  return hosts;
}

bool isLocalPeer(const QHostAddress &peer, const QList<Interface> &interfaces) {
  const QHostAddress address =
      isMapped(peer) ? QHostAddress(peer.toIPv4Address()) : peer;
  const auto protocol = address.protocol();
  if ((protocol != QAbstractSocket::IPv4Protocol &&
       protocol != QAbstractSocket::IPv6Protocol) ||
      address == QHostAddress::AnyIPv4 || address == QHostAddress::AnyIPv6 ||
      address.isMulticast() || address.isBroadcast()) {
    return false;
  }
  if (address.isLoopback() || address.isLinkLocal() || address.isPrivateUse()) {
    return true;
  }

  for (const auto &interface : interfaces) {
    if (!interface.up) continue;
    for (auto [local, prefix] : interface.addresses) {
      if (isMapped(local)) {
        if (prefix <= 96) continue;
        local = QHostAddress(local.toIPv4Address());
        prefix -= 96;
      }
      const int bits = protocol == QAbstractSocket::IPv4Protocol ? 32 : 128;
      if (prefix > 0 && prefix <= bits && local.protocol() == protocol &&
          address.isInSubnet(local, prefix)) {
        return true;
      }
    }
  }
  return false;
}

} // namespace WebRemote
