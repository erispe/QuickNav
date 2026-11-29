# QuickNav
QuickNav is a small quality of life tool that lets you bookmark folders to quickly browse to them by opening the menu in any folder or desktop context. Default key is middle mouse click but can easily be customized along with a lot of other options. QuickNav is inspired by DirectFolders for Windows. Designed for Dolphin (and other file managers) and KDE Plasma 6 / Wayland environment.

<img width="415" height="262" alt="QuickNavUI" src="https://github.com/user-attachments/assets/8a4232f2-e052-470b-8525-d15410c600dd" />

### Recent Folders and Files
You can enable per-application recent files and folder lists, keeping your work separate per application. A shared list will still be used when in used not in an application (filemanager/desktop)
By default it makes seperate recent files and folders lists for each virtual desktop, and QuickNav will never open minimized folders or switch desktop on your behalf.

### Dialogs follow your file manager
When most applications *Save* and *Open* dialogs are open, you can simply alt-tab to  (or click) an already open folder on your desktop and the Save/Open dialog will follow! 
Often when working with files you likely have that folder open somewhere already, and pressing Save or Open in a program rarely goes to the correct location immediately.

### Shift+Click: open a terminal
The modifier key can be changed in the Settings window.

### Recent Folders and Files
You can enable per-application recent files and folder lists, keeping your work separate per application. A shared list will still be used when in used not in an application (filemanager/desktop)
By default it makes seperate recent files and folders lists for each virtual desktop, and QuickNav will never open minimized folders or switch desktop on your behalf.
### Dialogs follow your file manager
When most applications *Save* and *Open* dialogs are open, you can simply alt-tab to  (or click) an already open folder on your desktop and the Save/Open dialog will follow! 
Often when working with files you likely have that folder open somewhere already, and pressing Save or Open in a program rarely goes to the correct location immediately.
### Shift+Click: open a terminal
The modifier key can be changed in the Settings window.

## Build & run
    cmake -B build -G Ninja && cmake --build build                  # build command
    sudo usermod -aG input $USER                                    # Sets the user input group, (needed to see mouse clicks). Run once, then log out/in 
    ./build/quicknav                                                # Tray icon appears; enable autostart in Settings

## How it works
- Mouse button presses are read passively from /dev/input
- A KWin script reports the window under the pointer (file manager / desktop / other).
- The menu is a QMenu on a layer-shell overlay, so it looks like the system context menu.
- Folder switching and "Add Current Folder" drive the file manager's location bar
  (Ctrl+L, paste/copy path) through a uinput virtual keyboard + Klipper clipboard (Your clipboard is restored after the paste)
- Desktop selections run the configurable open command (default `dolphin --new-window`).

**More in-depth info in manual.md**
## Contributing
Issues and pull requests are welcome. Window classes and titles of file dialogs that are not detected are
especially useful (see "Developer notes" above).

## License
QuickNav is free software, licensed under the [GNU General Public License v3.0 or later](LICENSE).
Contributions are accepted under the same license.
