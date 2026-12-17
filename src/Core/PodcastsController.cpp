#include "PodcastsController.h"
#include "../Yandex/Auth/YandexAuth.h"
#include "../Yandex/YandexClient.h"
#include <QCoreApplication>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QTimer>
#include <QUrlQuery>

namespace {
bool readResult(QNetworkReply *reply, QJsonObject &result, QString &error) {
  const int status = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
  if (reply->error() != QNetworkReply::NoError) {
    error = status == 401 || status == 403
                ? QCoreApplication::translate("YaMusic", "Нет доступа. Проверьте авторизацию Яндекс Музыки.")
                : QCoreApplication::translate("YaMusic", "Не удалось загрузить данные. Попробуйте обновить страницу.");
    return false;
  }
  QJsonParseError parseError;
  const QJsonDocument document = QJsonDocument::fromJson(reply->readAll(), &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject() ||
      document.object().contains("error") || !document.object().value("result").isObject()) {
    error = QCoreApplication::translate("YaMusic", "Не удалось разобрать ответ Яндекс Музыки.");
    return false;
  }
  result = document.object().value("result").toObject();
  return true;
}
} // namespace

PodcastsController::PodcastsController(YandexAuth *auth, QObject *parent)
    : YandexServiceBase(auth, parent) {
  connect(auth, &YandexAuth::authenticationChanged, this, [this]() {
    reset();
    if (m_requested) refresh();
  });
}

QVariantList PodcastsController::shelf() const {
  QVariantList result;
  for (const auto &item : m_shelf) result.append(item.data);
  return result;
}

QVariantList PodcastsController::episodes() const {
  QVariantList result;
  for (const Track &track : m_episodes) result.append(Podcasts::episodeData(track));
  return result;
}

QNetworkReply *PodcastsController::get(const QString &path) {
  QNetworkReply *reply = m_yandexClient->get(path);
  QTimer::singleShot(20000, reply, [reply]() {
    if (reply->isRunning()) reply->abort();
  });
  return reply;
}

void PodcastsController::cancel(QPointer<QNetworkReply> &reply) {
  if (!reply) return;
  disconnect(reply, nullptr, this, nullptr);
  reply->abort();
  reply->deleteLater();
  reply.clear();
}

void PodcastsController::reset() {
  search({});
  cancel(m_shelfReply);
  cancel(m_episodesReply);
  m_loadingShelf = m_loadingEpisodes = false;
  m_shelf.clear();
  m_pendingShelf.clear();
  m_shelfKeys.clear();
  m_episodes.clear();
  m_shelfError.clear();
  m_episodesError.clear();
  emit shelfChanged();
  emit episodesChanged();
  emit stateChanged();
}

void PodcastsController::refresh() {
  m_requested = true;
  if (!ensureAuthenticated()) {
    reset();
    m_shelfError = m_episodesError =
        QCoreApplication::translate("YaMusic", "Войдите в аккаунт Яндекс Музыки.");
    emit stateChanged();
    return;
  }
  if (!m_loadingShelf) {
    m_loadingShelf = true;
    m_shelfError.clear();
    m_pendingShelf.clear();
    m_shelfKeys.clear();
    loadShelfPage(0);
  }
  if (!m_loadingEpisodes) {
    m_loadingEpisodes = true;
    m_episodesError.clear();
    loadEpisodes();
  }
  emit stateChanged();
}

void PodcastsController::loadShelfPage(int pageNumber) {
  QNetworkReply *reply =
      get(QStringLiteral("/non-music/bookshelf/liked?page=%1&page-size=50").arg(pageNumber));
  m_shelfReply = reply;
  connect(reply, &QNetworkReply::finished, this, [this, reply, pageNumber]() {
    if (m_shelfReply != reply) { reply->deleteLater(); return; }
    m_shelfReply.clear();
    QJsonObject result;
    const bool ok = readResult(reply, result, m_shelfError);
    reply->deleteLater();
    const auto page = Podcasts::parseShelf(result, pageNumber);
    if (ok && page.valid) {
      for (const auto &item : page.items) {
        const QString key = item.data.value("kind").toString() + ":" + item.data.value("id").toString();
        if (m_shelfKeys.contains(key)) continue;
        m_shelfKeys.insert(key);
        m_pendingShelf.append(item);
      }
      if (page.nextPage >= 0) { loadShelfPage(page.nextPage); return; }
      m_shelf = m_pendingShelf;
      emit shelfChanged();
    } else if (ok) {
      m_shelfError = QCoreApplication::translate("YaMusic", "Не удалось разобрать список на полке.");
    }
    m_pendingShelf.clear();
    m_shelfKeys.clear();
    m_loadingShelf = false;
    emit stateChanged();
  });
}

void PodcastsController::loadEpisodes(const QString &playlistPath) {
  // Путь плейлиста строится из ответа API — пропускаем только путь нашего
  // API (или абсолютный URL того же API), без чужих хостов.
  const QString path = playlistPath.isEmpty()
                           ? QStringLiteral("/non-music/new-episodes")
                           : YandexClient::normalizeApiPath(playlistPath);
  if (path.isEmpty()) {
    m_loadingEpisodes = false;
    m_episodesError =
        QCoreApplication::translate("YaMusic", "Некорректный адрес плейлиста подкаста.");
    emit stateChanged();
    return;
  }

  QNetworkReply *reply = get(path);
  m_episodesReply = reply;
  connect(reply, &QNetworkReply::finished, this, [this, reply, playlistPath]() {
    if (m_episodesReply != reply) { reply->deleteLater(); return; }
    m_episodesReply.clear();
    QJsonObject result;
    const bool ok = readResult(reply, result, m_episodesError);
    reply->deleteLater();
    const auto page = playlistPath.isEmpty() ? Podcasts::parseEpisodes(result)
                                             : Podcasts::parseEpisodePlaylist(result);
    if (ok && page.valid && !page.playlistPath.isEmpty() && playlistPath.isEmpty()) {
      loadEpisodes(page.playlistPath);
      return;
    }
    if (ok && page.valid && page.playlistPath.isEmpty()) {
      m_episodes = page.tracks;
      emit episodesChanged();
    } else if (ok) {
      m_episodesError =
          QCoreApplication::translate("YaMusic", "Не удалось получить полный список новых выпусков.");
    }
    m_loadingEpisodes = false;
    emit stateChanged();
  });
}

void PodcastsController::search(const QString &query) {
  cancel(m_searchReply);
  m_searching = false;
  m_nextSearchPage = -1;
  m_searchResults.clear();
  m_searchIds.clear();
  m_searchError.clear();
  const QString trimmed = query.trimmed();
  if (m_searchQuery != trimmed) {
    m_searchQuery = trimmed;
    emit searchQueryChanged();
  }
  emit searchChanged();
  if (!trimmed.isEmpty()) {
    if (ensureAuthenticated()) loadSearchPage(0);
    else
      m_searchError = QCoreApplication::translate("YaMusic", "Войдите в аккаунт Яндекс Музыки.");
  }
  emit stateChanged();
}

void PodcastsController::loadMoreSearch() {
  if (m_searching || m_nextSearchPage < 0 || m_searchQuery.isEmpty()) return;
  if (!ensureAuthenticated()) {
    search(m_searchQuery);
    return;
  }
  loadSearchPage(m_nextSearchPage);
}

void PodcastsController::loadSearchPage(int pageNumber) {
  m_searching = true;
  m_searchError.clear();
  QUrlQuery parameters;
  parameters.addQueryItem("text", m_searchQuery);
  parameters.addQueryItem("type", "podcast");
  parameters.addQueryItem("page", QString::number(pageNumber));
  QNetworkReply *reply = get("/search?" + parameters.toString(QUrl::FullyEncoded));
  m_searchReply = reply;
  const QString query = m_searchQuery;
  connect(reply, &QNetworkReply::finished, this, [this, reply, pageNumber, query]() {
    if (m_searchReply != reply || query != m_searchQuery) { reply->deleteLater(); return; }
    m_searchReply.clear();
    QJsonObject result;
    const bool ok = readResult(reply, result, m_searchError);
    reply->deleteLater();
    const auto page = Podcasts::parseSearch(result, pageNumber);
    if (ok && page.valid) {
      for (const QVariant &item : page.items) {
        const QString id = item.toMap().value("id").toString();
        if (m_searchIds.contains(id)) continue;
        m_searchIds.insert(id);
        m_searchResults.append(item);
      }
      m_nextSearchPage = page.nextPage;
      emit searchChanged();
    } else if (ok) {
      m_searchError = QCoreApplication::translate("YaMusic", "Не удалось разобрать результаты поиска.");
    }
    m_searching = false;
    emit stateChanged();
  });
  emit stateChanged();
}

void PodcastsController::openSearchResult(int index) {
  if (index < 0 || index >= m_searchResults.size()) return;
  emit albumRequested(m_searchResults.at(index).toMap().value("id").toString());
}

void PodcastsController::openShelfItem(int index) {
  if (index < 0 || index >= m_shelf.size()) return;
  const auto &item = m_shelf.at(index);
  const QString kind = item.data.value("kind").toString();
  if (kind == "album") emit albumRequested(item.data.value("id").toString());
  else if (kind == "playlist")
    emit playlistRequested(item.data.value("uid").toString(),
                           item.data.value("playlistKind").toInt());
  else if (kind == "track")
    playTracks({item.track}, 0, QCoreApplication::translate("YaMusic", "Моя полка"));
}

void PodcastsController::playEpisode(int index) {
  playTracks(m_episodes, index, QCoreApplication::translate("YaMusic", "Новые выпуски"));
}

void PodcastsController::playTracks(const QList<Track> &tracks, int index,
                                    const QString &title) {
  if (index < 0 || index >= tracks.size()) return;
  if (!tracks.at(index).available) {
    emit statusChanged(QCoreApplication::translate(
        "YaMusic", "Этот выпуск недоступен для воспроизведения через Яндекс Музыку."));
    return;
  }
  QList<Track> playable;
  int selected = 0;
  for (int i = 0; i < tracks.size(); ++i) {
    if (!tracks.at(i).available) continue;
    if (i < index) ++selected;
    playable.append(tracks.at(i));
  }
  emit playRequested(playable, selected, title);
}
