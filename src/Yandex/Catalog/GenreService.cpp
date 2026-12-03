#include "GenreService.h"

#include "../../Network/ApiError.h"
#include <QCoreApplication>
#include "../Auth/YandexAuth.h"
#include "../Parsers.h"
#include "../YandexClient.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QJsonValue>
#include <QNetworkReply>

namespace {
Genre parseGenre(const QJsonObject &object) {
  Genre genre;
  genre.id = object.value("id").toString();
  genre.title = object.value("title").toString();
  genre.fullTitle = object.value("fullTitle").toString();
  genre.urlPart = object.value("urlPart").toString();
  genre.color = object.value("color").toString();
  genre.showInMenu = object.value("showInMenu").toBool(false);
  const QJsonObject images = object.value("images").toObject();
  genre.image208 = images.value("208x208").toString();
  genre.image300 = images.value("300x300").toString();
  const QJsonArray subGenres = object.value("subGenres").toArray();
  genre.subGenres.reserve(subGenres.size());
  for (const QJsonValue &value : subGenres) {
    if (!value.isObject()) continue;
    const Genre subGenre = parseGenre(value.toObject());
    if (subGenre.id.isEmpty()) continue;
    genre.subGenres.append(subGenre);
  }
  return genre;
}

QList<Genre> parseGenres(const QJsonArray &genresArray) {
  QList<Genre> genres;
  genres.reserve(genresArray.size());
  for (const QJsonValue &value : genresArray) {
    if (!value.isObject()) continue;
    const Genre genre = parseGenre(value.toObject());
    if (genre.id.isEmpty()) continue;
    genres.append(genre);
  }
  return genres;
}
} // namespace

GenreService::GenreService(YandexAuth *auth, QObject *parent) : YandexServiceBase(auth, parent) {}

// TODO(YM-2248): сузить возвращаемые поля жанра — сейчас качается почти весь объект
void GenreService::loadGenres() {
  if (!ensureAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  QNetworkReply *reply = m_yandexClient->get("/genres");

  if (reply == nullptr) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Не удалось загрузить жанры"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply]() {
    const QByteArray data = reply->readAll();

    if (reply->error() != QNetworkReply::NoError) {
      emit errorOccurred(Network::describeReplyError(reply));
      reply->deleteLater();
      return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
      emit errorOccurred(QCoreApplication::translate("YaMusic", "Некорректный JSON жанров"));
      reply->deleteLater();
      return;
    }

    const QJsonValue resultValue = document.object().value("result");

    if (!resultValue.isArray()) {
      emit errorOccurred(QCoreApplication::translate("YaMusic", "В ответе отсутствует список жанров"));
      reply->deleteLater();
      return;
    }

    const QList<Genre> genres = parseGenres(resultValue.toArray());
    emit genresReceived(genres);
    reply->deleteLater();
  });
}

void GenreService::loadTagPlaylistIds(const QString &tagId) {
  if (!ensureAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString trimmedTagId = tagId.trimmed();

  if (trimmedTagId.isEmpty()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Идентификатор поджанра не указан"));
    return;
  }

  const auto path = QStringLiteral("/tags/%1/playlist-ids").arg(trimmedTagId);
  QNetworkReply *reply = m_yandexClient->get(path);

  if (reply == nullptr) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Не удалось загрузить плейлисты поджанра"));
    return;
  }

  connect(reply, &QNetworkReply::finished, this, [this, reply, trimmedTagId]() {
    const QByteArray data = reply->readAll();

    if (reply->error() != QNetworkReply::NoError) {
      emit errorOccurred(Network::describeReplyError(reply));
      reply->deleteLater();
      return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
      emit errorOccurred(QCoreApplication::translate("YaMusic", "Некорректный ответ плейлистов поджанра"));
      reply->deleteLater();
      return;
    }

    const QJsonObject result = unwrapResult(document);
    const QJsonArray ids = result.value("ids").toArray();
    QList<QPair<QString, int>> playlists;
    playlists.reserve(ids.size());

    for (const QJsonValue &value : ids) {
      if (!value.isObject()) continue;
      const QJsonObject obj = value.toObject();
      const qint64 uid = obj.value("uid").toInteger();
      const int kind = obj.value("kind").toInt();
      if (uid <= 0 || kind <= 0) continue;
      playlists.append(qMakePair(QString::number(uid), kind));
    }

    emit tagPlaylistIdsReceived(trimmedTagId, playlists);
    reply->deleteLater();
  });
}