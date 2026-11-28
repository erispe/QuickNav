// SPDX-License-Identifier: GPL-3.0-or-later
// QuickNav KWin helper: reports what is under the mouse pointer when asked.
// Triggered by QuickNav via the global shortcut "QuickNavQuery" (kglobalaccel invokeShortcut).
// Screen-covering overlays that are not real windows to the user (e.g. Spectacle's region-recording
// frame): they sit on top of everything but let the pointer through, so the window under the pointer
// is the one below them. A genuinely fullscreen app does not skip the taskbar, so it is not matched.
function isOverlay(w) {
    if (w.desktopWindow) return false;
    var o = w.output ? w.output.geometry : null;
    if (!o) return false;
    var g = w.frameGeometry;
    var covers = g.width >= o.width * 0.95 && g.height >= o.height * 0.95;
    if (!covers) return false;
    var cls = String(w.resourceClass || "").toLowerCase();
    return (w.skipTaskbar && w.skipSwitcher) || cls.indexOf("spectacle") >= 0;
}

registerShortcut("QuickNavQuery", "QuickNav: query pointer", "", function () {
    var p = workspace.cursorPos;
    var list = workspace.stackingOrder;
    var hit = null;
    for (var i = list.length - 1; i >= 0; i--) {
        var w = list[i];
        if (w.minimized || w.hidden || isOverlay(w)) continue;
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

// ---- Window events: lets QuickNav mirror a file manager's folder into open/save dialogs ----
// Every window is described the same way; QuickNav decides which ones are file managers / dialogs.
function describe(w, kind) {
    var o = { event: kind, id: String(w.internalId), pid: w.pid || 0, cls: String(w.resourceClass || ""), caption: String(w.caption || ""),
              dialog: !!w.dialog, transient: !!w.transient, desktop: !!w.desktopWindow, parentCls: "", parentId: "",
              other: !w.desktopWindow && !w.normalWindow && !w.dialog };
    if (w.transientFor) {
        o.parentCls = String(w.transientFor.resourceClass || "");
        o.parentId = String(w.transientFor.internalId);
    }
    return o;
}

function send(w, kind) {
    callDBus("org.quicknav.QuickNav", "/QuickNav", "org.quicknav.QuickNav", "WindowEvent", JSON.stringify(describe(w, kind)));
}

// Only the focused window's title matters (the user is browsing in it), so a busy background
// window (a browser tab loading...) costs nothing.
function watch(w) {
    w.captionChanged.connect(function () {
        if (workspace.activeWindow === w) send(w, "caption");
    });
}

workspace.windowAdded.connect(function (w) { watch(w); send(w, "added"); });
workspace.windowRemoved.connect(function (w) { send(w, "removed"); });
workspace.windowActivated.connect(function (w) { if (w) send(w, "activated"); });
workspace.windowList().forEach(function (w) { watch(w); send(w, "added"); });
if (workspace.activeWindow) send(workspace.activeWindow, "activated");

// QuickNav asks for a window to be focused by queueing a command and poking this shortcut
// (a shortcut cannot carry arguments, so the script pulls the command).
registerShortcut("QuickNavCommand", "QuickNav: run command", "", function () {
    callDBus("org.quicknav.QuickNav", "/QuickNav", "org.quicknav.QuickNav", "TakeCommand", function (json) {
        var cmd;
        try { cmd = JSON.parse(json); } catch (e) { return; }
        if (cmd.op !== "activate") return;
        var list = workspace.windowList();
        for (var i = 0; i < list.length; i++) {
            var w = list[i];
            if (String(w.internalId) !== cmd.id) continue;
            // Never drag the user to another virtual desktop or restore a minimized window.
            var here = w.onAllDesktops || w.desktops.indexOf(workspace.currentDesktop) >= 0;
            if (w.minimized || !here) { send(w, "refused"); return; }
            workspace.activeWindow = w;
            return;
        }
    });
});
