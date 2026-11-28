# QuickNav
QuickNav is a small quality of life tool that lets you bookmark folders to quickly browse to them by opening the menu in any folder or desktop context. Default key is middle mouse click but can easily be customized along with a lot of other options. QuickNav is inspired by DirectFolders for Windows. Designed for Dolphin (and other file managers) and KDE Plasma 6 / Wayland environment.

<img width="415" height="262" alt="QuickNavUI" src="https://github.com/user-attachments/assets/8a4232f2-e052-470b-8525-d15410c600dd" />

## Build & run
    cmake -B build -G Ninja && cmake --build build                  # build command
    sudo usermod -aG input $USER                                    # Sets the user input group, (needed to see mouse clicks). Run once, then log out/in 
    ./build/quicknav                                                # Tray icon appears; enable autostart in Settings

## Features
You can enable per-application recent files and folder lists, keeping your work separate per application. A shared list will still be used when in used not in an application (filemanager/desktop)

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
