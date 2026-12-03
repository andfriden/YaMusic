#pragma once

#include <QList>
#include <QObject>
#include <QString>

class QNetworkAccessManager;
class StreamProxy;

// Сетевые прокси аудиопотоков. Старые прокси не удаляются сразу:
// ffmpeg может ещё читать из них в своём потоке, поэтому они копятся
// в списке и освобождаются на следующем реальном воспроизведении.
class StreamProxyPool : public QObject {
  Q_OBJECT

public:
  explicit StreamProxyPool(QObject *parent = nullptr);
  ~StreamProxyPool() override;

  QNetworkAccessManager *network() const;

  // Открывает поток; nullptr — пустой адрес.
  StreamProxy *open(const QString &streamUrl);

  // Отпускает прокси: голос уже получил новый источник или остановлен.
  void retire(StreamProxy *&proxy);

  void releaseStale();

private:
  QNetworkAccessManager *m_network = nullptr;
  QList<StreamProxy *> m_stale;
};
