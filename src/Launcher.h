// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QString>
#include <QStringList>

namespace Launcher {
// Start `command` (program + arguments) detached, in `workDir` (home if empty), through the configured
// launch wrapper. Falls back to a direct start if the wrapper is empty or its program is not installed.
void start(const QStringList &command, const QString &workDir = QString());
}
