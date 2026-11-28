// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>
#include <QPoint>

struct PointerInfo {
    QPoint pos;          // global logical coordinates
    QString windowClass; // lower-case resource class of the window under the pointer
    QString caption;
    QString parentClass; // class of the window this one is a child of (e.g. the app behind a portal file dialog)
    bool desktop = false;
    bool dialog = false; // dialog-type window
    bool transient = false; // child of another window (many toolkits make file pickers plain transient windows)
    bool other = false;  // panel, popup, etc.
};

Q_DECLARE_METATYPE(PointerInfo)

// Talks to KWin: loads our helper script and asks it what is under the pointer.
class KWinBridge : public QObject {
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.quicknav.QuickNav")
public:
    explicit KWinBridge(QObject *parent = nullptr);
    ~KWinBridge() override;
    bool start();      // register on the bus + load the KWin script
    void query();      // asynchronous; answer arrives via pointerInfo()

public slots:
    void Report(const QString &json);

signals:
    void pointerInfo(const PointerInfo &info);

private:
    bool loadScript();
};
