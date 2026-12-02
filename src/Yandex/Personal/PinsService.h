#pragma once

#include "../../Models/Pin.h"
#include "../YandexServiceBase.h"
#include <QList>
#include <QString>

// Закреплённое в сайдбаре: GET /pins и PUT/DELETE /pin/{album,artist,playlist,wave}.
class PinsService : public YandexServiceBase {
  Q_OBJECT

public:
  explicit PinsService(YandexAuth *auth, QObject *parent = nullptr);

  void load();
  // target — album:ID, artist:ID, playlist:UID:KIND или station:SEED.
  void setPinned(const QString &target, bool pinned);

signals:
  void pinsReceived(const QList<PinItem> &pins);
  void pinChanged(const QString &target, bool pinned);
  void errorOccurred(const QString &message);
};
