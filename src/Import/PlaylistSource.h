#pragma once

#include "ImportPlaylistLink.h"
#include "ImportedPlaylist.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QPointer>

class QNetworkReply;

// Загружает страницу внешнего плейлиста и отдаёт разобранный список треков.
// Сеть и разбор разделены: разбор проверяется тестами на сохранённых
// страницах (ImportPageParser), здесь только запрос и сообщения об ошибках.
class PlaylistSource : public QObject {
  Q_OBJECT

public:
  explicit PlaylistSource(QObject *parent = nullptr);

  void fetch(const ImportPlaylistLink &link);
  void abort();

signals:
  void fetched(const ImportedPlaylist &playlist);
  void failed(const QString &message);

private:
  void handleFinished(QNetworkReply *reply, ImportPlaylistLink::Source source);

  QNetworkAccessManager m_network;
  QPointer<QNetworkReply> m_reply;
};
