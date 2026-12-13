#pragma once

#include "../../Yandex/Catalog/TrackListModelBase.h"
#include "../Track.h"

#include <QHash>
#include <QList>
#include <QVariant>

class MyWaveModel final : public TrackListModelBase {
    Q_OBJECT

  public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        TitleRole,
    VersionRole,
        ArtistRole,
        ArtistIdRole,
        AlbumRole,
        AlbumIdRole,
        CoverUriRole,
        DurationMsRole,
        // Все исполнители трека: список карт {"id", "name"} для ссылок в строке.
        ArtistsRole
      };

    explicit MyWaveModel(QObject *parent = nullptr);

    QVariant data(
        const QModelIndex &index,
        int role = Qt::DisplayRole) const override;

    QHash<int, QByteArray> roleNames() const override;

    void setTracks(const QList<Track> &tracks);

    void appendTracks(const QList<Track> &tracks);

    Track lastTrack() const;
};