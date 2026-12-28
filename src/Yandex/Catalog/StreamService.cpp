#include "StreamService.h"

#include "../../Network/ApiError.h"
#include "../../Network/NetworkTimeouts.h"
#include "../Auth/YandexAuth.h"
#include "../Parsers.h"
#include "../YandexClient.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>
#include <QXmlStreamReader>

#include <functional>

namespace {
constexpr auto DownloadInfoSalt = "XGRlBW9FXlekgbPrRHuSiA";
constexpr auto FileInfoSecret = "kzqU4XhfCaY6B6JTHODeq5";
} // namespace

StreamService::StreamService(YandexAuth *auth, QObject *parent)
    : YandexServiceBase(auth, parent) {}

void StreamService::loadStreamInfo(
    const QString &trackId) {
  loadStreamInfo(trackId, QStringLiteral("high"));
}

void StreamService::loadStreamInfo(
    const QString &trackId,
    const QString &quality) {
  const QString trimmedTrackId = trackId.trimmed();

  // FLAC отдаёт только /get-file-info; download-info lossless не знает.
  if (quality == QLatin1String("lossless")) {
    requestLossless(trimmedTrackId);
    return;
  }

  // Используем классический download-info (он надёжно отдаёт URL и
  // codec/bitrate). Прямой /get-file-info возвращает 400 для многих
  // треков, поэтому не задействуем его для обычного стриминга.
  requestDownloadInfo(
      trimmedTrackId,
      {},
      [this, trimmedTrackId](
          const QString &url,
          const QString &codec,
          int bitrateKbps) {
        emit streamUrlReceived(trimmedTrackId, url);
        emit streamQualityReceived(trimmedTrackId, codec, bitrateKbps);
      });
}

void StreamService::requestLossless(const QString &trackId) {
  auto fallback = [this, trackId]() {
    requestDownloadInfo(
        trackId, {},
        [this, trackId](const QString &url, const QString &codec, int bitrateKbps) {
          emit streamUrlReceived(trackId, url);
          emit streamQualityReceived(trackId, codec, bitrateKbps);
        });
  };

  if (trackId.isEmpty() || !ensureAuthenticated()) {
    fallback();
    return;
  }

  const qint64 ts = QDateTime::currentSecsSinceEpoch();
  const QString quality = QStringLiteral("lossless");
  const QString codecs = QStringLiteral("flac-mp4,flac");
  const QString transports = QStringLiteral("raw");

  // Подпись официального клиента: ts + trackId + quality + codecs +
  // transports без запятых, HMAC-SHA256, и последний символ base64
  // отбрасывается.
  QString message = QString::number(ts) + trackId + quality + codecs + transports;
  message.remove(QLatin1Char(','));

  QMessageAuthenticationCode hmac(QCryptographicHash::Sha256, QByteArray(FileInfoSecret));
  hmac.addData(message.toUtf8());
  QByteArray sign = hmac.result().toBase64();
  sign.chop(1);

  QUrlQuery query;
  query.addQueryItem(QStringLiteral("ts"), QString::number(ts));
  query.addQueryItem(QStringLiteral("trackId"), trackId);
  query.addQueryItem(QStringLiteral("quality"), quality);
  query.addQueryItem(QStringLiteral("codecs"), codecs);
  query.addQueryItem(QStringLiteral("transports"), transports);
  query.addQueryItem(QStringLiteral("sign"), QString::fromLatin1(sign));

  const QString path = QStringLiteral("/get-file-info?") + query.toString(QUrl::FullyEncoded);
  QNetworkReply *reply = m_yandexClient->get(path);

  if (reply == nullptr) {
    fallback();
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply, trackId, fallback]() {
    const QByteArray data = reply->readAll();
    const bool ok = reply->error() == QNetworkReply::NoError;
    reply->deleteLater();

    if (ok) {
      const QJsonDocument document = QJsonDocument::fromJson(data);
      if (document.isObject()) {
        const QJsonObject root = document.object();
        QJsonObject payload = root.value(QStringLiteral("result")).toObject();
        if (payload.isEmpty()) payload = root;

        const QJsonObject info = payload.value(QStringLiteral("downloadInfo")).toObject();
        QString url = info.value(QStringLiteral("url")).toString();
        if (url.isEmpty()) {
          const QJsonArray urls = info.value(QStringLiteral("urls")).toArray();
          if (!urls.isEmpty()) url = urls.first().toString();
        }

        if (!url.isEmpty()) {
          QString codec = info.value(QStringLiteral("codec")).toString();
          if (codec.isEmpty()) codec = QStringLiteral("FLAC");
          emit streamUrlReceived(trackId, url);
          emit streamQualityReceived(trackId, codec.toUpper(), 0);
          return;
        }
      }
    }

    fallback();
  });
}

void StreamService::loadDownloadUrl(
    const QString &trackId) {
  const QString trimmedTrackId =
      trackId.trimmed();

  // Для сохранения отдаём предпочтение MP3 (максимальная
  // совместимость тегов и плееров), если такой вариант есть.
  requestDownloadInfo(
      trimmedTrackId,
      QStringLiteral("mp3"),
      [this, trimmedTrackId](
          const QString &url,
          const QString &codec,
          int) {
        emit downloadUrlReceived(
            trimmedTrackId,
            url,
            codec);
      },
      [this, trimmedTrackId](const QString &message) {
        emit downloadUrlFailed(trimmedTrackId, message);
      });
}

// Общая двухшаговая схема получения подписанного URL стрима:
//   1) GET /tracks/{id}/download-info
//   2) резолв подписи (host/path/ts/s) и сборка get-mp3-URL
// onResolved вызывается с финальным URL, кодеком и битрейтом.
void StreamService::requestDownloadInfo(
    const QString &trackId,
    const QString &preferredCodec,
    const std::function<void(const QString &url, const QString &codec, int bitrateKbps)>
        &onResolved,
    const std::function<void(const QString &message)> &onError) {
  if (!ensureAuthenticated()) {
    const QString error =
        QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен");
    emit errorOccurred(error);
    if (onError) onError(error);
    return;
  }

  const QString trimmedTrackId =
      trackId.trimmed();

  if (trimmedTrackId.isEmpty()) {
    emit errorOccurred("Track ID is empty");
    if (onError) onError(QStringLiteral("Track ID is empty"));
    return;
  }

  const QString path =
      "/tracks/" +
      trimmedTrackId +
      "/download-info?can_use_streaming=true";

  QNetworkReply *reply =
      m_yandexClient->get(path);

  connect(
      reply,
      &QNetworkReply::finished,
      this,
      [this, reply, trimmedTrackId, preferredCodec, onResolved, onError]() {
        const QByteArray data =
            reply->readAll();

        if (reply->error() !=
            QNetworkReply::NoError) {
          const QString error = Network::describeReplyError(reply);
          emit errorOccurred(error);
          if (onError) onError(error);

          reply->deleteLater();
          return;
        }

        QJsonParseError parseError;

        const QJsonDocument document =
            QJsonDocument::fromJson(
                data,
                &parseError);

        if (parseError.error !=
                QJsonParseError::NoError ||
            !document.isObject()) {
          emit errorOccurred(
              "Invalid stream information response");
          if (onError) onError(QStringLiteral("Invalid stream information response"));

          reply->deleteLater();
          return;
        }

        const QJsonObject root =
            document.object();

        const QJsonArray result =
            root.value("result").toArray();

        if (result.isEmpty()) {
          emit errorOccurred(
              "No streaming variants available");
          if (onError) onError(QStringLiteral("No streaming variants available"));

          reply->deleteLater();
          return;
        }

        QList<TrackStreamInfo> streams;

        for (const QJsonValue &value : result) {
          const QJsonObject obj =
              value.toObject();

          TrackStreamInfo stream;

          stream.codec =
              obj.value("codec").toString();

          stream.downloadInfoUrl =
              obj.value("downloadInfoUrl").toString();

          stream.gain =
              obj.value("gain").toBool();

          stream.preview =
              obj.value("preview").toBool();

          stream.direct =
              obj.value("direct").toBool();

          stream.bitrateInKbps =
              obj.value("bitrateInKbps").toInt();

          if (!stream.downloadInfoUrl.isEmpty())
            streams.append(stream);
        }

        if (streams.isEmpty()) {
          emit errorOccurred(
              "No valid streaming variants available");
          if (onError) onError(QStringLiteral("No valid streaming variants available"));

          reply->deleteLater();
          return;
        }

        emit streamInfoReceived(streams);

        TrackStreamInfo bestStream;

        if (!preferredCodec.isEmpty()) {
          // Сначала ищем непревьюшный вариант нужного кодека,
          // дальше — с максимальным битрейтом.
          for (const TrackStreamInfo &stream : streams) {
            if (!stream.preview &&
                stream.codec == preferredCodec) {
              if (bestStream.downloadInfoUrl.isEmpty() ||
                  stream.bitrateInKbps > bestStream.bitrateInKbps) {
                bestStream = stream;
              }
            }
          }

          // Если нужного кодека нет — берём дефолтный лучший.
          if (bestStream.downloadInfoUrl.isEmpty())
            bestStream = selectBestStream(streams);
        } else {
          bestStream = selectBestStream(streams);
        }

        if (bestStream.downloadInfoUrl.isEmpty()) {
          emit errorOccurred(
              "Unable to select streaming variant");
          if (onError) onError(QStringLiteral("Unable to select streaming variant"));

          reply->deleteLater();
          return;
        }

        resolveStream(
            trimmedTrackId,
            bestStream,
            [onResolved, bestStream](
                const QString &url) {
              if (onResolved)
                onResolved(url, bestStream.codec, bestStream.bitrateInKbps);
            },
            onError);

        reply->deleteLater();
      });
}

TrackStreamInfo StreamService::selectBestStream(
    const QList<TrackStreamInfo> &streams) const {
  TrackStreamInfo bestStream;

  for (const TrackStreamInfo &stream : streams) {
    if (stream.preview)
      continue;

    if (stream.codec.isEmpty())
      continue;

    if (bestStream.downloadInfoUrl.isEmpty()) {
      bestStream = stream;
      continue;
    }

    if (stream.direct &&
        !bestStream.direct) {
      bestStream = stream;
      continue;
    }

    if (stream.bitrateInKbps >
        bestStream.bitrateInKbps) {
      bestStream = stream;
    }
  }

  return bestStream;
}

void StreamService::resolveStream(
    const QString &trackId,
    const TrackStreamInfo &stream,
    const std::function<void(const QString &url)> &onResolved,
    const std::function<void(const QString &message)> &onError) {
  if (stream.downloadInfoUrl.isEmpty()) {
    const QString error = QStringLiteral("Download info URL is empty");
    emit errorOccurred(error);
    if (onError) onError(error);
    return;
  }

  // downloadInfoUrl приходит из ответа API: либо путь нашего API,
  // либо абсолютный https-URL Яндекса, но никогда чужой хост. На внешний
  // URL токен не отправляется.
  const QString downloadInfoUrl = stream.downloadInfoUrl.trimmed();
  const QString apiPath = YandexClient::normalizeApiPath(downloadInfoUrl);
  QNetworkReply *reply = nullptr;

  if (!apiPath.isEmpty()) {
    reply = m_yandexClient->get(apiPath);
  } else {
    const QUrl externalUrl(downloadInfoUrl);
    if (YandexClient::isTrustedExternalUrl(externalUrl))
      reply = m_yandexClient->getExternal(externalUrl);
  }

  if (reply == nullptr) {
    const QString error =
        QCoreApplication::translate("YaMusic", "Недопустимый адрес download-info");
    emit errorOccurred(error);
    if (onError) onError(error);
    return;
  }

  connect(
      reply,
      &QNetworkReply::finished,
      this,
      [this, reply, trackId, onResolved, onError]() {
        const QByteArray data =
            reply->readAll();

        if (reply->error() !=
            QNetworkReply::NoError) {
          const QString error = Network::describeReplyError(reply);
          emit errorOccurred(error);
          if (onError) onError(error);

          reply->deleteLater();
          return;
        }

        if (data.isEmpty()) {
          const QString error = QStringLiteral("Empty download-info response");
          emit errorOccurred(error);
          if (onError) onError(error);

          reply->deleteLater();
          return;
        }

        QXmlStreamReader xml(data);

        QString host;
        QString path;
        QString ts;
        QString signature;

        while (!xml.atEnd()) {
          xml.readNext();

          if (!xml.isStartElement())
            continue;

          const QString elementName =
              xml.name().toString();

          if (elementName == "host") {
            host = xml.readElementText();
          } else if (elementName == "path") {
            path = xml.readElementText();
          } else if (elementName == "ts") {
            ts = xml.readElementText();
          } else if (elementName == "s") {
            signature = xml.readElementText();
          }
        }

        if (xml.hasError()) {
          const QString error = QStringLiteral("Invalid download-info XML");
          emit errorOccurred(error);
          if (onError) onError(error);

          reply->deleteLater();
          return;
        }

        host = host.trimmed();
        path = path.trimmed();
        ts = ts.trimmed();
        signature = signature.trimmed();

        if (host.isEmpty() ||
            path.isEmpty() ||
            ts.isEmpty() ||
            signature.isEmpty()) {
          const QString error = QStringLiteral("Incomplete download-info response");
          emit errorOccurred(error);
          if (onError) onError(error);

          reply->deleteLater();
          return;
        }

        QString pathForHash = path;

        if (pathForHash.startsWith('/'))
          pathForHash.remove(0, 1);

        const QByteArray hashSource =
            QByteArray(DownloadInfoSalt) +
            pathForHash.toUtf8() +
            signature.toUtf8();

        const QByteArray hash =
            QCryptographicHash::hash(
                hashSource,
                QCryptographicHash::Md5);

        const QString sign =
            QString::fromLatin1(
                hash.toHex());

        const QString streamUrl =
            QStringLiteral(
                "https://%1/get-mp3/%2/%3%4")
                .arg(host)
                .arg(sign)
                .arg(ts)
                .arg(path);

        emit streamUrlReceived(
            trackId,
            streamUrl);

        if (onResolved)
          onResolved(streamUrl);

        reply->deleteLater();
      });
}

