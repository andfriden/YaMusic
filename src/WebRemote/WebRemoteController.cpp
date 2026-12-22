#include "WebRemoteController.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QDateTime>
#include <QFile>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QSet>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSettings>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>
#include <cmath>
#include <limits>

#include "../Queue/QueueService.h"
#include "../Yandex/Catalog/SearchResult.h"
#include "Addresses.h"
#include "Key.h"
#include "QrCode.h"

using namespace WebRemote;

namespace {

using Headers = QList<QPair<QByteArray, QByteArray>>;

constexpr int kPositionIntervalMs = 5000;
constexpr int kCoverTimeoutMs = 20000;
constexpr int kMaxCoverBytes = 8 * 1024 * 1024;
constexpr int kMaxCoverCacheEntries = 32;
constexpr qint64 kMaxInteger = (qint64(1) << 53) - 1;
constexpr int kSearchResultArtists = 20;
constexpr int kSearchResultAlbums = 20;
constexpr int kSearchResultTracks = 30;
constexpr const char *kEnabledKey = "webRemote/enabled";
constexpr const char *kPortKey = "webRemote/port";
constexpr quint16 kDefaultPort = 8787;

QByteArray compact(const QJsonObject &object) {
  return QJsonDocument(object).toJson(QJsonDocument::Compact);
}

QString repeatName(int mode) {
  switch (mode) {
  case QueueService::RepeatAll:
    return QStringLiteral("all");
  case QueueService::RepeatOne:
    return QStringLiteral("one");
  default:
    return QStringLiteral("off");
  }
}

std::optional<qsizetype> pageArgument(const QUrlQuery &query, const QString &key,
                                      qsizetype fallback) {
  if (!query.hasQueryItem(key)) return fallback;
  const QString value = query.queryItemValue(key, QUrl::FullyDecoded);
  if (value.isEmpty() ||
      !std::all_of(value.cbegin(), value.cend(), [](QChar ch) {
        return ch >= QLatin1Char('0') && ch <= QLatin1Char('9');
      })) {
    return std::nullopt;
  }
  bool valid = false;
  const quint64 parsed = value.toULongLong(&valid);
  if (!valid || parsed > quint64(std::numeric_limits<qsizetype>::max())) {
    return std::nullopt;
  }
  return qsizetype(parsed);
}

std::optional<qint64> jsonInteger(const QJsonObject &object, const QString &name,
                                  qint64 min = 0, qint64 max = kMaxInteger) {
  const QJsonValue value = object.value(name);
  if (!value.isDouble()) return std::nullopt;
  const double number = value.toDouble();
  if (!std::isfinite(number) || number != std::floor(number)) return std::nullopt;
  if (number < double(min) || number > double(max)) return std::nullopt;
  return qint64(number);
}

QByteArray pageType(const QString &path) {
  if (path == QStringLiteral("/") || path == QStringLiteral("/index.html")) {
    return "text/html; charset=utf-8";
  }
  if (path == QStringLiteral("/app.js")) return "text/javascript; charset=utf-8";
  if (path == QStringLiteral("/style.css")) return "text/css; charset=utf-8";
  return {};
}

QByteArray policy() {
  return "default-src 'none'; script-src 'self'; style-src 'self'; img-src 'self' blob:; "
         "connect-src 'self'; base-uri 'none'; form-action 'none'; frame-ancestors 'none'";
}

QByteArray imageType(const QByteArray &bytes) {
  if (bytes.startsWith("\xff\xd8\xff")) return "image/jpeg";
  if (bytes.startsWith("\x89PNG\r\n\x1a\n")) return "image/png";
  if (bytes.startsWith("GIF87a") || bytes.startsWith("GIF89a")) return "image/gif";
  if (bytes.startsWith("RIFF") && QByteArrayView(bytes).mid(8, 4) == "WEBP") {
    return "image/webp";
  }
  return {};
}

QUrl normaliseCoverUrl(const QString &uri) {
  if (uri.trimmed().isEmpty()) return {};
  QString normalized = QUrl::fromPercentEncoding(uri.toUtf8()).trimmed();
  normalized.replace(QStringLiteral("%%"), QStringLiteral("400x400"));
  normalized.replace(QStringLiteral("%25%25"), QStringLiteral("400x400"));
  if (normalized.startsWith(QStringLiteral("http://"))) {
    normalized.replace(0, 7, QStringLiteral("https://"));
  }
  if (!normalized.startsWith(QStringLiteral("https://"))) {
    normalized.prepend(QStringLiteral("https://"));
  }
  const QUrl url(normalized);
  if (!url.isValid() || url.scheme() != QStringLiteral("https") ||
      url.host().isEmpty() || !url.userInfo().isEmpty()) {
    return {};
  }
  return url;
}


} // namespace

WebRemoteController::WebRemoteController(QueueService *queueService,
                                         Backend backend, QObject *parent)
    : QObject(parent), m_queue(queueService), m_backend(std::move(backend)),
      m_server(new HttpServer(this)), m_network(new QNetworkAccessManager(this)),
      m_searchLimiter(10, 10000), m_actionLimiter(60, 10000),
      m_coverLimiter(120, 10000) {
  if (m_queue != nullptr) {
    connect(m_queue, &QueueService::queueChanged, this,
            &WebRemoteController::onQueueChanged);
    connect(m_queue, &QueueService::currentChanged, this,
            &WebRemoteController::onQueueChanged);

    for (const Track &track : m_queue->tracks()) {
      m_queueTrackIds.append(track.id);
      m_queueUids.append(m_nextUid++);
    }
  }

  m_server->setHandler([this](Exchange *exchange) { handleRequest(exchange); });
  m_server->setPeerFilter([](const QHostAddress &peer) {
    return WebRemote::isLocalPeer(peer, WebRemote::interfaces());
  });

  m_playerTimer.setSingleShot(true);
  m_playerTimer.setInterval(50);
  connect(&m_playerTimer, &QTimer::timeout, this,
          &WebRemoteController::sendPlayerEvent);

  m_queueTimer.setSingleShot(true);
  m_queueTimer.setInterval(0);
  connect(&m_queueTimer, &QTimer::timeout, this, [this]() {
    if (!m_streams.isEmpty()) broadcast("queue", queueSummaryJson());
  });

  QSettings settings;
  if (settings.value(QString::fromLatin1(kEnabledKey), false).toBool()) {
    // Настройка сохранена с прошлого запуска: поднимаем сервер с новым
    // ключом, чтобы старые ссылки не действовали.
    applyEnabled(true, false);
  }
}

WebRemoteController::~WebRemoteController() {
  if (m_server != nullptr) m_server->close();
}

void WebRemoteController::setBackend(Backend backend) {
  m_backend = std::move(backend);
}

bool WebRemoteController::enabled() const {
  return m_enabled;
}

void WebRemoteController::setEnabled(bool enabled) {
  if (enabled == m_enabled) return;
  applyEnabled(enabled, true);
}

bool WebRemoteController::applyEnabled(bool enabled, bool persist) {
  if (enabled == m_enabled) return m_enabled;

  if (enabled) {
    if (!m_running && !startServer()) return false;
    m_enabled = true;
    if (persist) QSettings().setValue(QString::fromLatin1(kEnabledKey), true);
    emit enabledChanged();
    return true;
  }

  m_enabled = false;
  if (persist) QSettings().setValue(QString::fromLatin1(kEnabledKey), false);
  stopServer();
  emit enabledChanged();
  return true;
}

bool WebRemoteController::startServer() {
  if (m_running) return true;

  QSettings settings;
  const int storedPort = settings.value(QString::fromLatin1(kPortKey), int(kDefaultPort)).toInt();
  const quint16 preferred =
      storedPort > 0 && storedPort <= 65535 ? quint16(storedPort) : kDefaultPort;

  if (!m_server->listen(preferred)) {
    setError(tr("Не удалось открыть порт: %1").arg(m_server->errorString()));
    return false;
  }

  m_port = m_server->port();
  if (m_port != 0) {
    // Держим фактический порт для следующих запусков, чтобы ссылки жили.
    settings.setValue(QString::fromLatin1(kPortKey), int(m_port));
  }

  m_key = WebRemote::newKey();
  m_handles.clear();
  m_streams.clear();
  cancelPendingSearch();
  m_searchLimiter.reset();
  m_actionLimiter.reset();
  m_coverLimiter.reset();
  m_coverCache.clear();
  m_coverCacheOrder.clear();
  m_lastPlayerDuration = -1;

  refreshAddresses();
  m_running = true;
  setError({});
  refreshLink();
  emit runningChanged();
  return true;
}

void WebRemoteController::stopServer() {
  if (!m_running && m_key.isEmpty()) return;

  closeStreams(QStringLiteral("disabled"));
  cancelPendingSearch();
  m_server->close();
  m_handles.clear();
  m_key.clear();
  m_running = false;
  m_port = 0;
  m_address.clear();
  m_addresses.clear();
  m_addressIndex = 0;
  m_qrDataUrl.clear();
  setError({});
  emit linkChanged();
  emit runningChanged();
}

bool WebRemoteController::running() const {
  return m_running;
}

QString WebRemoteController::address() const {
  if (!m_running || m_addresses.isEmpty() || m_port == 0) return {};
  return m_addresses.value(m_addressIndex) + QLatin1Char(':') + QString::number(m_port);
}

QString WebRemoteController::link() const {
  const QString host = address();
  if (host.isEmpty() || m_key.isEmpty()) return {};
  return QStringLiteral("http://") + host + QStringLiteral("/#") + m_key;
}

QString WebRemoteController::qrDataUrl() const {
  return m_qrDataUrl;
}

QString WebRemoteController::errorString() const {
  return m_error;
}

bool WebRemoteController::hasAlternativeAddress() const {
  return m_running && m_addresses.size() > 1;
}

quint16 WebRemoteController::port() const {
  return m_port;
}

void WebRemoteController::setError(const QString &message) {
  if (m_error == message) return;
  m_error = message;
  emit errorStringChanged();
}

void WebRemoteController::refreshAddresses() {
  m_addresses = WebRemote::rank(WebRemote::interfaces());
  if (m_addresses.isEmpty()) m_addresses.append(QStringLiteral("127.0.0.1"));
  m_addressIndex = qBound(0, m_addressIndex, int(m_addresses.size()) - 1);
}

void WebRemoteController::refreshLink() {
  if (m_running && !m_key.isEmpty()) {
    m_qrDataUrl = WebRemote::qrDataUrl(link(), 384);
  } else {
    m_qrDataUrl.clear();
  }
  emit linkChanged();
}

void WebRemoteController::nextAddress() {
  if (!m_running || m_addresses.size() <= 1) return;
  m_addressIndex = (m_addressIndex + 1) % m_addresses.size();
  refreshLink();
}

void WebRemoteController::newCode() {
  if (!m_running) return;

  cancelPendingSearch();
  closeStreams(QStringLiteral("new_code"));
  m_key = WebRemote::newKey();
  m_handles.clear();
  m_searchLimiter.reset();
  m_actionLimiter.reset();
  m_coverLimiter.reset();
  refreshLink();
}

void WebRemoteController::copyLink() {
  const QString value = link();
  if (value.isEmpty()) return;
  if (auto *gui = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
    if (gui->clipboard() != nullptr) gui->clipboard()->setText(value);
  }
}

void WebRemoteController::notifyPlayerChanged(bool immediate) {
  if (!m_running) return;
  if (immediate) {
    m_playerTimer.stop();
    sendPlayerEvent();
  } else if (!m_playerTimer.isActive()) {
    m_playerTimer.start();
  }
}

void WebRemoteController::notifyPositionChanged() {
  if (!m_running || m_streams.isEmpty()) return;
  const qint64 duration =
      m_backend.durationMs ? m_backend.durationMs() : 0;
  const bool durationChanged = duration != m_lastPlayerDuration;
  const bool playing = m_backend.playing ? m_backend.playing() : false;
  if (durationChanged || !playing || !m_lastPlayerEvent.isValid() ||
      m_lastPlayerEvent.hasExpired(kPositionIntervalMs)) {
    notifyPlayerChanged(false);
  }
}

void WebRemoteController::sendPlayerEvent() {
  if (!m_running || m_streams.isEmpty()) return;
  m_lastPlayerEvent.start();
  m_lastPlayerDuration = m_backend.durationMs ? m_backend.durationMs() : 0;
  broadcast("player", playerJson());
}

void WebRemoteController::broadcast(const QByteArray &event, const QJsonObject &data) {
  const QByteArray bytes = compact(data);
  const auto streams = m_streams;
  for (const auto &stream : streams) {
    if (stream) stream->sendEvent(event, bytes);
  }
}

void WebRemoteController::closeStreams(const QString &reason) {
  const auto streams = m_streams;
  m_streams.clear();
  const QByteArray data =
      compact(QJsonObject{{QStringLiteral("reason"), reason}});
  for (const auto &stream : streams) {
    if (!stream) continue;
    if (stream->isStreaming()) {
      stream->sendEvent("kicked", data);
      stream->closeGracefully();
    } else {
      stream->respond({409, "application/json",
                       compact(QJsonObject{{QStringLiteral("error"),
                                            QStringLiteral("conflict")}}) });
    }
  }
}

void WebRemoteController::onQueueChanged() {
  if (m_adjustingQueue) {
    // Списки uid уже поправлены действием; просто сообщаем об изменении.
  } else {
    reconcileQueueUids();
  }
  ++m_queueRevision;
  if (!m_queueTimer.isActive()) m_queueTimer.start();
}

void WebRemoteController::reconcileQueueUids() {
  if (m_queue == nullptr) {
    m_queueUids.clear();
    m_queueTrackIds.clear();
    return;
  }

  const QList<Track> tracks = m_queue->tracks();
  QList<qint64> newUids;
  QStringList newIds;
  newUids.reserve(tracks.size());
  newIds.reserve(tracks.size());

  qsizetype oldPos = 0;
  for (const Track &track : tracks) {
    qint64 uid = 0;
    for (qsizetype i = oldPos; i < m_queueTrackIds.size(); ++i) {
      if (m_queueTrackIds.at(i) == track.id) {
        uid = m_queueUids.value(i);
        oldPos = i + 1;
        break;
      }
    }
    if (uid == 0) uid = m_nextUid++;
    newUids.append(uid);
    newIds.append(track.id);
  }

  m_queueUids = newUids;
  m_queueTrackIds = newIds;
}

void WebRemoteController::updateQueueTrackIds() {
  m_queueTrackIds.clear();
  if (m_queue == nullptr) return;
  for (const Track &track : m_queue->tracks()) m_queueTrackIds.append(track.id);
}

int WebRemoteController::currentQueueIndex() const {
  return m_queue != nullptr ? m_queue->currentIndex() : -1;
}

int WebRemoteController::indexOfUid(qint64 uid) const {
  return int(m_queueUids.indexOf(uid));
}

bool WebRemoteController::queueEditable() const {
  if (m_queue == nullptr) return false;
  const QString type = m_queue->sourceType();
  return type != QStringLiteral("station") && type != QStringLiteral("myWave") &&
         type != QStringLiteral("artistRadio");
}

QString WebRemoteController::coverHandle(const QString &coverUri) {
  if (coverUri.isEmpty()) return {};
  Handles::Item item;
  item.kind = Handles::Item::Kind::Cover;
  item.coverUri = coverUri;
  return m_handles.add(item);
}

void WebRemoteController::addCoverTo(QJsonObject &object, const QString &coverUri) {
  const QString handle = coverHandle(coverUri);
  if (!handle.isEmpty()) object.insert(QStringLiteral("cover"), handle);
}

QJsonObject WebRemoteController::trackJson(const Track &track) {
  QJsonObject object;
  object.insert(QStringLiteral("title"), track.title);

  Handles::Item item;
  item.kind = Handles::Item::Kind::Track;
  item.track = track;
  const QString id = m_handles.add(item);
  if (!id.isEmpty()) object.insert(QStringLiteral("id"), id);

  QJsonArray artists;
  for (const Artist &artist : track.artists) {
    if (artist.name.trimmed().isEmpty()) continue;
    QJsonObject entry;
    entry.insert(QStringLiteral("name"), artist.name);
    if (!artist.id.isEmpty()) {
      Handles::Item artistItem;
      artistItem.kind = Handles::Item::Kind::Artist;
      artistItem.artist = artist;
      const QString artistId = m_handles.add(artistItem);
      if (!artistId.isEmpty()) entry.insert(QStringLiteral("id"), artistId);
    }
    addCoverTo(entry, artist.coverUri);
    artists.append(entry);
  }
  if (!artists.isEmpty()) object.insert(QStringLiteral("artists"), artists);

  if (!track.albums.isEmpty()) {
    const Album &album = track.albums.first();
    QJsonObject albumObject;
    albumObject.insert(QStringLiteral("title"), album.title);
    if (!album.id.isEmpty()) {
      Handles::Item albumItem;
      albumItem.kind = Handles::Item::Kind::Album;
      albumItem.album = album;
      const QString albumId = m_handles.add(albumItem);
      if (!albumId.isEmpty()) albumObject.insert(QStringLiteral("id"), albumId);
    }
    addCoverTo(albumObject, album.coverUri);
    object.insert(QStringLiteral("album"), albumObject);
  }

  object.insert(QStringLiteral("durationMs"), track.durationMs);
  if (!track.version.isEmpty()) object.insert(QStringLiteral("version"), track.version);
  addCoverTo(object, track.coverUri);
  return object;
}

QJsonObject WebRemoteController::artistJson(const Artist &artist) {
  QJsonObject object;
  object.insert(QStringLiteral("name"), artist.name);
  if (!artist.id.isEmpty()) {
    Handles::Item item;
    item.kind = Handles::Item::Kind::Artist;
    item.artist = artist;
    const QString id = m_handles.add(item);
    if (!id.isEmpty()) object.insert(QStringLiteral("id"), id);
  }
  addCoverTo(object, artist.coverUri);
  return object;
}

QJsonObject WebRemoteController::albumJson(const Album &album) {
  QJsonObject object;
  object.insert(QStringLiteral("title"), album.title);
  if (!album.id.isEmpty()) {
    Handles::Item item;
    item.kind = Handles::Item::Kind::Album;
    item.album = album;
    const QString id = m_handles.add(item);
    if (!id.isEmpty()) object.insert(QStringLiteral("id"), id);
  }

  QJsonArray artists;
  for (const Artist &artist : album.artists) {
    if (artist.name.trimmed().isEmpty()) continue;
    QJsonObject entry;
    entry.insert(QStringLiteral("name"), artist.name);
    if (!artist.id.isEmpty()) {
      Handles::Item item;
      item.kind = Handles::Item::Kind::Artist;
      item.artist = artist;
      const QString id = m_handles.add(item);
      if (!id.isEmpty()) entry.insert(QStringLiteral("id"), id);
    }
    artists.append(entry);
  }
  if (!artists.isEmpty()) object.insert(QStringLiteral("artists"), artists);
  if (album.year > 0) object.insert(QStringLiteral("year"), album.year);
  addCoverTo(object, album.coverUri);
  return object;
}

QJsonObject WebRemoteController::playerJson() {
  QJsonObject object;

  Track track;
  if (m_backend.currentTrack) {
    track = m_backend.currentTrack();
  } else if (m_queue != nullptr) {
    track = m_queue->currentTrack();
  }
  if (!track.id.isEmpty()) object.insert(QStringLiteral("track"), trackJson(track));

  const bool playing = m_backend.playing ? m_backend.playing() : false;
  const bool loading = m_backend.loading ? m_backend.loading() : false;
  qint64 position = m_backend.positionMs ? m_backend.positionMs() : 0;
  qint64 duration = m_backend.durationMs ? m_backend.durationMs()
                                         : qint64(qMax(0, track.durationMs));
  const bool shuffle =
      m_backend.shuffle ? m_backend.shuffle()
                        : (m_queue != nullptr && m_queue->shuffleEnabled());
  const int repeat = m_backend.repeatMode
                         ? m_backend.repeatMode()
                         : (m_queue != nullptr ? int(m_queue->repeatMode()) : 0);
  int volume = m_backend.volume ? m_backend.volume() : 100;

  object.insert(QStringLiteral("playing"), playing);
  object.insert(QStringLiteral("loading"), loading);
  object.insert(QStringLiteral("positionMs"), qMax<qint64>(0, position));
  object.insert(QStringLiteral("durationMs"), qMax<qint64>(0, duration));
  object.insert(QStringLiteral("shuffle"), shuffle);
  object.insert(QStringLiteral("repeat"), repeatName(repeat));
  object.insert(QStringLiteral("volume"), qBound(0, volume, 100));
  object.insert(QStringLiteral("radio"), !queueEditable());
  return object;
}

QJsonObject WebRemoteController::queueSummaryJson() const {
  return QJsonObject{
      {QStringLiteral("revision"), qint64(m_queueRevision)},
      {QStringLiteral("total"), m_queue != nullptr ? m_queue->count() : 0},
      {QStringLiteral("current"), currentQueueIndex()},
      {QStringLiteral("editable"), queueEditable()},
  };
}

QJsonObject WebRemoteController::queuePageJson(int offset, int limit) {
  const int total = m_queue != nullptr ? m_queue->count() : 0;
  offset = qBound(0, offset, total);
  limit = qBound(0, limit, 200);
  const int end = qMin(total, offset + limit);
  const bool editable = queueEditable();
  const int current = currentQueueIndex();

  QJsonArray entries;
  for (int i = offset; i < end; ++i) {
    const Track track = m_queue->trackAt(i);
    QJsonObject row;
    row.insert(QStringLiteral("track"), trackJson(track));
    if (i == current) row.insert(QStringLiteral("fixed"), true);
    if (editable) row.insert(QStringLiteral("uid"), m_queueUids.value(i));
    entries.append(row);
  }

  return QJsonObject{
      {QStringLiteral("revision"), qint64(m_queueRevision)},
      {QStringLiteral("total"), total},
      {QStringLiteral("current"), current},
      {QStringLiteral("offset"), offset},
      {QStringLiteral("editable"), editable},
      {QStringLiteral("entries"), entries},
  };
}

void WebRemoteController::json(Exchange *exchange, const QJsonObject &object,
                               int status, const Headers &headers) {
  exchange->respond({status, "application/json", compact(object), headers});
}

void WebRemoteController::respondError(Exchange *exchange, int status,
                                       const QString &code, const QJsonObject &extra) {
  QJsonObject object = extra;
  object.insert(QStringLiteral("error"), code);
  json(exchange, object, status);
}

void WebRemoteController::deliverSearchResults(const SearchResults &results) {
  if (!m_searchExchange) return;
  const QPointer<Exchange> exchange = m_searchExchange;
  m_searchExchange = nullptr;
  if (!exchange || !exchange->isOpen()) return;

  QJsonArray artists;
  for (qsizetype i = 0; i < qMin<qsizetype>(results.artists.size(), kSearchResultArtists); ++i) {
    artists.append(artistJson(results.artists.at(i)));
  }
  QJsonArray albums;
  for (qsizetype i = 0; i < qMin<qsizetype>(results.albums.size(), kSearchResultAlbums); ++i) {
    albums.append(albumJson(results.albums.at(i)));
  }
  QJsonArray tracks;
  for (qsizetype i = 0; i < qMin<qsizetype>(results.tracks.size(), kSearchResultTracks); ++i) {
    tracks.append(trackJson(results.tracks.at(i)));
  }

  json(exchange, QJsonObject{
                     {QStringLiteral("artists"), artists},
                     {QStringLiteral("albums"), albums},
                     {QStringLiteral("tracks"), tracks},
                     {QStringLiteral("failed"), QJsonArray()},
                 });
}

void WebRemoteController::deliverSearchError(const QString &) {
  if (!m_searchExchange) return;
  const QPointer<Exchange> exchange = m_searchExchange;
  m_searchExchange = nullptr;
  if (exchange && exchange->isOpen()) respondError(exchange, 502, QStringLiteral("source"));
}

void WebRemoteController::cancelPendingSearch() {
  if (!m_searchExchange) return;
  const QPointer<Exchange> exchange = m_searchExchange;
  m_searchExchange = nullptr;
  if (exchange && exchange->isOpen()) respondError(exchange, 409, QStringLiteral("conflict"));
}

QStringList WebRemoteController::allowedHostHeaders(const Request &request) const {
  if (!m_running || m_port == 0) return {};
  QSet<QString> hosts;
  const QString port = QString::number(m_port);
  const auto add = [&](const QString &host) {
    const QString trimmed = host.trimmed().toLower();
    if (!trimmed.isEmpty()) hosts.insert(trimmed + QLatin1Char(':') + port);
  };

  add(QStringLiteral("127.0.0.1"));
  add(QStringLiteral("localhost"));
  for (const QString &address : m_addresses) add(address);
  if (request.local.protocol() == QAbstractSocket::IPv4Protocol &&
      request.local != QHostAddress::AnyIPv4 &&
      request.local != QHostAddress::Any) {
    add(request.local.toString());
  }
  return hosts.values();
}

bool WebRemoteController::validateHostAndOrigin(Exchange *exchange) {
  const Request &request = exchange->request();
  const QString host = QString::fromLatin1(request.headers.value("host")).trimmed().toLower();
  const QStringList allowed = allowedHostHeaders(request);
  if (host.isEmpty() || !allowed.contains(host)) {
    respondError(exchange, 403, QStringLiteral("host"));
    return false;
  }

  const QByteArray fetchSite = request.headers.value("sec-fetch-site").trimmed().toLower();
  if (fetchSite == "cross-site") {
    respondError(exchange, 403, QStringLiteral("origin"));
    return false;
  }

  const QByteArray originHeader = request.headers.value("origin").trimmed();
  if (!originHeader.isEmpty()) {
    const QString origin = QString::fromLatin1(originHeader).toLower();
    bool allowedOrigin = false;
    for (const QString &candidate : allowed) {
      if (origin == QStringLiteral("http://") + candidate) {
        allowedOrigin = true;
        break;
      }
    }
    if (!allowedOrigin) {
      respondError(exchange, 403, QStringLiteral("origin"));
      return false;
    }
  }
  return true;
}

void WebRemoteController::handleRequest(Exchange *exchange) {
  const Request &request = exchange->request();
  if (!validateHostAndOrigin(exchange)) return;

  if (!request.path.startsWith(QStringLiteral("/api/"))) {
    servePage(exchange, request);
    return;
  }

  if (!WebRemote::authorizes(request.headers.value("authorization"), m_key)) {
    respondError(exchange, 401, QStringLiteral("key"));
    return;
  }

  const QString &path = request.path;
  if (path == QStringLiteral("/api/events")) {
    if (request.method != "GET") {
      respondError(exchange, 405, QStringLiteral("method"));
      return;
    }
    openEvents(exchange);
    return;
  }

  if (path == QStringLiteral("/api/queue")) {
    if (request.method != "GET") {
      respondError(exchange, 405, QStringLiteral("method"));
      return;
    }
    handleQueue(exchange, request);
    return;
  }

  if (path == QStringLiteral("/api/search")) {
    if (request.method != "GET") {
      respondError(exchange, 405, QStringLiteral("method"));
      return;
    }
    handleSearch(exchange, request);
    return;
  }

  if (path.startsWith(QStringLiteral("/api/cover/"))) {
    if (request.method != "GET") {
      respondError(exchange, 405, QStringLiteral("method"));
      return;
    }
    handleCover(exchange, request, path.mid(QStringLiteral("/api/cover/").size()));
    return;
  }

  static const QSet<QString> actionPaths{
      QStringLiteral("/api/player/play"),
      QStringLiteral("/api/player/pause"),
      QStringLiteral("/api/player/next"),
      QStringLiteral("/api/player/previous"),
      QStringLiteral("/api/player/seek"),
      QStringLiteral("/api/player/volume"),
      QStringLiteral("/api/player/shuffle"),
      QStringLiteral("/api/player/repeat"),
      QStringLiteral("/api/queue/play"),
      QStringLiteral("/api/queue/remove"),
      QStringLiteral("/api/queue/move"),
      QStringLiteral("/api/queue/add"),
  };
  if (actionPaths.contains(path)) {
    if (request.method != "POST") {
      respondError(exchange, 405, QStringLiteral("method"));
      return;
    }
    handleAction(exchange, request, path);
    return;
  }

  respondError(exchange, 404, QStringLiteral("not_found"));
}

void WebRemoteController::servePage(Exchange *exchange, const Request &request) {
  if (request.method != "GET") {
    respondError(exchange, 405, QStringLiteral("method"));
    return;
  }

  const QByteArray type = pageType(request.path);
  const QString resourcePath =
      (request.path == QStringLiteral("/") || request.path == QStringLiteral("/index.html"))
          ? QStringLiteral("/index.html")
          : request.path;
  QFile file(QStringLiteral(":/web-remote") + resourcePath);
  if (type.isEmpty() || !file.open(QIODevice::ReadOnly)) {
    respondError(exchange, 404, QStringLiteral("not_found"));
    return;
  }

  const Headers headers{
      {"Content-Security-Policy", policy()},
      {"X-Frame-Options", "DENY"},
      {"Cache-Control", "no-cache"},
  };
  exchange->respond({200, type, file.readAll(), headers});
}

void WebRemoteController::openEvents(Exchange *exchange) {
  const QPointer<Exchange> stream(exchange);
  exchange->startEvents({{"X-Frame-Options", "DENY"}});
  if (!stream || !stream->isStreaming()) return;

  if (m_streams.isEmpty()) m_lastPlayerEvent.start();
  m_streams.append(stream);
  connect(exchange, &Exchange::closed, this,
          [this, stream]() { m_streams.removeAll(stream); });

  const QPointer<WebRemoteController> self(this);
  stream->sendEvent("player", compact(playerJson()));
  if (!self || !stream || !stream->isStreaming()) return;
  stream->sendEvent("queue", compact(queueSummaryJson()));
}

void WebRemoteController::handleQueue(Exchange *exchange, const Request &request) {
  const auto offset = pageArgument(request.query, QStringLiteral("offset"), 0);
  const auto limit = pageArgument(request.query, QStringLiteral("limit"), 100);
  if (!offset || !limit) {
    respondError(exchange, 400, QStringLiteral("request"));
    return;
  }
  json(exchange, queuePageJson(int(*offset), int(qMin<qsizetype>(200, *limit))));
}

void WebRemoteController::handleSearch(Exchange *exchange, const Request &request) {
  if (!m_searchLimiter.allow()) {
    json(exchange, QJsonObject{{QStringLiteral("error"), QStringLiteral("rate")}}, 429,
         {{"Retry-After", "10"}});
    return;
  }

  const QString query =
      request.query.queryItemValue(QStringLiteral("q"), QUrl::FullyDecoded).trimmed();
  if (query.size() > 200) {
    respondError(exchange, 400, QStringLiteral("request"));
    return;
  }
  if (query.isEmpty()) {
    json(exchange, QJsonObject{
                       {QStringLiteral("artists"), QJsonArray()},
                       {QStringLiteral("albums"), QJsonArray()},
                       {QStringLiteral("tracks"), QJsonArray()},
                       {QStringLiteral("failed"), QJsonArray()},
                   });
    return;
  }
  if (!m_backend.search) {
    respondError(exchange, 503, QStringLiteral("source"));
    return;
  }

  cancelPendingSearch();
  m_searchExchange = exchange;
  m_backend.search(query);
}

void WebRemoteController::handleCover(Exchange *exchange, const Request &request,
                                      const QString &handle) {
  Q_UNUSED(request);
  if (!m_coverLimiter.allow()) {
    json(exchange, QJsonObject{{QStringLiteral("error"), QStringLiteral("rate")}}, 429,
         {{"Retry-After", "10"}});
    return;
  }
  if (handle.isEmpty()) {
    respondError(exchange, 404, QStringLiteral("not_found"));
    return;
  }

  const auto item = m_handles.find(handle, Handles::Item::Kind::Cover);
  if (!item) {
    respondError(exchange, 410, QStringLiteral("gone"));
    return;
  }

  const QUrl url = normaliseCoverUrl(item->coverUri);
  const QString key = url.toString();
  const auto cached = m_coverCache.constFind(key);
  if (url.isValid() && cached != m_coverCache.cend()) {
    respondCover(exchange, cached.value());
    return;
  }
  if (!url.isValid()) {
    respondError(exchange, 404, QStringLiteral("not_found"));
    return;
  }
  fetchCover(exchange, url);
}

void WebRemoteController::fetchCover(Exchange *exchange, const QUrl &url) {
  const QPointer<Exchange> target(exchange);
  const QString key = url.toString();
  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::UserAgentHeader, QStringLiteral("YaMusic/1.0 (Qt)"));
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);
  QNetworkReply *reply = m_network->get(request);
  auto *timer = new QTimer(reply);
  timer->setSingleShot(true);
  connect(timer, &QTimer::timeout, reply, [reply]() { reply->abort(); });
  timer->start(kCoverTimeoutMs);
  connect(reply, &QNetworkReply::downloadProgress, reply,
          [reply](qint64 received, qint64 total) {
            if (received > kMaxCoverBytes || total > kMaxCoverBytes) reply->abort();
          });
  connect(reply, &QNetworkReply::finished, this, [this, target, reply, key]() {
    reply->deleteLater();
    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    const QByteArray bytes = reply->readAll();
    if (reply->error() != QNetworkReply::NoError || status != 200 ||
        bytes.isEmpty() || bytes.size() > kMaxCoverBytes) {
      if (target && target->isOpen()) respondError(target, 404, QStringLiteral("not_found"));
      return;
    }
    const QByteArray type = imageType(bytes);
    if (type.isEmpty()) {
      if (target && target->isOpen()) respondError(target, 404, QStringLiteral("not_found"));
      return;
    }
    storeCover(key, CoverData{bytes, type});
    if (target && target->isOpen()) respondCover(target, CoverData{bytes, type});
  });
}

void WebRemoteController::storeCover(const QString &url, const CoverData &data) {
  if (m_coverCache.contains(url)) {
    m_coverCache.insert(url, data);
    return;
  }
  if (m_coverCacheOrder.size() >= kMaxCoverCacheEntries) {
    const QString oldest = m_coverCacheOrder.takeFirst();
    m_coverCache.remove(oldest);
  }
  m_coverCache.insert(url, data);
  m_coverCacheOrder.append(url);
}

void WebRemoteController::respondCover(Exchange *exchange, const CoverData &data) {
  exchange->respond({200, data.type, data.bytes, {{"Cache-Control", "no-store"}}});
}

void WebRemoteController::handleAction(Exchange *exchange, const Request &request,
                                       const QString &path) {
  if (!m_actionLimiter.allow()) {
    json(exchange, QJsonObject{{QStringLiteral("error"), QStringLiteral("rate")}}, 429,
         {{"Retry-After", "10"}});
    return;
  }

  const QByteArray trimmed = request.body.trimmed();
  const bool simpleAction =
      path == QStringLiteral("/api/player/play") ||
      path == QStringLiteral("/api/player/pause") ||
      path == QStringLiteral("/api/player/next") ||
      path == QStringLiteral("/api/player/previous");

  std::optional<QJsonObject> parsed;
  if (trimmed.isEmpty()) {
    parsed = QJsonObject();
  } else {
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(trimmed, &parseError);
    if (parseError.error == QJsonParseError::NoError && document.isObject()) {
      parsed = document.object();
    }
  }

  if (simpleAction) {
    if (!parsed || !parsed->isEmpty()) {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    if (path == QStringLiteral("/api/player/play")) {
      if (!m_backend.play) {
        respondError(exchange, 503, QStringLiteral("source"));
        return;
      }
      m_backend.play();
    } else if (path == QStringLiteral("/api/player/pause")) {
      if (!m_backend.pause) {
        respondError(exchange, 503, QStringLiteral("source"));
        return;
      }
      m_backend.pause();
    } else if (path == QStringLiteral("/api/player/next")) {
      if (!m_backend.next) {
        respondError(exchange, 503, QStringLiteral("source"));
        return;
      }
      m_backend.next();
    } else {
      if (!m_backend.previous) {
        respondError(exchange, 503, QStringLiteral("source"));
        return;
      }
      m_backend.previous();
    }
    exchange->respond({204, {}, {}});
    return;
  }

  if (!parsed) {
    respondError(exchange, 400, QStringLiteral("request"));
    return;
  }
  const QJsonObject &body = *parsed;

  if (path == QStringLiteral("/api/player/seek")) {
    if (body.size() != 1) {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    const auto position = jsonInteger(body, QStringLiteral("positionMs"), 0, kMaxInteger);
    if (!position) {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    if (!m_backend.seek) {
      respondError(exchange, 503, QStringLiteral("source"));
      return;
    }
    m_backend.seek(*position);
    exchange->respond({204, {}, {}});
    return;
  }

  if (path == QStringLiteral("/api/player/volume")) {
    if (body.size() != 1) {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    const auto volume = jsonInteger(body, QStringLiteral("volume"), 0, 100);
    if (!volume) {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    if (!m_backend.setVolume) {
      respondError(exchange, 503, QStringLiteral("source"));
      return;
    }
    m_backend.setVolume(int(*volume));
    exchange->respond({204, {}, {}});
    return;
  }

  if (path == QStringLiteral("/api/player/shuffle")) {
    if (body.size() != 1 || !body.value(QStringLiteral("on")).isBool()) {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    if (!m_backend.setShuffle) {
      respondError(exchange, 503, QStringLiteral("source"));
      return;
    }
    m_backend.setShuffle(body.value(QStringLiteral("on")).toBool());
    exchange->respond({204, {}, {}});
    return;
  }

  if (path == QStringLiteral("/api/player/repeat")) {
    if (body.size() != 1) {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    const QString mode = body.value(QStringLiteral("mode")).toString();
    int value = 0;
    if (mode == QStringLiteral("off")) {
      value = QueueService::RepeatOff;
    } else if (mode == QStringLiteral("all")) {
      value = QueueService::RepeatAll;
    } else if (mode == QStringLiteral("one")) {
      value = QueueService::RepeatOne;
    } else {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    if (!m_backend.setRepeat) {
      respondError(exchange, 503, QStringLiteral("source"));
      return;
    }
    m_backend.setRepeat(value);
    exchange->respond({204, {}, {}});
    return;
  }

  if (m_queue == nullptr) {
    respondError(exchange, 503, QStringLiteral("source"));
    return;
  }

  if (path == QStringLiteral("/api/queue/play")) {
    if (body.size() != 1) {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    if (body.contains(QStringLiteral("uid"))) {
      if (!queueEditable()) {
        respondError(exchange, 409, QStringLiteral("conflict"),
                     QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
        return;
      }
      const auto uid = jsonInteger(body, QStringLiteral("uid"), 1, kMaxInteger);
      if (!uid) {
        respondError(exchange, 400, QStringLiteral("request"));
        return;
      }
      const int index = indexOfUid(*uid);
      if (index < 0) {
        respondError(exchange, 409, QStringLiteral("conflict"),
                     QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
        return;
      }
      const bool ok = m_backend.playIndex ? m_backend.playIndex(index)
                                           : m_queue->setCurrentIndex(index);
      if (!ok) {
        respondError(exchange, 409, QStringLiteral("conflict"),
                     QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
        return;
      }
      exchange->respond({204, {}, {}});
      return;
    }
    if (body.contains(QStringLiteral("index"))) {
      const auto index = jsonInteger(body, QStringLiteral("index"), 0, kMaxInteger);
      if (!index) {
        respondError(exchange, 400, QStringLiteral("request"));
        return;
      }
      if (*index >= m_queue->count()) {
        respondError(exchange, 409, QStringLiteral("conflict"),
                     QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
        return;
      }
      const int position = int(*index);
      const bool ok = m_backend.playIndex ? m_backend.playIndex(position)
                                           : m_queue->setCurrentIndex(position);
      if (!ok) {
        respondError(exchange, 409, QStringLiteral("conflict"),
                     QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
        return;
      }
      exchange->respond({204, {}, {}});
      return;
    }
    respondError(exchange, 400, QStringLiteral("request"));
    return;
  }

  if (path == QStringLiteral("/api/queue/remove")) {
    if (!queueEditable()) {
      respondError(exchange, 409, QStringLiteral("conflict"),
                   QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
      return;
    }
    const auto revision = jsonInteger(body, QStringLiteral("revision"), 0, kMaxInteger);
    const auto uid = jsonInteger(body, QStringLiteral("uid"), 1, kMaxInteger);
    if (!revision || !uid) {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    if (quint64(*revision) != m_queueRevision) {
      respondError(exchange, 409, QStringLiteral("conflict"),
                   QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
      return;
    }
    const int index = indexOfUid(*uid);
    if (index < 0 || index == m_queue->currentIndex()) {
      respondError(exchange, 409, QStringLiteral("conflict"),
                   QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
      return;
    }
    m_queueUids.removeAt(index);
    m_queueTrackIds.removeAt(index);
    m_adjustingQueue = true;
    m_queue->removeTrack(index);
    m_adjustingQueue = false;
    updateQueueTrackIds();
    if (m_queueUids.size() != m_queue->count()) reconcileQueueUids();
    exchange->respond({204, {}, {}});
    return;
  }

  if (path == QStringLiteral("/api/queue/move")) {
    if (!queueEditable()) {
      respondError(exchange, 409, QStringLiteral("conflict"),
                   QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
      return;
    }
    const auto revision = jsonInteger(body, QStringLiteral("revision"), 0, kMaxInteger);
    const auto uid = jsonInteger(body, QStringLiteral("uid"), 1, kMaxInteger);
    const auto before = jsonInteger(body, QStringLiteral("before"), 0, kMaxInteger);
    if (!revision || !uid || !before) {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    if (quint64(*revision) != m_queueRevision) {
      respondError(exchange, 409, QStringLiteral("conflict"),
                   QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
      return;
    }
    const int from = indexOfUid(*uid);
    if (from < 0 || from == m_queue->currentIndex()) {
      respondError(exchange, 409, QStringLiteral("conflict"),
                   QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
      return;
    }
    int to = from;
    if (*before == 0) {
      to = m_queue->count() - 1;
    } else {
      const int beforeIndex = indexOfUid(*before);
      if (beforeIndex < 0) {
        respondError(exchange, 409, QStringLiteral("conflict"),
                     QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
        return;
      }
      to = beforeIndex > from ? beforeIndex - 1 : beforeIndex;
    }
    if (to == from) {
      exchange->respond({204, {}, {}});
      return;
    }
    const qint64 movedUid = m_queueUids.takeAt(from);
    const QString movedId = m_queueTrackIds.takeAt(from);
    m_queueUids.insert(to, movedUid);
    m_queueTrackIds.insert(to, movedId);
    m_adjustingQueue = true;
    m_queue->moveTrack(from, to);
    m_adjustingQueue = false;
    updateQueueTrackIds();
    if (m_queueUids.size() != m_queue->count()) reconcileQueueUids();
    exchange->respond({204, {}, {}});
    return;
  }

  if (path == QStringLiteral("/api/queue/add")) {
    if (body.size() != 2 || !body.value(QStringLiteral("track")).isString() ||
        !body.value(QStringLiteral("where")).isString()) {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    const QString handle = body.value(QStringLiteral("track")).toString();
    const QString where = body.value(QStringLiteral("where")).toString();
    if (where != QStringLiteral("now") && where != QStringLiteral("next") &&
        where != QStringLiteral("end")) {
      respondError(exchange, 400, QStringLiteral("request"));
      return;
    }
    const auto item = m_handles.find(handle, Handles::Item::Kind::Track);
    if (!item) {
      respondError(exchange, 410, QStringLiteral("gone"));
      return;
    }
    const Track track = item->track;

    const int count = m_queue->count();
    const int current = m_queue->currentIndex();
    int insertIndex = where == QStringLiteral("end")
                          ? count
                          : (current >= 0 ? current + 1 : count);
    insertIndex = qBound(0, insertIndex, count);

    const qint64 uid = m_nextUid++;
    m_queueUids.insert(insertIndex, uid);
    m_queueTrackIds.insert(insertIndex, track.id);
    m_adjustingQueue = true;
    m_queue->insertTrack(insertIndex, track);
    m_adjustingQueue = false;
    updateQueueTrackIds();
    if (m_queueUids.size() != m_queue->count()) reconcileQueueUids();

    if (where == QStringLiteral("now")) {
      const bool ok = m_backend.playIndex ? m_backend.playIndex(insertIndex)
                                           : m_queue->setCurrentIndex(insertIndex);
      if (!ok) {
        respondError(exchange, 409, QStringLiteral("conflict"),
                     QJsonObject{{QStringLiteral("revision"), qint64(m_queueRevision)}});
        return;
      }
    }
    exchange->respond({204, {}, {}});
    return;
  }

  respondError(exchange, 404, QStringLiteral("not_found"));
}
