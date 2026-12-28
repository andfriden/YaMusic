#pragma once

#include <QString>
#include <QStringList>

struct Track;

// Раскладка файлов загрузок и имена файлов. Вынесено отдельно, чтобы
// правила путей можно было проверить тестами без сети.
namespace DownloadPaths {

QString defaultLayout();
QStringList availableLayouts();

// Корневая папка загрузок по умолчанию: «Загрузки/YaMusic».
QString defaultDirectory();

QString extensionForCodec(const QString &codec);
QString sanitizeFileNamePart(const QString &part);
QString normalizeCoverUri(const QString &uri);

// layout: "flat" — всё в корень загрузок;
//         "artist_album" — <исполнитель>/<альбом>;
//         "album" — <альбом>;
//         "playlist" — <плейлист> (для скачивания плейлиста).
QString buildDirectory(const QString &baseDirectory, const QString &layout, const Track &track,
                       const QString &playlistTitle);

QString buildFilePath(const QString &baseDirectory, const QString &layout, const Track &track,
                      const QString &playlistTitle, const QString &codec);

} // namespace DownloadPaths
