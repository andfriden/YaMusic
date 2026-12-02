#pragma once

#include "../../Models/Track.h"
#include "../PlayReport.h"
#include "../YandexServiceBase.h"
#include <QList>
#include <QPair>
#include <QNetworkAccessManager>
#include <QRegularExpression>
#include <QString>
#include <functional>

class YandexClient;

struct TrackStreamInfo {
  QString codec;
  QString downloadInfoUrl;
  bool gain = false;
  bool preview = false;
  bool direct = false;
  int bitrateInKbps = 0;
};

class TrackService : public YandexServiceBase {
  Q_OBJECT

public:
  explicit TrackService(YandexAuth *auth, QObject *parent = nullptr);

  void loadStreamInfo(const QString &trackId);

  // Как loadStreamInfo, но с явным выбором качества:
  // "low" / "normal" / "high" / "lossless".
  void loadStreamInfo(const QString &trackId, const QString &quality);

  // Получает прямой URL для скачивания трека и его кодек.
  // В отличие от loadStreamInfo (который выбирает лучший
  // стрим для воспроизведения), здесь результат отдаётся
  // сигналом downloadUrlReceived(trackId, url, codec) —
  // например, для сохранения файла с тегами и артворком.
  void loadDownloadUrl(const QString &trackId);

  // Загружает текст трека. Порядок источников:
  //  1) подписанный запрос /tracks/{id}/lyrics?format=LRC (Яндекс);
  //  2) точный запрос LRCLIB /api/get, при промахе — /api/search со скорингом;
  //  3) Genius (только plain text, без таймингов).
  // Результат отдаётся сигналом supplementReceived (с таймингами в lines).
  void loadSyncLyrics(const QString &trackId, const QString &title,
                      const QString &artist, qint64 durationMs = 0);

  void loadSimilarTracks(const QString &trackId);

  // Участники записи (/tracks/{id}/credits) и описание выпуска
  // (/tracks/{id}/full-info) для окна «О треке».
  void loadTrackAbout(const QString &trackId, const QString &albumId = {});

  // Отправляет факт прослушивания трека на сервер (POST /plays), чтобы трек
  // попал в «Недавно прослушаны» и рекомендации. Контекст источника
  // (альбом, плейлист, волна) заполняет PlaybackController.
  void reportPlayback(const PlayReport &report);

signals:
  void streamInfoReceived(const QList<TrackStreamInfo> &streams);

  void streamUrlReceived(const QString &trackId, const QString &url);

  // Актуальный кодек и битрейт полученного стрима (для отображения
  // качества при воспроизведении; пустые поля — если не определено).
  void streamQualityReceived(
      const QString &trackId,
      const QString &codec,
      int bitrateInKbps);

  // Отдаёт сигнатурный URL прямого скачивания и кодек
  // выбранного стрима (mp3/aac/flac). Используется для
  // сохранения файла с метаданными и вложенным артворком.
  void downloadUrlReceived(
      const QString &trackId,
      const QString &url,
      const QString &codec);

  void supplementReceived(const TrackSupplementary &supplement);

  void similarTracksReceived(const QList<Track> &tracks);

  void trackAboutReceived(const QString &trackId,
                          const QList<QPair<QString, QString>> &credits,
                          const QString &description,
                          const QString &albumTitle);

  void errorOccurred(const QString &message);

  // true — сервер принял факт прослушивания.
  void playbackReported(bool ok);

private:
  TrackStreamInfo selectBestStream(const QList<TrackStreamInfo> &streams) const;

  void resolveStream(
      const QString &trackId,
      const TrackStreamInfo &stream,
      const std::function<void(const QString &url)> &onResolved = {});

  // Общая логика запроса /download-info: выбирает лучший
  // стрим по выбранному кодеку/битрейту и резолвит подписанный
  // URL. onResolved(url, codec, bitrateKbps); preferredCodec —
  // если непустой, берётся именно он.
  void requestDownloadInfo(
      const QString &trackId,
      const QString &preferredCodec,
      const std::function<void(const QString &url, const QString &codec, int bitrateKbps)>
          &onResolved);

  // Lossless-вариант через /get-file-info (FLAC), с откатом на
  // download-info, если подпись или вариант не подошли.
  void requestLossless(const QString &trackId);

  void parseLrc(const QString &lrcText, TrackSupplementary &out) const;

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

  // Для публичных запросов (LRCLIB) — отдельный HTTP-клиент без авторизации.
  QNetworkAccessManager *m_publicNetwork = nullptr;
};