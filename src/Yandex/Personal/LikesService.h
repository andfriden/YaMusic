#pragma once

#include "../../Models/Track.h"
#include "../YandexServiceBase.h"
#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

class LikesService : public YandexServiceBase {
  Q_OBJECT

public:
  explicit LikesService(YandexAuth *auth, QObject *parent = nullptr);

  void loadLikedTracks(const QString &uid);
  void loadLikedAlbums(const QString &uid);
  void loadLikedArtists(const QString &uid);

  // Список дизлайков нужен только как состояние треков: отдельного
  // раздела для них нет, поэтому из ответа берутся одни id.
  void loadDislikedTracks(const QString &uid);
  void addLike(const QString &uid, const QString &trackId);
  void removeLike(const QString &uid, const QString &trackId);
  void addDislike(const QString &uid, const QString &trackId);
  void removeDislike(const QString &uid, const QString &trackId);
  void addAlbumLike(const QString &uid, const QString &albumId);
  void removeAlbumLike(const QString &uid, const QString &albumId);
  void addArtistLike(const QString &uid, const QString &artistId);
  void removeArtistLike(const QString &uid, const QString &artistId);
  bool isLiked(const QString &trackId) const;
  bool isAlbumLiked(const QString &albumId) const;
  bool isArtistLiked(const QString &artistId) const;
  bool isDisliked(const QString &trackId) const;

  // Локальное оптимистичное состояние: outbox уже сохранил операцию,
  // интерфейс показывает результат сразу, не дожидаясь ответа сервера.
  void applyTrackLikedLocally(const QString &trackId, bool liked);
  void applyTrackDislikedLocally(const QString &trackId, bool disliked);
  void applyAlbumLikedLocally(const QString &albumId, bool liked);
  void applyArtistLikedLocally(const QString &artistId, bool liked);

signals:
  // Результат изменяющей операции для outbox: operation — like_track,
  // dislike_track, like_album, like_artist; httpStatus — HTTP-код ответа
  // (0, если запрос не дошёл) для правила конфликта.
  void mutationFinished(const QString &operation, const QString &targetId, bool ok,
                        const QString &error, int httpStatus);

  void tracksReceived(const QList<Track> &tracks);
  void albumsReceived(const QList<Album> &albums);
  void artistsReceived(const QList<Artist> &artists);
  void loadingChanged(bool loading);
  void errorOccurred(const QString &message);
  void likeChanged(const QString &trackId, bool liked);
  void dislikeChanged(const QString &trackId, bool disliked);
  void dislikesLoaded();
  void albumLikeChanged(const QString &albumId, bool liked);
  void artistLikeChanged(const QString &artistId, bool liked);

private:
  void loadTracksByIds(const QStringList &trackIds);
  void changeLike(const QString &uid, const QString &trackId, bool liked);
  void changeDislike(const QString &uid, const QString &trackId, bool disliked);

  bool m_loadingTracks = false;
  bool m_loadingAlbums = false;
  bool m_loadingArtists = false;
  QSet<QString> m_likedTrackIds;
  QSet<QString> m_dislikedTrackIds;
  QSet<QString> m_likedAlbumIds;
  QSet<QString> m_likedArtistIds;
};