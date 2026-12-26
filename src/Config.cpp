// SPDX-License-Identifier: GPL-3.0-or-later
#include "Config.h"
#include "Recent.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QFileInfo>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

Config &Config::instance()
{
    static Config c;
    return c;
}

QString Config::filePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::ConfigLocation) + QStringLiteral("/quicknav/config.json");
}

QString Config::statePath()
{
    return QStandardPaths::writableLocation(QStandardPaths::GenericStateLocation) + QStringLiteral("/quicknav/recents.json");
}

QStringList Config::defaultFileManagers()
{
    return {QStringLiteral("dolphin"),     QStringLiteral("org.kde.dolphin"),
            QStringLiteral("nautilus"),    QStringLiteral("org.gnome.nautilus"),
            QStringLiteral("thunar"),      QStringLiteral("nemo"),
            QStringLiteral("pcmanfm"),     QStringLiteral("pcmanfm-qt"),
            QStringLiteral("caja"),        QStringLiteral("io.elementary.files")};
}

static QJsonArray toJson(const QList<Entry> &list)
{
    QJsonArray arr;
    for (const Entry &e : list) {
        QJsonObject o;
        o[QStringLiteral("name")] = e.name;
        if (e.type == Entry::Submenu) {
            o[QStringLiteral("type")] = QStringLiteral("submenu");
            o[QStringLiteral("children")] = toJson(e.children);
            if (!e.path.isEmpty())
                o[QStringLiteral("path")] = e.path;
        } else if (e.type == Entry::Separator) {
            o[QStringLiteral("type")] = QStringLiteral("separator");
        } else {
            o[QStringLiteral("type")] = QStringLiteral("folder");
            o[QStringLiteral("path")] = e.path;
        }
        arr.append(o);
    }
    return arr;
}

static QList<Entry> fromJson(const QJsonArray &arr)
{
    QList<Entry> list;
    for (const QJsonValue &v : arr) {
        const QJsonObject o = v.toObject();
        Entry e;
        e.name = o[QStringLiteral("name")].toString();
        if (o[QStringLiteral("type")].toString() == QLatin1String("submenu")) {
            e.type = Entry::Submenu;
            e.children = fromJson(o[QStringLiteral("children")].toArray());
            e.path = o[QStringLiteral("path")].toString();
        } else if (o[QStringLiteral("type")].toString() == QLatin1String("separator")) {
            e.type = Entry::Separator;
        } else {
            e.type = Entry::Folder;
            e.path = o[QStringLiteral("path")].toString();
        }
        list.append(e);
    }
    return list;
}

void Config::loadRecents(const QJsonObject &o)
{
    auto readMap = [&o](const char *key, QHash<QString, QStringList> &map) {
        map.clear();
        const QJsonObject m = o.value(QLatin1String(key)).toObject();
        for (auto it = m.begin(); it != m.end(); ++it) {
            QStringList l;
            for (const QJsonValue &v : it.value().toArray())
                l << v.toString();
            map.insert(it.key(), l);
        }
    };
    readMap("deskFiles", deskFiles);
    readMap("deskFolders", deskFolders);
    recentFolders.clear();
    for (const QJsonValue &v : o[QStringLiteral("recentFolders")].toArray())
        recentFolders << v.toString();
    recentFiles.clear();
    for (const QJsonValue &v : o[QStringLiteral("recentFiles")].toArray())
        recentFiles << v.toString();
}

void Config::load()
{
    fileManagers = defaultFileManagers();
    QFile f(filePath());
    QJsonObject o;
    if (f.open(QIODevice::ReadOnly))
        o = QJsonDocument::fromJson(f.readAll()).object();
    // Recents live in their own state file. Older versions kept them in config.json: use those
    // if there is no state file yet (the next save() moves them).
    QJsonObject r = o;
    QFile sf(statePath());
    const bool migrate = !sf.exists() && !o.isEmpty();
    if (sf.open(QIODevice::ReadOnly))
        r = QJsonDocument::fromJson(sf.readAll()).object();
    loadRecents(r);
    if (o.isEmpty())
        return;
    button = o.value(QStringLiteral("button")).toInt(button);
    folderCount = o.value(QStringLiteral("folderCount")).toInt(folderCount);
    fileCount = o.value(QStringLiteral("fileCount")).toInt(fileCount);
    showOnDesktop = o.value(QStringLiteral("showOnDesktop")).toBool(showOnDesktop);
    navDelayPercent = qBound(50, o.value(QStringLiteral("navDelayPercent")).toInt(navDelayPercent), 500);
    showInFileDialogs = o.value(QStringLiteral("showInFileDialogs")).toBool(showInFileDialogs);
    mirrorSave = o.value(QStringLiteral("mirrorSave")).toBool(mirrorSave);
    mirrorOpen = o.value(QStringLiteral("mirrorOpen")).toBool(mirrorOpen);
    terminalModifier = o.value(QStringLiteral("terminalModifier")).toString(terminalModifier);
    terminalCommand = o.value(QStringLiteral("terminalCommand")).toString(terminalCommand);
    launchWrapper = o.value(QStringLiteral("launchWrapper")).toString(launchWrapper);
    showFolderNameInAdd = o.value(QStringLiteral("showFolderNameInAdd")).toBool(showFolderNameInAdd);
    desktopOpenCommand = o.value(QStringLiteral("desktopOpenCommand")).toString(desktopOpenCommand);
    if (o.contains(QStringLiteral("fileManagers"))) {
        fileManagers.clear();
        for (const QJsonValue &v : o[QStringLiteral("fileManagers")].toArray())
            fileManagers << v.toString().toLower();
    }
    perDesktopRecents = o.value(QStringLiteral("perDesktopRecents")).toBool(perDesktopRecents);
    perAppRecents = o.value(QStringLiteral("perAppRecents")).toBool(perAppRecents);
    recentHidden = o.value(QStringLiteral("recentHidden")).toBool(recentHidden);
    recentFullPath = o.value(QStringLiteral("recentFullPath")).toBool(recentFullPath);
    entries = fromJson(o[QStringLiteral("entries")].toArray());
    if (migrate)
        save(); // moves the recents out of config.json
}

void Config::save() const
{
    QDir().mkpath(QFileInfo(filePath()).absolutePath());
    QJsonObject o;
    o[QStringLiteral("button")] = button;
    o[QStringLiteral("folderCount")] = folderCount;
    o[QStringLiteral("fileCount")] = fileCount;
    o[QStringLiteral("showOnDesktop")] = showOnDesktop;
    o[QStringLiteral("navDelayPercent")] = navDelayPercent;
    o[QStringLiteral("showInFileDialogs")] = showInFileDialogs;
    o[QStringLiteral("mirrorSave")] = mirrorSave;
    o[QStringLiteral("mirrorOpen")] = mirrorOpen;
    o[QStringLiteral("terminalModifier")] = terminalModifier;
    o[QStringLiteral("terminalCommand")] = terminalCommand;
    o[QStringLiteral("launchWrapper")] = launchWrapper;
    o[QStringLiteral("showFolderNameInAdd")] = showFolderNameInAdd;
    o[QStringLiteral("desktopOpenCommand")] = desktopOpenCommand;
    o[QStringLiteral("fileManagers")] = QJsonArray::fromStringList(fileManagers);
    o[QStringLiteral("perDesktopRecents")] = perDesktopRecents;
    o[QStringLiteral("perAppRecents")] = perAppRecents;
    o[QStringLiteral("recentHidden")] = recentHidden;
    o[QStringLiteral("recentFullPath")] = recentFullPath;
    o[QStringLiteral("entries")] = toJson(entries);
    QSaveFile f(filePath());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(o).toJson());
        f.commit();
    }
    saveRecents();
}

void Config::saveRecents() const
{
    QDir().mkpath(QFileInfo(statePath()).absolutePath());
    QJsonObject o;
    auto writeMap = [&o](const char *key, const QHash<QString, QStringList> &map) {
        QJsonObject m;
        for (auto it = map.begin(); it != map.end(); ++it)
            m[it.key()] = QJsonArray::fromStringList(it.value());
        o[QLatin1String(key)] = m;
    };
    writeMap("deskFiles", deskFiles);
    writeMap("deskFolders", deskFolders);
    o[QStringLiteral("recentFolders")] = QJsonArray::fromStringList(recentFolders);
    o[QStringLiteral("recentFiles")] = QJsonArray::fromStringList(recentFiles);
    QSaveFile f(statePath());
    if (f.open(QIODevice::WriteOnly)) {
        f.write(QJsonDocument(o).toJson());
        f.commit();
    }
}

QStringList &Config::list(bool folders, const QString &desk)
{
    if (desk.isEmpty())
        return folders ? recentFolders : recentFiles;
    return folders ? deskFolders[desk] : deskFiles[desk];
}

void Config::remember(bool folder, const QString &path, const QString &desk, const QString &app)
{
    if (!recentHidden && Recent::isHidden(path))
        return;
    auto push = [&](QStringList &l) {
        l.removeAll(path);
        l.prepend(path);
        while (l.size() > (folder ? folderCount : fileCount))
            l.removeLast();
    };
    push(list(folder, QString()));
    if (!desk.isEmpty())
        push(list(folder, desk));
    if (!app.isEmpty()) {
        push(list(folder, app));
        if (!desk.isEmpty())
            push(list(folder, desk + QLatin1Char('|') + app));
    }
}

void Config::rememberApp(bool folder, const QString &path, const QString &app)
{
    if (app.isEmpty() || (!recentHidden && Recent::isHidden(path)))
        return;
    QStringList &l = list(folder, app);
    l.removeAll(path);
    l.prepend(path);
    while (l.size() > (folder ? folderCount : fileCount))
        l.removeLast();
}

void Config::clearList(bool folders, const QString &desk)
{
    list(folders, desk).clear();
    saveRecents();
}
