#pragma once

#include <QKeySequence>
#include <QObject>
#include <QString>

// Платформенная регистрация глобальных горячих клавиш (работают, даже
// когда окно плеера не в фокусе). Сочетание передаётся в терминах
// QKeySequence (PortableText), платформа сама переводит модификаторы и
// клавиши в свои коды.
class GlobalHotkeyBackend : public QObject {
  Q_OBJECT

public:
  enum class RegisterResult {
    Ok,
    UnsupportedKey,
    Conflict,
  };

  explicit GlobalHotkeyBackend(QObject *parent = nullptr);
  ~GlobalHotkeyBackend() override;

  virtual bool isSupported() const { return true; }
  // Причина, по которой платформа не может регистрировать сочетания;
  // показывается в настройках.
  virtual QString unavailableReason() const { return {}; }

  virtual RegisterResult registerHotkey(const QString &actionId,
                                        const QKeySequence &sequence) = 0;
  virtual void unregisterHotkey(const QString &actionId) = 0;
  virtual void unregisterAll() = 0;

  // Создаёт бэкенд для текущей платформы; nullptr, если платформа не
  // поддерживается.
  static GlobalHotkeyBackend *create(QObject *parent = nullptr);

signals:
  void activated(const QString &actionId);
};
