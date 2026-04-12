# 74. qmake Legacy Projects & Interop

- **.pro File Anatomy** — all five assignment operators (`=`, `+=`, `-=`, `*=`, `~=`), a minimal app `.pro`, and a shared library `.pro` with install rules and the matching C++ export macro pattern.
- **SUBDIRS Template** — basic ordered builds, explicit `.depends` graphs for correct ordering, and the named sub-project variable syntax (`<n>.file`, `<n>.depends`).
- **CONFIG Flags** — the full catalogue of built-in flags (build type, C++ standard, library type, warnings, PCH), debug/release branching in C++ code, and how to define and consume custom flags.
- **Variables Reference** — an ASCII table of the ~20 most important qmake variables.
- **Scopes and Conditions** — platform guards, Qt version checks, CONFIG conditionals, `exists()`, and environment variable tests.
- **Custom Build Steps** — `QMAKE_EXTRA_COMPILERS` for code-generation pipelines and `QMAKE_EXTRA_TARGETS` for custom Makefile targets like `make docs`.
- **ExternalProject_Add** — a complete, working `CMakeLists.txt` that locates qmake, runs it in the configure step, drives make in the build step, and exposes the result as an `IMPORTED` target that a CMake-native executable can link against.
- **Practical Interop Patterns** — `.pri` include files for shared config, compile-time detection of the active build system, a migration phase checklist, and lightweight `add_custom_command` usage for small qmake utilities.
- **Summary** — a full-width ASCII box summarising every key point.


---

## Table of Contents

1. [Introduction](#introduction)
2. [Reading and Understanding .pro Files](#reading-and-understanding-pro-files)
3. [The SUBDIRS Template](#the-subdirs-template)
4. [CONFIG Flags](#config-flags)
5. [Variables Reference](#variables-reference)
6. [Scopes and Conditions](#scopes-and-conditions)
7. [Custom Build Steps and Extra Targets](#custom-build-steps-and-extra-targets)
8. [Wrapping qmake Projects in CMake with ExternalProject_Add](#wrapping-qmake-projects-in-cmake-with-externalproject_add)
9. [Practical Interop Patterns](#practical-interop-patterns)
10. [Summary](#summary)

---

## Introduction

**qmake** is Qt's original build system, introduced alongside Qt itself in the late 1990s. It uses
`.pro` (project) and `.pri` (include) files and generates native Makefiles, Visual Studio project
files, or Xcode projects depending on the target platform. Although Qt 6 officially recommends
CMake as the primary build system, a large body of Qt 5 (and older Qt 4) codebases continues to
rely on qmake. Understanding how to read, maintain, and interoperate with these projects is an
essential skill for anyone working in mixed or legacy Qt environments.

```
  qmake Build System Overview
  ════════════════════════════════════════════════════════

  .pro / .pri files
        │
        ▼
  ┌─────────────┐     parses     ┌─────────────────────┐
  │   qmake     │ ─────────────► │  Makefile / .vcxproj│
  │  (parser)   │                │  / .xcodeproj       │
  └─────────────┘                └─────────────────────┘
        │                                │
        │  reads Qt feature cache        │
        ▼                                ▼
  .qmake.cache /              ┌───────────────────────┐
  .qmake.conf                 │  make / nmake / ninja │
                              └───────────────────────┘
```

---

## Reading and Understanding .pro Files

A `.pro` file is a declarative description of a build target. It consists of **variable
assignments**, **function calls**, and **conditional scopes**. The syntax is simple but has many
subtleties worth knowing.

### Basic Assignment Operators

```qmake
# Simple assignment (overwrite)
TARGET = MyApp

# Append
SOURCES += main.cpp widget.cpp

# Remove
SOURCES -= widget.cpp

# Unique append (no duplicates)
SOURCES *= helper.cpp

# Replace (regex substitution)
DEFINES ~= s/DEBUG_LEVEL=.*/DEBUG_LEVEL=2/
```

### Minimal Application .pro File

```qmake
# myapp.pro
QT       += core gui widgets     # Qt modules to link
greaterThan(QT_MAJOR_VERSION, 4): QT += widgets

TARGET   = MyApp                 # Output binary name
TEMPLATE = app                   # Build template: app, lib, subdirs

CONFIG  += c++17                 # C++ standard
CONFIG  -= app_bundle            # Disable macOS .app bundle

SOURCES += \
    main.cpp          \
    mainwindow.cpp

HEADERS += \
    mainwindow.h

FORMS   += \
    mainwindow.ui

RESOURCES += \
    resources.qrc

# Platform-specific linkage
win32:   LIBS += -lws2_32
unix:    LIBS += -lpthread
macx:    FRAMEWORKS += Foundation
```

### Library .pro File

```qmake
# mylib.pro
TEMPLATE = lib
TARGET   = MyLib
VERSION  = 1.2.3

QT      += core

CONFIG  += shared          # shared library (use 'staticlib' for .a/.lib)
CONFIG  += c++17

# Export macro for shared library visibility
DEFINES += MYLIB_LIBRARY

SOURCES += mylib.cpp
HEADERS += mylib.h mylib_global.h

# Install rules
target.path = /usr/local/lib
headers.files = $$HEADERS
headers.path  = /usr/local/include/MyLib
INSTALLS += target headers
```

### Corresponding C++ Header for Shared Library Export

```cpp
// mylib_global.h
#pragma once
#include <QtCore/qglobal.h>

#if defined(MYLIB_LIBRARY)
#  define MYLIB_EXPORT Q_DECL_EXPORT
#else
#  define MYLIB_EXPORT Q_DECL_IMPORT
#endif
```

```cpp
// mylib.h
#pragma once
#include "mylib_global.h"
#include <QString>

class MYLIB_EXPORT MyLib {
public:
    static QString greet(const QString &name);
};
```

```cpp
// mylib.cpp
#include "mylib.h"

QString MyLib::greet(const QString &name) {
    return QStringLiteral("Hello, ") + name + QStringLiteral("!");
}
```

---

## The SUBDIRS Template

`SUBDIRS` is qmake's mechanism for building multiple sub-projects from a single top-level `.pro`
file. It resolves inter-project dependencies and ensures correct build order.

```
  SUBDIRS Project Layout
  ════════════════════════════════════════════════════════

  project/
  ├── project.pro          ← TEMPLATE = subdirs
  ├── lib/
  │   └── lib.pro          ← TEMPLATE = lib
  ├── app/
  │   └── app.pro          ← TEMPLATE = app  (depends on lib)
  └── tests/
      └── tests.pro        ← TEMPLATE = app  (depends on lib)

  Build Order enforced by qmake:
    lib  ──►  app
    lib  ──►  tests
```

### Top-Level SUBDIRS .pro

```qmake
# project.pro
TEMPLATE  = subdirs
CONFIG   += ordered        # Build in listed order (simple projects)

SUBDIRS   = lib \
            app \
            tests

# Declare dependencies (preferred over CONFIG += ordered)
app.depends   = lib
tests.depends = lib

# Point to a specific .pro file (not just a directory)
lib.subdir   = lib
app.subdir   = app
tests.subdir = tests
```

### Sub-project Referencing Sibling Build Output

```qmake
# app/app.pro
TEMPLATE = app
TARGET   = MyApp
QT      += core gui widgets
CONFIG  += c++17

# Reference the sibling library
INCLUDEPATH += ../lib
DEPENDPATH  += ../lib

# Link against the built library artifact
unix:  LIBS += -L../lib -lMyLib
win32: LIBS += ../lib/release/MyLib.lib   # or debug/MyLib.lib
```

### Advanced SUBDIRS with Named Sub-project Variables

```qmake
# project.pro
TEMPLATE = subdirs

SUBDIRS = core_lib \
          plugin_a \
          plugin_b \
          host_app

# Use <name>.file to point to an explicit .pro
core_lib.file    = src/core/core.pro
plugin_a.file    = plugins/a/plugin_a.pro
plugin_b.file    = plugins/b/plugin_b.pro
host_app.file    = app/host.pro

# Dependency graph
plugin_a.depends = core_lib
plugin_b.depends = core_lib
host_app.depends = core_lib plugin_a plugin_b
```

---

## CONFIG Flags

`CONFIG` is a special space-separated list variable that controls qmake's behaviour and maps to
preprocessor, linker, and compiler switches.

```
  CONFIG flag processing flow
  ════════════════════════════════════════════════════════

  .pro file
    CONFIG += debug c++17 warn_on
         │
         ▼
  qmake evaluates built-in flag logic
         │
         ├──► DEFINES / CXXFLAGS adjustments
         ├──► QMAKE_LFLAGS adjustments
         └──► Feature test includes (qtConfig())
```

### Commonly Used CONFIG Flags

```qmake
# Build type
CONFIG += debug           # Debug build (also: release, profile)
CONFIG += release
CONFIG += debug_and_release   # Generate both (Windows default)

# C++ standard
CONFIG += c++11
CONFIG += c++14
CONFIG += c++17
CONFIG += c++20

# Warnings
CONFIG += warn_on         # Enable warnings (default)
CONFIG += warn_off

# Application
CONFIG += console         # Windows: allocate a console window
CONFIG -= app_bundle      # macOS: don't create .app bundle

# Library type
CONFIG += shared          # Dynamic library
CONFIG += staticlib       # Static library
CONFIG += plugin          # Qt plugin (no version symlinks)

# Qt features
CONFIG += thread          # Multi-threading support (usually default)
CONFIG += exceptions      # Enable C++ exceptions
CONFIG += rtti            # Enable RTTI
CONFIG += stl             # Enable STL support

# Precompiled headers
CONFIG += precompile_header
PRECOMPILED_HEADER = stable.h

# Build ordering
CONFIG += ordered         # SUBDIRS: build in listed order
```

### Debug vs Release in Code

```cpp
// main.cpp
#include <QApplication>
#include <QDebug>
#include "mainwindow.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);

#ifdef QT_DEBUG
    qDebug() << "Running in DEBUG mode";
    // Enable verbose logging, assertions, etc.
#else
    qDebug() << "Running in RELEASE mode";
#endif

    MainWindow w;
    w.show();
    return app.exec();
}
```

### Custom CONFIG Flags

```qmake
# Define a custom flag
CONFIG += use_openssl

use_openssl {
    DEFINES     += WITH_OPENSSL
    INCLUDEPATH += /usr/include/openssl
    LIBS        += -lssl -lcrypto
}
```

```cpp
// Consumed in C++
#ifdef WITH_OPENSSL
#  include <openssl/ssl.h>
   void initSSL() { SSL_library_init(); }
#else
   void initSSL() { /* no-op */ }
#endif
```

---

## Variables Reference

```
  Key qmake Variables
  ════════════════════════════════════════════════════════════════════

  Variable          Purpose
  ──────────────────────────────────────────────────────────────────
  TARGET            Output binary / library name
  TEMPLATE          app | lib | subdirs | aux | vcapp | vclib
  QT                Qt modules (core gui widgets network sql ...)
  CONFIG            Build configuration flags
  SOURCES           C/C++ source files
  HEADERS           C/C++ header files
  FORMS             Qt Designer .ui files
  RESOURCES         Qt Resource .qrc files
  TRANSLATIONS      Qt Linguist .ts files
  INCLUDEPATH       Extra include search paths
  DEPENDPATH        Dependency file search (affects rebuilds)
  LIBS              Linker flags and libraries
  DEFINES           Preprocessor definitions
  DESTDIR           Output directory for the built artifact
  OBJECTS_DIR       Directory for .o / .obj files
  MOC_DIR           Directory for moc_*.cpp files
  RCC_DIR           Directory for qrc_*.cpp files
  UI_DIR            Directory for ui_*.h files
  VERSION           Library version (e.g., 1.2.3)
  INSTALLS          Install rules for 'make install'
  PRE_TARGETDEPS    Files the target depends on (before link)
  QMAKE_EXTRA_TARGETS   Custom Makefile targets
  QMAKE_POST_LINK   Shell command to run after linking
```

### Object File Organisation Example

```qmake
# Keep generated files tidy
DESTDIR     = $$PWD/../bin
OBJECTS_DIR = $$PWD/../build/.obj
MOC_DIR     = $$PWD/../build/.moc
RCC_DIR     = $$PWD/../build/.rcc
UI_DIR      = $$PWD/../build/.ui
```

---

## Scopes and Conditions

qmake scopes let you conditionally set variables based on platform, Qt version, CONFIG flags, and
arbitrary expressions.

```qmake
# ─── Platform scopes ───────────────────────────────────────────────
win32 {
    SOURCES += platform/win_helper.cpp
    LIBS    += -ladvapi32 -luser32
}

unix:!macx {
    SOURCES += platform/linux_helper.cpp
    LIBS    += -lX11
}

macx {
    SOURCES      += platform/mac_helper.mm
    QMAKE_LFLAGS += -framework Cocoa
}

# ─── Qt version condition ───────────────────────────────────────────
greaterThan(QT_MAJOR_VERSION, 5) {
    CONFIG += c++17
    QT     += core5compat    # Qt 6: compatibility module
}

# ─── CONFIG flag condition ──────────────────────────────────────────
CONFIG(debug, debug|release) {
    DEFINES += MY_DEBUG_LOGGING
    TARGET   = MyApp_d
} else {
    TARGET   = MyApp
}

# ─── Existence check ────────────────────────────────────────────────
exists($$PWD/optional_module/optional.pro) {
    SUBDIRS += optional_module
}

# ─── Environment variable ───────────────────────────────────────────
!isEmpty($$CUSTOM_SDK_PATH) {
    INCLUDEPATH += $$CUSTOM_SDK_PATH/include
    LIBS        += -L$$CUSTOM_SDK_PATH/lib -lcustomsdk
}
```

---

## Custom Build Steps and Extra Targets

qmake can drive code-generation tools, asset pipelines, and custom linker steps through
`QMAKE_EXTRA_TARGETS` and `QMAKE_EXTRA_COMPILERS`.

### Extra Compiler (Custom Source Generator)

```qmake
# Run a custom code generator for every .idl file
IDL_FILES = interface.idl

idl_compiler.name    = IDL Code Generator
idl_compiler.input   = IDL_FILES
idl_compiler.output  = ${QMAKE_FILE_BASE}_gen.cpp
idl_compiler.commands = my_idl_tool ${QMAKE_FILE_IN} -o ${QMAKE_FILE_OUT}
idl_compiler.variable_out = SOURCES   # inject generated .cpp into build
QMAKE_EXTRA_COMPILERS += idl_compiler
```

### Extra Makefile Target

```qmake
# A 'make docs' target
docs.target   = docs
docs.commands = doxygen Doxyfile
docs.depends  = FORCE
QMAKE_EXTRA_TARGETS += docs

# Post-link: strip debug symbols into a separate file (Linux)
unix:!macx {
    QMAKE_POST_LINK  = objcopy --only-keep-debug $$TARGET $$TARGET.debug &&
    QMAKE_POST_LINK += strip --strip-debug $$TARGET &&
    QMAKE_POST_LINK += objcopy --add-gnu-debuglink=$$TARGET.debug $$TARGET
}
```

### C++ Code Generated by the Custom Step

```cpp
// interface_gen.cpp  (produced by my_idl_tool at build time)
// This file is generated — do not edit manually.
#include "interface_gen.h"

namespace Generated {

void InterfaceProxy::callMethod(const QVariant &arg) {
    // ... generated dispatch code ...
    Q_UNUSED(arg)
}

} // namespace Generated
```

---

## Wrapping qmake Projects in CMake with ExternalProject_Add

When you need to integrate a legacy qmake project into a larger CMake-driven build — for example,
a monorepo that has migrated to CMake but still depends on an old Qt 5 library — the canonical
approach is `ExternalProject_Add`. This tells CMake to configure, build, and optionally install
the foreign project as a separate build step.

```
  CMake + qmake Integration Architecture
  ════════════════════════════════════════════════════════════════

  CMakeLists.txt (top-level)
  │
  ├── ExternalProject_Add(legacy_qmake_lib)
  │       │
  │       │  Step 1: CONFIGURE  →  run qmake → generates Makefile
  │       │  Step 2: BUILD      →  run make  → produces libLegacy.so
  │       │  Step 3: INSTALL    →  make install → copies to prefix
  │       │
  │       └── produces: ${INSTALL_PREFIX}/lib/libLegacy.so
  │                     ${INSTALL_PREFIX}/include/Legacy/
  │
  └── add_executable(NewApp ...)
          │
          └── target_link_libraries(NewApp IMPORTED legacy_qmake_lib)
```

### CMakeLists.txt — Wrapping the qmake Project

```cmake
cmake_minimum_required(VERSION 3.20)
project(MonoRepo CXX)

include(ExternalProject)

# ── Locate Qt5 qmake executable ─────────────────────────────────────
find_package(Qt5 REQUIRED COMPONENTS Core)
get_target_property(QMAKE_EXECUTABLE Qt5::qmake IMPORTED_LOCATION)

# ── Build directories ────────────────────────────────────────────────
set(LEGACY_SOURCE_DIR  ${CMAKE_CURRENT_SOURCE_DIR}/legacy_lib)
set(LEGACY_BINARY_DIR  ${CMAKE_CURRENT_BINARY_DIR}/legacy_lib_build)
set(LEGACY_INSTALL_DIR ${CMAKE_CURRENT_BINARY_DIR}/legacy_lib_install)

# ── Wrap the qmake project ───────────────────────────────────────────
ExternalProject_Add(legacy_qmake_lib
    SOURCE_DIR   ${LEGACY_SOURCE_DIR}
    BINARY_DIR   ${LEGACY_BINARY_DIR}
    INSTALL_DIR  ${LEGACY_INSTALL_DIR}

    # Configure step: run qmake
    CONFIGURE_COMMAND
        ${QMAKE_EXECUTABLE}
            ${LEGACY_SOURCE_DIR}/legacy_lib.pro
            "CONFIG+=release"
            "PREFIX=${LEGACY_INSTALL_DIR}"
            -o ${LEGACY_BINARY_DIR}/Makefile

    # Build step: run make (or nmake on Windows)
    BUILD_COMMAND
        ${CMAKE_MAKE_PROGRAM} -C ${LEGACY_BINARY_DIR} -j4

    # Install step: make install copies headers and lib
    INSTALL_COMMAND
        ${CMAKE_MAKE_PROGRAM} -C ${LEGACY_BINARY_DIR} install

    # Prevent CMake from trying to detect build changes by timestamp
    BUILD_ALWAYS FALSE

    # Stamp directory for CMake's dependency tracking
    STAMP_DIR ${CMAKE_CURRENT_BINARY_DIR}/legacy_stamps
)

# ── Expose the result as an IMPORTED target ──────────────────────────
add_library(Legacy::Lib SHARED IMPORTED)
add_dependencies(Legacy::Lib legacy_qmake_lib)

set_target_properties(Legacy::Lib PROPERTIES
    IMPORTED_LOCATION
        ${LEGACY_INSTALL_DIR}/lib/libLegacy${CMAKE_SHARED_LIBRARY_SUFFIX}
    INTERFACE_INCLUDE_DIRECTORIES
        ${LEGACY_INSTALL_DIR}/include/Legacy
)

# ── New CMake-native executable that links the legacy library ─────────
add_executable(NewApp src/main.cpp src/newfeature.cpp)

target_link_libraries(NewApp PRIVATE Legacy::Lib Qt5::Core)

target_compile_features(NewApp PRIVATE cxx_std_17)
```

### The Legacy Library .pro (for reference)

```qmake
# legacy_lib/legacy_lib.pro
TEMPLATE = lib
TARGET   = Legacy
VERSION  = 2.5.1

QT      += core
CONFIG  += shared c++14

SOURCES += legacy_engine.cpp
HEADERS += legacy_engine.h legacy_global.h

# Install rule driven by PREFIX passed from CMake
isEmpty(PREFIX): PREFIX = /usr/local
target.path  = $$PREFIX/lib
headers.files  = legacy_engine.h legacy_global.h
headers.path   = $$PREFIX/include/Legacy
INSTALLS += target headers
```

### The Legacy Engine C++ Implementation

```cpp
// legacy_global.h
#pragma once
#include <QtCore/qglobal.h>

#if defined(LEGACY_LIBRARY)
#  define LEGACY_EXPORT Q_DECL_EXPORT
#else
#  define LEGACY_EXPORT Q_DECL_IMPORT
#endif
```

```cpp
// legacy_engine.h
#pragma once
#include "legacy_global.h"
#include <QObject>
#include <QString>

class LEGACY_EXPORT LegacyEngine : public QObject {
    Q_OBJECT
public:
    explicit LegacyEngine(QObject *parent = nullptr);
    QString processData(const QString &input);

signals:
    void dataProcessed(const QString &result);
};
```

```cpp
// legacy_engine.cpp
#include "legacy_engine.h"
#include <QRegExp>

LegacyEngine::LegacyEngine(QObject *parent)
    : QObject(parent) {}

QString LegacyEngine::processData(const QString &input) {
    // Legacy Qt4/5 regex API — intentionally old style
    QRegExp rx("(\\w+)");
    QString result = input;
    result.replace(rx, "[\\1]");
    emit dataProcessed(result);
    return result;
}
```

### New CMake App Consuming the Legacy Library

```cpp
// src/main.cpp  (CMake-native, Qt 6 style)
#include <QCoreApplication>
#include <QDebug>
#include "newfeature.h"

int main(int argc, char *argv[]) {
    QCoreApplication app(argc, argv);
    NewFeature feature;
    feature.run();
    return app.exec();
}
```

```cpp
// src/newfeature.h
#pragma once
#include <QObject>

class NewFeature : public QObject {
    Q_OBJECT
public:
    explicit NewFeature(QObject *parent = nullptr);
    void run();
};
```

```cpp
// src/newfeature.cpp
#include "newfeature.h"
#include <legacy_engine.h>   // from the IMPORTED Legacy::Lib target
#include <QDebug>

NewFeature::NewFeature(QObject *parent)
    : QObject(parent) {}

void NewFeature::run() {
    LegacyEngine engine;
    // Connect old-style signal to a lambda (C++11 in Qt5+)
    connect(&engine, &LegacyEngine::dataProcessed,
            this, [](const QString &result) {
                qDebug() << "Legacy processed:" << result;
            });

    const QString out = engine.processData("hello world foo");
    qDebug() << "Direct return:" << out;
}
```

---

## Practical Interop Patterns

### Pattern 1: .pri Include File (Reusable Fragment)

```
  .pri sharing pattern
  ════════════════════════════════════════════════════════

  common/common.pri   ←── shared definitions
        │
        ├── app/app.pro      include(../common/common.pri)
        └── tests/tests.pro  include(../common/common.pri)
```

```qmake
# common/common.pri
INCLUDEPATH += $$PWD/../thirdparty/include
LIBS        += -L$$PWD/../thirdparty/lib -lthirdparty
DEFINES     += APP_VERSION=\\\"2.5.1\\\"

CONFIG += c++17 warn_on

# Compiler-specific tweaks
gcc:  QMAKE_CXXFLAGS += -Wno-deprecated-declarations
msvc: QMAKE_CXXFLAGS += /wd4996
```

```qmake
# app/app.pro
TEMPLATE = app
TARGET   = MyApp
QT      += core gui widgets

include($$PWD/../common/common.pri)   # ← reuse

SOURCES += main.cpp mainwindow.cpp
HEADERS += mainwindow.h
```

### Pattern 2: Detecting qmake vs CMake at Compile Time

```cpp
// build_info.h — generated by either build system
#pragma once

// qmake injects QMAKE_HOST_OS into environment;
// CMake sets CMAKE_BUILD_SYSTEM via configure_file.

#if defined(Q_CC_GNU) || defined(Q_CC_CLANG)
#  include <QtCore/qglobal.h>
#endif

namespace BuildInfo {
#ifdef CMAKE_BUILD
    constexpr const char* BuildSystem = "CMake";
#else
    constexpr const char* BuildSystem = "qmake";
#endif
}
```

```qmake
# In the qmake .pro, define the symbol if absent
!cmake_build: DEFINES += QMAKE_BUILD
```

```cmake
# In CMakeLists.txt
target_compile_definitions(NewApp PRIVATE CMAKE_BUILD)
```

### Pattern 3: Gradual Migration Checklist

```
  qmake → CMake Migration Path
  ════════════════════════════════════════════════════════════════

  Phase 0:  Inventory
  ┌───────────────────────────────────────────────────────────┐
  │  Map .pro variables to CMake equivalents:                 │
  │    QT       →  find_package(Qt6 COMPONENTS ...)           │
  │    SOURCES  →  target_sources(...)                        │
  │    DEFINES  →  target_compile_definitions(...)            │
  │    LIBS     →  target_link_libraries(...)                 │
  │    CONFIG   →  target_compile_features / options(...)     │
  └───────────────────────────────────────────────────────────┘
  Phase 1:  Wrap with ExternalProject_Add   ← YOU ARE HERE
  Phase 2:  Leaf libraries migrated to CMake
  Phase 3:  Top-level SUBDIRS replaced by CMakeLists.txt
  Phase 4:  ExternalProject_Add wrappers removed
```

### Pattern 4: Running qmake Under CMake Without ExternalProject

For very small, header-only or single-file qmake utilities, you can invoke qmake directly via
`add_custom_command`:

```cmake
find_package(Qt5 REQUIRED COMPONENTS Core)
get_target_property(QMAKE_EXE Qt5::qmake IMPORTED_LOCATION)

add_custom_command(
    OUTPUT  ${CMAKE_CURRENT_BINARY_DIR}/tiny/Makefile
    COMMAND ${QMAKE_EXE}
            ${CMAKE_CURRENT_SOURCE_DIR}/tiny/tiny.pro
            -o ${CMAKE_CURRENT_BINARY_DIR}/tiny/Makefile
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/tiny/tiny.pro
    COMMENT "Running qmake for tiny utility"
)

add_custom_command(
    OUTPUT  ${CMAKE_CURRENT_BINARY_DIR}/tiny/tiny
    COMMAND ${CMAKE_MAKE_PROGRAM} -C ${CMAKE_CURRENT_BINARY_DIR}/tiny
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tiny/Makefile
    COMMENT "Building tiny qmake utility"
)

add_custom_target(TinyUtil ALL
    DEPENDS ${CMAKE_CURRENT_BINARY_DIR}/tiny/tiny
)
```

---

## Summary

```
  ╔══════════════════════════════════════════════════════════════════╗
  ║          qmake Legacy Projects & Interop — Key Points            ║
  ╠══════════════════════════════════════════════════════════════════╣
  ║                                                                  ║
  ║  .pro File Anatomy                                               ║
  ║  ─────────────────                                               ║
  ║  • Variable operators: = (set)  += (append)  -= (remove)         ║
  ║    *= (unique append)  ~= (regex replace)                        ║
  ║  • Key vars: TARGET, TEMPLATE, QT, SOURCES, HEADERS,             ║
  ║    LIBS, DEFINES, INCLUDEPATH, RESOURCES, FORMS                  ║
  ║  • Use $$PWD for paths relative to the .pro file itself          ║
  ║                                                                  ║
  ║  SUBDIRS Template                                                ║
  ║  ────────────────                                                ║
  ║  • Orchestrates multi-project builds from one root .pro          ║
  ║  • <name>.depends = other  enforces correct build order          ║
  ║  • <name>.file = path/to/sub.pro  for non-standard layouts       ║
  ║  • Prefer explicit .depends over CONFIG += ordered               ║
  ║                                                                  ║
  ║  CONFIG Flags                                                    ║
  ║  ────────────                                                    ║
  ║  • Control C++ standard, debug/release, library type,            ║
  ║    warnings, precompiled headers, and custom feature flags       ║
  ║  • CONFIG(debug, debug|release) selects build variant            ║
  ║  • Custom flags gate DEFINES / LIBS blocks cleanly               ║
  ║                                                                  ║
  ║  Scopes & Conditions                                             ║
  ║  ────────────────────                                            ║
  ║  • win32 / unix / macx for platform guards                       ║
  ║  • greaterThan() / lessThan() for Qt version checks              ║
  ║  • exists() guards optional sub-projects                         ║
  ║                                                                  ║
  ║  CMake Interop via ExternalProject_Add                           ║
  ║  ──────────────────────────────────────                          ║
  ║  • CONFIGURE_COMMAND calls qmake to generate a Makefile          ║
  ║  • BUILD_COMMAND calls make to compile the qmake project         ║
  ║  • INSTALL_COMMAND copies artifacts to a staging prefix          ║
  ║  • add_library(IMPORTED) exposes the result to CMake targets     ║
  ║  • add_dependencies() ensures build ordering                     ║
  ║                                                                  ║
  ║  Migration Strategy                                              ║
  ║  ──────────────────                                              ║
  ║  • Wrap entire qmake tree with ExternalProject_Add first         ║
  ║  • Migrate leaf sub-projects to CMake incrementally              ║
  ║  • Use .pri include files to share config across .pro files      ║
  ║  • Remove ExternalProject_Add wrappers as migration completes    ║
  ║                                                                  ║
  ╚══════════════════════════════════════════════════════════════════╝
```

qmake remains a fully functional build system for Qt 5 and partially for Qt 6 (with limitations).
Understanding `.pro` file syntax, the `SUBDIRS` dependency mechanism, and `CONFIG` flag semantics
is essential for maintaining legacy Qt codebases. When integrating such projects into a modern
CMake build, `ExternalProject_Add` provides a clean boundary: CMake drives the outer build while
qmake retains control inside the legacy project. As the migration progresses, this boundary
gradually dissolves until the codebase speaks CMake throughout.