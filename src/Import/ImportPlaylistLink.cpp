#include "ImportPlaylistLink.h"

#include <QRegularExpression>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>

namespace {

bool hasHostSuffix(const QString &host, const QString &suffix) {
  return host == suffix || host.endsWith(QLatin1Char('.') + suffix);
}

bool isSpotifyHost(const QString &host) {
  return hasHostSuffix(host, QStringLiteral("spotify.com"));
}

bool isAppleHost(const QString &host) {
  return host == QStringLiteral("music.apple.com") || host == QStringLiteral("itunes.apple.com");
}

bool isYoutubeHost(const QString &host) {
  return hasHostSuffix(host, QStringLiteral("youtube.com")) ||
         hasHostSuffix(host, QStringLiteral("youtu.be"));
}

bool looksLikeSpotifyId(const QString &value) {
  static const QRegularExpression kId(QStringLiteral("^[A-Za-z0-9]{16,40}$"));
  return kId.match(value).hasMatch();
}

bool looksLikeAppleId(const QString &value) {
  static const QRegularExpression kId(QStringLiteral("^pl\\.[A-Za-z0-9._-]{8,64}$"));
  return kId.match(value).hasMatch();
}

bool looksLikeYoutubeListId(const QString &value) {
  static const QRegularExpression kId(QStringLiteral("^[A-Za-z0-9_-]{10,80}$"));
  return kId.match(value).hasMatch();
}

QString spotifyRequestUrl(const QString &id) {
  // Embed-страница отдаёт метаданные плейлиста в HTML, без плеера и лишних
  // запросов; обычная страница для этого требует исполнения JS.
  return QStringLiteral("https://open.spotify.com/embed/playlist/%1").arg(id);
}

QString youtubeRequestUrl(const QString &listId) {
  // music.youtube.com отдаёт список треков вместе с HTML, а www.youtube.com
  // подгружает его отдельными запросами.
  return QStringLiteral("https://music.youtube.com/playlist?list=%1").arg(listId);
}

} // namespace

ImportPlaylistLink ImportPlaylistLink::parse(const QString &text) {
  ImportPlaylistLink link;

  const QString trimmed = text.trimmed();
  if (trimmed.isEmpty()) return link;

  // Из буфера обмена часто приходит ссылка без схемы.
  const QUrl url = QUrl::fromUserInput(trimmed);
  if (!url.isValid()) return link;

  const QString host = url.host().toLower();
  if (host.isEmpty()) return link;

  QStringList segments = url.path().split(QLatin1Char('/'), Qt::SkipEmptyParts);

  if (isSpotifyHost(host)) {
    // open.spotify.com/intl-ru/embed/playlist/<id>
    while (!segments.isEmpty() &&
           (segments.first().startsWith(QStringLiteral("intl-")) ||
            segments.first() == QStringLiteral("embed"))) {
      segments.removeFirst();
    }

    const int index = segments.indexOf(QStringLiteral("playlist"));

    if (index < 0 || index + 1 >= segments.size()) return link;

    const QString id = segments.at(index + 1);

    if (!looksLikeSpotifyId(id)) return link;

    link.source = Source::Spotify;
    link.id = id;
    link.requestUrl = spotifyRequestUrl(id);
    return link;
  }

  if (isAppleHost(host)) {
    // music.apple.com/<cc>/playlist/<slug>/<pl.…>
    QString country;

    if (!segments.isEmpty() && segments.first().size() == 2 &&
        segments.first() != QStringLiteral("playlist")) {
      country = segments.takeFirst().toLower();
    }

    if (segments.size() < 3) return link;
    if (segments.first() != QStringLiteral("playlist")) return link;

    const QString slug = segments.at(1);
    const QString id = segments.at(2);

    if (slug.isEmpty() || !looksLikeAppleId(id)) return link;

    if (country.isEmpty()) country = QStringLiteral("us");

    link.source = Source::AppleMusic;
    link.id = id;
    link.requestUrl =
        QStringLiteral("https://music.apple.com/%1/playlist/%2/%3")
            .arg(country, QString::fromLatin1(QUrl::toPercentEncoding(slug)), id);
    return link;
  }

  if (isYoutubeHost(host)) {
    // www.youtube.com/watch?v=…&list=… и music.youtube.com/playlist?list=…
    const QString listId = QUrlQuery(url).queryItemValue(QStringLiteral("list"));

    if (!looksLikeYoutubeListId(listId)) return link;

    link.source = Source::YouTube;
    link.id = listId;
    link.requestUrl = youtubeRequestUrl(listId);
    return link;
  }

  return link;
}
