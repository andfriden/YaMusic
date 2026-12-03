#pragma once

#include "../Models/Track.h"
#include <QObject>
#include <QString>
#include <QVariantList>

class LyricsService;
class TrackService;
class PlaybackController;
class PlayerService;

// Текст песни из /tracks/{id}/supplement — хранит сырые данные и текущую строку
class LyricsController : public QObject {
  Q_OBJECT

  Q_PROPERTY(QString lyricsText READ lyricsText NOTIFY lyricsChanged)
  Q_PROPERTY(int lyricsLineCount READ lyricsLineCount NOTIFY lyricsChanged)
  Q_PROPERTY(bool lyricsAvailable READ lyricsAvailable NOTIFY lyricsChanged)
  Q_PROPERTY(int currentLyricLine READ currentLyricLine NOTIFY currentLyricLineChanged)

  // Окно «О треке»: описание выпуска и участники записи.
  Q_PROPERTY(QString trackDescription READ trackDescription NOTIFY trackAboutChanged)
  Q_PROPERTY(QVariantList trackCredits READ trackCredits NOTIFY trackAboutChanged)
  Q_PROPERTY(bool trackAboutLoading READ trackAboutLoading NOTIFY trackAboutChanged)

public:
  explicit LyricsController(TrackService *trackService, LyricsService *lyricsService,
                            PlaybackController *playbackController, PlayerService *playerService,
                            QObject *parent = nullptr);

  Q_INVOKABLE void loadLyrics();

  // Загружает описание и участников записи для конкретного трека.
  Q_INVOKABLE void loadTrackAbout(const QString &trackId, const QString &albumId);

  QString trackDescription() const;
  QVariantList trackCredits() const;
  bool trackAboutLoading() const;

  QString lyricsText() const;

  int lyricsLineCount() const;

  bool lyricsAvailable() const;

  // Текущая строка по позиции (−1 если таймингов нет)
  int currentLyricLine() const;

  // Текст строки по индексу (для построчного вывода)
  Q_INVOKABLE QString lyricLineText(int index) const;

signals:
  void lyricsChanged();
  void currentLyricLineChanged();
  void trackAboutChanged();

private:
  void updateCurrentLyricLine();

  TrackService *m_trackService;
  LyricsService *m_lyricsService = nullptr;
  PlaybackController *m_playbackController;
  PlayerService *m_playerService;

  TrackSupplementary m_supplementary;
  int m_currentLyricLine = -1;

  QString m_trackDescription;
  QVariantList m_trackCredits;
  bool m_trackAboutLoading = false;
};