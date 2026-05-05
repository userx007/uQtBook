# Qt6 requires CMake 3.16+ for qt_add_executable() and proper AUTOMOC support.
cmake_minimum_required(VERSION 3.16)

project(Qt6SignalsDemo LANGUAGES CXX)

# ── C++ standard ──────────────────────────────────────────────────────────────
# Qt6 itself requires C++17. REQUIRED=ON turns a silent downgrade into an error.
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── Qt code-generation tools (THE most important Qt-specific CMake settings) ──
#
# AUTOMOC – Meta-Object Compiler
#   Qt's signal/slot system is not standard C++. The moc tool reads your header,
#   finds classes that contain the Q_OBJECT macro, and generates a companion
#   moc_<filename>.cpp that contains:
#     • The vtable for QObject-derived classes
#     • The signal body implementations (signals are just method calls internally)
#     • The introspection tables used by connect() to resolve signal/slot names
#
#   With AUTOMOC ON, CMake scans every source file for Q_OBJECT and runs moc
#   automatically as part of the build. You never invoke moc by hand.
#   Without this, Q_OBJECT classes produce linker errors ("undefined reference
#   to vtable for Counter") that are notoriously confusing for Qt beginners.
set(CMAKE_AUTOMOC ON)

# AUTOUIC – User Interface Compiler
#   Converts Qt Designer .ui XML files into C++ header files (ui_<name>.h).
#   Not used in this example (we build the UI in code), but it is good practice
#   to enable it so the project is ready for .ui files without reconfiguring.
set(CMAKE_AUTOUIC ON)

# ── Qt package discovery ───────────────────────────────────────────────────────
# find_package locates the Qt6 installation and imports its CMake targets.
# REQUIRED means CMake errors out immediately if Qt6 is not found, rather than
# silently producing a broken build.
#
# Components map 1-to-1 to Qt modules and their link targets:
#   Qt6::Core    → QObject, QString, QDebug, signals/slots machinery, etc.
#   Qt6::Widgets → QMainWindow, QLabel, QPushButton, layouts, etc.
#
# If Qt6 is not on the system PATH, pass its location at configure time:
#   cmake -B build -DCMAKE_PREFIX_PATH=/path/to/Qt/6.x.x/gcc_64
find_package(Qt6 REQUIRED COMPONENTS Core Widgets)

# ── Executable target ─────────────────────────────────────────────────────────
# qt_add_executable is the Qt6 replacement for plain add_executable().
# It handles platform-specific details (e.g. WIN32 subsystem on Windows,
# MACOSX_BUNDLE on macOS) and integrates better with AUTOMOC/AUTOUIC.
#
# Header files (.h) are listed explicitly so that AUTOMOC can find Q_OBJECT
# classes that are declared in headers but have no corresponding .cpp listed.
qt_add_executable(qt6_signals_demo
    src/main.cpp
    src/counter.h
    src/counter.cpp
    src/mainwindow.h
    src/mainwindow.cpp
)

# ── Link Qt modules ───────────────────────────────────────────────────────────
# PRIVATE means these libraries are an implementation detail of this target and
# won't be re-exported to anything that links against qt6_signals_demo.
# For an executable there is no practical difference vs PUBLIC, but PRIVATE is
# correct by convention and avoids spurious transitive dependencies.
target_link_libraries(qt6_signals_demo PRIVATE Qt6::Core Qt6::Widgets)
