#include "NotificationBackendWindows.h"

#include <QDebug>
#include <QImage>

#include <iterator>

#include <windows.h>

#include <shellapi.h>

namespace {

// Qt's tray icon, as Shell_NotifyIcon() knows it: Qt registers it with
// uID 0 on a hidden window of its own, titled "QTrayIconMessageWindow"
// (qwindowssystemtrayicon.cpp) — no public API hands either out.
HWND qtTrayWindow() {
  struct Search {
    DWORD process = GetCurrentProcessId();
    HWND found = nullptr;
  } search;

  EnumWindows(
      [](HWND hwnd, LPARAM param) -> BOOL {
        auto *search = reinterpret_cast<Search *>(param);
        DWORD process = 0;
        GetWindowThreadProcessId(hwnd, &process);
        wchar_t title[32] = {};
        if (process == search->process && GetWindowTextW(hwnd, title, 32) > 0 &&
            wcscmp(title, L"QTrayIconMessageWindow") == 0) {
          search->found = hwnd;
          return FALSE;
        }
        return TRUE;
      },
      reinterpret_cast<LPARAM>(&search));

  return search.found;
}

void copyTruncated(const QString &text, wchar_t *target, int capacity) {
  const QString truncated = text.left(capacity - 1);
  truncated.toWCharArray(target);
  target[truncated.size()] = L'\0';
}

} // namespace

NotificationBackendWindows::NotificationBackendWindows(QObject *parent)
    : NotificationBackend(parent) {}

NotificationBackendWindows::~NotificationBackendWindows() {
  if (m_balloonIcon != nullptr) DestroyIcon(static_cast<HICON>(m_balloonIcon));
}

void NotificationBackendWindows::showTrack(const QString &title, const QString &artist,
                                           const QImage &cover) {
  showBalloon(title, artist, cover);
}

void NotificationBackendWindows::updateTrackCover(const QString &, const QString &, const QImage &) {
  // Всплывающую подсказку трея нельзя обновить на месте: сервис ждёт
  // обложку до первого показа и отправляет уведомление один раз.
}

void NotificationBackendWindows::showBalloon(const QString &title, const QString &artist,
                                             const QImage &cover) {
  const HWND hwnd = qtTrayWindow();
  if (hwnd == nullptr) {
    qWarning() << "Notifications: Qt tray window not found, track notification skipped";
    return;
  }

  NOTIFYICONDATAW data = {};
  data.cbSize = sizeof(data);
  data.hWnd = hwnd;
  data.uID = 0;
  data.uFlags = NIF_INFO | NIF_SHOWTIP;
  data.uTimeout = 5000;
  // Как и Qt: пустой текст не показывает подсказку вовсе.
  copyTruncated(artist.isEmpty() ? QStringLiteral(" ") : artist, data.szInfo,
                int(std::size(data.szInfo)));
  copyTruncated(title, data.szInfoTitle, int(std::size(data.szInfoTitle)));
  data.dwInfoFlags = NIIF_NOSOUND;

  HICON icon = cover.isNull() ? nullptr : cover.toImage().toHICON();
  if (icon != nullptr) {
    data.dwInfoFlags |= NIIF_USER | NIIF_LARGE_ICON;
    data.hBalloonIcon = icon;
  }

  Shell_NotifyIconW(NIM_MODIFY, &data);

  if (m_balloonIcon != nullptr) DestroyIcon(static_cast<HICON>(m_balloonIcon));
  m_balloonIcon = icon;
}
