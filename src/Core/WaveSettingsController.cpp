#include "WaveSettingsController.h"
#include <QCoreApplication>

#include <QJsonArray>
#include <QSettings>
#include <QVariantMap>

namespace {

constexpr auto kLanguageKey = "wave/language";
constexpr auto kDiversityKey = "wave/diversity";
constexpr auto kMoodEnergyKey = "wave/moodEnergy";
constexpr auto kPendingKey = "wave/pendingApply";

// Значения и подписи повторяют restrictions2 станции «Моя волна».
const QStringList kLanguages = {
    QStringLiteral("russian"),
    QStringLiteral("not-russian"),
    QStringLiteral("any"),
    QStringLiteral("without-words"),
};

const QStringList kDiversities = {
    QStringLiteral("favorite"),
    QStringLiteral("discover"),
    QStringLiteral("popular"),
    QStringLiteral("default"),
};

const QStringList kMoodEnergies = {
    QStringLiteral("active"),
    QStringLiteral("fun"),
    QStringLiteral("calm"),
    QStringLiteral("sad"),
    QStringLiteral("all"),
};

QVariantMap option(const QString &value, const QString &name) {
  QVariantMap item;
  item.insert(QStringLiteral("value"), value);
  item.insert(QStringLiteral("name"), name);
  return item;
}

QVariantList languageOptions() {
  return {
      option(QStringLiteral("russian"), QCoreApplication::translate("YaMusic", "Русский")),
      option(QStringLiteral("not-russian"), QCoreApplication::translate("YaMusic", "Иностранный")),
      option(QStringLiteral("any"), QCoreApplication::translate("YaMusic", "Любой")),
      option(QStringLiteral("without-words"), QCoreApplication::translate("YaMusic", "Без слов")),
  };
}

QVariantList diversityOptions() {
  return {
      option(QStringLiteral("favorite"), QCoreApplication::translate("YaMusic", "Любимое")),
      option(QStringLiteral("discover"), QCoreApplication::translate("YaMusic", "Незнакомое")),
      option(QStringLiteral("popular"), QCoreApplication::translate("YaMusic", "Популярное")),
      option(QStringLiteral("default"), QCoreApplication::translate("YaMusic", "Любое")),
  };
}

QVariantList moodEnergyOptions() {
  return {
      option(QStringLiteral("active"), QCoreApplication::translate("YaMusic", "Бодрое")),
      option(QStringLiteral("fun"), QCoreApplication::translate("YaMusic", "Весёлое")),
      option(QStringLiteral("calm"), QCoreApplication::translate("YaMusic", "Спокойное")),
      option(QStringLiteral("sad"), QCoreApplication::translate("YaMusic", "Грустное")),
      option(QStringLiteral("all"), QCoreApplication::translate("YaMusic", "Любое")),
  };
}

// Нейтральное значение: станция не ограничивает подборку.
QString storedOption(const QString &key, const QStringList &allowed,
                     const QString &fallback) {
  const QString value = QSettings().value(key, fallback).toString();
  return allowed.contains(value) ? value : fallback;
}

} // namespace

WaveSettingsController::WaveSettingsController(QObject *parent) : QObject(parent) {
  m_language = storedOption(kLanguageKey, kLanguages, QStringLiteral("any"));
  m_diversity = storedOption(kDiversityKey, kDiversities, QStringLiteral("default"));
  m_moodEnergy = storedOption(kMoodEnergyKey, kMoodEnergies, QStringLiteral("all"));

  // Выбор мог остаться неотправленным, если приложение закрыли до запуска
  // волны: тогда настройки применятся при следующем старте.
  m_pendingApply = QSettings().value(kPendingKey, false).toBool();
}

QString WaveSettingsController::language() const {
  return m_language;
}

void WaveSettingsController::setLanguage(const QString &language) {
  QStringList allowed = kLanguages;
  if (!m_serverLanguage.isEmpty()) {
    allowed.clear();
    for (const ServerOption &option : m_serverLanguage) allowed.append(option.value);
  }
  setOption(m_language, language, allowed, kLanguageKey);
}

QString WaveSettingsController::diversity() const {
  return m_diversity;
}

void WaveSettingsController::setDiversity(const QString &diversity) {
  QStringList allowed = kDiversities;
  if (!m_serverDiversity.isEmpty()) {
    allowed.clear();
    for (const ServerOption &option : m_serverDiversity) allowed.append(option.value);
  }
  setOption(m_diversity, diversity, allowed, kDiversityKey);
}

QString WaveSettingsController::moodEnergy() const {
  return m_moodEnergy;
}

void WaveSettingsController::setMoodEnergy(const QString &moodEnergy) {
  QStringList allowed = kMoodEnergies;
  if (!m_serverMoodEnergy.isEmpty()) {
    allowed.clear();
    for (const ServerOption &option : m_serverMoodEnergy) allowed.append(option.value);
  }
  setOption(m_moodEnergy, moodEnergy, allowed, kMoodEnergyKey);
}

QVariantList WaveSettingsController::languageOptions() const {
  if (!m_serverLanguage.isEmpty()) {
    QVariantList out;
    for (const ServerOption &option : m_serverLanguage)
      out.append(::option(option.value, option.name));
    return out;
  }
  return ::languageOptions();
}

QVariantList WaveSettingsController::diversityOptions() const {
  if (!m_serverDiversity.isEmpty()) {
    QVariantList out;
    for (const ServerOption &option : m_serverDiversity)
      out.append(::option(option.value, option.name));
    return out;
  }
  return ::diversityOptions();
}

QVariantList WaveSettingsController::moodEnergyOptions() const {
  if (!m_serverMoodEnergy.isEmpty()) {
    QVariantList out;
    for (const ServerOption &option : m_serverMoodEnergy)
      out.append(::option(option.value, option.name));
    return out;
  }
  return ::moodEnergyOptions();
}

QString WaveSettingsController::valueFromSeed(const QString &seed) {
  const int equals = seed.lastIndexOf(QLatin1Char('='));
  if (equals >= 0) return seed.mid(equals + 1);
  const int colon = seed.lastIndexOf(QLatin1Char(':'));
  if (colon >= 0) return seed.mid(colon + 1);
  return seed;
}

QString WaveSettingsController::seedFor(const QVector<ServerOption> &options,
                                        const QString &value) {
  for (const ServerOption &option : options) {
    if (option.value == value) return option.seed;
  }
  return {};
}

void WaveSettingsController::selectOption(QString &field,
                                          const QVector<ServerOption> &options,
                                          const QString &stored) {
  if (options.isEmpty()) return;

  for (const ServerOption &option : options) {
    if (option.value == stored) {
      field = option.value;
      return;
    }
  }

  // Нейтральный вариант: «любой / любое / по умолчанию».
  for (const ServerOption &option : options) {
    if (option.value == QLatin1String("any") || option.value == QLatin1String("all") ||
        option.value == QLatin1String("default")) {
      field = option.value;
      return;
    }
  }

  field = options.first().value;
}

void WaveSettingsController::applyServerSettings(const QJsonObject &json) {
  const QJsonObject restrictions = json.value(QStringLiteral("settingRestrictions")).toObject();

  auto readGroup = [](const QJsonObject &group, QVector<ServerOption> &out) {
    out.clear();
    const QJsonArray values = group.value(QStringLiteral("possibleValues")).toArray();
    for (const QJsonValue &value : values) {
      const QJsonObject object = value.toObject();
      const QString seed = object.value(QStringLiteral("serializedSeed")).toString();
      if (seed.isEmpty()) continue;
      ServerOption option;
      option.seed = seed;
      option.value = valueFromSeed(seed);
      option.name = object.value(QStringLiteral("name")).toString(option.value);
      out.append(option);
    }
  };

  readGroup(restrictions.value(QStringLiteral("language")).toObject(), m_serverLanguage);
  readGroup(restrictions.value(QStringLiteral("diversity")).toObject(), m_serverDiversity);
  readGroup(restrictions.value(QStringLiteral("moodEnergy")).toObject(), m_serverMoodEnergy);

  m_serverActivity.clear();
  const QJsonArray blocks = json.value(QStringLiteral("blocks")).toArray();
  for (const QJsonValue &value : blocks) {
    const QJsonObject block = value.toObject();
    if (block.value(QStringLiteral("type")).toString() != QLatin1String("contexts")) continue;

    const QJsonArray items = block.value(QStringLiteral("items")).toArray();
    for (const QJsonValue &itemValue : items) {
      const QJsonObject item = itemValue.toObject();
      const QJsonObject id = item.value(QStringLiteral("id")).toObject();
      const QString type = id.value(QStringLiteral("type")).toString();
      const QString tag = id.value(QStringLiteral("tag")).toString();
      if (type.isEmpty() || tag.isEmpty()) continue;

      ServerOption option;
      option.seed = type + QLatin1Char(':') + tag;
      option.value = option.seed;
      option.name = item.value(QStringLiteral("name")).toString(option.seed);
      m_serverActivity.append(option);
    }
  }

  m_serverReady = !m_serverLanguage.isEmpty() || !m_serverDiversity.isEmpty() ||
                  !m_serverMoodEnergy.isEmpty();
  if (!m_serverReady) return;

  QSettings settings;
  selectOption(m_language, m_serverLanguage, settings.value(kLanguageKey).toString());
  selectOption(m_diversity, m_serverDiversity, settings.value(kDiversityKey).toString());
  selectOption(m_moodEnergy, m_serverMoodEnergy, settings.value(kMoodEnergyKey).toString());
}

void WaveSettingsController::applyLastWave(const QJsonObject &json) {
  const QJsonArray seeds = json.value(QStringLiteral("seeds")).toArray();

  for (const QJsonValue &value : seeds) {
    const QString seed = value.toString();
    if (seed.isEmpty()) continue;

    auto matches = [&seed](const QVector<ServerOption> &options) {
      for (const ServerOption &option : options) {
        if (option.seed == seed) return true;
      }
      return false;
    };
    auto apply = [&seed](const QVector<ServerOption> &options, QString &field) {
      for (const ServerOption &option : options) {
        if (option.seed == seed) {
          field = option.value;
          return true;
        }
      }
      return false;
    };

    if (apply(m_serverLanguage, m_language)) continue;
    if (apply(m_serverDiversity, m_diversity)) continue;
    if (apply(m_serverMoodEnergy, m_moodEnergy)) continue;
    if (matches(m_serverActivity)) m_activity = seed;
  }

  QSettings settings;
  settings.setValue(kLanguageKey, m_language);
  settings.setValue(kDiversityKey, m_diversity);
  settings.setValue(kMoodEnergyKey, m_moodEnergy);
}

bool WaveSettingsController::hasServerSettings() const {
  return m_serverReady;
}

QStringList WaveSettingsController::seeds() const {
  QStringList out;

  const QString languageSeed = seedFor(m_serverLanguage, m_language);
  if (!languageSeed.isEmpty()) out.append(languageSeed);

  const QString diversitySeed = seedFor(m_serverDiversity, m_diversity);
  if (!diversitySeed.isEmpty()) out.append(diversitySeed);

  const QString moodSeed = seedFor(m_serverMoodEnergy, m_moodEnergy);
  if (!moodSeed.isEmpty()) out.append(moodSeed);

  if (!m_activity.isEmpty()) out.append(m_activity);

  return out;
}

QJsonObject WaveSettingsController::toJson() const {
  QJsonObject body;
  body.insert(QStringLiteral("moodEnergy"), m_moodEnergy);
  body.insert(QStringLiteral("diversity"), m_diversity);
  body.insert(QStringLiteral("type"), QStringLiteral("rotor"));
  body.insert(QStringLiteral("language"), m_language);
  return body;
}

bool WaveSettingsController::pendingApply() const {
  return m_pendingApply;
}

int WaveSettingsController::revision() const {
  return m_revision;
}

void WaveSettingsController::markApplied(int appliedRevision) {
  // Пока запрос летел, выбор могли поменять — тогда он ещё не отправлен.
  if (appliedRevision != m_revision) return;

  m_pendingApply = false;

  QSettings settings;
  settings.setValue(kPendingKey, false);
}

bool WaveSettingsController::setOption(QString &field, const QString &value,
                                       const QStringList &allowed, const char *key) {
  const QString trimmed = value.trimmed();

  if (!allowed.contains(trimmed) || field == trimmed) {
    return false;
  }

  field = trimmed;
  ++m_revision;

  QSettings settings;
  settings.setValue(key, trimmed);
  settings.setValue(kPendingKey, true);

  m_pendingApply = true;
  emit settingsChanged();
  return true;
}
