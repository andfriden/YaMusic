#pragma once

#include <QString>

// Закреплённый элемент сайдбара: альбом, исполнитель, плейлист или станция.
struct PinItem {
  QString title;
  QString subtitle;
  QString coverUri;
  // album:ID, artist:ID, playlist:UID:KIND, station:SEED.
  QString target;
  bool round = false;
};
