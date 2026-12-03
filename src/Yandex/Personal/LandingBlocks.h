#pragma once

#include "../../Models/Track.h"

#include <QJsonArray>
#include <QList>
#include <QString>

// Чистые преобразования блоков лендинга: без сети и состояния сервиса,
// поэтому проверяются отдельными тестами.
namespace LandingBlocks {

// Тип секции на главной для типа блока из /landing/skeleton/main.
QString sectionType(const QString &blockType);

// NEW_RELEASES: релизы приходят объектом album, а исполнители — рядом,
// на уровне записи. Возвращает только альбомы с id и названием.
QList<Album> albumsFromNewReleases(const QJsonArray &entries);

} // namespace LandingBlocks
