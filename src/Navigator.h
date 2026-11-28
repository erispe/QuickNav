// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <functional>

class Injector;

// Drives the *focused* window's location field through the virtual keyboard + Klipper clipboard.
namespace Navigator {

QString clipboard();
void setClipboard(const QString &s);
void pause(int ms); // keeps the event loop running

struct Options {
    int delayPercent = 100;
    // Remember a file name typed in the field (Save dialogs) and put it back after navigating.
    bool keepName = false;
    // Polled between steps; return false (e.g. focus moved elsewhere) to stop sending keys.
    std::function<bool()> valid;
};

enum class Result { Ok, NoInput, Aborted, NameMangled };

// Ctrl+L, paste `path`/, Enter. Refuses to press Enter when the dialog has altered the text (some
// append a file extension, which would save a file instead of opening the folder).
Result typeFolder(Injector *injector, const QString &path, const Options &opts);

// The folder shown in the focused file manager's location bar (Ctrl+L, Ctrl+C, Esc), or empty.
QString readLocationBar(Injector *injector);

} // namespace Navigator
