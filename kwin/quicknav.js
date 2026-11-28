// SPDX-License-Identifier: GPL-3.0-or-later
// QuickNav KWin helper: reports what is under the mouse pointer when asked.
// Triggered by QuickNav via the global shortcut "QuickNavQuery" (kglobalaccel invokeShortcut).
registerShortcut("QuickNavQuery", "QuickNav: query pointer", "", function () {
    var p = workspace.cursorPos;
    var list = workspace.stackingOrder;
    var hit = null;
    for (var i = list.length - 1; i >= 0; i--) {
        var w = list[i];
        if (w.minimized || w.hidden) continue;
        var onDesk = w.onAllDesktops || w.desktops.indexOf(workspace.currentDesktop) >= 0;
        if (!onDesk) continue;
        var g = w.frameGeometry;
        if (p.x >= g.x && p.x < g.x + g.width && p.y >= g.y && p.y < g.y + g.height) {
            hit = w;
            break;
        }
    }
    var info = { x: Math.round(p.x), y: Math.round(p.y), cls: "", caption: "", desktop: false, dialog: false, transient: false, parentCls: "", other: true };
    if (hit) {
        info.cls = String(hit.resourceClass || "");
        info.caption = String(hit.caption || "");
        info.desktop = !!hit.desktopWindow;
        info.dialog = !!hit.dialog;
        info.transient = !!hit.transient;
        if (hit.transientFor) info.parentCls = String(hit.transientFor.resourceClass || "");
        info.other = !hit.desktopWindow && !hit.normalWindow && !hit.dialog;
    }
    callDBus("org.quicknav.QuickNav", "/QuickNav", "org.quicknav.QuickNav", "Report", JSON.stringify(info));
});
