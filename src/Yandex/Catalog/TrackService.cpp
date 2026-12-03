#include "TrackService.h"

#include "../../Network/ApiError.h"
#include <QCoreApplication>

#include "../Auth/YandexAuth.h"
#include "../../Core/AudioQualityController.h"
#include "GeniusLyrics.h"
#include "../Parsers.h"
#include "../YandexClient.h"
#include "../../Network/NetworkTimeouts.h"

#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMessageAuthenticationCode>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QStringList>
#include <QUrlQuery>
#include <QXmlStreamReader>

#include <functional>

// TODO(YM-2244): вынести общую проверку trackId (trim + непустой) в YandexServiceBase.

TrackService::TrackService(
    YandexAuth *auth,
    QObject *parent)
    : YandexServiceBase(auth, parent) {
  connect(
      m_yandexClient,
      &YandexClient::playbackReported,
      this,
      [this](bool ok) {
        emit playbackReported(ok);
      });
}

void TrackService::reportPlayback(
    const PlayReport &report) {
  if (!ensureAuthenticated())
    return;

  if (report.trackId.trimmed().isEmpty() ||
      report.uid.trimmed().isEmpty()) {
    return;
  }

  m_yandexClient->reportPlays(report);
}

void TrackService::loadSimilarTracks(
    const QString &trackId) {
  if (!ensureAuthenticated()) {
    emit errorOccurred(
        QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString trimmedTrackId =
      trackId.trimmed();

  if (trimmedTrackId.isEmpty()) {
    emit errorOccurred("Track ID is empty");
    return;
  }

  const QString path =
      "/tracks/" +
      trimmedTrackId +
      "/similar";

  QNetworkReply *reply =
      m_yandexClient->get(path);

  connect(
      reply,
      &QNetworkReply::finished,
      this,
      [this, reply]() {
        const QByteArray data =
            reply->readAll();

        if (reply->error() !=
            QNetworkReply::NoError) {
          emit errorOccurred(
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
          emit errorOccurred(
              "Invalid similar tracks response");

          reply->deleteLater();
          return;
        }

        const QJsonObject root =
            document.object();

        const QJsonValue resultVal =
            root.value("result");

        QJsonArray trackArray;

        if (resultVal.isArray()) {
          trackArray =
              resultVal.toArray();
        } else if (resultVal.isObject()) {
          const QJsonObject resultObj =
              resultVal.toObject();

          if (resultObj.contains(
                  "similarTracks")) {
            trackArray =
                resultObj.value(
                    "similarTracks")
                    .toArray();
          } else {
            trackArray =
                resultObj.value("tracks")
                    .toArray();
          }
        }

        const QList<Track> tracks =
            parseTrackArray(trackArray);

        reply->deleteLater();

        emit similarTracksReceived(
            tracks);
      });
}
void TrackService::loadTrackAbout(const QString &trackId, const QString &albumId) {
  if (!ensureAuthenticated()) return;

  const QString id = trackId.trimmed();
  if (id.isEmpty()) return;

  auto credits = std::make_shared<QList<QPair<QString, QString>>>();
  auto description = std::make_shared<QString>();
  auto albumTitle = std::make_shared<QString>();
  auto pending = std::make_shared<int>(2);

  auto done = [this, id, credits, description, albumTitle, pending]() {
    if (--*pending > 0) return;
    emit trackAboutReceived(id, *credits, *description, *albumTitle);
  };

  QNetworkReply *creditsReply =
      m_yandexClient->get(QStringLiteral("/tracks/%1/credits").arg(id));
  if (creditsReply == nullptr) {
    done();
  } else {
    connect(creditsReply, &QNetworkReply::finished, this,
            [creditsReply, credits, done]() {
              const QByteArray data = creditsReply->readAll();
              const bool ok = creditsReply->error() == QNetworkReply::NoError;
              creditsReply->deleteLater();
              if (ok) {
                const QJsonDocument document = QJsonDocument::fromJson(data);
                const QJsonObject root = document.object();
                QJsonArray items = root.value(QStringLiteral("credits")).toArray();
                if (items.isEmpty()) {
                  items = root.value(QStringLiteral("result")).toObject()
                              .value(QStringLiteral("credits")).toArray();
                }
                for (const QJsonValue &value : items) {
                  if (!value.isObject()) continue;
                  const QJsonObject item = value.toObject();
                  const QString role = item.value(QStringLiteral("title")).toString().trimmed();
                  const QString name = item.value(QStringLiteral("value")).toString().trimmed();
                  if (role.isEmpty() || name.isEmpty()) continue;
                  credits->append(qMakePair(role, name));
                }
              }
              done();
            });
  }

  const QString trimmedAlbum = albumId.trimmed();
  const QString infoPath =
      trimmedAlbum.isEmpty()
          ? QStringLiteral("/tracks/%1/full-info").arg(id)
          : QStringLiteral("/tracks/%1:%2/full-info").arg(id, trimmedAlbum);

  QNetworkReply *infoReply = m_yandexClient->get(infoPath);
  if (infoReply == nullptr) {
    done();
  } else {
    connect(infoReply, &QNetworkReply::finished, this,
            [infoReply, description, albumTitle, done]() {
              const QByteArray data = infoReply->readAll();
              const bool ok = infoReply->error() == QNetworkReply::NoError;
              infoReply->deleteLater();
              if (ok) {
                const QJsonDocument document = QJsonDocument::fromJson(data);
                const QJsonObject root = document.object();
                QJsonObject payload = root;
                if (root.value(QStringLiteral("result")).isObject()) {
                  payload = root.value(QStringLiteral("result")).toObject();
                }
                QJsonObject trackObject = payload.value(QStringLiteral("track")).toObject();
                if (trackObject.isEmpty()) trackObject = payload;
                *description =
                    trackObject.value(QStringLiteral("shortDescription")).toString().trimmed();
                const QJsonArray albums = trackObject.value(QStringLiteral("albums")).toArray();
                if (!albums.isEmpty()) {
                  *albumTitle = albums.first().toObject()
                                    .value(QStringLiteral("title")).toString().trimmed();
                }
              }
              done();
            });
  }
}
