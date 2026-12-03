#include "RecentListeningService.h"
#include <QCoreApplication>

#include "../Parsers.h"
#include "../YandexClient.h"
#include "../../Network/ApiError.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QNetworkReply>
#include <QSet>

#include <QHash>
#include <QPair>
#include <functional>
#include <memory>

namespace {

// Ключ элемента истории: тип + itemId. По нему ответ /music-history/items
// сопоставляется с контекстами и треками дня.
QString historyItemKey(const QString &type, const QJsonValue &itemId) {
  if (type.isEmpty() || itemId.isUndefined() || itemId.isNull()) return {};

  const QByteArray id =
      QJsonDocument(QJsonObject{{QStringLiteral("id"), itemId}})
          .toJson(QJsonDocument::Compact);
  return type + QLatin1Char('|') + QString::fromUtf8(id);
}

// Обходит контексты и треки истории, отдавая каждый узел в fn.
template <typename Fn>
void forEachHistoryNode(QJsonObject &result, Fn fn) {
  QJsonArray tabs = result.value(QStringLiteral("historyTabs")).toArray();

  for (int t = 0; t < tabs.size(); ++t) {
    QJsonObject tab = tabs.at(t).toObject();
    QJsonArray items = tab.value(QStringLiteral("items")).toArray();

    for (int i = 0; i < items.size(); ++i) {
      QJsonObject item = items.at(i).toObject();

      if (item.value(QStringLiteral("context")).isObject()) {
        QJsonObject context = item.value(QStringLiteral("context")).toObject();
        fn(context);
        item.insert(QStringLiteral("context"), context);
      }

      QJsonArray tracks = item.value(QStringLiteral("tracks")).toArray();
      for (int k = 0; k < tracks.size(); ++k) {
        QJsonObject track = tracks.at(k).toObject();
        fn(track);
        tracks.replace(k, track);
      }

      item.insert(QStringLiteral("tracks"), tracks);
      items.replace(i, item);
    }

    tab.insert(QStringLiteral("items"), items);
    tabs.replace(t, tab);
  }

  result.insert(QStringLiteral("historyTabs"), tabs);

  if (result.value(QStringLiteral("historyTracks")).isArray()) {
    QJsonArray tracks = result.value(QStringLiteral("historyTracks")).toArray();
    for (int k = 0; k < tracks.size(); ++k) {
      QJsonObject track = tracks.at(k).toObject();
      fn(track);
      tracks.replace(k, track);
    }
    result.insert(QStringLiteral("historyTracks"), tracks);
  }
}

} // namespace

RecentListeningService::RecentListeningService(YandexAuth *auth,
                                               QObject *parent)
    : YandexServiceBase(auth, parent) {}

void RecentListeningService::setUserId(const QString &userId) {
  m_userId = userId;
}

void RecentListeningService::load(int trackCount, int contextCount) {
  Q_UNUSED(contextCount)

  if (m_loading)
    return;

  if (m_userId.isEmpty()) {
    emit errorOccurred(
        QCoreApplication::translate("YaMusic", "Пользователь не авторизован"));
    return;
  }

    if (!ensureAuthenticated()) {
        emit errorOccurred(
            QCoreApplication::translate("YaMusic", "Пользователь не авторизован"));
        return;
    }
  trackCount = qMax(1, trackCount);

  m_loading = true;
  emit loadingChanged(true);

  const QString path =
      QStringLiteral("/music-history?fullModelsCount=%1")
          .arg(trackCount);

  QNetworkReply *reply = m_yandexClient->get(path);

  if (!reply) {
    m_loading = false;
    emit loadingChanged(false);
    emit errorOccurred(
        QCoreApplication::translate("YaMusic", "Не удалось выполнить запрос истории прослушивания"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this,
          [this, reply, trackCount]() {
            const QByteArray data = reply->readAll();
            const QNetworkReply::NetworkError networkError =
                reply->error();
            const QString errorString = Network::describeReplyError(reply);

            reply->deleteLater();

            if (networkError != QNetworkReply::NoError) {
              m_loading = false;
              emit loadingChanged(false);
              emit errorOccurred(
                  QCoreApplication::translate("YaMusic", "Ошибка истории прослушивания: %1")
                      .arg(errorString));
              return;
            }

            auto finishWith = [this, trackCount](const QJsonObject &historyResult) {
              const QByteArray json =
                  QJsonDocument(QJsonObject{{QStringLiteral("result"), historyResult}})
                      .toJson(QJsonDocument::Compact);
              const QList<Track> tracks = parseHistory(json, trackCount);

              m_loading = false;
              emit loadingChanged(false);
              emit tracksReceived(tracks);
            };

            const QJsonDocument historyDocument = QJsonDocument::fromJson(data);
            const QJsonObject result =
                historyDocument.object().value(QStringLiteral("result")).toObject();

            if (result.isEmpty()) {
              finishWith(result);
              return;
            }

            // Полные модели сервер присылает только для первых элементов.
            // Остальные догружаем чанками по 200, как официальный клиент.
            auto enriched = std::make_shared<QJsonObject>(result);
            auto models = std::make_shared<QHash<QString, QJsonObject>>();
            auto wants = std::make_shared<QList<QPair<QString, QJsonValue>>>();
            QSet<QString> seen;

            forEachHistoryNode(*enriched, [&wants, &seen](QJsonObject &node) {
              const QJsonObject itemData = node.value(QStringLiteral("data")).toObject();
              if (itemData.contains(QStringLiteral("fullModel"))) return;

              const QString type = node.value(QStringLiteral("type")).toString();
              const QJsonValue itemId = itemData.value(QStringLiteral("itemId"));
              const QString key = historyItemKey(type, itemId);
              if (key.isEmpty() || seen.contains(key)) return;

              seen.insert(key);
              wants->append(qMakePair(type, itemId));
            });

            auto pump = std::make_shared<std::function<void()>>();
            *pump = [this, enriched, wants, models, pump, finishWith]() {
              if (wants->isEmpty()) {
                forEachHistoryNode(*enriched, [&models](QJsonObject &node) {
                  QJsonObject itemData = node.value(QStringLiteral("data")).toObject();
                  if (itemData.contains(QStringLiteral("fullModel"))) return;

                  const QString key = historyItemKey(
                      node.value(QStringLiteral("type")).toString(),
                      itemData.value(QStringLiteral("itemId")));
                  if (!models->contains(key)) return;

                  itemData.insert(QStringLiteral("fullModel"), models->value(key));
                  node.insert(QStringLiteral("data"), itemData);
                });

                finishWith(*enriched);
                return;
              }

              const int count = qMin(200, int(wants->size()));
              QJsonArray chunk;

              for (int i = 0; i < count; ++i) {
                QJsonObject entry;
                entry.insert(QStringLiteral("type"), wants->at(i).first);
                entry.insert(QStringLiteral("data"),
                             QJsonObject{{QStringLiteral("itemId"), wants->at(i).second}});
                chunk.append(entry);
              }

              wants->erase(wants->begin(), wants->begin() + count);

              QNetworkReply *itemsReply = m_yandexClient->post(
                  QStringLiteral("/music-history/items"),
                  QJsonObject{{QStringLiteral("items"), chunk}});

              if (itemsReply == nullptr) {
                finishWith(*enriched);
                return;
              }

              connect(itemsReply, &QNetworkReply::finished, this,
                      [itemsReply, models, pump]() {
                        const QByteArray payload = itemsReply->readAll();
                        const bool ok = itemsReply->error() == QNetworkReply::NoError;
                        itemsReply->deleteLater();

                        if (ok) {
                          const QJsonObject root =
                              QJsonDocument::fromJson(payload).object();
                          QJsonArray items = root.value(QStringLiteral("items")).toArray();
                          if (items.isEmpty()) {
                            items = root.value(QStringLiteral("result")).toObject()
                                        .value(QStringLiteral("items")).toArray();
                          }

                          for (const QJsonValue &value : items) {
                            if (!value.isObject()) continue;
                            const QJsonObject item = value.toObject();
                            const QJsonObject itemData =
                                item.value(QStringLiteral("data")).toObject();
                            const QString key = historyItemKey(
                                item.value(QStringLiteral("type")).toString(),
                                itemData.value(QStringLiteral("itemId")));
                            const QJsonObject model =
                                itemData.value(QStringLiteral("fullModel")).toObject();

                            if (key.isEmpty() || model.isEmpty()) continue;
                            models->insert(key, model);
                          }
                        }

                        (*pump)();
                      });
            };

            (*pump)();
          });
}

QList<Track> RecentListeningService::parseHistory(
    const QByteArray &data,
    int trackCount) const {

  QList<Track> tracks;
  QSet<QString> seenTrackIds;

  const QJsonDocument document =
      QJsonDocument::fromJson(data);

  if (!document.isObject())
    return tracks;

  const QJsonObject root = document.object();
  const QJsonObject result =
      root.value(QStringLiteral("result")).toObject();

  if (result.isEmpty())
    return tracks;

  const QJsonArray historyTabs =
      result.value(QStringLiteral("historyTabs")).toArray();

  // Некоторые ответы кладут треки на верхний уровень (result.historyTracks),
  // а не в historyTabs — обрабатываем и такой случай.
  if (historyTabs.isEmpty() &&
      result.value(QStringLiteral("historyTracks")).isArray()) {
    const QJsonArray topTracks =
        result.value(QStringLiteral("historyTracks")).toArray();
    for (const QJsonValue &historyTrackValue : topTracks) {
      if (!historyTrackValue.isObject())
        continue;
      const QJsonObject historyTrack =
          historyTrackValue.toObject();
      if (historyTrack.value(QStringLiteral("type")).toString() !=
          QStringLiteral("track")) {
        continue;
      }
      const QJsonObject trackData =
          historyTrack.value(QStringLiteral("data")).toObject();
      const QJsonObject fullModel =
          trackData.value(QStringLiteral("fullModel")).toObject();
      if (fullModel.isEmpty())
        continue;
      const Track track = parseTrack(fullModel);
      if (track.id.isEmpty())
        continue;
      if (seenTrackIds.contains(track.id))
        continue;
      seenTrackIds.insert(track.id);
      tracks.append(track);
      if (tracks.size() >= trackCount)
        return tracks;
    }
  }

  for (const QJsonValue &tabValue : historyTabs) {
    if (!tabValue.isObject())
      continue;

    const QJsonObject tab = tabValue.toObject();

    // Реальная структура ответа бывает двух видов:
    //   historyTabs[].tracks[]            — треки прямо в табе;
    //   historyTabs[].items[].tracks[]    — треки во вложенных блоках.
    // Обрабатываем оба варианта.
    QJsonArray tracksContainer =
        tab.value(QStringLiteral("tracks")).toArray();

    if (tracksContainer.isEmpty()) {
      const QJsonArray items =
          tab.value(QStringLiteral("items")).toArray();
      for (const QJsonValue &itemValue : items) {
        if (!itemValue.isObject())
          continue;
        const QJsonArray nested =
            itemValue.toObject()
                .value(QStringLiteral("tracks"))
                .toArray();
        for (const QJsonValue &nestedValue : nested) {
          tracksContainer.append(nestedValue);
        }
      }
    }

    for (const QJsonValue &historyTrackValue : tracksContainer) {
      if (!historyTrackValue.isObject())
        continue;

      const QJsonObject historyTrack =
          historyTrackValue.toObject();

      if (historyTrack.value(QStringLiteral("type")).toString() !=
          QStringLiteral("track")) {
        continue;
      }

      const QJsonObject trackData =
          historyTrack.value(QStringLiteral("data")).toObject();

      if (trackData.isEmpty())
        continue;

      const QJsonObject fullModel =
          trackData.value(QStringLiteral("fullModel")).toObject();

      if (fullModel.isEmpty())
        continue;

      const Track track = parseTrack(fullModel);

      if (track.id.isEmpty())
        continue;

      if (seenTrackIds.contains(track.id))
        continue;

      seenTrackIds.insert(track.id);
      tracks.append(track);

      if (tracks.size() >= trackCount)
        return tracks;
    }
  }

  return tracks;
}