#pragma once

#include "ImportPlaylistLink.h"

#include <QList>
#include <QString>

// Трек из внешнего плейлиста — то, что удалось прочитать со страницы сервиса.
// Полей ровно столько, сколько нужно для поиска в Яндекс Музыке.
struct ImportedTrack {
  QString title;
  QString artist;
  QString album;
  int durationMs = 0;
};

struct ImportedPlaylist {
  ImportPlaylistLink::Source source = ImportPlaylistLink::Source::Invalid;
  QString title;
  QList<ImportedTrack> tracks;
};
