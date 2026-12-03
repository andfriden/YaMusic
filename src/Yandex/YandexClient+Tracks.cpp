#include "YandexClient.h"
#include <QCoreApplication>

#include "AccountParser.h"
#include "Catalog/SearchParser.h"
#include "Parsers.h"

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkRequest>

#include "../Network/ApiError.h"
#include "../Network/RetryingReply.h"
#include "../Network/NetworkTimeouts.h"
#include <QRandomGenerator>
#include <QUrl>
#include <QUrlQuery>
#include <QUuid>

namespace {
constexpr auto YandexApiBaseUrl = "https://api.music.yandex.net";
}

void YandexClient::getTracks(
    const QStringList &trackIds) {
  if (m_tracksReply) {
    QNetworkReply *previous = m_tracksReply;
    m_tracksReply.clear();
    previous->abort();
    previous->deleteLater();
  }

  QStringList normalizedIds;

  for (const QString &trackId : trackIds) {
    const QString id =
        trackId.trimmed();

    if (id.isEmpty())
      continue;

    if (!normalizedIds.contains(id))
      normalizedIds.append(id);
  }

  if (normalizedIds.isEmpty()) {
    emit tracksReceived({});
    return;
  }

  QUrlQuery body;

  body.addQueryItem(
      "track-ids",
      normalizedIds.join(","));

  body.addQueryItem(
      "with-positions",
      "false");

  QNetworkReply *reply =
      postForm("/tracks", body);

  m_tracksReply = reply;

  connect(
      reply,
      &QNetworkReply::finished,
      this,
      [this, reply]() {
        if (reply != m_tracksReply) {
          reply->deleteLater();
          return;
        }

        m_tracksReply.clear();

        const QByteArray data =
            reply->readAll();

        if (reply->error() !=
            QNetworkReply::NoError) {
          emit requestError(
              Network::describeReplyError(reply));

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
          emit requestError(
              QCoreApplication::translate("YaMusic", "Некорректный ответ списка треков"));

          reply->deleteLater();
          return;
        }

        const QJsonObject result =
            unwrapResult(document);

        const QJsonArray results =
            result.value("result").toArray();

        const QList<Track> tracks =
            parseTrackArray(results);

        emit tracksReceived(tracks);

        reply->deleteLater();
      });
}

void YandexClient::reportPlays(const PlayReport &report) {
  const QString trackId = report.trackId.trimmed();
  const QString uid = report.uid.trimmed();

  if (trackId.isEmpty() || uid.isEmpty()) {
    return;
  }

  // Время в формате официального клиента: милисекунды и Z.
  const QString now =
      QDateTime::currentDateTimeUtc().toString(
          QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'"));
  const QString startTimestamp =
      report.startTimestamp.isEmpty() ? now : report.startTimestamp;
  const QString addTime =
      report.addTracksToPlayerTime.isEmpty()
          ? QStringLiteral("%1-%2")
                .arg(QRandomGenerator::global()->bounded(100000000),
                     10, 10, QLatin1Char('0'))
                .arg(QDateTime::currentSecsSinceEpoch())
          : report.addTracksToPlayerTime;

  QJsonObject play;
  play.insert(QStringLiteral("playId"),
              QUuid::createUuid().toString(QUuid::WithoutBraces));
  play.insert(QStringLiteral("from"), report.from);
  play.insert(QStringLiteral("totalPlayedSeconds"), report.totalPlayedSeconds);
  play.insert(QStringLiteral("endPositionSeconds"), report.endPositionSeconds);
  play.insert(QStringLiteral("trackLengthSeconds"), report.trackLengthSeconds);
  play.insert(QStringLiteral("timestamp"), now);
  play.insert(QStringLiteral("startTimestamp"), startTimestamp);
  play.insert(QStringLiteral("context"), report.context);
  play.insert(QStringLiteral("addTracksToPlayerTime"), addTime);
  play.insert(QStringLiteral("fromCache"), false);
  play.insert(QStringLiteral("isRestored"), false);
  play.insert(QStringLiteral("audioAuto"), QStringLiteral("none"));
  play.insert(QStringLiteral("audioOutputName"),
              report.audioOutputName.isEmpty()
                  ? QStringLiteral("Speaker")
                  : report.audioOutputName);
  play.insert(QStringLiteral("audioOutputType"),
              report.audioOutputType.isEmpty()
                  ? QStringLiteral("Speaker")
                  : report.audioOutputType);
  play.insert(QStringLiteral("trackId"), trackId);
  play.insert(QStringLiteral("seek"), report.seek);
  play.insert(QStringLiteral("pause"), false);
  play.insert(QStringLiteral("maxPlayerStage"), QStringLiteral("play"));
  play.insert(QStringLiteral("isRepeated"), report.repeated);
  play.insert(QStringLiteral("changeReason"), report.changeReason);
  play.insert(QStringLiteral("isLivePlayableIndex"),
              report.context == QLatin1String("radio"));

  if (!report.contextItem.trimmed().isEmpty()) {
    play.insert(QStringLiteral("contextItem"), report.contextItem.trimmed());
  }

  if (!report.albumId.trimmed().isEmpty()) {
    play.insert(QStringLiteral("albumId"), report.albumId.trimmed());
  }

  if (!report.playlistId.trimmed().isEmpty()) {
    play.insert(QStringLiteral("playlistId"), report.playlistId.trimmed());
  }

  if (report.context == QLatin1String("radio")) {
    if (!report.radioSessionId.trimmed().isEmpty()) {
      play.insert(QStringLiteral("radioSessionId"), report.radioSessionId.trimmed());
    }
    if (!report.batchId.trimmed().isEmpty()) {
      play.insert(QStringLiteral("batchId"), report.batchId.trimmed());
    }
    play.insert(QStringLiteral("isFromAutoflow"), false);
    play.insert(QStringLiteral("isFromPumpkin"), false);
  }

  const QJsonObject body{
      {QStringLiteral("plays"), QJsonArray{play}}};

  QNetworkRequest request = createRequest(
      QStringLiteral("/plays?clientNow=%1")
          .arg(QString::fromLatin1(QUrl::toPercentEncoding(now))));
  request.setRawHeader("X-Yandex-Music-Multi-Auth-User-Id", uid.toUtf8());

  QNetworkReply *reply = rawPost(
      request,
      QJsonDocument(body).toJson(QJsonDocument::Compact));

  if (reply == nullptr) {
    emit playbackReported(false);
    return;
  }

  connect(
      reply,
      &QNetworkReply::finished,
      this,
      [this, reply]() {
        reply->deleteLater();

        emit playbackReported(
            reply->error() ==
            QNetworkReply::NoError);
      });
}
