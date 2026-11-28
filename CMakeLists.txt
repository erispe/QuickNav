cmake_minimum_required(VERSION 3.20)
project(QuickNav VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets DBus)
find_package(LayerShellQt REQUIRED)

add_executable(quicknav
    src/main.cpp
    src/Config.cpp
    src/DesktopHistory.cpp
    src/InputWatcher.cpp
    src/Injector.cpp
    src/KWinBridge.cpp
    src/Recent.cpp
    src/MenuController.cpp
    src/Navigator.cpp
    src/Launcher.cpp
    src/WindowRules.cpp
    src/DialogMirror.cpp
    src/SettingsDialog.cpp
    src/AddFolderDialog.cpp
    resources.qrc
)
target_link_libraries(quicknav PRIVATE Qt6::Widgets Qt6::DBus LayerShellQt::Interface)

install(TARGETS quicknav RUNTIME DESTINATION bin)
install(FILES packaging/quicknav.desktop DESTINATION share/applications)
