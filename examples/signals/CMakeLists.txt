cmake_minimum_required(VERSION 3.16)
project(Qt6SignalsDemo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)   # Auto-runs moc on Q_OBJECT classes
set(CMAKE_AUTOUIC ON)   # Auto-runs uic on .ui files (not used here, but good habit)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets)

qt_add_executable(qt6_signals_demo
    src/main.cpp
    src/counter.h
    src/counter.cpp
    src/mainwindow.h
    src/mainwindow.cpp
)

target_link_libraries(qt6_signals_demo PRIVATE Qt6::Core Qt6::Widgets)
