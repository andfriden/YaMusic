#pragma once

#include <QString>

// Разобранная ссылка на плейлист внешнего сервиса.
//
// Понимает:
//   https://open.spotify.com/playlist/<id>            (+ /intl-xx/, /embed/)
//   https://music.apple.com/<cc>/playlist/<slug>/<pl.…>
//   https://music.youtube.com/playlist?list=<id>
//   https://www.youtube.com/playlist?list=<id>        (+ ссылка на видео с list=)
//
// Схема, query-параметры и завершающий слэш не важны. requestUrl — адрес
// страницы, с которой читаются треки: для YouTube это music.youtube.com,
// потому что там разметка плейлиста отдаётся вместе с HTML.
struct ImportPlaylistLink {
  enum class Source { Invalid, Spotify, AppleMusic, YouTube };

  Source source = Source::Invalid;
  QString id;
  QString requestUrl;

  static ImportPlaylistLink parse(const QString &text);
};
