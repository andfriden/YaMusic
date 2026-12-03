#include "PinsParser.h"

#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonValue>

namespace {

QString coverOf(const QJsonObject &object) {
  const QString cover = object.value(QStringLiteral("cover")).toObject()
                            .value(QStringLiteral("uri")).toString();
  if (!cover.isEmpty()) return cover;
  return object.value(QStringLiteral("backgroundImageUrl")).toString();
}

} // namespace

QList<PinItem> parsePins(const QJsonObject &root) {
  QJsonArray pins = root.value(QStringLiteral("pins")).toArray();
  if (pins.isEmpty()) {
    pins = root.value(QStringLiteral("result")).toObject()
               .value(QStringLiteral("pins")).toArray();
  }

  QList<PinItem> result;

  for (const QJsonValue &value : pins) {
    if (!value.isObject()) continue;

    const QJsonObject pin = value.toObject();
    const QString type = pin.value(QStringLiteral("type")).toString();
    const QJsonObject item = pin.value(QStringLiteral("data")).toObject();
    if (item.isEmpty()) continue;

    PinItem entry;
    entry.coverUri = coverOf(item);

    if (type == QLatin1String("album_item")) {
      const QString id = item.value(QStringLiteral("id")).toString();
      if (id.isEmpty()) continue;
      entry.title = item.value(QStringLiteral("title")).toString();
      entry.subtitle = QCoreApplication::translate("YaMusic", "Альбом");
      entry.target = QStringLiteral("album:%1").arg(id);
    } else if (type == QLatin1String("artist_item")) {
      const QString id = item.value(QStringLiteral("id")).toString();
      if (id.isEmpty()) continue;
      entry.title = item.value(QStringLiteral("name")).toString();
      entry.subtitle = QCoreApplication::translate("YaMusic", "Артист");
      entry.target = QStringLiteral("artist:%1").arg(id);
      entry.round = true;
    } else if (type == QLatin1String("playlist_item")) {
      const QString uid = QString::number(item.value(QStringLiteral("uid")).toInteger());
      const int kind = item.value(QStringLiteral("kind")).toInt();
      if (uid.isEmpty() || kind <= 0) continue;
      entry.title = item.value(QStringLiteral("title")).toString();
      entry.subtitle = QCoreApplication::translate("YaMusic", "Плейлист");
      entry.target = QStringLiteral("playlist:%1:%2").arg(uid).arg(kind);
    } else if (type == QLatin1String("wave_item")) {
      const QString station = item.value(QStringLiteral("stationId")).toString();
      if (station.isEmpty()) continue;
      entry.title = item.value(QStringLiteral("title")).toString();
      entry.subtitle = item.value(QStringLiteral("header")).toString();
      entry.target = QStringLiteral("station:%1").arg(station);
      entry.round = true;
    } else {
      continue;
    }

    if (entry.title.isEmpty()) continue;
    result.append(entry);
  }

  return result;
}
