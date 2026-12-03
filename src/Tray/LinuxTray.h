#pragma once

// Статус-иконка для Linux через StatusNotifierItem (org.kde.StatusNotifierItem +
// com.canonical.dbusmenu). Собран под #ifdef: на остальных платформах трей
// рисует SystemTrayIcon из Qt Labs Platform в Main.qml.
#ifdef YAMUSIC_TRAY_DBUS

#include <QDBusAbstractAdaptor>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusMetaType>
#include <QDBusObjectPath>
#include <QDBusServiceWatcher>
#include <QDBusVariant>
#include <QList>
#include <QObject>
#include <QString>
#include <QVariantMap>

class TrayController;

// Иконка в формате SNI: (iiay) — размеры и пиксели ARGB32 в сетевом
// порядке байтов.
struct TrayIconPixmap {
  int width = 0;
  int height = 0;
  QByteArray pixels;
};

QDBusArgument &operator<<(QDBusArgument &arg, const TrayIconPixmap &pixmap);
const QDBusArgument &operator>>(const QDBusArgument &arg, TrayIconPixmap &pixmap);

// Подсказка SNI: (sa(iiay)ss) — имя иконки, иконки, заголовок, текст.
struct TrayToolTip {
  QString icon;
  QList<TrayIconPixmap> pixmaps;
  QString title;
  QString text;
};

QDBusArgument &operator<<(QDBusArgument &arg, const TrayToolTip &tip);
const QDBusArgument &operator>>(const QDBusArgument &arg, TrayToolTip &tip);

// Пункт меню DBusMenu: (ia{sv}av) — идентификатор, свойства, дети.
struct TrayMenuItem {
  int id = 0;
  QVariantMap properties;
  QList<TrayMenuItem> children;
};

QDBusArgument &operator<<(QDBusArgument &arg, const TrayMenuItem &item);
const QDBusArgument &operator>>(const QDBusArgument &arg, TrayMenuItem &item);

// Элемент ответа GetGroupProperties: (ia{sv}).
struct TrayMenuProperties {
  int id = 0;
  QVariantMap properties;
};

QDBusArgument &operator<<(QDBusArgument &arg, const TrayMenuProperties &item);
const QDBusArgument &operator>>(const QDBusArgument &arg, TrayMenuProperties &item);

// Событие EventGroup: (isvu).
struct TrayMenuEvent {
  int id = 0;
  QString eventId;
  QDBusVariant data;
  uint timestamp = 0;
};

QDBusArgument &operator<<(QDBusArgument &arg, const TrayMenuEvent &event);
const QDBusArgument &operator>>(const QDBusArgument &arg, TrayMenuEvent &event);

Q_DECLARE_METATYPE(TrayIconPixmap)
Q_DECLARE_METATYPE(TrayToolTip)
Q_DECLARE_METATYPE(TrayMenuItem)
Q_DECLARE_METATYPE(TrayMenuProperties)
Q_DECLARE_METATYPE(TrayMenuEvent)

class LinuxTray;

// Адаптер org.kde.StatusNotifierItem: публикует состояние иконки и
// принимает клики.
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

// Адаптер com.canonical.dbusmenu: отдаёт дерево меню и принимает события.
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

// Вся логика Linux-трея: регистрация SNI-услуги на D-Bus, сборка иконки,
// дерево меню. Владеет адаптерами. Ходит в публичные свойства и сигналы
// TrayController через m_owner.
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

#endif // YAMUSIC_TRAY_DBUS