# QuickNav
Middle-click menu of saved/recent folders for Dolphin (and other file managers) and the Plasma desktop. KDE Plasma 6 / Wayland.

## Build & run
    cmake -B build -G Ninja && cmake --build build                  # build command
    sudo usermod -aG input $USER                                    # Sets the user input group, (needed to see mouse clicks). Run once, then log out/in 
    ./build/quicknav                                                # Tray icon appears; enable autostart in Settings
    pkill -x quicknav; setsid ./build/quicknav >/dev/null 2>&1 &    # Kill and restart process

## Query window classes
	qdbus6 org.kde.KWin /KWin org.kde.KWin.queryWindowInfo          # Run it and click the dialog/window you want to find the class of.

## How it works
- Mouse button presses are read passively from /dev/input (the click still reaches the app).
- A KWin script reports the window under the pointer (file manager / desktop / other).
- The menu is a QMenu on a layer-shell overlay, so it looks like the system context menu.
- Folder switching and "Add Current Folder" drive the file manager's location bar
  (Ctrl+L, paste/copy path) through a uinput virtual keyboard + Klipper clipboard.
- Desktop selections run the configurable open command (default `dolphin --new-window`).

## Contributing
Issues and pull requests are welcome. Window classes and titles of file dialogs that are not detected are
especially useful (see "Query window classes" above).

## License
QuickNav is free software, licensed under the [GNU General Public License v3.0 or later](LICENSE).
Contributions are accepted under the same license.
