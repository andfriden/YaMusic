#pragma once

#include <QByteArray>

#include <optional>

namespace Playback {

// Устройство, на которое нужно перейти, или nullopt — если менять нечего.
// currentId — устройство текущего выхода (пусто, если на момент старта
// устройств не было); defaultId — устройство по умолчанию (пусто — устройств нет).
inline std::optional<QByteArray> audioOutputIdToFollow(const QByteArray &currentId,
                                                       const QByteArray &defaultId) {
  if (defaultId.isEmpty() || currentId == defaultId) return std::nullopt;

  return defaultId;
}

} // namespace Playback
