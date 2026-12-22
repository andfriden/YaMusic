#include "SingleInstanceGuard.h"

#include <QCryptographicHash>
#include <QDir>
#include <QLocalServer>
#include <QLocalSocket>

namespace {

QString resolveServerName(const QString &applicationKey) {
  const QByteArray hash = QCryptographicHash::hash(
      (applicationKey + QDir::homePath()).toUtf8(), QCryptographicHash::Sha1).toHex().left(16);
  return QStringLiteral("ym-%1").arg(QString::fromLatin1(hash));
}

} // namespace

SingleInstanceGuard::SingleInstanceGuard(const QString &applicationKey, QObject *parent)
    : QObject(parent), m_serverName(resolveServerName(applicationKey)) {
  m_client = new QLocalSocket(this);
  m_client->connectToServer(m_serverName);

  if (m_client->waitForConnected(300)) {
    m_client->write("raise\n");
    m_client->waitForBytesWritten(300);
    m_client->disconnectFromServer();
    m_primary = false;
    return;
  }

  QLocalServer::removeServer(m_serverName);

  m_server = new QLocalServer(this);
  m_server->setSocketOptions(QLocalServer::UserAccessOption);

  if (m_server->listen(m_serverName)) {
    connect(m_server, &QLocalServer::newConnection, this, [this]() { handleConnection(); });
  }

  m_primary = true;
}

SingleInstanceGuard::~SingleInstanceGuard() {
  if (m_server != nullptr) {
    m_server->close();
    QLocalServer::removeServer(m_serverName);
  }
}

bool SingleInstanceGuard::isPrimary() const {
  return m_primary;
}

void SingleInstanceGuard::handleConnection() {
  while (m_server != nullptr && m_server->hasPendingConnections()) {
    QLocalSocket *socket = m_server->nextPendingConnection();
    if (socket == nullptr) continue;

    connect(socket, &QLocalSocket::disconnected, socket, &QObject::deleteLater);
    connect(socket, &QLocalSocket::readyRead, this, [this, socket]() {
      if (socket->readAll().contains("raise")) emit raiseRequested();
    });
  }
}
