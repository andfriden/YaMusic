#pragma once

#include <QElapsedTimer>
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QPointer>
#include <QStringList>
#include <QTimer>
#include <QUrlQuery>

#include <functional>
#include <optional>

#include "../Models/Track.h"
#include "Handles.h"
#include "HttpServer.h"
#include "RateLimit.h"

using WebRemote::Exchange;
using WebRemote::Handles;
using WebRemote::HttpServer;
using WebRemote::Request;

class PlaybackController;
class PlayerService;
class QNetworkAccessManager;
class QNetworkReply;
class QueueService;
struct SearchResults;

// Web remote — пульт для телефона в локальной сети. Держит HTTP-сервер,
// отдаёт встроенную страницу и API, следит за безопасностью: ключ только в
// заголовке Authorization, только локальные адреса и свой Host/Origin, без
// CORS, только handle-ы вместо сырых id и URL. По умолчанию выключен.
class WebRemoteController : public QObject {
  Q_OBJECT

  Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
  Q_PROPERTY(bool running READ running NOTIFY runningChanged)
  Q_PROPERTY(QString address READ address NOTIFY linkChanged)
  Q_PROPERTY(QString link READ link NOTIFY linkChanged)
  Q_PROPERTY(QString qrDataUrl READ qrDataUrl NOTIFY linkChanged)
  Q_PROPERTY(QString errorString READ errorString NOTIFY errorStringChanged)
  Q_PROPERTY(bool hasAlternativeAddress READ hasAlternativeAddress NOTIFY linkChanged)

public:
  // Всё, что пульту нужно от плеера, поиска и приложения. Сделано
  // функциями, чтобы контроллер не зависел от тяжёлых классов и его можно
  // было проверить без реального плеера.
  struct Backend {
    std::function<Track()> currentTrack;
    std::function<bool()> playing;
    std::function<bool()> loading;
    std::function<qint64()> positionMs;
    std::function<qint64()> durationMs;
    std::function<bool()> shuffle;
    std::function<int()> repeatMode; // QueueService::RepeatMode
    std::function<int()> volume;     // 0..100
    std::function<void()> play;
    std::function<void()> pause;
    std::function<void()> next;
    std::function<void()> previous;
    std::function<void(qint64)> seek;
    std::function<void(int)> setVolume;
    std::function<void(bool)> setShuffle;
    std::function<void(int)> setRepeat;
    std::function<bool(int)> playIndex;
    std::function<void(const QString &)> search;
  };

  explicit WebRemoteController(QueueService *queueService, Backend backend = {},
                               QObject *parent = nullptr);
  ~WebRemoteController() override;

  void setBackend(Backend backend);

  bool enabled() const;
  void setEnabled(bool enabled);

  bool running() const;
  QString address() const;
  QString link() const;
  QString qrDataUrl() const;
  QString errorString() const;
  bool hasAlternativeAddress() const;

  // Следующий адрес сети в списке.
  Q_INVOKABLE void nextAddress();
  // Новый ключ: старые ссылки и открытые страницы перестают работать.
  Q_INVOKABLE void newCode();
  Q_INVOKABLE void copyLink();

  // Результаты отдельного SearchService (не поиска окна).
  void deliverSearchResults(const SearchResults &results);
  void deliverSearchError(const QString &message);

  // Уведомления плеера приложения для потока событий.
  void notifyPlayerChanged(bool immediate = false);
  void notifyPositionChanged();

  // Для тестов: фактический порт сервера (0, если выключен).
  quint16 port() const;

signals:
  void enabledChanged();
  void runningChanged();
  void linkChanged();
  void errorStringChanged();

private:
  struct CoverData {
    QByteArray bytes;
    QByteArray type;
  };

  bool startServer();
  void stopServer();
  bool applyEnabled(bool enabled, bool persist);
  void setError(const QString &message);
  void refreshAddresses();
  void refreshLink();

  void handleRequest(Exchange *exchange);
  bool validateHostAndOrigin(Exchange *exchange);
  QStringList allowedHostHeaders(const Request &request) const;
  void servePage(Exchange *exchange, const Request &request);
  void openEvents(Exchange *exchange);
  void handleQueue(Exchange *exchange, const Request &request);
  void handleSearch(Exchange *exchange, const Request &request);
  void handleCover(Exchange *exchange, const Request &request, const QString &handle);
  void handleAction(Exchange *exchange, const Request &request, const QString &path);
  bool handleSimpleAction(const QString &path, const Request &request);
  void fetchCover(Exchange *exchange, const QUrl &url);
  void respondCover(Exchange *exchange, const CoverData &data);
  void storeCover(const QString &url, const CoverData &data);
  void cancelPendingSearch();

  void sendPlayerEvent();
  void broadcast(const QByteArray &event, const QJsonObject &data);
  void closeStreams(const QString &reason);
  void onQueueChanged();
  void reconcileQueueUids();
  void updateQueueTrackIds();

  QJsonObject playerJson();
  QJsonObject queueSummaryJson() const;
  QJsonObject queuePageJson(int offset, int limit);
  QJsonObject trackJson(const Track &track);
  QJsonObject artistJson(const Artist &artist);
  QJsonObject albumJson(const Album &album);
  QString coverHandle(const QString &coverUri);
  void addCoverTo(QJsonObject &object, const QString &coverUri);

  bool queueEditable() const;
  int currentQueueIndex() const;
  int indexOfUid(qint64 uid) const;
  void json(Exchange *exchange, const QJsonObject &object, int status = 200,
            const QList<QPair<QByteArray, QByteArray>> &headers = {});
  void respondError(Exchange *exchange, int status, const QString &code,
                    const QJsonObject &extra = {});

  QueueService *m_queue = nullptr;
  Backend m_backend;
  HttpServer *m_server = nullptr;
  QNetworkAccessManager *m_network = nullptr;

  bool m_enabled = false;
  bool m_running = false;
  QString m_error;
  QString m_key;
  QString m_address;
  QString m_qrDataUrl;
  QStringList m_addresses;
  int m_addressIndex = 0;
  quint16 m_port = 0;

  Handles m_handles;
  QList<QPointer<Exchange>> m_streams;
  QTimer m_playerTimer;
  QElapsedTimer m_lastPlayerEvent;
  qint64 m_lastPlayerDuration = -1;
  QTimer m_queueTimer;
  quint64 m_queueRevision = 1;
  QList<qint64> m_queueUids;
  QStringList m_queueTrackIds;
  qint64 m_nextUid = 1;
  bool m_adjustingQueue = false;

  QPointer<Exchange> m_searchExchange;
  RateLimit m_searchLimiter;
  RateLimit m_actionLimiter;
  RateLimit m_coverLimiter;

  QHash<QString, CoverData> m_coverCache;
  QStringList m_coverCacheOrder;
};
