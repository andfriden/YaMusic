#pragma once

#include "../../Models/Track.h"
#include "../YandexServiceBase.h"

#include <QList>
#include <QString>
#include <functional>

struct TrackStreamInfo {
  QString codec;
  QString downloadInfoUrl;
  bool gain = false;
  bool preview = false;
  bool direct = false;
  int bitrateInKbps = 0;
};

// Стримы и скачивание: выбор качества, lossless, подписанные URL
// и прямой URL для сохранения файла.
class StreamService : public YandexServiceBase {
  Q_OBJECT

public:
  explicit StreamService(YandexAuth *auth, QObject *parent = nullptr);

  void loadStreamInfo(const QString &trackId);

  // Как loadStreamInfo, но с явным выбором качества:
  // "low" / "normal" / "high" / "lossless".
  void loadStreamInfo(const QString &trackId, const QString &quality);

  // Прямой URL для скачивания трека и его кодек: результат отдаётся
  // сигналом downloadUrlReceived(trackId, url, codec).
  void loadDownloadUrl(const QString &trackId);

signals:
  void streamInfoReceived(const QList<TrackStreamInfo> &streams);

  void streamUrlReceived(const QString &trackId, const QString &url);

  // Актуальный кодек и битрейт полученного стрима (для отображения
  // качества при воспроизведении; пустые поля — если не определено).
  void streamQualityReceived(const QString &trackId, const QString &codec,
                             int bitrateInKbps);

  void downloadUrlReceived(const QString &trackId, const QString &url,
                           const QString &codec);

  // Не удалось получить ссылку для скачивания конкретного трека
  // (в отличие от общего errorOccurred, который может относиться к стриму).
  void downloadUrlFailed(const QString &trackId, const QString &message);

  void errorOccurred(const QString &message);

private:
  TrackStreamInfo selectBestStream(const QList<TrackStreamInfo> &streams) const;

  void resolveStream(
      const QString &trackId, const TrackStreamInfo &stream,
      const std::function<void(const QString &url)> &onResolved = {},
      const std::function<void(const QString &message)> &onError = {});

  // Общая логика запроса /download-info: выбирает лучший стрим по кодеку
  // и битрейту и резолвит подписанный URL.
  void requestDownloadInfo(
      const QString &trackId, const QString &preferredCodec,
      const std::function<void(const QString &url, const QString &codec, int bitrateKbps)>
          &onResolved,
      const std::function<void(const QString &message)> &onError = {});

  // Lossless через /get-file-info (FLAC), с откатом на download-info.
  void requestLossless(const QString &trackId);
};
