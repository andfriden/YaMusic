#pragma once

#include "../Models/Track.h"
#include "../Yandex/PlayReport.h"

#include <QString>
#include <functional>
#include <optional>

// Отчёт о прослушивании: состояние одного прослушивания (время старта,
// повтор, уже отправлен ли отчёт) и заполнение PlayReport по контексту
// источника. Сеть не трогает — готовый отчёт отдаёт вызывающему.
class PlaybackReporter {
public:
  void setUidProvider(const std::function<QString()> &provider);

  // Новое прослушивание: новый старт и сброс отметки об отправке.
  void begin();

  // Сброс перед переключением трека без начала нового прослушивания.
  void reset();

  // Отчёт, если его пора отправлять; иначе nullopt.
  std::optional<PlayReport> build(const Track &track, const QString &reason,
                                  const QString &sourceType, const QString &sourceId,
                                  qint64 positionMs, qint64 durationMs,
                                  const QString &audioOutputName);

private:
  std::function<QString()> m_uidProvider;
  bool m_submitted = false;
  QString m_startTimestamp;
  QString m_addTime;
  bool m_repeated = false;
};
