// SPDX-License-Identifier: GPL-3.0-or-later
#include "DesktopHistory.h"

#include "Config.h"
#include "Recent.h"

#include <QDBusInterface>
#include <QFileInfo>
#include <QStandardPaths>
#include <algorithm>

QString DesktopHistory::currentDesktop()
{
    QDBusInterface vdm(QStringLiteral("org.kde.KWin"), QStringLiteral("/VirtualDesktopManager"),
                       QStringLiteral("org.kde.KWin.VirtualDesktopManager"));
    return vdm.property("current").toString();
}

DesktopHistory::DesktopHistory(QObject *parent)
    : QObject(parent)
{
    m_file = QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/recently-used.xbel");
    for (const RecentItem &i : Recent::readAll())
        m_seen.insert(i.path, i.modified); // existing history belongs to no particular desktop
    backfillApps();
    m_watch.addPath(m_file);
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(300);
    connect(&m_watch, &QFileSystemWatcher::fileChanged, &m_debounce, qOverload<>(&QTimer::start));
    connect(&m_debounce, &QTimer::timeout, this, &DesktopHistory::onChanged);
}

// First run with per-application tracking: build each application's list from what the system
// already knows (the recent list records which application used each entry).
void DesktopHistory::backfillApps()
{
    Config &cfg = Config::instance();
    const auto hasApps = [](const QHash<QString, QStringList> &m) {
        for (auto it = m.begin(); it != m.end(); ++it)
            if (it.key().startsWith(QLatin1String("app:")))
                return true;
        return false;
    };
    if (hasApps(cfg.deskFiles) || hasApps(cfg.deskFolders))
        return;
    const QList<RecentItem> all = Recent::readAll(); // newest first: push oldest first
    for (auto it = all.crbegin(); it != all.crend(); ++it) {
        if (it->app.isEmpty())
            continue;
        const QFileInfo fi(it->path);
        const QString key = Recent::appKey(it->app);
        if (fi.isFile())
            cfg.rememberApp(false, it->path, key);
        const QString dir = fi.isDir() ? it->path : fi.absolutePath();
        if (QFileInfo(dir).isDir())
            cfg.rememberApp(true, dir, key);
    }
    cfg.saveRecents();
}

void DesktopHistory::onChanged()
{
    if (!m_watch.files().contains(m_file))
        m_watch.addPath(m_file); // the file is replaced on every write

    QList<RecentItem> touched;
    for (const RecentItem &i : Recent::readAll()) {
        auto it = m_seen.find(i.path);
        if (it == m_seen.end() || *it < i.modified)
            touched.append(i);
        m_seen.insert(i.path, i.modified);
    }
    if (touched.isEmpty())
        return;
    const QString desk = currentDesktop(); // may be empty: then only the global list is updated
    std::sort(touched.begin(), touched.end(), [](const RecentItem &a, const RecentItem &b) { return a.modified < b.modified; });

    Config &cfg = Config::instance();
    for (const RecentItem &i : std::as_const(touched)) {
        const QFileInfo fi(i.path);
        const QString app = i.app.isEmpty() ? QString() : Recent::appKey(i.app);
        if (fi.isFile())
            cfg.remember(false, i.path, desk, app);
        const QString dir = fi.isDir() ? i.path : fi.absolutePath();
        if (QFileInfo(dir).isDir())
            cfg.remember(true, dir, desk, app);
    }
    cfg.saveRecents();
}

void DesktopHistory::noteFolder(const QString &path, const QString &app)
{
    Config &cfg = Config::instance();
    cfg.remember(true, path, currentDesktop(), app);
    cfg.saveRecents();
}
