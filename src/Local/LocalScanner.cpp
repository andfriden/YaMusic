#include "LocalScanner.h"

#include "../Models/Track.h"

#include <QCryptographicHash>
#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QImage>
#include <QJsonArray>
#include <QJsonValue>
#include <QSet>
#include <QUrl>

#include <taglib/attachedpictureframe.h>
#include <taglib/audioproperties.h>
#include <taglib/fileref.h>
#include <taglib/flacfile.h>
#include <taglib/flacpicture.h>
#include <taglib/id3v2tag.h>
#include <taglib/mp4coverart.h>
#include <taglib/mp4file.h>
#include <taglib/mp4item.h>
#include <taglib/mp4tag.h>
#include <taglib/mpegfile.h>
#include <taglib/opusfile.h>
#include <taglib/tag.h>
#include <taglib/vorbisfile.h>
#include <taglib/xiphcomment.h>

namespace {

constexpr int kIndexVersion = 1;
constexpr int kCoverJpegQuality = 88;

QString fromTagLib(const TagLib::String &value) {
  return QString::fromUtf8(value.toCString(true)).trimmed();
}

QByteArray byteVectorToArray(const TagLib::ByteVector &data) {
  if (data.isEmpty()) return {};

  return QByteArray(data.data(), static_cast<int>(data.size()));
}

// Обложка из XiphComment (Ogg Vorbis / Opus).
QByteArray coverFromXiph(TagLib::Ogg::XiphComment *comment) {
  if (comment == nullptr) return {};

  QByteArray fallback;
  const TagLib::List<TagLib::FLAC::Picture *> pictures = comment->pictureList();

  for (TagLib::FLAC::Picture *picture : pictures) {
    if (picture == nullptr) continue;

    const QByteArray data = byteVectorToArray(picture->data());
    if (data.isEmpty()) continue;

    if (picture->type() == TagLib::FLAC::Picture::FrontCover) return data;
    if (fallback.isEmpty()) fallback = data;
  }

  return fallback;
}

// Вложенная обложка файла: MP3 (ID3v2 APIC), FLAC (picture), MP4/M4A (covr),
// OGG Vorbis/Opus (METADATA_BLOCK_PICTURE). Предпочитаем FrontCover.
QByteArray extractCover(TagLib::File *file) {
  if (file == nullptr) return {};

  if (auto *mpeg = dynamic_cast<TagLib::MPEG::File *>(file)) {
    if (TagLib::ID3v2::Tag *id3 = mpeg->ID3v2Tag(false)) {
      QByteArray fallback;
      const TagLib::ID3v2::FrameList frames = id3->frameList("APIC");

      for (TagLib::ID3v2::Frame *frame : frames) {
        auto *picture = dynamic_cast<TagLib::ID3v2::AttachedPictureFrame *>(frame);
        if (picture == nullptr) continue;

        const QByteArray data = byteVectorToArray(picture->picture());
        if (data.isEmpty()) continue;

        if (picture->type() == TagLib::ID3v2::AttachedPictureFrame::FrontCover) return data;
        if (fallback.isEmpty()) fallback = data;
      }

      if (!fallback.isEmpty()) return fallback;
    }
  }

  if (auto *flac = dynamic_cast<TagLib::FLAC::File *>(file)) {
    QByteArray fallback;
    const TagLib::List<TagLib::FLAC::Picture *> pictures = flac->pictureList();

    for (TagLib::FLAC::Picture *picture : pictures) {
      if (picture == nullptr) continue;

      const QByteArray data = byteVectorToArray(picture->data());
      if (data.isEmpty()) continue;

      if (picture->type() == TagLib::FLAC::Picture::FrontCover) return data;
      if (fallback.isEmpty()) fallback = data;
    }

    if (!fallback.isEmpty()) return fallback;
  }

  if (auto *mp4 = dynamic_cast<TagLib::MP4::File *>(file)) {
    if (TagLib::MP4::Tag *tag = mp4->tag()) {
      const TagLib::MP4::CoverArtList covers = tag->item("covr").toCoverArtList();

      for (const TagLib::MP4::CoverArt &cover : covers) {
        const QByteArray data = byteVectorToArray(cover.data());
        if (!data.isEmpty()) return data;
      }
    }
  }

  if (auto *vorbis = dynamic_cast<TagLib::Ogg::Vorbis::File *>(file)) {
    const QByteArray cover = coverFromXiph(vorbis->tag());
    if (!cover.isEmpty()) return cover;
  }

  if (auto *opus = dynamic_cast<TagLib::Ogg::Opus::File *>(file)) {
    const QByteArray cover = coverFromXiph(opus->tag());
    if (!cover.isEmpty()) return cover;
  }

  return {};
}

} // namespace

QString LocalScanner::idForPath(const QString &filePath) {
  const QString absolute = QDir::cleanPath(QFileInfo(filePath).absoluteFilePath());
  const QByteArray hash = QCryptographicHash::hash(absolute.toUtf8(), QCryptographicHash::Sha1);
  return QStringLiteral("local-") + QString::fromLatin1(hash.toHex());
}

bool LocalScanner::isSupportedAudioFile(const QString &filePath) {
  static const QSet<QString> extensions = {
      QStringLiteral("mp3"),  QStringLiteral("flac"), QStringLiteral("ogg"),
      QStringLiteral("oga"),  QStringLiteral("opus"), QStringLiteral("m4a"),
      QStringLiteral("mp4"),  QStringLiteral("aac"),  QStringLiteral("wav"),
      QStringLiteral("wave"), QStringLiteral("aiff"), QStringLiteral("aif"),
      QStringLiteral("aifc"), QStringLiteral("wma"),  QStringLiteral("wv"),
      QStringLiteral("ape"),  QStringLiteral("mpc"),  QStringLiteral("spx"),
      QStringLiteral("tta"),  QStringLiteral("dsf"),  QStringLiteral("dff"),
  };

  const QString suffix = QFileInfo(filePath).suffix().toLower();
  return !suffix.isEmpty() && extensions.contains(suffix);
}

bool LocalScanner::readTrack(const QString &filePath, const QString &coverDirectory,
                             LocalTrackEntry *entry) {
  if (entry == nullptr || filePath.trimmed().isEmpty()) return false;

  const QFileInfo info(filePath);
  if (!info.isFile() || !info.isReadable() || info.size() <= 0) return false;

  try {
    TagLib::FileRef fileRef(filePath.toUtf8().constData());

    if (fileRef.isNull() || fileRef.file() == nullptr || fileRef.audioProperties() == nullptr) {
      return false;
    }

    LocalTrackEntry result;
    result.filePath = QDir::cleanPath(info.absoluteFilePath());
    result.id = idForPath(result.filePath);
    result.fileSize = info.size();
    result.modifiedMs = info.lastModified().toMSecsSinceEpoch();
    result.durationMs = fileRef.audioProperties()->lengthInMilliseconds();
    if (result.durationMs <= 0) {
      // TagLib иногда открывает мусорный файл как MPEG с нулевой
      // длительностью — такой файл не аудио и в индекс не попадает.
      return false;
    }

    if (TagLib::Tag *tag = fileRef.tag()) {
      result.title = fromTagLib(tag->title());
      result.artist = fromTagLib(tag->artist());
      result.album = fromTagLib(tag->album());
      result.genre = fromTagLib(tag->genre());
      result.year = tag->year();
      result.trackNumber = tag->track();
    }

    // Без тега название берём из имени файла, чтобы трек не был безымянным.
    if (result.title.isEmpty()) result.title = info.completeBaseName().trimmed();
    if (result.title.isEmpty()) result.title = info.fileName();

    if (!coverDirectory.isEmpty()) {
      const QByteArray coverBytes = extractCover(fileRef.file());

      if (!coverBytes.isEmpty()) {
        QImage image;

        if (image.loadFromData(coverBytes) && !image.isNull()) {
          QDir().mkpath(coverDirectory);

          const QString coverPath = coverDirectory + QLatin1Char('/') + result.id + ".jpg";

          if (image.save(coverPath, "JPG", kCoverJpegQuality)) {
            result.coverUri = QUrl::fromLocalFile(coverPath).toString();
          }
        }
      }
    }

    *entry = result;
    return true;
  } catch (...) {
    // Битый файл или неожиданное исключение TagLib: просто пропускаем.
    return false;
  }
}

LocalScanner::ScanOutcome LocalScanner::scan(const ScanOptions &options) {
  ScanOutcome outcome;
  QStringList files;
  QSet<QString> seenPaths;

  for (const QString &folder : options.folders) {
    const QString cleanFolder = QDir::cleanPath(QFileInfo(folder).absoluteFilePath());
    const QFileInfo folderInfo(cleanFolder);

    // Недоступный диск или удалённая папка — пропускаем, не роняем скан.
    if (!folderInfo.exists() || !folderInfo.isDir()) continue;

    QDirIterator it(cleanFolder, QDir::Files | QDir::Readable | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);

    while (it.hasNext()) {
      it.next();

      const QString path = QDir::cleanPath(it.fileInfo().absoluteFilePath());
      if (!isSupportedAudioFile(path)) continue;
      if (seenPaths.contains(path)) continue;

      seenPaths.insert(path);
      files.append(path);
    }
  }

  const int total = files.size();
  if (options.progress) options.progress(0, total, QString());

  int processed = 0;

  for (const QString &path : files) {
    if (options.isCancelled && options.isCancelled()) {
      outcome.cancelled = true;
      break;
    }

    const QFileInfo info(path);
    const qint64 size = info.size();
    const qint64 modified = info.lastModified().toMSecsSinceEpoch();
    bool reused = false;

    if (!options.force) {
      const auto old = options.previous.constFind(path);

      if (old != options.previous.constEnd() && old->fileSize == size &&
          old->modifiedMs == modified) {
        LocalTrackEntry entry = old.value();

        // Кэш обложек могли почистить — не показываем битую ссылку.
        if (!entry.coverUri.isEmpty() &&
            !QFileInfo::exists(QUrl(entry.coverUri).toLocalFile())) {
          entry.coverUri.clear();
        }

        outcome.entries.append(entry);
        reused = true;
      }
    }

    if (!reused) {
      LocalTrackEntry entry;

      if (readTrack(path, options.coverDirectory, &entry)) {
        outcome.entries.append(entry);
      } else {
        ++outcome.skippedFiles;
      }
    }

    ++processed;

    if (options.progress && (processed % 20 == 0 || processed == total)) {
      options.progress(processed, total, path);
    }
  }

  return outcome;
}

Track LocalScanner::entryToTrack(const LocalTrackEntry &entry) {
  Track track;
  track.id = entry.id;
  track.title = entry.title;
  track.durationMs = entry.durationMs;
  track.localPath = entry.filePath;
  track.coverUri = entry.coverUri;
  track.available = true;

  if (!entry.artist.trimmed().isEmpty()) {
    Artist artist;
    artist.name = entry.artist.trimmed();
    track.artists.append(artist);
  }

  if (!entry.album.trimmed().isEmpty()) {
    Album album;
    album.title = entry.album.trimmed();
    album.year = entry.year;
    track.albums.append(album);
  }

  return track;
}

QJsonObject LocalScanner::entriesToJson(const QList<LocalTrackEntry> &entries) {
  QJsonArray array;

  for (const LocalTrackEntry &entry : entries) {
    QJsonObject object;
    object.insert(QStringLiteral("id"), entry.id);
    object.insert(QStringLiteral("filePath"), entry.filePath);
    object.insert(QStringLiteral("title"), entry.title);
    object.insert(QStringLiteral("artist"), entry.artist);
    object.insert(QStringLiteral("album"), entry.album);
    object.insert(QStringLiteral("genre"), entry.genre);
    object.insert(QStringLiteral("year"), entry.year);
    object.insert(QStringLiteral("trackNumber"), entry.trackNumber);
    object.insert(QStringLiteral("durationMs"), entry.durationMs);
    object.insert(QStringLiteral("fileSize"), static_cast<double>(entry.fileSize));
    object.insert(QStringLiteral("modifiedMs"), static_cast<double>(entry.modifiedMs));
    object.insert(QStringLiteral("coverUri"), entry.coverUri);
    array.append(object);
  }

  QJsonObject root;
  root.insert(QStringLiteral("version"), kIndexVersion);
  root.insert(QStringLiteral("tracks"), array);
  return root;
}

QList<LocalTrackEntry> LocalScanner::entriesFromJson(const QJsonObject &object) {
  QList<LocalTrackEntry> entries;

  const int version = object.value(QStringLiteral("version")).toInt();
  if (version != kIndexVersion) return entries;

  const QJsonArray array = object.value(QStringLiteral("tracks")).toArray();

  for (const QJsonValue &value : array) {
    if (!value.isObject()) continue;

    const QJsonObject item = value.toObject();
    LocalTrackEntry entry;
    entry.id = item.value(QStringLiteral("id")).toString();
    entry.filePath = item.value(QStringLiteral("filePath")).toString();
    if (entry.id.isEmpty() || entry.filePath.isEmpty()) continue;

    entry.title = item.value(QStringLiteral("title")).toString();
    entry.artist = item.value(QStringLiteral("artist")).toString();
    entry.album = item.value(QStringLiteral("album")).toString();
    entry.genre = item.value(QStringLiteral("genre")).toString();
    entry.year = item.value(QStringLiteral("year")).toInt();
    entry.trackNumber = item.value(QStringLiteral("trackNumber")).toInt();
    entry.durationMs = item.value(QStringLiteral("durationMs")).toInt();
    entry.fileSize =
        static_cast<qint64>(item.value(QStringLiteral("fileSize")).toDouble());
    entry.modifiedMs =
        static_cast<qint64>(item.value(QStringLiteral("modifiedMs")).toDouble());
    entry.coverUri = item.value(QStringLiteral("coverUri")).toString();
    entries.append(entry);
  }

  return entries;
}
