#include "PersonalController.h"
#include <QCoreApplication>

void PersonalController::connectRecommendations() {
  connect(m_personalLanding, &PersonalLanding::loaded, this,
          [this](const QList<PersonalLandingSection> &sections) {
            m_loadingRecommendations = false;
            emit loadingRecommendationsChanged();
            m_recommendationSections = sections;
            QList<PersonalPlaylist> playlists;

            for (const PersonalLandingSection &section : sections) {
              for (const PersonalPlaylist &playlist : section.playlists) {
                if (playlist.uid.isEmpty()) continue;
                playlists.append(playlist);
              }
            }

            m_recommendationPlaylists = playlists;

            m_personalPlaylistsModel->setSections(sections);

            emit recommendationsLoaded();
            emit statusChanged(
                QCoreApplication::translate("YaMusic", "Загружено блоков рекомендаций: %1").arg(sections.size()));
          });

  connect(m_personalLanding, &PersonalLanding::podcastsReceived, this,
          [this](const QList<Podcast> &podcasts) {
            m_podcasts = podcasts;
            emit podcastsChanged();

            if (!podcasts.isEmpty()) {
              emit statusChanged(
                  QCoreApplication::translate("YaMusic", "Подкастов загружено: %1").arg(podcasts.size()));
            }
          });

  connect(m_personalLanding, &PersonalLanding::wheelReceived, this,
          [this](const QVariantList &items) {
            m_wheelItems = items;
            emit wheelItemsChanged();
            if (!items.isEmpty()) {
              emit statusChanged(
                  QCoreApplication::translate("YaMusic", "Колесо: элементов %1").arg(items.size()));
            }
          });

  connect(m_personalLanding, &PersonalLanding::tabsChanged, this,
          [this]() { emit landingTabsChanged(); });

  connect(m_personalLanding, &PersonalLanding::errorOccurred, this, [this](const QString &message) {m_loadingRecommendations = false;
  emit loadingRecommendationsChanged();
  m_recommendationSections.clear();
  m_recommendationPlaylists.clear();
  m_podcasts.clear();
  emit podcastsChanged();

  m_personalPlaylistsModel->clear();

    emit statusChanged(QCoreApplication::translate("YaMusic", "Ошибка загрузки рекомендаций: %1").arg(message));
  });
}

void PersonalController::loadRecommendations() {
  if (m_loadingRecommendations) {
    return;
  }

  m_loadingRecommendations = true;
  emit loadingRecommendationsChanged();
  m_recommendationSections.clear();
  m_recommendationPlaylists.clear();
  m_podcasts.clear();
  emit podcastsChanged();

  m_personalPlaylistsModel->clear();

  emit statusChanged(QCoreApplication::translate("YaMusic", "Загрузка рекомендаций..."));
  m_personalLanding->load();
  m_newPlaylistsService->load();
}

void PersonalController::selectPersonalPlaylist(const QString &uid, int kind) {
  const QString playlistUid = uid.trimmed();

  if (playlistUid.isEmpty() || kind <= 0) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Некорректный плейлист"));
    return;
  }

  PersonalPlaylist selectedPlaylist;

  for (const PersonalPlaylist &playlist : m_recommendationPlaylists) {
    if (playlist.uid == playlistUid && playlist.kind == kind) {
      selectedPlaylist = playlist;
      break;
    }
  }

  if (selectedPlaylist.uid.isEmpty()) {
    for (const PersonalLandingSection &section : m_recommendationSections) {
      for (const PersonalPlaylist &playlist : section.playlists) {
        if (playlist.uid == playlistUid && playlist.kind == kind) {
          selectedPlaylist = playlist;
          break;
        }
      }

      if (!selectedPlaylist.uid.isEmpty()) {
        break;
      }
    }
  }

  if (selectedPlaylist.uid.isEmpty()) {
    emit statusChanged(QCoreApplication::translate("YaMusic", "Плейлист не найден"));
    return;
  }

  m_myWaveQueueActive = false;
  m_waitingForMoreMyWave = false;
  emit personalPlaylistSelected(selectedPlaylist);
}
void PersonalController::loadWheel() {
  m_wheelItems.clear();
  emit wheelItemsChanged();
  emit statusChanged(QCoreApplication::translate("YaMusic", "Загрузка Колеса..."));
  m_personalLanding->loadWheel();
}

QVariantList PersonalController::wheelItems() const {
  return m_wheelItems;
}

QVariantList PersonalController::newReleasesAlbums() const {
  QVariantList out;

  for (const PersonalLandingSection &section : m_recommendationSections) {
    if (section.type != "new-releases") continue;

    for (const Album &album : section.albums) {
      QVariantMap object;
      object.insert("albumId", album.id);
      object.insert("title", album.title);
      QStringList artistNames;
      for (const Artist &artist : album.artists) {
        if (!artist.name.isEmpty()) artistNames.append(artist.name);
      }
      object.insert("artist", artistNames.join(", "));
      object.insert("coverUri", album.coverUri);
      object.insert("year", album.year);
      out.append(object);
    }
    break;
  }

  return out;
}

QStringList PersonalController::landingTabs() const {
  return m_personalLanding != nullptr ? m_personalLanding->tabTitles() : QStringList{};
}

int PersonalController::landingTabIndex() const {
  return m_personalLanding != nullptr ? m_personalLanding->selectedTab() : 0;
}

void PersonalController::selectLandingTab(int index) {
  if (m_personalLanding == nullptr) return;
  if (index == m_personalLanding->selectedTab()) return;

  m_loadingRecommendations = true;
  emit loadingRecommendationsChanged();

  m_recommendationSections.clear();
  m_recommendationPlaylists.clear();
  m_podcasts.clear();
  emit podcastsChanged();

  m_personalPlaylistsModel->clear();

  m_personalLanding->selectTab(index);
}
