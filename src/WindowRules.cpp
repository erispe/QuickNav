// SPDX-License-Identifier: GPL-3.0-or-later
#include "WindowRules.h"

#include <QRegularExpression>

// Open/save pickers. The desktop portal's picker is recognised by class. Anything else must be a
// child window (dialog or transient, so ordinary windows with "Open" in a page title are ignored)
// whose title starts a word with an open/save-style verb: "Save As", "Save file as:", "Saving
// document", "Open File", "Browse for folder", "Choose a model to import"...
bool isFileDialog(const PointerInfo &info)
{
    if (info.windowClass.startsWith(QLatin1String("xdg-desktop-portal")) || info.windowClass.startsWith(QLatin1String("org.freedesktop.impl.portal")))
        return true;
    if (!info.dialog && !info.transient)
        return false;
    static const QRegularExpression re(
        QStringLiteral("(?<!\\p{L})(sav|open|brows|upload|choos|select|attach|import|export|load|insert|pick|"
                       "spara|sparar|öppna|välj|bläddra|ladda|importera|exportera)"),
        QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    return re.match(info.caption).hasMatch();
}

bool isSaveDialog(const PointerInfo &info)
{
    static const QRegularExpression re(QStringLiteral("(?<!\\p{L})(sav|export|spara|exportera)"),
                                       QRegularExpression::CaseInsensitiveOption | QRegularExpression::UseUnicodePropertiesOption);
    return re.match(info.caption).hasMatch();
}
