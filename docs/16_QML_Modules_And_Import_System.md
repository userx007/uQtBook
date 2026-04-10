# 16. QML Modules & Import System

**Core concepts documented:**
- **`qmldir` file** — full syntax reference with every directive explained (types, singletons, internal types, plugins, dependencies, typeinfo)
- **URI Namespacing** — how dot-separated URIs map to filesystem directories, import path resolution order, and adding paths from C++
- **Versioned Modules** — ASCII diagram showing exactly how `major.minor` resolution works (which type version wins for a given import request)
- **`qt_add_qml_module`** — complete CMake examples for both app-embedded and standalone library modules, with a full parameter reference table

**C++ integration:**
- `QML_ELEMENT`, `QML_NAMED_ELEMENT`, `QML_SINGLETON`, `QML_FOREIGN`, `QML_ADDED_IN_VERSION` — all macros covered with working class examples
- `QQmlExtensionPlugin` — for truly dynamic/shared-library modules
- `qmlRegisterType` legacy path vs. Qt 6 macro path

**Practical content:**
- Full recommended project directory layout with matching CMake structure
- `QML_IMPORT_TRACE=1` debugging technique
- **6 common pitfalls** — URI/directory mismatch, missing `QML_FILES`, version errors, singleton not declared, missing `SOURCES`, circular imports
- Qt 5 → Qt 6 migration cheat-sheet at the end


> **Qt 6 Focus** — This chapter covers how QML modules are declared, versioned, namespaced, and
> integrated into CMake-based projects using the modern `qt_add_qml_module()` workflow that
> supersedes the legacy `qrc`/`RESOURCES` approach.

---

## Table of Contents

1. [Overview](#overview)
2. [The Module Architecture](#the-module-architecture)
3. [The `qmldir` File](#the-qmldir-file)
4. [URI Namespacing](#uri-namespacing)
5. [Versioned Modules](#versioned-modules)
6. [Qt 6 CMake Integration — `qt_add_qml_module`](#qt-6-cmake-integration)
7. [Exposing C++ Types to QML](#exposing-c-types-to-qml)
8. [Singleton QML Types](#singleton-qml-types)
9. [Module Plugins (`QQmlExtensionPlugin`)](#module-plugins)
10. [Import Resolution & Search Paths](#import-resolution--search-paths)
11. [Inline Components](#inline-components)
12. [Practical Project Layout](#practical-project-layout)
13. [Common Pitfalls](#common-pitfalls)
14. [Summary](#summary)

---

## Overview

A **QML module** is a versioned, namespaced collection of QML types (`.qml` files),
JavaScript resources (`.js` files), and optionally C++ types registered via a plugin or
directly via `qt_add_qml_module`. The **import system** is the mechanism by which the QML
engine resolves `import` statements at runtime (or at compile time with `qmlcachegen`).

```
┌─────────────────────────────────────────────────────┐
│                  QML Engine                         │
│                                                     │
│  import  ──►  URI Resolver  ──►  Module Directory   │
│                                        │            │
│                                   qmldir file       │
│                                        │            │
│                              ┌─────────┴──────────┐ │
│                              │  .qml  │  .js │ C++│ │
│                              └────────────────────┘ │
└─────────────────────────────────────────────────────┘
```

### The Two Import Styles

```qml
// 1. URI-based (standard, versioned)
import com.example.controls 1.2

// 2. Directory-based (relative path, unversioned)
import "./MyComponents"
```

URI-based imports are the production standard. Directory imports are useful during rapid
prototyping but are not suitable for deployed modules.

---

## The Module Architecture

```
ASCII: QML Module Structure
═══════════════════════════════════════════════════════

  Project Root
  │
  ├── CMakeLists.txt                  ← qt_add_qml_module()
  │
  ├── src/
  │   ├── main.cpp
  │   ├── MyPlugin.h / .cpp           ← C++ types
  │   └── MyEngine.h / .cpp
  │
  └── qml/
      └── com/example/controls/       ← URI maps to this dir
          │
          ├── qmldir                  ← Module manifest
          ├── Button.qml
          ├── Slider.qml
          ├── Theme.qml               ← singleton
          └── private/
              └── ButtonBackground.qml

  Import statement:
  ┌─────────────────────────────────────────────────┐
  │  import com.example.controls 1.2                │
  │         ───────────────────  ─────              │
  │              URI             Version            │
  └─────────────────────────────────────────────────┘
```

---

## The `qmldir` File

The `qmldir` file is the **manifest** of a QML module. The QML engine reads it first when
resolving a module. Without it, no URI-based import works.

### Full `qmldir` Syntax Reference

```
# qmldir — com.example.controls

module com.example.controls

# ── QML Types ──────────────────────────────────────────
# TypeName  MajorVersion.MinorVersion  FileName.qml
Button      1.0                        Button.qml
Slider      1.1                        Slider.qml
Checkbox    1.2                        Checkbox.qml

# ── Singleton Types ─────────────────────────────────────
singleton Theme  1.0  Theme.qml

# ── Internal (not exported) ─────────────────────────────
internal ButtonBackground ButtonBackground.qml

# ── JavaScript Resources ────────────────────────────────
# Identifier   Version  File
.import "utils.js" as Utils   # (used inside QML files, not here)

# ── C++ Plugin ──────────────────────────────────────────
# (Qt 6 preferred: register directly, avoid plugins for simple cases)
plugin ExampleControlsPlugin

# ── Depends ─────────────────────────────────────────────
depends QtQuick 2.15

# ── Type Description File (for tooling/Qt Creator) ──────
typeinfo controls.qmltypes
```

### Minimal `qmldir` (Qt 6 generated by CMake)

In Qt 6, `qt_add_qml_module` auto-generates the `qmldir`. A hand-written minimal version
looks like:

```
module com.example.controls
Button  1.0  Button.qml
Slider  1.0  Slider.qml
```

---

## URI Namespacing

A **URI** (Uniform Resource Identifier) is a dot-separated string that uniquely identifies a
module. It is **not** a URL — the engine maps it to a file-system directory through its
import path list.

```
ASCII: URI → Directory Mapping
═══════════════════════════════════════════════════════

  Import path list (QQmlEngine::importPathList):
  ┌──────────────────────────────────────────────────┐
  │  /usr/lib/qt6/qml                                │  ← system
  │  /home/user/myapp/qml                            │  ← app
  │  :/qt/qml                                        │  ← QRC (Qt 6)
  └──────────────────────────────────────────────────┘
            │
            ▼  URI: "com.example.controls"
            │      replace '.' with '/'
            ▼
  search each import path for:
  ┌───────────────────────────────────────────────────┐
  │  <path>/com/example/controls/qmldir               │
  └───────────────────────────────────────────────────┘

  First match wins.
```

### Naming Conventions

| Style              | Example                    | Use Case                      |
|--------------------|----------------------------|-------------------------------|
| Reverse domain     | `com.example.myapp`        | Production libraries          |
| Company.Product    | `Acme.Controls`            | Internal frameworks           |
| Qt standard        | `QtQuick.Controls`         | Qt own modules                |
| Single word        | `MyModule`                 | Small apps (not recommended)  |

### Adding Import Paths in C++

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Add custom search paths BEFORE loading QML
    engine.addImportPath(QStringLiteral("qrc:/qt/qml"));        // Qt 6 default QRC path
    engine.addImportPath(QStringLiteral(":/qml"));              // legacy QRC path
    engine.addImportPath(QStringLiteral("/opt/myapp/plugins")); // runtime path

    // Inspect active paths (useful for debugging)
    const QStringList paths = engine.importPathList();
    for (const QString &p : paths) {
        qDebug() << "Import path:" << p;
    }

    engine.loadFromModule("com.example.myapp", "Main");
    return app.exec();
}
```

---

## Versioned Modules

QML modules use a **major.minor** version scheme. The minor version indicates backward-
compatible additions; the major version signals a breaking API change.

```
ASCII: Version Resolution
═══════════════════════════════════════════════════════

  qmldir declares:
    Button   1.0   Button.qml
    Button   1.2   ButtonV2.qml    ← same type, updated impl
    Slider   1.1   Slider.qml

  import com.example.controls 1.1
         ─────────────────────────
             │
             ▼
    Resolves Button → Button.qml   (1.0 ≤ 1.1, latest ≤ requested)
    Resolves Slider → Slider.qml   (1.1 ≤ 1.1, exact match)
    Button 1.2 NOT available       (1.2 > 1.1, too new)

  import com.example.controls 1.2
             │
             ▼
    Resolves Button → ButtonV2.qml (1.2 ≤ 1.2)
    Resolves Slider → Slider.qml   (1.1 ≤ 1.2)
```

### Version Rules

- You can **only import a minor version ≥ what the module first declared**.
- Requesting minor version `X` gives you all types with declared version `≤ X`.
- Major version bumps require a **separate module URI** (e.g., `com.example.controls2`).
- Qt 6 introduced **auto-versioning**: `qt_add_qml_module` can handle versions automatically.

---

## Qt 6 CMake Integration

`qt_add_qml_module()` is the cornerstone of Qt 6's build system integration. It:

- Generates the `qmldir` file automatically.
- Runs `qmlcachegen` (ahead-of-time compilation to bytecode).
- Runs `qmllint` and `qmltyperegistrar`.
- Embeds QML files into the binary via the Qt resource system (no separate deployment).
- Registers C++ types without needing a `QQmlExtensionPlugin`.

### CMakeLists.txt — Application with Embedded Module

```cmake
cmake_minimum_required(VERSION 3.21)
project(MyApp VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Quick)

qt_standard_project_setup()

# ── C++ application target ────────────────────────────────────────────────────
qt_add_executable(MyApp
    src/main.cpp
    src/ColorModel.h
    src/ColorModel.cpp
)

# ── QML module (URI: com.example.myapp) ──────────────────────────────────────
qt_add_qml_module(MyApp                           # reuse the executable target
    URI             com.example.myapp
    VERSION         1.0
    QML_FILES
        qml/Main.qml
        qml/ColorPicker.qml
        qml/Theme.qml
    SOURCES
        src/ColorModel.h                          # C++ types exposed to QML
        src/ColorModel.cpp
    RESOURCES
        assets/logo.png                           # non-QML resources
)

target_link_libraries(MyApp PRIVATE Qt6::Quick)
```

### CMakeLists.txt — Standalone Library Module

```cmake
# A reusable QML library: com.example.controls

qt_add_library(ExampleControls STATIC)

qt_add_qml_module(ExampleControls
    URI             com.example.controls
    VERSION         1.2
    QML_FILES
        Button.qml
        Slider.qml
        Checkbox.qml
    SOURCES
        ButtonItem.h
        ButtonItem.cpp
    # Generate .qmltypes for Qt Creator tooling
    GENERATE_QMLTYPES
    # Run qmllint as part of build
    ENABLE_TYPE_COMPILER
)

target_link_libraries(ExampleControls PUBLIC Qt6::Quick)

# Consumer target links the *plugin* target (auto-generated by qt_add_qml_module)
# target_link_libraries(MyApp PRIVATE ExampleControlsplugin)
```

### Key `qt_add_qml_module` Parameters

| Parameter              | Description                                                      |
|------------------------|------------------------------------------------------------------|
| `URI`                  | The module's import URI string                                   |
| `VERSION`              | Major.minor version                                              |
| `QML_FILES`            | `.qml` and `.js` source files                                    |
| `SOURCES`              | C++ header/source files that register QML types                  |
| `RESOURCES`            | Additional files embedded in QRC (images, fonts, etc.)           |
| `IMPORTS`              | Other QML modules this module depends on                         |
| `OPTIONAL_IMPORTS`     | Optional dependencies (no error if missing)                      |
| `GENERATE_QMLTYPES`    | Emit `.qmltypes` file for IDE tooling                            |
| `NO_PLUGIN`            | Suppress plugin target generation (pure static linking)          |
| `PLUGIN_TARGET`        | Custom name for the generated plugin target                      |
| `OUTPUT_DIRECTORY`     | Where to place files (default: mirrors URI in build dir)         |
| `NO_RESOURCE_TARGET_PATH` | Don't embed under the URI-derived path in QRC                 |

---

## Exposing C++ Types to QML

Qt 6 provides two registration mechanisms. The macro-based approach (`QML_ELEMENT`) is
preferred and works seamlessly with `qt_add_qml_module`.

### Method 1: `QML_ELEMENT` (Qt 6 Recommended)

```cpp
// ColorModel.h
#pragma once

#include <QObject>
#include <QColor>
#include <QtQml/qqmlregistration.h>   // Qt 6 header

class ColorModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT                        // registers as "ColorModel" in the module's URI

    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged FINAL)
    Q_PROPERTY(qreal hue  READ hue    NOTIFY colorChanged  FINAL)

public:
    explicit ColorModel(QObject *parent = nullptr);

    QColor color() const;
    void   setColor(const QColor &color);
    qreal  hue() const;

    Q_INVOKABLE void lighten(qreal amount);
    Q_INVOKABLE void darken(qreal amount);

signals:
    void colorChanged();

private:
    QColor m_color{Qt::blue};
};
```

```cpp
// ColorModel.cpp
#include "ColorModel.h"
#include <QtCore/qmath.h>

ColorModel::ColorModel(QObject *parent) : QObject(parent) {}

QColor ColorModel::color() const    { return m_color; }
qreal  ColorModel::hue()   const    { return m_color.hsvHueF(); }

void ColorModel::setColor(const QColor &color)
{
    if (m_color == color) return;
    m_color = color;
    emit colorChanged();
}

void ColorModel::lighten(qreal amount)
{
    qreal h, s, v, a;
    m_color.getHsvF(&h, &s, &v, &a);
    setColor(QColor::fromHsvF(h, s, qMin(1.0, v + amount), a));
}

void ColorModel::darken(qreal amount)
{
    qreal h, s, v, a;
    m_color.getHsvF(&h, &s, &v, &a);
    setColor(QColor::fromHsvF(h, s, qMax(0.0, v - amount), a));
}
```

Usage in QML (the type name matches the C++ class name by default):

```qml
import com.example.myapp 1.0
import QtQuick 2.15

Item {
    ColorModel {
        id: model
        color: "steelblue"
    }

    Rectangle {
        color: model.color
        width: 200; height: 200

        MouseArea {
            anchors.fill: parent
            onClicked: model.lighten(0.1)
        }
    }
}
```

### Method 2: `QML_NAMED_ELEMENT` (Custom QML Name)

```cpp
class InternalColorHelper : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(ColorHelper)   // exposed as "ColorHelper" in QML, not "InternalColorHelper"
    QML_ADDED_IN_VERSION(1, 1)       // available from module version 1.1 onwards
    // ...
};
```

### Method 3: `qmlRegisterType` (Legacy, still valid)

```cpp
// main.cpp  — legacy registration, avoid in new Qt 6 projects
#include <QtQml/qqml.h>
#include "ColorModel.h"

// In main(), before engine.load():
qmlRegisterType<ColorModel>("com.example.myapp", 1, 0, "ColorModel");

// Singleton:
qmlRegisterSingletonType<AppSettings>(
    "com.example.myapp", 1, 0, "AppSettings",
    [](QQmlEngine *, QJSEngine *) -> QObject* {
        return new AppSettings();    // engine takes ownership
    }
);
```

### Type Registration Macros Cheat-Sheet

```
ASCII: QML_* Macros Overview
═══════════════════════════════════════════════════════

  QML_ELEMENT
  │  Registers class with its C++ name as QML type name.
  │  Class must be in a module declared by qt_add_qml_module.
  │
  QML_NAMED_ELEMENT(Name)
  │  Registers with a custom QML type name.
  │
  QML_ANONYMOUS
  │  Registers as a type but prevents direct instantiation from QML.
  │  Useful for property types, base classes.
  │
  QML_INTERFACE
  │  Marks a pure interface (no Q_OBJECT needed).
  │
  QML_SINGLETON
  │  Makes the registered type a QML singleton.
  │  Combined with QML_ELEMENT or QML_NAMED_ELEMENT.
  │
  QML_ADDED_IN_VERSION(major, minor)
  │  Controls version at which this type becomes available.
  │
  QML_REMOVED_IN_VERSION(major, minor)
  │  Deprecates a type from a given version onward.
  │
  QML_FOREIGN(SomeClass)
     Registers a type you cannot modify (third-party).
     Wrap it:
       struct ForeignThing {
           QML_FOREIGN(SomeThirdPartyClass)
           QML_ELEMENT
           QML_NAMED_ELEMENT(ThirdPartyThing)
       };
```

---

## Singleton QML Types

Singletons provide a single shared instance accessible from any QML file that imports the
module — ideal for application-wide settings, themes, and state.

### C++ Singleton

```cpp
// AppTheme.h
#pragma once
#include <QObject>
#include <QColor>
#include <QtQml/qqmlregistration.h>

class AppTheme : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON                         // <- this is the key macro

    Q_PROPERTY(QColor primary   READ primary   CONSTANT)
    Q_PROPERTY(QColor secondary READ secondary CONSTANT)
    Q_PROPERTY(int    radius    READ radius    CONSTANT)

public:
    // Qt 6: singleton factory — engine calls this once
    static AppTheme *create(QQmlEngine *engine, QJSEngine *jsEngine)
    {
        Q_UNUSED(engine)
        Q_UNUSED(jsEngine)
        return new AppTheme();          // engine owns the instance
    }

    QColor primary()   const { return QColor("#1976D2"); }
    QColor secondary() const { return QColor("#FF5722"); }
    int    radius()    const { return 8; }

private:
    explicit AppTheme(QObject *parent = nullptr) : QObject(parent) {}
};
```

### QML Singleton (`.qml` file)

```qml
// Theme.qml — declared as singleton in qmldir
pragma Singleton
import QtQuick 2.15

QtObject {
    readonly property color primary:   "#1976D2"
    readonly property color secondary: "#FF5722"
    readonly property int   radius:    8
    readonly property font  body:      Qt.font({ family: "Inter", pixelSize: 14 })
}
```

In `qmldir`:
```
singleton Theme 1.0 Theme.qml
```

Usage:
```qml
import com.example.myapp 1.0

Rectangle {
    color:  Theme.primary
    radius: Theme.radius
}
```

---

## Module Plugins

For dynamically loaded modules (e.g., shipped as `.so`/`.dll`), implement
`QQmlExtensionPlugin`. In Qt 6, this is only needed for **truly dynamic/plugin-based**
deployment. `qt_add_qml_module` handles the static case automatically.

```cpp
// ExamplePlugin.h
#pragma once
#include <QQmlExtensionPlugin>

class ExampleControlsPlugin : public QQmlExtensionPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QQmlExtensionInterface_iid)

public:
    void registerTypes(const char *uri) override;
    void initializeEngine(QQmlEngine *engine, const char *uri) override;
};
```

```cpp
// ExamplePlugin.cpp
#include "ExamplePlugin.h"
#include "ButtonItem.h"
#include <QtQml/qqml.h>

void ExampleControlsPlugin::registerTypes(const char *uri)
{
    // uri == "com.example.controls" as declared in qmldir
    qmlRegisterType<ButtonItem>(uri, 1, 0, "ButtonItem");
}

void ExampleControlsPlugin::initializeEngine(QQmlEngine *engine, const char *uri)
{
    Q_UNUSED(uri)
    // One-time engine initialization (e.g., add image providers)
    // engine->addImageProvider("myicons", new MyIconProvider);
}
```

CMake for a plugin (Qt 6 auto-generates most of this via `qt_add_qml_module`):

```cmake
qt_add_qml_module(ExampleControls
    PLUGIN_TARGET ExampleControlsPlugin
    URI           com.example.controls
    VERSION       1.0
    QML_FILES     Button.qml Slider.qml
    SOURCES       ButtonItem.h ButtonItem.cpp ExamplePlugin.h ExamplePlugin.cpp
)
```

---

## Import Resolution & Search Paths

```
ASCII: Import Resolution Flow
═══════════════════════════════════════════════════════

  import com.example.controls 1.2
         ───────────────────────────────
                     │
                     ▼
         ┌───────────────────────┐
         │  Cached? (per-engine) │──► YES ──► return cached module
         └───────────┬───────────┘
                     │ NO
                     ▼
         ┌───────────────────────────────────────┐
         │  Walk importPathList[] in order:       │
         │  1. qrc:/qt/qml/                       │
         │  2. /home/user/app/qml/                │
         │  3. /usr/lib/qt6/qml/                  │
         └──────────────┬────────────────────────┘
                        │
               for each path, check:
               <path>/com/example/controls/qmldir
                        │
                        ▼
              ┌──────────────────┐
              │  qmldir found?   │──► YES ──► parse & load module
              └──────────────────┘
                        │ NO
                        ▼
             all paths exhausted?
                        │ YES
                        ▼
              QML error: "module not found"
```

### Programmatic Path Management

```cpp
// main.cpp
#include <QQmlApplicationEngine>
#include <QQmlImportDatabase>

void setupEngine(QQmlApplicationEngine &engine)
{
    // Qt 6 auto-adds "qrc:/qt/qml" — this is where qt_add_qml_module embeds modules
    // Check with:
    qDebug() << engine.importPathList();

    // Add runtime path (e.g., user-installed plugins)
    engine.addImportPath(QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation) + "/plugins/qml");

    // Add path from environment (useful for development)
    const QString envPath = qEnvironmentVariable("QML_IMPORT_PATH");
    if (!envPath.isEmpty()) {
        for (const QString &p : envPath.split(':', Qt::SkipEmptyParts))
            engine.addImportPath(p);
    }
}
```

### Debugging Import Issues

```cpp
// Enable verbose QML import logging
qputenv("QML_IMPORT_TRACE", "1");
// Or from shell:
// QML_IMPORT_TRACE=1 ./myapp
```

```
ASCII: QML_IMPORT_TRACE output example
═══════════════════════════════════════
  QQmlImportDatabase::resolveType: resolving "com.example.controls"
    checking: /usr/lib/qt6/qml/com/example/controls/qmldir  [not found]
    checking: :/qt/qml/com/example/controls/qmldir           [found]
  Module loaded: com.example.controls 1.0
    Button  → ButtonV2.qml (version 1.2 satisfies request 1.0)
    Slider  → Slider.qml
```

---

## Inline Components

Qt 5.15+ supports **inline components** — named sub-types defined inside a single `.qml`
file. They participate in the module's type system without needing separate files.

```qml
// Controls.qml  (part of com.example.myapp 1.0)
import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    // Declare an inline component — usable from other files in the same module
    component RoundButton: Button {
        radius: height / 2
        font.bold: true
        background: Rectangle {
            color: parent.pressed ? "#1565C0" : "#1976D2"
            radius: parent.height / 2
        }
    }

    component StatusBadge: Rectangle {
        property alias text: label.text
        property color badgeColor: "#4CAF50"

        width: label.implicitWidth + 16
        height: 20
        radius: 10
        color: badgeColor

        Text {
            id: label
            anchors.centerIn: parent
            color: "white"
            font.pixelSize: 11
        }
    }
}
```

Usage in another file within the same module:

```qml
import com.example.myapp 1.0

Controls.RoundButton { text: "Click me" }
Controls.StatusBadge { text: "Active" }
```

---

## Practical Project Layout

```
ASCII: Recommended Qt 6 Project Layout
═══════════════════════════════════════════════════════

  myapp/
  ├── CMakeLists.txt
  │
  ├── src/                          ← C++ sources
  │   ├── main.cpp
  │   ├── backend/
  │   │   ├── DataModel.h           ← QML_ELEMENT
  │   │   ├── DataModel.cpp
  │   │   ├── NetworkService.h      ← QML_ELEMENT
  │   │   └── NetworkService.cpp
  │   └── utils/
  │       └── FileHelper.h          ← QML_ELEMENT
  │
  ├── qml/
  │   ├── Main.qml                  ← entry point (loadFromModule)
  │   │
  │   ├── com/example/myapp/        ← app module (URI matches path)
  │   │   ├── qmldir                ← (generated by CMake, commit if needed)
  │   │   ├── AppTheme.qml          ← singleton
  │   │   ├── MainView.qml
  │   │   ├── SettingsView.qml
  │   │   └── components/
  │   │       ├── Card.qml
  │   │       └── Avatar.qml
  │   │
  │   └── com/example/controls/     ← reusable library module
  │       ├── qmldir
  │       ├── Button.qml
  │       └── TextField.qml
  │
  └── assets/
      ├── icons/
      └── fonts/

  CMake structure:
  ┌────────────────────────────────────────────────────┐
  │  qt_add_executable(myapp  src/main.cpp ...)        │
  │                                                    │
  │  qt_add_qml_module(myapp                           │
  │      URI com.example.myapp  VERSION 1.0            │
  │      QML_FILES  qml/com/example/myapp/*.qml        │
  │      SOURCES    src/backend/*.h src/backend/*.cpp  │
  │  )                                                 │
  │                                                    │
  │  qt_add_library(ExampleControls STATIC)            │
  │  qt_add_qml_module(ExampleControls                 │
  │      URI com.example.controls  VERSION 1.0         │
  │      QML_FILES  qml/com/example/controls/*.qml     │
  │  )                                                 │
  │                                                    │
  │  target_link_libraries(myapp                       │
  │      PRIVATE Qt6::Quick ExampleControlsplugin)     │
  └────────────────────────────────────────────────────┘
```

### Complete `main.cpp` for Qt 6 Module-Based App

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QQmlApplicationEngine engine;

    // Qt 6.5+: loadFromModule replaces engine.load(url)
    // Loads the "Main" type from "com.example.myapp"
    // Equivalent to:  qrc:/qt/qml/com/example/myapp/Main.qml
    engine.loadFromModule("com.example.myapp", "Main");

    if (engine.rootObjects().isEmpty())
        return -1;

    return app.exec();
}
```

---

## Common Pitfalls

### 1. URI/Directory Mismatch

```
ASCII: URI Must Match Directory Structure
═══════════════════════════════════════════════════════

  URI: "com.example.controls"
       → directory must be: <importPath>/com/example/controls/

  WRONG layout:
  qml/
  └── Controls/          ← capital C, wrong name → NOT found
      └── qmldir

  CORRECT layout:
  qml/
  └── com/
      └── example/
          └── controls/  ← exactly matches URI dots→slashes
              └── qmldir
```

### 2. Missing `QML_FILES` in CMake

```cmake
# WRONG — file is compiled but not registered as a QML type
qt_add_executable(MyApp src/main.cpp)
# Button.qml is never known to the engine!

# CORRECT
qt_add_qml_module(MyApp
    URI com.example.myapp  VERSION 1.0
    QML_FILES qml/Button.qml   # <- must be listed here
)
```

### 3. Version Not Available

```qml
// ERROR: requesting 2.0 but module only declares 1.x
import com.example.controls 2.0
```
The engine treats a missing major version as a hard error. Each major version is effectively
a different module URI.

### 4. Singleton Not Declared in `qmldir`

```
# qmldir — MISSING "singleton" keyword → created as a regular component
Theme 1.0 Theme.qml          ← WRONG: won't be a singleton

singleton Theme 1.0 Theme.qml ← CORRECT
```

### 5. `QML_ELEMENT` Without `qt_add_qml_module` SOURCES

```cmake
# WRONG: ColorModel.h uses QML_ELEMENT but is not in SOURCES
qt_add_qml_module(MyApp
    URI com.example.myapp  VERSION 1.0
    QML_FILES Main.qml
    # ColorModel.h is missing → qmltyperegistrar never sees it
)

# CORRECT
qt_add_qml_module(MyApp
    URI com.example.myapp  VERSION 1.0
    QML_FILES Main.qml
    SOURCES ColorModel.h ColorModel.cpp   # <- both header and impl
)
```

### 6. Circular Imports

```
ASCII: Circular Import (avoid!)
═══════════════════════════════

  com.example.a  imports  com.example.b
  com.example.b  imports  com.example.a
         │                      │
         └──────────────────────┘
                   CYCLE → engine error or undefined behavior

  Solution: extract shared types into com.example.common
  that both a and b import.
```

---

## Summary

| Concept                   | Key Point                                                                    |
|---------------------------|------------------------------------------------------------------------------|
| **qmldir**                | Module manifest; lists types, singletons, plugins, and dependencies          |
| **URI**                   | Dot-separated identifier → maps to a directory under an import path          |
| **Import path**           | List of root directories the engine searches; managed via `addImportPath()`  |
| **Versioning**            | `major.minor`; minor is additive; major requires a new URI                   |
| **`qt_add_qml_module`**   | Qt 6 CMake function; auto-generates qmldir, runs linting, embeds in QRC      |
| **`QML_ELEMENT`**         | Registers a C++ class as a QML type; replaces `qmlRegisterType` in Qt 6      |
| **`QML_SINGLETON`**       | Makes a C++ or QML type a shared singleton instance                          |
| **`QML_FOREIGN`**         | Registers a third-party class you cannot modify                               |
| **`loadFromModule`**      | Qt 6.5+ preferred entry point; replaces `engine.load(QUrl(...))`             |
| **Inline components**     | Named sub-types within one `.qml` file; no separate file needed              |
| **Plugin**                | `QQmlExtensionPlugin` for truly dynamic module loading; rarely needed in Qt 6 |
| **Debugging**             | `QML_IMPORT_TRACE=1` prints the engine's search attempts                     |

### The Qt 5 → Qt 6 Migration at a Glance

```
ASCII: Old vs New
═══════════════════════════════════════════════════════

  Qt 5 (old)                         Qt 6 (new)
  ──────────────────────             ─────────────────────────────
  RESOURCES { qml.qrc }        →     QML_FILES in qt_add_qml_module
  qmlRegisterType<T>(...)      →     QML_ELEMENT macro in class
  qmlRegisterSingleton<T>(...) →     QML_ELEMENT + QML_SINGLETON
  QQmlExtensionPlugin always   →     Plugin only for dynamic libs
  engine.load(QUrl("qrc:/…"))  →     engine.loadFromModule(URI, Type)
  Hand-written qmldir          →     CMake generates qmldir
  No type checking at build    →     qmllint + qmltyperegistrar
```

> **Bottom line:** In Qt 6, declare your module once in `CMakeLists.txt` with
> `qt_add_qml_module`, annotate C++ classes with `QML_ELEMENT`, and let the build system
> handle everything else — the `qmldir`, the QRC embedding, the type registration, and
> the AOT compilation.