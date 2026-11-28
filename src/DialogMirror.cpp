// SPDX-License-Identifier: GPL-3.0-or-later
#include "DialogMirror.h"

#include "Config.h"
#include "Injector.h"
#include "Navigator.h"
#include "WindowRules.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusReply>
#include <QDebug>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QUrl>
#include <QXmlStreamReader>

namespace {

// QUICKNAV_DEBUG=1 prints what the mirror sees and decides.
void trace(const QString &msg)
{
    static const bool on = qEnvironmentVariableIsSet("QUICKNAV_DEBUG");
    if (on)
        qInfo().noquote() << "mirror:" << msg;
}

// "Documents — Dolphin" -> "Documents"
QString folderNameFromCaption(const QString &caption)
{
    const qsizetype i = caption.lastIndexOf(QStringLiteral(" — "));
    return (i > 0 ? caption.left(i) : caption).trimmed();
}

QStringList entryPaths(const QList<Entry> &list)
{
    QStringList out;
    for (const Entry &e : list) {
        if (e.type == Entry::Folder)
            out << e.path;
        else if (e.type == Entry::Submenu)
            out << entryPaths(e.children);
    }
    return out;
}

// KDE Places: folder -> label. Dolphin titles a window with the place's label ("Home"), not the folder name.
QHash<QString, QString> placeLabels()
{
    QHash<QString, QString> out;
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/user-places.xbel"));
    if (!f.open(QIODevice::ReadOnly))
        return out;
    QXmlStreamReader xml(&f);
    QString href;
    while (!xml.atEnd()) {
        xml.readNext();
        if (xml.isStartElement() && xml.name() == QLatin1String("bookmark"))
            href = xml.attributes().value(QLatin1String("href")).toString();
        else if (xml.isStartElement() && xml.name() == QLatin1String("title") && !href.isEmpty()) {
            const QUrl u(href);
            if (u.isLocalFile())
                out.insert(QDir::cleanPath(u.toLocalFile()), xml.readElementText());
            href.clear();
        }
    }
    return out;
}

// Dolphin windows of a process: /dolphin/Dolphin_1, Dolphin_2...
QStringList dolphinWindows(const QString &service)
{
    QDBusMessage m = QDBusMessage::createMethodCall(service, QStringLiteral("/dolphin"), QStringLiteral("org.freedesktop.DBus.Introspectable"), QStringLiteral("Introspect"));
    QDBusReply<QString> r = QDBusConnection::sessionBus().call(m, QDBus::Block, 500);
    QStringList out;
    if (!r.isValid())
        return out;
    static const QRegularExpression re(QStringLiteral("<node name=\"(Dolphin_\\d+)\""));
    for (auto it = re.globalMatch(r.value()); it.hasNext();)
        out << QStringLiteral("/dolphin/") + it.next().captured(1);
    return out;
}

bool dolphinCall(const QString &service, const QString &obj, const QString &method, const QString &arg = QString())
{
    QDBusMessage m = QDBusMessage::createMethodCall(service, obj, QStringLiteral("org.kde.dolphin.MainWindow"), method);
    if (!arg.isNull())
        m << arg;
    QDBusReply<bool> r = QDBusConnection::sessionBus().call(m, QDBus::Block, 500);
    return r.isValid() && r.value();
}

} // namespace

DialogMirror::DialogMirror(KWinBridge *bridge, Injector *injector, QObject *parent)
    : QObject(parent)
    , m_bridge(bridge)
    , m_injector(injector)
{
    // Browsing fires a few title changes in a row; act once things settle.
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(40);
    connect(&m_debounce, &QTimer::timeout, this, &DialogMirror::sync);
    connect(bridge, &KWinBridge::windowEvent, this, &DialogMirror::onEvent);
}

bool DialogMirror::isFileManager(const PointerInfo &w) const
{
    return Config::instance().fileManagers.contains(w.windowClass);
}

void DialogMirror::onEvent(const QString &kind, const PointerInfo &w)
{
    if (kind == QLatin1String("removed")) {
        m_windows.remove(w.id);
        m_dialogs.remove(w.id);
        m_lastFolder.remove(w.id);
        if (m_active == w.id)
            m_active.clear();
        return;
    }
    m_windows.insert(w.id, w);
    trace(QStringLiteral("%1 cls=%2 caption=\"%3\" dialog=%4 fileDialog=%5").arg(kind, w.windowClass, w.caption).arg(w.dialog).arg(isFileDialog(w)));
    if (kind == QLatin1String("added") && isFileDialog(w))
        m_dialogs[w.id].stamp = ++m_counter;

    if (kind == QLatin1String("refused")) {
        if (m_waiting && w.id == m_waitId)
            m_waiting->quit();
        return;
    }
    if (kind == QLatin1String("activated")) {
        m_active = w.id;
        if (m_waiting && w.id == m_waitId)
            m_waiting->quit();
        if (m_working) // our own focus changes
            return;
        if (isFileDialog(w)) {
            DialogState &st = m_dialogs[w.id];
            st.stamp = ++m_counter;
            st.touched = true;
            return;
        }
    }
    if (m_active == w.id && isFileManager(w) && (Config::instance().mirrorSave || Config::instance().mirrorOpen)) {
        if (m_working)
            m_resync = true;
        else
            m_debounce.start();
    }
}

// The dialog to drive: the most recently used one that is not the file manager's own.
const PointerInfo *DialogMirror::pickDialog(const PointerInfo &fm) const
{
    const PointerInfo *best = nullptr;
    qint64 bestStamp = -1;
    for (auto it = m_dialogs.begin(); it != m_dialogs.end(); ++it) {
        const auto w = m_windows.constFind(it.key());
        if (w == m_windows.constEnd() || !isFileDialog(*w))
            continue;
        if (!(isSaveDialog(*w) ? Config::instance().mirrorSave : Config::instance().mirrorOpen))
            continue;
        if (w->pid == fm.pid || w->parentId == fm.id || w->parentClass == fm.windowClass)
            continue;
        if (it->stamp > bestStamp) {
            bestStamp = it->stamp;
            best = &*w;
        }
    }
    return best;
}

void DialogMirror::sync()
{
    if (!(Config::instance().mirrorSave || Config::instance().mirrorOpen) || !m_injector->ok())
        return;
    const auto fmIt = m_windows.constFind(m_active);
    if (fmIt == m_windows.constEnd() || !isFileManager(*fmIt))
        return;
    if (m_working) {
        m_resync = true;
        return;
    }
    m_working = true;
    const PointerInfo fm = *fmIt;
    if (const PointerInfo *dlg = pickDialog(fm)) {
        const QString dialogId = dlg->id;
        const QString folder = resolveFolder(fm);
        trace(QStringLiteral("dialog %1 <- %2 (\"%3\")").arg(dialogId, folder, fm.caption));
        const DialogState &st = m_dialogs[dialogId];
        // Nothing to do if the dialog already got this folder and nobody has used it since.
        if (!folder.isEmpty() && m_active == fm.id && (st.lastPath != folder || st.touched))
            mirror(dialogId, fm.id, folder);
    }
    m_working = false;
    if (std::exchange(m_resync, false))
        m_debounce.start();
}

// Focus window `id` and wait until KWin confirms it (or refuses / times out).
bool DialogMirror::activate(const QString &id)
{
    if (m_active == id)
        return true;
    QEventLoop loop;
    m_waiting = &loop;
    m_waitId = id;
    QTimer::singleShot(600, &loop, &QEventLoop::quit);
    m_bridge->activate(id);
    loop.exec();
    m_waiting.clear();
    return m_active == id;
}

void DialogMirror::mirror(const QString &dialogId, const QString &fmId, const QString &folder)
{
    const int pct = Config::instance().navDelayPercent;
    Navigator::Result result = Navigator::Result::Aborted;
    if (activate(dialogId)) {
        Navigator::pause(60 * pct / 100); // keyboard focus follows the activation a moment later
        Navigator::Options opts;
        opts.delayPercent = pct;
        // A save dialog's name field is also its location field, so keep what is in it. An open dialog's
        // field only holds the selected file, which would not exist in the new folder anyway.
        opts.keepName = isSaveDialog(m_windows.value(dialogId));
        opts.valid = [this, dialogId] { return m_active == dialogId; };
        result = Navigator::typeFolder(m_injector, folder, opts);
    }
    if (result == Navigator::Result::Ok || result == Navigator::Result::NameMangled) {
        DialogState &st = m_dialogs[dialogId];
        st.lastPath = folder;
        st.touched = false;
    }
    if (result == Navigator::Result::NameMangled)
        emit problem(tr("This dialog changes what is typed in its name field, so QuickNav cannot mirror folders into it."));
    activate(fmId); // hand focus back so the user can keep browsing
}

QString DialogMirror::resolveFolder(const PointerInfo &fm)
{
    QString folder = resolveFromDolphin(fm);
    if (folder.isEmpty()) {
        // Another file manager, or a folder we cannot guess: read its location bar. That sends keys
        // to the focused window, so only do it while the file manager still has focus, and only once
        // per title (it flashes the location bar).
        const QString key = fm.id + QLatin1Char('|') + fm.caption;
        if (!m_noProbe.contains(key) && m_active == fm.id) {
            Navigator::pause(80 * Config::instance().navDelayPercent / 100); // keyboard focus lags the activation
            folder = m_active == fm.id ? Navigator::readLocationBar(m_injector) : QString();
            trace(QStringLiteral("probed location bar: \"%1\"").arg(folder));
            if (folder.isEmpty()) {
                if (m_noProbe.size() > 64)
                    m_noProbe.clear();
                m_noProbe.insert(key);
            }
        }
    }
    if (!folder.isEmpty())
        m_lastFolder[fm.id] = folder;
    return folder;
}

// Dolphin only puts the folder's name in its title, but it can say whether it has a given URL open.
// So: guess likely folders (around where it was last, places, recents...), keep the ones whose name
// matches the title, and let Dolphin confirm.
QString DialogMirror::resolveFromDolphin(const PointerInfo &fm)
{
    const QString name = folderNameFromCaption(fm.caption);
    if (name.isEmpty())
        return {};
    if (name.startsWith(QLatin1Char('/'))) // "full path in title bar" is on
        return QFileInfo(name).isDir() ? QDir::cleanPath(name) : QString();

    const QString service = QStringLiteral("org.kde.dolphin-%1").arg(fm.pid);
    QStringList windows = dolphinWindows(service);
    if (windows.isEmpty())
        return {};
    QStringList active;
    for (const QString &w : windows)
        if (dolphinCall(service, w, QStringLiteral("isActiveWindow")))
            active << w;
    if (!active.isEmpty())
        windows = active;

    const QHash<QString, QString> labels = placeLabels();
    auto matches = [&](const QString &p) {
        return QFileInfo(p).fileName() == name || labels.value(p) == name || (p == QLatin1String("/") && (name == QLatin1String("Root") || name == QLatin1String("/")));
    };

    QStringList cands;
    auto addWithAncestors = [&](QString p) {
        p = QDir::cleanPath(p);
        while (!p.isEmpty()) {
            cands << p;
            if (p == QLatin1String("/"))
                break;
            p = QFileInfo(p).path();
        }
    };
    auto addChildren = [&](const QString &dir) {
        const QDir d(dir);
        for (const QString &c : d.entryList(QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden))
            if (c == name)
                cands << d.filePath(c);
    };
    const QString last = m_lastFolder.value(fm.id);
    if (!last.isEmpty()) { // browsing: up, down or sideways from where it was
        addWithAncestors(last);
        addChildren(last);
        addChildren(QFileInfo(last).path());
    }
    for (auto it = labels.begin(); it != labels.end(); ++it)
        addWithAncestors(it.key());
    addWithAncestors(QDir::homePath());
    const Config &cfg = Config::instance();
    for (const QString &p : entryPaths(cfg.entries))
        addWithAncestors(p);
    for (const QString &p : cfg.recentFolders)
        addWithAncestors(p);
    for (auto it = cfg.deskFolders.begin(); it != cfg.deskFolders.end(); ++it)
        for (const QString &p : it.value())
            addWithAncestors(p);

    QSet<QString> seen;
    for (const QString &p : std::as_const(cands)) {
        if (seen.contains(p))
            continue;
        seen.insert(p);
        if (!matches(p) || !QFileInfo(p).isDir())
            continue;
        const QString url = QUrl::fromLocalFile(p).toString();
        for (const QString &w : std::as_const(windows))
            if (dolphinCall(service, w, QStringLiteral("isUrlOpen"), url))
                return p;
    }
    return {};
}
