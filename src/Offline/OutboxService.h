#pragma once

#include "../Yandex/PlayReport.h"

#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <functional>

class QTimer;

// Одна отложенная операция, которая уходит в API Яндекса.
struct OutboxOperation {
  QString id;
  QString type;
  QJsonObject payload;
  int attempts = 0;
  QString lastError;
  bool failed = false;
  qint64 createdAtMs = 0;
};

enum class OutboxResult {
  Success,
  RetryableError,
  Conflict
};

using OutboxCallback = std::function<void(OutboxResult, const QString &)>;
using OutboxExecutor = std::function<void(const OutboxOperation &, OutboxCallback)>;

// Локальная очередь изменяющих операций (лайки, дизлайки, отчёты о
// прослушивании, правки плейлистов). Работает как write-behind журнал:
//
//  - операции добавляются в конец и сохраняются на диск (outbox.json),
//    переживают перезапуск и теряют сеть без потери данных;
//  - отправляются строго по одной и в порядке добавления; при ошибке
//    первая же операция остаётся на месте и повторяется по таймеру, пока
//    не исчерпан лимит попыток;
//  - после возврата сети очередь продолжает с первой неотправленной
//    операции; уже отправленные удалены из журнала, поэтому дублей нет;
//  - конфликт (например, устаревшая ревизия плейлиста) не повторяется
//    автоматически: побеждает сервер, операция помечается ошибкой и
//    ждёт явного «Повторить» или «Сбросить».
class OutboxService : public QObject {
  Q_OBJECT

  Q_PROPERTY(int count READ count NOTIFY changed)
  Q_PROPERTY(int pendingCount READ pendingCount NOTIFY changed)
  Q_PROPERTY(int failedCount READ failedCount NOTIFY changed)
  Q_PROPERTY(QString lastError READ lastError NOTIFY changed)
  Q_PROPERTY(bool online READ isOnline NOTIFY onlineChanged)
  Q_PROPERTY(QVariantList items READ items NOTIFY changed)

public:
  explicit OutboxService(QObject *parent = nullptr);
  explicit OutboxService(const QString &storageDirectory, QObject *parent = nullptr);
  ~OutboxService() override;

  void setExecutor(OutboxExecutor executor);
  void setOnline(bool online);
  bool isOnline() const;

  QString enqueue(const QString &type, const QJsonObject &payload);

  int count() const;
  int pendingCount() const;
  int failedCount() const;
  QString lastError() const;
  QVariantList items() const;

  Q_INVOKABLE void flush();
  Q_INVOKABLE void retry();
  Q_INVOKABLE void clear();

  // Управление повторами для тестов.
  void setAutoRetryEnabled(bool enabled);
  void setRetryDelayMsForTesting(int milliseconds);
  void setExecutionTimeoutMsForTesting(int milliseconds);

  static QJsonObject playReportToJson(const PlayReport &report);
  static PlayReport playReportFromJson(const QJsonObject &object);

signals:
  void changed();
  void onlineChanged();
  void operationCompleted(const QString &type);

private:
  void load();
  void save() const;
  void handleResult(const QString &operationId, OutboxResult result, const QString &error);
  void scheduleRetry();
  int retryDelayMs(int attempt) const;

  QList<OutboxOperation> m_operations;
  QString m_storagePath;
  OutboxExecutor m_executor;
  bool m_online = true;
  bool m_flushing = false;
  bool m_autoRetry = true;
  int m_retryDelayBaseMs = 5000;
  int m_executionTimeoutMs = 30000;
  QTimer *m_retryTimer = nullptr;
  QTimer *m_executionTimer = nullptr;
};
