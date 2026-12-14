#pragma once

#include <QByteArray>
#include <QList>

#include <optional>

namespace Playback {

// Выбранное устройство, если оно есть в списке; иначе системное
// (пусто — устройств нет).
inline QByteArray resolveAudioOutputId(const QByteArray &selectedId, const QByteArray &defaultId,
                                       const QList<QByteArray> &availableIds) {
  if (!selectedId.isEmpty() && availableIds.contains(selectedId)) return selectedId;

  return defaultId;
}

// Устройство, на которое нужно перейти, или nullopt — если менять нечего.
// currentId — устройство текущего выхода (пусто, если на момент старта
// устройств не было); targetId — желаемое устройство (пусто — устройств нет).
inline std::optional<QByteArray> audioOutputIdToFollow(const QByteArray &currentId,
                                                       const QByteArray &targetId) {
  if (targetId.isEmpty() || currentId == targetId) return std::nullopt;

  return targetId;
}

} // namespace Playback
