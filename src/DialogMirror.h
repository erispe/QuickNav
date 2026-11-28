// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "KWinBridge.h"
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>

class Injector;
class QEventLoop;

// Experimental: while an open/save dialog exists, clicking on (or browsing in) a file manager window
// switches the dialog to the folder that file manager shows.
//
// Dialogs can only be driven by keyboard, so for each switch the dialog is focused through the KWin
// script, the path is typed into it, and focus returns to the file manager.
class DialogMirror : public QObject {
    Q_OBJECT
public:
    DialogMirror(KWinBridge *bridge, Injector *injector, QObject *parent = nullptr);

signals:
    void problem(const QString &message);

private:
    struct DialogState {
        qint64 stamp = 0;     // most recently used dialog wins
        QString lastPath;     // what we last put into it
        bool touched = true;  // the user has been in the dialog since, so it may be somewhere else
    };

    void onEvent(const QString &kind, const PointerInfo &w);
    bool isFileManager(const PointerInfo &w) const;
    const PointerInfo *pickDialog(const PointerInfo &fm) const;
    void sync();
    QString resolveFolder(const PointerInfo &fm);
    QString resolveFromDolphin(const PointerInfo &fm);
    bool activate(const QString &id);
    void mirror(const QString &dialogId, const QString &fmId, const QString &folder);

    KWinBridge *m_bridge;
    Injector *m_injector;
    QHash<QString, PointerInfo> m_windows;
    QHash<QString, DialogState> m_dialogs;
    QHash<QString, QString> m_lastFolder; // file manager window id -> folder it showed last
    QSet<QString> m_noProbe;              // "id|caption" the location bar could not be read for
    QString m_active;
    qint64 m_counter = 0;
    bool m_working = false;
    bool m_resync = false;
    QString m_waitId;
    QPointer<QEventLoop> m_waiting;
    QTimer m_debounce;
};
