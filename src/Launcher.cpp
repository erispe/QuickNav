// SPDX-License-Identifier: GPL-3.0-or-later
#include "Launcher.h"
#include "Config.h"

#include <QDir>
#include <QProcess>
#include <QStandardPaths>

namespace Launcher {

void start(const QStringList &command, const QString &workDirIn)
{
    if (command.isEmpty())
        return;
    const QString workDir = workDirIn.isEmpty() ? QDir::homePath() : workDirIn;
    QStringList wrapper = QProcess::splitCommand(Config::instance().launchWrapper);
    for (QString &w : wrapper)
        w.replace(QLatin1String("%d"), workDir);
    if (!wrapper.isEmpty() && !QStandardPaths::findExecutable(wrapper.first()).isEmpty()) {
        const QString program = wrapper.takeFirst();
        QProcess::startDetached(program, wrapper + command, workDir);
        return;
    }
    QProcess::startDetached(command.first(), command.mid(1), workDir);
}

} // namespace Launcher
