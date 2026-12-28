#include "DownloadPaths.h"

#include "../Models/Track.h"

#include <QDir>
#include <QStandardPaths>
#include <QUrl>

namespace {

QString artistName(const Track &track) {
  return track.artists.isEmpty() ? QString() : track.artists.first().name.trimmed();
}

QString albumTitle(const Track &track) {
  return track.albums.isEmpty() ? QString() : track.albums.first().title.trimmed();
}

} // namespace

QString DownloadPaths::defaultLayout() {
  return QStringLiteral("flat");
}

QString DownloadPaths::defaultDirectory() {
  QString downloads = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation).trimmed();
  if (downloads.isEmpty()) downloads = QDir::homePath();
  return QDir::cleanPath(QDir(downloads).filePath(QStringLiteral("YaMusic")));
}

QStringList DownloadPaths::availableLayouts() {
  return {QStringLiteral("flat"), QStringLiteral("artist_album"), QStringLiteral("album"),
          QStringLiteral("playlist")};
}

QString DownloadPaths::extensionForCodec(const QString &codec) {
  const QString normalized = codec.trimmed().toLower();

  if (normalized == QLatin1String("mp3")) return QStringLiteral("mp3");
  if (normalized == QLatin1String("aac") || normalized == QLatin1String("he-aac") ||
      normalized == QLatin1String("m4a")) {
    return QStringLiteral("m4a");
  }
  if (normalized == QLatin1String("flac")) return QStringLiteral("flac");
  if (normalized == QLatin1String("ogg") || normalized == QLatin1String("opus")) {
    return QStringLiteral("ogg");
  }

  return QStringLiteral("mp3");
}

QString DownloadPaths::sanitizeFileNamePart(const QString &part) {
  QString result = part.trimmed();

  for (QChar &c : result) {
    if (c == QLatin1Char('/') || c == QLatin1Char('\\') || c == QLatin1Char(':') ||
        c == QLatin1Char('*') || c == QLatin1Char('?') || c == QLatin1Char('"') ||
        c == QLatin1Char('<') || c == QLatin1Char('>') || c == QLatin1Char('|') ||
        c == QLatin1Char('\n') || c == QLatin1Char('\r') || c == QLatin1Char('\t')) {
      c = QLatin1Char(' ');
    }
  }

  while (result.contains(QStringLiteral("  "))) {
    result.replace(QStringLiteral("  "), QStringLiteral(" "));
  }

  result = result.trimmed();

  // Точка в конце имени файла недопустима в Windows.
  while (result.endsWith(QLatin1Char('.'))) result.chop(1);
  result = result.trimmed();

  return result;
}

QString DownloadPaths::normalizeCoverUri(const QString &uri) {
  if (uri.isEmpty()) return {};

  QString result = QUrl::fromPercentEncoding(uri.toUtf8());
  result = result.trimmed();
  result.replace(QStringLiteral("%%"), QStringLiteral("1000x1000"));
  result.replace(QStringLiteral("%25%25"), QStringLiteral("1000x1000"));

  if (result.startsWith(QStringLiteral("file://"))) return result;

  if (!result.contains(QStringLiteral("://"))) {
    result.prepend(QStringLiteral("https://"));
  }

  return result;
}

QString DownloadPaths::buildDirectory(const QString &baseDirectory, const QString &layout,
                                      const Track &track, const QString &playlistTitle) {
  QString result = QDir(baseDirectory).absolutePath();
  const QString normalized = layout.trimmed().toLower();

  auto appendPart = [&result](const QString &part) {
    const QString sanitized = sanitizeFileNamePart(part);
    if (sanitized.isEmpty()) return;
    result += QLatin1Char('/') + sanitized;
  };

  if (normalized == QLatin1String("artist_album")) {
    appendPart(artistName(track));
    appendPart(albumTitle(track));
  } else if (normalized == QLatin1String("album")) {
    appendPart(albumTitle(track));
  } else if (normalized == QLatin1String("playlist")) {
    appendPart(playlistTitle);
  }

  return QDir::cleanPath(result);
}

QString DownloadPaths::buildFilePath(const QString &baseDirectory, const QString &layout,
                                     const Track &track, const QString &playlistTitle,
                                     const QString &codec) {
  const QString directory = buildDirectory(baseDirectory, layout, track, playlistTitle);
  const QString artist = sanitizeFileNamePart(artistName(track));
  const QString title = sanitizeFileNamePart(track.title.isEmpty() ? QStringLiteral("track")
                                                                   : track.title);

  QString fileName = title;
  if (!artist.isEmpty()) {
    fileName = artist + QStringLiteral(" - ") + title;
  }

  return directory + QLatin1Char('/') + fileName + QLatin1Char('.') +
         extensionForCodec(codec);
}
