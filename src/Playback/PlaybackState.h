#pragma once

#include "../Models/Track.h"

#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>

namespace PlaybackState {

struct Snapshot {
  QList<Track> tracks;
  int currentIndex = -1;
  Track currentTrack;
  qint64 positionMs = 0;
  QString sourceTitle;
  QString sourceType;
  QString sourceId;

  bool isValid() const {
    return !currentTrack.id.isEmpty() || !tracks.isEmpty();
  }
};

QJsonObject trackToJson(const Track &track);
Track trackFromJson(const QJsonObject &object);

QByteArray serialize(const QList<Track> &tracks, int currentIndex, const Track &currentTrack,
                     qint64 positionMs, const QString &sourceTitle = {},
                     const QString &sourceType = {}, const QString &sourceId = {});

Snapshot deserialize(const QByteArray &data);

} // namespace PlaybackState
