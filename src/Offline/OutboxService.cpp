#include "OutboxService.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QJsonValue>
#include <QMetaObject>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>

namespace {

constexpr int kOutboxVersion = 1;
constexpr int kMaxAttempts = 5;

QString translated(const char *text) {
  return QCoreApplication::translate("YaMusic", text);
}

} // namespace

OutboxService::OutboxService(QObject *parent) : OutboxService(QString(), parent) {}

OutboxService::OutboxService(const QString &storageDirectory, QObject *parent)
    : QObject(parent) {
  if (storageDirectory.trimmed().isEmpty()) {
    m_storagePath = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation) +
                    QStringLiteral("/outbox.json");
  } else {
    m_storagePath = storageDirectory + QStringLiteral("/outbox.json");
  }

  m_retryTimer = new QTimer(this);
  m_retryTimer->setSingleShot(true);
  connect(m_retryTimer, &QTimer::timeout, this, &OutboxService::flush);

  m_executionTimer = new QTimer(this);
  m_executionTimer->setSingleShot(true);
  connect(m_executionTimer, &QTimer::timeout, this, [this]() {
    if (m_operations.isEmpty()) {
      m_flushing = false;
      return;
    }

    const QString operationId = m_operations.first().id;
    handleResult(operationId, OutboxResult::RetryableError,
                 translated("Превышено время ожидания ответа сервера"));
  });

  load();
}

OutboxService::~OutboxService() {
  if (m_retryTimer != nullptr) m_retryTimer->stop();
  if (m_executionTimer != nullptr) m_executionTimer->stop();
}

void OutboxService::setExecutor(OutboxExecutor executor) {
  m_executor = std::move(executor);
}

void OutboxService::setOnline(bool online) {
  if (m_online == online) return;

  m_online = online;
  emit onlineChanged();

  if (m_online) {
    if (m_retryTimer != nullptr) m_retryTimer->stop();
    QTimer::singleShot(0, this, &OutboxService::flush);
  } else if (m_retryTimer != nullptr) {
    m_retryTimer->stop();
  }
}

bool OutboxService::isOnline() const {
  return m_online;
}

QString OutboxService::enqueue(const QString &type, const QJsonObject &payload) {
  if (type.trimmed().isEmpty()) return {};

  OutboxOperation operation;
  operation.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  operation.type = type.trimmed();
  operation.payload = payload;
  operation.createdAtMs = QDateTime::currentMSecsSinceEpoch();

  m_operations.append(operation);
  save();
  emit changed();

  if (m_online) {
    QTimer::singleShot(0, this, &OutboxService::flush);
  }

  return operation.id;
}

int OutboxService::count() const {
  return m_operations.size();
}

int OutboxService::pendingCount() const {
  int result = 0;

  for (const OutboxOperation &operation : m_operations) {
    if (!operation.failed) ++result;
  }

  return result;
}

int OutboxService::failedCount() const {
  int result = 0;

  for (const OutboxOperation &operation : m_operations) {
    if (operation.failed) ++result;
  }

  return result;
}

QString OutboxService::lastError() const {
  for (const OutboxOperation &operation : m_operations) {
    if (operation.failed && !operation.lastError.isEmpty()) return operation.lastError;
  }

  if (!m_operations.isEmpty() && !m_operations.first().lastError.isEmpty()) {
    return m_operations.first().lastError;
  }

  return {};
}

QVariantList OutboxService::items() const {
  QVariantList result;
  result.reserve(m_operations.size());

  for (const OutboxOperation &operation : m_operations) {
    QVariantMap item;
    item.insert(QStringLiteral("id"), operation.id);
    item.insert(QStringLiteral("type"), operation.type);
    item.insert(QStringLiteral("attempts"), operation.attempts);
    item.insert(QStringLiteral("error"), operation.lastError);
    item.insert(QStringLiteral("failed"), operation.failed);
    item.insert(QStringLiteral("createdAtMs"), operation.createdAtMs);
    result.append(item);
  }

  return result;
}

void OutboxService::flush() {
  if (!m_online || m_flushing || m_operations.isEmpty() || !m_executor) return;

  if (m_operations.first().failed) return;

  m_flushing = true;
  m_executionTimer->start(m_executionTimeoutMs);

  const QString operationId = m_operations.first().id;
  const OutboxOperation operation = m_operations.first();

  m_executor(operation, [this, operationId](OutboxResult result, const QString &error) {
    // Результат всегда обрабатываем в следующем тике цикла событий: так
    // синхронный исполнитель (тесты) не вложит отправку следующей
    // операции в текущую.
    QMetaObject::invokeMethod(
        this, [this, operationId, result, error]() { handleResult(operationId, result, error); },
        Qt::QueuedConnection);
  });
}

void OutboxService::retry() {
  if (m_operations.isEmpty()) return;

  if (m_retryTimer != nullptr) m_retryTimer->stop();

  for (OutboxOperation &operation : m_operations) {
    operation.attempts = 0;
    operation.failed = false;
    operation.lastError.clear();
  }

  save();
  emit changed();

  if (m_online) QTimer::singleShot(0, this, &OutboxService::flush);
}

void OutboxService::clear() {
  if (m_retryTimer != nullptr) m_retryTimer->stop();
  if (m_executionTimer != nullptr) m_executionTimer->stop();

  if (m_operations.isEmpty()) {
    m_flushing = false;
    return;
  }

  m_operations.clear();
  m_flushing = false;
  save();
  emit changed();
}

void OutboxService::setAutoRetryEnabled(bool enabled) {
  m_autoRetry = enabled;

  if (!enabled && m_retryTimer != nullptr) m_retryTimer->stop();
}

void OutboxService::setRetryDelayMsForTesting(int milliseconds) {
  m_retryDelayBaseMs = qMax(0, milliseconds);
}

void OutboxService::setExecutionTimeoutMsForTesting(int milliseconds) {
  m_executionTimeoutMs = qMax(0, milliseconds);
}

void OutboxService::load() {
  QFile file(m_storagePath);
  if (!file.open(QIODevice::ReadOnly)) return;

  QJsonParseError parseError;
  const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);

  if (parseError.error != QJsonParseError::NoError || !document.isObject()) return;

  const QJsonObject root = document.object();
  if (root.value(QStringLiteral("version")).toInt() != kOutboxVersion) return;

  const QJsonArray array = root.value(QStringLiteral("operations")).toArray();

  for (const QJsonValue &value : array) {
    if (!value.isObject()) continue;

    const QJsonObject object = value.toObject();
    OutboxOperation operation;
    operation.id = object.value(QStringLiteral("id")).toString();
    operation.type = object.value(QStringLiteral("type")).toString();
    operation.payload = object.value(QStringLiteral("payload")).toObject();
    operation.attempts = object.value(QStringLiteral("attempts")).toInt();
    operation.lastError = object.value(QStringLiteral("lastError")).toString();
    operation.failed = object.value(QStringLiteral("failed")).toBool();
    operation.createdAtMs =
        static_cast<qint64>(object.value(QStringLiteral("createdAtMs")).toDouble());

    if (operation.id.isEmpty() || operation.type.isEmpty()) continue;

    m_operations.append(operation);
  }
}

void OutboxService::save() const {
  const QFileInfo info(m_storagePath);
  QDir().mkpath(info.absolutePath());

  QJsonArray array;

  for (const OutboxOperation &operation : m_operations) {
    QJsonObject object;
    object.insert(QStringLiteral("id"), operation.id);
    object.insert(QStringLiteral("type"), operation.type);
    object.insert(QStringLiteral("payload"), operation.payload);
    object.insert(QStringLiteral("attempts"), operation.attempts);
    object.insert(QStringLiteral("lastError"), operation.lastError);
    object.insert(QStringLiteral("failed"), operation.failed);
    object.insert(QStringLiteral("createdAtMs"), static_cast<double>(operation.createdAtMs));
    array.append(object);
  }

  QJsonObject root;
  root.insert(QStringLiteral("version"), kOutboxVersion);
  root.insert(QStringLiteral("operations"), array);

  QSaveFile file(m_storagePath);
  if (!file.open(QIODevice::WriteOnly)) return;

  file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
  file.commit();
}

void OutboxService::handleResult(const QString &operationId, OutboxResult result,
                                 const QString &error) {
  if (m_executionTimer != nullptr) m_executionTimer->stop();

  if (m_operations.isEmpty() || m_operations.first().id != operationId) {
    // Пока шёл запрос, очередь сбросили или заменили.
    m_flushing = false;
    return;
  }

  m_flushing = false;

  if (result == OutboxResult::Success) {
    const QString type = m_operations.first().type;
    m_operations.removeFirst();
    save();
    emit changed();
    emit operationCompleted(type);

    if (m_online) QTimer::singleShot(0, this, &OutboxService::flush);
    return;
  }

  OutboxOperation &operation = m_operations.first();

  if (result == OutboxResult::Conflict) {
    // Явное правило конфликта: побеждает сервер. Операцию не повторяем
    // сами — пользователь видит ошибку и сам решает «Повторить» или
    // «Сбросить».
    operation.failed = true;
    operation.lastError =
        error.trimmed().isEmpty() ? translated("Изменение отклонено сервером") : error;
    save();
    emit changed();
    return;
  }

  ++operation.attempts;
  operation.lastError =
      error.trimmed().isEmpty() ? translated("Ошибка сети") : error;

  if (operation.attempts >= kMaxAttempts) {
    operation.failed = true;
  }

  save();
  emit changed();

  if (!operation.failed) scheduleRetry();
}

void OutboxService::scheduleRetry() {
  if (!m_autoRetry || !m_online || m_operations.isEmpty()) return;
  if (m_operations.first().failed) return;

  m_retryTimer->start(retryDelayMs(m_operations.first().attempts));
}

int OutboxService::retryDelayMs(int attempt) const {
  const int multiplier = qBound(1, attempt, 6);
  return m_retryDelayBaseMs * multiplier;
}

QJsonObject OutboxService::playReportToJson(const PlayReport &report) {
  QJsonObject object;
  object.insert(QStringLiteral("trackId"), report.trackId);
  object.insert(QStringLiteral("albumId"), report.albumId);
  object.insert(QStringLiteral("playlistId"), report.playlistId);
  object.insert(QStringLiteral("uid"), report.uid);
  object.insert(QStringLiteral("from"), report.from);
  object.insert(QStringLiteral("context"), report.context);
  object.insert(QStringLiteral("contextItem"), report.contextItem);
  object.insert(QStringLiteral("radioSessionId"), report.radioSessionId);
  object.insert(QStringLiteral("batchId"), report.batchId);
  object.insert(QStringLiteral("startTimestamp"), report.startTimestamp);
  object.insert(QStringLiteral("addTracksToPlayerTime"), report.addTracksToPlayerTime);
  object.insert(QStringLiteral("audioOutputName"), report.audioOutputName);
  object.insert(QStringLiteral("audioOutputType"), report.audioOutputType);
  object.insert(QStringLiteral("changeReason"), report.changeReason);
  object.insert(QStringLiteral("trackLengthSeconds"), report.trackLengthSeconds);
  object.insert(QStringLiteral("totalPlayedSeconds"), report.totalPlayedSeconds);
  object.insert(QStringLiteral("endPositionSeconds"), report.endPositionSeconds);
  object.insert(QStringLiteral("seek"), report.seek);
  object.insert(QStringLiteral("repeated"), report.repeated);
  return object;
}

PlayReport OutboxService::playReportFromJson(const QJsonObject &object) {
  PlayReport report;
  report.trackId = object.value(QStringLiteral("trackId")).toString();
  report.albumId = object.value(QStringLiteral("albumId")).toString();
  report.playlistId = object.value(QStringLiteral("playlistId")).toString();
  report.uid = object.value(QStringLiteral("uid")).toString();
  report.from = object.value(QStringLiteral("from")).toString();
  report.context = object.value(QStringLiteral("context")).toString();
  report.contextItem = object.value(QStringLiteral("contextItem")).toString();
  report.radioSessionId = object.value(QStringLiteral("radioSessionId")).toString();
  report.batchId = object.value(QStringLiteral("batchId")).toString();
  report.startTimestamp = object.value(QStringLiteral("startTimestamp")).toString();
  report.addTracksToPlayerTime =
      object.value(QStringLiteral("addTracksToPlayerTime")).toString();
  report.audioOutputName = object.value(QStringLiteral("audioOutputName")).toString();
  report.audioOutputType = object.value(QStringLiteral("audioOutputType")).toString();
  report.changeReason =
      object.value(QStringLiteral("changeReason")).toString(QStringLiteral("other_track"));
  report.trackLengthSeconds = object.value(QStringLiteral("trackLengthSeconds")).toDouble();
  report.totalPlayedSeconds = object.value(QStringLiteral("totalPlayedSeconds")).toDouble();
  report.endPositionSeconds = object.value(QStringLiteral("endPositionSeconds")).toDouble();
  report.seek = object.value(QStringLiteral("seek")).toBool();
  report.repeated = object.value(QStringLiteral("repeated")).toBool();
  return report;
}
