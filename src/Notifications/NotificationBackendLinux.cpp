#include "NotificationBackendLinux.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QPainter>
#include <QStandardPaths>
#include <QStringList>
#include <QSvgRenderer>
#include <QVariantMap>

#include <utility>

namespace {

// (iiibiiay): width, height, rowstride, has_alpha, bits_per_sample,
// channels, image data — формат подсказки «image-data» из
// freedesktop.org Notifications.
QDBusArgument &operator<<(QDBusArgument &arg, const QImage &image) {
  arg.beginStructure();
  arg << image.width() << image.height() << static_cast<int>(image.bytesPerLine()) << true << 8
      << 4 << QByteArray(reinterpret_cast<const char *>(image.constBits()),
                         static_cast<int>(image.sizeInBytes()));
  arg.endStructure();
  return arg;
}

constexpr auto kAppIconResource = ":/qt/qml/YaMusic/assets/app-icon.svg";

// Имя иконки приложения для заголовка уведомления, а не путь: путь в
// app_icon сервер (KDE Plasma) принимает за изображение уведомления и
// заменяет им обложку трека (image-data). Имя находится через тему
// hicolor, куда иконку ставит установка (share/icons/hicolor/scalable/apps/
// yamusic.svg). Сборка прямо из репозитория такой установки не имеет,
// поэтому логотип один раз кладётся туда же.
QString appIconName() {
  static const QString name = [] {
    const QString iconName = QStringLiteral("yamusic");
    const QString installed = QStandardPaths::locate(
        QStandardPaths::GenericDataLocation,
        QStringLiteral("icons/hicolor/scalable/apps/yamusic.svg"));
    const QString dir =
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) +
        QStringLiteral("/icons/hicolor/scalable/apps");
    const QString svg = dir + QStringLiteral("/yamusic.svg");
    if (installed.isEmpty() && !QFile::exists(svg)) {
      QDir().mkpath(dir);
      QFile::copy(QString::fromLatin1(kAppIconResource), svg);
      QFile::setPermissions(svg, QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                     QFileDevice::ReadGroup | QFileDevice::ReadOther);
    }
    return iconName;
  }();
  return name;
}

// Что показывается вместо обложки, если у трека её нет: логотип приложения.
QImage placeholderCover() {
  static const QImage logo = []() {
    constexpr int kSide = 256;
    QImage image(kSide, kSide, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QSvgRenderer renderer(QString::fromLatin1(kAppIconResource));
    QPainter painter(&image);
    renderer.render(&painter, QRectF(0, 0, kSide, kSide));
    return image;
  }();
  return logo;
}

} // namespace

NotificationBackendLinux::NotificationBackendLinux(QObject *parent)
    : NotificationBackend(parent) {
  QDBusConnection::sessionBus().connect(QStringLiteral("org.freedesktop.Notifications"),
                                        QStringLiteral("/org/freedesktop/Notifications"),
                                        QStringLiteral("org.freedesktop.Notifications"),
                                        QStringLiteral("NotificationClosed"), this,
                                        SLOT(onNotificationClosed(uint, uint)));
  QDBusConnection::sessionBus().connect(QStringLiteral("org.freedesktop.Notifications"),
                                        QStringLiteral("/org/freedesktop/Notifications"),
                                        QStringLiteral("org.freedesktop.Notifications"),
                                        QStringLiteral("ActionInvoked"), this,
                                        SLOT(onActionInvoked(uint, QString)));
}

void NotificationBackendLinux::onNotificationClosed(uint id, uint reason) {
  Q_UNUSED(reason);
  m_ownIds.remove(id);
  if (id == m_id) m_id = 0;
}

void NotificationBackendLinux::onActionInvoked(uint id, const QString &actionKey) {
  if (!m_ownIds.contains(id) || actionKey != QStringLiteral("default")) return;
  emit activated();
}

void NotificationBackendLinux::showTrack(const QString &title, const QString &artist,
                                         const QImage &cover) {
  send({title, artist, cover, 5000});
}

void NotificationBackendLinux::updateTrackCover(const QString &title, const QString &artist,
                                                const QImage &cover) {
  // Пока уведомление ещё на экране (тот же таймаут 5 секунд), иначе
  // опоздавшая обложка не должна показывать уведомление заново.
  if (m_pending ||
      (m_id != 0 && m_sentAt.isValid() && !m_sentAt.hasExpired(5000))) {
    showTrack(title, artist, cover);
  }
}

void NotificationBackendLinux::send(const Request &request) {
  if (m_pending) {
    m_queued = request;
    return;
  }

  if (m_id != 0 && (!m_sentAt.isValid() || m_sentAt.hasExpired(request.timeoutMs))) {
    m_id = 0; // уже исчезло с экрана: это новое всплывающее, а не обновление
  }

  QVariantMap hints;
  // Позволяет серверу взять имя и иконку из установленного .desktop файла;
  // app_icon ниже называет ту же иконку на случай, если его нет.
  hints.insert(QStringLiteral("desktop-entry"), QStringLiteral("YaMusic"));
  // Всегда изображение: без него обновление на месте оставляет обложку
  // предыдущего трека (Plasma её не очищает), поэтому трек без обложки
  // получает логотип приложения.
  const QImage image = (request.cover.isNull() ? placeholderCover() : request.cover.toImage())
                           .convertToFormat(QImage::Format_RGBA8888);
  QDBusArgument arg;
  arg << image;
  hints.insert(QStringLiteral("image-data"), QVariant::fromValue(arg));

  // Обычное сообщение, а не QDBusInterface: создание интерфейса просит
  // сервер представиться и ждёт ответа.
  QDBusMessage message = QDBusMessage::createMethodCall(
      QStringLiteral("org.freedesktop.Notifications"),
      QStringLiteral("/org/freedesktop/Notifications"),
      QStringLiteral("org.freedesktop.Notifications"), QStringLiteral("Notify"));
  message << QStringLiteral("YaMusic") << m_id << appIconName() << request.title
          << request.body
          // "default": действие по клику на само уведомление.
          << QStringList{QStringLiteral("default"), tr("Показать плеер")} << hints
          << request.timeoutMs;

  m_pending = true;
  auto *watcher =
      new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher]() {
    watcher->deleteLater();
    const QDBusPendingReply<uint> reply = *watcher;
    m_pending = false;
    if (reply.isValid()) {
      m_id = reply.value();
      m_sentAt.start();
      m_ownIds.insert(m_id);
    }
    if (const std::optional<Request> queued = std::exchange(m_queued, std::nullopt)) {
      send(*queued);
    }
  });
}
