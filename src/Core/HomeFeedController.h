#pragma once

#include <QJsonArray>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>

class YandexAuth;
class PinsService;
class PersonalController;
class PersonalLanding;

// Закреплённое в сайдбаре, «Смотреть всё» у блоков лендинга и вкладки
// главной. Навигацию выполняет AppController по сигналам контроллера.
class HomeFeedController : public QObject {
  Q_OBJECT

public:
  HomeFeedController(YandexAuth *auth, PinsService *pins, PersonalLanding *landing,
                     PersonalController *personal, QObject *parent = nullptr);

  QVariantList pins() const;
  QVariantList entities() const;
  QString entitiesTitle() const;
  bool entitiesLoading() const;

  QStringList landingTabs() const;
  int landingTabIndex() const;

  Q_INVOKABLE void loadPins();
  Q_INVOKABLE void setPinned(const QString &target, bool pinned);
  Q_INVOKABLE void openPin(const QString &target);

  Q_INVOKABLE void openViewAll(const QString &target, const QString &title);
  Q_INVOKABLE void openEntity(int index);

  Q_INVOKABLE void selectLandingTab(int index);

signals:
  void pinsChanged();
  void entitiesChanged();
  void entitiesTitleChanged();
  void landingTabsChanged();
  void entitiesPageRequested();

  // Навигация: выполняет владелец страниц.
  void albumRequested(const QString &albumId);
  void artistRequested(const QString &artistId);
  void playlistRequested(const QString &uid, int kind);
  void myWaveRequested();

  void statusChanged(const QString &message);

private:
  void rebuildEntities(const QJsonArray &items);

  YandexAuth *m_auth = nullptr;
  PinsService *m_pinsService = nullptr;
  PersonalLanding *m_personalLanding = nullptr;
  PersonalController *m_personalController = nullptr;

  QVariantList m_pins;
  QVariantList m_entities;
  QString m_entitiesTitle;
  bool m_entitiesLoading = false;
};
