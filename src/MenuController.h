// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "KWinBridge.h"
#include <QObject>
#include <optional>

class DesktopHistory;
class Injector;
class QMenu;
class QWidget;
class SettingsDialog;

class MenuController : public QObject {
    Q_OBJECT
public:
    MenuController(Injector *injector, QObject *parent = nullptr);

    void handle(const PointerInfo &info);
    void openSettings();

signals:
    void configChanged();

private:
    enum class Context { FileManager, Desktop };
    void showMenu(const PointerInfo &info, Context ctx);
    void buildEntries(QMenu *menu, const QList<struct Entry> &list, Context ctx, const QList<int> &indexPath = {});
    QString appKeyFor(const PointerInfo &info) const;
    void navigate(const QString &path, Context ctx);
    void folderChosen(const QString &path, Context ctx); // navigate, or open a terminal if the modifier is held
    void openTerminal(const QString &path);
    void addCurrentFolder(Context ctx, const std::optional<QList<int>> &submenu = std::nullopt);
    QString fetchCurrentFolder();

    Injector *m_injector;
    DesktopHistory *m_history;
    QWidget *m_overlay = nullptr;
    QString m_appKey; // per-application list the open menu uses; empty = global
    SettingsDialog *m_settings = nullptr;
};
