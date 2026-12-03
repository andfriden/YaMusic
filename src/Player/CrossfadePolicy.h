#pragma once

#include <QtGlobal>

namespace Playback {

// Запас на сеть перед началом перехода: поток следующего трека
// запрашивается заранее, чтобы к началу затухания он уже отдавал звук.
inline constexpr int kCrossfadeLeadMs = 4000;

// Короткий трек не сшиваем: переход занял бы половину песни.
inline bool isCrossfadePossible(qint64 durationMs, int fadeMs) {
  return fadeMs > 0 && durationMs > qint64(fadeMs) + 2000;
}

// Пора запрашивать поток следующего трека: с запасом на сеть.
inline bool isCrossfadePrepareDue(qint64 positionMs, qint64 durationMs, int fadeMs) {
  if (durationMs <= 0 || fadeMs <= 0 || positionMs < 0) return false;

  return positionMs >= durationMs - fadeMs - kCrossfadeLeadMs;
}

// Пора начинать затухание: осталось ровно fadeMs.
inline bool isCrossfadeStartDue(qint64 positionMs, qint64 durationMs, int fadeMs) {
  if (durationMs <= 0 || fadeMs <= 0 || positionMs < 0) return false;

  return positionMs >= durationMs - fadeMs;
}

} // namespace Playback
