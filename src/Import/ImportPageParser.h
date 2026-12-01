#pragma once

#include "ImportedPlaylist.h"

#include <QByteArray>

// Разбор HTML-страниц сервисов. Чистые функции без сети: их можно проверить
// на сохранённых страницах, не обращаясь к Spotify, Apple и YouTube.
//
// Каждый сервис отдаёт список треков внутри JSON, вложенного в <script>:
//   Spotify     — <script id="__NEXT_DATA__">;
//   Apple Music — <script id="serialized-server-data">;
//   YouTube     — YTMUSIC_INITIAL_DATA, набор initialData.push({..., data: '…'}).
// Разметка меняется, поэтому разбор опирается на устойчивые имена полей,
// а при их отсутствии возвращает false — вызывающий код покажет ошибку,
// а не пустой плейлист.
namespace ImportPageParser {

bool parseSpotify(const QByteArray &html, ImportedPlaylist &playlist);

// Страница Spotify открылась, но сервис не отдаёт плейлист в этом регионе
// (в __NEXT_DATA__ приходит status: 451). Нужно, чтобы вместо общего
// «страница изменилась» пользователь увидел настоящую причину.
bool spotifyUnavailableInRegion(const QByteArray &html);
bool parseAppleMusic(const QByteArray &html, ImportedPlaylist &playlist);
bool parseYouTubeMusic(const QByteArray &html, ImportedPlaylist &playlist);

} // namespace ImportPageParser
