#pragma once

#include "../../Models/PersonalPlaylist.h"
#include "../../Models/Podcast.h"
#include "../../Models/Track.h"
#include <QJsonObject>
#include <QJsonArray>
#include <QList>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

namespace SpecialPlaylistId {
inline const QString Likes = QStringLiteral("likes");
inline const QString History = QStringLiteral("history");
}

struct PersonalLandingItem {
  QString id;
  QString type;
  QJsonObject data;
};

struct PersonalLandingSection {
  QString id;
  QString title;
  QString type;
  QString typeForFrom;
  QString description;
  // «Смотреть всё»: weblink блока (/tag/jazz, /landing/tag_jazz и т.п.).
  QString viewAllTarget;
  QList<PersonalLandingItem> items;
  QList<PersonalPlaylist> playlists;
  QList<Album> albums;
};

class YandexAuth;
class YandexClient;

class PersonalLanding : public QObject {
  Q_OBJECT

public:
  explicit PersonalLanding(YandexAuth *auth, QObject *parent = nullptr);
  void load();

  // Персональное «Колесо»: POST /wheel/new — подборки по трекам/альбомам.
  void loadWheel();

  // «Смотреть всё»: содержимое блока лендинга.
  void loadBlockEntities(const QString &blockId);

  // Вкладки скелета («Для вас / Тренды»).
  QStringList tabTitles() const;
  int selectedTab() const;
  void selectTab(int index);

signals:
  void loaded(const QList<PersonalLandingSection> &sections);
  void personalPlaylistsReceived(const QList<PersonalPlaylist> &playlists);
  void podcastsReceived(const QList<Podcast> &podcasts);

  // Плоский список элементов «Колеса»: [{id, type, title, coverUri, ...}].
  void wheelReceived(const QVariantList &items);

  void blockEntitiesReceived(const QString &blockId, const QJsonArray &items);

  void tabsChanged();

  void errorOccurred(const QString &message);

private:
  // Блок скелета с адресом данных: грузится отдельным запросом.
  struct SkeletonBlock {
    QString id;
    QString type;
    QString title;
    QString uri;
    QString viewAll;
  };

  struct SkeletonTab {
    QString id;
    QString title;
    QList<SkeletonBlock> blocks;
  };

  void requestSkeleton();
  void requestLandingData();
  void loadExtraBlocks(const QList<PersonalLandingSection> &sections,
                       const QList<PersonalPlaylist> &playlists,
                       const QList<Podcast> &podcasts);
  void requestTabData();
  // Порядок секций по скелету и общая догрузка блоков: используются
  // и главной вкладкой, и остальными.
  void sortSectionsByBlockOrder(QList<PersonalLandingSection> &sections) const;
  void fetchBlockSections(
      const QList<SkeletonBlock> &blocks,
      const QList<PersonalLandingSection> &initial,
      const std::function<void(QList<PersonalLandingSection>)> &onDone);
  PersonalLandingSection buildSection(const SkeletonBlock &block,
                                      const QJsonObject &payload) const;
  void rebuildCurrentBlocks();
  static QString sectionTypeForBlock(const QString &type);

  PersonalLandingItem parseItem(const QJsonObject &object) const;
  PersonalLandingSection parseSection(const QJsonObject &object) const;
  PersonalPlaylist parsePersonalPlaylist(const PersonalLandingItem &item) const;
  Podcast parsePodcast(const QJsonObject &object) const;

  YandexAuth *m_auth = nullptr;
  YandexClient *m_yandexClient = nullptr;
  // Порядок секций из /landing/skeleton/main.
  QStringList m_blockOrder;
  QList<SkeletonBlock> m_skeletonBlocks;
  QList<SkeletonBlock> m_headBlocks;
  QList<SkeletonTab> m_skeletonTabs;
  int m_selectedTab = 0;
};