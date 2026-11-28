// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QObject>

// Virtual keyboard (uinput) used to drive the file manager's location bar.
class Injector : public QObject {
    Q_OBJECT
public:
    explicit Injector(QObject *parent = nullptr);
    ~Injector() override;
    bool ok() const { return m_fd >= 0; }

    // Press `key` while holding Ctrl (if ctrl is true), then release.
    void tap(int key, bool ctrl = false);

private:
    void emitKey(int code, int value);
    void sync();
    int m_fd = -1;
};
