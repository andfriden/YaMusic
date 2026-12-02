#include "PersonalLanding.h"
#include <QCoreApplication>

#include "../Auth/YandexAuth.h"
#include "../Parsers.h"
#include "../YandexClient.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QNetworkReply>
#include <QSet>
#include <QTimer>
#include <QUrlQuery>
#include <QVariantList>
#include <QVariantMap>

#include <algorithm>
#include <functional>
#include <memory>

namespace {
const QString LandingBlocks =
    "personalplaylists,promotions,new-releases,new-playlists,mixes,playlists,podcasts";

const QStringList PlaylistSectionTypes = {"personal-playlists", "new-playlists", "playlists",
                                          "editorial-playlists"};

} // namespace

PersonalLanding::PersonalLanding(YandexAuth *auth, QObject *parent)
    : QObject(parent), m_auth(auth), m_yandexClient(new YandexClient(this)) {
  Q_ASSERT(m_auth);
}

void PersonalLanding::load() {
  if (!m_auth->isAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  m_yandexClient->setToken(m_auth->token());
  requestSkeleton();
}

QString PersonalLanding::sectionTypeForBlock(const QString &type) {
  if (type == "NEW_RELEASES" || type == "EDITORIAL_NEW_RELEASES") return "new-releases";
  if (type == "PERSONAL_PLAYLISTS") return "personal-playlists";
  if (type == "NEW_PLAYLISTS") return "new-playlists";
  if (type == "EDITORIAL_PLAYLISTS" || type == "RECOMMENDED_PLAYLISTS") return "playlists";
  if (type.startsWith("PODCASTS")) return "podcasts";
  if (type.startsWith("MIXES")) return "mixes";
  if (type == "PROMOTIONS") return "promotions";

  QString lower = type.toLower();
  lower.replace('_', '-');
  return lower;
}

void PersonalLanding::requestSkeleton() {
  QNetworkReply *reply =
      m_yandexClient->get(QStringLiteral("/landing/skeleton/main?showWizard=false"));

  if (reply == nullptr) {
    requestLandingData();
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const QByteArray data = reply->readAll();
    const bool ok = reply->error() == QNetworkReply::NoError;
    reply->deleteLater();

    m_blockOrder.clear();
    m_skeletonBlocks.clear();
    m_headBlocks.clear();
    m_skeletonTabs.clear();

    int selected = 0;

    if (ok) {
      const QJsonDocument document = QJsonDocument::fromJson(data);
      if (document.isObject()) {
        auto blockToEntry = [](const QJsonObject &block, SkeletonBlock &entry) {
          const QString type = block.value("type").toString();
          if (type.isEmpty()) return false;

          const QJsonObject blockData = block.value("data").toObject();
          entry.id = block.value("id").toString();
          entry.type = type;
          entry.title = blockData.value("title").toString();
          entry.uri = blockData.value("source").toObject()
                          .value("uri").toString();
          entry.viewAll = blockData.value("viewAllAction").toObject()
                              .value("weblink").toString().trimmed();
          return true;
        };

        const QJsonArray blocks = document.object().value("blocks").toArray();
        for (const QJsonValue &value : blocks) {
          if (!value.isObject()) continue;
          const QJsonObject block = value.toObject();
          const QString type = block.value("type").toString();

          if (type == "TABS") {
            const QJsonObject blockData = block.value("data").toObject();
            selected = blockData.value("selectedTabIndex").toInt(0);

            for (const QJsonValue &tabValue : blockData.value("tabs").toArray()) {
              const QJsonObject tab = tabValue.toObject();
              SkeletonTab skeletonTab;
              skeletonTab.id = tab.value("id").toString();
              skeletonTab.title = tab.value("title").toString();

              for (const QJsonValue &tabBlock : tab.value("blocks").toArray()) {
                if (!tabBlock.isObject()) continue;
                SkeletonBlock entry;
                if (blockToEntry(tabBlock.toObject(), entry)) {
                  skeletonTab.blocks.append(entry);
                }
              }

              m_skeletonTabs.append(skeletonTab);
            }
            continue;
          }

          SkeletonBlock entry;
          if (blockToEntry(block, entry)) m_headBlocks.append(entry);
        }
      }
    }

    if (!m_skeletonTabs.isEmpty()) {
      m_selectedTab = qBound(0, m_selectedTab, int(m_skeletonTabs.size()) - 1);
      if (m_selectedTab == 0) {
        m_selectedTab = qBound(0, selected, int(m_skeletonTabs.size()) - 1);
      }
    } else {
      m_selectedTab = 0;
    }

    rebuildCurrentBlocks();
    emit tabsChanged();

    if (m_selectedTab == 0) {
      requestLandingData();
    } else {
      requestTabData();
    }
  });
}

void PersonalLanding::requestLandingData() {
  QUrlQuery query;
  query.addQueryItem("blocks", LandingBlocks);
  const QString path = "/landing3?" + query.toString(QUrl::FullyEncoded);
  QNetworkReply *reply = m_yandexClient->get(path);

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const QByteArray data = reply->readAll();

    if (reply->error() != QNetworkReply::NoError) {
      emit errorOccurred(reply->errorString());
      reply->deleteLater();
      return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
      emit errorOccurred(QCoreApplication::translate("YaMusic", "Ошибка JSON landing3"));
      reply->deleteLater();
      return;
    }

    const QJsonObject result = unwrapResult(document);
    const QJsonArray blocks = result.value("blocks").toArray();
    QList<PersonalLandingSection> sections;
    QList<PersonalPlaylist> allPlaylists;
    QList<Podcast> allPodcasts;
    QSet<QString> playlistIds;

    for (const QJsonValue &value : blocks) {
      if (!value.isObject()) continue;
      const QJsonObject block = value.toObject();
      PersonalLandingSection section = parseSection(block);

      // Для секций с альбомами (new-releases) извлекаем альбомы из items.
      if (section.type == "new-releases") {
        for (const PersonalLandingItem &item : section.items) {
          if (item.type != "album") continue;
          Album album = parseAlbum(item.data);
          if (album.id.isEmpty() && album.title.isEmpty()) continue;
          section.albums.append(album);
        }
      }

      // Для секций с плейлистами преобразуем items -> playlists внутри секции.
      if (PlaylistSectionTypes.contains(section.type)) {
        for (const PersonalLandingItem &item : section.items) {
          if (item.type != "personal-playlist" && item.type != "playlist") continue;
          const PersonalPlaylist playlist = parsePersonalPlaylist(item);
          if (playlist.title.isEmpty()) continue;

          // Плейлист должен находиться внутри своей секции.
          section.playlists.append(playlist);

          // Отдельный плоский кэш всех плейлистов.
          QString key = playlist.id;

          if (key.isEmpty()) {
            key = item.id;
          }

          if (key.isEmpty()) continue;
          if (playlistIds.contains(key)) continue;
          playlistIds.insert(key);
          allPlaylists.append(playlist);
        }
      }

      // Для секций с подкастами извлекаем подкасты из items.
      if (section.type == "podcasts") {
        for (const PersonalLandingItem &item : section.items) {
          if (item.type != "podcast") continue;
          const Podcast podcast = parsePodcast(item.data);
          if (podcast.id.isEmpty() && podcast.title.isEmpty()) continue;
          allPodcasts.append(podcast);
        }
      }

      sections.append(section);
    }

    // Порядок секций — как в скелете: «Для вас», новые релизы, подборки
    // и остальное в том же порядке, что у официального клиента. Секции,
    // которых нет в скелете, остаются в конце.
    if (!m_blockOrder.isEmpty()) {
      std::stable_sort(
          sections.begin(), sections.end(),
          [this](const PersonalLandingSection &leftSection,
                 const PersonalLandingSection &rightSection) {
            int left = m_blockOrder.indexOf(leftSection.type);
            int right = m_blockOrder.indexOf(rightSection.type);
            if (left < 0) left = m_blockOrder.size();
            if (right < 0) right = m_blockOrder.size();
            return left < right;
          });
    }

    loadExtraBlocks(sections, allPlaylists, allPodcasts);

    reply->deleteLater();
  });
}

void PersonalLanding::loadExtraBlocks(const QList<PersonalLandingSection> &sections,
                                      const QList<PersonalPlaylist> &playlists,
                                      const QList<Podcast> &podcasts) {
  QSet<QString> existingTypes;
  for (const PersonalLandingSection &section : sections) {
    existingTypes.insert(section.type);
  }

  // Догружаем только блоки, которых нет в /landing3: остальные уже
  // разобраны, и второй запрос за ними не нужен.
  QList<SkeletonBlock> pending;
  for (const SkeletonBlock &block : m_skeletonBlocks) {
    const QString type = sectionTypeForBlock(block.type);
    if (existingTypes.contains(type)) continue;
    pending.append(block);
  }

  auto allSections = std::make_shared<QList<PersonalLandingSection>>(sections);
  auto emitted = std::make_shared<bool>(false);

  auto finish = [this, allSections, playlists, podcasts, emitted]() {
    if (*emitted) return;
    *emitted = true;

    if (!m_blockOrder.isEmpty()) {
      std::stable_sort(
          allSections->begin(), allSections->end(),
          [this](const PersonalLandingSection &leftSection,
                 const PersonalLandingSection &rightSection) {
            int left = m_blockOrder.indexOf(leftSection.type);
            int right = m_blockOrder.indexOf(rightSection.type);
            if (left < 0) left = m_blockOrder.size();
            if (right < 0) right = m_blockOrder.size();
            return left < right;
          });
    }

    emit loaded(*allSections);
    if (!podcasts.isEmpty()) emit podcastsReceived(podcasts);
    if (!playlists.isEmpty()) emit personalPlaylistsReceived(playlists);
  };

  if (pending.isEmpty()) {
    finish();
    return;
  }

  auto remaining = std::make_shared<int>(pending.size());
  auto done = [remaining, finish]() {
    if (--*remaining > 0) return;
    finish();
  };

  // Один зависший блок не должен оставлять главную страницу пустой.
  QTimer::singleShot(3000, this, [finish]() { finish(); });

  for (const SkeletonBlock &block : pending) {
    QNetworkReply *reply = m_yandexClient->get(block.uri);

    if (reply == nullptr) {
      done();
      continue;
    }

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, block, allSections, done]() {
              const QByteArray data = reply->readAll();
              const bool ok = reply->error() == QNetworkReply::NoError;
              reply->deleteLater();

              if (ok) {
                const QJsonDocument document = QJsonDocument::fromJson(data);
                QJsonObject payload = document.object();
                if (payload.value(QStringLiteral("result")).isObject()) {
                  payload = payload.value(QStringLiteral("result")).toObject();
                }

                const PersonalLandingSection section = buildSection(block, payload);
                if (!section.items.isEmpty() || !section.playlists.isEmpty()) {
                  allSections->append(section);
                }
              }

              done();
            });
  }
}

PersonalLandingItem PersonalLanding::parseItem(const QJsonObject &object) const {  PersonalLandingItem item;
  item.id = object.value("id").toString();
  item.type = object.value("type").toString();
  item.data = object.value("data").toObject();
  return item;
}

PersonalLandingSection PersonalLanding::parseSection(const QJsonObject &object) const {
  PersonalLandingSection section;
  section.id = object.value("id").toString();
  section.title = object.value("title").toString();
  section.type = object.value("type").toString();
  section.typeForFrom = object.value("typeForFrom").toString();
  section.description = object.value("description").toString();
  section.viewAllTarget =
      object.value("viewAllAction").toObject()
          .value("weblink").toString().trimmed();
  QJsonArray entities = object.value("entities").toArray();

  if (entities.isEmpty()) {
    entities = object.value("items").toArray();
  }

  for (const QJsonValue &value : entities) {
    if (!value.isObject()) continue;
    section.items.append(parseItem(value.toObject()));
  }

  return section;
}

PersonalPlaylist PersonalLanding::parsePersonalPlaylist(const PersonalLandingItem &item) const {
  PersonalPlaylist playlist;
  QJsonObject object = item.data;

  if (object.contains("data") && object.value("data").isObject()) {
    object = object.value("data").toObject();
  }

  if (object.contains("playlist") && object.value("playlist").isObject()) {
    object = object.value("playlist").toObject();
  }

  playlist.title = object.value("title").toString();
  playlist.description = object.value("description").toString();
  playlist.trackCount = object.value("trackCount").toInt();
  playlist.kind = object.value("kind").toInt();
  const qint64 uid = object.value("uid").toInteger();

  if (uid > 0) {
    playlist.uid = QString::number(uid);
  }

  if (!playlist.uid.isEmpty() && playlist.kind > 0) {
    playlist.id = playlist.uid + ":" + QString::number(playlist.kind);
  } else {
    playlist.id = item.id;
  }

  playlist.coverUri = object.value("coverUri").toString();

  if (playlist.coverUri.isEmpty()) {
    playlist.coverUri = object.value("cover").toObject().value("uri").toString();
  }

  return playlist;
}

Podcast PersonalLanding::parsePodcast(const QJsonObject &object) const {
  QJsonObject obj = object;

  if (obj.contains("data") && obj.value("data").isObject()) {
    obj = obj.value("data").toObject();
  }

  if (obj.contains("podcast") && obj.value("podcast").isObject()) {
    obj = obj.value("podcast").toObject();
  }

  Podcast podcast;
  podcast.id = ::parseId(obj);
  podcast.title = obj.value("title").toString();
  podcast.description = obj.value("description").toString();
  podcast.coverUri = ::parseCoverUri(obj);
  return podcast;
}
void PersonalLanding::loadWheel() {
  if (!m_auth->isAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  m_yandexClient->setToken(m_auth->token());
  QNetworkReply *reply =
      m_yandexClient->post(QStringLiteral("/wheel/new"), QJsonObject());

  if (reply == nullptr) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Не удалось создать запрос Колеса"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const QByteArray data = reply->readAll();
    if (reply->error() != QNetworkReply::NoError) {
      emit errorOccurred(reply->errorString());
      reply->deleteLater();
      return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
      emit errorOccurred(QCoreApplication::translate("YaMusic", "Ошибка JSON /wheel/new"));
      reply->deleteLater();
      return;
    }

    const QJsonObject result = unwrapResult(document);
    const QJsonArray items = result.value("items").toArray();
    QVariantList out;

    for (const QJsonValue &value : items) {
      if (!value.isObject()) continue;
      const QJsonObject item = value.toObject();
      const QString type = item.value("type").toString();
      const QString id = item.value("id").toString();
      const QJsonObject data = item.value("data").toObject();

      QString title;
      QString coverUri;
      QString station;
      QString color;
      QString description;

      if (type.compare(QLatin1String("wave"), Qt::CaseInsensitive) == 0) {
        const QJsonObject wave = data.value("wave").toObject();
        const QJsonObject agent = data.value("agent").toObject();
        title = wave.value("name").toString();
        if (title.isEmpty()) title = QCoreApplication::translate("YaMusic", "Волна");
        const QJsonObject agentCover = agent.value("cover").toObject();
        // URI обложки лежит прямо в agent.cover.uri (без префикса http).
        coverUri = agentCover.value("uri").toString();
        // Цвет фона круга волны — как в mashiro: agent.cover.color.
        color = agentCover.value("color").toString();
        // Подпись: сначала своя у волны, затем общая у элемента.
        description = wave.value("description").toString();
        if (description.isEmpty()) {
          description = item.value("description").toString();
        }
        const QJsonArray seeds = wave.value("seeds").toArray();
        if (!seeds.isEmpty()) station = seeds.first().toString();
      } else if (type.compare(QLatin1String("album"), Qt::CaseInsensitive) == 0) {
        const QJsonObject album = data.value("album").toObject();
        title = album.value("title").toString();
        coverUri = parseCoverUri(album);
        color = album.value("cover").toObject().value("color").toString();
        description = item.value("description").toString();
      } else if (type.compare(QLatin1String("playlist"), Qt::CaseInsensitive) == 0 ||
                 type.compare(QLatin1String("personal-playlist"), Qt::CaseInsensitive) == 0) {
        const QJsonObject playlist = data.value("playlist").toObject();
        title = playlist.value("title").toString();
        coverUri = parseCoverUri(playlist);
        description = item.value("description").toString();
      } else if (type.compare(QLatin1String("track"), Qt::CaseInsensitive) == 0) {
        const QJsonObject track = data.value("track").toObject();
        title = track.value("title").toString();
        coverUri = track.value("coverUri").toString();
        description = item.value("description").toString();
      }

      QVariantMap map;
      map.insert("id", id);
      map.insert("type", type.toLower());
      map.insert("title", title);
      map.insert("coverUri", coverUri);
      map.insert("station", station);
      map.insert("color", color);
      map.insert("description", description);
      out.append(map);
    }

    emit wheelReceived(out);
    reply->deleteLater();
  });
}

void PersonalLanding::loadBlockEntities(const QString &blockId) {
  if (!m_auth->isAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString id = blockId.trimmed();
  if (id.isEmpty()) return;

  m_yandexClient->setToken(m_auth->token());
  QNetworkReply *reply = m_yandexClient->get(
      QStringLiteral("/landing/block/%1/entities?page=0&pageSize=100").arg(id));

  if (reply == nullptr) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Не удалось загрузить блок"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply, id]() {
    const QByteArray data = reply->readAll();
    const QString error = reply->errorString();
    const bool ok = reply->error() == QNetworkReply::NoError;
    reply->deleteLater();

    if (!ok) {
      emit errorOccurred(error);
      return;
    }

    const QJsonDocument document = QJsonDocument::fromJson(data);
    QJsonObject payload = document.object();
    if (payload.value(QStringLiteral("result")).isObject()) {
      payload = payload.value(QStringLiteral("result")).toObject();
    }

    QJsonArray items = payload.value(QStringLiteral("items")).toArray();
    if (items.isEmpty()) items = payload.value(QStringLiteral("entities")).toArray();

    emit blockEntitiesReceived(id, items);
  });
}

void PersonalLanding::rebuildCurrentBlocks() {
  m_blockOrder.clear();
  m_skeletonBlocks.clear();

  QList<SkeletonBlock> blocks = m_headBlocks;
  if (m_selectedTab >= 0 && m_selectedTab < m_skeletonTabs.size()) {
    blocks += m_skeletonTabs.at(m_selectedTab).blocks;
  }

  for (const SkeletonBlock &block : blocks) {
    m_blockOrder.append(sectionTypeForBlock(block.type));
    if (!block.uri.isEmpty()) m_skeletonBlocks.append(block);
  }
}

QStringList PersonalLanding::tabTitles() const {
  QStringList titles;
  for (const SkeletonTab &tab : m_skeletonTabs) titles.append(tab.title);
  return titles;
}

int PersonalLanding::selectedTab() const {
  return m_selectedTab;
}

void PersonalLanding::selectTab(int index) {
  if (index < 0 || index >= m_skeletonTabs.size() || index == m_selectedTab) return;

  m_selectedTab = index;
  rebuildCurrentBlocks();
  emit tabsChanged();

  if (index == 0) {
    requestLandingData();
  } else {
    requestTabData();
  }
}

void PersonalLanding::requestTabData() {
  if (!m_auth->isAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  m_yandexClient->setToken(m_auth->token());

  const QList<SkeletonBlock> blocks = m_skeletonBlocks;
  auto allSections = std::make_shared<QList<PersonalLandingSection>>();
  auto emitted = std::make_shared<bool>(false);

  auto finish = [this, allSections, emitted]() {
    if (*emitted) return;
    *emitted = true;

    if (!m_blockOrder.isEmpty()) {
      std::stable_sort(
          allSections->begin(), allSections->end(),
          [this](const PersonalLandingSection &leftSection,
                 const PersonalLandingSection &rightSection) {
            int left = m_blockOrder.indexOf(leftSection.type);
            int right = m_blockOrder.indexOf(rightSection.type);
            if (left < 0) left = m_blockOrder.size();
            if (right < 0) right = m_blockOrder.size();
            return left < right;
          });
    }

    emit loaded(*allSections);
  };

  if (blocks.isEmpty()) {
    finish();
    return;
  }

  auto remaining = std::make_shared<int>(blocks.size());
  auto done = [remaining, finish]() {
    if (--*remaining > 0) return;
    finish();
  };

  QTimer::singleShot(3000, this, [finish]() { finish(); });

  for (const SkeletonBlock &block : blocks) {
    QNetworkReply *reply = m_yandexClient->get(block.uri);

    if (reply == nullptr) {
      done();
      continue;
    }

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, block, allSections, done]() {
              const QByteArray data = reply->readAll();
              const bool ok = reply->error() == QNetworkReply::NoError;
              reply->deleteLater();

              if (ok) {
                const QJsonDocument document = QJsonDocument::fromJson(data);
                QJsonObject payload = document.object();
                if (payload.value(QStringLiteral("result")).isObject()) {
                  payload = payload.value(QStringLiteral("result")).toObject();
                }

                const PersonalLandingSection section = buildSection(block, payload);
                if (!section.items.isEmpty() || !section.playlists.isEmpty()) {
                  allSections->append(section);
                }
              }

              done();
            });
  }
}

PersonalLandingSection PersonalLanding::buildSection(
    const SkeletonBlock &block, const QJsonObject &payload) const {
  if (block.type == QLatin1String("LIKES_AND_HISTORY")) {
    PersonalLandingSection section;
    section.id = block.id;
    section.type = QStringLiteral("likes-and-history");
    section.title = QCoreApplication::translate("YaMusic", "Ваша музыка");

    const QJsonObject favorites =
        payload.value(QStringLiteral("favorites")).toObject();
    if (!favorites.isEmpty()) {
      PersonalPlaylist playlist;
      playlist.id = QStringLiteral("likes");
      playlist.title = favorites.value(QStringLiteral("title")).toString();
      if (playlist.title.isEmpty())
        playlist.title = QCoreApplication::translate("YaMusic", "Мне нравится");
      playlist.coverUri = favorites.value(QStringLiteral("cover")).toObject()
                              .value(QStringLiteral("uri")).toString();
      if (playlist.coverUri.isEmpty()) {
        const QJsonArray covers =
            favorites.value(QStringLiteral("trackCovers")).toArray();
        if (!covers.isEmpty())
          playlist.coverUri =
              covers.first().toObject().value(QStringLiteral("uri")).toString();
      }
      const int count = favorites.value(QStringLiteral("count")).toInt();
      if (count > 0) {
        playlist.description =
            QCoreApplication::translate("YaMusic", "Треков: %1").arg(count);
      }
      section.playlists.append(playlist);
    }

    const QJsonObject history =
        payload.value(QStringLiteral("history")).toObject();
    if (!history.isEmpty()) {
      PersonalPlaylist playlist;
      playlist.id = QStringLiteral("history");
      playlist.title = history.value(QStringLiteral("title")).toString();
      if (playlist.title.isEmpty())
        playlist.title = QCoreApplication::translate("YaMusic", "История");

      QStringList subtitle;
      for (const QJsonValue &value :
           history.value(QStringLiteral("subtitleElements")).toArray()) {
        const QString part = value.toString();
        if (!part.isEmpty()) subtitle.append(part);
      }
      playlist.description = subtitle.join(QStringLiteral(", "));

      const QJsonArray covers =
          history.value(QStringLiteral("trackCovers")).toArray();
      if (!covers.isEmpty())
        playlist.coverUri =
            covers.first().toObject().value(QStringLiteral("uri")).toString();

      section.playlists.append(playlist);
    }

    return section;
  }

  QJsonObject sectionObject = payload;
  sectionObject.insert(QStringLiteral("id"), block.id);
  sectionObject.insert(QStringLiteral("type"), sectionTypeForBlock(block.type));
  if (!block.title.isEmpty() &&
      sectionObject.value(QStringLiteral("title")).toString().isEmpty()) {
    sectionObject.insert(QStringLiteral("title"), block.title);
  }
  if (!block.viewAll.isEmpty()) {
    sectionObject.insert(
        QStringLiteral("viewAllAction"),
        QJsonObject{{QStringLiteral("weblink"), block.viewAll}});
  }

  // OPEN_PLAYLIST: в ответе нет items — сам плейлист и его треки.
  if (!payload.contains(QStringLiteral("items")) &&
      payload.value(QStringLiteral("playlist")).isObject()) {
    PersonalLandingSection section;
    section.id = block.id;
    section.type = sectionTypeForBlock(block.type);
    section.title = block.title;

    PersonalLandingItem item;
    item.data = payload.value(QStringLiteral("playlist")).toObject();
    const PersonalPlaylist playlist = parsePersonalPlaylist(item);
    if (!playlist.title.isEmpty()) {
      section.playlists.append(playlist);
      if (section.title.isEmpty()) section.title = playlist.title;
    }

    return section;
  }

  // NEW_RELEASES: /landing-blocks/new-releases отдаёт релизы без items.
  const QJsonArray newReleases =
      payload.value(QStringLiteral("newReleases")).toArray();
  if (!newReleases.isEmpty()) {
    PersonalLandingSection section;
    section.id = block.id;
    section.type = sectionTypeForBlock(block.type);
    section.title = block.title;

    for (const QJsonValue &value : newReleases) {
      const QJsonObject entry = value.toObject();
      QJsonObject albumObject = entry.value(QStringLiteral("album")).toObject();
      if (albumObject.isEmpty()) continue;
      if (!albumObject.contains(QStringLiteral("artists")) &&
          entry.value(QStringLiteral("artists")).isArray()) {
        albumObject.insert(QStringLiteral("artists"),
                           entry.value(QStringLiteral("artists")));
      }

      const Album album = parseAlbum(albumObject);
      if (!album.id.isEmpty() && !album.title.isEmpty()) {
        section.albums.append(album);
      }
    }

    if (!section.albums.isEmpty()) return section;
  }

  PersonalLandingSection section = parseSection(sectionObject);

  // Блоки «Трендов» приходят карточками item-типов; приводим их к
  // плейлистам и альбомам, которые умеет рисовать главная.
  for (const PersonalLandingItem &item : section.items) {
    if (item.type == QLatin1String("album_item") || item.type == QLatin1String("album")) {
      QJsonObject albumObject = item.data.value(QStringLiteral("album")).toObject();
      if (albumObject.isEmpty()) albumObject = item.data;
      if (!albumObject.contains(QStringLiteral("artists")) &&
          item.data.value(QStringLiteral("artists")).isArray()) {
        albumObject.insert(QStringLiteral("artists"),
                           item.data.value(QStringLiteral("artists")));
      }

      const Album album = parseAlbum(albumObject);
      if (!album.id.isEmpty() && !album.title.isEmpty()) section.albums.append(album);
    } else if (item.type == QLatin1String("playlist_item") ||
               item.type == QLatin1String("personal_playlist_item") ||
               item.type == QLatin1String("liked_playlist_item") ||
               item.type == QLatin1String("playlist") ||
               item.type == QLatin1String("personal-playlist")) {
      const PersonalPlaylist playlist = parsePersonalPlaylist(item);
      if (!playlist.title.isEmpty()) section.playlists.append(playlist);
    } else if (item.type == QLatin1String("mix_card_item") ||
               item.type == QLatin1String("mixes_grid_item") ||
               item.type == QLatin1String("mix_item")) {
      PersonalPlaylist playlist;
      playlist.id = QStringLiteral("mix");
      playlist.title = item.data.value(QStringLiteral("title")).toString();
      const QJsonArray covers = item.data.value(QStringLiteral("covers")).toArray();
      if (!covers.isEmpty()) {
        playlist.coverUri =
            covers.first().toObject().value(QStringLiteral("uri")).toString();
      }
      if (!playlist.title.isEmpty()) section.playlists.append(playlist);
    }
  }

  return section;
}
