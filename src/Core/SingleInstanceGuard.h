#pragma once

#include <QObject>
#include <QString>

class QLocalServer;
class QLocalSocket;

class SingleInstanceGuard : public QObject {
  Q_OBJECT

public:
  explicit SingleInstanceGuard(const QString &applicationKey, QObject *parent = nullptr);
  ~SingleInstanceGuard() override;

  bool isPrimary() const;

signals:
  void raiseRequested();

private:
  void handleConnection();

  QString m_serverName;
  QLocalServer *m_server = nullptr;
  QLocalSocket *m_client = nullptr;
  bool m_primary = false;
};
