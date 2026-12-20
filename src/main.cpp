#include <QSettings>
#include <QStandardPaths>

#include <QGuiApplication>
#include <QIcon>
#include <QKeySequence>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QQuickWindow>
#include <QTimer>
#include <QUrl>

#include "backend.h"
#include "calculatorview.h"
#include "floating.h"
#include "theme.h"
#include "translator.h"

int main(int argc, char *argv[]) {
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
    auto refreshIcon = [&] { app.setWindowIcon(theme.windowIcon()); };
    QObject::connect(&theme, &Theme::changed, &app, refreshIcon);
    refreshIcon();
    Backend backend;
    QObject::connect(&translator, &Translator::changed, &backend, &Backend::changed);
    if (!qEnvironmentVariableIsSet("OMARCHY_LOOK_SCREENSHOT")) {
        // Import the previous app's session once, leaving the original intact.
        QSettings settings;
        if (!settings.contains("session")) {
            QSettings legacy("Omarchy", "rpncalc");
            legacy.setFallbacksEnabled(false);
            auto keys = backend.options().keys();
            keys << "session" << "swap";
            for (const auto &key : keys)
                if (legacy.contains(key) && !settings.contains(key))
                    settings.setValue(key, legacy.value(key));
        }
        backend.restore(settings.value("session").toByteArray());
        // Older versions saved false even when the user never changed the default.
        if (!settings.contains("separator") && settings.value("swap").toBool())
            backend.configure("separator", 1);
        for (const auto &name : backend.options().keys())
            if (settings.contains(name)) backend.configure(name, settings.value(name));
        QObject::connect(&app, &QGuiApplication::aboutToQuit, &backend, [&backend] {
            QSettings settings;
            settings.setValue("session", backend.save());
            const auto options = backend.options();
            for (auto it = options.begin(); it != options.end(); ++it)
                settings.setValue(it.key(), it.value());
        });
    }

    CalculatorView calculator(backend);
    QQmlApplicationEngine engine;
    QObject::connect(&translator, &Translator::changed, &engine, &QQmlEngine::retranslate);
    engine.rootContext()->setContextProperty("translator", &translator);
    engine.rootContext()->setContextProperty("theme", &theme);
    engine.rootContext()->setContextProperty("calculator", &calculator);
    engine.load(QUrl("qrc:/Main.qml"));
    if (engine.rootObjects().isEmpty())
        return 1;

    if (app.platformName().startsWith("wayland") && !qEnvironmentVariableIsEmpty("HYPRLAND_INSTANCE_SIGNATURE")) {
        const auto hyprctl = QStandardPaths::findExecutable("hyprctl");
        if (!hyprctl.isEmpty())
            floatOnFirstFrame(qobject_cast<QQuickWindow *>(engine.rootObjects().first()), hyprctl);
    }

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
