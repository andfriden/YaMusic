#pragma once

#include "../Models/Track.h"
#include "ImportedPlaylist.h"

#include <QString>

// Насколько найденный в Яндекс Музыке трек похож на трек внешнего плейлиста.
// Сравнение строк вынесено из сетевого кода, чтобы его можно было проверить
// тестами на парах «внешний трек — кандидат из поиска».
namespace TrackSimilarity {

// 0..100. Учитывает название, исполнителей и длительность.
int score(const ImportedTrack &imported, const Track &candidate);

// Ниже порога трек считается ненайденным: лучше пропустить, чем добавить
// в плейлист чужую песню.
constexpr int ConfidentScore = 70;

// Нормализация для сравнения: регистр, ё → е, пунктуация, содержимое скобок.
QString normalize(const QString &text);

} // namespace TrackSimilarity
