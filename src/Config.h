// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <QStringList>

// One node of the saved-folders tree: a folder shortcut, a submenu (which may also be a folder
// shortcut) or a separator line.
struct Entry {
    enum Type { Folder, Submenu, Separator };
    Type type = Folder;
    QString name;
    QString path;            // Folder, and optionally Submenu (empty = plain submenu)
    QList<Entry> children;   // Submenu only
};

class Config {
public:
    static Config &instance();

    void load();
    void save() const;          // settings + saved folders -> config.json, recents -> state file
    void saveRecents() const;   // recents only

    QList<Entry> entries;
    int button = 0x112;                 // BTN_MIDDLE
    int folderCount = 10;               // remembered recent folders
    int fileCount = 10;                 // remembered recent files
    bool showOnDesktop = true;
    int navDelayPercent = 100;          // scales the waits used when driving a file manager/dialog
    bool showInFileDialogs = true;      // open/save dialogs of any application
    bool mirrorSave = false;            // save dialogs follow the file manager you click
    bool mirrorOpen = false;            // open dialogs follow the file manager you click
    QString terminalModifier = QStringLiteral("shift"); // held while clicking a folder: shift, ctrl, alt, meta or none
    QString terminalCommand = QStringLiteral("konsole --workdir %f"); // %f = folder
    // Prefix for programs QuickNav starts (terminal, desktop open command), so they get the session's
    // environment rather than QuickNav's own. %d = working directory. Empty = start them directly.
    QString launchWrapper = QStringLiteral("systemd-run --user --collect --quiet --working-directory=%d");
    bool showFolderNameInAdd = false;   // "Add 'Desktop' here" instead of "Add Current Folder here"
    QString desktopOpenCommand = QStringLiteral("dolphin --new-window");
    QStringList fileManagers;           // lower-case window classes
    bool perDesktopRecents = false;     // keep recent folders/files separate per virtual desktop
    bool perAppRecents = false;         // keep recent folders/files separate per application
    bool recentFullPath = false;        // show full paths in the recent lists (else name + tooltip)
    bool recentHidden = true;           // false: never remember or show dot-files / dot-folders
    QHash<QString, QStringList> deskFiles;   // virtual desktop id -> recent files (newest first)
    QHash<QString, QStringList> deskFolders; // virtual desktop id -> recent folders (newest first)
    QStringList recentFolders;          // newest first; only what QuickNav itself has tracked
    QStringList recentFiles;

    // The list the menu uses: the global one, or the one of virtual desktop `desk` if non-empty.
    QStringList &list(bool folders, const QString &desk);
    // Record a use of `path`: always in the global list, and also in `desk`'s list if non-empty.
    // Also credited to application `app` (a Recent::appKey() key) when non-empty.
    void remember(bool folder, const QString &path, const QString &desk, const QString &app = QString());
    // Only the per-application list (used to backfill from the system recent list).
    void rememberApp(bool folder, const QString &path, const QString &app);
    void clearList(bool folders, const QString &desk);
    static QStringList defaultFileManagers();

private:
    static QString filePath();
    static QString statePath();   // ~/.local/state/quicknav/recents.json
    void loadRecents(const QJsonObject &o);
};
