#include "CoverCache.h"

#include <QDir>
#include <QFile>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QStandardPaths>
#include <QUrl>

namespace {

QString coverCacheDir() {
  return QStandardPaths::writableLocation(QStandardPaths::CacheLocation) +
         QStringLiteral("/covers");
}

} // namespace

CoverCache::CoverCache(QObject *parent)
    : QObject(parent), m_network(new QNetworkAccessManager(this)) {}

QString CoverCache::normalizedUri(const QString &coverUri) {
  if (coverUri.isEmpty()) return {};

  QString result = coverUri;

  result.replace(QStringLiteral("%%"), QStringLiteral("1000x1000"));

  if (!result.contains(QStringLiteral("://"))) {
    result.prepend(QStringLiteral("https://"));
  }

  return result;
}

QString CoverCache::pathFor(const QString &trackId) {
  return coverCacheDir() + QStringLiteral("/") + trackId + QStringLiteral(".jpg");
}

QImage CoverCache::image(const QString &trackId) const {
  if (trackId.isEmpty()) return {};

  const QString path = pathFor(trackId);
  if (!QFile::exists(path)) return {};

  return QImage(path);
}

void CoverCache::ensure(const Track &track) {
  if (track.id.isEmpty() || track.coverUri.isEmpty()) return;
  // Локальная обложка уже лежит на диске: в сеть за ней не ходим.
  if (track.coverUri.startsWith(QStringLiteral("file://"))) return;

  const QString path = pathFor(track.id);
  if (QFile::exists(path)) return;
  if (m_pending.contains(track.id)) return;

  m_pending.insert(track.id);

  QNetworkRequest request{QUrl(normalizedUri(track.coverUri))};

  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("YaMusic/1.0 (Qt)"));
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);

  QNetworkReply *reply = m_network->get(request);
  const QString trackId = track.id;

  connect(reply, &QNetworkReply::finished, this, [this, reply, trackId]() {
    reply->deleteLater();
    m_pending.remove(trackId);

    if (reply->error() != QNetworkReply::NoError) return;

    const QByteArray data = reply->readAll();
    if (data.isEmpty()) return;

    QDir dir;
    if (!dir.mkpath(coverCacheDir())) return;

    QFile file(pathFor(trackId));
    if (!file.open(QIODevice::WriteOnly)) return;

    file.write(data);
    file.close();

    emit coverReady(trackId);
  });
}
