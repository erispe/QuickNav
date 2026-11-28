// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QDateTime>
#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QTimer>

// Attributes recently used files/folders to the virtual desktop that was current when they were
// used, so the menu can show a separate history per desktop. The freedesktop recent list has no
// desktop information, so we watch it and credit new entries to the current desktop.
class DesktopHistory : public QObject {
    Q_OBJECT
public:
    explicit DesktopHistory(QObject *parent = nullptr);

    static QString currentDesktop(); // KWin virtual desktop id, or empty if unknown
    void noteFolder(const QString &path, const QString &app = QString()); // folder opened through QuickNav; app is a Recent::appKey()

private:
    void onChanged();
    void backfillApps();

    QFileSystemWatcher m_watch;
    QTimer m_debounce;
    QHash<QString, QDateTime> m_seen;
    QString m_file;
};
