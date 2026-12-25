#include "HotkeysController.h"

#include <QCoreApplication>
#include <QKeySequence>
#include <QSettings>
#include <QStringList>

namespace {

struct ActionDefinition {
  const char *id;
  const char *title;
  const char *defaultSequence;
};

const ActionDefinition kDefinitions[] = {
    {"playPause", QT_TRANSLATE_NOOP("HotkeysController", "Воспроизведение / пауза"),
     "Ctrl+Alt+P"},
    {"next", QT_TRANSLATE_NOOP("HotkeysController", "Следующий трек"), "Ctrl+Alt+Right"},
    {"previous", QT_TRANSLATE_NOOP("HotkeysController", "Предыдущий трек"), "Ctrl+Alt+Left"},
    {"volumeUp", QT_TRANSLATE_NOOP("HotkeysController", "Громче"), "Ctrl+Alt+Up"},
    {"volumeDown", QT_TRANSLATE_NOOP("HotkeysController", "Тише"), "Ctrl+Alt+Down"},
    {"showWindow", QT_TRANSLATE_NOOP("HotkeysController", "Показать окно"), "Ctrl+Alt+Y"},
    {"like", QT_TRANSLATE_NOOP("HotkeysController", "Нравится текущему треку"), "Ctrl+Alt+L"},
    {"dislike", QT_TRANSLATE_NOOP("HotkeysController", "Не нравится текущему треку"),
     "Ctrl+Alt+D"},
    {"download", QT_TRANSLATE_NOOP("HotkeysController", "Скачать текущий трек"), "Ctrl+Alt+S"},
};

constexpr auto kSettingsPrefix = "hotkeys/";

} // namespace

HotkeysController::HotkeysController(GlobalHotkeyBackend *backend, QObject *parent)
    : QObject(parent), m_backend(backend) {
  if (m_backend == nullptr) m_backend = GlobalHotkeyBackend::create();
  if (m_backend != nullptr) m_backend->setParent(this);

  load();

  if (m_backend != nullptr) {
    connect(m_backend, &GlobalHotkeyBackend::activated, this, [this](const QString &actionId) {
      if (m_handler) m_handler(actionId);
    });

    registerAll();
  }
}

HotkeysController::~HotkeysController() = default;

void HotkeysController::setActionHandler(ActionHandler handler) {
  m_handler = std::move(handler);
}

void HotkeysController::load() {
  QSettings settings;

  for (const ActionDefinition &definition : kDefinitions) {
    Action action;
    action.id = QString::fromLatin1(definition.id);
    action.title = tr(definition.title);
    action.defaultSequence = QString::fromLatin1(definition.defaultSequence);

    const QString key = QString::fromLatin1(kSettingsPrefix) + action.id;
    action.sequence = settings.contains(key) ? settings.value(key).toString()
                                             : action.defaultSequence;

    m_actions.append(action);
  }
}

void HotkeysController::registerAll() {
  if (m_backend == nullptr) return;

  for (Action &action : m_actions) {
    if (action.sequence.isEmpty()) continue;

    const QKeySequence sequence =
        QKeySequence::fromString(action.sequence, QKeySequence::PortableText);
    const auto result = m_backend->registerHotkey(action.id, sequence);
    action.error = result == GlobalHotkeyBackend::RegisterResult::Ok ? QString()
                                                                    : resultError(result);
  }
}

QVariantList HotkeysController::bindings() const {
  QVariantList result;
  result.reserve(m_actions.size());

  for (const Action &action : m_actions) {
    QVariantMap item;
    item.insert(QStringLiteral("id"), action.id);
    item.insert(QStringLiteral("title"), action.title);
    item.insert(QStringLiteral("sequence"), action.sequence);

    if (action.sequence.isEmpty()) {
      item.insert(QStringLiteral("display"), QString());
    } else {
      const QKeySequence sequence =
          QKeySequence::fromString(action.sequence, QKeySequence::PortableText);
      item.insert(QStringLiteral("display"), sequence.toString(QKeySequence::NativeText));
    }

    item.insert(QStringLiteral("error"), action.error);
    result.append(item);
  }

  return result;
}

bool HotkeysController::isSupported() const {
  return m_backend != nullptr && m_backend->isSupported();
}

QString HotkeysController::supportError() const {
  if (isSupported()) return {};

  if (m_backend == nullptr) {
    return tr("Глобальные горячие клавиши недоступны на этой платформе");
  }

  const QString reason = m_backend->unavailableReason();
  return reason.isEmpty()
             ? tr("Глобальные горячие клавиши недоступны в текущей среде")
             : reason;
}

QString HotkeysController::sequenceFromKey(int key, int modifiers) const {
  const Qt::Key pressedKey = static_cast<Qt::Key>(key);

  switch (pressedKey) {
  case Qt::Key_Control:
  case Qt::Key_Shift:
  case Qt::Key_Alt:
  case Qt::Key_AltGr:
  case Qt::Key_Meta:
  case Qt::Key_Super_L:
  case Qt::Key_Super_R:
  case Qt::Key_CapsLock:
  case Qt::Key_NumLock:
  case Qt::Key_unknown:
    return {};
  default:
    break;
  }

  const Qt::KeyboardModifiers activeModifiers =
      static_cast<Qt::KeyboardModifiers>(modifiers) &
      (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier);

  if (activeModifiers == Qt::NoModifier) return {};

  const QKeySequence sequence(QKeyCombination(activeModifiers, pressedKey));
  return sequence.toString(QKeySequence::PortableText);
}

QString HotkeysController::normalizeSequence(const QString &sequence,
                                             QString *error) const {
  const QKeySequence parsed =
      QKeySequence::fromString(sequence.trimmed(), QKeySequence::PortableText);

  if (parsed.isEmpty()) {
    if (error != nullptr) *error = tr("Некорректное сочетание клавиш");
    return {};
  }

  const QKeyCombination combination = parsed[0];
  const Qt::KeyboardModifiers modifiers =
      combination.keyboardModifiers() &
      (Qt::ControlModifier | Qt::AltModifier | Qt::ShiftModifier | Qt::MetaModifier);

  if (modifiers == Qt::NoModifier) {
    if (error != nullptr) {
      *error = tr("Добавьте модификатор: Ctrl, Alt, Shift или Meta");
    }
    return {};
  }

  const Qt::Key key = combination.key();
  if (key == Qt::Key_unknown || key == Qt::Key_Control || key == Qt::Key_Shift ||
      key == Qt::Key_Alt || key == Qt::Key_Meta) {
    if (error != nullptr) *error = tr("Некорректное сочетание клавиш");
    return {};
  }

  const QKeySequence normalized(QKeyCombination(modifiers, key));
  return normalized.toString(QKeySequence::PortableText);
}

QString HotkeysController::resultError(GlobalHotkeyBackend::RegisterResult result) const {
  switch (result) {
  case GlobalHotkeyBackend::RegisterResult::Conflict:
    return tr("Сочетание уже занято другой программой или системной комбинацией");
  case GlobalHotkeyBackend::RegisterResult::UnsupportedKey:
    return tr("Это сочетание нельзя назначить глобальной клавишей");
  case GlobalHotkeyBackend::RegisterResult::Ok:
    return {};
  }

  return {};
}

void HotkeysController::save(const Action &action) const {
  QSettings settings;
  settings.setValue(QString::fromLatin1(kSettingsPrefix) + action.id, action.sequence);
}

void HotkeysController::setBinding(const QString &actionId, const QString &sequence) {
  Action *target = nullptr;
  for (Action &action : m_actions) {
    if (action.id == actionId) {
      target = &action;
      break;
    }
  }
  if (target == nullptr) return;

  QString validationError;
  const QString normalized = normalizeSequence(sequence, &validationError);

  if (normalized.isEmpty()) {
    target->error = validationError;
    emit bindingsChanged();
    return;
  }

  for (const Action &other : std::as_const(m_actions)) {
    if (other.id != actionId && other.sequence == normalized) {
      target->error = tr("Сочетание уже назначено действию «%1»").arg(other.title);
      emit bindingsChanged();
      return;
    }
  }

  target->sequence = normalized;

  if (m_backend != nullptr && m_backend->isSupported()) {
    m_backend->unregisterHotkey(target->id);

    const QKeySequence parsed =
        QKeySequence::fromString(normalized, QKeySequence::PortableText);
    const auto result = m_backend->registerHotkey(target->id, parsed);
    target->error =
        result == GlobalHotkeyBackend::RegisterResult::Ok ? QString() : resultError(result);
  } else {
    target->error.clear();
  }

  save(*target);
  emit bindingsChanged();
}

void HotkeysController::clearBinding(const QString &actionId) {
  for (Action &action : m_actions) {
    if (action.id != actionId) continue;

    if (m_backend != nullptr && m_backend->isSupported()) {
      m_backend->unregisterHotkey(action.id);
    }

    action.sequence.clear();
    action.error.clear();
    save(action);
    emit bindingsChanged();
    return;
  }
}

void HotkeysController::resetDefaults() {
  if (m_backend != nullptr && m_backend->isSupported()) {
    m_backend->unregisterAll();
  }

  for (Action &action : m_actions) {
    action.sequence = action.defaultSequence;
    action.error.clear();
    save(action);
  }

  if (m_backend != nullptr && m_backend->isSupported()) {
    for (Action &action : m_actions) {
      const QKeySequence parsed =
          QKeySequence::fromString(action.sequence, QKeySequence::PortableText);
      const auto result = m_backend->registerHotkey(action.id, parsed);
      action.error =
          result == GlobalHotkeyBackend::RegisterResult::Ok ? QString() : resultError(result);
    }
  }

  emit bindingsChanged();
}
