#pragma once

#include "../../Models/Track.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QString>

struct PersonalLandingItem;
struct PersonalLandingSection;
struct PersonalPlaylist;
struct Podcast;

// Чистые преобразования блоков лендинга: без сети и состояния сервиса,
// поэтому проверяются отдельными тестами.
namespace LandingBlocks {

// Тип секции на главной для типа блока из /landing/skeleton/main.
QString sectionType(const QString &blockType);

// NEW_RELEASES: релизы приходят объектом album, а исполнители — рядом,
// на уровне записи. Возвращает только альбомы с id и названием.
QList<Album> albumsFromNewReleases(const QJsonArray &entries);

// Разбор ответов лендинга: элемент, секция, плейлист, подкаст.
PersonalLandingItem parseItem(const QJsonObject &object);
PersonalLandingSection parseSection(const QJsonObject &object);
PersonalPlaylist parsePersonalPlaylist(const PersonalLandingItem &item);
Podcast parsePodcast(const QJsonObject &object);

// LIKES_AND_HISTORY: секция «Ваша музыка» с карточками «Мне нравится» и
// «История». У них нет uid/kind, переход разводится по id.
PersonalLandingSection likesAndHistorySection(const QString &blockId,
                                              const QJsonObject &payload);

} // namespace LandingBlocks
