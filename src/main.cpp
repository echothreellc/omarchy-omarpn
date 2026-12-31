#include <QSettings>
#include <QScreen>
#include <QStandardPaths>
#ifdef Q_OS_IOS
#include <QDir>
#endif

#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>
#include <optional>

#include "version.h"
#include "backend.h"
#include "calculatorview.h"
#include "desktopsession.h"
#ifdef Q_OS_LINUX
#include "floating.h"
#endif
#include "theme.h"
#include "translator.h"

#ifdef Q_OS_IOS
void showIosCalculator(QQuickWindow *window);
#endif

int main(int argc, char *argv[]) {
#ifdef Q_OS_MACOS
    if (printVersionIfRequested(argc, argv, "OmaRPN")) return 0;
#else
    if (printVersionIfRequested(argc, argv, "omarpn")) return 0;
#endif
    // The screenshot launcher requests RHI first. Offscreen OpenGL can abort
    // before its software retry, triggering a desktop crash notification.
    if (qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen" &&
        !qEnvironmentVariableIsEmpty("OMARCHY_LOOK_SCREENSHOT"))
        qputenv("QT_QUICK_BACKEND", "software");

    QGuiApplication app(argc, argv);
    app.setOrganizationName("Echo Three, LLC");
    app.setApplicationDisplayName("OmaRPN");
    app.setApplicationName("omarpn");
    app.setApplicationVersion(OMARPN_VERSION);

    app.setDesktopFileName("omarpn");
    QQuickStyle::setStyle("Material");

    // Installed before anything is translated, and every qsTr() binding is
    // re-evaluated when the Omarchy language changes.
    Translator translator;
    app.installTranslator(&translator);

    Theme theme;
#if !defined(Q_OS_MACOS) && !defined(Q_OS_IOS)
    auto refreshIcon = [&] { app.setWindowIcon(theme.windowIcon()); };
    QObject::connect(&theme, &Theme::changed, &app, refreshIcon);
    refreshIcon();
#endif
    Backend backend;
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::changed);
#ifdef Q_OS_IOS
    QSettings settings(QDir(QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation))
                           .filePath("session.ini"), QSettings::IniFormat);
#else
    QSettings settings;
#endif
    std::optional<DesktopSession> session;
    if (!qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT"))
        session.emplace(backend, settings);

    CalculatorView calculator(backend);
    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("calculator", &calculator);
#ifdef Q_OS_IOS
    auto properties = session ? session->initialProperties({}) : QVariantMap{};
    properties.insert("visible", false);
    engine.setInitialProperties(properties);
#elif defined(Q_OS_MACOS)
    auto properties = session ? session->initialProperties(app.primaryScreen()->availableSize()) : QVariantMap{};
    properties.insert("visible", false);
    engine.setInitialProperties(properties);
#else
    if (session)
        engine.setInitialProperties(session->initialProperties(app.primaryScreen()->availableSize()));
#endif
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;
    auto *desktop = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst());
#ifdef Q_OS_IOS
    // UIKit chooses the active display when it connects the scene. Showing
    // the Qt window earlier can attach it to the Duo's closed display.
    const auto show = [&app, desktop] {
        if (app.applicationState() != Qt::ApplicationActive || desktop->isVisible())
            return;
        showIosCalculator(desktop);
    };
    QObject::connect(&app, &QGuiApplication::applicationStateChanged, desktop, show, Qt::QueuedConnection);
    QMetaObject::invokeMethod(desktop, show, Qt::QueuedConnection);
#elif defined(Q_OS_MACOS)
    desktop->setProperty("windowActions", QVariant::fromValue<QObject *>(new MacWindowControls(*desktop)));
    if (session) session->restoreWindowPosition(desktop);
    desktop->show();
    if (session) session->watchWindow(desktop);
#else
#ifdef Q_OS_LINUX
    if (app.platformName().startsWith("wayland") && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")) {
        const auto hyprctl = QStandardPaths::findExecutable("hyprctl");
        if (!hyprctl.isEmpty()) {
            desktop->setProperty("windowActions", QVariant::fromValue<QObject *>(new FloatingWindow(desktop, hyprctl)));
            floatOnFirstFrame(desktop, hyprctl);
            if (session && !session->temporary())
                watchFloatingSize(desktop, hyprctl, [&session](QSize size) { session->rememberSize(size); });
        }
    } else
#endif
    if (session)
        session->watchWindow(desktop);
#endif

    // `omarchy agent look app` runs the app offscreen with these set, to see
    // the window without a display: size it to OMARCHY_LOOK_SIZE when given,
    // press the keys in OMARCHY_LOOK_KEYS through the window's Shortcuts,
    // save it once it has settled, and quit.
    if (const QString shot = qEnvironmentVariable("OMARCHY_LOOK_SCREENSHOT"); !shot.isEmpty()) {
        const QStringList size = qEnvironmentVariable("OMARCHY_LOOK_SIZE").split('x');
        if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()); window && size.size() == 2)
            window->resize(size[0].toInt(), size[1].toInt());
        const QStringList keys = qEnvironmentVariable("OMARCHY_LOOK_KEYS").split(' ', Qt::SkipEmptyParts);
        for (int i = 0; i < keys.size(); ++i) {
            QTimer::singleShot(800 + i * 300, &app, [&engine, key = QKeySequence(keys[i])] {
                for (QObject *shortcut : engine.rootObjects().constFirst()->findChildren<QObject *>()) {
                    if (shortcut->inherits("QQuickShortcut")
                        && shortcut->property("enabled").toBool()
                        && QKeySequence(shortcut->property("sequence").toString()) == key) {
                        QMetaObject::invokeMethod(shortcut, "activated");
                        break;
                    }
                }
            });
        }
        const int delay = qEnvironmentVariableIsSet("OMARCHY_LOOK_DELAY_MS") ? qEnvironmentVariableIntValue("OMARCHY_LOOK_DELAY_MS") : 1500;
        QTimer::singleShot(800 + keys.size() * 300 + delay, &app, [&engine, shot] {
            if (auto *window = qobject_cast<QQuickWindow *>(engine.rootObjects().constFirst()))
                window->grabWindow().save(shot);
            QCoreApplication::quit();
        });
    }

    return app.exec();
}
