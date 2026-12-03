#pragma once

#include <QByteArray>
#include <QNetworkReply>
#include <QNetworkRequest>

class QNetworkAccessManager;

// Ответ GET-запроса с повтором: временные сбои сети и ответы 429/5xx
// повторяются, остальные ошибки сразу отдаются вызывающему. Повторять
// POST нельзя — он может изменить состояние на сервере.
class RetryingReply : public QNetworkReply {
  Q_OBJECT

public:
  RetryingReply(QNetworkAccessManager *manager, const QNetworkRequest &request,
                int maxRetries = 2, int retryDelayMs = 500, QObject *parent = nullptr);
  ~RetryingReply() override;

  void abort() override;
  qint64 bytesAvailable() const override;

protected:
  qint64 readData(char *data, qint64 maxSize) override;

private:
  void start();
  void finishWith(QNetworkReply *reply);
  static bool isRetryable(QNetworkReply *reply);

  QNetworkAccessManager *m_manager = nullptr;
  QNetworkRequest m_request;
  QNetworkReply *m_current = nullptr;
  QByteArray m_buffer;
  qint64 m_offset = 0;
  int m_maxRetries = 2;
  int m_retryDelayMs = 500;
  int m_attempt = 0;
  bool m_finished = false;
};
