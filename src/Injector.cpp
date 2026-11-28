// SPDX-License-Identifier: GPL-3.0-or-later
#include "Injector.h"

#include <cstring>
#include <fcntl.h>
#include <linux/uinput.h>
#include <sys/ioctl.h>
#include <unistd.h>

Injector::Injector(QObject *parent)
    : QObject(parent)
{
    m_fd = ::open("/dev/uinput", O_WRONLY | O_NONBLOCK | O_CLOEXEC);
    if (m_fd < 0)
        return;
    ioctl(m_fd, UI_SET_EVBIT, EV_KEY);
    for (int k : {KEY_LEFTCTRL, KEY_L, KEY_A, KEY_C, KEY_V, KEY_END, KEY_BACKSPACE, KEY_ENTER, KEY_ESC})
        ioctl(m_fd, UI_SET_KEYBIT, k);
    uinput_setup us{};
    us.id.bustype = BUS_VIRTUAL;
    us.id.vendor = 0x1234;
    us.id.product = 0x5678;
    std::strncpy(us.name, "quicknav-virtual-keyboard", UINPUT_MAX_NAME_SIZE - 1);
    ioctl(m_fd, UI_DEV_SETUP, &us);
    if (ioctl(m_fd, UI_DEV_CREATE) < 0) {
        ::close(m_fd);
        m_fd = -1;
    }
}

Injector::~Injector()
{
    if (m_fd >= 0) {
        ioctl(m_fd, UI_DEV_DESTROY);
        ::close(m_fd);
    }
}

void Injector::emitKey(int code, int value)
{
    input_event ev{};
    ev.type = EV_KEY;
    ev.code = code;
    ev.value = value;
    if (::write(m_fd, &ev, sizeof(ev)) < 0) {}
    sync();
}

void Injector::sync()
{
    input_event ev{};
    ev.type = EV_SYN;
    ev.code = SYN_REPORT;
    if (::write(m_fd, &ev, sizeof(ev)) < 0) {}
}

void Injector::tap(int key, bool ctrl)
{
    if (m_fd < 0)
        return;
    if (ctrl)
        emitKey(KEY_LEFTCTRL, 1);
    emitKey(key, 1);
    emitKey(key, 0);
    if (ctrl)
        emitKey(KEY_LEFTCTRL, 0);
}
