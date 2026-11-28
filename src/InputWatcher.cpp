// SPDX-License-Identifier: GPL-3.0-or-later
#include "InputWatcher.h"

#include <QDir>
#include <QSocketNotifier>

#include <fcntl.h>
#include <linux/input.h>
#include <sys/ioctl.h>
#include <unistd.h>

static bool hasKey(int fd, int code)
{
    unsigned char bits[KEY_MAX / 8 + 1] = {};
    if (ioctl(fd, EVIOCGBIT(EV_KEY, sizeof(bits)), bits) < 0)
        return false;
    return bits[code / 8] & (1 << (code % 8));
}

InputWatcher::InputWatcher(QObject *parent)
    : QObject(parent)
{
    rescan();
    m_rescan.setInterval(5000); // picks up hot-plugged mice
    connect(&m_rescan, &QTimer::timeout, this, &InputWatcher::rescan);
    m_rescan.start();
}

InputWatcher::~InputWatcher()
{
    if (m_capturing)
        cancelCapture();
    const auto fds = m_devices.keys();
    for (int fd : fds)
        closeDevice(fd);
}

void InputWatcher::startCapture()
{
    m_capturing = s_capturing = true;
}

void InputWatcher::cancelCapture()
{
    m_capturing = s_capturing = false;
}

QString InputWatcher::buttonName(int code)
{
    switch (code) {
    case BTN_MIDDLE: return QObject::tr("Middle mouse button");
    case BTN_SIDE: return QObject::tr("Side button 1");
    case BTN_EXTRA: return QObject::tr("Side button 2");
    case BTN_FORWARD: return QObject::tr("Forward button");
    case BTN_BACK: return QObject::tr("Back button");
    case BTN_TASK: return QObject::tr("Task button");
    default: return QObject::tr("Button 0x%1").arg(code, 0, 16);
    }
}

void InputWatcher::closeDevice(int fd)
{
    auto it = m_devices.find(fd);
    if (it == m_devices.end())
        return;
    delete it->notifier;
    ::close(fd);
    m_devices.erase(it);
}

void InputWatcher::rescan()
{
    QStringList known;
    for (const Dev &d : std::as_const(m_devices))
        known << d.path;

    const auto files = QDir(QStringLiteral("/dev/input")).entryList({QStringLiteral("event*")}, QDir::System);
    for (const QString &name : files) {
        const QString path = QStringLiteral("/dev/input/") + name;
        if (known.contains(path))
            continue;
        int fd = ::open(path.toLocal8Bit().constData(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0)
            continue;
        char devName[256] = {};
        ioctl(fd, EVIOCGNAME(sizeof(devName)), devName);
        // Only real pointing devices (skip our own uinput keyboard and keyboards in general).
        if (QByteArray(devName).startsWith("quicknav") || !hasKey(fd, BTN_LEFT) || !hasKey(fd, BTN_MIDDLE)) {
            ::close(fd);
            continue;
        }
        auto *n = new QSocketNotifier(fd, QSocketNotifier::Read, this);
        connect(n, &QSocketNotifier::activated, this, [this, fd] {
            input_event ev[32];
            for (;;) {
                ssize_t r = ::read(fd, ev, sizeof(ev));
                if (r < 0) {
                    if (errno != EAGAIN)
                        closeDevice(fd); // device unplugged
                    return;
                }
                if (r == 0)
                    return;
                for (size_t i = 0; i < size_t(r) / sizeof(input_event); ++i) {
                    if (ev[i].type != EV_KEY || ev[i].value != 1)
                        continue;
                    if (m_capturing) {
                        if (ev[i].code >= BTN_MIDDLE && ev[i].code <= BTN_TASK) {
                            cancelCapture();
                            emit captured(ev[i].code);
                        }
                    } else if (!s_capturing && ev[i].code == m_button) {
                        emit pressed();
                    }
                }
            }
        });
        m_devices.insert(fd, {path, n});
    }
}
