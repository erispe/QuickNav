// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>

struct RecentItem {
    QString path;
    QDateTime modified;
    QString app; // id of the application that used it last (see appId), may be empty
};

namespace Recent {
// Every local entry of recently-used.xbel, newest first.
QList<RecentItem> readAll();
// Existing files (dirs=false) or folders (dirs=true) from an already-ordered path list.
// hidden = false drops anything inside a dot-folder or named like a dot-file.
QList<RecentItem> existing(const QStringList &paths, bool dirs, int limit, bool hidden = true);
// True if any component of the path starts with a dot.
bool isHidden(const QString &path);
// Short lower-case id for an application: basename of its executable (flatpak: the app id).
QString appId(const QString &exec, const QString &name);
// Id used as key in Config for per-application lists.
inline QString appKey(const QString &id) { return QStringLiteral("app:") + id; }
}
