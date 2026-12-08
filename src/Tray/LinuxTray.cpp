#include "LinuxTray.h"

#ifdef YAMUSIC_TRAY_DBUS

#include "TrayController.h"

#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDebug>
#include <QImage>
#include <QPainter>
#include <QStringList>
#include <QSvgRenderer>
#include <QtEndian>

// Пункты меню — фиксированный набор; id совпадает с case в handleEvent.
namespace {
constexpr int kItemToggleWindow = 1;
constexpr int kItemSeparator1 = 2;
constexpr int kItemPlayPause = 3;
constexpr int kItemNext = 4;
constexpr int kItemPrevious = 5;
constexpr int kItemSeparator2 = 6;
constexpr int kItemQuit = 7;

QString translateTray(const char *text) {
  return QCoreApplication::translate("TrayController", text);
}
} // namespace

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

// Регистрация метатипов в конструкторе LinuxTray воспроизводит прежнее
// поведение TrayController.cpp: метатипы регистрировались там один раз.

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
  qDBusRegisterMetaType<QList<TrayIconPixmap>>();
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
    properties.insert(QStringLiteral("revision"), static_cast<uint>(m_revision));
    properties.insert(QStringLiteral("children-display"), QStringLiteral("submenu"));
    (void)kItemSeparator1;
    (void)kItemSeparator2;
    return properties;
  }

  properties.insert(QStringLiteral("visible"), true);

  switch (id) {
  case kItemSeparator1:
  case kItemSeparator2:
    properties.insert(QStringLiteral("type"), QStringLiteral("separator"));
    return properties;
  case kItemToggleWindow:
    properties.insert(QStringLiteral("label"),
                      m_owner && m_owner->windowVisible() ? translateTray("Скрыть окно")
                                                          : translateTray("Показать окно"));
    properties.insert(QStringLiteral("enabled"), true);
    properties.insert(QStringLiteral("type"), QStringLiteral("standard"));
    return properties;
  case kItemPlayPause:
    properties.insert(QStringLiteral("label"),
                      m_owner && m_owner->playing() ? translateTray("Пауза")
                                                    : translateTray("Воспроизвести"));
    properties.insert(QStringLiteral("enabled"), m_owner && m_owner->hasTrack());
    properties.insert(QStringLiteral("type"), QStringLiteral("standard"));
    return properties;
  case kItemNext:
    properties.insert(QStringLiteral("label"), translateTray("Следующий трек"));
    properties.insert(QStringLiteral("enabled"), m_owner && m_owner->canSkip());
    properties.insert(QStringLiteral("type"), QStringLiteral("standard"));
    return properties;
  case kItemPrevious:
    properties.insert(QStringLiteral("label"), translateTray("Предыдущий трек"));
    properties.insert(QStringLiteral("enabled"), m_owner && m_owner->canSkip());
    properties.insert(QStringLiteral("type"), QStringLiteral("standard"));
    return properties;
  case kItemQuit:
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

  const QList<int> ids = {kItemToggleWindow, kItemSeparator1, kItemPlayPause,
                          kItemNext,         kItemPrevious,   kItemSeparator2,
                          kItemQuit};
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
  case kItemToggleWindow:
    activate();
    break;
  case kItemPlayPause:
    requestPlayPause();
    break;
  case kItemNext:
    requestNext();
    break;
  case kItemPrevious:
    requestPrevious();
    break;
  case kItemQuit:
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

#include "LinuxTray.moc"

#endif // YAMUSIC_TRAY_DBUS