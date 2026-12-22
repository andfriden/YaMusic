#include "NotificationBackendMacOS.h"

#include <QCoreApplication>
#include <QDebug>
#include <QMetaObject>
#include <QPointer>
#include <QTemporaryDir>

#import <Foundation/Foundation.h>
#import <UserNotifications/UserNotifications.h>

// Собирается с ARC (см. CMakeLists.txt).

// Показывает уведомление и когда приложение на переднем плане (иначе
// macOS по умолчанию держит его в Центре уведомлений), и сообщает о клике.
@interface YaMusicNotificationDelegate : NSObject <UNUserNotificationCenterDelegate>
@property(nonatomic, copy) void (^onActivated)(void);
@end

@implementation YaMusicNotificationDelegate

- (void)userNotificationCenter:(UNUserNotificationCenter *)center
       willPresentNotification:(UNNotification *)notification
         withCompletionHandler:(void (^)(UNNotificationPresentationOptions))completionHandler {
  completionHandler(UNNotificationPresentationOptionBanner | UNNotificationPresentationOptionList);
}

- (void)userNotificationCenter:(UNUserNotificationCenter *)center
    didReceiveNotificationResponse:(UNNotificationResponse *)response
             withCompletionHandler:(void (^)(void))completionHandler {
  if ([response.actionIdentifier isEqualToString:UNNotificationDefaultActionIdentifier] &&
      self.onActivated) {
    self.onActivated();
  }
  completionHandler();
}

@end

namespace {

// nil вне бандла приложения (тестовые бинарники): UserNotifications бросает
// исключение для процесса без bundle identifier.
UNUserNotificationCenter *notificationCenter() {
  if (!NSBundle.mainBundle.bundleIdentifier) {
    qWarning() << "Notifications: no bundle identifier, skipping";
    return nil;
  }
  return UNUserNotificationCenter.currentNotificationCenter;
}

} // namespace

class NotificationBackendMacOS::Impl {
public:
  Impl() : coverDir() {}

  ~Impl() {
    UNUserNotificationCenter *center = notificationCenter();
    if (center != nil && center.delegate == delegate) {
      center.delegate = nil;
    }
  }

  YaMusicNotificationDelegate *delegate = nil;
  QTemporaryDir coverDir;
  quint64 coverSerial = 0;
};

NotificationBackendMacOS::NotificationBackendMacOS(QObject *parent)
    : NotificationBackend(parent), d(new Impl()) {
  UNUserNotificationCenter *center = notificationCenter();
  if (center == nil) return;

  YaMusicNotificationDelegate *delegate = [[YaMusicNotificationDelegate alloc] init];
  QPointer<NotificationBackendMacOS> self(this);
  delegate.onActivated = ^{
    // Уведомления приходят на своей очереди: переводим в поток Qt.
    QMetaObject::invokeMethod(
        qApp,
        [self]() {
          if (self) emit self->activated();
        },
        Qt::QueuedConnection);
  };
  // Центр держит только слабую ссылку, сильную держит Impl.
  center.delegate = delegate;
  d->delegate = delegate;
}

NotificationBackendMacOS::~NotificationBackendMacOS() {
  delete d;
}

void NotificationBackendMacOS::showTrack(const QString &title, const QString &artist,
                                         const QImage &cover) {
  send(title, artist, cover);
}

void NotificationBackendMacOS::updateTrackCover(const QString &title, const QString &artist,
                                                const QImage &cover) {
  // Тот же идентификатор запроса заменяет показанное уведомление на месте.
  send(title, artist, cover);
}

void NotificationBackendMacOS::send(const QString &title, const QString &artist,
                                    const QImage &cover) {
  UNUserNotificationCenter *center = notificationCenter();
  if (center == nil) return;

  UNMutableNotificationContent *content = [[UNMutableNotificationContent alloc] init];
  content.title = title.toNSString();
  content.body = artist.toNSString();

  if (!cover.isNull() && d->coverDir.isValid()) {
    // Файл, который система переносит в своё хранилище: каждый раз новый.
    const QString path =
        d->coverDir.filePath(QStringLiteral("cover-%1.png").arg(++d->coverSerial));
    if (cover.save(path, "PNG")) {
      NSURL *url = [NSURL fileURLWithPath:path.toNSString()];
      UNNotificationAttachment *attachment =
          [UNNotificationAttachment attachmentWithIdentifier:@"cover" URL:url options:nil error:nil];
      if (attachment != nil) content.attachments = @[ attachment ];
    }
  }

  // Один идентификатор: новое уведомление заменяет предыдущее, а не
  // копится стопкой при перелистывании треков.
  UNNotificationRequest *request =
      [UNNotificationRequest requestWithIdentifier:@"yamusic-track" content:content trigger:nil];

  // Спрашивает пользователя только в первый раз; при отказе ничего не
  // показывается, приложение продолжает работать.
  [center requestAuthorizationWithOptions:UNAuthorizationOptionAlert
                        completionHandler:^(BOOL granted, NSError *) {
                          if (!granted) return;
                          [center addNotificationRequest:request
                                   withCompletionHandler:^(NSError *error) {
                                     if (error != nil) {
                                       qWarning() << "Notifications: can't add request"
                                                  << QString::fromNSString(error.localizedDescription);
                                     }
                                   }];
                        }];
}
