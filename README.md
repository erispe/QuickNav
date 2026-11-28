# QuickNav
QuickNav is a small quality of life tool that lets you bookmark folders to quickly browse to them by opening the menu in any folder or desktop context. Default key is middle mouse click but can easily be customized along with a lot of other options. QuickNav is inspired by DirectFolders for Windows. Designed for Dolphin (and other file managers) and KDE Plasma 6 / Wayland environment.

<img width="415" height="262" alt="QuickNavUI" src="https://github.com/user-attachments/assets/8a4232f2-e052-470b-8525-d15410c600dd" />

## Build & run
    cmake -B build -G Ninja && cmake --build build                  # build command
    sudo usermod -aG input $USER                                    # Sets the user input group, (needed to see mouse clicks). Run once, then log out/in 
    ./build/quicknav                                                # Tray icon appears; enable autostart in Settings

## Features
You can enable per-application recent files and folder lists, keeping your work separate per application. A shared list will still be used when in used not in an application (filemanager/desktop)

### Dialogs follow your file manager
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

**Safety features** (it types into other applications, so it is careful):
- It stops sending keys the moment focus leaves the dialog, e.g. if you click elsewhere mid-switch.
- It never switches virtual desktop for you and never restores a minimized dialog or window.
- If a dialog alters the typed path (some append a file extension, which would *save a file* instead of opening the
  folder), QuickNav strips it, and if that fails it does not press Enter, leaves the field empty and shows a warning.
- A file name already in a Save dialog is remembered and put back, so it is never lost or saved by accident.
- Only the dialog you used most recently is touched, never a dialog belonging to the file manager itself.
- A dialog is only re-synced if the folder changed or you have used the dialog since, so it never fights you.
- Your clipboard is restored after every switch.
- It is off by default.

### Shift+Click: open a terminal
Hold the modifier key (default Shift) while clicking a folder in any QuickNav menu to open a terminal in that folder
instead of navigating to it. The modifier and the terminal command (`%f` is replaced by the folder, default
`konsole --workdir %f`) are configurable in Settings.

Programs QuickNav starts (the terminal and the desktop open command) go through a **launch wrapper**, by default
`systemd-run --user --collect --quiet --working-directory=%d`. That gives them your session's environment (login shell,
PATH, ...) no matter how QuickNav itself was started, and keeps them alive if QuickNav quits. Advanced users can change
or clear it in Settings → Advanced (`%d` = working directory; empty = start programs directly; it is skipped automatically
if its program is not installed).

## How it works
- Mouse button presses are read passively from /dev/input (the click still reaches the app).
- A KWin script reports the window under the pointer (file manager / desktop / other).
- The menu is a QMenu on a layer-shell overlay, so it looks like the system context menu.
- Folder switching and "Add Current Folder" drive the file manager's location bar
  (Ctrl+L, paste/copy path) through a uinput virtual keyboard + Klipper clipboard.
- Desktop selections run the configurable open command (default `dolphin --new-window`).

## Developer notes
Useful commands for anyone wanting to help develop and improve the code:
To kill the process and restart it after building, run

    pkill -x quicknav; setsid ./build/quicknav >/dev/null 2>&1 &
    
To get info about an application such as the window class, run this and click on the window or dialog:

    qdbus6 org.kde.KWin /KWin org.kde.KWin.queryWindowInfo      
This is how I initially detected programs' Save As dialogs, but I went for a broader approach that just looks at window dialog/window titles that contain word combinations like *Save, Open, Save As, Open File...* etc

## Contributing
Issues and pull requests are welcome. Window classes and titles of file dialogs that are not detected are
especially useful (see "Developer notes" above).

## License
QuickNav is free software, licensed under the [GNU General Public License v3.0 or later](LICENSE).
Contributions are accepted under the same license.
