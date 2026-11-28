// SPDX-License-Identifier: GPL-3.0-or-later
#include "Navigator.h"
#include "Injector.h"

#include <QDebug>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QTimer>
#include <QUrl>
#include <linux/input-event-codes.h>

namespace Navigator {

// QUICKNAV_DEBUG=1 traces what is read back from the dialog.
static void trace(const QString &msg)
{
    static const bool on = qEnvironmentVariableIsSet("QUICKNAV_DEBUG");
    if (on)
        qInfo().noquote() << "nav:" << msg;
}

static const QString kSentinel = QStringLiteral("\x01quicknav-sentinel");

QString clipboard()
{
    QDBusInterface k(QStringLiteral("org.kde.klipper"), QStringLiteral("/klipper"), QStringLiteral("org.kde.klipper.klipper"));
    QDBusReply<QString> r = k.call(QStringLiteral("getClipboardContents"));
    return r.isValid() ? r.value() : QString();
}

void setClipboard(const QString &s)
{
    QDBusInterface k(QStringLiteral("org.kde.klipper"), QStringLiteral("/klipper"), QStringLiteral("org.kde.klipper.klipper"));
    k.call(QStringLiteral("setClipboardContents"), s);
}

void pause(int ms)
{
    QEventLoop l;
    QTimer::singleShot(ms, &l, &QEventLoop::quit);
    l.exec();
}

Result typeFolder(Injector *inj, const QString &path, const Options &opts)
{
    if (!inj->ok())
        return Result::NoInput;
    auto wait = [&](int ms) { pause(ms * opts.delayPercent / 100); };
    auto valid = [&] { return !opts.valid || opts.valid(); };

    struct RestoreClipboard {
        QString old = clipboard();
        ~RestoreClipboard() { setClipboard(old); }
    } restore;

    // With a trailing slash a save dialog treats the text as a folder to open (typing it by hand works).
    const QString target = path.endsWith(QLatin1Char('/')) ? path : path + QLatin1Char('/');

    // The name field of a save dialog is also its location field, so pasting the folder would throw away
    // a name the user (or the application) already put there. Read it first, restore it afterwards.
    QString name;
    if (opts.keepName) {
        if (!valid())
            return Result::Aborted;
        setClipboard(kSentinel);
        wait(30);
        inj->tap(KEY_L, true);
        wait(70);
        inj->tap(KEY_A, true);
        wait(30);
        inj->tap(KEY_C, true);
        wait(70);
        const QString cur = clipboard().trimmed();
        if (cur != kSentinel && !cur.isEmpty() && !cur.endsWith(QLatin1Char('/')) && !(QDir::isAbsolutePath(cur) && QFileInfo(cur).isDir()))
            name = QFileInfo(cur).fileName();
        trace(QStringLiteral("field before: \"%1\" -> keep name \"%2\"").arg(cur, name));
    }

    if (!valid())
        return Result::Aborted;
    setClipboard(target);
    wait(30);
    if (!opts.keepName) {
        inj->tap(KEY_L, true);
        wait(70);
    }
    // Always replace the whole field: GTK's location entry comes pre-filled with the selected file's path.
    inj->tap(KEY_A, true);
    wait(30);
    inj->tap(KEY_V, true);
    wait(150);

    // Read the field back, and never press Enter unless it is exactly the folder. Some save dialogs
    // (PrusaSlicer) append their file extension, which would save a file instead of opening the folder;
    // others keep text that was already in the field, which would make a bogus path.
    auto readField = [&] {
        setClipboard(kSentinel);
        wait(30);
        inj->tap(KEY_A, true);
        wait(30);
        inj->tap(KEY_C, true);
        wait(70);
        return clipboard();
    };
    QString text = readField();
    trace(QStringLiteral("field after paste: \"%1\" (wanted \"%2\")").arg(text, target));
    bool mangled = false;
    if (text != kSentinel && text != target) {
        if (text.size() > target.size() && text.startsWith(target)) {
            // Strip the appended suffix again.
            inj->tap(KEY_END);
            for (qsizetype n = text.size() - target.size(); n > 0; --n)
                inj->tap(KEY_BACKSPACE);
            wait(120);
        } else {
            // Something else is in there: replace everything once more.
            setClipboard(target);
            wait(30);
            inj->tap(KEY_A, true);
            wait(30);
            inj->tap(KEY_V, true);
            wait(150);
        }
        text = readField();
        trace(QStringLiteral("field after retry: \"%1\"").arg(text));
        mangled = text != kSentinel && text != target;
    }
    inj->tap(KEY_END); // drop the selection
    if (mangled) {
        inj->tap(KEY_A, true);
        inj->tap(KEY_BACKSPACE); // leave the name field empty rather than a bogus path
        wait(100);
        return Result::NameMangled;
    }
    if (!valid())
        return Result::Aborted;
    inj->tap(KEY_ENTER);
    wait(200);

    if (!name.isEmpty() && valid()) {
        setClipboard(name);
        wait(30);
        inj->tap(KEY_L, true);
        wait(70);
        inj->tap(KEY_V, true);
        wait(60);
        inj->tap(KEY_END);
    }
    return Result::Ok;
}

QString readLocationBar(Injector *inj)
{
    if (!inj->ok())
        return {};
    struct RestoreClipboard {
        QString old = clipboard();
        ~RestoreClipboard() { setClipboard(old); }
    } restore;
    setClipboard(kSentinel);
    pause(60);
    inj->tap(KEY_L, true);
    pause(150);
    inj->tap(KEY_C, true);
    pause(100);
    inj->tap(KEY_ESC);
    pause(150);
    QString got = clipboard().trimmed();
    if (got == kSentinel)
        return {};
    if (got.startsWith(QLatin1String("file://")))
        got = QUrl(got).toLocalFile();
    if (got.startsWith(QLatin1Char('~')))
        got = QDir::homePath() + got.mid(1);
    return QFileInfo(got).isDir() ? QDir::cleanPath(got) : QString();
}

} // namespace Navigator
