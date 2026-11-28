// SPDX-License-Identifier: GPL-3.0-or-later
#include "Config.h"
#include "Injector.h"
#include "InputWatcher.h"
#include "KWinBridge.h"
#include "MenuController.h"

#include <QAction>
#include <QApplication>
#include <QMenu>
#include <QSystemTrayIcon>
#include <QTextStream>

int main(int argc, char **argv)
{
    qputenv("QT_QPA_PLATFORM", "wayland");
    QApplication app(argc, argv);
    app.setApplicationName(QStringLiteral("quicknav"));
    app.setDesktopFileName(QStringLiteral("quicknav"));
    app.setQuitOnLastWindowClosed(false);
    qRegisterMetaType<PointerInfo>();

    Config::instance().load();

    KWinBridge bridge;
    if (!bridge.start()) {
        QTextStream(stderr) << "quicknav: already running, or KWin scripting is unavailable\n";
        return 1;
    }

    Injector injector;
    MenuController controller(&injector);
    InputWatcher watcher;
    watcher.setButton(Config::instance().button);

    QObject::connect(&watcher, &InputWatcher::pressed, &bridge, &KWinBridge::query);
    QObject::connect(&bridge, &KWinBridge::pointerInfo, &controller, &MenuController::handle);
    QObject::connect(&controller, &MenuController::configChanged, &app, [&] { watcher.setButton(Config::instance().button); });

    QSystemTrayIcon tray(QIcon::fromTheme(QStringLiteral("folder-favorites")));
    tray.setToolTip(QStringLiteral("QuickNav"));
    QMenu trayMenu;
    trayMenu.addAction(QIcon::fromTheme(QStringLiteral("configure")), QObject::tr("Settings…"), &controller, &MenuController::openSettings);
    trayMenu.addAction(QIcon::fromTheme(QStringLiteral("application-exit")), QObject::tr("Quit"), &app, &QApplication::quit);
    tray.setContextMenu(&trayMenu);
    tray.show();

    if (watcher.deviceCount() == 0)
        tray.showMessage(QStringLiteral("QuickNav"),
                         QObject::tr("No readable mouse found. Add your user to the 'input' group and log in again."),
                         QSystemTrayIcon::Warning);
    if (!injector.ok())
        tray.showMessage(QStringLiteral("QuickNav"), QObject::tr("/dev/uinput is not writable; folder switching will not work."),
                         QSystemTrayIcon::Warning);

    // `quicknav --settings` opens the settings dialog on start.
    if (app.arguments().contains(QStringLiteral("--settings")))
        controller.openSettings();

    return app.exec();
}
