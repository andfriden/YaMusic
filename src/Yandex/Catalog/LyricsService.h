#pragma once

#include "../../Models/Track.h"
#include "../YandexServiceBase.h"

#include <QString>
#include <functional>

class QNetworkAccessManager;

// Текст песни. Порядок источников:
//  1) подписанный запрос /tracks/{id}/lyrics?format=LRC (Яндекс);
//  2) точный запрос LRCLIB /api/get, при промахе — /api/search со скорингом;
//  3) Genius (только plain text, без таймингов).
class LyricsService : public YandexServiceBase {
  Q_OBJECT

public:
  explicit LyricsService(YandexAuth *auth, QObject *parent = nullptr);

  // Результат отдаётся сигналом supplementReceived (с таймингами в lines).
  void loadSyncLyrics(const QString &trackId, const QString &title,
                      const QString &artist, qint64 durationMs = 0);

signals:
  void supplementReceived(const TrackSupplementary &supplement);
  void errorOccurred(const QString &message);

private:
  // Подписанный запрос /tracks/{id}/lyrics?format=LRC (Яндекс).
  void requestYandexLrc(const QString &trackId,
                        const std::function<void(const QString &lrcText)> &onOk,
                        const std::function<void()> &onFail);

  // Поиск и получение LRC из LRCLIB (публичная база) по названию/исполнителю.
  void requestLrcLib(const QString &title, const QString &artist, int durationSec,
                     const std::function<void(const QString &lrcText)> &onOk,
                     const std::function<void()> &onFail);

  // Запасной поиск LRCLIB /api/search со скорингом кандидатов.
  void requestLrcLibSearch(const QString &title, const QString &artist, int durationSec,
                           const std::function<void(const QString &lrcText)> &onOk,
                           const std::function<void()> &onFail);

  // Текст без таймингов со страницы Genius: поиск без токена
  // (genius.com/api/search/multi), затем разбор HTML.
  void requestGenius(const QString &title, const QString &artist,
                     const std::function<void(const QString &plainText)> &onOk,
                     const std::function<void()> &onFail);

  void requestGeniusPage(const QString &pageUrl,
                         const std::function<void(const QString &plainText)> &onOk,
                         const std::function<void()> &onFail);

  static QString lyricsSign(qint64 ts, const QString &trackId, const QString &format);

  void emitSupplement(const TrackSupplementary &supplement);

  // Для публичных запросов (LRCLIB, Genius) — клиент без авторизации.
  QNetworkAccessManager *m_publicNetwork = nullptr;
};
