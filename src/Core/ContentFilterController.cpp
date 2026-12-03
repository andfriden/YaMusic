#include "ContentFilterController.h"

#include "../Yandex/Catalog/AiService.h"
#include "../Yandex/Catalog/CensorService.h"
#include "../Yandex/Catalog/TrackListModelBase.h"
#include "../Yandex/YandexClient.h"

#include <QSettings>

ContentFilterController::ContentFilterController(QObject *parent)
    : QObject(parent),
      m_aiService(new AiService(this)),
      m_censorService(new CensorService(this)) {
  QSettings settings;
  m_hideAiTracks = settings.value(QStringLiteral("content/hideAiTracks"), false).toBool();
  m_autoDislikeAiTracks =
      settings.value(QStringLiteral("content/autoDislikeAi"), false).toBool();
  m_skipAiTracks = settings.value(QStringLiteral("content/skipAi"), false).toBool();
  m_lessAi = settings.value(QStringLiteral("content/lessAi"), false).toBool();
  YandexClient::setLessAiEnabled(m_lessAi);

  // Скрытие ИИ-треков: общий фильтр моделей пересобирает все списки сразу.
  TrackListModelBase::setTrackFilter([this](const Track &track) {
    if (!m_hideAiTracks) {
      return true;
    }

    return !isAiTrack(track);
  });

  connect(m_aiService, &AiService::listChanged, this, [this]() {
    ++m_aiRevision;
    // Список ИИ-артистов пришёл — пересобираем отфильтрованные списки.
    TrackListModelBase::refreshTrackFilters();
    emit aiChanged();
  });

  connect(m_censorService, &CensorService::listChanged, this, [this]() {
    ++m_censorRevision;
    emit censorChanged();
  });

  // База ИИ-артистов: поднимаем дисковый кэш и обновляем из сети при запуске.
  m_aiService->refresh();
}

ContentFilterController::~ContentFilterController() {
  // Модели могут пережить контроллер: снимаем лямбду, захватившую this.
  TrackListModelBase::setTrackFilter({});
}

CensorService *ContentFilterController::censorService() const {
  return m_censorService;
}

bool ContentFilterController::isAiArtist(const QString &artistId) const {
  return m_aiService->isAiArtist(artistId);
}

bool ContentFilterController::isAiTrack(const Track &track) const {
  for (const Artist &artist : track.artists) {
    if (!artist.id.trimmed().isEmpty() && m_aiService->isAiArtist(artist.id)) {
      return true;
    }
  }

  return false;
}

bool ContentFilterController::isTrackUncensored(const QString &trackId) const {
  return !m_censorService->replacementUrl(trackId).isEmpty();
}

bool ContentFilterController::hideAiTracks() const {
  return m_hideAiTracks;
}

void ContentFilterController::setHideAiTracks(bool enabled) {
  if (m_hideAiTracks == enabled) return;

  m_hideAiTracks = enabled;

  QSettings settings;
  settings.setValue(QStringLiteral("content/hideAiTracks"), enabled);

  TrackListModelBase::refreshTrackFilters();

  emit hideAiTracksChanged();
}

bool ContentFilterController::autoDislikeAiTracks() const {
  return m_autoDislikeAiTracks;
}

void ContentFilterController::setAutoDislikeAiTracks(bool enabled) {
  if (m_autoDislikeAiTracks == enabled) return;

  m_autoDislikeAiTracks = enabled;

  QSettings settings;
  settings.setValue(QStringLiteral("content/autoDislikeAi"), enabled);

  emit autoDislikeAiTracksChanged();
}

bool ContentFilterController::skipAiTracks() const {
  return m_skipAiTracks;
}

void ContentFilterController::setSkipAiTracks(bool enabled) {
  if (m_skipAiTracks == enabled) return;

  m_skipAiTracks = enabled;

  QSettings settings;
  settings.setValue(QStringLiteral("content/skipAi"), enabled);

  emit skipAiTracksChanged();
}

bool ContentFilterController::lessAi() const {
  return m_lessAi;
}

void ContentFilterController::setLessAi(bool enabled) {
  if (m_lessAi == enabled) return;

  m_lessAi = enabled;
  YandexClient::setLessAiEnabled(enabled);

  QSettings settings;
  settings.setValue(QStringLiteral("content/lessAi"), enabled);

  emit lessAiChanged();
}

int ContentFilterController::aiRevision() const {
  return m_aiRevision;
}

int ContentFilterController::censorRevision() const {
  return m_censorRevision;
}
