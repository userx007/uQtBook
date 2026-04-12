# 71. CMake & qt_add_executable / qt_add_qml_module

- **`find_package(Qt6)`** — locating modules, `CMAKE_PREFIX_PATH`, `qt_standard_project_setup`
- **`qt_add_executable`** — combined vs. separate targets, `MANUAL_FINALIZATION`
- **`qt_add_qml_module`** — deep dives into every keyword:
  - `SOURCES` — C++ classes with `QML_ELEMENT` auto-registered by `moc`
  - `QML_FILES` — per-file source properties (`QT_QML_SINGLETON_TYPE`, etc.)
  - `RESOURCES` — asset embedding, `RESOURCE_PREFIX`
  - `NO_CACHEGEN` — when and why to skip `qmlcachegen`
  - `IMPORTS` / `OPTIONAL_IMPORTS` — static linking, tooling, deployment
- **Three complete worked examples** — hello-world, C++ backend with `QML_ELEMENT`, and a multi-module split-library project
- **Advanced topics** — `QML_SINGLETON`, all `QML_*` macros compared, static build linking
- **Common pitfalls table** and a **side-by-side Qt 5 → Qt 6 migration summary**

All structural/architecture graphics are in ASCII art as requested.

## Modern Qt 6 Build System

---

## Table of Contents

1. [Introduction](#introduction)
2. [Project Layout](#project-layout)
3. [find_package(Qt6)](#find_packageqt6)
4. [qt_add_executable](#qt_add_executable)
5. [qt_add_qml_module](#qt_add_qml_module)
   - [SOURCES](#sources)
   - [QML_FILES](#qml_files)
   - [RESOURCES](#resources)
   - [NO_CACHEGEN](#no_cachegen)
   - [IMPORTS](#imports)
6. [Complete Working Examples](#complete-working-examples)
   - [Minimal Hello-World App](#minimal-hello-world-app)
   - [App with QML Module + C++ Backend](#app-with-qml-module--c-backend)
   - [Multi-Module Project](#multi-module-project)
7. [Advanced Topics](#advanced-topics)
   - [Singleton QML Types](#singleton-qml-types)
   - [Exposing C++ to QML via QML_ELEMENT](#exposing-c-to-qml-via-qml_element)
   - [Static Builds & Plugins](#static-builds--plugins)
8. [Common Pitfalls](#common-pitfalls)
9. [Summary](#summary)

---

## Introduction

Qt 6 replaced the old `qmake`-centric workflow with a first-class **CMake API**.  
The two key macros that every Qt 6 CMake project revolves around are:

```
qt_add_executable        – defines the final binary target
qt_add_qml_module        – declares a QML module (URI + version + files)
```

These macros are wrappers around standard CMake commands that additionally:

- Run `moc` (Meta-Object Compiler) automatically on files that contain `Q_OBJECT` / `Q_GADGET` / `QML_ELEMENT`.
- Run `rcc` (Resource Compiler) on assets.
- Generate a **QML type-registration** `.cpp` file so the QML engine can resolve types at runtime (and at static-analysis time via `qmlls`).
- Optionally **cache-compile** QML files to `.qmlc` bytecode (`NO_CACHEGEN` disables this).

> Minimum CMake version required by Qt 6: **3.16** (3.21+ recommended for `qt_standard_project_setup`).

---

## Project Layout

A typical mid-size Qt 6 project looks like this:

```
MyApp/
├── CMakeLists.txt              ← top-level
├── main.cpp
├── app.qrc                     ← (optional legacy resources)
│
├── backend/
│   ├── CMakeLists.txt
│   ├── DataModel.h
│   └── DataModel.cpp
│
└── qml/
    ├── CMakeLists.txt
    ├── Main.qml
    ├── views/
    │   ├── HomeView.qml
    │   └── SettingsView.qml
    └── components/
        ├── RoundButton.qml
        └── StatusBadge.qml
```

ASCII layout of the CMake target dependency graph:

```
  +---------------------+
  |  MyApp  (executable)|
  +---------------------+
          |
          |  links
          v
  +---------------------+       +---------------------+
  |  myapp_qmlmodule    |       |  backend (library)  |
  |  (QML module target)|       |  DataModel C++      |
  +---------------------+       +---------------------+
          |                              |
          | QML_FILES / SOURCES          | Q_OBJECT / QML_ELEMENT
          v                              v
  [Main.qml, views/*.qml]        [DataModel.h/.cpp]
  [components/*.qml]
```

---

## find_package(Qt6)

Before using any Qt macro you must locate Qt 6 with `find_package`.

```cmake
cmake_minimum_required(VERSION 3.21)
project(MyApp VERSION 1.0 LANGUAGES CXX)

# Require C++17 globally (Qt 6 minimum)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ── Locate Qt 6 ──────────────────────────────────────────────────────────────
# COMPONENTS lists every Qt module you need.
# Qt6::Qml is required when using qt_add_qml_module.
find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core
    Gui
    Quick          # QtQuick / QML runtime
    Qml            # QML engine (needed for qt_add_qml_module)
    QuickControls2 # optional – Material / Fusion styles
)

# Convenience helper (Qt >= 6.2): sets CMAKE_AUTOMOC, AUTOUIC, AUTORCC
qt_standard_project_setup()
```

### How Qt is found

CMake searches `CMAKE_PREFIX_PATH` for a `Qt6Config.cmake` file.  
Set it at configure time if Qt is not in a system path:

```bash
cmake -B build -DCMAKE_PREFIX_PATH=/opt/Qt/6.7.0/gcc_64
```

---

## qt_add_executable

```cmake
qt_add_executable(<target> [WIN32] [MACOSX_BUNDLE]
    [MANUAL_FINALIZATION]
    source1.cpp [source2.cpp ...]
)
```

`qt_add_executable` is almost identical to `add_executable` but also:

- Calls `qt_finalize_target` automatically (unless `MANUAL_FINALIZATION` is set).
- On iOS / Android it wraps the target in the platform-specific launcher.
- On Windows it honours `WIN32` to suppress the console window.

```cmake
qt_add_executable(MyApp
    main.cpp
    AppController.cpp
    AppController.h
)

# Link Qt modules to the executable
target_link_libraries(MyApp
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Quick
        Qt6::Qml
)
```

### MANUAL_FINALIZATION

Occasionally you need to call `qt_finalize_target(MyApp)` yourself — for example when you add sources after `qt_add_executable` via `target_sources`.

```cmake
qt_add_executable(MyApp MANUAL_FINALIZATION main.cpp)

# ... more setup ...

qt_finalize_target(MyApp)   # must be called explicitly
```

---

## qt_add_qml_module

This is the powerhouse macro of Qt 6 CMake integration.

```cmake
qt_add_qml_module(<target>
    URI           <reverse.dns.uri>
    VERSION       <major.minor>
    [STATIC | SHARED]
    [SOURCES       file1.cpp file1.h ...]
    [QML_FILES     File1.qml File2.qml ...]
    [RESOURCES     image.png font.ttf ...]
    [RESOURCE_PREFIX <prefix>]
    [NO_CACHEGEN]
    [NO_PLUGIN]
    [NO_PLUGIN_OPTIONAL]
    [IMPORTS       OtherModule/1.0 ...]
    [OPTIONAL_IMPORTS ...]
    [DEPENDENCIES  ...]
    [OUTPUT_DIRECTORY <path>]
    [PLUGIN_TARGET <plugin>]
    [TYPEINFO      <file.qmltypes>]
)
```

The `<target>` can be the **same** as the executable (combined mode) or a separate library (module mode).

---

### SOURCES

`SOURCES` lists C++ `.cpp` / `.h` files that are **part of the QML module**.  
Any class tagged with `QML_ELEMENT`, `QML_NAMED_ELEMENT`, `QML_SINGLETON`, etc. will be automatically registered into the module URI.

```cmake
qt_add_qml_module(MyApp
    URI   com.example.myapp
    VERSION 1.0
    SOURCES
        DataModel.cpp
        DataModel.h      # contains  Q_OBJECT + QML_ELEMENT
        Utils.cpp
        Utils.h
    QML_FILES
        Main.qml
)
```

`moc` is run automatically on each `.h` listed; you do **not** need `set(CMAKE_AUTOMOC ON)` separately when using `qt_add_qml_module`.

---

### QML_FILES

`QML_FILES` lists every `.qml` and `.js` file that belongs to the module.

```cmake
QML_FILES
    Main.qml
    views/HomeView.qml
    views/SettingsView.qml
    components/RoundButton.qml
    components/StatusBadge.qml
    helpers/MathUtils.js
```

Qt copies (or resource-embeds) these files and generates type-registration metadata from them.

#### File-level QML properties

You can attach CMake source properties to individual QML files:

```cmake
# Mark a file as a QML Singleton
set_source_files_properties(AppSettings.qml
    PROPERTIES QT_QML_SINGLETON_TYPE TRUE
)

# Provide a custom QML type name (overrides filename convention)
set_source_files_properties(RoundButton.qml
    PROPERTIES QT_QML_SOURCE_TYPENAME "CircleButton"
)

# Exclude a QML file from type-info generation (e.g. a pure script helper)
set_source_files_properties(helpers/MathUtils.js
    PROPERTIES QT_QML_SKIP_TYPE_COMPILER TRUE
)
```

---

### RESOURCES

`RESOURCES` embeds arbitrary assets into the Qt resource system (`.qrc` equivalent).  
Files are accessible at runtime via the `:/` or `qrc:` URL scheme.

```cmake
qt_add_qml_module(MyApp
    URI     com.example.myapp
    VERSION 1.0
    QML_FILES Main.qml
    RESOURCES
        assets/logo.png
        assets/icons/home.svg
        assets/icons/settings.svg
        fonts/Roboto-Regular.ttf
)
```

#### RESOURCE_PREFIX

By default Qt places resources under `:/qt/qml/<URI>/`.  
Override with `RESOURCE_PREFIX`:

```cmake
qt_add_qml_module(MyApp
    URI            com.example.myapp
    VERSION        1.0
    QML_FILES      Main.qml
    RESOURCE_PREFIX /myapp
    RESOURCES      assets/logo.png
)
# → accessible as ":/myapp/assets/logo.png"
```

---

### NO_CACHEGEN

By default Qt 6 compiles `.qml` files to **bytecode caches** (`.qmlc`) at build time using `qmlcachegen`. This speeds up startup but:

- Increases build time.
- Produces platform-specific binary caches.
- Can make debugging harder (stack traces point to `.qmlc` offsets).

`NO_CACHEGEN` disables ahead-of-time bytecode compilation for the module:

```cmake
qt_add_qml_module(MyApp
    URI     com.example.myapp
    VERSION 1.0
    QML_FILES Main.qml
    NO_CACHEGEN          # ← skip qmlcachegen
)
```

**When to use `NO_CACHEGEN`:**

```
  Fast iteration dev loop?    → NO_CACHEGEN  ✔
  Production / release build? → keep cachegen (omit the flag)
  Target is WebAssembly?      → cachegen required, do NOT use NO_CACHEGEN
  Debugging QML crash?        → NO_CACHEGEN  ✔
```

---

### IMPORTS

`IMPORTS` declares **QML module dependencies** so the QML engine resolves imports without needing them in `QML_FILES`.  
This is important for:

- Static builds (ensures import plugins are linked).
- `qmllint` / `qmlls` type checking.
- Deployment tools (`windeployqt`, `macdeployqt`).

```cmake
qt_add_qml_module(MyApp
    URI     com.example.myapp
    VERSION 1.0
    QML_FILES Main.qml
    IMPORTS
        QtQuick/2.15
        QtQuick.Controls/2.15
        QtQuick.Layouts/1.15
        com.example.backend/1.0   # another custom module
)
```

`OPTIONAL_IMPORTS` works identically but marks the import as non-fatal if the module is absent at runtime:

```cmake
    OPTIONAL_IMPORTS
        com.example.analytics/1.0
```

---

## Complete Working Examples

### Minimal Hello-World App

**Directory layout:**
```
hello/
├── CMakeLists.txt
├── main.cpp
└── Main.qml
```

**`CMakeLists.txt`:**
```cmake
cmake_minimum_required(VERSION 3.21)
project(Hello VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Quick Qml)
qt_standard_project_setup()

qt_add_executable(Hello main.cpp)

qt_add_qml_module(Hello
    URI     com.example.hello
    VERSION 1.0
    QML_FILES Main.qml
)

target_link_libraries(Hello
    PRIVATE Qt6::Core Qt6::Gui Qt6::Quick Qt6::Qml
)
```

**`main.cpp`:**
```cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QQmlApplicationEngine engine;

    // Qt 6.5+: load via URI — Qt resolves Main.qml from the module
    const QUrl url(u"qrc:/qt/qml/com/example/hello/Main.qml"_qs);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed,
        &app,    [](const QUrl &) { QCoreApplication::exit(-1); },
        Qt::QueuedConnection
    );
    engine.load(url);

    return app.exec();
}
```

**`Main.qml`:**
```qml
import QtQuick
import QtQuick.Controls

ApplicationWindow {
    visible: true
    width:   640
    height:  480
    title:   "Hello Qt 6 CMake"

    Text {
        anchors.centerIn: parent
        text:  "Hello, World!"
        font.pixelSize: 32
    }
}
```

**Build & run:**
```bash
cmake -B build -DCMAKE_PREFIX_PATH=/opt/Qt/6.7.0/gcc_64
cmake --build build
./build/Hello
```

---

### App with QML Module + C++ Backend

This example shows `QML_ELEMENT` registration so a C++ class is directly instantiable from QML.

**Directory layout:**
```
myapp/
├── CMakeLists.txt
├── main.cpp
├── DataModel.h
├── DataModel.cpp
└── qml/
    ├── Main.qml
    └── DataView.qml
```

**`CMakeLists.txt`:**
```cmake
cmake_minimum_required(VERSION 3.21)
project(MyApp VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Quick Qml)
qt_standard_project_setup()

qt_add_executable(MyApp main.cpp)

qt_add_qml_module(MyApp
    URI     com.example.myapp
    VERSION 1.0

    # C++ sources whose classes are exposed to QML
    SOURCES
        DataModel.cpp
        DataModel.h

    # QML files that form the module's UI
    QML_FILES
        qml/Main.qml
        qml/DataView.qml

    # Static assets embedded as Qt resources
    RESOURCES
        assets/placeholder.png

    # Declare QML dependencies for static linking & tooling
    IMPORTS
        QtQuick/2.15
        QtQuick.Controls/2.15
)

target_link_libraries(MyApp
    PRIVATE Qt6::Core Qt6::Gui Qt6::Quick Qt6::Qml
)
```

**`DataModel.h`:**
```cpp
#pragma once
#include <QObject>
#include <QString>
#include <QList>
#include <QtQml/qqmlregistration.h>  // Qt 6: provides QML_ELEMENT etc.

class DataModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT                      // ← registers as "DataModel" in the URI

    Q_PROPERTY(QStringList items
               READ  items
               NOTIFY itemsChanged)

public:
    explicit DataModel(QObject *parent = nullptr);

    QStringList items() const;

public slots:
    void addItem(const QString &text);
    void removeItem(int index);

signals:
    void itemsChanged();

private:
    QStringList m_items;
};
```

**`DataModel.cpp`:**
```cpp
#include "DataModel.h"

DataModel::DataModel(QObject *parent)
    : QObject(parent)
{
    m_items = { "Alpha", "Beta", "Gamma" };
}

QStringList DataModel::items() const
{
    return m_items;
}

void DataModel::addItem(const QString &text)
{
    if (text.isEmpty()) return;
    m_items.append(text);
    emit itemsChanged();
}

void DataModel::removeItem(int index)
{
    if (index < 0 || index >= m_items.size()) return;
    m_items.removeAt(index);
    emit itemsChanged();
}
```

**`main.cpp`:**
```cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    const QUrl url(u"qrc:/qt/qml/com/example/myapp/qml/Main.qml"_qs);
    QObject::connect(
        &engine, &QQmlApplicationEngine::objectCreationFailed,
        &app,    [](const QUrl &) { QCoreApplication::exit(-1); },
        Qt::QueuedConnection
    );
    engine.load(url);
    return app.exec();
}
```

**`qml/Main.qml`:**
```qml
import QtQuick
import QtQuick.Controls
import com.example.myapp 1.0     // ← resolves DataModel from C++

ApplicationWindow {
    visible: true
    width:   480
    height:  640
    title:   "DataModel Demo"

    DataModel { id: model }      // C++ class instantiated directly in QML

    DataView {
        anchors.fill: parent
        dataModel:    model
    }
}
```

**`qml/DataView.qml`:**
```qml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

Item {
    id: root
    required property var dataModel

    ColumnLayout {
        anchors.fill:    parent
        anchors.margins: 12
        spacing:         8

        ListView {
            Layout.fillWidth:  true
            Layout.fillHeight: true
            model: root.dataModel.items
            delegate: ItemDelegate {
                width:    parent.width
                text:     modelData
                onClicked: root.dataModel.removeItem(index)
            }
        }

        RowLayout {
            TextField {
                id:               input
                Layout.fillWidth: true
                placeholderText:  "New item…"
            }
            Button {
                text:      "Add"
                onClicked: {
                    root.dataModel.addItem(input.text)
                    input.clear()
                }
            }
        }
    }
}
```

---

### Multi-Module Project

Larger projects split functionality into separate libraries, each with its own `qt_add_qml_module`.

```
multimod/
├── CMakeLists.txt          ← top-level
├── main.cpp
├── app/
│   ├── CMakeLists.txt
│   ├── AppController.h
│   ├── AppController.cpp
│   └── qml/
│       ├── Main.qml
│       └── Shell.qml
└── widgets/
    ├── CMakeLists.txt
    ├── GaugeWidget.h
    ├── GaugeWidget.cpp
    └── qml/
        ├── Gauge.qml
        └── ProgressRing.qml
```

**ASCII module dependency graph:**
```
  +--------------------+
  |  multimod          |  (executable)
  +--------------------+
           |
           |  links
      +----+----+
      |         |
      v         v
  +-------+  +---------+
  | app   |  | widgets |  (both are QML module libraries)
  | mod   |  | mod     |
  +-------+  +---------+
      |           |
  [Main.qml]  [Gauge.qml]
  [Shell.qml] [ProgressRing.qml]
  [AppController] [GaugeWidget]
```

**Top-level `CMakeLists.txt`:**
```cmake
cmake_minimum_required(VERSION 3.21)
project(MultiMod VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Quick Qml)
qt_standard_project_setup()

add_subdirectory(widgets)   # builds com.example.widgets
add_subdirectory(app)       # builds com.example.app

qt_add_executable(MultiMod main.cpp)
target_link_libraries(MultiMod PRIVATE app_plugin Qt6::Core Qt6::Gui Qt6::Quick Qt6::Qml)
```

**`widgets/CMakeLists.txt`:**
```cmake
qt_add_library(widgets STATIC)

qt_add_qml_module(widgets
    URI     com.example.widgets
    VERSION 1.0
    SOURCES
        GaugeWidget.cpp
        GaugeWidget.h
    QML_FILES
        qml/Gauge.qml
        qml/ProgressRing.qml
)

target_link_libraries(widgets PUBLIC Qt6::Quick Qt6::Qml)
```

**`app/CMakeLists.txt`:**
```cmake
qt_add_library(app STATIC)

qt_add_qml_module(app
    URI     com.example.app
    VERSION 1.0
    SOURCES
        AppController.cpp
        AppController.h
    QML_FILES
        qml/Main.qml
        qml/Shell.qml
    IMPORTS
        QtQuick/2.15
        QtQuick.Controls/2.15
        com.example.widgets/1.0      # ← declares dependency
)

target_link_libraries(app
    PUBLIC  Qt6::Quick Qt6::Qml
    PRIVATE widgets                  # link the actual library
)
```

**`GaugeWidget.h`** (a QML_ELEMENT exposing properties):
```cpp
#pragma once
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

class GaugeWidget : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(double value    READ value    WRITE setValue    NOTIFY valueChanged)
    Q_PROPERTY(double minValue READ minValue WRITE setMinValue NOTIFY minValueChanged)
    Q_PROPERTY(double maxValue READ maxValue WRITE setMaxValue NOTIFY maxValueChanged)

public:
    explicit GaugeWidget(QQuickItem *parent = nullptr);

    double value()    const { return m_value;    }
    double minValue() const { return m_minValue; }
    double maxValue() const { return m_maxValue; }

    void setValue   (double v) { if (m_value    == v) return; m_value    = v; emit valueChanged();    update(); }
    void setMinValue(double v) { if (m_minValue == v) return; m_minValue = v; emit minValueChanged(); update(); }
    void setMaxValue(double v) { if (m_maxValue == v) return; m_maxValue = v; emit maxValueChanged(); update(); }

signals:
    void valueChanged();
    void minValueChanged();
    void maxValueChanged();

protected:
    void paint(QPainter *) override;   // or use QSGNode for scene-graph

private:
    double m_value    { 0.0  };
    double m_minValue { 0.0  };
    double m_maxValue { 100.0};
};
```

---

## Advanced Topics

### Singleton QML Types

A **QML Singleton** is a globally accessible object (no need to instantiate in QML).

**C++ side (`AppSettings.h`):**
```cpp
#pragma once
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

class AppSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON                        // ← marks this as a QML singleton

    Q_PROPERTY(QString theme
               READ  theme
               WRITE setTheme
               NOTIFY themeChanged)

public:
    // Qt 6 singleton factory — required when using QML_SINGLETON
    static AppSettings *create(QQmlEngine *, QJSEngine *)
    {
        static AppSettings instance;
        return &instance;
    }

    QString theme() const        { return m_theme; }
    void    setTheme(const QString &t) {
        if (m_theme == t) return;
        m_theme = t;
        emit themeChanged();
    }

signals:
    void themeChanged();

private:
    explicit AppSettings(QObject *parent = nullptr) : QObject(parent) {}
    QString m_theme { "light" };
};
```

**QML side:**
```qml
import com.example.myapp 1.0

ApplicationWindow {
    // No instantiation needed — AppSettings is a singleton
    title: "Theme: " + AppSettings.theme
}
```

---

### Exposing C++ to QML via QML_ELEMENT

`QML_ELEMENT` (and its siblings) replace the older `qmlRegisterType<>()` imperative calls.

```
  Old Qt 5 way                     New Qt 6 way
  ──────────────────────────────   ──────────────────────────────────
  qmlRegisterType<Foo>(            class Foo : public QObject {
    "com.example", 1, 0, "Foo");       Q_OBJECT
                                       QML_ELEMENT     // ← that's it
                                   };
```

| Macro | Effect |
|---|---|
| `QML_ELEMENT` | Registers class with its C++ name as QML type name |
| `QML_NAMED_ELEMENT(Name)` | Registers under a custom QML name |
| `QML_SINGLETON` | Makes the type a QML singleton (combine with `QML_ELEMENT`) |
| `QML_ANONYMOUS` | Usable as a property/return type but not instantiable from QML |
| `QML_INTERFACE` | Marks the class as a QML interface |
| `QML_UNCREATABLE(reason)` | Prevents direct instantiation; only property/signal use |
| `QML_VALUE_TYPE(name)` | Registers a Q_GADGET as a QML value type (Qt 6.4+) |

```cpp
// Uncreatable — only used as return type / signal argument
class ConnectionStatus : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("ConnectionStatus is created by the engine only.")
    Q_PROPERTY(bool connected READ isConnected NOTIFY connectedChanged)
    // ...
};
```

---

### Static Builds & Plugins

For **static builds** (e.g. embedded Linux, iOS) Qt cannot load QML plugins dynamically. The `IMPORTS` keyword in `qt_add_qml_module` ensures that the linker includes all required import plugins:

```cmake
qt_add_qml_module(MyApp
    URI     com.example.myapp
    VERSION 1.0
    QML_FILES Main.qml
    IMPORTS
        QtQuick/2.15
        QtQuick.Controls/2.15
        QtQuick.Controls.Material/2.15   # style plugin
)
```

If you omit `IMPORTS` on a static build, the QML engine will fail at runtime with:
```
QQmlApplicationEngine failed to load component
qrc:/qt/qml/...Main.qml:1:1: module "QtQuick.Controls" is not installed
```

For fully static executables also add:
```cmake
target_link_libraries(MyApp PRIVATE Qt6::QmlImportScanner)
qt_import_qml_plugins(MyApp)   # scans IMPORTS and links all plugins
```

---

## Common Pitfalls

```
  PITFALL                          CAUSE / FIX
  ───────────────────────────────────────────────────────────────────
  "module not installed" at        Missing IMPORTS or qt_import_qml_plugins
  runtime (static build)           on a static build.

  moc fails: "No such file"        Header not listed in SOURCES.
                                   Add it explicitly.

  QML type not visible in IDE      Missing or wrong URI / VERSION.
                                   Check qt_add_qml_module arguments.

  qmlcachegen slows CI build       Use NO_CACHEGEN in Debug config:
                                   generator expression:
                                   $<IF:$<CONFIG:Debug>,NO_CACHEGEN,>
                                   (Note: cannot pass keyword as genex,
                                   use a cmake variable + if() instead)

  Duplicate type registration      Same class registered via both
                                   QML_ELEMENT and qmlRegisterType<>().
                                   Remove the old imperative call.

  Resource not found at runtime    File listed under RESOURCES but path
                                   is relative to wrong directory.
                                   Always use paths relative to CMakeLists.txt.

  "Cannot assign to read-only      Property defined without WRITE accessor
  property" from QML               and not NOTIFY. Add setter or use
                                   Q_PROPERTY CONSTANT.
```

---

## Summary

Qt 6's CMake API replaces the `qmake` + manual `qmlRegisterType()` approach with a clean, declarative build description:

```
  CONCEPT                  OLD Qt 5                 NEW Qt 6
  ─────────────────────────────────────────────────────────────────
  Define executable        add_executable +         qt_add_executable
                           manual AUTOMOC

  Expose C++ to QML        qmlRegisterType<>()      QML_ELEMENT macro
                           in main() or plugin      in header file

  Declare QML module       QML plugin boilerplate   qt_add_qml_module
                           + qmldir file            (auto-generates both)

  Embed QML files          .qrc + rcc               QML_FILES keyword

  Embed assets             .qrc + rcc               RESOURCES keyword

  Speed up QML startup     Manual qmlcachegen       Built-in (NO_CACHEGEN
                           invocation               to disable)

  Static-link QML imports  qt_import_qml_plugins    IMPORTS keyword +
                           (still needed)           qt_import_qml_plugins
```

**Key takeaways:**

- Always call `find_package(Qt6 REQUIRED COMPONENTS Core Gui Quick Qml)` before using Qt macros.
- Use `qt_standard_project_setup()` for sane defaults (AUTOMOC, AUTORCC, C++17).
- `qt_add_executable` + `qt_add_qml_module` on the **same target** is the simplest pattern for small apps; split into separate library targets for larger projects.
- List all C++ types exposed to QML under `SOURCES`; the macros handle `moc` automatically.
- Use `NO_CACHEGEN` in development/debug builds to speed up incremental compilation.
- Always declare `IMPORTS` in modules that will be statically linked; omitting it causes runtime failures on embedded / mobile targets.
- Replace all `qmlRegisterType<>()`, `qmlRegisterSingletonType<>()`, etc. calls with the corresponding `QML_*` macros — this removes runtime ordering issues and enables compile-time type checking via `qmllint`.

---

*Document generated for Qt 6.5+ / CMake 3.21+.*  
*Topic 71 of the Qt Programming Series.*