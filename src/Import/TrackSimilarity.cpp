#include "TrackSimilarity.h"

#include <QRegularExpression>
#include <QSet>
#include <QStringList>

namespace {

QStringList tokens(const QString &text) {
  return TrackSimilarity::normalize(text).split(QLatin1Char(' '), Qt::SkipEmptyParts);
}

// Доля общих слов от более длинного набора: 0..1.
double tokenOverlap(const QString &left, const QString &right) {
  const QStringList leftTokens = tokens(left);
  const QStringList rightTokens = tokens(right);

  if (leftTokens.isEmpty() || rightTokens.isEmpty()) return 0.0;

  const QSet<QString> leftSet(leftTokens.begin(), leftTokens.end());
  const QSet<QString> rightSet(rightTokens.begin(), rightTokens.end());

  int common = 0;

  for (const QString &token : leftSet) {
    if (rightSet.contains(token)) ++common;
  }

  const int largest = qMax(leftSet.size(), rightSet.size());

  return largest == 0 ? 0.0 : static_cast<double>(common) / largest;
}

QString candidateArtists(const Track &track) {
  QStringList names;

  for (const Artist &artist : track.artists) {
    if (!artist.name.trimmed().isEmpty()) names.append(artist.name);
  }

  return names.join(QStringLiteral(", "));
}

int durationScore(int importedMs, int candidateMs) {
  // Длительность неизвестна — не наказываем и не поощряем.
  if (importedMs <= 0 || candidateMs <= 0) return 5;

  const int diffMs = qAbs(importedMs - candidateMs);

  if (diffMs <= 3000) return 10;
  if (diffMs <= 8000) return 6;
  if (diffMs <= 15000) return 3;
  if (diffMs <= 30000) return 1;

  return 0;
}

} // namespace

QString TrackSimilarity::normalize(const QString &text) {
  QString result = text.toLower();

  result.replace(QChar(0x0451), QChar(0x0435));

  // «Song (Remastered 2011)» и «Song [Live]» — та же песня.
  static const QRegularExpression brackets(QStringLiteral("\\([^)]*\\)|\\[[^\\]]*\\]"));
  result.remove(brackets);

  // «feat.» и «при уч.» отделяют приглашённых исполнителей.
  static const QRegularExpression featuring(QStringLiteral("\\b(feat|ft|featuring)\\b.*$"));
  result.remove(featuring);

  QString cleaned;
  cleaned.reserve(result.size());

  for (const QChar c : result) {
    if (c.isLetterOrNumber()) {
      cleaned.append(c);
    } else if (c.isSpace() || c == QLatin1Char('-') || c == QLatin1Char('/')) {
      cleaned.append(QLatin1Char(' '));
    }
  }

  return cleaned.simplified();
}

int TrackSimilarity::score(const ImportedTrack &imported, const Track &candidate) {
  if (candidate.id.isEmpty() || !candidate.available) return 0;

  const double titleOverlap = tokenOverlap(imported.title, candidate.title);
  const double artistOverlap = tokenOverlap(imported.artist, candidateArtists(candidate));

  // Название весит больше: исполнителя в разных сервисах пишут по-разному
  // («Feat.», «&», транслитерация), а название обычно совпадает точнее.
  int result = qRound(titleOverlap * 60.0) + qRound(artistOverlap * 30.0) +
               durationScore(imported.durationMs, candidate.durationMs);

  // Полное совпадение названия и исполнителя не должно упираться в округление.
  if (titleOverlap >= 0.999 && artistOverlap >= 0.999) result = qMax(result, 95);

  return qBound(0, result, 100);
}
