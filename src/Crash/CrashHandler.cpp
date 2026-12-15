#include "CrashHandler.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QSysInfo>
#include <QtGlobal>

#include <atomic>
#include <cerrno>
#include <csignal>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <exception>
#include <iterator>
#include <mutex>

#ifdef Q_OS_WIN
#include <windows.h>
#else
#include <execinfo.h>
#include <fcntl.h>
#include <signal.h>
#include <sys/stat.h>
#include <ucontext.h>
#include <unistd.h>
#if defined(__linux__)
#include <link.h>
#endif
#endif

namespace Crash {

LogRing::LogRing(int capacity) : m_capacity(qMax(1, capacity)) {}

void LogRing::append(const QString &line) {
  std::lock_guard<std::mutex> lock(m_mutex);

  m_lines.append(line);

  while (m_lines.size() > m_capacity)
    m_lines.removeFirst();
}

QStringList LogRing::lines() const {
  std::lock_guard<std::mutex> lock(m_mutex);
  return m_lines;
}

int LogRing::capacity() const {
  return m_capacity;
}

namespace {

// Версия, имя и каталоги: нужны обработчикам сигналов, поэтому хранятся
// статически, а не спрашиваются у приложения в момент падения.
QString g_version = QStringLiteral("0.0.0");
QByteArray g_reportsDir;
LogRing g_logRing(200);
QtMessageHandler g_previousHandler = nullptr;
bool g_installed = false;

// Асинхронно-сигнальное кольцо журнала: в обработчике сигнала нельзя брать
// мьютекс, выделять память и трогать QString. Поэтому обработчик сообщений
// дублирует каждую строку в фиксированные слоты статического массива, а
// сигнальный обработчик читает их без блокировок — по номеру записи в слоте.
constexpr unsigned kSignalLogCapacity = 200;
constexpr size_t kSignalLogLineBytes = 512;
constexpr size_t kPathBufferBytes = 4096;
constexpr int kMaxStackFrames = 64;

struct SignalLogSlot {
  std::atomic<quint64> sequence{0};
  std::atomic<unsigned> length{0};
  char data[kSignalLogLineBytes];
};

static_assert(std::atomic<quint64>::is_always_lock_free &&
                  std::atomic<bool>::is_always_lock_free &&
                  std::atomic<int>::is_always_lock_free &&
                  std::atomic<unsigned>::is_always_lock_free,
              "сигнальный обработчик требует атомарные операции без блокировок");

SignalLogSlot g_signalLog[kSignalLogCapacity];
std::atomic<quint64> g_signalLogWritten{0};
std::mutex g_signalLogMutex;

#if defined(__linux__)
// Таблица загруженных модулей для расшифровки адресов стека: снимается
// один раз в install(), в обработчике только читается без блокировок.
constexpr size_t kMaxModules = 256;
constexpr size_t kModuleNameBytes = 256;

struct SignalModule {
  uintptr_t start;
  uintptr_t end;
  char name[kModuleNameBytes];
};

SignalModule g_modules[kMaxModules];
std::atomic<int> g_moduleCount{0};

int collectModule(struct dl_phdr_info *info, size_t, void *) {
  uintptr_t start = ~uintptr_t(0);
  uintptr_t end = 0;

  for (int i = 0; i < info->dlpi_phnum; ++i) {
    if (info->dlpi_phdr[i].p_type != PT_LOAD) continue;

    const uintptr_t segmentStart =
        info->dlpi_addr + static_cast<uintptr_t>(info->dlpi_phdr[i].p_vaddr);
    const uintptr_t segmentEnd =
        segmentStart + static_cast<uintptr_t>(info->dlpi_phdr[i].p_memsz);
    if (segmentStart < start) start = segmentStart;
    if (segmentEnd > end) end = segmentEnd;
  }

  if (end == 0 || start >= end) return 0;

  const int count = g_moduleCount.load(std::memory_order_relaxed);
  if (count >= static_cast<int>(kMaxModules)) return 1;

  SignalModule &module = g_modules[count];
  module.start = start;
  module.end = end;

  QString name;
  if (info->dlpi_name != nullptr && info->dlpi_name[0] != '\0')
    name = QFileInfo(QString::fromLocal8Bit(info->dlpi_name)).fileName();
  if (name.isEmpty()) name = QStringLiteral("main");

  const QByteArray utf8 = name.toUtf8();
  const size_t length = static_cast<size_t>(
      qMin<qsizetype>(utf8.size(), static_cast<qsizetype>(kModuleNameBytes - 1)));
  if (length > 0) std::memcpy(module.name, utf8.constData(), length);
  module.name[length] = '\0';

  g_moduleCount.store(count + 1, std::memory_order_release);
  return 0;
}
#endif

// Строки отчёта и переведённые подписи готовятся один раз при install():
// в обработчике сигнала переводить и форматировать QString уже нельзя.
struct PreparedLabels {
  char reportTitle[128];
  char reasonLabel[64];
  char timeLabel[64];
  char versionLabel[64];
  char platformLabel[64];
  char environmentLabel[64];
  char logHeader[256];
  char logEmpty[128];
  char stackHeader[128];
  char stackUnavailable[128];
  char unknownSignalPrefix[64];
  char signalSegv[128];
  char signalAbort[128];
#ifndef Q_OS_WIN
  char signalBus[128];
#endif
  char signalIll[128];
  char signalFpe[128];
  char unhandledException[128];
  char version[128];
  char platform[512];
  char environment[1024];
  char reportsDirUtf8[kPathBufferBytes];
#ifdef Q_OS_WIN
  wchar_t reportsDirWide[kPathBufferBytes];
#endif
};

PreparedLabels g_labels{};
std::atomic<bool> g_safeReady{false};
// Смещение локального времени от UTC на момент запуска: clock_gettime —
// единственные часы, которые безопасно читать в обработчике сигнала.
std::atomic<int> g_localOffsetSeconds{0};
std::atomic_flag g_crashInProgress{};
#ifndef Q_OS_WIN
// Отдельный стек для обработчика сигналов: при переполнении основного
// стека обработчик на нём не запустится, а отчёт нужен и в этом случае.
constexpr size_t kSignalStackBytes = 128 * 1024;
alignas(16) unsigned char g_signalStack[kSignalStackBytes];
#endif

void copyFixed(char *dst, size_t capacity, const QByteArray &source) {
  if (dst == nullptr || capacity == 0) return;

  const size_t count = static_cast<size_t>(
      qMin<qsizetype>(source.size(), static_cast<qsizetype>(capacity - 1)));
  if (count > 0) std::memcpy(dst, source.constData(), count);
  dst[count] = '\0';
}

QString formatLogLine(QtMsgType type, const QMessageLogContext &context, const QString &message) {
  const char *level = "debug";

  switch (type) {
  case QtDebugMsg:
    level = "debug";
    break;
  case QtInfoMsg:
    level = "info";
    break;
  case QtWarningMsg:
    level = "warning";
    break;
  case QtCriticalMsg:
    level = "critical";
    break;
  case QtFatalMsg:
    level = "fatal";
    break;
  }

  const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("HH:mm:ss.zzz"));
  const QString where = context.category != nullptr && qstrlen(context.category) > 0
                            ? QString::fromLatin1(context.category)
                            : QString();

  return QStringLiteral("[%1] %2 %3%4")
      .arg(stamp, QString::fromLatin1(level), where.isEmpty() ? QString() : where + QStringLiteral(": "),
           message);
}

// Копирует строку в сигнальное кольцо. Обычный код (обработчик Qt),
// поэтому ограничения async-signal-safe здесь не действуют, но запись
// защищена мьютексом от одновременных потоков.
void appendSignalLog(const QString &line) {
  const QByteArray utf8 = line.toUtf8();

  std::lock_guard<std::mutex> lock(g_signalLogMutex);

  const quint64 sequence =
      g_signalLogWritten.fetch_add(1, std::memory_order_acq_rel) + 1;
  SignalLogSlot &slot = g_signalLog[(sequence - 1) % kSignalLogCapacity];

  // Сначала делаем слот невидимым для сигнального обработчика, затем
  // заполняем данные и только после этого публикуем номер записи.
  slot.sequence.store(0, std::memory_order_release);
  const size_t count = static_cast<size_t>(
      qMin<qsizetype>(utf8.size(), static_cast<qsizetype>(kSignalLogLineBytes - 1)));
  if (count > 0) std::memcpy(slot.data, utf8.constData(), count);
  slot.data[count] = '\0';
  slot.length.store(static_cast<unsigned>(count), std::memory_order_relaxed);
  slot.sequence.store(sequence, std::memory_order_release);
}

size_t rawLength(const char *value) {
  if (value == nullptr) return 0;

  size_t length = 0;
  while (value[length] != '\0') ++length;
  return length;
}

size_t appendPath(char *destination, size_t capacity, size_t position, const char *text) {
  if (text == nullptr) return position;

  while (*text != '\0' && position + 1 < capacity)
    destination[position++] = *text++;
  destination[position] = '\0';
  return position;
}

size_t appendUnsigned(char *destination, size_t capacity, size_t position,
                      unsigned value) {
  char digits[16];
  int count = 0;

  do {
    digits[count++] = static_cast<char>('0' + value % 10);
    value /= 10;
  } while (value != 0);

  while (count > 0 && position + 1 < capacity)
    destination[position++] = digits[--count];
  destination[position] = '\0';
  return position;
}

#ifdef Q_OS_WIN
size_t appendWidePath(wchar_t *destination, size_t capacity, size_t position,
                      const wchar_t *text) {
  if (text == nullptr) return position;

  while (*text != L'\0' && position + 1 < capacity)
    destination[position++] = *text++;
  destination[position] = L'\0';
  return position;
}

size_t appendWideAscii(wchar_t *destination, size_t capacity, size_t position,
                       const char *text) {
  if (text == nullptr) return position;

  while (*text != '\0' && position + 1 < capacity)
    destination[position++] = static_cast<wchar_t>(static_cast<unsigned char>(*text++));
  destination[position] = L'\0';
  return position;
}

size_t appendWideUnsigned(wchar_t *destination, size_t capacity, size_t position,
                          unsigned value) {
  wchar_t digits[16];
  int count = 0;

  do {
    digits[count++] = static_cast<wchar_t>(L'0' + value % 10);
    value /= 10;
  } while (value != 0);

  while (count > 0 && position + 1 < capacity)
    destination[position++] = digits[--count];
  destination[position] = L'\0';
  return position;
}
#endif

void writeFixedDigits(char *out, int value, int width) {
  for (int i = width - 1; i >= 0; --i) {
    out[i] = static_cast<char>('0' + value % 10);
    value /= 10;
  }
}

void civilFromDays(qint64 days, int &year, int &month, int &day) {
  days += 719468;
  const qint64 era = (days >= 0 ? days : days - 146096) / 146097;
  const unsigned doe = static_cast<unsigned>(days - era * 146097);
  const unsigned yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const qint64 y = static_cast<qint64>(yoe) + era * 400;
  const unsigned doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const unsigned mp = (5 * doy + 2) / 153;
  day = static_cast<int>(doy - (153 * mp + 2) / 5 + 1);
  month = static_cast<int>(mp < 10 ? mp + 3 : mp - 9);
  year = static_cast<int>(y + (month <= 2 ? 1 : 0));
}

void localDateTimeParts(int &year, int &month, int &day, int &hour, int &minute,
                        int &second, int &millisecond) {
#ifdef Q_OS_WIN
  SYSTEMTIME time;
  GetLocalTime(&time);
  year = time.wYear;
  month = time.wMonth;
  day = time.wDay;
  hour = time.wHour;
  minute = time.wMinute;
  second = time.wSecond;
  millisecond = time.wMilliseconds;
#else
  struct timespec now{};
  if (::clock_gettime(CLOCK_REALTIME, &now) != 0) {
    now.tv_sec = ::time(nullptr);
    now.tv_nsec = 0;
  }

  const qint64 seconds =
      static_cast<qint64>(now.tv_sec) +
      static_cast<qint64>(g_localOffsetSeconds.load(std::memory_order_relaxed));
  millisecond = static_cast<int>(now.tv_nsec / 1000000LL);

  qint64 days = seconds / 86400;
  int rest = static_cast<int>(seconds % 86400);
  if (rest < 0) {
    rest += 86400;
    --days;
  }

  civilFromDays(days, year, month, day);
  hour = rest / 3600;
  minute = (rest % 3600) / 60;
  second = rest % 60;
#endif
}

// Запись отчёта в файл через системные вызовы: без Qt, без выделения
// памяти и без блокировок. Всё, что нужно заранее подготовлено в
// g_labels; стек — только адреса кадров, отформатированные вручную.
class SafeWriter {
public:
  ~SafeWriter() { close(); }

  bool open() {
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    int millisecond = 0;
    localDateTimeParts(year, month, day, hour, minute, second, millisecond);

    char stamp[32];
    int length = 0;
    writeFixedDigits(stamp + length, year, 4);
    length += 4;
    writeFixedDigits(stamp + length, month, 2);
    length += 2;
    writeFixedDigits(stamp + length, day, 2);
    length += 2;
    stamp[length++] = '-';
    writeFixedDigits(stamp + length, hour, 2);
    length += 2;
    writeFixedDigits(stamp + length, minute, 2);
    length += 2;
    writeFixedDigits(stamp + length, second, 2);
    length += 2;
    stamp[length++] = '-';
    writeFixedDigits(stamp + length, millisecond, 3);
    length += 3;
    stamp[length] = '\0';

    char pidText[24];
    unsigned long long pid = 0;
#ifdef Q_OS_WIN
    pid = static_cast<unsigned long long>(GetCurrentProcessId());
#else
    pid = static_cast<unsigned long long>(::getpid());
#endif
    int pidLength = 0;
    do {
      pidText[pidLength++] = static_cast<char>('0' + pid % 10);
      pid /= 10;
    } while (pid != 0 && pidLength < 20);
    for (int i = 0; i < pidLength / 2; ++i) {
      const char tmp = pidText[i];
      pidText[i] = pidText[pidLength - 1 - i];
      pidText[pidLength - 1 - i] = tmp;
    }
    pidText[pidLength] = '\0';

#ifdef Q_OS_WIN
    wchar_t base[kPathBufferBytes * 2];
    size_t baseLength = appendWidePath(base, std::size(base), 0, g_labels.reportsDirWide);
    baseLength = appendWideAscii(base, std::size(base), baseLength, "/crash-");
    baseLength = appendWideAscii(base, std::size(base), baseLength, stamp);
    baseLength = appendWideAscii(base, std::size(base), baseLength, "-");
    baseLength = appendWideAscii(base, std::size(base), baseLength, pidText);

    // CREATE_NEW не даёт двум отчётам из одной миллисекунды затереть друг
    // друга: при занятом имени добавляем номер.
    for (unsigned attempt = 1; attempt <= 1000; ++attempt) {
      wchar_t path[kPathBufferBytes * 2];
      std::memcpy(path, base, baseLength * sizeof(wchar_t));
      size_t position = baseLength;
      if (attempt > 1) {
        position = appendWideAscii(path, std::size(path), position, "-");
        position = appendWideUnsigned(path, std::size(path), position, attempt);
      }
      appendWideAscii(path, std::size(path), position, ".log");

      m_handle = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW,
                             FILE_ATTRIBUTE_NORMAL, nullptr);
      if (m_handle != INVALID_HANDLE_VALUE) return true;
      if (GetLastError() != ERROR_FILE_EXISTS) return false;
    }
    return false;
#else
    char base[kPathBufferBytes * 2];
    size_t baseLength = appendPath(base, sizeof(base), 0, g_labels.reportsDirUtf8);
    baseLength = appendPath(base, sizeof(base), baseLength, "/crash-");
    baseLength = appendPath(base, sizeof(base), baseLength, stamp);
    baseLength = appendPath(base, sizeof(base), baseLength, "-");
    baseLength = appendPath(base, sizeof(base), baseLength, pidText);

    for (unsigned attempt = 1; attempt <= 1000; ++attempt) {
      char path[kPathBufferBytes * 2];
      std::memcpy(path, base, baseLength);
      path[baseLength] = '\0';
      size_t position = baseLength;
      if (attempt > 1) {
        position = appendPath(path, sizeof(path), position, "-");
        position = appendUnsigned(path, sizeof(path), position, attempt);
      }
      position = appendPath(path, sizeof(path), position, ".log");

      m_fd = ::open(path, O_WRONLY | O_CREAT | O_EXCL, 0644);
      if (m_fd >= 0) return true;
      if (errno != EEXIST) return false;
    }
    return false;
#endif
  }

  void close() {
#ifdef Q_OS_WIN
    if (m_handle != INVALID_HANDLE_VALUE) {
      CloseHandle(m_handle);
      m_handle = INVALID_HANDLE_VALUE;
    }
#else
    if (m_fd >= 0) {
      ::close(m_fd);
      m_fd = -1;
    }
#endif
  }

  void writeChar(char value) { writeBytes(&value, 1); }

  void writeString(const char *text) {
    if (text == nullptr) return;
    writeBytes(text, rawLength(text));
  }

  void writeBytes(const char *data, size_t length) {
    if (data == nullptr || length == 0) return;

#ifdef Q_OS_WIN
    if (m_handle == INVALID_HANDLE_VALUE) return;
    while (length > 0) {
      DWORD written = 0;
      const DWORD chunk = static_cast<DWORD>(qMin<size_t>(length, 1u << 20));
      if (!WriteFile(m_handle, data, chunk, &written, nullptr) || written == 0) return;
      data += written;
      length -= written;
    }
#else
    if (m_fd < 0) return;
    while (length > 0) {
      const ssize_t written = ::write(m_fd, data, length);
      if (written < 0) {
        if (errno == EINTR) continue;
        return;
      }
      if (written == 0) return;
      data += written;
      length -= static_cast<size_t>(written);
    }
#endif
  }

  void writeUnsigned(unsigned long long value) {
    char digits[24];
    int count = 0;

    do {
      digits[count++] = static_cast<char>('0' + value % 10);
      value /= 10;
    } while (value != 0);

    while (count > 0) writeChar(digits[--count]);
  }

  void writePadded(unsigned long long value, int width) {
    char digits[24];
    for (int i = width - 1; i >= 0; --i) {
      digits[i] = static_cast<char>('0' + value % 10);
      value /= 10;
    }
    writeBytes(digits, static_cast<size_t>(width));
  }

  void writeHex16(uintptr_t value) {
    static constexpr char kDigits[] = "0123456789abcdef";
    char digits[16];

    for (int i = 15; i >= 0; --i) {
      digits[i] = kDigits[value & 0xF];
      value >>= 4;
    }
    writeBytes(digits, sizeof(digits));
  }

  void writeHexValue(uintptr_t value) {
    static constexpr char kDigits[] = "0123456789abcdef";
    char digits[16];
    int count = 0;

    do {
      digits[count++] = kDigits[value & 0xF];
      value >>= 4;
    } while (value != 0);

    while (count > 0) writeChar(digits[--count]);
  }

  void writeAddressWithModule(uintptr_t address) {
    writerAddress(address);
#if defined(__linux__)
    const int moduleCount = g_moduleCount.load(std::memory_order_acquire);
    for (int i = 0; i < moduleCount; ++i) {
      const SignalModule &module = g_modules[i];
      if (address < module.start || address >= module.end) continue;

      writeString("  ");
      writeString(module.name);
      writeString("+0x");
      writeHexValue(address - module.start);
      break;
    }
#endif
  }

private:
  void writerAddress(uintptr_t address) {
    writeString("  0x");
    writeHex16(address);
  }

#ifdef Q_OS_WIN
  HANDLE m_handle = INVALID_HANDLE_VALUE;
#else
  int m_fd = -1;
#endif
};

void writeSafeTimestamp(SafeWriter &writer) {
  int year = 0;
  int month = 0;
  int day = 0;
  int hour = 0;
  int minute = 0;
  int second = 0;
  int millisecond = 0;
  localDateTimeParts(year, month, day, hour, minute, second, millisecond);

  writer.writePadded(static_cast<unsigned long long>(year), 4);
  writer.writeChar('-');
  writer.writePadded(static_cast<unsigned long long>(month), 2);
  writer.writeChar('-');
  writer.writePadded(static_cast<unsigned long long>(day), 2);
  writer.writeChar(' ');
  writer.writePadded(static_cast<unsigned long long>(hour), 2);
  writer.writeChar(':');
  writer.writePadded(static_cast<unsigned long long>(minute), 2);
  writer.writeChar(':');
  writer.writePadded(static_cast<unsigned long long>(second), 2);
}

void writeSignalLogTail(SafeWriter &writer) {
  const quint64 written = g_signalLogWritten.load(std::memory_order_acquire);
  const quint64 first =
      written > kSignalLogCapacity ? written - kSignalLogCapacity + 1 : 1;
  bool hasLines = false;

  for (quint64 sequence = first; sequence <= written; ++sequence) {
    const SignalLogSlot &slot = g_signalLog[(sequence - 1) % kSignalLogCapacity];
    if (slot.sequence.load(std::memory_order_acquire) != sequence) continue;

    unsigned length = slot.length.load(std::memory_order_relaxed);
    if (length > kSignalLogLineBytes - 1) length = kSignalLogLineBytes - 1;

    // Слот может перезаписаться другим потоком сразу после проверки:
    // копируем строку в локальный буфер и проверяем номер ещё раз.
    char line[kSignalLogLineBytes];
    for (unsigned i = 0; i < length; ++i)
      line[i] = slot.data[i];
    if (slot.sequence.load(std::memory_order_acquire) != sequence) continue;

    writer.writeBytes(line, length);
    writer.writeChar('\n');
    hasLines = true;
  }

  if (!hasLines) {
    writer.writeString(g_labels.logEmpty);
    writer.writeChar('\n');
  }
}

// Адрес инструкции, на которой застал сигнал, из контекста обработчика.
// Это единственный безопасный способ получить точку падения: backtrace()
// и _Unwind_Backtrace в сигнальном обработчике могут выделять память и
// брать блокировки, поэтому не используются.
uintptr_t signalContextAddress(void *rawContext) {
  if (rawContext == nullptr) return 0;

#if defined(__linux__)
  const auto *context = static_cast<const ucontext_t *>(rawContext);
#if defined(__x86_64__)
  return static_cast<uintptr_t>(context->uc_mcontext.gregs[REG_RIP]);
#elif defined(__aarch64__)
  return static_cast<uintptr_t>(context->uc_mcontext.pc);
#else
  return 0;
#endif
#elif defined(Q_OS_MACOS)
  const auto *context = static_cast<const ucontext_t *>(rawContext);
#if defined(__aarch64__)
  return static_cast<uintptr_t>(context->uc_mcontext->__ss.__pc);
#elif defined(__x86_64__)
  return static_cast<uintptr_t>(context->uc_mcontext->__ss.__rip);
#else
  return 0;
#endif
#else
  return 0;
#endif
}

void writeSafeStack(SafeWriter &writer, uintptr_t signalAddress) {
#ifdef Q_OS_WIN
  void *frames[kMaxStackFrames] = {};
  const USHORT count = CaptureStackBackTrace(0, kMaxStackFrames, frames, nullptr);
  if (count == 0) {
    writer.writeString(g_labels.stackUnavailable);
    writer.writeChar('\n');
    return;
  }

  for (USHORT i = 0; i < count; ++i) {
    writer.writeUnsigned(static_cast<unsigned long long>(i));
    writer.writeAddressWithModule(reinterpret_cast<uintptr_t>(frames[i]));
    writer.writeChar('\n');
  }
#else
  if (signalAddress == 0) {
    writer.writeString(g_labels.stackUnavailable);
    writer.writeChar('\n');
    return;
  }

  // В обработчике сигнала безопасно печатать только адрес из контекста:
  // имя модуля и смещение берутся из таблицы, снятой в install().
  writer.writeUnsigned(0);
  writer.writeAddressWithModule(signalAddress);
  writer.writeChar('\n');
#endif
}

void writeSafeReport(const char *reason, bool withStack, uintptr_t signalAddress = 0) {
  if (!g_safeReady.load(std::memory_order_acquire)) return;

  SafeWriter writer;
  if (!writer.open()) return;

  writer.writeString(g_labels.reportTitle);
  writer.writeChar('\n');
  writer.writeChar('\n');
  writer.writeString(g_labels.reasonLabel);
  writer.writeString(reason != nullptr ? reason : "");
  writer.writeChar('\n');
  writer.writeString(g_labels.timeLabel);
  writeSafeTimestamp(writer);
  writer.writeChar('\n');
  writer.writeString(g_labels.versionLabel);
  writer.writeString(g_labels.version);
  writer.writeChar('\n');
  writer.writeString(g_labels.platformLabel);
  writer.writeString(g_labels.platform);
  writer.writeChar('\n');

  if (g_labels.environment[0] != '\0') {
    writer.writeString(g_labels.environmentLabel);
    writer.writeString(g_labels.environment);
    writer.writeChar('\n');
  }

  writer.writeChar('\n');
  writer.writeString(g_labels.logHeader);
  writer.writeChar('\n');
  writeSignalLogTail(writer);
  writer.writeChar('\n');
  writer.writeString(g_labels.stackHeader);
  writer.writeChar('\n');

  if (withStack) {
    writeSafeStack(writer, signalAddress);
  } else {
    writer.writeString(g_labels.stackUnavailable);
    writer.writeChar('\n');
  }

  writer.close();
}

void buildUnknownSignalReason(int signal, char *out, size_t capacity) {
  if (out == nullptr || capacity == 0) return;

  size_t position = 0;
  position = appendPath(out, capacity, position, g_labels.unknownSignalPrefix);
  position = rawLength(out);

  const unsigned value = signal < 0 ? 0u : static_cast<unsigned>(signal);
  char digits[16];
  int count = 0;
  unsigned rest = value;
  do {
    digits[count++] = static_cast<char>('0' + rest % 10);
    rest /= 10;
  } while (rest != 0);

  while (count > 0 && position + 1 < capacity)
    out[position++] = digits[--count];
  out[position] = '\0';
}

const char *signalReasonUtf8(int signal, char *fallback, size_t fallbackCapacity) {
  switch (signal) {
  case SIGSEGV:
    return g_labels.signalSegv;
  case SIGABRT:
    return g_labels.signalAbort;
#ifndef Q_OS_WIN
  case SIGBUS:
    return g_labels.signalBus;
#endif
  case SIGILL:
    return g_labels.signalIll;
  case SIGFPE:
    return g_labels.signalFpe;
  default:
    buildUnknownSignalReason(signal, fallback, fallbackCapacity);
    return fallback;
  }
}

void prepareSignalLabels() {
  const auto translated = [](const char *text) {
    return QCoreApplication::translate("YaMusic", text).toUtf8();
  };
  const auto label = [&translated](const char *text) {
    return translated(text) + QByteArrayLiteral(" ");
  };

  copyFixed(g_labels.reportTitle, sizeof(g_labels.reportTitle),
            translated("Отчёт о падении YaMusic"));
  copyFixed(g_labels.reasonLabel, sizeof(g_labels.reasonLabel), label("Причина:"));
  copyFixed(g_labels.timeLabel, sizeof(g_labels.timeLabel), label("Время:"));
  copyFixed(g_labels.versionLabel, sizeof(g_labels.versionLabel), label("Версия:"));
  copyFixed(g_labels.platformLabel, sizeof(g_labels.platformLabel), label("Платформа:"));
  copyFixed(g_labels.environmentLabel, sizeof(g_labels.environmentLabel), label("Окружение:"));
  copyFixed(g_labels.logHeader, sizeof(g_labels.logHeader),
            translated("--- Последние сообщения журнала ---"));
  copyFixed(g_labels.logEmpty, sizeof(g_labels.logEmpty), translated("(журнал пуст)"));
  copyFixed(g_labels.stackHeader, sizeof(g_labels.stackHeader),
            translated("--- Стек вызовов ---"));
  copyFixed(g_labels.stackUnavailable, sizeof(g_labels.stackUnavailable),
            translated("(стек недоступен)"));
  copyFixed(g_labels.signalSegv, sizeof(g_labels.signalSegv),
            translated("SIGSEGV (ошибка сегментации)"));
  copyFixed(g_labels.signalAbort, sizeof(g_labels.signalAbort),
            translated("SIGABRT (аварийное завершение)"));
#ifndef Q_OS_WIN
  copyFixed(g_labels.signalBus, sizeof(g_labels.signalBus),
            translated("SIGBUS (ошибка доступа к памяти)"));
#endif
  copyFixed(g_labels.signalIll, sizeof(g_labels.signalIll),
            translated("SIGILL (недопустимая инструкция)"));
  copyFixed(g_labels.signalFpe, sizeof(g_labels.signalFpe),
            translated("SIGFPE (ошибка вычислений)"));
  copyFixed(g_labels.unhandledException, sizeof(g_labels.unhandledException),
            translated("необработанное исключение"));

  const QByteArray unknownTemplate = translated("сигнал %1");
  int placeholder = unknownTemplate.indexOf("%1");
  if (placeholder < 0) placeholder = unknownTemplate.size();
  copyFixed(g_labels.unknownSignalPrefix, sizeof(g_labels.unknownSignalPrefix),
            unknownTemplate.left(placeholder));

  const Header prepared = makeHeader(QString());
  copyFixed(g_labels.version, sizeof(g_labels.version), prepared.version.toUtf8());
  copyFixed(g_labels.platform, sizeof(g_labels.platform), prepared.platform.toUtf8());
  copyFixed(g_labels.environment, sizeof(g_labels.environment), prepared.environment.toUtf8());
  copyFixed(g_labels.reportsDirUtf8, sizeof(g_labels.reportsDirUtf8), g_reportsDir);

#ifdef Q_OS_WIN
  const QString reportsDir = QString::fromUtf8(g_reportsDir);
  const int wideLength = static_cast<int>(
      qMin<qsizetype>(reportsDir.size(),
                      static_cast<qsizetype>(std::size(g_labels.reportsDirWide) - 1)));
  for (int i = 0; i < wideLength; ++i)
    g_labels.reportsDirWide[i] = reportsDir.at(i).unicode();
  g_labels.reportsDirWide[wideLength] = L'\0';
#endif

  g_localOffsetSeconds.store(QDateTime::currentDateTime().offsetFromUtc(),
                             std::memory_order_relaxed);
}

QString crashReportsDir() {
  const QString base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);

  return (base.isEmpty() ? QDir::homePath() + QStringLiteral("/.yamusic") : base) +
         QStringLiteral("/crashes");
}

QString reportFileName() {
  // Миллисекунды в имени — чтобы два отчёта из одной секунды (qFatal и
  // следом сигнал) не затёрли друг друга.
  const QString stamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss-zzz"));

  return QStringLiteral("crash-%1-%2.log").arg(stamp).arg(QCoreApplication::applicationPid());
}

QString backtraceText() {
#ifdef Q_OS_WIN
  void *frames[64] = {};
  const USHORT count = CaptureStackBackTrace(0, 64, frames, nullptr);

  QStringList lines;

  for (USHORT i = 0; i < count; ++i)
    lines.append(QStringLiteral("%1  %2").arg(i, 3).arg(QString::number(reinterpret_cast<quintptr>(frames[i]), 16)));

  // Символы на Windows требуют DbgHelp и доступа к pdb — адресов достаточно.
  return lines.join(QLatin1Char('\n'));
#else
  void *frames[64] = {};
  const int count = ::backtrace(frames, 64);

  if (count <= 0)
    return {};

  char **symbols = ::backtrace_symbols(frames, count);

  if (symbols == nullptr)
    return {};

  QStringList lines;

  for (int i = 0; i < count; ++i)
    lines.append(QString::fromLatin1(symbols[i]));

  free(symbols);
  return lines.join(QLatin1Char('\n'));
#endif
}

// Отчёт для падения из обычного кода: qFatal, terminate, исключение
// Windows. Пустой стек означает «снять его сейчас». Ошибка записи здесь не
// имеет смысла — приложение всё равно завершается, поэтому путь просто
// возвращается наружу.
QString persistReport(const QString &reason, const QString &stack) {
  const QString text =
      composeReport(makeHeader(reason), g_logRing.lines(),
                    stack.isEmpty() ? backtraceText() : stack);

  const QDir dir(g_reportsDir.isEmpty() ? crashReportsDir() : QString::fromUtf8(g_reportsDir));

  if (!dir.exists() && !dir.mkpath(QStringLiteral(".")))
    return {};

  const QString baseName = reportFileName();
  const QString stem = baseName.left(baseName.size() - 4);

  // NewOnly не даёт двум отчётам из одной миллисекунды затереть друг
  // друга: при занятом имени добавляем номер.
  for (int attempt = 1; attempt <= 1000; ++attempt) {
    const QString name =
        attempt == 1 ? baseName : QStringLiteral("%1-%2.log").arg(stem).arg(attempt);
    const QString path = dir.filePath(name);
    QFile file(path);

    if (file.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
      file.write(text.toUtf8());
      file.close();
      return path;
    }

    if (!QFile::exists(path)) return {};
  }

  return {};
}

void writeToStderr(QtMsgType type, const QMessageLogContext &context, const QString &message) {
  const QByteArray line = qFormatLogMessage(type, context, message).toLocal8Bit();

  std::fputs(line.constData(), stderr);
  std::fputc('\n', stderr);
  std::fflush(stderr);
}

void messageHandler(QtMsgType type, const QMessageLogContext &context, const QString &message) {
  const QString line = formatLogLine(type, context, message);
  g_logRing.append(line);
  appendSignalLog(line);

  // qFatal завершает процесс без сигнала: пишем отчёт здесь, пока можно
  // пользоваться обычным кодом. Само сообщение уже лежит в хвосте журнала.
  // После отчёта Qt вызовет abort(), и обработчик SIGABRT не должен писать
  // второй отчёт поверх первого.
  if (type == QtFatalMsg) {
    if (!persistReport(QStringLiteral("qFatal"), {}).isEmpty())
      g_crashInProgress.test_and_set(std::memory_order_acquire);
  }

  if (g_previousHandler != nullptr) {
    g_previousHandler(type, context, message);
    return;
  }

  // Прежнего обработчика не было: Qt печатал сообщения сам. Повторяем это,
  // иначе вывод в консоль пропал бы вместе с отчётами.
  writeToStderr(type, context, message);
}

void signalHandler(int signal, siginfo_t *, void *context) {
  // Повторное падение внутри обработчика: не пытаемся снова писать отчёт,
  // отдаём сигнал системе.
  if (g_crashInProgress.test_and_set(std::memory_order_acquire)) {
    ::signal(signal, SIG_DFL);
    ::raise(signal);
    return;
  }

  char fallbackReason[64];
  const char *reason = signalReasonUtf8(signal, fallbackReason, sizeof(fallbackReason));
  writeSafeReport(reason, true, signalContextAddress(context));

  // Обработчик по умолчанию и повтор сигнала: система должна получить своё
  // падение и, если настроено, записать core dump.
  ::signal(signal, SIG_DFL);
  ::raise(signal);
}

void terminateHandler() {
  QString reason = QCoreApplication::translate("YaMusic", "terminate (необработанное исключение)");

  // Что именно выбросили, видно только из текущего исключения: после
  // terminate восстановить его уже нельзя.
  if (std::current_exception() != nullptr) {
    try {
      std::rethrow_exception(std::current_exception());
    } catch (const std::exception &error) {
      reason = QStringLiteral("terminate: %1").arg(QString::fromUtf8(error.what()));
    } catch (...) {
      reason = QCoreApplication::translate("YaMusic", "terminate: неизвестное исключение");
    }
  }

  persistReport(reason, {});

  std::_Exit(EXIT_FAILURE);
}

} // namespace

Header makeHeader(const QString &reason) {
  Header header;

  header.reason = reason;
  header.timestamp = QDateTime::currentDateTime().toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
  header.version = g_version;
  header.platform = QStringLiteral("%1 (%2)")
                        .arg(QSysInfo::prettyProductName(), QSysInfo::currentCpuArchitecture());
  header.environment = QCoreApplication::translate("YaMusic", "Qt %1 · процесс %2 · каталог %3")
                           .arg(QString::fromLatin1(qVersion()))
                           .arg(QCoreApplication::applicationPid())
                           .arg(QDir::currentPath());

  return header;
}

Header parseHeader(const QString &text) {
  Header header;

  const QStringList lines = text.split(QLatin1Char('\n'));

  // Разбираем только шапку: дальше идут журнал и стек, и строка оттуда с
  // тем же началом не должна попасть в поле.
  for (const QString &line : lines) {
    const QString trimmed = line.trimmed();

    if (trimmed.startsWith(QStringLiteral("---")))
      break;

    auto valueOf = [&trimmed](const QString &prefix) {
      return trimmed.startsWith(prefix) ? trimmed.mid(prefix.size()).trimmed() : QString();
    };

    if (const QString reason = valueOf(QCoreApplication::translate("YaMusic", "Причина:")); !reason.isEmpty())
      header.reason = reason;
    else if (const QString stamp = valueOf(QCoreApplication::translate("YaMusic", "Время:")); !stamp.isEmpty())
      header.timestamp = stamp;
    else if (const QString version = valueOf(QCoreApplication::translate("YaMusic", "Версия:")); !version.isEmpty())
      header.version = version;
    else if (const QString platform = valueOf(QCoreApplication::translate("YaMusic", "Платформа:")); !platform.isEmpty())
      header.platform = platform;
    else if (const QString environment = valueOf(QCoreApplication::translate("YaMusic", "Окружение:"));
             !environment.isEmpty())
      header.environment = environment;
  }

  return header;
}

QString composeReport(const Header &header, const QStringList &logTail, const QString &backtrace) {
  QStringList lines;

  lines.append(QCoreApplication::translate("YaMusic", "Отчёт о падении YaMusic"));
  lines.append(QString());
  lines.append(QCoreApplication::translate("YaMusic", "Причина: %1").arg(header.reason));
  lines.append(QCoreApplication::translate("YaMusic", "Время: %1").arg(header.timestamp));
  lines.append(QCoreApplication::translate("YaMusic", "Версия: %1").arg(header.version));
  lines.append(QCoreApplication::translate("YaMusic", "Платформа: %1").arg(header.platform));

  if (!header.environment.isEmpty())
    lines.append(QCoreApplication::translate("YaMusic", "Окружение: %1").arg(header.environment));

  lines.append(QString());
  lines.append(QCoreApplication::translate("YaMusic", "--- Последние сообщения журнала ---"));

  if (logTail.isEmpty())
    lines.append(QCoreApplication::translate("YaMusic", "(журнал пуст)"));
  else
    lines.append(logTail.join(QLatin1Char('\n')));

  lines.append(QString());
  lines.append(QCoreApplication::translate("YaMusic", "--- Стек вызовов ---"));
  lines.append(backtrace.isEmpty() ? QCoreApplication::translate("YaMusic", "(стек недоступен)") : backtrace);
  lines.append(QString());

  return lines.join(QLatin1Char('\n'));
}

QString reportsDir() {
  return crashReportsDir();
}

QStringList reportPaths() {
  const QDir dir(reportsDir());

  if (!dir.exists())
    return {};

  const QStringList names =
      dir.entryList({QStringLiteral("crash-*.log")}, QDir::Files, QDir::Time);

  QStringList paths;

  for (const QString &name : names)
    paths.append(dir.filePath(name));

  return paths;
}

QString readReport(const QString &path) {
  QFile file(path);

  if (!file.open(QIODevice::ReadOnly))
    return {};

  return QString::fromUtf8(file.readAll());
}

void install(const QString &version) {
  if (g_installed)
    return;

  g_installed = true;
  g_version = version.isEmpty() ? QStringLiteral("0.0.0") : version;
  g_reportsDir = crashReportsDir().toUtf8();

  QDir().mkpath(QString::fromUtf8(g_reportsDir));

  // Строки и таблица модулей готовятся до установки обработчиков: в
  // сигнальном обработчике нельзя ни переводить, ни разбирать пути.
  prepareSignalLabels();
#if defined(__linux__)
  g_moduleCount.store(0, std::memory_order_relaxed);
  dl_iterate_phdr(collectModule, nullptr);
#endif
  g_safeReady.store(true, std::memory_order_release);

  g_previousHandler = qInstallMessageHandler(messageHandler);
  std::set_terminate(terminateHandler);

#ifdef Q_OS_WIN
  // На Windows сигналы POSIX-модели не ловят нарушение доступа: падение
  // приходит необработанным исключением.
  SetUnhandledExceptionFilter([](EXCEPTION_POINTERS *) -> LONG {
    if (g_crashInProgress.test_and_set(std::memory_order_acquire))
      return EXCEPTION_CONTINUE_SEARCH;

    writeSafeReport(g_labels.unhandledException, true);

    return EXCEPTION_EXECUTE_HANDLER;
  });
#else
  // Обработчик сигналов запускается на отдельном стеке: при переполнении
  // основного стека отчёт всё равно должен записаться. SA_SIGINFO даёт
  // контекст с адресом инструкции, на которой произошло падение.
  stack_t altStack{};
  altStack.ss_sp = g_signalStack;
  altStack.ss_size = sizeof(g_signalStack);
  altStack.ss_flags = 0;
  sigaltstack(&altStack, nullptr);

  struct sigaction action{};
  action.sa_sigaction = signalHandler;
  sigemptyset(&action.sa_mask);
  action.sa_flags = SA_ONSTACK | SA_SIGINFO;

  for (int signal : {SIGSEGV, SIGABRT, SIGBUS, SIGILL, SIGFPE})
    sigaction(signal, &action, nullptr);
#endif
}

QString writeReport(const QString &reason, const QString &backtrace) {
  return persistReport(reason, backtrace);
}

} // namespace Crash
