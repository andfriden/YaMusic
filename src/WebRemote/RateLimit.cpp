#include "RateLimit.h"

#include <QDateTime>

RateLimit::RateLimit(int maxRequests, int windowMs)
    : m_maxRequests(qMax(0, maxRequests)), m_windowMs(qMax(0, windowMs)) {}

bool RateLimit::allow(qint64 nowMs) {
  if (nowMs < 0) nowMs = QDateTime::currentMSecsSinceEpoch();
  if (m_maxRequests <= 0) return false;

  const qint64 cutoff = nowMs - m_windowMs;
  while (!m_times.isEmpty() && m_times.first() <= cutoff) {
    m_times.removeFirst();
  }
  if (m_times.size() >= m_maxRequests) return false;

  m_times.append(nowMs);
  return true;
}

void RateLimit::reset() {
  m_times.clear();
}

int RateLimit::maxRequests() const {
  return m_maxRequests;
}

int RateLimit::windowMs() const {
  return m_windowMs;
}
