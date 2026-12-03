#pragma once

#include "../../Models/Track.h"

#include <QString>

// Разбор LRC: [mm:ss.xx] строка. Полный текст без таймингов попадает
// в fullText, строки с временем — в lines.
namespace Lyrics {

TrackSupplementary parseLrc(const QString &lrcText);

} // namespace Lyrics
