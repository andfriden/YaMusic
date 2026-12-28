#pragma once

#include <QObject>

// Состояние подключения к сети для офлайн-режима: индикатор в интерфейсе,
// пауза/ошибка загрузок и запуск очереди outbox после возврата сети.
//
// Основной источник — QNetworkInformation (системный бэкенд: scutil на
// macOS, NetworkManager/NM на Linux, NetworkListManager на Windows). Если
// бэкенд недоступен, считаем сеть доступной, чтобы не ломать обычную
// работу; для тестов есть принудительное значение.
class ConnectivityMonitor : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool online READ isOnline NOTIFY onlineChanged)

public:
  explicit ConnectivityMonitor(QObject *parent = nullptr);

  bool isOnline() const;

  // Принудительное состояние для тестов и сценариев без системного
  // бэкенда. Переопределение сильнее системных событий.
  void setOnlineForTesting(bool online);
  void clearTestingOverride();

signals:
  void onlineChanged();

private:
  void applyOnline(bool online);
  void handleReachabilityChanged();

  bool m_online = true;
  bool m_overrideActive = false;
};
