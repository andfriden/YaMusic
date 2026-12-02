#pragma once

#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVector>

// Настройки «Моей волны»: язык, характер подборки и настроение.
//
// Значения совпадают с тем, что принимает Яндекс в
// POST /rotor/station/user:onyourwave/settings3. Сервер хранит настройки
// станции сам, поэтому контроллер только помнит выбор между запусками и
// сообщает, что его нужно отправить перед следующей загрузкой волны.
class WaveSettingsController : public QObject {
  Q_OBJECT

  Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY settingsChanged)
  Q_PROPERTY(QString diversity READ diversity WRITE setDiversity NOTIFY settingsChanged)
  Q_PROPERTY(QString moodEnergy READ moodEnergy WRITE setMoodEnergy NOTIFY settingsChanged)

  // Варианты для интерфейса: [{"value": ..., "name": ...}].
  Q_PROPERTY(QVariantList languageOptions READ languageOptions CONSTANT)
  Q_PROPERTY(QVariantList diversityOptions READ diversityOptions CONSTANT)
  Q_PROPERTY(QVariantList moodEnergyOptions READ moodEnergyOptions CONSTANT)

public:
  explicit WaveSettingsController(QObject *parent = nullptr);

  QString language() const;
  void setLanguage(const QString &language);

  QString diversity() const;
  void setDiversity(const QString &diversity);

  QString moodEnergy() const;
  void setMoodEnergy(const QString &moodEnergy);

  QVariantList languageOptions() const;
  QVariantList diversityOptions() const;
  QVariantList moodEnergyOptions() const;

  // Варианты, которые прислал сервер: `GET /rotor/wave/settings`. Пока их
  // нет, работают встроенные списки выше.
  void applyServerSettings(const QJsonObject &json);
  // Выбор, сделанный в другом клиенте: seeds последней волны из
  // `GET /rotor/wave/last`. Совпадения по seed выбирают те же варианты.
  void applyLastWave(const QJsonObject &json);
  bool hasServerSettings() const;

  // Сиды настроек для сессии волны (`POST /rotor/session/new`): значения в
  // том виде, в каком их прислал сервер. Пусто, если серверных данных нет.
  QStringList seeds() const;

  // Тело запроса settings3.
  QJsonObject toJson() const;

  // Выбор менялся после последней отправки на сервер. Первый запуск
  // настройки не трогает: пока пользователь ничего не выбрал, волна
  // работает с тем, что уже сохранено в аккаунте.
  bool pendingApply() const;
  int revision() const;
  // appliedRevision — ревизия, которая реально ушла на сервер: если
  // пользователь успел изменить настройки, ожидание сохраняется.
  void markApplied(int appliedRevision);

signals:
  void settingsChanged();

private:
  // Вариант из ответа сервера: короткое значение для settings3 и полный
  // seed для сессии волны.
  struct ServerOption {
    QString value;
    QString seed;
    QString name;
  };

  bool setOption(QString &field, const QString &value, const QStringList &allowed,
                 const char *key);
  static QString valueFromSeed(const QString &seed);
  static QString seedFor(const QVector<ServerOption> &options, const QString &value);
  static void selectOption(QString &field, const QVector<ServerOption> &options,
                           const QString &stored);

  QString m_language;
  QString m_diversity;
  QString m_moodEnergy;
  QString m_activity;
  bool m_pendingApply = false;
  int m_revision = 0;

  bool m_serverReady = false;
  QVector<ServerOption> m_serverLanguage;
  QVector<ServerOption> m_serverDiversity;
  QVector<ServerOption> m_serverMoodEnergy;
  QVector<ServerOption> m_serverActivity;
};
