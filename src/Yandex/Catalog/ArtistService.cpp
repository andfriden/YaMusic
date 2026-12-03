#include "ArtistService.h"

#include "../../Network/ApiError.h"
#include <QCoreApplication>
#include "../Auth/YandexAuth.h"
#include "../Parsers.h"
#include "../YandexClient.h"
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QNetworkReply>
#include <QUrlQuery>
#include <memory>

namespace {
QJsonArray firstArray(const QJsonObject &object, const QStringList &keys) {
  for (const QString &key : keys) {
    const QJsonValue value = object.value(key);
    if (value.isArray()) {
      return value.toArray();
    }
  }
  return {};
}

void restoreArtistName(ArtistDetails &artist) {
  if (!artist.name.isEmpty()) {
    return;
  }
  for (const Track &track : artist.tracks) {
    for (const Artist &trackArtist : track.artists) {
      if ((!artist.id.isEmpty() && trackArtist.id == artist.id) || artist.id.isEmpty()) {
        if (!trackArtist.name.isEmpty()) {
          artist.name = trackArtist.name;
          return;
        }
      }
    }
  }
}

void restoreArtistArtwork(ArtistDetails &artist) {
  if (!artist.coverUri.isEmpty()) {
    return;
  }
  for (const Track &track : artist.tracks) {
    for (const Artist &trackArtist : track.artists) {
      if (trackArtist.coverUri.isEmpty()) continue;
      if (!artist.id.isEmpty() && !trackArtist.id.isEmpty() && trackArtist.id != artist.id)
        continue;
      artist.coverUri = trackArtist.coverUri;
      return;
    }
  }
  for (const Track &track : artist.tracks) {
    for (const Artist &trackArtist : track.artists) {
      if (!trackArtist.coverUri.isEmpty()) {
        artist.coverUri = trackArtist.coverUri;
        return;
      }
    }
  }
}

void restoreSimilarArtistArtwork(ArtistDetails &artist) {
  QList<Artist> unique;
  for (const Artist &similar : artist.similarArtists) {
    if (similar.id.isEmpty()) continue;
    bool duplicate = false;
    for (const Artist &existing : unique) {
      if (existing.id == similar.id) {
        duplicate = true;
        break;
      }
    }
    if (!duplicate) {
      unique.append(similar);
    }
  }
  artist.similarArtists = unique;
}
} // namespace

ArtistService::ArtistService(YandexAuth *auth, QObject *parent) : YandexServiceBase(auth, parent) {}

// TODO(YM-2246): вынести общую логику разбора ответа (parseError + unwrapResult) в общие хелперы
void ArtistService::loadArtistAlbums(const QString &id) {
  if (!ensureAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString artistId = id.trimmed();

  if (artistId.isEmpty()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "ID исполнителя не указан"));
    return;
  }

  // L1-кэш: отдаём сразу, если данные ещё свежие.
  const QString cacheKey = "albums/" + artistId;
  QList<Album> cached;
  if (m_albumsCache.get(cacheKey, cached)) {
    emit artistAlbumsReceived(artistId, cached);
    return;
  }

  // Так же, как официальный клиент: студийные альбомы и остальное берутся
  // из блоков страницы артиста, а не из общей ленты direct-albums.
  const QStringList blocks = {QStringLiteral("artist-studio-albums"),
                              QStringLiteral("artist-albums")};
  auto remaining = std::make_shared<int>(blocks.size());
  auto albums = std::make_shared<QList<Album>>();

  auto finish = [this, artistId, cacheKey, remaining, albums]() {
    if (--*remaining > 0) return;

    if (albums->isEmpty()) {
      requestDirectAlbums(artistId, cacheKey);
      return;
    }

    std::stable_sort(albums->begin(), albums->end(), [](const Album &left, const Album &right) {
      return left.year > right.year;
    });

    m_albumsCache.put(cacheKey, *albums);
    emit artistAlbumsReceived(artistId, *albums);
  };

  for (const QString &block : blocks) {
    QNetworkReply *reply = m_yandexClient->get(
        QStringLiteral("/artists/%1/blocks/%2").arg(artistId, block));

    if (reply == nullptr) {
      finish();
      continue;
    }

    connect(reply, &QNetworkReply::finished, this,
            [this, reply, albums, finish]() {
              const QByteArray data = reply->readAll();
              const bool ok = reply->error() == QNetworkReply::NoError;
              reply->deleteLater();

              if (!ok) {
                finish();
                return;
              }

              const QJsonDocument document = QJsonDocument::fromJson(data);
              const QJsonObject root = document.object();
              QJsonArray items = root.value(QStringLiteral("items")).toArray();
              if (items.isEmpty()) items = root.value(QStringLiteral("result")).toObject()
                                                .value(QStringLiteral("items")).toArray();

              for (const QJsonValue &value : items) {
                if (!value.isObject()) continue;
                const QJsonObject item = value.toObject();
                const QString type = item.value(QStringLiteral("type")).toString();
                if (!type.isEmpty() && type != QLatin1String("album_item")) continue;

                const QJsonObject itemData = item.value(QStringLiteral("data")).toObject();
                QJsonObject albumObject = itemData.value(QStringLiteral("album")).toObject();
                if (albumObject.isEmpty()) albumObject = itemData;
                if (!albumObject.contains(QStringLiteral("artists")) &&
                    itemData.value(QStringLiteral("artists")).isArray()) {
                  albumObject.insert(QStringLiteral("artists"),
                                     itemData.value(QStringLiteral("artists")));
                }

                const Album album = ::parseAlbum(albumObject);
                if (album.id.isEmpty()) continue;

                bool duplicate = false;
                for (const Album &existing : *albums) {
                  if (existing.id == album.id) {
                    duplicate = true;
                    break;
                  }
                }
                if (!duplicate) albums->append(album);
              }

              finish();
            });
  }
}

void ArtistService::requestDirectAlbums(const QString &artistId, const QString &cacheKey) {
  QUrlQuery query;
  query.addQueryItem("page", "0");
  query.addQueryItem("pageSize", "100");
  query.addQueryItem("sortBy", "rating");

  const QString path =
      QStringLiteral("/artists/%1/direct-albums?").arg(artistId) + query.toString(QUrl::FullyEncoded);
  QNetworkReply *reply = m_yandexClient->get(path);

  connect(reply, &QNetworkReply::finished, this, [this, reply, artistId, cacheKey]() {
    const QByteArray data = reply->readAll();

    if (reply->error() != QNetworkReply::NoError) {
      const QString message = Network::describeReplyError(reply);
      reply->deleteLater();
      emit errorOccurred(message);
      return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
      reply->deleteLater();
      emit errorOccurred(QCoreApplication::translate("YaMusic", "Некорректный ответ альбомов исполнителя"));
      return;
    }

    const QJsonObject result = unwrapResult(document);
    const QJsonArray albumsArray = firstArray(result, {"albums", "items"});
    QList<Album> albums;

    for (const QJsonValue &value : albumsArray) {
      if (!value.isObject()) continue;
      const Album album = ::parseAlbum(value.toObject());
      if (album.id.isEmpty()) continue;
      albums.append(album);
    }

    reply->deleteLater();
    m_albumsCache.put(cacheKey, albums);
    emit artistAlbumsReceived(artistId, albums);
  });
}

void ArtistService::loadSimilarArtists(const QString &id) {
  if (!ensureAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString artistId = id.trimmed();

  if (artistId.isEmpty()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "ID исполнителя не указан"));
    return;
  }

  QNetworkReply *reply = m_yandexClient->get(QStringLiteral("/artists/%1/similar").arg(artistId));

  connect(reply, &QNetworkReply::finished, this, [this, reply, artistId]() {
    const QByteArray data = reply->readAll();

    if (reply->error() != QNetworkReply::NoError) {
      reply->deleteLater();
      emit errorOccurred(Network::describeReplyError(reply));
      return;
    }

    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
      reply->deleteLater();
      emit errorOccurred(QCoreApplication::translate("YaMusic", "Некорректный ответ похожих исполнителей"));
      return;
    }

    const QJsonObject result = unwrapResult(document);
    QJsonArray artists =
        firstArray(result, {"similarArtists", "similar_artists", "artists", "similar", "items"});

    if (artists.isEmpty() && result.value("similarArtists").isObject()) {
      const QJsonObject similarObject = result.value("similarArtists").toObject();
      artists = firstArray(similarObject, {"artists", "items"});
    }

    QList<Artist> similar;
    for (const QJsonValue &value : artists) {
      if (!value.isObject()) continue;
      const Artist artist = ::parseArtist(value.toObject());
      if (artist.id.isEmpty() || artist.name.isEmpty()) continue;
      similar.append(artist);
    }

    reply->deleteLater();
    emit similarArtistsReceived(artistId, similar);
  });
}

void ArtistService::loadArtist(const QString &id) {
  if (!ensureAuthenticated()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "Токен Яндекс Музыки не установлен"));
    return;
  }

  const QString artistId = id.trimmed();

  if (artistId.isEmpty()) {
    emit errorOccurred(QCoreApplication::translate("YaMusic", "ID исполнителя не указан"));
    return;
  }

  requestFamiliar(artistId);

  // L1-кэш: отдаём сразу, если данные ещё свежие.
  ArtistDetails cachedArtist;
  if (m_artistCache.get(artistId, cachedArtist)) {
    emit artistReceived(cachedArtist);
    return;
  }

  // Догружаем популярные альбомы, последний релиз и похожих исполнителей параллельно.
  // Ждём все три ответа через счётчик completed, затем собираем финальный объект.
  auto loadAdditionalData = [this, artistId](const ArtistDetails &sourceArtist) {
    auto artistData = std::make_shared<ArtistDetails>(sourceArtist);
    auto completed = std::make_shared<int>(0);

    auto finalize = [this, artistData, artistId, completed]() {
      ++(*completed);
      if (*completed < 3) {
        return;
      }

      restoreArtistName(*artistData);
      restoreArtistArtwork(*artistData);
      restoreSimilarArtistArtwork(*artistData);
      m_artistCache.put(artistId, *artistData);
      emit artistReceived(*artistData);
    };

    QUrlQuery popularQuery;
    popularQuery.addQueryItem("page", "0");
    popularQuery.addQueryItem("pageSize", "5");
    popularQuery.addQueryItem("sortBy", "rating");

    const auto popularAlbumsPath = QStringLiteral("/artists/%1/direct-albums?").arg(artistId) +
                                   popularQuery.toString(QUrl::FullyEncoded);
    QNetworkReply *popularAlbumsReply = m_yandexClient->get(popularAlbumsPath);

    connect(popularAlbumsReply, &QNetworkReply::finished, this,
            [artistData, popularAlbumsReply, finalize]() {
              const QByteArray data = popularAlbumsReply->readAll();

              if (popularAlbumsReply->error() == QNetworkReply::NoError) {
                QJsonParseError parseError;
                const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

                if (parseError.error == QJsonParseError::NoError && document.isObject()) {
                  const QJsonObject result = unwrapResult(document);
                  const QJsonArray albums = firstArray(result, {"albums", "items"});

                  for (const QJsonValue &value : albums) {
                    if (!value.isObject()) continue;
                    const Album album = ::parseAlbum(value.toObject());
                    if (!album.id.isEmpty()) {
                      artistData->popularAlbums.append(album);
                    }
                  }
                }
              }

              popularAlbumsReply->deleteLater();
              finalize();
            });

    QUrlQuery newestQuery;
    newestQuery.addQueryItem("page", "0");
    newestQuery.addQueryItem("pageSize", "1");
    newestQuery.addQueryItem("sortBy", "year");

    const auto newestAlbumPath = QStringLiteral("/artists/%1/direct-albums?").arg(artistId) +
                                 newestQuery.toString(QUrl::FullyEncoded);
    QNetworkReply *newestAlbumReply = m_yandexClient->get(newestAlbumPath);

    connect(newestAlbumReply, &QNetworkReply::finished, this,
            [artistData, newestAlbumReply, finalize]() {
              const QByteArray data = newestAlbumReply->readAll();

              if (newestAlbumReply->error() == QNetworkReply::NoError) {
                QJsonParseError parseError;
                const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

                if (parseError.error == QJsonParseError::NoError && document.isObject()) {
                  const QJsonObject result = unwrapResult(document);
                  const QJsonArray albums = firstArray(result, {"albums", "items"});

                  if (!albums.isEmpty() && albums.first().isObject()) {
                    artistData->newRelease = ::parseAlbum(albums.first().toObject());
                  }
                }
              }

              newestAlbumReply->deleteLater();
              finalize();
            });

    const auto similarPath = QStringLiteral("/artists/%1/similar").arg(artistId);
    QNetworkReply *similarReply = m_yandexClient->get(similarPath);

    connect(similarReply, &QNetworkReply::finished, this, [artistData, similarReply, finalize]() {
      const QByteArray data = similarReply->readAll();

      if (similarReply->error() == QNetworkReply::NoError) {
        QJsonParseError parseError;
        const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

        if (parseError.error == QJsonParseError::NoError && document.isObject()) {
          const QJsonObject result = unwrapResult(document);
          QJsonArray artists =
              firstArray(result, {"similarArtists", "similar_artists", "artists", "similar", "items"});

          // API иногда прячет список в под-объекте similarArtists.
          if (artists.isEmpty() && result.value("similarArtists").isObject()) {
            const QJsonObject similarObject = result.value("similarArtists").toObject();
            artists = firstArray(similarObject, {"artists", "items"});
          }

          for (const QJsonValue &value : artists) {
            if (!value.isObject()) continue;
            const Artist similarArtist = ::parseArtist(value.toObject());
            if (similarArtist.id.isEmpty() || similarArtist.name.isEmpty()) continue;
            bool duplicate = false;
            for (const Artist &existing : artistData->similarArtists) {
              if (existing.id == similarArtist.id) {
                duplicate = true;
                break;
              }
            }
            if (!duplicate) {
              artistData->similarArtists.append(similarArtist);
            }
          }
        }
      }

      similarReply->deleteLater();
      finalize();
    });
  };

  const auto infoPath = QStringLiteral("/artists/%1/brief-info").arg(artistId);
  QNetworkReply *infoReply = m_yandexClient->get(infoPath);

  connect(infoReply, &QNetworkReply::finished, this,
          [this, infoReply, artistId, loadAdditionalData]() {
            const QByteArray data = infoReply->readAll();

            if (infoReply->error() != QNetworkReply::NoError) {
              emit errorOccurred(Network::describeReplyError(infoReply));
              infoReply->deleteLater();
              return;
            }

            QJsonParseError parseError;
            const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

            if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
              emit errorOccurred(QCoreApplication::translate("YaMusic", "Некорректный ответ исполнителя"));
              infoReply->deleteLater();
              return;
            }

            const QJsonObject root = document.object();
            QJsonObject artistObject;

            // API возвращает либо {"result": {...}}, либо сам объект напрямую.
            if (root.value("result").isObject()) {
              artistObject = root.value("result").toObject();
            } else {
              artistObject = root;
            }

            if (artistObject.isEmpty()) {
              emit errorOccurred(QCoreApplication::translate("YaMusic", "Ответ исполнителя пуст"));
              infoReply->deleteLater();
              return;
            }

            ArtistDetails artist;
            artist.id = parseId(artistObject);

            if (artist.id.isEmpty()) {
              artist.id = artistId;
            }

            artist.name = artistObject.value("name").toString();
            artist.description = artistObject.value("description").toString();
            artist.coverUri = parseCoverUri(artistObject);
            const QJsonArray genres = artistObject.value("genres").toArray();

            for (const QJsonValue &value : genres) {
              if (!value.isString()) continue;
              const QString genre = value.toString().trimmed();
              if (!genre.isEmpty()) {
                artist.genres.append(genre);
              }
            }

            const QJsonArray popularTracks = artistObject.value("popularTracks").toArray();

            for (const QJsonValue &value : popularTracks) {
              if (!value.isObject()) continue;
              const Track track = ::parseTrack(value.toObject());
              if (!track.id.isEmpty()) {
                artist.tracks.append(track);
              }
            }

            infoReply->deleteLater();
            restoreArtistName(artist);
            restoreArtistArtwork(artist);

            // В brief-info часто нет популярных треков — тогда тянем их отдельным запросом.
            if (artist.tracks.isEmpty()) {
              const auto tracksPath = QStringLiteral("/artists/%1/tracks").arg(artistId);
              QNetworkReply *tracksReply = m_yandexClient->get(tracksPath);

              connect(tracksReply, &QNetworkReply::finished, this,
                      [this, tracksReply, artist, loadAdditionalData]() mutable {
                        const QByteArray data = tracksReply->readAll();

                        if (tracksReply->error() != QNetworkReply::NoError) {
                          emit errorOccurred(Network::describeReplyError(tracksReply));
                          tracksReply->deleteLater();
                          return;
                        }

                        QJsonParseError parseError;
                        const QJsonDocument document = QJsonDocument::fromJson(data, &parseError);

                        if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
                          emit errorOccurred(QCoreApplication::translate("YaMusic", "Некорректный ответ треков исполнителя"));
                          tracksReply->deleteLater();
                          return;
                        }

                        const QJsonObject result = unwrapResult(document);
                        QJsonArray tracks = firstArray(result, {"tracks", "popularTracks"});

                        // Fallback: треки могут лежать прямо в корне ответа.
                        if (tracks.isEmpty()) {
                          const QJsonObject root = document.object();
                          const QJsonValue rootTracks = root.value("tracks");
                          if (rootTracks.isArray()) {
                            tracks = rootTracks.toArray();
                          }
                        }

                        for (const QJsonValue &value : tracks) {
                          if (!value.isObject()) continue;
                          const Track track = ::parseTrack(value.toObject());
                          if (!track.id.isEmpty()) {
                            artist.tracks.append(track);
                          }
                        }

                        restoreArtistName(artist);
                        restoreArtistArtwork(artist);
                        tracksReply->deleteLater();
                        loadAdditionalData(artist);
                      });
              return;
            }

            restoreArtistName(artist);
            restoreArtistArtwork(artist);
            loadAdditionalData(artist);
          });
}
void ArtistService::requestFamiliar(const QString &artistId) {
  QNetworkReply *reply = m_yandexClient->get(
      QStringLiteral("/artists/%1/familiar-you/info?withWaveInfo=true&withCollectionInfo=true")
          .arg(artistId));

  if (reply == nullptr) return;

  connect(reply, &QNetworkReply::finished, this, [this, reply, artistId]() {
    const QByteArray data = reply->readAll();
    const bool ok = reply->error() == QNetworkReply::NoError;
    reply->deleteLater();

    if (!ok) return;

    const QJsonDocument document = QJsonDocument::fromJson(data);
    const QJsonObject result = unwrapResult(document);
    if (result.isEmpty()) return;

    const int collectionTracks =
        result.value(QStringLiteral("collection")).toObject()
            .value(QStringLiteral("trackCount")).toInt();
    const int collectionAlbums =
        result.value(QStringLiteral("collection")).toObject()
            .value(QStringLiteral("albumCount")).toInt();
    const int waveTracks =
        result.value(QStringLiteral("wave")).toObject()
            .value(QStringLiteral("trackCount")).toInt();

    emit artistFamiliarReceived(artistId, collectionTracks + waveTracks, collectionAlbums);
  });
}
