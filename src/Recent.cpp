// SPDX-License-Identifier: GPL-3.0-or-later
#include "Recent.h"

#include <QDir>
#include <QFileInfo>
#include <QFile>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QUrl>
#include <QXmlStreamReader>
#include <algorithm>

QList<RecentItem> Recent::readAll()
{
    QList<RecentItem> out;
    QFile f(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/recently-used.xbel"));
    if (!f.open(QIODevice::ReadOnly))
        return out;
    QXmlStreamReader xml(&f);
    bool inBookmark = false;
    QDateTime appTime;
    while (!xml.atEnd()) {
        const auto tok = xml.readNext();
        if (tok == QXmlStreamReader::StartElement && xml.name() == QLatin1String("bookmark")) {
            const QUrl url(xml.attributes().value(QStringLiteral("href")).toString());
            inBookmark = url.isLocalFile();
            if (!inBookmark)
                continue;
            QDateTime t = QDateTime::fromString(xml.attributes().value(QStringLiteral("modified")).toString(), Qt::ISODate);
            const QString v = xml.attributes().value(QStringLiteral("visited")).toString();
            if (!v.isEmpty())
                t = std::max(t, QDateTime::fromString(v, Qt::ISODate));
            out.append(RecentItem{url.toLocalFile(), t, QString()});
            appTime = QDateTime();
        } else if (tok == QXmlStreamReader::StartElement && inBookmark && xml.name() == QLatin1String("application")) {
            // <bookmark:application name= exec= modified= count=/>: keep the most recently used one.
            const QDateTime at = QDateTime::fromString(xml.attributes().value(QStringLiteral("modified")).toString(), Qt::ISODate);
            if (out.last().app.isEmpty() || at > appTime) {
                appTime = at;
                out.last().app = appId(xml.attributes().value(QStringLiteral("exec")).toString(),
                                       xml.attributes().value(QStringLiteral("name")).toString());
            }
        } else if (tok == QXmlStreamReader::EndElement && xml.name() == QLatin1String("bookmark")) {
            inBookmark = false;
        }
    }
    std::sort(out.begin(), out.end(), [](const RecentItem &a, const RecentItem &b) { return a.modified > b.modified; });
    return out;
}

bool Recent::isHidden(const QString &path)
{
    const QStringList parts = path.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString &c : parts)
        if (c.startsWith(QLatin1Char('.')) && c != QLatin1String(".") && c != QLatin1String(".."))
            return true;
    return false;
}

QString Recent::appId(const QString &exec, const QString &name)
{
    // exec is often wrapped in single quotes ('firefox %u') and may start with "env VAR=value".
    QString cmd = exec.trimmed();
    if (cmd.size() > 1 && cmd.startsWith(QLatin1Char('\'')) && cmd.endsWith(QLatin1Char('\'')))
        cmd = cmd.mid(1, cmd.size() - 2);
    QStringList tok = QProcess::splitCommand(cmd);
    while (!tok.isEmpty() && (tok.first() == QLatin1String("env") || tok.first().contains(QLatin1Char('='))))
        tok.removeFirst();
    QString id;
    if (!tok.isEmpty()) {
        id = QFileInfo(tok.first()).fileName();
        if (id == QLatin1String("flatpak")) {
            const int r = tok.indexOf(QStringLiteral("run"));
            id.clear();
            for (int i = r + 1; r >= 0 && i < tok.size(); ++i)
                if (!tok[i].startsWith(QLatin1Char('-')) && !tok[i].startsWith(QLatin1Char('@'))) {
                    id = tok[i];
                    break;
                }
        }
    }
    if (id.isEmpty())
        id = name;
    return id.toLower();
}

QList<RecentItem> Recent::existing(const QStringList &paths, bool dirs, int limit, bool hidden)
{
    QList<RecentItem> out;
    for (const QString &p : paths) {
        if (!hidden && isHidden(p))
            continue;
        const QFileInfo fi(p);
        if (dirs ? fi.isDir() : fi.isFile())
            out.append(RecentItem{p, QDateTime(), QString()});
        if (out.size() >= limit)
            break;
    }
    return out;
}
