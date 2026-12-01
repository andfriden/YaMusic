#include "ImportPageParser.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonValue>
#include <QRegularExpression>
#include <QStringList>
#include <functional>

namespace {

QByteArray extractScript(const QByteArray &html, const QString &id) {
  const QRegularExpression pattern(
      QStringLiteral("<script[^>]*id=\"%1\"[^>]*>(.*?)</script>").arg(id),
      QRegularExpression::DotMatchesEverythingOption);
  const QRegularExpressionMatch match = pattern.match(QString::fromUtf8(html));

  if (!match.hasMatch()) return {};

  return match.captured(1).toUtf8();
}

bool toDocument(const QByteArray &data, QJsonDocument &document) {
  if (data.isEmpty()) return false;

  QJsonParseError error;
  document = QJsonDocument::fromJson(data, &error);
  return error.error == QJsonParseError::NoError;
}

// Ищет в JSON первое значение по ключу. Ключи вроде trackList переезжают
// между версиями страницы, поэтому жёсткий путь не задаём.
QJsonValue findByKey(const QJsonValue &value, const QString &key) {
  if (value.isObject()) {
    const QJsonObject object = value.toObject();

    if (object.contains(key)) return object.value(key);

    for (const QJsonValue &child : object) {
      const QJsonValue found = findByKey(child, key);

      if (!found.isUndefined()) return found;
    }
  } else if (value.isArray()) {
    for (const QJsonValue &child : value.toArray()) {
      const QJsonValue found = findByKey(child, key);

      if (!found.isUndefined()) return found;
    }
  }

  return QJsonValue(QJsonValue::Undefined);
}

// Ищет закрывающую кавычку JS-строки, пропуская экранированные (\').
int findJsQuoteEnd(const QString &text, int from) {
  for (int i = from; i < text.size(); ++i) {
    if (text.at(i) != QLatin1Char('\'')) continue;

    int backslashes = 0;

    for (int j = i - 1; j >= from && text.at(j) == QLatin1Char('\\'); --j) ++backslashes;

    if (backslashes % 2 == 0) return i;
  }

  return -1;
}

int parseClockDuration(const QString &text) {
  const QStringList parts = text.split(QLatin1Char(':'));

  if (parts.size() < 2 || parts.size() > 3) return 0;

  int seconds = 0;

  for (const QString &part : parts) {
    bool ok = false;
    const int value = part.trimmed().toInt(&ok);

    if (!ok) return 0;

    seconds = seconds * 60 + value;
  }

  return seconds * 1000;
}

QString htmlTitle(const QByteArray &html) {
  const QRegularExpression og(
      QStringLiteral("<meta[^>]*property=\"og:title\"[^>]*content=\"([^\"]*)\""),
      QRegularExpression::CaseInsensitiveOption);
  const QString decoded = QString::fromUtf8(html);
  const QRegularExpressionMatch ogMatch = og.match(decoded);

  if (ogMatch.hasMatch()) return ogMatch.captured(1).trimmed();

  const QRegularExpression title(QStringLiteral("<title[^>]*>(.*?)</title>"),
                                 QRegularExpression::DotMatchesEverythingOption |
                                     QRegularExpression::CaseInsensitiveOption);
  const QRegularExpressionMatch titleMatch = title.match(decoded);

  return titleMatch.hasMatch() ? titleMatch.captured(1).trimmed() : QString();
}

} // namespace

bool ImportPageParser::parseSpotify(const QByteArray &html, ImportedPlaylist &playlist) {
  QJsonDocument document;

  if (!toDocument(extractScript(html, QStringLiteral("__NEXT_DATA__")), document)) {
    return false;
  }

  const QJsonValue trackList = findByKey(document.object(), QStringLiteral("trackList"));

  if (!trackList.isArray()) return false;

  ImportedPlaylist result;
  result.source = ImportPlaylistLink::Source::Spotify;

  for (const QJsonValue &value : trackList.toArray()) {
    const QJsonObject object = value.toObject();

    ImportedTrack track;
    track.title = object.value(QStringLiteral("title")).toString().trimmed();
    track.artist = object.value(QStringLiteral("subtitle")).toString().trimmed();

    // В части ответов артисты приходят массивом.
    if (track.artist.isEmpty()) {
      QStringList artists;

      for (const QJsonValue &artistValue : object.value(QStringLiteral("artists")).toArray()) {
        const QString name =
            artistValue.isString()
                ? artistValue.toString()
                : artistValue.toObject().value(QStringLiteral("name")).toString();

        if (!name.trimmed().isEmpty()) artists.append(name.trimmed());
      }

      track.artist = artists.join(QStringLiteral(", "));
    }

    track.durationMs = object.value(QStringLiteral("duration")).toInt();

    if (track.title.isEmpty()) continue;

    result.tracks.append(track);
  }

  if (result.tracks.isEmpty()) return false;

  result.title = htmlTitle(html);
  playlist = result;
  return true;
}

bool ImportPageParser::spotifyUnavailableInRegion(const QByteArray &html) {
  QJsonDocument document;

  if (!toDocument(extractScript(html, QStringLiteral("__NEXT_DATA__")), document)) {
    return false;
  }

  const QJsonValue pageProps =
      findByKey(document.object(), QStringLiteral("pageProps"));

  if (!pageProps.isObject()) return false;

  return pageProps.toObject().value(QStringLiteral("status")).toInt() == 451;
}

bool ImportPageParser::parseAppleMusic(const QByteArray &html, ImportedPlaylist &playlist) {
  QJsonDocument document;

  if (!toDocument(extractScript(html, QStringLiteral("serialized-server-data")), document)) {
    return false;
  }

  // Данные страницы лежат в data[0].data; в старых версиях — сразу в корне,
  // а сам документ бывает и массивом с одним элементом.
  QJsonObject page = document.object();

  if (document.isArray()) {
    page = document.array().first().toObject();
  }

  const QJsonArray data = page.value(QStringLiteral("data")).toArray();

  if (!data.isEmpty()) {
    const QJsonObject first = data.first().toObject();

    if (first.contains(QStringLiteral("data"))) {
      page = first.value(QStringLiteral("data")).toObject();
    }
  }

  const QJsonArray sections = page.value(QStringLiteral("sections")).toArray();

  if (sections.isEmpty()) return false;

  ImportedPlaylist result;
  result.source = ImportPlaylistLink::Source::AppleMusic;

  for (const QJsonValue &sectionValue : sections) {
    const QJsonObject section = sectionValue.toObject();
    const QString kind = section.value(QStringLiteral("itemKind")).toString();
    const QJsonArray items = section.value(QStringLiteral("items")).toArray();

    if (kind == QStringLiteral("containerDetailHeaderLockup") && !items.isEmpty()) {
      result.title =
          items.first().toObject().value(QStringLiteral("title")).toString().trimmed();
      continue;
    }

    if (kind != QStringLiteral("trackLockup")) continue;

    for (const QJsonValue &itemValue : items) {
      const QJsonObject item = itemValue.toObject();

      ImportedTrack track;
      track.title = item.value(QStringLiteral("title")).toString().trimmed();
      track.artist = item.value(QStringLiteral("artistName")).toString().trimmed();
      track.durationMs = item.value(QStringLiteral("duration")).toInt();

      const QJsonArray albums = item.value(QStringLiteral("tertiaryLinks")).toArray();

      if (!albums.isEmpty()) {
        track.album =
            albums.first().toObject().value(QStringLiteral("title")).toString().trimmed();
      }

      if (track.title.isEmpty()) continue;

      result.tracks.append(track);
    }
  }

  if (result.tracks.isEmpty()) return false;

  if (result.title.isEmpty()) result.title = htmlTitle(html);

  playlist = result;
  return true;
}

bool ImportPageParser::parseYouTubeMusic(const QByteArray &html, ImportedPlaylist &playlist) {
  // YouTube Music отдаёт JSON не одним документом, а набором вызовов
  // initialData.push({path, params, data}), где data — строка с экранированным
  // JSON (\x7b вместо {, \' вместо ').
  //
  // Регулярка находит только начало этой строки: сам JSON бывает в сотни
  // килобайт, и жадная группа на нём не доходит до закрывающей кавычки.
  static const QRegularExpression pushPattern(QStringLiteral(
      "initialData\\.push\\(\\{path: '([^']*)', params: JSON\\.parse\\('"
      "(?:[^'\\\\]|\\\\.)*'\\), data: '"));

  const QString decoded = QString::fromUtf8(html);
  QRegularExpressionMatchIterator it = pushPattern.globalMatch(decoded);

  ImportedPlaylist result;
  result.source = ImportPlaylistLink::Source::YouTube;

  const auto columnParts = [](const QJsonValue &column, bool navigableOnly) {
    const QJsonArray runs =
        column.toObject()
            .value(QStringLiteral("musicResponsiveListItemFlexColumnRenderer"))
            .toObject()
            .value(QStringLiteral("text"))
            .toObject()
            .value(QStringLiteral("runs"))
            .toArray();

    QStringList parts;

    for (const QJsonValue &runValue : runs) {
      const QJsonObject run = runValue.toObject();

      if (navigableOnly && !run.contains(QStringLiteral("navigationEndpoint"))) continue;

      const QString text = run.value(QStringLiteral("text")).toString().trimmed();

      if (!text.isEmpty()) parts.append(text);
    }

    return parts;
  };

  const auto clockOf = [](const QJsonObject &row) {
    const QJsonArray fixed = row.value(QStringLiteral("fixedColumns")).toArray();

    if (fixed.isEmpty()) return 0;

    const QString text = fixed.first()
                             .toObject()
                             .value(QStringLiteral("musicResponsiveListItemFixedColumnRenderer"))
                             .toObject()
                             .value(QStringLiteral("text"))
                             .toObject()
                             .value(QStringLiteral("runs"))
                             .toArray()
                             .first()
                             .toObject()
                             .value(QStringLiteral("text"))
                             .toString();

    return parseClockDuration(text);
  };

  std::function<void(const QJsonValue &)> collect = [&](const QJsonValue &value) {
    if (value.isObject()) {
      const QJsonObject object = value.toObject();

      if (object.contains(QStringLiteral("musicResponsiveListItemRenderer"))) {
        const QJsonObject row =
            object.value(QStringLiteral("musicResponsiveListItemRenderer")).toObject();
        const QJsonArray columns = row.value(QStringLiteral("flexColumns")).toArray();

        ImportedTrack track;

        if (!columns.isEmpty()) {
          QStringList title = columnParts(columns.first(), true);

          if (title.isEmpty()) title = columnParts(columns.first(), false);

          track.title = title.join(QString());
        }

        if (columns.size() > 1) {
          QStringList artists = columnParts(columns.at(1), true);

          if (artists.isEmpty()) artists = columnParts(columns.at(1), false);

          track.artist = artists.join(QStringLiteral(", "));
        }

        track.durationMs = clockOf(row);

        // Строки без длительности — заголовки разделов, а не треки.
        if (!track.title.isEmpty() && track.durationMs > 0) result.tracks.append(track);
      }

      for (const QJsonValue &child : object) collect(child);
    } else if (value.isArray()) {
      for (const QJsonValue &child : value.toArray()) collect(child);
    }
  };

  while (it.hasNext()) {
    const QRegularExpressionMatch match = it.next();
    const int dataStart = match.capturedEnd();
    const int closing = findJsQuoteEnd(decoded, dataStart);

    if (closing < 0) continue;

    const QString escaped = decoded.mid(dataStart, closing - dataStart);

    QByteArray bytes;
    bytes.reserve(escaped.size());

    for (int i = 0; i < escaped.size(); ++i) {
      const QChar c = escaped.at(i);

      if (c == QLatin1Char('\\') && i + 1 < escaped.size()) {
        const QChar next = escaped.at(i + 1);

        if (next == QLatin1Char('x') && i + 3 < escaped.size()) {
          bool ok = false;
          const int value = QStringView(escaped).mid(i + 2, 2).toInt(&ok, 16);

          if (ok) {
            bytes.append(static_cast<char>(value));
            i += 3;
            continue;
          }
        }

        if (next == QLatin1Char('\\') || next == QLatin1Char('\'') || next == QLatin1Char('"')) {
          bytes.append(next.toLatin1());
          ++i;
          continue;
        }
      }

      bytes.append(c.toLatin1());
    }

    QJsonDocument document;

    if (!toDocument(bytes, document)) continue;

    if (result.title.isEmpty()) {
      const QJsonValue microformat =
          findByKey(document.object(), QStringLiteral("microformatDataRenderer"));

      if (microformat.isObject()) {
        result.title =
            microformat.toObject().value(QStringLiteral("title")).toString().trimmed();
      }
    }

    collect(document.object());
  }

  if (result.tracks.isEmpty()) return false;

  if (result.title.isEmpty()) result.title = htmlTitle(html);

  playlist = result;
  return true;
}
