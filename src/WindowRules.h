// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "KWinBridge.h"

// True for the desktop portal's file picker, or a dialog/transient window whose title starts a word
// with an open/save-style verb ("Save As", "Open File", "Browse for folder"...).
bool isFileDialog(const PointerInfo &info);

// A file dialog that saves ("Save As", "Export...") as opposed to one that opens/picks something.
bool isSaveDialog(const PointerInfo &info);
