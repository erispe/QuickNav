// SPDX-License-Identifier: GPL-3.0-or-later
#include "KWinBridge.h"

#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>

static const char kPlugin[] = "quicknav";

KWinBridge::KWinBridge(QObject *parent)
    : QObject(parent)
{
}

KWinBridge::~KWinBridge()
{
    QDBusInterface scripting(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"));
    scripting.call(QStringLiteral("unloadScript"), QString::fromLatin1(kPlugin));
}

bool KWinBridge::start()
{
    auto bus = QDBusConnection::sessionBus();
    if (!bus.registerService(QStringLiteral("org.quicknav.QuickNav")))
        return false; // another instance is running
    bus.registerObject(QStringLiteral("/QuickNav"), this, QDBusConnection::ExportAllSlots);
    return loadScript();
}

bool KWinBridge::loadScript()
{
    // Extract the embedded script to the runtime dir; KWin needs a real file path.
    const QString dir = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation) + QStringLiteral("/quicknav");
    QDir().mkpath(dir);
    const QString path = dir + QStringLiteral("/quicknav.js");
    QFile::remove(path);
    if (!QFile::copy(QStringLiteral(":/quicknav.js"), path))
        return false;
    QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ReadGroup | QFile::ReadOther);

    QDBusInterface scripting(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting"), QStringLiteral("org.kde.kwin.Scripting"));
    scripting.call(QStringLiteral("unloadScript"), QString::fromLatin1(kPlugin)); // stale copy from a crash
    QDBusReply<int> id = scripting.call(QStringLiteral("loadScript"), path, QString::fromLatin1(kPlugin));
    if (!id.isValid() || id.value() < 0)
        return false;
    QDBusInterface script(QStringLiteral("org.kde.KWin"), QStringLiteral("/Scripting/Script%1").arg(id.value()), QStringLiteral("org.kde.kwin.Script"));
    script.call(QStringLiteral("run"));
    // Right after unloading a previous copy, run() can miss the new script, leaving it loaded but idle.
    // start() runs every script that is not running yet.
    scripting.call(QStringLiteral("start"));
    return true;
}

void KWinBridge::query()
{
    QDBusInterface comp(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/component/kwin"), QStringLiteral("org.kde.kglobalaccel.Component"));
    comp.asyncCall(QStringLiteral("invokeShortcut"), QStringLiteral("QuickNavQuery"));
}

static PointerInfo parseInfo(const QJsonObject &o)
{
    PointerInfo info;
    info.pos = QPoint(o[QStringLiteral("x")].toInt(), o[QStringLiteral("y")].toInt());
    info.id = o[QStringLiteral("id")].toString();
    info.pid = o[QStringLiteral("pid")].toInteger();
    info.parentId = o[QStringLiteral("parentId")].toString();
    info.windowClass = o[QStringLiteral("cls")].toString().toLower();
    info.caption = o[QStringLiteral("caption")].toString();
    info.parentClass = o[QStringLiteral("parentCls")].toString().toLower();
    info.desktop = o[QStringLiteral("desktop")].toBool();
    info.dialog = o[QStringLiteral("dialog")].toBool();
    info.transient = o[QStringLiteral("transient")].toBool();
    info.other = o[QStringLiteral("other")].toBool();
    return info;
}

void KWinBridge::Report(const QString &json)
{
    emit pointerInfo(parseInfo(QJsonDocument::fromJson(json.toUtf8()).object()));
}

void KWinBridge::WindowEvent(const QString &json)
{
    const QJsonObject o = QJsonDocument::fromJson(json.toUtf8()).object();
    emit windowEvent(o[QStringLiteral("event")].toString(), parseInfo(o));
}

QString KWinBridge::TakeCommand()
{
    return std::exchange(m_command, QString());
}

void KWinBridge::activate(const QString &windowId)
{
    m_command = QString::fromUtf8(QJsonDocument(QJsonObject{{QStringLiteral("op"), QStringLiteral("activate")}, {QStringLiteral("id"), windowId}}).toJson(QJsonDocument::Compact));
    QDBusInterface comp(QStringLiteral("org.kde.kglobalaccel"), QStringLiteral("/component/kwin"), QStringLiteral("org.kde.kglobalaccel.Component"));
    comp.asyncCall(QStringLiteral("invokeShortcut"), QStringLiteral("QuickNavCommand"));
}
