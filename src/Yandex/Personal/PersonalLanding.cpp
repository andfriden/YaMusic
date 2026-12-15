#include "PersonalLanding.h"
#include "LandingBlocks.h"
#include "../../Network/ApiError.h"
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
const QString kLandingBlocks =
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
  return LandingBlocks::sectionType(type);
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
  query.addQueryItem("blocks", kLandingBlocks);
  const QString path = "/landing3?" + query.toString(QUrl::FullyEncoded);
  QNetworkReply *reply = m_yandexClient->get(path);

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const QByteArray data = reply->readAll();

    if (reply->error() != QNetworkReply::NoError) {
      emit errorOccurred(Network::describeReplyError(reply));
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
      PersonalLandingSection section = LandingBlocks::parseSection(block);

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
          const PersonalPlaylist playlist = LandingBlocks::parsePersonalPlaylist(item);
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
          const Podcast podcast = LandingBlocks::parsePodcast(item.data);
          if (podcast.id.isEmpty() && podcast.title.isEmpty()) continue;
          allPodcasts.append(podcast);
        }
      }

      sections.append(section);
    }

    sortSectionsByBlockOrder(sections);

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

  // Плоские подборки и подкасты приходят из /landing3 и при поздних
  // блоках не меняются, поэтому отдаём их один раз.
  auto extrasEmitted = std::make_shared<bool>(false);

  fetchBlockSections(pending, sections,
                     [this, playlists, podcasts, extrasEmitted](
                         QList<PersonalLandingSection> result) {
                       emit loaded(result);

                       if (*extrasEmitted) return;
                       *extrasEmitted = true;

                       if (!podcasts.isEmpty()) emit podcastsReceived(podcasts);
                       if (!playlists.isEmpty()) emit personalPlaylistsReceived(playlists);
                     });
}

void PersonalLanding::sortSectionsByBlockOrder(
    QList<PersonalLandingSection> &sections) const {
  // Порядок секций — как в скелете: «Для вас», новые релизы, подборки
  // и остальное в том же порядке, что у официального клиента. Секции,
  // которых нет в скелете, остаются в конце.
  if (m_blockOrder.isEmpty()) return;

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

void PersonalLanding::fetchBlockSections(
    const QList<SkeletonBlock> &blocks,
    const QList<PersonalLandingSection> &initial,
    const std::function<void(QList<PersonalLandingSection>)> &onDone) {
  auto sections = std::make_shared<QList<PersonalLandingSection>>(initial);
  // Поздний блок не теряется: после таймаута каждый пришедший блок
  // обновляет уже показанную страницу.
  auto timedOut = std::make_shared<bool>(false);
  auto completed = std::make_shared<bool>(false);

  auto finish = [this, sections, onDone]() {
    sortSectionsByBlockOrder(*sections);
    onDone(*sections);
  };

  if (blocks.isEmpty()) {
    finish();
    return;
  }

  auto remaining = std::make_shared<int>(blocks.size());
  auto done = [remaining, finish, timedOut, completed]() {
    if (--*remaining > 0) {
      if (*timedOut) finish();
      return;
    }

    *completed = true;
    finish();
  };

  // Один зависший блок не должен оставлять главную страницу пустой.
  QTimer::singleShot(3000, this, [finish, timedOut, completed]() {
    if (*completed) return;
    *timedOut = true;
    finish();
  });

  for (const SkeletonBlock &block : blocks) {
    // Адрес блока приходит из сетевого ответа: допускаем только путь API
    // (или абсолютный URL того же API), иначе не запрашиваем чужой хост.
    const QString blockPath = YandexClient::normalizeApiPath(block.uri);
    if (blockPath.isEmpty()) {
      done();
      continue;
    }

    QNetworkReply *reply = m_yandexClient->get(blockPath);

    if (reply == nullptr) {
      done();
      continue;
    }

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, block, sections, done]() {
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
                  sections->append(section);
                }
              }

              done();
            });
  }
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
      emit errorOccurred(Network::describeReplyError(reply));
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
    const QString error = Network::describeReplyError(reply);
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

  fetchBlockSections(m_skeletonBlocks, {},
                     [this](QList<PersonalLandingSection> sections) {
                       emit loaded(sections);
                     });
}
