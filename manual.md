
## Submenus that are also folders
A submenu can optionally have a folder (Settings → Add Submenu…, or double-click an existing submenu). Hovering it
opens the submenu as usual; clicking it (or pressing Enter on it) goes to its folder, and the terminal modifier works
there too.

**Add Folder to QuickNav** → *Add as Submenu* creates such a submenu from the current folder.

## Paths
The config file that holds menus and settings is stored in 
`~/.config/quicknav/`

Recent Files/Folders list is stored in
`~/.local/state/quicknav/recents.json`

## Open/Save dialog following your folders

Enable *"'Save' dialogs follow…"* and/or *"'Open' dialogs follow…"* in Settings → General (each kind has its own switch).
While such a dialog is present, clicking a Dolphin window (or browsing to another folder in it) switches the
dialog to that folder. Your workflow: *"I already have the target directory open, so when an application asks me to
save, I just click on it and the save dialog changes."*
- QuickNav briefly focuses the dialog, types the path, and hands focus back (about a second per switch, so the dialog
  flashes for a moment). A file name already in a Save dialog is kept.
- Dolphin only puts the folder *name* in its title. QuickNav finds the full path by asking Dolphin over D-Bus which of
  the likely folders it has open (next to the last one, Places, your saved and recent folders), and falls back to
  reading the location bar (Ctrl+L) only when that fails. Turning on Dolphin's *"Show full path in title bar"* makes it instant.
- Run with `QUICKNAV_DEBUG=1` to trace what it sees and decides.

 **Safety features**:
- It stops sending keys the moment focus leaves the dialog, e.g. if you click elsewhere mid-switch.
- It never switches virtual desktop for you and never restores a minimized dialog or window.
- If a dialog alters the typed path (some append a file extension, which would *save a file* instead of opening the
  folder), QuickNav strips it, and if that fails it does not press Enter, leaves the field empty and shows a warning.
- A file name already in a Save dialog is remembered and put back, so it is never lost or saved by accident.
- Only the dialog you used most recently is touched, never a dialog belonging to the file manager itself.
- A dialog is only re-synced if the folder changed or you have used the dialog since, so it never fights you.
- Your clipboard is restored after every switch.
- It is off by default.

## Developer notes
Useful commands for anyone wanting to help develop and improve the code:
To kill the process and restart it after building, run

    pkill -x quicknav; setsid ./build/quicknav >/dev/null 2>&1 &
    
To get info about an application such as the window class, run this and click on the window or dialog:

    qdbus6 org.kde.KWin /KWin org.kde.KWin.queryWindowInfo      
This is how I initially detected programs' Save As dialogs, but I went for a broader approach that just looks at window dialog/window titles that contain word combinations like *Save, Open, Save As, Open File...* etc
### Dialogs follow your file manager
### Opening terminals
Hold the modifier key (default Shift) while clicking a folder in any QuickNav menu to open a terminal in that folder
instead of navigating to it. The modifier and the terminal command (`%f` is replaced by the folder, default
`konsole --workdir %f`) are configurable in Settings.

Programs QuickNav starts (the terminal and the desktop open command) go through a **launch wrapper**, by default
`systemd-run --user --collect --quiet --working-directory=%d`. That gives them your session's environment (login shell,
PATH, ...) no matter how QuickNav itself was started, and keeps them alive if QuickNav quits. Advanced users can change
or clear it in Settings → Advanced (`%d` = working directory; empty = start programs directly; it is skipped automatically
if its program is not installed).