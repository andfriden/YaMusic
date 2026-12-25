#include "ConnectivityMonitor.h"

#include <QNetworkInformation>

namespace {

bool isReachable(QNetworkInformation::Reachability reachability) {
  switch (reachability) {
  case QNetworkInformation::Reachability::Disconnected:
  case QNetworkInformation::Reachability::Local:
    return false;
  case QNetworkInformation::Reachability::Online:
  case QNetworkInformation::Reachability::Site:
  case QNetworkInformation::Reachability::Unknown:
  default:
    // Site/Unknown не считаем офлайном: на части платформ бэкенд не
    // различает «нет интернета» и «неопределено», а ложный офлайн
    // заблокировал бы воспроизведение и загрузки.
    return true;
  }
}

} // namespace

ConnectivityMonitor::ConnectivityMonitor(QObject *parent) : QObject(parent) {
  if (QNetworkInformation::loadDefaultBackend()) {
    QNetworkInformation *information = QNetworkInformation::instance();

    if (information != nullptr) {
      m_online = isReachable(information->reachability());

      connect(information, &QNetworkInformation::reachabilityChanged, this,
              [this](QNetworkInformation::Reachability) { handleReachabilityChanged(); });
    }
  }
}

bool ConnectivityMonitor::isOnline() const {
  return m_online;
}

void ConnectivityMonitor::setOnlineForTesting(bool online) {
  m_overrideActive = true;
  applyOnline(online);
}

void ConnectivityMonitor::clearTestingOverride() {
  m_overrideActive = false;

  if (QNetworkInformation::instance() != nullptr) {
    handleReachabilityChanged();
  }
}

void ConnectivityMonitor::applyOnline(bool online) {
  if (m_online == online) return;

  m_online = online;
  emit onlineChanged();
}

void ConnectivityMonitor::handleReachabilityChanged() {
  if (m_overrideActive) return;

  QNetworkInformation *information = QNetworkInformation::instance();
  if (information == nullptr) return;

  applyOnline(isReachable(information->reachability()));
}
