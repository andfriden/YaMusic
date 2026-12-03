#pragma once

#include "../Models/Track.h"

#include <QObject>
#include <QString>

class AiService;
class CensorService;

// Фильтрация контента: скрытие ИИ-треков, авто-дизлайк и пропуск,
// режим «меньше ИИ» и бейдж «без цензуры». Держит списки-справочники
// и хранит настройки между запусками.
class ContentFilterController : public QObject {
  Q_OBJECT

public:
  explicit ContentFilterController(QObject *parent = nullptr);
  ~ContentFilterController() override;

  // Нужен PlaybackController для подмены на версию без цензуры.
  CensorService *censorService() const;

  bool isAiArtist(const QString &artistId) const;
  bool isAiTrack(const Track &track) const;
  bool isTrackUncensored(const QString &trackId) const;

  bool hideAiTracks() const;
  void setHideAiTracks(bool enabled);

  bool autoDislikeAiTracks() const;
  void setAutoDislikeAiTracks(bool enabled);

  bool skipAiTracks() const;
  void setSkipAiTracks(bool enabled);

  // «Меньше ИИ»: заголовок X-Yandex-Music-AI-Content-Rate для ротора.
  bool lessAi() const;
  void setLessAi(bool enabled);

  int aiRevision() const;
  int censorRevision() const;

signals:
  void hideAiTracksChanged();
  void autoDislikeAiTracksChanged();
  void skipAiTracksChanged();
  void lessAiChanged();
  void aiChanged();
  void censorChanged();

private:
  AiService *m_aiService = nullptr;
  CensorService *m_censorService = nullptr;

  int m_aiRevision = 0;
  int m_censorRevision = 0;
  bool m_hideAiTracks = false;
  bool m_autoDislikeAiTracks = false;
  bool m_skipAiTracks = false;
  bool m_lessAi = false;
};
