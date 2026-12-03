#include "LyricsParser.h"

#include <QRegularExpression>
#include <QStringList>

TrackSupplementary Lyrics::parseLrc(const QString &lrcText) {
  TrackSupplementary out;

  const QStringList rawLines = lrcText.split('\n');

  QStringList plainLines;

  // [mm:ss.xx] или [mm:ss.xxx]
  static const QRegularExpression timeRe(
      "^\\[(\\d{1,2}):(\\d{1,2})(?:\\.(\\d{1,3}))?\\]\\s*(.*)$");

  for (const QString &rawLine : rawLines) {
    const QString line = rawLine.trimmed();

    if (line.isEmpty()) continue;

    const QRegularExpressionMatch match = timeRe.match(line);

    if (!match.hasMatch()) {
      if (!line.startsWith('[')) {
        plainLines.append(line);
      }

      continue;
    }

    const int minutes = match.captured(1).toInt();
    const int seconds = match.captured(2).toInt();

    int millis = 0;

    const QString frac = match.captured(3);

    if (!frac.isEmpty()) {
      QString padded = frac;

      while (padded.size() < 3) padded.append('0');

      millis = padded.left(3).toInt();
    }

    const QString text = match.captured(4).trimmed();

    if (text.isEmpty()) continue;

    LyricLine lyricLine;

    lyricLine.timestampMs =
        static_cast<qint64>(minutes) * 60000 + static_cast<qint64>(seconds) * 1000 + millis;
    lyricLine.text = text;

    out.lines.append(lyricLine);
    plainLines.append(text);
  }

  if (!plainLines.isEmpty()) {
    out.fullText = plainLines.join('\n').trimmed();
  }

  return out;
}
