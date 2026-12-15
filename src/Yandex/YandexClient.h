#pragma once

#include "../Models/Account.h"
#include "../Models/Track.h"
#include "Catalog/SearchResult.h"
#include "PlayReport.h"

#include <QJsonObject>
#include <QList>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <QUrlQuery>

class YandexClient : public QObject {
  Q_OBJECT

public:
  explicit YandexClient(QObject *parent = nullptr);

  void setToken(const QString &token);
  bool hasToken() const;

  // «Меньше ИИ»: заголовок X-Yandex-Music-AI-Content-Rate: reduced на
  // запросы ротора. Настройка общая для всех клиентов приложения.
  static void setLessAiEnabled(bool enabled);
  static bool lessAiEnabled();

  // Включённые серверные эксперименты аккаунта (group == "on").
  void loadExperiments();

  QNetworkReply *get(const QString &path);
  QNetworkReply *post(const QString &path, const QJsonObject &body);
  QNetworkReply *put(const QString &path, const QJsonObject &body);
  // PUT/DELETE с JSON-телом: закреплённое и другие методы без form-кодирования.
  QNetworkReply *sendJsonRequest(const QByteArray &verb, const QString &path,
                                 const QJsonObject &body);
  QNetworkReply *postForm(const QString &path, const QUrlQuery &body);
  QNetworkReply *rawPost(const QNetworkRequest &request,
                         const QByteArray &data);

  QNetworkRequest createRequest(const QString &path) const;

  // Приводит путь или абсолютный URL из ответа API к относительному пути
  // API. Разрешены только пути от "/" и https-URL на api.music.yandex.net;
  // для всего остального возвращается пустая строка. Используется там, где
  // адрес приходит из сетевого ответа (блоки лендинга, downloadInfoUrl).
  static QString normalizeApiPath(const QString &pathOrUrl);

  // Внешний URL из ответа API (например, downloadInfoUrl): только https и
  // домены Яндекса. На такие запросы OAuth-токен не отправляется.
  static bool isTrustedExternalUrl(const QUrl &url);
  QNetworkRequest createExternalRequest(const QUrl &url) const;
  QNetworkReply *getExternal(const QUrl &url);

  void getAccountStatus();
  void search(const QString &query, int page = 0);
  void searchSuggest(const QString &part);
  void getTracks(const QStringList &trackIds);

  // Отправляет факт прослушивания на сервер (POST /plays). Так же, как
  // официальный клиент: с контекстом источника (альбом, плейлист, волна),
  // временем начала, прослушанным временем и причиной завершения. Сервер
  // пишет событие в «Историю» и учитывает его в рекомендациях.
  void reportPlays(const PlayReport &report);

signals:
  void requestError(const QString &message);
  void accountReceived(const Account &account);
  void searchReceived(const SearchResults &results);
  void searchSuggestionsReceived(const QStringList &suggestions, const QString &best);
  void tracksReceived(const QList<Track> &tracks);
  void experimentsReceived(const QStringList &enabled);

  // 401 на /account/status: токен больше не принимается сервером.
  void authenticationExpired();

  // true — сервер принял факт прослушивания.
  void playbackReported(bool ok);

private:
  static bool s_lessAiEnabled;

  QNetworkAccessManager m_networkManager;
  QString m_token;
  QPointer<QNetworkReply> m_searchReply;
  QPointer<QNetworkReply> m_suggestReply;
  // q2v не ответил или не дал подсказок — до конца сессии работаем через
  // старый /search/suggest.
  bool m_suggestLegacyFallback = false;
  QPointer<QNetworkReply> m_tracksReply;
};