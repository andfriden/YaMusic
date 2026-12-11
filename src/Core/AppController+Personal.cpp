#include "AppController.h"

void AppController::loadMyWave() {
  m_personalController->loadMyWave();
}

void AppController::loadMoreMyWave() {
  m_personalController->loadMoreMyWave();
}

void AppController::loadRecommendations() {
  m_personalController->loadRecommendations();
}

void AppController::loadWheel() {
  m_personalController->loadWheel();
}

QVariantList AppController::wheelItems() const {
  return m_personalController->wheelItems();
}

int AppController::recommendationsRevision() const {
  return m_recommendationsRevision;
}

QVariantList AppController::newReleasesAlbums() const {
  return m_personalController->newReleasesAlbums();
}
