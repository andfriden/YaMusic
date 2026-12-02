#pragma once

#include "../Yandex/Personal/PodcastLibraryParser.h"
#include "../Yandex/YandexServiceBase.h"
#include <QPointer>
#include <QSet>
#include <QVariantList>

class QNetworkReply;

class PodcastsController : public YandexServiceBase {
  Q_OBJECT
  Q_PROPERTY(QVariantList shelf READ shelf NOTIFY shelfChanged)
  Q_PROPERTY(QVariantList episodes READ episodes NOTIFY episodesChanged)
  Q_PROPERTY(bool loadingShelf READ loadingShelf NOTIFY stateChanged)
  Q_PROPERTY(bool loadingEpisodes READ loadingEpisodes NOTIFY stateChanged)
  Q_PROPERTY(QString shelfError READ shelfError NOTIFY stateChanged)
  Q_PROPERTY(QString episodesError READ episodesError NOTIFY stateChanged)
  Q_PROPERTY(QVariantList searchResults READ searchResults NOTIFY searchChanged)
  Q_PROPERTY(QString searchQuery READ searchQuery NOTIFY searchQueryChanged)
  Q_PROPERTY(QString searchError READ searchError NOTIFY stateChanged)
  Q_PROPERTY(bool searching READ searching NOTIFY stateChanged)
  Q_PROPERTY(bool hasMoreSearch READ hasMoreSearch NOTIFY stateChanged)
public:
  explicit PodcastsController(YandexAuth *auth, QObject *parent = nullptr);
  QVariantList shelf() const;
  QVariantList episodes() const;
  bool loadingShelf() const { return m_loadingShelf; }
  bool loadingEpisodes() const { return m_loadingEpisodes; }
  QString shelfError() const { return m_shelfError; }
  QString episodesError() const { return m_episodesError; }
  QVariantList searchResults() const { return m_searchResults; }
  QString searchQuery() const { return m_searchQuery; }
  QString searchError() const { return m_searchError; }
  bool searching() const { return m_searching; }
  bool hasMoreSearch() const { return m_nextSearchPage >= 0; }
  Q_INVOKABLE void search(const QString &query);
  Q_INVOKABLE void loadMoreSearch();
  Q_INVOKABLE void openSearchResult(int index);
  Q_INVOKABLE void refresh();
  Q_INVOKABLE void openShelfItem(int index);
  Q_INVOKABLE void playEpisode(int index);
signals:
  void shelfChanged();
  void episodesChanged();
  void stateChanged();
  void searchChanged();
  void searchQueryChanged();
  void albumRequested(const QString &id);
  void playlistRequested(const QString &uid, int kind);
  void playRequested(const QList<Track> &tracks, int index, const QString &title);
  void statusChanged(const QString &message);
protected:
  virtual QNetworkReply *get(const QString &path);
private:
  void reset();
  void loadShelfPage(int page);
  void loadEpisodes(const QString &playlistPath = {});
  void loadSearchPage(int page);
  void playTracks(const QList<Track> &tracks, int index, const QString &title);
  void cancel(QPointer<QNetworkReply> &reply);
  QList<Podcasts::ShelfItem> m_shelf;
  QList<Podcasts::ShelfItem> m_pendingShelf;
  QSet<QString> m_shelfKeys;
  QList<Track> m_episodes;
  QPointer<QNetworkReply> m_shelfReply;
  QPointer<QNetworkReply> m_episodesReply;
  bool m_loadingShelf = false;
  bool m_loadingEpisodes = false;
  bool m_requested = false;
  QString m_shelfError;
  QString m_episodesError;
  QVariantList m_searchResults;
  QSet<QString> m_searchIds;
  QPointer<QNetworkReply> m_searchReply;
  QString m_searchQuery;
  QString m_searchError;
  int m_nextSearchPage = -1;
  bool m_searching = false;
};
