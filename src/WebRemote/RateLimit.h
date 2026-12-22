#pragma once

#include <QList>
#include <QtGlobal>

class RateLimit {
public:
  RateLimit(int maxRequests, int windowMs);

  // true — запрос разрешён и записан; false — лимит исчерпан.
  bool allow(qint64 nowMs = -1);
  void reset();
  int maxRequests() const;
  int windowMs() const;

private:
  int m_maxRequests = 0;
  qint64 m_windowMs = 0;
  QList<qint64> m_times;
};
