#pragma once

#include "GlobalHotkeyBackend.h"

#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <functional>

// Настраиваемые глобальные горячие клавиши: хранение в QSettings, сброс
// на умолчания, проверка конфликтов и привязка действий плеера.
class HotkeysController : public QObject {
  Q_OBJECT

  // Список {id, title, sequence, display, error}.
  Q_PROPERTY(QVariantList bindings READ bindings NOTIFY bindingsChanged)
  Q_PROPERTY(bool supported READ isSupported NOTIFY supportChanged)
  Q_PROPERTY(QString supportError READ supportError NOTIFY supportChanged)

public:
  using ActionHandler = std::function<void(const QString &actionId)>;

  // backend == nullptr — создать платформенный бэкенд; тесты передают
  // подставной. Контроллер забирает бэкенд во владение.
  explicit HotkeysController(GlobalHotkeyBackend *backend = nullptr,
                             QObject *parent = nullptr);
  ~HotkeysController() override;

  void setActionHandler(ActionHandler handler);

  QVariantList bindings() const;
  bool isSupported() const;
  QString supportError() const;

  // Сочетание из события клавиатуры для поля записи в настройках.
  Q_INVOKABLE QString sequenceFromKey(int key, int modifiers) const;

  Q_INVOKABLE void setBinding(const QString &actionId, const QString &sequence);
  Q_INVOKABLE void clearBinding(const QString &actionId);
  Q_INVOKABLE void resetDefaults();

signals:
  void bindingsChanged();
  void supportChanged();

private:
  struct Action {
    QString id;
    QString title;
    QString defaultSequence;
    QString sequence;
    QString error;
  };

  void load();
  void registerAll();
  void save(const Action &action) const;
  QString normalizeSequence(const QString &sequence, QString *error) const;
  QString resultError(GlobalHotkeyBackend::RegisterResult result) const;

  GlobalHotkeyBackend *m_backend = nullptr;
  QList<Action> m_actions;
  ActionHandler m_handler;
};
