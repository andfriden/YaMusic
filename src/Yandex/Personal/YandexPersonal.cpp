#include "YandexPersonal.h"

#include "../../Network/ApiError.h"
#include <QCoreApplication>
#include "../../Core/WaveSettingsController.h"
#include "../Auth/YandexAuth.h"
#include "../Parsers.h"
#include "../YandexClient.h"
#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QSettings>
#include <QUrlQuery>

YandexPersonal::YandexPersonal(YandexAuth *auth, QObject *parent)
    : QObject(parent), m_auth(auth), m_yandexClient(new YandexClient(this)) {
  Q_ASSERT(m_auth);

  connect(m_yandexClient, &YandexClient::experimentsReceived, this,
          &YandexPersonal::experimentsLoaded);

  // Сессия прошлого запуска: продолжение волны начнётся клоном, чтобы
  // сервер помнил историю подборки.
  m_waveSessionId =
      QSettings().value(QStringLiteral("wave/sessionId")).toString().trimmed();
  m_clonePending = !m_waveSessionId.isEmpty();
}

void YandexPersonal::loadExperiments() {
  if (!m_auth->isAuthenticated()) return;

  m_yandexClient->setToken(m_auth->token());
  m_yandexClient->loadExperiments();
}

QStringList YandexPersonal::waveSeeds() const {
  QStringList seeds;
  seeds.append(QStringLiteral("user:onyourwave"));
  if (m_waveSettings != nullptr) seeds.append(m_waveSettings->seeds());
  return seeds;
}

void YandexPersonal::likeWave(bool like) {
  if (!m_auth->isAuthenticated()) {
    emit feedbackError(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  QJsonArray seeds;
  for (const QString &seed : waveSeeds()) seeds.append(seed);

  const QJsonObject wave{{QStringLiteral("seeds"), seeds}};
  const QJsonObject body{{QStringLiteral("waves"), QJsonArray{wave}}};

  m_yandexClient->setToken(m_auth->token());
  QNetworkReply *reply = m_yandexClient->post(
      like ? QStringLiteral("/collection/v1/waves/like")
           : QStringLiteral("/collection/v1/waves/unlike"),
      body);

  if (reply == nullptr) {
    emit feedbackError(QCoreApplication::translate("YaMusic", "Не удалось изменить лайк волны"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply, like]() {
    const QByteArray response = reply->readAll();
    if (reply->error() != QNetworkReply::NoError) {
      QString message = Network::describeReplyError(reply);
      if (!response.isEmpty()) message += " | " + QString::fromUtf8(response);
      emit feedbackError(message);
      reply->deleteLater();
      return;
    }

    emit waveLiked(like);
    reply->deleteLater();
  });
}

void YandexPersonal::shareWave() {
  if (!m_auth->isAuthenticated()) {
    emit feedbackError(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  QJsonArray seeds;
  for (const QString &seed : waveSeeds()) seeds.append(seed);

  m_yandexClient->setToken(m_auth->token());
  QNetworkReply *reply = m_yandexClient->put(
      QStringLiteral("/wave/v1/shares"), QJsonObject{{QStringLiteral("seeds"), seeds}});

  if (reply == nullptr) {
    emit feedbackError(QCoreApplication::translate("YaMusic", "Не удалось поделиться волной"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const QByteArray response = reply->readAll();
    const bool failed = reply->error() != QNetworkReply::NoError;
    reply->deleteLater();

    if (failed) {
      emit feedbackError(QString::fromUtf8(response));
      return;
    }

    const QJsonDocument document = QJsonDocument::fromJson(response);
    const QJsonObject root = document.object();
    QJsonObject payload = root.value(QStringLiteral("result")).toObject();
    if (payload.isEmpty()) payload = root;

    const QString shareId = payload.value(QStringLiteral("shareId")).toString().trimmed();
    if (shareId.isEmpty()) {
      emit feedbackError(QCoreApplication::translate("YaMusic", "В ответе нет ссылки на волну"));
      return;
    }

    emit waveShared(QStringLiteral("https://music.yandex.ru/myvibe/%1").arg(shareId));
  });
}

void YandexPersonal::loadMyWave() {
  loadMyWaveInternal({});
}

void YandexPersonal::loadMoreMyWave(const QString &queueTrackId) {
  const QString trackId = queueTrackId.trimmed();
  if (trackId.isEmpty()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Идентификатор последнего трека для продолжения Wave не задан"));
    return;
  }

  loadMyWaveInternal(trackId);
}

void YandexPersonal::sendMyWaveFeedback(const QString &event, const QString &trackId,
                                         const QString &batchId, qint64 totalPlayedSeconds) {
  if (!m_auth->isAuthenticated()) {
    emit feedbackError(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString type = event.trimmed();
  const QString id = trackId.trimmed();
  const QString batch = batchId.trimmed();
  if (type.isEmpty()) return;
  if (id.isEmpty()) {
    emit feedbackError(QCoreApplication::translate("YaMusic", "Для feedback не указан trackId"));
    return;
  }
  if (batch.isEmpty()) {
    emit feedbackError(QCoreApplication::translate("YaMusic", "Для feedback не указан batchId"));
    return;
  }
  if (type != "trackStarted" && type != "trackFinished" && type != "skip" && type != "dislike"
      && type != "undislike") {
    emit feedbackError(QCoreApplication::translate("YaMusic", "Неподдерживаемый тип feedback"));
    return;
  }

  m_yandexClient->setToken(m_auth->token());

  const QJsonObject body = sessionEvent(type, id, batch, totalPlayedSeconds);

  // Пропуск и дослушивание ждут следующего запроса партии: так сервер
  // подбирает продолжение уже с их учётом.
  if (type == QLatin1String("skip") || type == QLatin1String("trackFinished")) {
    m_deferredFeedbacks.append(body);
    return;
  }

  if (m_waveSessionId.isEmpty()) {
    emit feedbackError(QCoreApplication::translate("YaMusic", "Сессия волны не запущена"));
    return;
  }

  postSessionFeedback(body);
}

void YandexPersonal::setWaveSettings(WaveSettingsController *settings) {
  m_waveSettings = settings;
}

void YandexPersonal::loadMyWaveInternal(const QString &queueTrackId) {
  if (m_loading) return;

  if (!m_auth->isAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  // Первый запуск волны: забираем у сервера варианты настроек и выбор,
  // сделанный в другом клиенте. Дальше работаем с ними из памяти.
  if (queueTrackId.isEmpty() && m_waveSettings != nullptr && !m_waveSettingsLoaded) {
    m_loading = true;
    fetchWaveSettings(queueTrackId);
    return;
  }

  m_loading = true;

  if (queueTrackId.isEmpty()) {
    // Новая волна: своя сессия, отложенные фидбеки прошлой не нужны.
    m_waveSessionId.clear();
    m_clonePending = false;
    m_deferredFeedbacks = QJsonArray();
  }

  // Настройки станции отправляются только перед новой волной: продолжение
  // играет ту же подборку, и лишний запрос ему не нужен.
  if (queueTrackId.isEmpty() && m_waveSettings != nullptr && m_waveSettings->pendingApply()) {
    applyWaveSettings();
    return;
  }

  requestMyWaveTracks(queueTrackId);
}

void YandexPersonal::applyWaveSettings() {
  if (m_waveSettings == nullptr) {
    requestMyWaveTracks({});
    return;
  }

  m_yandexClient->setToken(m_auth->token());
  const int appliedRevision = m_waveSettings->revision();
  QNetworkReply *reply = m_yandexClient->post(
      QStringLiteral("/rotor/station/user:onyourwave/settings3"), m_waveSettings->toJson());

  if (reply == nullptr) {
    requestMyWaveTracks({});
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply, appliedRevision]() {
    const bool applied = reply->error() == QNetworkReply::NoError;
    reply->deleteLater();

    if (applied && m_waveSettings != nullptr) {
      m_waveSettings->markApplied(appliedRevision);
    }

    // Волна должна запуститься даже если настройки применить не удалось:
    // станция продолжит работать с прежними значениями.
    requestMyWaveTracks({});
  });
}

void YandexPersonal::fetchWaveSettings(const QString &queueTrackId) {
  m_yandexClient->setToken(m_auth->token());

  auto finish = [this, queueTrackId]() {
    m_waveSettingsLoaded = true;
    m_loading = false;
    loadMyWaveInternal(queueTrackId);
  };

  QNetworkReply *settingsReply = m_yandexClient->get(QStringLiteral("/rotor/wave/settings"));
  if (settingsReply == nullptr) {
    finish();
    return;
  }

  connect(settingsReply, &QNetworkReply::finished, this,
          [this, settingsReply, finish]() {
            const QByteArray data = settingsReply->readAll();
            settingsReply->deleteLater();

            if (m_waveSettings != nullptr && !data.isEmpty()) {
              const QJsonDocument document = QJsonDocument::fromJson(data);
              if (document.isObject()) m_waveSettings->applyServerSettings(document.object());
            }

            // Выбор из другого клиента читаем после вариантов: по ним
            // сопоставляются seeds последней волны.
            QNetworkReply *lastReply =
                m_yandexClient->get(QStringLiteral("/rotor/wave/last"));
            if (lastReply == nullptr) {
              finish();
              return;
            }

            connect(lastReply, &QNetworkReply::finished, this,
                    [this, lastReply, finish]() {
                      const QByteArray lastData = lastReply->readAll();
                      lastReply->deleteLater();

                      if (m_waveSettings != nullptr && !lastData.isEmpty()) {
                        const QJsonDocument document = QJsonDocument::fromJson(lastData);
                        if (document.isObject()) m_waveSettings->applyLastWave(document.object());
                      }

                      finish();
                    });
          });
}

void YandexPersonal::requestMyWaveTracks(const QString &queueTrackId, bool allowRestart) {
  m_loading = true;
  m_yandexClient->setToken(m_auth->token());

  const bool startingNew = m_waveSessionId.isEmpty();
  const bool cloning = !startingNew && m_clonePending;

  QJsonObject body;
  QString path;

  if (startingNew) {
    // Новая сессия волны: станция и выбранные настройки отдельными сидами.
    QJsonArray seeds;
    seeds.append(QStringLiteral("user:onyourwave"));
    if (m_waveSettings != nullptr) {
      for (const QString &seed : m_waveSettings->seeds()) seeds.append(seed);
    }
    body.insert(QStringLiteral("seeds"), seeds);
    body.insert(QStringLiteral("includeTracksInResponse"), true);
    body.insert(QStringLiteral("includeWaveModel"), true);
    body.insert(QStringLiteral("interactive"), true);
    path = QStringLiteral("/rotor/session/new");
  } else if (cloning) {
    QJsonArray queue;
    if (!queueTrackId.isEmpty()) queue.append(queueTrackId);
    body.insert(QStringLiteral("queue"), queue);
    body.insert(QStringLiteral("includeTracksInResponse"), true);
    body.insert(QStringLiteral("includeWaveModel"), true);
    body.insert(QStringLiteral("interactive"), false);
    path = QStringLiteral("/rotor/session/%1/clone").arg(m_waveSessionId);
    m_clonePending = false;
  } else {
    // Следующая партия: очередь и отложенные фидбеки уходят вместе с ней,
    // чтобы сервер подбирал продолжение уже с их учётом.
    QJsonArray queue;
    if (!queueTrackId.isEmpty()) queue.append(queueTrackId);
    body.insert(QStringLiteral("queue"), queue);
    body.insert(QStringLiteral("includeTracksInResponse"), true);
    if (!m_deferredFeedbacks.isEmpty()) {
      body.insert(QStringLiteral("feedbacks"), m_deferredFeedbacks);
      m_deferredFeedbacks = QJsonArray();
    }
    path = QStringLiteral("/rotor/session/%1/tracks").arg(m_waveSessionId);
  }

  QNetworkReply *reply = m_yandexClient->post(path, body);

  if (reply == nullptr) {
    m_loading = false;
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Не удалось создать запрос My Wave"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this,
          [this, reply, queueTrackId, startingNew, allowRestart]() {
            const QString networkError = Network::describeReplyError(reply);
            const bool failed = reply->error() != QNetworkReply::NoError;
            const QByteArray data = reply->readAll();
            reply->deleteLater();

            m_loading = false;

            if (failed) {
              // Сессия могла истечь: один раз начинаем новую.
              if (!m_waveSessionId.isEmpty() && allowRestart) {
                m_waveSessionId.clear();
                m_clonePending = false;
                m_deferredFeedbacks = QJsonArray();
                requestMyWaveTracks(queueTrackId, false);
                return;
              }
              emit errorOccurred(networkError);
              return;
            }

            QJsonParseError parseError;
            const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);
            if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
              emit errorOccurred(QCoreApplication::translate("YaMusic", "Некорректный ответ My Wave"));
              return;
            }

            const QJsonObject result = unwrapResult(document);
            if (result.isEmpty()) {
              emit errorOccurred(QCoreApplication::translate("YaMusic", "Ответ My Wave пуст"));
              return;
            }

            const QString sessionId = result.value("radioSessionId").toString().trimmed();
            if (!sessionId.isEmpty()) m_waveSessionId = sessionId;

            const QString batchId = result.value("batchId").toString().trimmed();
            const QJsonArray sequence = result.value("sequence").toArray();

            if (sequence.isEmpty()) {
              const QString message =
                  queueTrackId.isEmpty()
                      ? QCoreApplication::translate("YaMusic", "Яндекс Музыка не вернула первую партию My Wave")
                      : QCoreApplication::translate("YaMusic", "Яндекс Музыка не вернула следующую партию My Wave");
              emit errorOccurred(message);
              return;
            }

            QList<Track> tracks;
            for (const QJsonValue &value : sequence) {
              if (!value.isObject()) continue;
              const QJsonObject item = value.toObject();
              const QJsonObject trackObject = item.value("track").toObject();
              if (trackObject.isEmpty()) continue;
              const QString type = item.value("type").toString();
              if (!type.isEmpty() && type != "track") continue;
              const Track track = parseTrack(trackObject);
              if (!track.id.isEmpty()) tracks.append(track);
            }

            if (tracks.isEmpty()) {
              emit errorOccurred(QCoreApplication::translate("YaMusic", "В ответе My Wave нет корректных треков"));
              return;
            }

            saveWaveSession();

            if (startingNew && !m_waveSessionId.isEmpty()) {
              postSessionFeedback(sessionEvent(QStringLiteral("radioStarted"), {}, {}, 0));
            }

            emit myWaveReceived(tracks, batchId);
          });
}

QJsonObject YandexPersonal::sessionEvent(const QString &type, const QString &trackId,
                                         const QString &batchId,
                                         qint64 totalPlayedSeconds) const {
  QJsonObject event;
  event.insert(QStringLiteral("type"), type);
  event.insert(QStringLiteral("timestamp"),
               QDateTime::currentDateTimeUtc().toString(
                   QStringLiteral("yyyy-MM-dd'T'HH:mm:ss.zzz'Z'")));

  if (!trackId.isEmpty()) event.insert(QStringLiteral("trackId"), trackId);
  if (totalPlayedSeconds > 0 || type == QLatin1String("skip") ||
      type == QLatin1String("trackFinished")) {
    event.insert(QStringLiteral("totalPlayedSeconds"), qMax<qint64>(0, totalPlayedSeconds));
  }

  QJsonObject body;
  body.insert(QStringLiteral("event"), event);
  body.insert(QStringLiteral("from"),
              QStringLiteral("desktop-wave_landing_screen-my_wave-radio-default"));
  if (!batchId.isEmpty() && type != QLatin1String("radioStarted")) {
    body.insert(QStringLiteral("batchId"), batchId);
  }
  return body;
}

void YandexPersonal::postSessionFeedback(const QJsonObject &body) {
  if (m_waveSessionId.isEmpty()) return;

  QNetworkReply *reply = m_yandexClient->post(
      QStringLiteral("/rotor/session/%1/feedback/").arg(m_waveSessionId), body);

  if (reply == nullptr) {
    emit feedbackError(QCoreApplication::translate("YaMusic", "Не удалось создать запрос feedback"));
    return;
  }

  const QString type = body.value(QStringLiteral("event")).toObject()
                           .value(QStringLiteral("type")).toString();

  connect(reply, &QNetworkReply::finished, this, [this, reply, type]() {
    const QByteArray response = reply->readAll();
    if (reply->error() != QNetworkReply::NoError) {
      QString message = Network::describeReplyError(reply);
      if (!response.isEmpty()) message += " | " + QString::fromUtf8(response);
      emit feedbackError(message);
      reply->deleteLater();
      return;
    }

    emit feedbackSent(type);
    reply->deleteLater();
  });
}

void YandexPersonal::saveWaveSession() {
  QSettings settings;
  settings.setValue(QStringLiteral("wave/sessionId"), m_waveSessionId);
}

Track YandexPersonal::parseTrack(const QJsonObject &object) const {
  Track track;
  track.id = parseId(object);
  track.title = object.value("title").toString();
  track.coverUri = object.value("coverUri").toString();
  track.durationMs = object.value("durationMs").toInt();
  const QJsonArray artists = object.value("artists").toArray();

  for (const QJsonValue &value : artists) {
    if (!value.isObject()) continue;
    const QJsonObject artistObject = value.toObject();
    Artist artist;
    artist.id = parseId(artistObject);
    artist.name = artistObject.value("name").toString();
    if (!artist.id.isEmpty() || !artist.name.isEmpty()) {
      track.artists.append(artist);
    }
  }

  const QJsonArray albums = object.value("albums").toArray();

  for (const QJsonValue &value : albums) {
    if (!value.isObject()) continue;
    const QJsonObject albumObject = value.toObject();
    Album album;
    album.id = parseId(albumObject);
    album.title = albumObject.value("title").toString();
    album.coverUri = albumObject.value("coverUri").toString();
    album.year = albumObject.value("year").toInt();
    if (!album.id.isEmpty() || !album.title.isEmpty()) {
      track.albums.append(album);
    }
  }

  return track;
}