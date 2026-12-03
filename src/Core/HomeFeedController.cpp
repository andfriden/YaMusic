#include "HomeFeedController.h"

#include "../Models/Pin.h"
#include "../Yandex/Auth/YandexAuth.h"
#include "../Yandex/Personal/PinsService.h"
#include "../Yandex/Personal/PersonalLanding.h"
#include "PersonalController.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <QJsonValue>
#include <QVariantMap>

HomeFeedController::HomeFeedController(YandexAuth *auth, PinsService *pins,
                                       PersonalLanding *landing,
                                       PersonalController *personal, QObject *parent)
    : QObject(parent),
      m_auth(auth),
      m_pinsService(pins),
      m_personalLanding(landing),
      m_personalController(personal) {
  connect(m_pinsService, &PinsService::pinsReceived, this,
          [this](const QList<PinItem> &items) {
            m_pins.clear();
            for (const PinItem &pin : items) {
              QVariantMap map;
              map.insert(QStringLiteral("title"), pin.title);
              map.insert(QStringLiteral("subtitle"), pin.subtitle);
              map.insert(QStringLiteral("coverUri"), pin.coverUri);
              map.insert(QStringLiteral("target"), pin.target);
              map.insert(QStringLiteral("round"), pin.round);
              m_pins.append(map);
            }
            emit pinsChanged();
          });

  connect(m_pinsService, &PinsService::pinChanged, this,
          [this](const QString &, bool) { loadPins(); });

  connect(m_pinsService, &PinsService::errorOccurred, this,
          [this](const QString &message) { emit statusChanged(message); });

  connect(m_personalController, &PersonalController::landingTabsChanged,
          this, &HomeFeedController::landingTabsChanged);

  connect(m_personalLanding, &PersonalLanding::blockEntitiesReceived, this,
          [this](const QString &, const QJsonArray &items) { rebuildEntities(items); });
}

QVariantList HomeFeedController::pins() const {
  return m_pins;
}

void HomeFeedController::loadPins() {
  if (m_auth->isAuthenticated()) m_pinsService->load();
}

void HomeFeedController::setPinned(const QString &target, bool pinned) {
  m_pinsService->setPinned(target, pinned);
}

QVariantList HomeFeedController::entities() const {
  return m_entities;
}

QString HomeFeedController::entitiesTitle() const {
  return m_entitiesTitle;
}

bool HomeFeedController::entitiesLoading() const {
  return m_entitiesLoading;
}

void HomeFeedController::openViewAll(const QString &target, const QString &title) {
  const QString trimmed = target.trimmed();
  const QStringList parts = trimmed.split(QLatin1Char('/'), Qt::SkipEmptyParts);

  // /entities/<тип>/<id> — страница блока; /chart и прочее пока не открываем.
  if (parts.size() < 3 || parts.first() != QLatin1String("entities")) return;

  m_entitiesTitle = title.trimmed();
  m_entities.clear();
  m_entitiesLoading = true;
  emit entitiesTitleChanged();
  emit entitiesChanged();

  m_personalLanding->loadBlockEntities(parts.last());
  emit entitiesPageRequested();
}

void HomeFeedController::openEntity(int index) {
  if (index < 0 || index >= m_entities.size()) return;

  const QString target =
      m_entities.at(index).toMap().value(QStringLiteral("target")).toString();
  const QStringList parts = target.split(QLatin1Char(':'));
  if (parts.size() < 2) return;

  if (parts.first() == QLatin1String("album")) {
    emit albumRequested(parts.at(1));
  } else if (parts.first() == QLatin1String("artist")) {
    emit artistRequested(parts.at(1));
  } else if (parts.size() == 3 && parts.first() == QLatin1String("playlist")) {
    emit playlistRequested(parts.at(1), parts.at(2).toInt());
  }
}

QStringList HomeFeedController::landingTabs() const {
  return m_personalController->landingTabs();
}

int HomeFeedController::landingTabIndex() const {
  return m_personalController->landingTabIndex();
}

void HomeFeedController::selectLandingTab(int index) {
  m_personalController->selectLandingTab(index);
}

void HomeFeedController::openPin(const QString &target) {
  const QStringList parts = target.split(QLatin1Char(':'));
  if (parts.size() < 2) return;

  if (parts.first() == QLatin1String("album")) {
    emit albumRequested(parts.at(1));
    return;
  }
  if (parts.first() == QLatin1String("artist")) {
    emit artistRequested(parts.at(1));
    return;
  }
  if (parts.size() == 3 && parts.first() == QLatin1String("playlist")) {
    emit playlistRequested(parts.at(1), parts.at(2).toInt());
    return;
  }
  if (target == QLatin1String("station:user:onyourwave")) {
    emit myWaveRequested();
  }
}

void HomeFeedController::rebuildEntities(const QJsonArray &items) {
  m_entities.clear();

  auto coverOf = [](const QJsonObject &object) {
    return object.value(QStringLiteral("cover")).toObject()
        .value(QStringLiteral("uri")).toString();
  };

  for (const QJsonValue &value : items) {
    if (!value.isObject()) continue;
    const QJsonObject item = value.toObject();
    const QString type = item.value(QStringLiteral("type")).toString();
    const QJsonObject itemData = item.value(QStringLiteral("data")).toObject();

    QVariantMap card;

    if (type == QLatin1String("album_item")) {
      const QJsonObject album = itemData.value(QStringLiteral("album")).toObject();
      const QString id = album.value(QStringLiteral("id")).toString();
      if (id.isEmpty()) continue;

      QStringList artists;
      for (const QJsonValue &artist : itemData.value(QStringLiteral("artists")).toArray()) {
        const QString name = artist.toObject().value(QStringLiteral("name")).toString();
        if (!name.isEmpty()) artists.append(name);
      }

      card.insert(QStringLiteral("title"), album.value(QStringLiteral("title")).toString());
      card.insert(QStringLiteral("subtitle"), artists.join(QStringLiteral(", ")));
      card.insert(QStringLiteral("coverUri"), coverOf(album));
      card.insert(QStringLiteral("target"), QStringLiteral("album:") + id);
    } else if (type == QLatin1String("playlist_item") ||
               type == QLatin1String("personal_playlist_item") ||
               type == QLatin1String("liked_playlist_item")) {
      const QJsonObject playlist = itemData.value(QStringLiteral("playlist")).toObject();
      const QJsonValue uidValue = playlist.value(QStringLiteral("uid"));
      const QString uid = uidValue.isString()
          ? uidValue.toString()
          : QString::number(uidValue.toInteger());
      const int kind = playlist.value(QStringLiteral("kind")).toInt();
      if (uid.isEmpty() || kind <= 0) continue;

      card.insert(QStringLiteral("title"), playlist.value(QStringLiteral("title")).toString());
      card.insert(QStringLiteral("subtitle"),
                  itemData.value(QStringLiteral("description")).toString());
      card.insert(QStringLiteral("coverUri"), coverOf(playlist));
      card.insert(QStringLiteral("target"),
                  QStringLiteral("playlist:%1:%2").arg(uid).arg(kind));
    } else if (type == QLatin1String("artist_item")) {
      const QJsonObject artist = itemData.value(QStringLiteral("artist")).toObject();
      const QString id = artist.value(QStringLiteral("id")).toString();
      if (id.isEmpty()) continue;

      card.insert(QStringLiteral("title"), artist.value(QStringLiteral("name")).toString());
      card.insert(QStringLiteral("subtitle"),
                  QCoreApplication::translate("YaMusic", "Артист"));
      card.insert(QStringLiteral("coverUri"), coverOf(artist));
      card.insert(QStringLiteral("target"), QStringLiteral("artist:") + id);
      card.insert(QStringLiteral("round"), true);
    } else {
      continue;
    }

    m_entities.append(card);
  }

  m_entitiesLoading = false;
  emit entitiesChanged();
}
