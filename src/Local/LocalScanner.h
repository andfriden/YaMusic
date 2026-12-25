#pragma once

#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>
#include <functional>

struct Track;

// Описание одного локального аудиофайла в индексе локальной музыки.
struct LocalTrackEntry {
  QString id;        // local-<sha1 абсолютного пути>
  QString filePath;  // абсолютный путь к файлу
  QString title;
  QString artist;
  QString album;
  QString genre;
  int year = 0;
  int trackNumber = 0;
  int durationMs = 0;
  qint64 fileSize = 0;
  qint64 modifiedMs = 0;
  QString coverUri;  // file:// URL сохранённой в кэше обложки или пусто
};

namespace LocalScanner {

struct ScanOptions {
  QStringList folders;
  QString coverDirectory;
  QHash<QString, LocalTrackEntry> previous;  // по абсолютному пути
  bool force = false;                        // перечитать теги даже без изменений
  std::function<bool()> isCancelled;
  std::function<void(int processed, int total, const QString &path)> progress;
};

struct ScanOutcome {
  QList<LocalTrackEntry> entries;
  int skippedFiles = 0;
  bool cancelled = false;
};

// Проходит по всем папкам, читает теги через TagLib и возвращает записи
// индекса. Неизменённые файлы (совпали размер и время изменения) берутся
// из previous без повторного чтения. Нечитаемые файлы пропускаются.
ScanOutcome scan(const ScanOptions &options);

// Читает теги одного файла. false — файл не является читаемым аудио.
bool readTrack(const QString &filePath, const QString &coverDirectory,
               LocalTrackEntry *entry);

QString idForPath(const QString &filePath);
bool isSupportedAudioFile(const QString &filePath);

Track entryToTrack(const LocalTrackEntry &entry);

QJsonObject entriesToJson(const QList<LocalTrackEntry> &entries);
QList<LocalTrackEntry> entriesFromJson(const QJsonObject &object);

} // namespace LocalScanner
