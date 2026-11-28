// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QHash>
#include <QObject>
#include <QTimer>

class QSocketNotifier;

// Passively reads mouse-button presses from /dev/input/event* (needs the `input` group).
// Events are NOT consumed; the click still reaches the application underneath.
class InputWatcher : public QObject {
    Q_OBJECT
public:
    explicit InputWatcher(QObject *parent = nullptr);
    ~InputWatcher() override;
    void setButton(int code) { m_button = code; }
    // Recording: the next mouse button press (other than left/right) is reported via captured()
    // instead of pressed(). While any watcher is capturing, pressed() is suppressed everywhere.
    void startCapture();
    void cancelCapture();
    static QString buttonName(int code);
    int deviceCount() const { return m_devices.size(); }

signals:
    void pressed();
    void captured(int code);

private:
    void rescan();
    void closeDevice(int fd);
    struct Dev { QString path; QSocketNotifier *notifier; };
    QHash<int, Dev> m_devices;
    QTimer m_rescan;
    int m_button = 0x112;
    bool m_capturing = false;
    static inline bool s_capturing = false;
};
