#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSettings>
#include <QTranslator>

#include "src/Core/AppController.h"
#include "src/Core/AuthController.h"
#include "src/Core/NetworkProxyController.h"
#include "src/Core/SingleInstanceGuard.h"
#include "src/Tray/TrayController.h"

#include "src/Crash/CrashHandler.h"
#include "src/Yandex/Account/AccountService.h"
#include "src/Yandex/Auth/YandexAuth.h"
#include "src/Yandex/Catalog/CoverImageProvider.h"

// Версию подставляет CMake из project(); значение по умолчанию нужно,
// если файл собирают в обход CMake.
#ifndef YAMUSIC_VERSION
#define YAMUSIC_VERSION "0.0.0"
#endif

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QCoreApplication::setOrganizationName("YaMusic");
    QCoreApplication::setOrganizationDomain("yandex.ru");
    QCoreApplication::setApplicationName("YaMusic");
    QCoreApplication::setApplicationVersion(QStringLiteral(YAMUSIC_VERSION));

    SingleInstanceGuard singleInstance(QStringLiteral("YaMusic"));
    if (!singleInstance.isPrimary()) return 0;

    // Язык интерфейса выбирается в настройках и применяется при запуске:
    // строки QML и C++ переводятся каталогом из ресурсов.
    QTranslator translator;
    const QString uiLanguage =
        QSettings().value(QStringLiteral("ui/language"), QStringLiteral("ru")).toString();

    if (uiLanguage != QStringLiteral("ru") &&
        translator.load(QStringLiteral(":/i18n/yamusic_%1.qm").arg(uiLanguage))) {
        app.installTranslator(&translator);
    }

    // Прокси применяется до создания сервисов: тогда первые же запросы
    // (вход, обложки, обновления) идут через выбранный прокси.
    NetworkProxyController::applyFromSettings();

    // Перехват падений ставится до первого окна: тогда в отчёт попадут и
    // сообщения журнала от запуска, а сам отчёт доживёт до следующего старта.
    Crash::install(QStringLiteral(YAMUSIC_VERSION));

    YandexAuth auth;

    AccountService accountService(
        &auth
    );

    AuthController authController(
        &auth,
        &accountService
    );

    AppController appController(
        &auth,
        &accountService
    );

    // Трей через StatusNotifierItem нужен на Linux: XEmbed там есть не
    // везде. На остальных платформах объект неактивен, а иконку рисует
    // SystemTrayIcon из Qt Labs Platform.
    TrayController trayController;

    QQmlApplicationEngine engine;

    engine.addImageProvider(
        "yandex",
        new CoverImageProvider()
    );

    engine.rootContext()->setContextProperty(
        "authController",
        &authController
    );

    engine.rootContext()->setContextProperty(
        "appController",
        &appController
    );

    engine.rootContext()->setContextProperty(
        "trayController",
        &trayController
    );

    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreationFailed,
        &app,
        []() {
            QCoreApplication::exit(-1);
        },
        Qt::QueuedConnection
    );

    engine.loadFromModule(
        "YaMusic",
        "Main"
    );

    if (QObject *root = engine.rootObjects().value(0)) {
        QObject::connect(&singleInstance, &SingleInstanceGuard::raiseRequested, root, [root]() {
            QMetaObject::invokeMethod(root, "raiseMainWindow");
        });

        // Клик по уведомлению о смене трека или по иконке Dock (macOS)
        // возвращает окно из трея или из-за других окон.
        QObject::connect(&appController, &AppController::raiseWindowRequested, root, [root]() {
            QMetaObject::invokeMethod(root, "raiseMainWindow");
        });
    }

    return QGuiApplication::exec();
}