#include "TrayController.h"

#include <QCoreApplication>
#include <QStringList>
#include <QVariantMap>
#include <memory>

#ifdef YAMUSIC_TRAY_DBUS

#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QDebug>
#include <QImage>
#include <QPainter>
#include <QSvgRenderer>
#include <QtEndian>

namespace {

// Иконка в формате SNI: (iiay) — размеры и пиксели ARGB32 в сетевом
// порядке байтов.
struct TrayIconPixmap {
  int width = 0;
  int height = 0;
  QByteArray pixels;
};

QDBusArgument &operator<<(QDBusArgument &arg, const TrayIconPixmap &pixmap) {
  arg.beginStructure();
  arg << pixmap.width << pixmap.height << pixmap.pixels;
  arg.endStructure();
  return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, TrayIconPixmap &pixmap) {
  arg.beginStructure();
  arg >> pixmap.width >> pixmap.height >> pixmap.pixels;
  arg.endStructure();
  return arg;
}

// Подсказка SNI: (sa(iiay)ss) — имя иконки, иконки, заголовок, текст.
struct TrayToolTip {
  QString icon;
  QList<TrayIconPixmap> pixmaps;
  QString title;
  QString text;
};

QDBusArgument &operator<<(QDBusArgument &arg, const TrayToolTip &tip) {
  arg.beginStructure();
  arg << tip.icon << tip.pixmaps << tip.title << tip.text;
  arg.endStructure();
  return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, TrayToolTip &tip) {
  arg.beginStructure();
  arg >> tip.icon >> tip.pixmaps >> tip.title >> tip.text;
  arg.endStructure();
  return arg;
}

// Пункт меню DBusMenu: (ia{sv}av) — идентификатор, свойства, дети.
struct TrayMenuItem {
  int id = 0;
  QVariantMap properties;
  QList<TrayMenuItem> children;
};

QDBusArgument &operator<<(QDBusArgument &arg, const TrayMenuItem &item) {
  arg.beginStructure();
  arg << item.id << item.properties;
  arg.beginArray(QMetaType::fromType<QDBusVariant>());
  for (const TrayMenuItem &child : item.children)
    arg << QDBusVariant(QVariant::fromValue(child));
  arg.endArray();
  arg.endStructure();
  return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, TrayMenuItem &item) {
  arg.beginStructure();
  arg >> item.id >> item.properties;
  item.children.clear();
  arg.beginArray();
  while (!arg.atEnd()) {
    QDBusVariant value;
    arg >> value;
    item.children.append(qdbus_cast<TrayMenuItem>(value.variant()));
  }
  arg.endArray();
  arg.endStructure();
  return arg;
}

// Элемент ответа GetGroupProperties: (ia{sv}).
struct TrayMenuProperties {
  int id = 0;
  QVariantMap properties;
};

QDBusArgument &operator<<(QDBusArgument &arg, const TrayMenuProperties &item) {
  arg.beginStructure();
  arg << item.id << item.properties;
  arg.endStructure();
  return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, TrayMenuProperties &item) {
  arg.beginStructure();
  arg >> item.id >> item.properties;
  arg.endStructure();
  return arg;
}

// Событие EventGroup: (isvu).
struct TrayMenuEvent {
  int id = 0;
  QString eventId;
  QDBusVariant data;
  uint timestamp = 0;
};

QDBusArgument &operator<<(QDBusArgument &arg, const TrayMenuEvent &event) {
  arg.beginStructure();
  arg << event.id << event.eventId << event.data << event.timestamp;
  arg.endStructure();
  return arg;
}

const QDBusArgument &operator>>(const QDBusArgument &arg, TrayMenuEvent &event) {
  arg.beginStructure();
  arg >> event.id >> event.eventId >> event.data >> event.timestamp;
  arg.endStructure();
  return arg;
}

QString translateTray(const char *text) {
  return QCoreApplication::translate("TrayController", text);
}

} // namespace

Q_DECLARE_METATYPE(TrayIconPixmap)
Q_DECLARE_METATYPE(TrayToolTip)
Q_DECLARE_METATYPE(TrayMenuItem)
Q_DECLARE_METATYPE(TrayMenuProperties)
Q_DECLARE_METATYPE(TrayMenuEvent)

namespace {

class LinuxTray;

class ItemAdaptor : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.kde.StatusNotifierItem")

  Q_PROPERTY(QString Category READ category CONSTANT)
  Q_PROPERTY(QString Id READ id CONSTANT)
  Q_PROPERTY(QString Title READ title CONSTANT)
  Q_PROPERTY(QString Status READ status CONSTANT)
  Q_PROPERTY(QString IconName READ iconName CONSTANT)
  Q_PROPERTY(QList<TrayIconPixmap> IconPixmap READ iconPixmaps NOTIFY NewIcon)
  Q_PROPERTY(QString OverlayIconName READ overlayIconName CONSTANT)
  Q_PROPERTY(QList<TrayIconPixmap> OverlayIconPixmap READ emptyPixmaps CONSTANT)
  Q_PROPERTY(QString AttentionIconName READ attentionIconName CONSTANT)
  Q_PROPERTY(QList<TrayIconPixmap> AttentionIconPixmap READ emptyPixmaps CONSTANT)
  Q_PROPERTY(TrayToolTip ToolTip READ toolTip NOTIFY NewToolTip)
  Q_PROPERTY(QDBusObjectPath Menu READ menu CONSTANT)
  Q_PROPERTY(bool ItemIsMenu READ itemIsMenu CONSTANT)
  Q_PROPERTY(int WindowId READ windowId CONSTANT)

public:
  ItemAdaptor(QObject *parent, LinuxTray *tray);

public slots:
  void Activate(int x, int y);
  void SecondaryActivate(int x, int y);
  void ContextMenu(int x, int y);
  void Scroll(int delta, const QString &orientation);

signals:
  void NewIcon();
  void NewToolTip();
  void NewStatus(const QString &status);
  void NewTitle();
  void NewMenu();

public:
  QString category() const { return QStringLiteral("ApplicationStatus"); }
  QString id() const { return QStringLiteral("YaMusic"); }
  QString title() const { return QStringLiteral("YaMusic"); }
  QString status() const { return QStringLiteral("Active"); }
  QString iconName() const { return QString(); }
  QString overlayIconName() const { return QString(); }
  QString attentionIconName() const { return QString(); }
  QList<TrayIconPixmap> emptyPixmaps() const { return {}; }
  QList<TrayIconPixmap> iconPixmaps() const;
  TrayToolTip toolTip() const;
  QDBusObjectPath menu() const;
  bool itemIsMenu() const { return true; }
  int windowId() const { return 0; }

private:
  LinuxTray *m_tray = nullptr;
};

class MenuAdaptor : public QDBusAbstractAdaptor {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "com.canonical.dbusmenu")

  Q_PROPERTY(uint Version READ version CONSTANT)
  Q_PROPERTY(QString Status READ status CONSTANT)
  Q_PROPERTY(QStringList IconThemePath READ iconThemePath CONSTANT)
  Q_PROPERTY(QString TextDirection READ textDirection CONSTANT)

public:
  MenuAdaptor(QObject *parent, LinuxTray *tray);

public slots:
  void GetLayout(int parentId, int recursionDepth, const QStringList &propertyNames,
                 uint &revision, TrayMenuItem &layout);
  QList<TrayMenuProperties> GetGroupProperties(const QList<int> &ids,
                                               const QStringList &propertyNames);
  QDBusVariant GetProperty(int id, const QString &name);
  void Event(int id, const QString &eventId, const QDBusVariant &data, uint timestamp);
  void EventGroup(const QList<TrayMenuEvent> &events, QList<int> &idErrors);
  bool AboutToShow(int id);
  void AboutToShowGroup(const QList<int> &ids, QList<int> &updatesNeeded,
                        QList<int> &idErrors);

signals:
  void LayoutUpdated(uint revision, int parent);
  void ItemActivationRequested(int id, uint timestamp);

public:
  uint version() const { return 3; }
  QString status() const { return QStringLiteral("normal"); }
  QStringList iconThemePath() const { return {}; }
  QString textDirection() const { return QStringLiteral("ltr"); }

private:
  LinuxTray *m_tray = nullptr;
};

} // namespace

#endif // YAMUSIC_TRAY_DBUS

class TrayController::Private {
public:
  explicit Private(TrayController *owner) : q(owner) {}

  TrayController *q = nullptr;

  bool available = false;
  bool windowVisible = true;
  bool playing = false;
  bool hasTrack = false;
  bool canSkip = false;
  QString tooltip;

#ifdef YAMUSIC_TRAY_DBUS
  std::unique_ptr<LinuxTray> linuxTray;
#endif
};

#ifdef YAMUSIC_TRAY_DBUS

namespace {

class LinuxTray : public QObject {
  Q_OBJECT

public:
  explicit LinuxTray(TrayController *owner);
  ~LinuxTray() override;

  bool isAvailable() const { return m_available; }

  void updateMenu();
  void updateToolTip();
  void activate();
  void requestPlayPause();
  void requestNext();
  void requestPrevious();
  void requestQuit();

  TrayMenuItem menuTree() const;
  QVariantMap itemProperties(int id) const;
  void handleEvent(int id, const QString &eventId);
  TrayToolTip toolTip() const;
  QList<TrayIconPixmap> iconPixmaps();
  QDBusObjectPath menuPath() const;

signals:
  void availableChanged(bool available);
  void menuLayoutChanged(uint revision);

private:
  void buildIconPixmaps();
  void registerItem();
  void setAvailable(bool available);

  TrayController *m_owner = nullptr;
  QDBusConnection m_bus;
  QString m_serviceName;
  QObject *m_itemHost = nullptr;
  QObject *m_menuHost = nullptr;
  ItemAdaptor *m_item = nullptr;
  MenuAdaptor *m_menu = nullptr;
  QDBusServiceWatcher *m_watcher = nullptr;
  bool m_available = false;
  uint m_revision = 1;
  QList<TrayIconPixmap> m_iconPixmaps;
};

ItemAdaptor::ItemAdaptor(QObject *parent, LinuxTray *tray)
    : QDBusAbstractAdaptor(parent), m_tray(tray) {}

QList<TrayIconPixmap> ItemAdaptor::iconPixmaps() const {
  return m_tray ? m_tray->iconPixmaps() : QList<TrayIconPixmap>();
}

TrayToolTip ItemAdaptor::toolTip() const {
  return m_tray ? m_tray->toolTip() : TrayToolTip();
}

QDBusObjectPath ItemAdaptor::menu() const {
  return m_tray ? m_tray->menuPath() : QDBusObjectPath();
}

void ItemAdaptor::Activate(int x, int y) {
  Q_UNUSED(x)
  Q_UNUSED(y)
  if (m_tray) m_tray->activate();
}

void ItemAdaptor::SecondaryActivate(int x, int y) {
  Q_UNUSED(x)
  Q_UNUSED(y)
  if (m_tray) m_tray->updateToolTip();
}

void ItemAdaptor::ContextMenu(int x, int y) {
  Q_UNUSED(x)
  Q_UNUSED(y)
}

void ItemAdaptor::Scroll(int delta, const QString &orientation) {
  Q_UNUSED(delta)
  Q_UNUSED(orientation)
}

MenuAdaptor::MenuAdaptor(QObject *parent, LinuxTray *tray)
    : QDBusAbstractAdaptor(parent), m_tray(tray) {}

void MenuAdaptor::GetLayout(int parentId, int recursionDepth, const QStringList &propertyNames,
                            uint &revision, TrayMenuItem &layout) {
  Q_UNUSED(recursionDepth)
  Q_UNUSED(propertyNames)

  if (!m_tray) {
    revision = 0;
    return;
  }

  revision = m_tray->menuTree().properties.value(QStringLiteral("revision")).toUInt();
  layout = m_tray->menuTree();

  if (parentId != 0) {
    layout.id = parentId;
    layout.properties = m_tray->itemProperties(parentId);
    layout.children.clear();
  }
}

QList<TrayMenuProperties> MenuAdaptor::GetGroupProperties(const QList<int> &ids,
                                                          const QStringList &propertyNames) {
  Q_UNUSED(propertyNames)

  QList<TrayMenuProperties> result;
  if (!m_tray) return result;

  for (int id : ids) {
    TrayMenuProperties item;
    item.id = id;
    item.properties = m_tray->itemProperties(id);
    result.append(item);
  }
  return result;
}

QDBusVariant MenuAdaptor::GetProperty(int id, const QString &name) {
  if (!m_tray) return QDBusVariant();

  return QDBusVariant(m_tray->itemProperties(id).value(name));
}

void MenuAdaptor::Event(int id, const QString &eventId, const QDBusVariant &data,
                        uint timestamp) {
  Q_UNUSED(data)
  Q_UNUSED(timestamp)
  if (m_tray) m_tray->handleEvent(id, eventId);
}

void MenuAdaptor::EventGroup(const QList<TrayMenuEvent> &events, QList<int> &idErrors) {
  idErrors.clear();
  if (!m_tray) return;

  for (const TrayMenuEvent &event : events) m_tray->handleEvent(event.id, event.eventId);
}

bool MenuAdaptor::AboutToShow(int id) {
  Q_UNUSED(id)
  return false;
}

void MenuAdaptor::AboutToShowGroup(const QList<int> &ids, QList<int> &updatesNeeded,
                                   QList<int> &idErrors) {
  Q_UNUSED(ids)
  updatesNeeded.clear();
  idErrors.clear();
}

LinuxTray::LinuxTray(TrayController *owner)
    : QObject(owner), m_owner(owner), m_bus(QDBusConnection::sessionBus()) {
  qDBusRegisterMetaType<TrayIconPixmap>();
  qDBusRegisterMetaType<TrayToolTip>();
  qDBusRegisterMetaType<TrayMenuItem>();
  qDBusRegisterMetaType<TrayMenuProperties>();
  qDBusRegisterMetaType<TrayMenuEvent>();

  if (!m_bus.isConnected()) {
    qInfo("Tray: no D-Bus session bus, StatusNotifierItem disabled");
    return;
  }

  m_serviceName = QStringLiteral("org.kde.StatusNotifierItem-%1-1")
                      .arg(QCoreApplication::applicationPid());

  if (!m_bus.registerService(m_serviceName)) {
    qWarning("Tray: cannot register D-Bus service %s", qUtf8Printable(m_serviceName));
    return;
  }

  m_itemHost = new QObject(this);
  m_menuHost = new QObject(this);
  m_item = new ItemAdaptor(m_itemHost, this);
  m_menu = new MenuAdaptor(m_menuHost, this);

  if (!m_bus.registerObject(QStringLiteral("/StatusNotifierItem"), m_itemHost,
                            QDBusConnection::ExportAdaptors) ||
      !m_bus.registerObject(QStringLiteral("/MenuBar"), m_menuHost,
                            QDBusConnection::ExportAdaptors)) {
    qWarning("Tray: cannot register StatusNotifierItem objects");
    m_bus.unregisterService(m_serviceName);
    return;
  }

  buildIconPixmaps();

  // Watcher может появиться позже (расширение AppIndicator в GNOME
  // запускается вместе с оболочкой), поэтому следим за владельцем имени.
  m_watcher = new QDBusServiceWatcher(QStringLiteral("org.kde.StatusNotifierWatcher"), m_bus,
                                      QDBusServiceWatcher::WatchForOwnerChange, this);
  connect(m_watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
          [this](const QString &, const QString &, const QString &newOwner) {
            if (newOwner.isEmpty()) {
              setAvailable(false);
              return;
            }
            registerItem();
          });

  registerItem();
}

LinuxTray::~LinuxTray() {
  if (!m_bus.isConnected()) return;

  m_bus.unregisterObject(QStringLiteral("/StatusNotifierItem"));
  m_bus.unregisterObject(QStringLiteral("/MenuBar"));
  if (!m_serviceName.isEmpty()) m_bus.unregisterService(m_serviceName);
}

void LinuxTray::registerItem() {
  if (m_serviceName.isEmpty()) return;

  QDBusMessage message = QDBusMessage::createMethodCall(
      QStringLiteral("org.kde.StatusNotifierWatcher"),
      QStringLiteral("/StatusNotifierWatcher"),
      QStringLiteral("org.kde.StatusNotifierWatcher"),
      QStringLiteral("RegisterStatusNotifierItem"));
  message << m_serviceName;

  auto *call = new QDBusPendingCallWatcher(m_bus.asyncCall(message, 1000), this);
  connect(call, &QDBusPendingCallWatcher::finished, this,
          [this](QDBusPendingCallWatcher *watcher) {
            setAvailable(!watcher->isError());
            watcher->deleteLater();
          });
}

void LinuxTray::setAvailable(bool available) {
  if (m_available == available) return;

  m_available = available;
  emit availableChanged(available);
}

void LinuxTray::updateMenu() {
  if (!m_menu || !m_available) return;

  ++m_revision;
  emit m_menu->LayoutUpdated(m_revision, 0);
}

void LinuxTray::updateToolTip() {
  if (m_item) emit m_item->NewToolTip();
}

void LinuxTray::activate() {
  if (m_owner) m_owner->toggleWindowRequested();
}

void LinuxTray::requestPlayPause() {
  if (m_owner) m_owner->playPauseRequested();
}

void LinuxTray::requestNext() {
  if (m_owner) m_owner->nextRequested();
}

void LinuxTray::requestPrevious() {
  if (m_owner) m_owner->previousRequested();
}

void LinuxTray::requestQuit() {
  if (m_owner) m_owner->quitRequested();
}

QVariantMap LinuxTray::itemProperties(int id) const {
  QVariantMap properties;

  if (id == 0) {
    properties.insert(QStringLiteral("children-display"), QStringLiteral("submenu"));
    return properties;
  }

  properties.insert(QStringLiteral("visible"), true);

  switch (id) {
  case 2:
  case 6:
    properties.insert(QStringLiteral("type"), QStringLiteral("separator"));
    return properties;
  case 1:
    properties.insert(QStringLiteral("label"), m_owner && m_owner->windowVisible()
                                                  ? translateTray("Скрыть окно")
                                                  : translateTray("Показать окно"));
    properties.insert(QStringLiteral("enabled"), true);
    properties.insert(QStringLiteral("type"), QStringLiteral("standard"));
    return properties;
  case 3:
    properties.insert(QStringLiteral("label"), m_owner && m_owner->playing()
                                                  ? translateTray("Пауза")
                                                  : translateTray("Воспроизвести"));
    properties.insert(QStringLiteral("enabled"), m_owner && m_owner->hasTrack());
    properties.insert(QStringLiteral("type"), QStringLiteral("standard"));
    return properties;
  case 4:
    properties.insert(QStringLiteral("label"), translateTray("Следующий трек"));
    properties.insert(QStringLiteral("enabled"), m_owner && m_owner->canSkip());
    properties.insert(QStringLiteral("type"), QStringLiteral("standard"));
    return properties;
  case 5:
    properties.insert(QStringLiteral("label"), translateTray("Предыдущий трек"));
    properties.insert(QStringLiteral("enabled"), m_owner && m_owner->canSkip());
    properties.insert(QStringLiteral("type"), QStringLiteral("standard"));
    return properties;
  case 7:
    properties.insert(QStringLiteral("label"), translateTray("Выход"));
    properties.insert(QStringLiteral("enabled"), true);
    properties.insert(QStringLiteral("type"), QStringLiteral("standard"));
    return properties;
  default:
    return {};
  }
}

TrayMenuItem LinuxTray::menuTree() const {
  TrayMenuItem root;
  root.id = 0;
  root.properties = itemProperties(0);

  const QList<int> ids = {1, 2, 3, 4, 5, 6, 7};
  for (int id : ids) {
    TrayMenuItem item;
    item.id = id;
    item.properties = itemProperties(id);
    root.children.append(item);
  }

  return root;
}

void LinuxTray::handleEvent(int id, const QString &eventId) {
  if (eventId != QStringLiteral("clicked")) return;

  switch (id) {
  case 1:
    activate();
    break;
  case 3:
    requestPlayPause();
    break;
  case 4:
    requestNext();
    break;
  case 5:
    requestPrevious();
    break;
  case 7:
    requestQuit();
    break;
  default:
    break;
  }
}

TrayToolTip LinuxTray::toolTip() const {
  TrayToolTip tip;
  tip.pixmaps = m_iconPixmaps;
  tip.title = QStringLiteral("YaMusic");
  tip.text = m_owner ? m_owner->tooltip() : QString();

  if (tip.text.isEmpty()) tip.text = QStringLiteral("YaMusic");
  return tip;
}

QDBusObjectPath LinuxTray::menuPath() const {
  return QDBusObjectPath(QStringLiteral("/MenuBar"));
}

QList<TrayIconPixmap> LinuxTray::iconPixmaps() {
  return m_iconPixmaps;
}

void LinuxTray::buildIconPixmaps() {
  QSvgRenderer renderer(QStringLiteral(":/qt/qml/YaMusic/assets/app-icon.svg"));
  if (!renderer.isValid()) {
    qWarning("Tray: app icon resource is unavailable");
    return;
  }

  const QList<int> sizes = {16, 22, 24, 32, 48};

  for (int size : sizes) {
    QImage image(size, size, QImage::Format_ARGB32);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    renderer.render(&painter);
    painter.end();

    // StatusNotifierItem ждёт ARGB32 в сетевом порядке байтов.
    QByteArray pixels;
    pixels.resize(image.width() * image.height() * 4);
    const auto *source = reinterpret_cast<const quint32 *>(image.constBits());

    for (int i = 0; i < image.width() * image.height(); ++i) {
      const quint32 value = qToBigEndian(source[i]);
      memcpy(pixels.data() + i * 4, &value, 4);
    }

    TrayIconPixmap pixmap;
    pixmap.width = image.width();
    pixmap.height = image.height();
    pixmap.pixels = pixels;
    m_iconPixmaps.append(pixmap);
  }
}

} // namespace

#endif // YAMUSIC_TRAY_DBUS

TrayController::TrayController(QObject *parent)
    : QObject(parent), m_private(std::make_unique<Private>(this)) {
#ifdef YAMUSIC_TRAY_DBUS
  m_private->linuxTray = std::make_unique<LinuxTray>(this);

  connect(m_private->linuxTray.get(), &LinuxTray::availableChanged, this,
          [this](bool available) {
            m_private->available = available;
            emit availableChanged();
          });
#endif
}

TrayController::~TrayController() = default;

bool TrayController::isAvailable() const {
  return m_private->available;
}

bool TrayController::windowVisible() const {
  return m_private->windowVisible;
}

void TrayController::setWindowVisible(bool visible) {
  if (m_private->windowVisible == visible) return;

  m_private->windowVisible = visible;
  emit windowVisibleChanged();

#ifdef YAMUSIC_TRAY_DBUS
  if (m_private->linuxTray) m_private->linuxTray->updateMenu();
#endif
}

bool TrayController::playing() const {
  return m_private->playing;
}

void TrayController::setPlaying(bool playing) {
  if (m_private->playing == playing) return;

  m_private->playing = playing;
  emit playingChanged();

#ifdef YAMUSIC_TRAY_DBUS
  if (m_private->linuxTray) m_private->linuxTray->updateMenu();
#endif
}

bool TrayController::hasTrack() const {
  return m_private->hasTrack;
}

void TrayController::setHasTrack(bool hasTrack) {
  if (m_private->hasTrack == hasTrack) return;

  m_private->hasTrack = hasTrack;
  emit hasTrackChanged();

#ifdef YAMUSIC_TRAY_DBUS
  if (m_private->linuxTray) m_private->linuxTray->updateMenu();
#endif
}

bool TrayController::canSkip() const {
  return m_private->canSkip;
}

void TrayController::setCanSkip(bool canSkip) {
  if (m_private->canSkip == canSkip) return;

  m_private->canSkip = canSkip;
  emit canSkipChanged();

#ifdef YAMUSIC_TRAY_DBUS
  if (m_private->linuxTray) m_private->linuxTray->updateMenu();
#endif
}

QString TrayController::tooltip() const {
  return m_private->tooltip;
}

void TrayController::setTooltip(const QString &tooltip) {
  if (m_private->tooltip == tooltip) return;

  m_private->tooltip = tooltip;
  emit tooltipChanged();

#ifdef YAMUSIC_TRAY_DBUS
  if (m_private->linuxTray) m_private->linuxTray->updateToolTip();
#endif
}

#ifdef YAMUSIC_TRAY_DBUS
#include "TrayController.moc"
#endif
