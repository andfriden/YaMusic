#include "PlaylistSource.h"

#include "ImportPageParser.h"

#include <QCoreApplication>
#include <QNetworkReply>
#include <QNetworkRequest>

namespace {

constexpr int TransferTimeoutMs = 20000;

QString sourceLabel(ImportPlaylistLink::Source source) {
  switch (source) {
  case ImportPlaylistLink::Source::Spotify:
    return QStringLiteral("Spotify");
  case ImportPlaylistLink::Source::AppleMusic:
    return QStringLiteral("Apple Music");
  case ImportPlaylistLink::Source::YouTube:
    return QStringLiteral("YouTube Music");
  case ImportPlaylistLink::Source::Invalid:
    break;
  }

  return QString();
}

} // namespace

PlaylistSource::PlaylistSource(QObject *parent) : QObject(parent) {}

void PlaylistSource::fetch(const ImportPlaylistLink &link) {
  abort();

  if (link.source == ImportPlaylistLink::Source::Invalid || link.requestUrl.isEmpty()) {
    emit failed(QCoreApplication::translate("YaMusic", "Не удалось разобрать ссылку на плейлист"));
    return;
  }

  QNetworkRequest request{QUrl(link.requestUrl)};

  // Сервисы отдают полную страницу только браузерному клиенту.
  request.setHeader(QNetworkRequest::UserAgentHeader,
                    QStringLiteral("Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) "
                                   "AppleWebKit/537.36 (KHTML, like Gecko) "
                                   "Chrome/131.0 Safari/537.36"));
  request.setRawHeader("Accept-Language", "ru-RU,ru;q=0.9,en-US;q=0.8,en;q=0.7");
  request.setRawHeader("Accept", "text/html,application/xhtml+xml,application/json;q=0.9,*/*;q=0.8");
  request.setTransferTimeout(TransferTimeoutMs);
  request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                       QNetworkRequest::NoLessSafeRedirectPolicy);

  m_reply = m_network.get(request);

  if (m_reply.isNull()) {
    emit failed(QCoreApplication::translate("YaMusic", "Не удалось открыть страницу плейлиста"));
    return;
  }

  const ImportPlaylistLink::Source source = link.source;

  connect(m_reply, &QNetworkReply::finished, this,
          [this, reply = m_reply.data(), source]() { handleFinished(reply, source); });
}

void PlaylistSource::abort() {
  if (m_reply.isNull()) return;

  disconnect(m_reply, nullptr, this, nullptr);
  m_reply->abort();
  m_reply->deleteLater();
  m_reply.clear();
}

void PlaylistSource::handleFinished(QNetworkReply *reply, ImportPlaylistLink::Source source) {
  if (reply == nullptr) return;

  reply->deleteLater();
  m_reply.clear();

  const QString label = sourceLabel(source);

  if (reply->error() != QNetworkReply::NoError) {
    const int status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (status == 451) {
      emit failed(QCoreApplication::translate("YaMusic",
                                              "%1 не отдаёт этот плейлист из вашего региона")
                      .arg(label));
      return;
    }

    if (reply->error() == QNetworkReply::TimeoutError) {
      emit failed(QCoreApplication::translate("YaMusic", "%1 не ответил за %2 секунд")
                      .arg(label)
                      .arg(TransferTimeoutMs / 1000));
      return;
    }

    emit failed(QCoreApplication::translate("YaMusic", "Не удалось открыть страницу %1: %2")
                    .arg(label, reply->errorString()));
    return;
  }

  const QByteArray html = reply->readAll();
  ImportedPlaylist playlist;

  bool ok = false;

  switch (source) {
  case ImportPlaylistLink::Source::Spotify:
    ok = ImportPageParser::parseSpotify(html, playlist);
    break;
  case ImportPlaylistLink::Source::AppleMusic:
    ok = ImportPageParser::parseAppleMusic(html, playlist);
    break;
  case ImportPlaylistLink::Source::YouTube:
    ok = ImportPageParser::parseYouTubeMusic(html, playlist);
    break;
  case ImportPlaylistLink::Source::Invalid:
    break;
  }

  if (!ok || playlist.tracks.isEmpty()) {
    if (source == ImportPlaylistLink::Source::Spotify &&
        ImportPageParser::spotifyUnavailableInRegion(html)) {
      emit failed(QCoreApplication::translate("YaMusic",
                                              "%1 не отдаёт этот плейлист из вашего региона")
                      .arg(label));
      return;
    }

    emit failed(QCoreApplication::translate(
        "YaMusic", "%1 не отдал список треков: страница изменилась или доступ ограничен")
                    .arg(label));
    return;
  }

  emit fetched(playlist);
}
