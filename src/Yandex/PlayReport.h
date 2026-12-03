#pragma once

#include <QString>

// Один факт прослушивания для POST /plays — так его отправляет официальный
// клиент. В отличие от старого /play-audio здесь есть контекст: откуда играл
// трек, что было источником и в какой сессии ротора.
struct PlayReport {
  QString trackId;
  QString albumId;
  QString playlistId;
  QString uid;

  // Значения из официального клиента: desktop-album-album-default и т.п.
  QString from;
  // radio, album, artist, playlist, search или other.
  QString context;
  // id альбома/исполнителя/плейлиста либо сид станции.
  QString contextItem;

  // Только для волны и станций.
  QString radioSessionId;
  QString batchId;

  QString startTimestamp;
  QString addTracksToPlayerTime;

  // Устройство вывода на момент прослушивания: описание из Qt Multimedia.
  // Пустое — отчёт уйдёт с нейтральным значением.
  QString audioOutputName;
  QString audioOutputType;

  // finish, skip, back_skip, other_track.
  QString changeReason = QStringLiteral("other_track");

  double trackLengthSeconds = 0.0;
  double totalPlayedSeconds = 0.0;
  double endPositionSeconds = 0.0;

  bool seek = false;
  bool repeated = false;
};
