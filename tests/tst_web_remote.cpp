#include "../src/Queue/QueueService.h"
#include "../src/WebRemote/Addresses.h"
#include "../src/WebRemote/Handles.h"
#include "../src/WebRemote/HttpServer.h"
#include "../src/WebRemote/Key.h"
#include "../src/WebRemote/QrCode.h"
#include "../src/WebRemote/RateLimit.h"
#include "../src/WebRemote/WebRemoteController.h"
#include "../src/Yandex/Catalog/SearchResult.h"

#include <QGuiApplication>
#include <QElapsedTimer>
#include <QHostAddress>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSettings>
#include <QSignalSpy>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

#include <cstdio>
#include <vector>

using WebRemote::Handles;

namespace {

void tracePoint(const char *text) {
  if (FILE *file = std::fopen("web_remote_trace.log", "a")) {
    std::fprintf(file, "%s\n", text);
    std::fflush(file);
    std::fclose(file);
  }
}

} // namespace

namespace {

Track makeTrack(const QString &id, const QString &title) {
  Track track;
  track.id = id;
  track.title = title;
  track.durationMs = 180000;
  track.coverUri = QStringLiteral("avatars.yandex.net/get-music-content/%%/cover-") + id;
  Artist artist;
  artist.id = QStringLiteral("artist-") + id;
  artist.name = QStringLiteral("Artist ") + title;
  track.artists.append(artist);
  Album album;
  album.id = QStringLiteral("album-") + id;
  album.title = QStringLiteral("Album ") + title;
  album.coverUri = track.coverUri;
  track.albums.append(album);
  return track;
}

QList<Track> makeTracks(const QStringList &ids) {
  QList<Track> tracks;
  for (const QString &id : ids) {
    tracks.append(makeTrack(id, QStringLiteral("Title ") + id));
  }
  return tracks;
}

struct HttpResponse {
  int status = 0;
  QHash<QByteArray, QByteArray> headers;
  QByteArray body;
  QByteArray raw;

  QByteArray header(const QByteArray &name) const {
    return headers.value(name.toLower());
  }

  QJsonObject json() const {
    return QJsonDocument::fromJson(body).object();
  }
};

HttpResponse parseResponse(const QByteArray &raw) {
  HttpResponse response;
  response.raw = raw;
  const qsizetype separator = raw.indexOf("\r\n\r\n");
  if (separator < 0) return response;
  const QByteArray head = raw.left(separator);
  response.body = raw.mid(separator + 4);
  const QList<QByteArray> lines = head.split('\n');
  if (lines.isEmpty()) return response;
  const QList<QByteArray> statusLine = lines.first().trimmed().split(' ');
  response.status = statusLine.value(1).toInt();
  for (qsizetype i = 1; i < lines.size(); ++i) {
    const QByteArray line = lines.at(i).trimmed();
    const qsizetype colon = line.indexOf(':');
    if (colon <= 0) continue;
    response.headers.insert(line.left(colon).trimmed().toLower(),
                            line.mid(colon + 1).trimmed());
  }
  return response;
}

HttpResponse sendRaw(quint16 port, const QByteArray &raw, int timeoutMs = 3000) {
  QTcpSocket socket;
  socket.connectToHost(QHostAddress::LocalHost, port);
  QElapsedTimer timer;
  timer.start();
  bool sent = false;
  QByteArray data;
  while (timer.elapsed() < timeoutMs) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    if (!sent && socket.state() == QAbstractSocket::ConnectedState) {
      socket.write(raw);
      socket.flush();
      sent = true;
    }
    data += socket.readAll();
    if (sent && socket.state() == QAbstractSocket::UnconnectedState) break;
    if (sent && data.contains("\r\n\r\n")) {
      const qsizetype separator = data.indexOf("\r\n\r\n");
      const QByteArray head = data.left(separator);
      qsizetype contentLength = -1;
      for (const QByteArray &line : head.split('\n')) {
        const QByteArray trimmed = line.trimmed();
        if (trimmed.toLower().startsWith("content-length:")) {
          contentLength = trimmed.mid(trimmed.indexOf(':') + 1).trimmed().toLongLong();
        }
      }
      if (contentLength >= 0 && data.size() >= separator + 4 + contentLength) break;
    }
    QTest::qWait(5);
  }
  data += socket.readAll();
  socket.abort();
  return parseResponse(data);
}

QByteArray makeRequest(const QByteArray &method, const QByteArray &path,
                       const QString &host, const QByteArray &key = {},
                       const QByteArray &body = {},
                       const QByteArray &extraHeaders = {}) {
  QByteArray request = method + ' ' + path + " HTTP/1.1\r\n";
  request += "Host: " + host.toLatin1() + "\r\n";
  if (!key.isEmpty()) request += "Authorization: Bearer " + key + "\r\n";
  if (!body.isEmpty()) {
    request += "Content-Type: application/json\r\n";
    request += "Content-Length: " + QByteArray::number(body.size()) + "\r\n";
  }
  if (!extraHeaders.isEmpty()) {
    request += extraHeaders;
    if (!extraHeaders.endsWith("\r\n")) request += "\r\n";
  }
  request += "\r\n";
  request += body;
  return request;
}

QString keyFromLink(const QString &link) {
  const qsizetype hash = link.indexOf('#');
  return hash < 0 ? QString() : link.mid(hash + 1);
}

QString hostForPort(quint16 port) {
  return QStringLiteral("127.0.0.1:") + QString::number(port);
}

} // namespace

class WebRemoteTest : public QObject {
  Q_OBJECT

private slots:
  void initTestCase();
  void init();
  void cleanup();

  void keyAndHandles();
  void addresses();
  void qrCode();
  void rateLimit();
  void settingsAndKeyRotation();
  void staticPageAndSecurityHeaders();
  void apiAuthQueueAndTrackHandles();
  void queueActionsAndRevision();
  void nonEditableStationQueue();
  void playerActions();
  void searchAndSearchRateLimit();
  void eventsAndNewCode();
  void httpLimits();

private:
  QTemporaryDir m_dir;
};

void WebRemoteTest::initTestCase() {
  QVERIFY(m_dir.isValid());
  QCoreApplication::setOrganizationName(QStringLiteral("YaMusicTests"));
  QCoreApplication::setApplicationName(QStringLiteral("WebRemoteTest"));
  QSettings::setDefaultFormat(QSettings::IniFormat);
  QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, m_dir.path());
}

void WebRemoteTest::init() {
  QSettings settings;
  settings.clear();
  settings.sync();
}

void WebRemoteTest::cleanup() {
  QSettings settings;
  settings.clear();
  settings.sync();
}

void WebRemoteTest::keyAndHandles() {
  tracePoint("keyAndHandles");
  const QString first = WebRemote::newKey();
  const QString second = WebRemote::newKey();
  QVERIFY(!first.isEmpty());
  QVERIFY(!second.isEmpty());
  QVERIFY(first != second);
  QVERIFY(WebRemote::authorizes("Bearer " + first.toLatin1(), first));
  QVERIFY(WebRemote::authorizes("bearer " + first.toLatin1(), first));
  QVERIFY(!WebRemote::authorizes("Bearer " + second.toLatin1(), first));
  QVERIFY(!WebRemote::authorizes(first.toLatin1(), first));
  QVERIFY(!WebRemote::authorizes("Bearer ", first));
  QVERIFY(!WebRemote::authorizes("Bearer " + first.toLatin1(), QString()));

  WebRemote::Handles handles(4);
  Handles::Item trackItem;
  trackItem.kind = Handles::Item::Kind::Track;
  trackItem.track = makeTrack(QStringLiteral("t1"), QStringLiteral("One"));
  const QString trackHandle = handles.add(trackItem);
  QVERIFY(!trackHandle.isEmpty());
  QCOMPARE(handles.add(trackItem), trackHandle);

  const auto found = handles.find(trackHandle, Handles::Item::Kind::Track);
  QVERIFY(found.has_value());
  QCOMPARE(found->track.id, QStringLiteral("t1"));
  QVERIFY(!handles.find(trackHandle, Handles::Item::Kind::Artist).has_value());
  QVERIFY(!handles.find(QStringLiteral("unknown"), Handles::Item::Kind::Track).has_value());

  Handles::Item artistItem;
  artistItem.kind = Handles::Item::Kind::Artist;
  artistItem.artist.id = QStringLiteral("t1");
  artistItem.artist.name = QStringLiteral("Same id");
  const QString artistHandle = handles.add(artistItem);
  QVERIFY(!artistHandle.isEmpty());
  QVERIFY(artistHandle != trackHandle);

  Handles::Item coverItem;
  coverItem.kind = Handles::Item::Kind::Cover;
  coverItem.coverUri = QStringLiteral("avatars.yandex.net/cover");
  const QString coverHandle = handles.add(coverItem);
  QVERIFY(!coverHandle.isEmpty());
  QVERIFY(handles.add(coverItem) == coverHandle);

  handles.clear();
  QVERIFY(!handles.find(trackHandle, Handles::Item::Kind::Track).has_value());
}

void WebRemoteTest::addresses() {
  tracePoint("addresses");
  QVERIFY(WebRemote::isLocalPeer(QHostAddress::LocalHost, {}));
  QVERIFY(WebRemote::isLocalPeer(QHostAddress(QStringLiteral("192.168.1.5")), {}));
  QVERIFY(WebRemote::isLocalPeer(QHostAddress(QStringLiteral("10.0.0.7")), {}));
  QVERIFY(WebRemote::isLocalPeer(QHostAddress(QStringLiteral("172.16.1.2")), {}));
  QVERIFY(WebRemote::isLocalPeer(QHostAddress(QStringLiteral("::ffff:192.168.1.5")), {}));
  QVERIFY(!WebRemote::isLocalPeer(QHostAddress(QStringLiteral("8.8.8.8")), {}));
  QVERIFY(!WebRemote::isLocalPeer(QHostAddress::AnyIPv4, {}));
  QVERIFY(!WebRemote::isLocalPeer(QHostAddress(QStringLiteral("224.0.0.1")), {}));

  using Interface = WebRemote::Interface;
  QList<Interface> list;
  Interface wifi;
  wifi.name = "en0";
  wifi.kind = Interface::Kind::Wifi;
  wifi.addresses.append({QHostAddress(QStringLiteral("192.168.1.5")), 24});
  list.append(wifi);

  Interface ethernet;
  ethernet.name = "en1";
  ethernet.kind = Interface::Kind::Ethernet;
  ethernet.addresses.append({QHostAddress(QStringLiteral("10.0.0.8")), 24});
  list.append(ethernet);

  Interface other;
  other.name = "eth9";
  other.kind = Interface::Kind::Other;
  other.addresses.append({QHostAddress(QStringLiteral("172.16.5.5")), 16});
  list.append(other);

  Interface virtualInterface;
  virtualInterface.name = "utun3";
  virtualInterface.kind = Interface::Kind::Virtual;
  virtualInterface.addresses.append({QHostAddress(QStringLiteral("192.168.50.2")), 24});
  list.append(virtualInterface);

  Interface loopback;
  loopback.name = "lo0";
  loopback.loopback = true;
  loopback.addresses.append({QHostAddress(QStringLiteral("127.0.0.1")), 8});
  list.append(loopback);

  Interface down;
  down.name = "en5";
  down.kind = Interface::Kind::Wifi;
  down.up = false;
  down.addresses.append({QHostAddress(QStringLiteral("192.168.77.7")), 24});
  list.append(down);

  const QStringList ranked = WebRemote::rank(list);
  QCOMPARE(ranked.size(), 4);
  QVERIFY(ranked.indexOf(QStringLiteral("192.168.1.5")) < ranked.indexOf(QStringLiteral("192.168.50.2")));
  QVERIFY(ranked.indexOf(QStringLiteral("10.0.0.8")) < ranked.indexOf(QStringLiteral("172.16.5.5")));
  QVERIFY(ranked.indexOf(QStringLiteral("172.16.5.5")) < ranked.indexOf(QStringLiteral("192.168.50.2")));
  QVERIFY(!ranked.contains(QStringLiteral("127.0.0.1")));
  QVERIFY(!ranked.contains(QStringLiteral("192.168.77.7")));

  QCOMPARE(WebRemote::withWorkedFirst(ranked, QStringLiteral("10.0.0.8")).first(),
           QStringLiteral("10.0.0.8"));
  QCOMPARE(WebRemote::withWorkedFirst(ranked, QStringLiteral("10.99.99.99")), ranked);
}

void WebRemoteTest::qrCode() {
  tracePoint("qrCode");
  const QImage image =
      WebRemote::qrPicture(QStringLiteral("http://192.168.1.5:8787/#kfc4plzkicb2s3b"), 240);
  QVERIFY(!image.isNull());
  QCOMPARE(image.size(), QSize(240, 240));
  QCOMPARE(qAlpha(image.pixel(0, 0)), 0);
  int darkPixels = 0;
  for (int y = 0; y < image.height(); ++y) {
    for (int x = 0; x < image.width(); ++x) {
      if (qAlpha(image.pixel(x, y)) > 0 && qRed(image.pixel(x, y)) < 64) ++darkPixels;
    }
  }
  QVERIFY(darkPixels > 1000);

  const QImage tiny = WebRemote::qrPicture(QStringLiteral("a"), 1);
  QVERIFY(!tiny.isNull());
  QVERIFY(tiny.width() > 1);
  QVERIFY(WebRemote::qrPicture(QString(8000, QLatin1Char('x')), 240).isNull());

  const QString dataUrl = WebRemote::qrDataUrl(QStringLiteral("http://127.0.0.1:8787/#key"), 128);
  QVERIFY(dataUrl.startsWith(QStringLiteral("data:image/png;base64,")));
  const QByteArray png = QByteArray::fromBase64(
      dataUrl.mid(QStringLiteral("data:image/png;base64,").size()).toLatin1());
  QVERIFY(png.startsWith("\x89PNG\r\n\x1a\n"));
}

void WebRemoteTest::rateLimit() {
  tracePoint("rateLimit");
  RateLimit limit(2, 1000);
  QVERIFY(limit.allow(1000));
  QVERIFY(limit.allow(1100));
  QVERIFY(!limit.allow(1200));
  QVERIFY(limit.allow(2001));
  QVERIFY(limit.allow(2100));
  QVERIFY(!limit.allow(2101));
  limit.reset();
  QVERIFY(limit.allow(2101));
}

void WebRemoteTest::settingsAndKeyRotation() {
  tracePoint("settingsAndKeyRotation");
  QueueService queue;
  queue.addTracks(makeTracks({QStringLiteral("a")}));

  QString firstLink;
  QString firstKey;
  {
    WebRemoteController controller(&queue);
    QVERIFY(!controller.enabled());
    QVERIFY(!controller.running());
    QVERIFY(controller.link().isEmpty());
    QVERIFY(controller.address().isEmpty());
    QVERIFY(!controller.hasAlternativeAddress());

    QSignalSpy enabledSpy(&controller, &WebRemoteController::enabledChanged);
    QSignalSpy runningSpy(&controller, &WebRemoteController::runningChanged);
    QSignalSpy linkSpy(&controller, &WebRemoteController::linkChanged);

    tracePoint("settings: before enable");
    controller.setEnabled(true);
    tracePoint("settings: after enable");
    QVERIFY(controller.enabled());
    QVERIFY(controller.running());
    QVERIFY(controller.port() > 0);
    QCOMPARE(enabledSpy.count(), 1);
    QCOMPARE(runningSpy.count(), 1);
    QVERIFY(linkSpy.count() >= 1);
    QVERIFY(controller.address().endsWith(QStringLiteral(":") + QString::number(controller.port())));
    firstLink = controller.link();
    QVERIFY(firstLink.startsWith(QStringLiteral("http://")));
    QVERIFY(firstLink.endsWith(QStringLiteral("/#") + keyFromLink(firstLink)));
    firstKey = keyFromLink(firstLink);
    QVERIFY(firstKey.size() >= 20);
    QVERIFY(controller.qrDataUrl().startsWith(QStringLiteral("data:image/png;base64,")));

    QSettings settings;
    QCOMPARE(settings.value(QStringLiteral("webRemote/enabled")).toBool(), true);
    QVERIFY(settings.value(QStringLiteral("webRemote/port")).toInt() > 0);

    tracePoint("settings: before newCode");
    controller.newCode();
    tracePoint("settings: after newCode");
    const QString rotatedKey = keyFromLink(controller.link());
    QVERIFY(!rotatedKey.isEmpty());
    QVERIFY(rotatedKey != firstKey);
    QVERIFY(controller.qrDataUrl().startsWith(QStringLiteral("data:image/png;base64,")));

    tracePoint("settings: before disable");
    controller.setEnabled(false);
    tracePoint("settings: after disable");
    QVERIFY(!controller.enabled());
    QVERIFY(!controller.running());
    QVERIFY(controller.link().isEmpty());
    QVERIFY(controller.qrDataUrl().isEmpty());
    QCOMPARE(settings.value(QStringLiteral("webRemote/enabled")).toBool(), false);

    controller.setEnabled(true);
    QVERIFY(controller.running());
    firstLink = controller.link();
    firstKey = keyFromLink(firstLink);
  }

  // Перезапуск: включённый пульт поднимается сам, но ключ всегда новый.
  {
    WebRemoteController restarted(&queue);
    QVERIFY(restarted.enabled());
    QVERIFY(restarted.running());
    const QString newKey = keyFromLink(restarted.link());
    QVERIFY(!newKey.isEmpty());
    QVERIFY(newKey != firstKey);
    QVERIFY(restarted.link() != firstLink);
  }
}

void WebRemoteTest::staticPageAndSecurityHeaders() {
  tracePoint("staticPageAndSecurityHeaders");
  QueueService queue;
  WebRemoteController controller(&queue);
  controller.setEnabled(true);
  QVERIFY(controller.running());
  const quint16 port = controller.port();
  const QString host = hostForPort(port);

  tracePoint("static: before GET /");
  const HttpResponse page = sendRaw(port, makeRequest("GET", "/", host));
  tracePoint("static: after GET /");
  QCOMPARE(page.status, 200);
  QVERIFY(page.header("content-type").startsWith("text/html"));
  QVERIFY(page.body.contains("Пульт YaMusic"));
  QVERIFY(page.header("content-security-policy").contains("default-src 'none'"));
  QVERIFY(page.header("content-security-policy").contains("frame-ancestors 'none'"));
  QVERIFY(page.header("content-security-policy").contains("script-src 'self'"));
  QCOMPARE(page.header("x-content-type-options"), QByteArray("nosniff"));
  QCOMPARE(page.header("referrer-policy"), QByteArray("no-referrer"));
  QCOMPARE(page.header("x-frame-options"), QByteArray("DENY"));
  QVERIFY(!page.headers.contains("access-control-allow-origin"));

  const HttpResponse js = sendRaw(port, makeRequest("GET", "/app.js", host));
  QCOMPARE(js.status, 200);
  QVERIFY(js.header("content-type").startsWith("text/javascript"));

  const HttpResponse css = sendRaw(port, makeRequest("GET", "/style.css", host));
  QCOMPARE(css.status, 200);
  QVERIFY(css.header("content-type").startsWith("text/css"));

  const HttpResponse missing = sendRaw(port, makeRequest("GET", "/secrets.txt", host));
  QCOMPARE(missing.status, 404);
  QCOMPARE(missing.json().value(QStringLiteral("error")).toString(),
           QStringLiteral("not_found"));

  const HttpResponse badHost =
      sendRaw(port, makeRequest("GET", "/", QStringLiteral("evil.example:") + QString::number(port)));
  QCOMPARE(badHost.status, 403);
  QCOMPARE(badHost.json().value(QStringLiteral("error")).toString(), QStringLiteral("host"));

  const HttpResponse noHost = sendRaw(
      port, QByteArray("GET / HTTP/1.1\r\nConnection: close\r\n\r\n"));
  QCOMPARE(noHost.status, 403);

  const QString key = keyFromLink(controller.link());
  const HttpResponse foreignOrigin = sendRaw(
      port, makeRequest("GET", "/api/queue", host, key.toLatin1(), {},
                        "Origin: http://evil.example\r\n"));
  QCOMPARE(foreignOrigin.status, 403);
  QCOMPARE(foreignOrigin.json().value(QStringLiteral("error")).toString(),
           QStringLiteral("origin"));
  QVERIFY(!foreignOrigin.headers.contains("access-control-allow-origin"));

  const HttpResponse ownOrigin = sendRaw(
      port, makeRequest("GET", "/api/queue", host, key.toLatin1(), {},
                        "Origin: http://" + host.toLatin1() + "\r\n"));
  QCOMPARE(ownOrigin.status, 200);

  const HttpResponse crossSite = sendRaw(
      port, makeRequest("GET", "/api/queue", host, key.toLatin1(), {},
                        "Sec-Fetch-Site: cross-site\r\n"));
  QCOMPARE(crossSite.status, 403);

  const HttpResponse preflight = sendRaw(
      port, makeRequest("OPTIONS", "/api/queue", host, key.toLatin1(), {},
                        "Access-Control-Request-Method: POST\r\nOrigin: http://evil.example\r\n"));
  QVERIFY(preflight.status == 405 || preflight.status == 403);
  QVERIFY(!preflight.headers.contains("access-control-allow-origin"));
}

void WebRemoteTest::apiAuthQueueAndTrackHandles() {
  tracePoint("apiAuthQueueAndTrackHandles");
  QueueService queue;
  queue.addTracks(makeTracks({QStringLiteral("raw-track-1"), QStringLiteral("raw-track-2"),
                              QStringLiteral("raw-track-3")}));
  WebRemoteController controller(&queue);
  controller.setEnabled(true);
  const quint16 port = controller.port();
  const QString host = hostForPort(port);
  const QByteArray key = keyFromLink(controller.link()).toLatin1();

  for (const QByteArray &authorization :
       {QByteArray(), QByteArray("Bearer wrong"), QByteArray("Basic abc"),
        QByteArray("Bearer ")}) {
    const HttpResponse response = sendRaw(
        port, makeRequest("GET", "/api/queue", host, authorization));
    QCOMPARE(response.status, 401);
    QCOMPARE(response.json().value(QStringLiteral("error")).toString(),
             QStringLiteral("key"));
    QVERIFY(!response.headers.contains("access-control-allow-origin"));
  }

  tracePoint("apiQueue: before GET queue");
  const HttpResponse queueResponse =
      sendRaw(port, makeRequest("GET", "/api/queue", host, key));
  tracePoint("apiQueue: after GET queue");
  QCOMPARE(queueResponse.status, 200);
  QCOMPARE(queueResponse.header("cache-control"), QByteArray("no-store"));
  const QJsonObject json = queueResponse.json();
  QVERIFY(json.value(QStringLiteral("revision")).toInteger() >= 1);
  QCOMPARE(json.value(QStringLiteral("total")).toInt(), 3);
  QCOMPARE(json.value(QStringLiteral("current")).toInt(), 0);
  QCOMPARE(json.value(QStringLiteral("editable")).toBool(), true);
  QCOMPARE(json.value(QStringLiteral("offset")).toInt(), 0);
  const QJsonArray entries = json.value(QStringLiteral("entries")).toArray();
  QCOMPARE(entries.size(), 3);
  const QJsonObject first = entries.at(0).toObject();
  QVERIFY(first.value(QStringLiteral("fixed")).toBool());
  QVERIFY(first.value(QStringLiteral("uid")).toInteger() > 0);
  const QJsonObject track = first.value(QStringLiteral("track")).toObject();
  QCOMPARE(track.value(QStringLiteral("title")).toString(), QStringLiteral("Title raw-track-1"));
  const QString trackHandle = track.value(QStringLiteral("id")).toString();
  QVERIFY(!trackHandle.isEmpty());
  QVERIFY(trackHandle != QStringLiteral("raw-track-1"));
  QVERIFY(!queueResponse.body.contains("\"raw-track-1\""));
  QVERIFY(!queueResponse.body.contains("avatars.yandex.net"));
  QVERIFY(!queueResponse.body.contains("\"artist-raw-track-1\""));
  QVERIFY(!queueResponse.body.contains("\"album-raw-track-1\""));
  const QJsonArray artists = track.value(QStringLiteral("artists")).toArray();
  QCOMPARE(artists.size(), 1);
  QVERIFY(!artists.at(0).toObject().value(QStringLiteral("id")).toString().isEmpty());
  QVERIFY(!artists.at(0).toObject().value(QStringLiteral("id")).toString().startsWith(
      QStringLiteral("artist-")));
  const QJsonObject album = track.value(QStringLiteral("album")).toObject();
  QCOMPARE(album.value(QStringLiteral("title")).toString(), QStringLiteral("Album Title raw-track-1"));
  QVERIFY(!album.value(QStringLiteral("id")).toString().isEmpty());
  QVERIFY(!track.value(QStringLiteral("cover")).toString().isEmpty());

  const HttpResponse pageResponse = sendRaw(
      port, makeRequest("GET", "/api/queue?offset=1&limit=1", host, key));
  QCOMPARE(pageResponse.status, 200);
  const QJsonObject page = pageResponse.json();
  QCOMPARE(page.value(QStringLiteral("offset")).toInt(), 1);
  QCOMPARE(page.value(QStringLiteral("entries")).toArray().size(), 1);

  const HttpResponse huge = sendRaw(
      port, makeRequest("GET", "/api/queue?offset=0&limit=9999", host, key));
  QCOMPARE(huge.status, 200);
  QCOMPARE(huge.json().value(QStringLiteral("entries")).toArray().size(), 3);

  const HttpResponse badPage = sendRaw(
      port, makeRequest("GET", "/api/queue?offset=abc", host, key));
  QCOMPARE(badPage.status, 400);

  const HttpResponse method = sendRaw(
      port, makeRequest("POST", "/api/queue", host, key, QByteArray("{}")));
  QCOMPARE(method.status, 405);
  QCOMPARE(method.json().value(QStringLiteral("error")).toString(), QStringLiteral("method"));

  const HttpResponse missing =
      sendRaw(port, makeRequest("GET", "/api/nope", host, key));
  QCOMPARE(missing.status, 404);
  QCOMPARE(missing.json().value(QStringLiteral("error")).toString(),
           QStringLiteral("not_found"));
}

void WebRemoteTest::queueActionsAndRevision() {
  tracePoint("queueActionsAndRevision");
  QueueService queue;
  queue.addTracks(makeTracks({QStringLiteral("x"), QStringLiteral("y"),
                              QStringLiteral("z"), QStringLiteral("w")}));
  WebRemoteController controller(&queue);
  controller.setEnabled(true);
  const quint16 port = controller.port();
  const QString host = hostForPort(port);
  const QByteArray key = keyFromLink(controller.link()).toLatin1();

  auto getQueue = [&]() {
    const HttpResponse response =
        sendRaw(port, makeRequest("GET", "/api/queue", host, key));
    return response.json();
  };

  QJsonObject snapshot = getQueue();
  qint64 revision = snapshot.value(QStringLiteral("revision")).toInteger();
  QJsonArray entries = snapshot.value(QStringLiteral("entries")).toArray();
  const qint64 uidX = entries.at(0).toObject().value(QStringLiteral("uid")).toInteger();
  const qint64 uidY = entries.at(1).toObject().value(QStringLiteral("uid")).toInteger();
  const qint64 uidZ = entries.at(2).toObject().value(QStringLiteral("uid")).toInteger();
  const qint64 uidW = entries.at(3).toObject().value(QStringLiteral("uid")).toInteger();

  const HttpResponse stale = sendRaw(
      port, makeRequest("POST", "/api/queue/remove", host, key,
                        QByteArray("{\"uid\":") + QByteArray::number(uidZ) +
                            ",\"revision\":" + QByteArray::number(revision - 1) + "}"));
  QCOMPARE(stale.status, 409);
  QCOMPARE(stale.json().value(QStringLiteral("error")).toString(),
           QStringLiteral("conflict"));
  QCOMPARE(stale.json().value(QStringLiteral("revision")).toInteger(), revision);
  QCOMPARE(queue.count(), 4);

  const HttpResponse removeFixed = sendRaw(
      port, makeRequest("POST", "/api/queue/remove", host, key,
                        QByteArray("{\"uid\":") + QByteArray::number(uidX) +
                            ",\"revision\":" + QByteArray::number(revision) + "}"));
  QCOMPARE(removeFixed.status, 409);
  QCOMPARE(queue.count(), 4);

  const HttpResponse removed = sendRaw(
      port, makeRequest("POST", "/api/queue/remove", host, key,
                        QByteArray("{\"uid\":") + QByteArray::number(uidZ) +
                            ",\"revision\":" + QByteArray::number(revision) + "}"));
  QCOMPARE(removed.status, 204);
  QCOMPARE(queue.count(), 3);
  QCOMPARE(queue.trackAt(0).id, QStringLiteral("x"));
  QCOMPARE(queue.trackAt(1).id, QStringLiteral("y"));
  QCOMPARE(queue.trackAt(2).id, QStringLiteral("w"));

  snapshot = getQueue();
  revision = snapshot.value(QStringLiteral("revision")).toInteger();
  entries = snapshot.value(QStringLiteral("entries")).toArray();
  const qint64 uidYAfter = entries.at(1).toObject().value(QStringLiteral("uid")).toInteger();
  const qint64 uidWAfter = entries.at(2).toObject().value(QStringLiteral("uid")).toInteger();
  QCOMPARE(uidYAfter, uidY);
  QCOMPARE(uidWAfter, uidW);

  const HttpResponse moved = sendRaw(
      port, makeRequest("POST", "/api/queue/move", host, key,
                        QByteArray("{\"uid\":") + QByteArray::number(uidW) +
                            ",\"before\":" + QByteArray::number(uidY) +
                            ",\"revision\":" + QByteArray::number(revision) + "}"));
  QCOMPARE(moved.status, 204);
  QCOMPARE(queue.trackAt(0).id, QStringLiteral("x"));
  QCOMPARE(queue.trackAt(1).id, QStringLiteral("w"));
  QCOMPARE(queue.trackAt(2).id, QStringLiteral("y"));

  // Добавление по handle из поиска.
  SearchResults results;
  results.tracks.append(makeTrack(QStringLiteral("search-track"), QStringLiteral("Found")));
  WebRemoteController::Backend searchBackend;
  searchBackend.search = [&](const QString &) { controller.deliverSearchResults(results); };
  controller.setBackend(searchBackend);

  const HttpResponse search =
      sendRaw(port, makeRequest("GET", "/api/search?q=found", host, key));
  QCOMPARE(search.status, 200);
  const QJsonArray foundTracks =
      search.json().value(QStringLiteral("tracks")).toArray();
  QCOMPARE(foundTracks.size(), 1);
  const QString handle = foundTracks.at(0).toObject().value(QStringLiteral("id")).toString();
  QVERIFY(!handle.isEmpty());
  QVERIFY(!search.body.contains("search-track"));

  const HttpResponse badAdd = sendRaw(
      port, makeRequest("POST", "/api/queue/add", host, key,
                        QByteArray("{\"track\":\"unknown\",\"where\":\"end\"}")));
  QCOMPARE(badAdd.status, 410);
  QCOMPARE(badAdd.json().value(QStringLiteral("error")).toString(), QStringLiteral("gone"));

  const HttpResponse addNext = sendRaw(
      port, makeRequest("POST", "/api/queue/add", host, key,
                        QByteArray("{\"track\":\"") + handle.toLatin1() +
                            "\",\"where\":\"next\"}"));
  QCOMPARE(addNext.status, 204);
  QCOMPARE(queue.count(), 4);
  QCOMPARE(queue.trackAt(0).id, QStringLiteral("x"));
  QCOMPARE(queue.trackAt(1).id, QStringLiteral("search-track"));
  QCOMPARE(queue.trackAt(2).id, QStringLiteral("w"));
  QCOMPARE(queue.trackAt(3).id, QStringLiteral("y"));

  const HttpResponse addEnd = sendRaw(
      port, makeRequest("POST", "/api/queue/add", host, key,
                        QByteArray("{\"track\":\"") + handle.toLatin1() +
                            "\",\"where\":\"end\"}"));
  QCOMPARE(addEnd.status, 204);
  QCOMPARE(queue.count(), 5);
  QCOMPARE(queue.trackAt(4).id, QStringLiteral("search-track"));

  const HttpResponse addNow = sendRaw(
      port, makeRequest("POST", "/api/queue/add", host, key,
                        QByteArray("{\"track\":\"") + handle.toLatin1() +
                            "\",\"where\":\"now\"}"));
  QCOMPARE(addNow.status, 204);
  QCOMPARE(queue.count(), 6);
  QCOMPARE(queue.trackAt(1).id, QStringLiteral("search-track"));
  QCOMPARE(queue.currentIndex(), 1);
}

void WebRemoteTest::nonEditableStationQueue() {
  tracePoint("nonEditableStationQueue");
  QueueService queue;
  queue.addTracks(makeTracks({QStringLiteral("s1"), QStringLiteral("s2")}));
  queue.setSource(QStringLiteral("Радио"), QStringLiteral("station"), QStringLiteral("seed"));
  WebRemoteController controller(&queue);
  controller.setEnabled(true);
  const quint16 port = controller.port();
  const QString host = hostForPort(port);
  const QByteArray key = keyFromLink(controller.link()).toLatin1();

  const HttpResponse queueResponse =
      sendRaw(port, makeRequest("GET", "/api/queue", host, key));
  QCOMPARE(queueResponse.status, 200);
  const QJsonObject json = queueResponse.json();
  QCOMPARE(json.value(QStringLiteral("editable")).toBool(), false);
  const QJsonArray entries = json.value(QStringLiteral("entries")).toArray();
  QCOMPARE(entries.size(), 2);
  QVERIFY(!entries.at(0).toObject().contains(QStringLiteral("uid")));
  QVERIFY(entries.at(0).toObject().value(QStringLiteral("fixed")).toBool());
  const qint64 revision = json.value(QStringLiteral("revision")).toInteger();

  const HttpResponse remove = sendRaw(
      port, makeRequest("POST", "/api/queue/remove", host, key,
                        QByteArray("{\"uid\":5,\"revision\":") +
                            QByteArray::number(revision) + "}"));
  QCOMPARE(remove.status, 409);
  QCOMPARE(queue.count(), 2);

  const HttpResponse playUid = sendRaw(
      port, makeRequest("POST", "/api/queue/play", host, key, QByteArray("{\"uid\":5}")));
  QCOMPARE(playUid.status, 409);

  const HttpResponse playIndex = sendRaw(
      port, makeRequest("POST", "/api/queue/play", host, key, QByteArray("{\"index\":1}")));
  QCOMPARE(playIndex.status, 204);
  QCOMPARE(queue.currentIndex(), 1);

  const HttpResponse myWave = sendRaw(
      port, makeRequest("POST", "/api/queue/play", host, key, QByteArray("{\"index\":9}")));
  QCOMPARE(myWave.status, 409);
}

void WebRemoteTest::playerActions() {
  tracePoint("playerActions");
  QueueService queue;
  queue.addTracks(makeTracks({QStringLiteral("p1")}));

  int playCalls = 0;
  int pauseCalls = 0;
  int nextCalls = 0;
  int previousCalls = 0;
  qint64 sought = -1;
  int volumeSet = -1;
  bool shuffleSet = false;
  int repeatSet = -1;

  WebRemoteController::Backend backend;
  backend.currentTrack = []() { return makeTrack(QStringLiteral("p1"), QStringLiteral("Playing")); };
  backend.playing = []() { return true; };
  backend.loading = []() { return false; };
  backend.positionMs = []() { return qint64(1000); };
  backend.durationMs = []() { return qint64(200000); };
  backend.shuffle = []() { return false; };
  backend.repeatMode = []() { return int(QueueService::RepeatOff); };
  backend.volume = []() { return 60; };
  backend.play = [&]() { ++playCalls; };
  backend.pause = [&]() { ++pauseCalls; };
  backend.next = [&]() { ++nextCalls; };
  backend.previous = [&]() { ++previousCalls; };
  backend.seek = [&](qint64 position) { sought = position; };
  backend.setVolume = [&](int volume) { volumeSet = volume; };
  backend.setShuffle = [&](bool on) { shuffleSet = on; };
  backend.setRepeat = [&](int mode) { repeatSet = mode; };

  WebRemoteController controller(&queue, backend);
  controller.setEnabled(true);
  const quint16 port = controller.port();
  const QString host = hostForPort(port);
  const QByteArray key = keyFromLink(controller.link()).toLatin1();

  auto post = [&](const QByteArray &path, const QByteArray &body = {}) {
    return sendRaw(port, makeRequest("POST", path, host, key, body));
  };

  QCOMPARE(post("/api/player/play").status, 204);
  QCOMPARE(post("/api/player/pause").status, 204);
  QCOMPARE(post("/api/player/next").status, 204);
  QCOMPARE(post("/api/player/previous").status, 204);
  QCOMPARE(playCalls, 1);
  QCOMPARE(pauseCalls, 1);
  QCOMPARE(nextCalls, 1);
  QCOMPARE(previousCalls, 1);

  QCOMPARE(post("/api/player/play", QByteArray("{\"unexpected\":1}")).status, 400);
  QCOMPARE(post("/api/player/seek", QByteArray("{\"positionMs\":61000}")).status, 204);
  QCOMPARE(sought, qint64(61000));
  QCOMPARE(post("/api/player/seek", QByteArray("{\"positionMs\":-1}")).status, 400);
  QCOMPARE(post("/api/player/seek", QByteArray("{\"positionMs\":1.5}")).status, 400);
  QCOMPARE(post("/api/player/seek", QByteArray("not json")).status, 400);

  QCOMPARE(post("/api/player/volume", QByteArray("{\"volume\":40}")).status, 204);
  QCOMPARE(volumeSet, 40);
  QCOMPARE(post("/api/player/volume", QByteArray("{\"volume\":101}")).status, 400);

  QCOMPARE(post("/api/player/shuffle", QByteArray("{\"on\":true}")).status, 204);
  QVERIFY(shuffleSet);
  QCOMPARE(post("/api/player/shuffle", QByteArray("{\"on\":\"yes\"}")).status, 400);

  QCOMPARE(post("/api/player/repeat", QByteArray("{\"mode\":\"all\"}")).status, 204);
  QCOMPARE(repeatSet, int(QueueService::RepeatAll));
  QCOMPARE(post("/api/player/repeat", QByteArray("{\"mode\":\"one\"}")).status, 204);
  QCOMPARE(repeatSet, int(QueueService::RepeatOne));
  QCOMPARE(post("/api/player/repeat", QByteArray("{\"mode\":\"off\"}")).status, 204);
  QCOMPARE(repeatSet, int(QueueService::RepeatOff));
  QCOMPARE(post("/api/player/repeat", QByteArray("{\"mode\":\"bad\"}")).status, 400);
}

void WebRemoteTest::searchAndSearchRateLimit() {
  tracePoint("searchAndSearchRateLimit");
  QueueService queue;
  WebRemoteController controller(&queue);
  WebRemoteController::Backend backend;
  QString lastQuery;
  SearchResults results;
  results.tracks.append(makeTrack(QStringLiteral("search-1"), QStringLiteral("Found One")));
  Artist artist;
  artist.id = QStringLiteral("artist-s");
  artist.name = QStringLiteral("Artist Search");
  results.artists.append(artist);
  Album album;
  album.id = QStringLiteral("album-s");
  album.title = QStringLiteral("Album Search");
  results.albums.append(album);
  backend.search = [&](const QString &query) {
    lastQuery = query;
    controller.deliverSearchResults(results);
  };
  controller.setBackend(backend);
  controller.setEnabled(true);
  const quint16 port = controller.port();
  const QString host = hostForPort(port);
  const QByteArray key = keyFromLink(controller.link()).toLatin1();

  const HttpResponse search =
      sendRaw(port, makeRequest("GET", "/api/search?q=Hello%20World", host, key));
  QCOMPARE(search.status, 200);
  QCOMPARE(lastQuery, QStringLiteral("Hello World"));
  const QJsonObject json = search.json();
  QCOMPARE(json.value(QStringLiteral("tracks")).toArray().size(), 1);
  QCOMPARE(json.value(QStringLiteral("artists")).toArray().size(), 1);
  QCOMPARE(json.value(QStringLiteral("albums")).toArray().size(), 1);
  QVERIFY(!search.body.contains("search-1"));
  QVERIFY(!search.body.contains("artist-s"));
  QVERIFY(!search.body.contains("album-s"));
  QVERIFY(search.json().value(QStringLiteral("failed")).toArray().isEmpty());

  const HttpResponse tooLong = sendRaw(
      port, makeRequest("GET", "/api/search?q=" + QByteArray(201, 'a'), host, key));
  QCOMPARE(tooLong.status, 400);

  const HttpResponse empty =
      sendRaw(port, makeRequest("GET", "/api/search?q=", host, key));
  QCOMPARE(empty.status, 200);
  QVERIFY(empty.json().value(QStringLiteral("tracks")).toArray().isEmpty());

  // Лимит поиска: 10 запросов за 10 с; первый выше уже израсходован,
  // длинный вернул 400, но тоже учтён лимитером, пустой — третий.
  for (int i = 0; i < 7; ++i) {
    const HttpResponse response =
        sendRaw(port, makeRequest("GET", "/api/search?q=", host, key));
    QCOMPARE(response.status, 200);
  }
  const HttpResponse limited =
      sendRaw(port, makeRequest("GET", "/api/search?q=", host, key));
  QCOMPARE(limited.status, 429);
  QCOMPARE(limited.json().value(QStringLiteral("error")).toString(), QStringLiteral("rate"));
  QVERIFY(!limited.header("retry-after").isEmpty());

  // Ошибка источника превращается в 502.
  WebRemoteController second(&queue);
  WebRemoteController::Backend failing;
  failing.search = [&](const QString &) { second.deliverSearchError(QStringLiteral("fail")); };
  second.setBackend(failing);
  second.setEnabled(true);
  const quint16 secondPort = second.port();
  const QByteArray secondKey = keyFromLink(second.link()).toLatin1();
  const HttpResponse failed = sendRaw(
      secondPort, makeRequest("GET", "/api/search?q=x", hostForPort(secondPort), secondKey));
  QCOMPARE(failed.status, 502);
  QCOMPARE(failed.json().value(QStringLiteral("error")).toString(), QStringLiteral("source"));
}

void WebRemoteTest::eventsAndNewCode() {
  tracePoint("eventsAndNewCode");
  QueueService queue;
  queue.addTracks(makeTracks({QStringLiteral("e1"), QStringLiteral("e2")}));

  bool playing = false;
  WebRemoteController::Backend backend;
  backend.currentTrack = []() { return makeTrack(QStringLiteral("e1"), QStringLiteral("Event")); };
  backend.playing = [&]() { return playing; };
  backend.loading = []() { return false; };
  backend.positionMs = []() { return qint64(1234); };
  backend.durationMs = []() { return qint64(60000); };
  backend.shuffle = []() { return false; };
  backend.repeatMode = []() { return int(QueueService::RepeatOff); };
  backend.volume = []() { return 70; };

  WebRemoteController controller(&queue, backend);
  controller.setEnabled(true);
  const quint16 port = controller.port();
  const QString host = hostForPort(port);
  const QByteArray key = keyFromLink(controller.link()).toLatin1();

  QTcpSocket socket;
  socket.connectToHost(QHostAddress::LocalHost, port);
  QByteArray received;
  QElapsedTimer timer;
  timer.start();
  while (timer.elapsed() < 1000 && socket.state() != QAbstractSocket::ConnectedState) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    QTest::qWait(5);
  }
  QCOMPARE(socket.state(), QAbstractSocket::ConnectedState);
  socket.write(makeRequest("GET", "/api/events", host, key));
  socket.flush();

  auto waitFor = [&](const QByteArray &needle, int timeoutMs = 2000) {
    QElapsedTimer waitTimer;
    waitTimer.start();
    while (waitTimer.elapsed() < timeoutMs) {
      QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
      received += socket.readAll();
      if (received.contains(needle)) return true;
      QTest::qWait(5);
    }
    return received.contains(needle);
  };

  QVERIFY(waitFor("event: player"));
  QVERIFY(waitFor("event: queue"));
  QVERIFY(received.contains("text/event-stream"));
  QVERIFY(received.contains("\"playing\":false"));
  QVERIFY(received.contains("\"volume\":70"));
  QVERIFY(received.contains("\"title\":\"Event\""));

  received.clear();
  playing = true;
  controller.notifyPlayerChanged(true);
  QVERIFY(waitFor("\"playing\":true"));

  received.clear();
  queue.addTrack(makeTrack(QStringLiteral("e3"), QStringLiteral("Added")));
  QVERIFY(waitFor("\"total\":3"));

  received.clear();
  const QString oldLink = controller.link();
  const QString oldKey = keyFromLink(oldLink);
  controller.newCode();
  const QString newKey = keyFromLink(controller.link());
  QVERIFY(newKey != oldKey);
  QVERIFY(waitFor("\"reason\":\"new_code\""));

  socket.abort();

  const HttpResponse oldKeyResponse =
      sendRaw(port, makeRequest("GET", "/api/queue", host, oldKey.toLatin1()));
  QCOMPARE(oldKeyResponse.status, 401);

  const HttpResponse newKeyResponse =
      sendRaw(port, makeRequest("GET", "/api/queue", host, newKey.toLatin1()));
  QCOMPARE(newKeyResponse.status, 200);
}

void WebRemoteTest::httpLimits() {
  tracePoint("httpLimits");
  QueueService queue;
  WebRemoteController controller(&queue);
  controller.setEnabled(true);
  const quint16 port = controller.port();
  const QString host = hostForPort(port);
  const QByteArray key = keyFromLink(controller.link()).toLatin1();

  QByteArray bigBody =
      "POST /api/player/seek HTTP/1.1\r\nHost: " + host.toLatin1() +
      "\r\nAuthorization: Bearer " + key +
      "\r\nContent-Type: application/json\r\nContent-Length: 70000\r\n\r\n";
  const HttpResponse bodyTooLarge = sendRaw(port, bigBody);
  QCOMPARE(bodyTooLarge.status, 413);

  QByteArray bigHead =
      "GET / HTTP/1.1\r\nHost: " + host.toLatin1() + "\r\nX-Padding: ";
  bigHead += QByteArray(17000, 'a');
  bigHead += "\r\n\r\n";
  const HttpResponse headTooLarge = sendRaw(port, bigHead);
  QCOMPARE(headTooLarge.status, 431);
}

int main(int argc, char **argv) {
  // Full buffering on redirected stdout hides the output if a Windows test
  // process crashes; unbuffered output keeps the failing test visible.
  tracePoint("main: start");
  std::setvbuf(stdout, nullptr, _IONBF, 0);
  std::setvbuf(stderr, nullptr, _IONBF, 0);

  QGuiApplication app(argc, argv);
  tracePoint("main: app created");
  WebRemoteTest test;
  tracePoint("main: test created");

  // Windows test runners lose QtTest's stdout when the process closes its
  // pipe; keep a text log in the build directory so failures stay visible.
  QList<QByteArray> arguments;
  for (int i = 0; i < argc; ++i) arguments.append(QByteArray(argv[i]));
  arguments.append("-o");
  arguments.append("web_remote_qtest.log,txt");
  std::vector<char *> pointers;
  pointers.reserve(size_t(arguments.size()));
  for (QByteArray &argument : arguments) pointers.push_back(argument.data());

  const int result = QTest::qExec(&test, int(pointers.size()), pointers.data());
  tracePoint("main: qExec returned");
  if (FILE *file = std::fopen("web_remote_trace.log", "a")) {
    std::fprintf(file, "main: qExec result=%d\n", result);
    std::fflush(file);
    std::fclose(file);
  }
  return result;
}

#include "tst_web_remote.moc"
