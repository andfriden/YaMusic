#include "DownloadService.h"

#include "DownloadPaths.h"
#include "TagWriter.h"

#include "../Offline/ConnectivityMonitor.h"
#include "../Yandex/Catalog/StreamService.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QStorageInfo>
#include <QTemporaryFile>
#include <QTimer>
#include <QUrl>
#include <QUuid>

namespace {

constexpr auto kDownloadUserAgent = "YaMusic/1.0 (Qt)";
constexpr int kIndexVersion = 1;

qint64 availableBytesFor(const QString &path) {
  QFileInfo info(path);

  while (!info.exists()) {
    const QString parent = info.absolutePath();
    if (parent == info.absoluteFilePath()) return -1;
    info.setFile(parent);
  }

  const QStorageInfo storage(info.absoluteFilePath());
  return storage.isValid() && storage.isReady() ? storage.bytesAvailable() : -1;
}

QString statusKey(DownloadService::ItemStatus status) {
  switch (status) {
  case DownloadService::Queued:
    return QStringLiteral("queued");
  case DownloadService::Resolving:
    return QStringLiteral("resolving");
  case DownloadService::DownloadingAudio:
    return QStringLiteral("downloading");
  case DownloadService::Processing:
    return QStringLiteral("processing");
  case DownloadService::Completed:
    return QStringLiteral("done");
  case DownloadService::Failed:
    return QStringLiteral("error");
  case DownloadService::Cancelled:
    return QStringLiteral("cancelled");
  }

  return QStringLiteral("queued");
}

} // namespace

DownloadService::DownloadService(StreamService *streamService, ConnectivityMonitor *connectivity,
                                 QObject *parent)
    : QObject(parent), m_streamService(streamService), m_connectivity(connectivity) {
  m_indexPath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
                QStringLiteral("/downloads-index.json");
  initialize();
}

DownloadService::DownloadService(StreamService *streamService, ConnectivityMonitor *connectivity,
                                 const QString &storageDirectory, const QString &downloadDirectory,
                                 QObject *parent)
    : QObject(parent), m_streamService(streamService), m_connectivity(connectivity) {
  m_indexPath = storageDirectory + QStringLiteral("/downloads-index.json");
  m_downloadDirectory = downloadDirectory;
  initialize();
}

DownloadService::~DownloadService() = default;

void DownloadService::initialize() {
  if (m_downloadDirectory.trimmed().isEmpty()) {
    QSettings settings;
    m_layout = settings.value(QStringLiteral("downloads/layout"), DownloadPaths::defaultLayout())
                   .toString();
    m_downloadDirectory = settings.value(QStringLiteral("downloads/directory")).toString();
  } else {
    m_layout = DownloadPaths::defaultLayout();
  }

  if (!DownloadPaths::availableLayouts().contains(m_layout)) {
    m_layout = DownloadPaths::defaultLayout();
  }

  if (m_downloadDirectory.trimmed().isEmpty()) {
    m_downloadDirectory = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    if (m_downloadDirectory.trimmed().isEmpty()) m_downloadDirectory = QDir::homePath();
  }

  m_downloadDirectory = QDir::cleanPath(m_downloadDirectory);

  m_network = new QNetworkAccessManager(this);

  if (m_streamService != nullptr) {
    connect(m_streamService, &StreamService::downloadUrlReceived, this,
            &DownloadService::handleDownloadUrl);
    connect(m_streamService, &StreamService::downloadUrlFailed, this,
            &DownloadService::handleDownloadUrlFailed);
  }

  if (m_connectivity != nullptr) {
    connect(m_connectivity, &ConnectivityMonitor::onlineChanged, this,
            &DownloadService::handleOnlineChanged);
  }

  loadIndex();
}

void DownloadService::loadIndex() {
  m_downloadedPaths.clear();

  QFile file(m_indexPath);
  if (!file.open(QIODevice::ReadOnly)) return;

  QJsonParseError parseError;
  const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);

  if (parseError.error != QJsonParseError::NoError || !document.isObject()) return;

  const QJsonObject root = document.object();
  if (root.value(QStringLiteral("version")).toInt() != kIndexVersion) return;

  const QJsonArray array = root.value(QStringLiteral("downloads")).toArray();

  for (const QJsonValue &value : array) {
    if (!value.isObject()) continue;

    const QJsonObject item = value.toObject();
    const QString trackId = item.value(QStringLiteral("trackId")).toString().trimmed();
    const QString filePath = item.value(QStringLiteral("filePath")).toString();

    if (trackId.isEmpty() || filePath.isEmpty()) continue;
    if (!QFileInfo::exists(filePath)) continue;

    m_downloadedPaths.insert(trackId, filePath);
  }
}

void DownloadService::saveIndex() const {
  const QFileInfo info(m_indexPath);
  QDir().mkpath(info.absolutePath());

  QJsonArray array;

  for (auto it = m_downloadedPaths.constBegin(); it != m_downloadedPaths.constEnd(); ++it) {
    QJsonObject object;
    object.insert(QStringLiteral("trackId"), it.key());
    object.insert(QStringLiteral("filePath"), it.value());
    array.append(object);
  }

  QJsonObject root;
  root.insert(QStringLiteral("version"), kIndexVersion);
  root.insert(QStringLiteral("downloads"), array);

  QSaveFile file(m_indexPath);
  if (!file.open(QIODevice::WriteOnly)) return;

  file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
  file.commit();
}

DownloadService::DownloadState DownloadService::state() const {
  if (activeItemIndex() >= 0) return Downloading;

  for (int i = m_items.size() - 1; i >= 0; --i) {
    const Item &item = m_items.at(i);
    if (item.status == Completed) return Done;
    if (item.status == Failed || item.status == Cancelled) return Error;
  }

  return Idle;
}

double DownloadService::progress() const {
  const int active = activeItemIndex();
  if (active >= 0) return m_items.at(active).progress;

  if (!m_items.isEmpty()) return m_items.last().progress;

  return 0.0;
}

int DownloadService::count() const {
  return m_items.size();
}

int DownloadService::activeCount() const {
  int result = 0;

  for (const Item &item : m_items) {
    if (item.status == Queued || item.status == Resolving ||
        item.status == DownloadingAudio || item.status == Processing) {
      ++result;
    }
  }

  return result;
}

QVariantList DownloadService::items() const {
  QVariantList result;
  result.reserve(m_items.size());

  for (const Item &item : m_items) {
    QString artist;
    if (!item.track.artists.isEmpty()) artist = item.track.artists.first().name;

    QString album;
    if (!item.track.albums.isEmpty()) album = item.track.albums.first().title;

    QVariantMap map;
    map.insert(QStringLiteral("id"), item.id);
    map.insert(QStringLiteral("trackId"), item.track.id);
    map.insert(QStringLiteral("title"), item.track.title);
    map.insert(QStringLiteral("artist"), artist);
    map.insert(QStringLiteral("album"), album);
    map.insert(QStringLiteral("coverUri"), item.track.coverUri);
    map.insert(QStringLiteral("durationMs"), item.track.durationMs);
    map.insert(QStringLiteral("status"), static_cast<int>(item.status));
    map.insert(QStringLiteral("statusKey"), statusKey(item.status));
    map.insert(QStringLiteral("progress"), item.progress);
    map.insert(QStringLiteral("error"), item.error);
    map.insert(QStringLiteral("filePath"), item.filePath);
    map.insert(QStringLiteral("sourceType"), item.sourceType);
    map.insert(QStringLiteral("sourceTitle"), item.sourceTitle);
    map.insert(QStringLiteral("canCancel"),
               item.status == Queued || item.status == Resolving ||
                   item.status == DownloadingAudio || item.status == Processing);
    map.insert(QStringLiteral("canRetry"),
               item.status == Failed || item.status == Cancelled);
    result.append(map);
  }

  return result;
}

QString DownloadService::layout() const {
  return m_layout;
}

void DownloadService::setLayout(const QString &layout) {
  const QString normalized = layout.trimmed().toLower();

  if (!DownloadPaths::availableLayouts().contains(normalized)) return;
  if (m_layout == normalized) return;

  m_layout = normalized;

  QSettings settings;
  settings.setValue(QStringLiteral("downloads/layout"), m_layout);

  emit settingsChanged();
}

QString DownloadService::downloadDirectory() const {
  return m_downloadDirectory;
}

void DownloadService::setDownloadDirectory(const QString &directory) {
  const QString cleaned = QDir::cleanPath(directory.trimmed());
  if (cleaned.isEmpty() || cleaned == QLatin1String(".")) return;
  if (m_downloadDirectory == cleaned) return;

  m_downloadDirectory = cleaned;

  QSettings settings;
  settings.setValue(QStringLiteral("downloads/directory"), m_downloadDirectory);

  emit settingsChanged();
}

int DownloadService::reserveMb() const {
  QSettings settings;
  return qMax(0, settings.value(QStringLiteral("playback/cacheReserveMb"), 1024).toInt());
}

bool DownloadService::isTrackDownloaded(const QString &trackId) const {
  return !downloadedPath(trackId).isEmpty();
}

QString DownloadService::downloadedPath(const QString &trackId) const {
  const QString id = trackId.trimmed();
  if (id.isEmpty()) return {};

  const QString path = m_downloadedPaths.value(id);
  if (path.isEmpty()) return {};

  if (!QFileInfo::exists(path)) return {};

  return path;
}

int DownloadService::stateForTrack(const QString &trackId) const {
  const QString id = trackId.trimmed();

  for (int i = m_items.size() - 1; i >= 0; --i) {
    const Item &item = m_items.at(i);
    if (item.track.id != id) continue;

    switch (item.status) {
    case Queued:
    case Resolving:
    case DownloadingAudio:
    case Processing:
      return Downloading;
    case Completed:
      return Done;
    case Failed:
    case Cancelled:
      return Error;
    }
  }

  if (isTrackDownloaded(id)) return Done;

  return Idle;
}

double DownloadService::progressForTrack(const QString &trackId) const {
  const QString id = trackId.trimmed();

  for (int i = m_items.size() - 1; i >= 0; --i) {
    const Item &item = m_items.at(i);
    if (item.track.id != id) continue;

    if (item.status == Completed) return 1.0;
    if (item.status == Failed || item.status == Cancelled) return 0.0;
    return item.progress;
  }

  return isTrackDownloaded(id) ? 1.0 : 0.0;
}

void DownloadService::downloadCurrentTrack(const Track &track) {
  enqueueTracks({track}, QStringLiteral("track"), QString());
}

void DownloadService::enqueueTracks(const QList<Track> &tracks, const QString &sourceType,
                                    const QString &sourceTitle) {
  int added = 0;

  for (const Track &track : tracks) {
    const QString trackId = track.id.trimmed();
    if (trackId.isEmpty() || track.isLocal()) continue;
    if (isTrackDownloaded(trackId)) continue;

    bool alreadyQueued = false;

    for (const Item &item : m_items) {
      if (item.track.id != trackId) continue;
      if (item.status == Queued || item.status == Resolving ||
          item.status == DownloadingAudio || item.status == Processing) {
        alreadyQueued = true;
        break;
      }
    }

    if (alreadyQueued) continue;

    Item item;
    item.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    item.track = track;
    item.sourceType = sourceType;
    item.sourceTitle = sourceTitle;
    item.status = Queued;

    m_items.append(item);
    ++added;
  }

  if (added == 0) {
    if (!tracks.isEmpty()) {
      emit statusChanged(QCoreApplication::translate(
          "YaMusic", "Треки уже скачаны или уже в очереди загрузок"));
    }
    return;
  }

  emit itemsChanged();
  emit stateChanged();
  emit trackChanged();
  emit statusChanged(
      QCoreApplication::translate("YaMusic", "В очередь загрузок добавлено: %1").arg(added));

  startNext();
}

void DownloadService::cancelDownload(const QString &itemId) {
  const int idx = indexOfItem(itemId);
  if (idx < 0) return;

  Item &item = m_items[idx];

  if (item.status == Completed || item.status == Failed || item.status == Cancelled) return;

  item.cancelled = true;
  item.status = Cancelled;
  item.error.clear();
  item.audioData.clear();
  item.progress = 0.0;

  if (m_activeItemId == itemId && m_activeReply != nullptr) {
    QNetworkReply *reply = m_activeReply;
    m_activeReply = nullptr;
    reply->abort();
  }

  emit itemsChanged();
  emit stateChanged();
}

void DownloadService::retryDownload(const QString &itemId) {
  const int idx = indexOfItem(itemId);
  if (idx < 0) return;

  Item &item = m_items[idx];
  if (item.status != Failed && item.status != Cancelled) return;

  item.status = Queued;
  item.cancelled = false;
  item.error.clear();
  item.progress = 0.0;
  item.audioData.clear();
  item.codec.clear();
  item.filePath.clear();

  emit itemsChanged();
  emit stateChanged();

  startNext();
}

void DownloadService::removeDownload(const QString &itemId) {
  const int idx = indexOfItem(itemId);
  if (idx < 0) return;

  cancelDownload(itemId);

  const int currentIdx = indexOfItem(itemId);
  if (currentIdx >= 0) {
    m_items.removeAt(currentIdx);
  }

  if (m_activeItemId == itemId && m_activeReply == nullptr) {
    m_activeItemId.clear();
    m_resolvingTrackId.clear();
    QTimer::singleShot(0, this, &DownloadService::startNext);
  }

  emit itemsChanged();
  emit stateChanged();
}

void DownloadService::clearFinished() {
  QList<Item> remaining;
  remaining.reserve(m_items.size());

  for (const Item &item : m_items) {
    if (item.status == Completed || item.status == Failed || item.status == Cancelled) continue;
    remaining.append(item);
  }

  if (remaining.size() == m_items.size()) return;

  m_items = remaining;
  emit itemsChanged();
  emit stateChanged();
}

void DownloadService::reset() {
  if (m_activeReply != nullptr) {
    QNetworkReply *reply = m_activeReply;
    m_activeReply = nullptr;
    reply->disconnect(this);
    reply->abort();
  }

  m_activeItemId.clear();
  m_resolvingTrackId.clear();
  m_items.clear();

  emit itemsChanged();
  emit stateChanged();
  emit trackChanged();
}

int DownloadService::indexOfItem(const QString &itemId) const {
  for (int i = 0; i < m_items.size(); ++i) {
    if (m_items.at(i).id == itemId) return i;
  }

  return -1;
}

int DownloadService::activeItemIndex() const {
  if (m_activeItemId.isEmpty()) return -1;
  return indexOfItem(m_activeItemId);
}

void DownloadService::startNext() {
  if (!m_activeItemId.isEmpty()) return;

  int idx = -1;

  for (int i = 0; i < m_items.size(); ++i) {
    if (m_items.at(i).status == Queued) {
      idx = i;
      break;
    }
  }

  if (idx < 0) return;

  Item &item = m_items[idx];

  if (m_connectivity != nullptr && !m_connectivity->isOnline()) {
    item.error = offlineErrorMessage();
    emit itemsChanged();
    return;
  }

  const QString directory =
      DownloadPaths::buildDirectory(m_downloadDirectory, m_layout, item.track, item.sourceTitle);

  if (!hasDiskReserve(directory)) {
    finishItemWithError(
        item.id,
        QCoreApplication::translate("YaMusic", "Недостаточно места на диске (резерв %1 МБ)")
            .arg(reserveMb()));
    return;
  }

  item.cancelled = false;
  item.error.clear();
  item.progress = 0.0;
  item.status = Resolving;

  m_activeItemId = item.id;
  m_resolvingTrackId = item.track.id;

  emit itemsChanged();
  emit stateChanged();

  if (m_streamService == nullptr) {
    finishItemWithError(item.id,
                        QCoreApplication::translate("YaMusic", "StreamService недоступен"));
    return;
  }

  m_streamService->loadDownloadUrl(item.track.id);
}

void DownloadService::handleDownloadUrl(const QString &trackId, const QString &url,
                                        const QString &codec) {
  if (m_activeItemId.isEmpty() || m_resolvingTrackId != trackId) return;

  const int idx = indexOfItem(m_activeItemId);

  if (idx < 0) {
    m_activeItemId.clear();
    m_resolvingTrackId.clear();
    emit itemsChanged();
    emit stateChanged();
    QTimer::singleShot(0, this, &DownloadService::startNext);
    return;
  }

  Item &item = m_items[idx];

  if (item.cancelled || item.status == Cancelled) {
    m_activeItemId.clear();
    m_resolvingTrackId.clear();
    emit itemsChanged();
    emit stateChanged();
    QTimer::singleShot(0, this, &DownloadService::startNext);
    return;
  }

  if (item.status != Resolving) return;

  if (url.trimmed().isEmpty()) {
    finishItemWithError(item.id,
                        QCoreApplication::translate("YaMusic", "Не удалось получить ссылку на скачивание"));
    return;
  }

  item.codec = codec;
  m_resolvingTrackId.clear();

  const Track track = item.track;
  downloadAudio(idx, track, url, codec);
}

void DownloadService::handleDownloadUrlFailed(const QString &trackId, const QString &message) {
  if (m_activeItemId.isEmpty() || m_resolvingTrackId != trackId) return;

  const int idx = indexOfItem(m_activeItemId);

  if (idx < 0 || m_items.at(idx).cancelled || m_items.at(idx).status == Cancelled) {
    m_activeItemId.clear();
    m_resolvingTrackId.clear();
    emit itemsChanged();
    emit stateChanged();
    QTimer::singleShot(0, this, &DownloadService::startNext);
    return;
  }

  finishItemWithError(m_items.at(idx).id,
                      message.isEmpty()
                          ? QCoreApplication::translate("YaMusic", "Не удалось получить ссылку на скачивание")
                          : message);
}

void DownloadService::downloadAudio(int itemIndex, const Track &track, const QString &url,
                                    const QString &codec) {
  if (itemIndex < 0 || itemIndex >= m_items.size()) return;

  Item &item = m_items[itemIndex];
  item.status = DownloadingAudio;
  item.progress = 0.0;

  emit itemsChanged();
  emit stateChanged();

  QNetworkRequest request{QUrl(url)};
  request.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kDownloadUserAgent));
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);

  QNetworkReply *reply = m_network->get(request);
  m_activeReply = reply;

  const QString itemId = item.id;

  connect(reply, &QNetworkReply::downloadProgress, this, [this, itemId](qint64 received,
                                                                       qint64 total) {
    const int idx = indexOfItem(itemId);
    if (idx < 0) return;

    Item &current = m_items[idx];
    if (current.cancelled || current.status != DownloadingAudio) return;
    if (total <= 0) return;

    const double next = qBound(0.0, double(received) / double(total) * 0.9, 0.9);

    if (next - current.progress < 0.01 && next < 0.9) return;

    current.progress = next;
    emit itemsChanged();
    emit stateChanged();
  });

  connect(reply, &QNetworkReply::finished, this, [this, reply, itemId, track, codec]() {
    handleAudioFinished(itemId, reply, track, codec);
  });
}

void DownloadService::handleAudioFinished(const QString &itemId, QNetworkReply *reply,
                                          const Track &track, const QString &codec) {
  reply->deleteLater();

  if (m_activeReply == reply) m_activeReply = nullptr;

  const int idx = indexOfItem(itemId);

  if (idx < 0) {
    if (m_activeItemId == itemId) {
      m_activeItemId.clear();
      m_resolvingTrackId.clear();
      QTimer::singleShot(0, this, &DownloadService::startNext);
    }
    return;
  }

  Item &item = m_items[idx];

  if (item.cancelled || item.status == Cancelled) {
    item.audioData.clear();
    item.progress = 0.0;
    if (m_activeItemId == itemId) {
      m_activeItemId.clear();
      m_resolvingTrackId.clear();
    }
    emit itemsChanged();
    emit stateChanged();
    QTimer::singleShot(0, this, &DownloadService::startNext);
    return;
  }

  if (reply->error() != QNetworkReply::NoError) {
    finishItemWithError(
        itemId,
        QCoreApplication::translate("YaMusic", "Ошибка скачивания: %1").arg(reply->errorString()));
    return;
  }

  const QByteArray data = reply->readAll();

  if (data.isEmpty()) {
    finishItemWithError(itemId, QCoreApplication::translate("YaMusic", "Получен пустой аудиофайл"));
    return;
  }

  item.audioData = data;
  item.progress = 0.95;
  (void)codec;

  emit itemsChanged();
  emit stateChanged();

  downloadCover(itemId, track);
}

void DownloadService::downloadCover(const QString &itemId, const Track &track) {
  const QString coverUrl = DownloadPaths::normalizeCoverUri(track.coverUri);

  if (coverUrl.isEmpty()) {
    writeTags(itemId, track, {}, QStringLiteral("image/jpeg"));
    return;
  }

  QNetworkRequest request{QUrl(coverUrl)};
  request.setHeader(QNetworkRequest::UserAgentHeader, QString::fromLatin1(kDownloadUserAgent));
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);

  QNetworkReply *reply = m_network->get(request);
  m_activeReply = reply;

  connect(reply, &QNetworkReply::finished, this,
          [this, reply, itemId, track]() { handleCoverFinished(itemId, reply, track); });
}

void DownloadService::handleCoverFinished(const QString &itemId, QNetworkReply *reply,
                                          const Track &track) {
  reply->deleteLater();

  if (m_activeReply == reply) m_activeReply = nullptr;

  const int idx = indexOfItem(itemId);

  if (idx < 0 || m_items.at(idx).cancelled || m_items.at(idx).status == Cancelled) {
    if (m_activeItemId == itemId) {
      m_activeItemId.clear();
      m_resolvingTrackId.clear();
    }
    emit itemsChanged();
    emit stateChanged();
    QTimer::singleShot(0, this, &DownloadService::startNext);
    return;
  }

  QByteArray cover = reply->error() == QNetworkReply::NoError ? reply->readAll() : QByteArray();

  if (!cover.isEmpty()) {
    QImage image;

    if (image.loadFromData(cover) && !image.isNull()) {
      QByteArray jpegData;
      QBuffer buffer(&jpegData);
      buffer.open(QIODevice::WriteOnly);
      image.save(&buffer, "JPG", 92);
      buffer.close();

      if (!jpegData.isEmpty()) {
        cover = jpegData;
      } else {
        cover.clear();
      }
    } else {
      cover.clear();
    }
  }

  writeTags(itemId, track, cover, QStringLiteral("image/jpeg"));
}

void DownloadService::writeTags(const QString &itemId, const Track &track,
                                const QByteArray &coverData, const QString &mime) {
  const int idx = indexOfItem(itemId);
  if (idx < 0 || m_items.at(idx).cancelled || m_items.at(idx).status == Cancelled) return;

  Item &item = m_items[idx];
  item.status = Processing;
  item.progress = 0.97;

  emit itemsChanged();
  emit stateChanged();

  const QString destPath =
      DownloadPaths::buildFilePath(m_downloadDirectory, m_layout, track, item.sourceTitle,
                                   item.codec);

  QDir().mkpath(QFileInfo(destPath).absolutePath());

  QTemporaryFile tmpFile(QFileInfo(destPath).absolutePath() +
                         QStringLiteral("/yamusic-dl-XXXXXX.") +
                         DownloadPaths::extensionForCodec(item.codec));

  if (!tmpFile.open()) {
    finishItemWithError(itemId,
                        QCoreApplication::translate("YaMusic", "Не удалось создать временный файл"));
    return;
  }

  tmpFile.write(item.audioData);
  tmpFile.flush();

  const QString tmpPath = tmpFile.fileName();
  tmpFile.close();

  QString artist;
  QString album;

  if (!track.artists.isEmpty()) artist = track.artists.first().name;
  if (!track.albums.isEmpty()) album = track.albums.first().title;

  const bool ok = TagWriter::writeTags(tmpPath, track.title, artist, album, 0, false,
                                       track.durationMs / 1000, coverData, mime);

  if (!ok) {
    QFile::remove(tmpPath);
    finishItemWithError(itemId,
                        QCoreApplication::translate("YaMusic", "Не удалось записать метаданные"));
    return;
  }

  QFile::remove(destPath);

  if (!QFile::rename(tmpPath, destPath)) {
    QFile::remove(tmpPath);
    finishItemWithError(itemId,
                        QCoreApplication::translate("YaMusic", "Не удалось сохранить файл"));
    return;
  }

  finishItemSuccess(itemId, destPath);
}

void DownloadService::finishItemSuccess(const QString &itemId, const QString &destPath) {
  const int idx = indexOfItem(itemId);

  if (idx >= 0) {
    Item &item = m_items[idx];
    item.status = Completed;
    item.progress = 1.0;
    item.filePath = destPath;
    item.error.clear();
    item.audioData.clear();

    if (!item.track.id.trimmed().isEmpty()) {
      m_downloadedPaths.insert(item.track.id.trimmed(), destPath);
      saveIndex();
    }
  }

  m_activeItemId.clear();
  m_resolvingTrackId.clear();
  m_activeReply = nullptr;

  emit itemsChanged();
  emit stateChanged();
  emit statusChanged(
      QCoreApplication::translate("YaMusic", "Трек сохранён: %1").arg(destPath));

  QTimer::singleShot(0, this, &DownloadService::startNext);
}

void DownloadService::finishItemWithError(const QString &itemId, const QString &message) {
  const int idx = indexOfItem(itemId);

  if (idx >= 0) {
    Item &item = m_items[idx];
    item.status = Failed;
    item.error = message;
    item.progress = 0.0;
    item.audioData.clear();
  }

  m_activeItemId.clear();
  m_resolvingTrackId.clear();
  m_activeReply = nullptr;

  emit itemsChanged();
  emit stateChanged();
  emit statusChanged(message);

  if (idx >= 0) QTimer::singleShot(0, this, &DownloadService::startNext);
}

bool DownloadService::hasDiskReserve(const QString &directory) const {
  const qint64 free = availableBytesFor(directory);
  if (free < 0) return true;

  const qint64 reserveBytes = static_cast<qint64>(reserveMb()) * 1024LL * 1024LL;
  return free - reserveBytes > 0;
}

QString DownloadService::offlineErrorMessage() const {
  return QCoreApplication::translate("YaMusic", "Нет подключения к сети");
}

void DownloadService::handleOnlineChanged() {
  if (m_connectivity == nullptr || !m_connectivity->isOnline()) return;

  const QString offline = offlineErrorMessage();
  bool changed = false;

  for (Item &item : m_items) {
    if (item.status == Queued && item.error == offline) {
      item.error.clear();
      changed = true;
    }
  }

  if (changed) emit itemsChanged();

  startNext();
}
