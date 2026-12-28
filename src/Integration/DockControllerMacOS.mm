#include "DockControllerMacOS.h"

#include <QCoreApplication>
#include <QTimer>

#import <AppKit/AppKit.h>

// Собирается с ARC (см. CMakeLists.txt).

// Приёмник действий меню Dock. NSMenuItem не удерживает target, поэтому
// сильную ссылку держит Impl.
@interface YaMusicDockMenuTarget : NSObject
@property(nonatomic, assign) DockController *controller;
- (void)playPause:(id)sender;
- (void)nextTrack:(id)sender;
- (void)previousTrack:(id)sender;
@end

@implementation YaMusicDockMenuTarget

- (void)playPause:(id)sender {
  (void)sender;
  if (self.controller) self.controller->playPause();
}

- (void)nextTrack:(id)sender {
  (void)sender;
  if (self.controller) self.controller->next();
}

- (void)previousTrack:(id)sender {
  (void)sender;
  if (self.controller) self.controller->previous();
}

@end

// Приёмник Apple Event повторного открытия приложения (клик по иконке Dock
// или запуск из Finder/Spotlight, когда приложение уже работает).
@interface YaMusicReopenTarget : NSObject
@property(nonatomic, assign) DockController *controller;
- (void)handleReopen:(NSAppleEventDescriptor *)event
     withReplyEvent:(NSAppleEventDescriptor *)reply;
@end

@implementation YaMusicReopenTarget

- (void)handleReopen:(NSAppleEventDescriptor *)event
     withReplyEvent:(NSAppleEventDescriptor *)reply {
  (void)event;
  (void)reply;
  if (self.controller) self.controller->requestRaise();
}

@end

// QCocoaApplicationDelegate (делегат NSApplication, который ставит Qt)
// спрашивается AppKit методом applicationDockMenu: и хранит меню Dock в
// свойстве dockMenu — именно его заполняет QMenu::setAsDockMenu(). Метода
// нет в публичном заголовке, поэтому он вызывается через категорию,
// объявленную только для компиляции.
@interface NSObject (YaMusicDockMenuSupport)
- (void)setDockMenu:(NSMenu *)menu;
@end

class DockControllerMacOS::Impl {
public:
  explicit Impl(DockController *owner) {
    // Запоминаем исходную иконку бандла, чтобы вернуть её при выключении
    // обложки.
    originalIcon = NSApp.applicationIconImage;

    menu = [[NSMenu alloc] initWithTitle:@""];
    menu.autoenablesItems = NO;

    menuTarget = [[YaMusicDockMenuTarget alloc] init];
    menuTarget.controller = owner;

    titleItem = [[NSMenuItem alloc] initWithTitle:@""
                                           action:nil
                                    keyEquivalent:@""];
    titleItem.enabled = NO;
    titleItem.hidden = YES;
    [menu addItem:titleItem];

    detailsItem = [[NSMenuItem alloc] initWithTitle:@""
                                             action:nil
                                      keyEquivalent:@""];
    detailsItem.enabled = NO;
    detailsItem.hidden = YES;
    [menu addItem:detailsItem];

    trackSeparator = [NSMenuItem separatorItem];
    trackSeparator.hidden = YES;
    [menu addItem:trackSeparator];

    playPauseItem = [[NSMenuItem alloc] initWithTitle:@""
                                               action:@selector(playPause:)
                                        keyEquivalent:@""];
    playPauseItem.target = menuTarget;
    playPauseItem.enabled = NO;
    [menu addItem:playPauseItem];

    nextItem = [[NSMenuItem alloc] initWithTitle:@""
                                          action:@selector(nextTrack:)
                                   keyEquivalent:@""];
    nextItem.target = menuTarget;
    nextItem.enabled = NO;
    [menu addItem:nextItem];

    previousItem = [[NSMenuItem alloc] initWithTitle:@""
                                              action:@selector(previousTrack:)
                                       keyEquivalent:@""];
    previousItem.target = menuTarget;
    previousItem.enabled = NO;
    [menu addItem:previousItem];

    installDockMenu();
  }

  ~Impl() {
    if (reopenTarget != nil) {
      [[NSAppleEventManager sharedAppleEventManager]
          removeEventHandlerForEventClass:kCoreEventClass
                               andEventID:kAEReopenApplication];
    }
  }

  void updateMenu(const DockController::MenuState &state) {
    titleItem.hidden = !state.hasTrack;
    titleItem.title = state.title.toNSString();

    const bool hasDetails = state.hasTrack && !state.details.isEmpty();
    detailsItem.hidden = !hasDetails;
    detailsItem.title = state.details.toNSString();

    trackSeparator.hidden = !state.hasTrack;

    playPauseItem.title = state.playPauseLabel.toNSString();
    playPauseItem.enabled = state.hasTrack;

    nextItem.title = state.nextLabel.toNSString();
    nextItem.enabled = state.canSkip;

    previousItem.title = state.previousLabel.toNSString();
    previousItem.enabled = state.canSkip;
  }

  void setCover(const QImage &composite) {
    if (composite.isNull()) {
      [NSApp setApplicationIconImage:originalIcon];
      return;
    }

    if (NSImage *image = toDockImage(composite)) {
      [NSApp setApplicationIconImage:image];
    }
  }

  void installDockMenu() {
    id delegate = NSApp.delegate;
    if (delegate == nil) return;

    const SEL selector = NSSelectorFromString(@"setDockMenu:");
    if ([delegate respondsToSelector:selector]) {
      [delegate setDockMenu:menu];
    }
  }

  void watchReopen(DockController *owner) {
    if (reopenTarget != nil) return;

    reopenTarget = [[YaMusicReopenTarget alloc] init];
    reopenTarget.controller = owner;

    // AppKit ставит свой обработчик, пока завершается запуск, — наш
    // встаёт после того, как цикл событий уже поработал. Туда же меню Dock
    // передаётся делегату приложения, если тот появился позже конструктора.
    QTimer::singleShot(0, owner, [this]() {
      installDockMenu();

      if (reopenTarget == nil) return;
      [[NSAppleEventManager sharedAppleEventManager]
          setEventHandler:reopenTarget
               andSelector:@selector(handleReopen:withReplyEvent:)
             forEventClass:kCoreEventClass
                andEventID:kAEReopenApplication];
    });
  }

  // NSImage из QImage на каждом размере, как у .icns: Dock и Cmd+Tab
  // выбирают подходящий, а не уменьшают 1024-пиксельный.
  static NSImage *toDockImage(const QImage &image) {
    static const int sizes[] = {16, 32, 64, 128, 256, 512, 1024};

    NSImage *result = [[NSImage alloc] initWithSize:NSMakeSize(128, 128)];
    for (const int pixels : sizes) {
      const QImage scaled =
          pixels == image.width()
              ? image
              : image.scaled(pixels, pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
      CGImageRef cgImage = scaled.toCGImage();
      if (cgImage == nullptr) continue;

      NSBitmapImageRep *rep = [[NSBitmapImageRep alloc] initWithCGImage:cgImage];
      CGImageRelease(cgImage);
      rep.size = NSMakeSize(pixels, pixels);
      [result addRepresentation:rep];
    }
    if (result.representations.count == 0) return nil;
    return result;
  }

  NSImage *originalIcon = nil;
  NSMenu *menu = nil;
  YaMusicDockMenuTarget *menuTarget = nil;
  YaMusicReopenTarget *reopenTarget = nil;
  NSMenuItem *titleItem = nil;
  NSMenuItem *detailsItem = nil;
  NSMenuItem *trackSeparator = nil;
  NSMenuItem *playPauseItem = nil;
  NSMenuItem *nextItem = nil;
  NSMenuItem *previousItem = nil;
};

DockControllerMacOS::DockControllerMacOS(PlaybackController *playback,
                                         AppSettingsController *settings, QObject *parent)
    : DockController(playback, settings, parent), d(new Impl(this)) {
  initialize();
}

DockControllerMacOS::~DockControllerMacOS() {
  delete d;
}

void DockControllerMacOS::platformUpdateMenu(const MenuState &state) {
  d->updateMenu(state);
}

void DockControllerMacOS::platformSetCover(const QImage &composite) {
  d->setCover(composite);
}

void DockControllerMacOS::platformWatchReopen() {
  d->watchReopen(this);
}
