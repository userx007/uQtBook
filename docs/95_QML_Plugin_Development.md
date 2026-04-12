# 95. QML Plugin Development

- **Architecture Overview** — ASCII diagram showing how QML engine → qmldir → plugin → type registry → C++ objects all connect.
- **Project Structure** — directory layout for a real plugin package.
- **QQmlExtensionPlugin** — `plugin.h` / `plugin.cpp` with `Q_PLUGIN_METADATA` and all four registration variants (`qmlRegisterType`, `qmlRegisterSingletonType`, `qmlRegisterUncreatableType`, `qmlRegisterTypeNotAvailable`).
- **C++ Types** — full `MyButton` (custom `QQuickItem` with scene graph painting and mouse handling), `MySlider`, and `MyEnums` (enum carrier).
- **qmldir** — annotated manifest with a field reference table in ASCII.
- **Versioned Type Exports** — how to register the same type name at multiple minor versions, an ASCII resolution diagram, and version selection rules.
- **Building as a Shared Library** — both CMake (`qt_add_qml_module`) and qmake (`TEMPLATE = lib, CONFIG += plugin`) build files.
- **Advanced Topics** — `QML_SINGLETON`, `plugins.qmltypes` generation, lazy/conditional registration, and Qt 6 resource-embedded plugins.
- **Summary** — ASCII quick-reference checklists for what to build, how the engine finds the plugin, and the versioning rules.

---

## Table of Contents

1. [Introduction](#introduction)
2. [Architecture Overview](#architecture-overview)
3. [Project Structure](#project-structure)
4. [Creating a QQmlExtensionPlugin](#creating-a-qqmlextensionplugin)
5. [Implementing registerTypes()](#implementing-registertypes)
6. [The qmldir File](#the-qmldir-file)
7. [Versioned Type Exports](#versioned-type-exports)
8. [Building as a Shared Library](#building-as-a-shared-library)
9. [Advanced Topics](#advanced-topics)
10. [Summary](#summary)

---

## Introduction

A **QML Plugin** is a shared library (`.so` / `.dll` / `.dylib`) that exposes C++ types, singletons, or
JavaScript utilities to the QML engine at runtime. This mechanism allows C++ developers to package
reusable components so that QML authors can consume them with a simple `import` statement—without
linking against the plugin at compile time.

Key benefits:

- **Decoupling**: QML files import a module by name; the plugin is discovered dynamically.
- **Versioning**: Multiple versions of the same module can coexist.
- **Reusability**: A plugin can be shipped as a standalone package and reused across projects.
- **Encapsulation**: Internal C++ implementation details are hidden behind a clean QML API.

---

## Architecture Overview

```
  QML File
  ========
  import com.example.widgets 1.0
  
  MyButton { ... }
       |
       | (import resolution)
       v
  +---------------------------+
  |   QML Engine              |
  |  (QQmlEngine)             |
  +---------------------------+
       |
       | reads
       v
  +---------------------------+
  |   qmldir                  |  <-- module descriptor
  |  (text manifest)          |
  +---------------------------+
       |
       | loads shared library
       v
  +---------------------------+
  |   Plugin (.so / .dll)     |
  |  QQmlExtensionPlugin      |
  +---------------------------+
       |
       | calls registerTypes()
       v
  +---------------------------+
  |  QML Type Registry        |
  |  qmlRegisterType<T>(...)  |
  +---------------------------+
       |
       | instantiates
       v
  +---------------------------+
  |  C++ Objects (QObject)    |
  |  MyButton, MySlider, etc. |
  +---------------------------+
```

---

## Project Structure

A typical plugin project looks like this:

```
mywidgets/
|-- mywidgets.pro          (or CMakeLists.txt)
|-- plugin.h
|-- plugin.cpp
|-- mybutton.h
|-- mybutton.cpp
|-- myslider.h
|-- myslider.cpp
|-- qmldir                 (module manifest)
`-- imports/
    `-- com/
        `-- example/
            `-- widgets/
                |-- qmldir
                `-- libmywidgets.so  (built output)
```

---

## Creating a QQmlExtensionPlugin

### plugin.h

```cpp
#pragma once

#include <QQmlExtensionPlugin>

// Every QML plugin must subclass QQmlExtensionPlugin
// and implement the registerTypes() pure virtual method.
class MyWidgetsPlugin : public QQmlExtensionPlugin
{
    Q_OBJECT

    // This macro is MANDATORY. It tells Qt's plugin loader
    // the interface ID this plugin implements.
    Q_PLUGIN_METADATA(IID QQmlExtensionInterface_iid)

public:
    // Called once by the QML engine when the module is first imported.
    void registerTypes(const char *uri) override;
};
```

### plugin.cpp

```cpp
#include "plugin.h"
#include "mybutton.h"
#include "myslider.h"
#include "myiconprovider.h"

#include <QQmlEngine>
#include <QtQml>

void MyWidgetsPlugin::registerTypes(const char *uri)
{
    // uri == "com.example.widgets" (matches qmldir)
    // Register concrete instantiable types
    qmlRegisterType<MyButton>(uri, 1, 0, "MyButton");
    qmlRegisterType<MySlider>(uri, 1, 0, "MySlider");

    // Register a singleton (application-wide service)
    qmlRegisterSingletonType<MyIconProvider>(
        uri, 1, 0, "IconProvider",
        [](QQmlEngine *engine, QJSEngine *scriptEngine) -> QObject * {
            Q_UNUSED(engine)
            Q_UNUSED(scriptEngine)
            // Ownership transferred to QML engine
            return new MyIconProvider();
        }
    );

    // Register an uncreatable type (used only as a property type / enum carrier)
    qmlRegisterUncreatableType<MyEnums>(
        uri, 1, 0, "MyEnums",
        QStringLiteral("MyEnums is an enum namespace, not creatable")
    );
}
```

---

## Implementing registerTypes()

### The C++ Types Being Registered

#### mybutton.h

```cpp
#pragma once

#include <QQuickItem>
#include <QString>

class MyButton : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT  // Qt 5.15+: alternative to manual qmlRegisterType

    // Q_PROPERTY exposes members to QML
    Q_PROPERTY(QString label READ label WRITE setLabel NOTIFY labelChanged)
    Q_PROPERTY(bool    pressed READ pressed NOTIFY pressedChanged)

public:
    explicit MyButton(QQuickItem *parent = nullptr);

    QString label()  const { return m_label;   }
    bool    pressed() const { return m_pressed; }

    void setLabel(const QString &label);

signals:
    void labelChanged();
    void pressedChanged();
    void clicked();          // QML can connect: onClicked: { ... }

protected:
    // Paint the button via the scene graph
    QSGNode *updatePaintNode(QSGNode *oldNode,
                             UpdatePaintNodeData *data) override;

    void mousePressEvent(QMouseEvent   *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    QString m_label;
    bool    m_pressed = false;
};
```

#### mybutton.cpp

```cpp
#include "mybutton.h"

#include <QSGRectangleNode>
#include <QSGSimpleTextureNode>
#include <QMouseEvent>

MyButton::MyButton(QQuickItem *parent)
    : QQuickItem(parent)
{
    // Must opt-in to receiving input events
    setAcceptedMouseButtons(Qt::LeftButton);
    setFlag(ItemHasContents, true);
}

void MyButton::setLabel(const QString &label)
{
    if (m_label == label)
        return;
    m_label = label;
    emit labelChanged();
    update(); // trigger repaint
}

QSGNode *MyButton::updatePaintNode(QSGNode *oldNode,
                                   UpdatePaintNodeData * /*data*/)
{
    QSGRectangleNode *node = static_cast<QSGRectangleNode *>(oldNode);
    if (!node)
        node = window()->createRectangleNode();

    node->setRect(boundingRect());
    node->setColor(m_pressed ? QColor("#0055AA") : QColor("#0077CC"));
    return node;
}

void MyButton::mousePressEvent(QMouseEvent *event)
{
    m_pressed = true;
    emit pressedChanged();
    update();
    event->accept();
}

void MyButton::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_pressed && boundingRect().contains(event->position())) {
        emit clicked();
    }
    m_pressed = false;
    emit pressedChanged();
    update();
    event->accept();
}
```

#### myslider.h

```cpp
#pragma once

#include <QQuickItem>

class MySlider : public QQuickItem
{
    Q_OBJECT

    Q_PROPERTY(double value    READ value    WRITE setValue    NOTIFY valueChanged)
    Q_PROPERTY(double from     READ from     WRITE setFrom     NOTIFY fromChanged)
    Q_PROPERTY(double to       READ to       WRITE setTo       NOTIFY toChanged)
    Q_PROPERTY(double stepSize READ stepSize WRITE setStepSize NOTIFY stepSizeChanged)

public:
    explicit MySlider(QQuickItem *parent = nullptr);

    double value()    const { return m_value;    }
    double from()     const { return m_from;     }
    double to()       const { return m_to;       }
    double stepSize() const { return m_stepSize; }

    void setValue(double v);
    void setFrom(double v)     { m_from     = v; emit fromChanged();     }
    void setTo(double v)       { m_to       = v; emit toChanged();       }
    void setStepSize(double v) { m_stepSize = v; emit stepSizeChanged(); }

signals:
    void valueChanged(double value);
    void fromChanged();
    void toChanged();
    void stepSizeChanged();
    void moved();

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode,
                             UpdatePaintNodeData *data) override;
    void mouseMoveEvent(QMouseEvent *event) override;

private:
    double m_value    = 0.0;
    double m_from     = 0.0;
    double m_to       = 1.0;
    double m_stepSize = 0.01;
};
```

#### myenums.h  (uncreatable enum carrier)

```cpp
#pragma once

#include <QObject>
#include <QtQml/qqml.h>

// An uncreatable type used solely to expose enums to QML.
// In QML: MyEnums.AlignLeft, MyEnums.AlignCenter, etc.
class MyEnums : public QObject
{
    Q_OBJECT
    QML_UNCREATABLE("MyEnums is an enum namespace only")

public:
    enum Alignment {
        AlignLeft   = 0,
        AlignCenter = 1,
        AlignRight  = 2
    };
    Q_ENUM(Alignment)

    enum ButtonStyle {
        Flat      = 0,
        Raised    = 1,
        Outlined  = 2
    };
    Q_ENUM(ButtonStyle)
};
```

---

## The qmldir File

The `qmldir` file is a plain-text manifest that tells the QML engine everything it needs to know
about the module: its name, which plugin to load, which QML files it provides, and what versions
are available.

```
# qmldir — module manifest for com.example.widgets
# Syntax: keyword  arguments

# Module identifier (must match the import statement)
module com.example.widgets

# The shared library to load (without lib prefix or extension)
plugin mywidgets

# Optional: C++ class name that implements QQmlExtensionPlugin
# Speeds up loading on some platforms by skipping symbol search
classname MyWidgetsPlugin

# Prefer loading from the same directory as this qmldir
# (avoids system-wide plugin path scanning)
prefer :/com/example/widgets/

# --- Pure-QML components bundled with the module ---
# Format:  TypeName  MajorVersion.MinorVersion  FileName.qml
MyCard       1.0  MyCard.qml
MyDialog     1.0  MyDialog.qml
MyDialog     1.1  MyDialogV11.qml   # updated implementation for 1.1

# --- Type aliases (renamed type) ---
# MyButton is registered in C++; no QML file needed here

# --- Design-mode hints (Qt Design Studio) ---
designersupported

# --- Dependencies ---
# Force loading of another module before this one
depends QtQuick 2.15
```

### qmldir field reference

```
+----------------------+------------------------------------------+
| Field                | Meaning                                  |
+----------------------+------------------------------------------+
| module <uri>         | Canonical module name                    |
| plugin <name>        | Shared library filename (no lib/ .so)    |
| classname <Class>    | QQmlExtensionPlugin subclass name        |
| prefer <path>        | Preferred search path for the plugin     |
| TypeName V.v File    | Pure-QML type registration               |
| singleton T V.v File | QML singleton component                  |
| internal T File      | QML file not exposed as public type      |
| depends M V.v        | Module dependency                        |
| designersupported    | Enables Qt Design Studio support         |
+----------------------+------------------------------------------+
```

---

## Versioned Type Exports

Qt's type versioning lets a plugin evolve its API while keeping older QML files working.

### Registering multiple versions in C++

```cpp
void MyWidgetsPlugin::registerTypes(const char *uri)
{
    // ── Version 1.0 ────────────────────────────────────────────
    qmlRegisterType<MyButton>(uri, 1, 0, "MyButton");
    qmlRegisterType<MySlider>(uri, 1, 0, "MySlider");

    // ── Version 1.1 ────────────────────────────────────────────
    // MyButtonV11 adds an 'icon' property
    qmlRegisterType<MyButtonV11>(uri, 1, 1, "MyButton"); // same QML name!
    qmlRegisterType<MySlider>   (uri, 1, 1, "MySlider"); // unchanged, re-registered

    // ── Version 2.0 ────────────────────────────────────────────
    qmlRegisterType<MyButtonV2>(uri, 2, 0, "MyButton"); // breaking change
    qmlRegisterType<MySliderV2>(uri, 2, 0, "MySlider");

    // Register an enum type for both major versions
    qmlRegisterUncreatableType<MyEnums>(uri, 1, 0, "MyEnums", "enum only");
    qmlRegisterUncreatableType<MyEnums>(uri, 2, 0, "MyEnums", "enum only");
}
```

### Version resolution at import time

```
  QML: import com.example.widgets 1.1
                                  ^
                              requested

  Engine resolution:
  ┌──────────────────────────────────────────────────────┐
  │  Registered types for uri "com.example.widgets"      │
  │                                                      │
  │  MyButton  1.0  ->  MyButton    (original)           │
  │  MyButton  1.1  ->  MyButtonV11 (extended)  <── used │
  │  MySlider  1.0  ->  MySlider                         │
  │  MySlider  1.1  ->  MySlider    (re-registered) <─── │
  │  MyButton  2.0  ->  MyButtonV2  (not used)           │
  └──────────────────────────────────────────────────────┘

  Rule: For import X.Y, the engine picks the highest
        registered minor <= Y within the same major.
```

### Enforcing a minimum version with qmlRegisterTypeNotAvailable

```cpp
// Block a type from being used in a specific version range
// with an informative error message.
qmlRegisterTypeNotAvailable(
    uri, 2, 0, "MyLegacyWidget",
    "MyLegacyWidget was removed in 2.0. Use MyModernWidget instead."
);
```

### Version-aware QML component (MyCard.qml)

```qml
// MyCard.qml — exported as version 1.0
import QtQuick 2.15
import com.example.widgets 1.0

Rectangle {
    id: root
    property alias label: btn.label

    width: 200; height: 80
    radius: 8
    color: "#F5F5F5"
    border.color: "#CCCCCC"

    MyButton {
        id: btn
        anchors.centerIn: parent
        width: parent.width - 20
        height: 40
    }
}
```

---

## Building as a Shared Library

### CMakeLists.txt (Qt 6 / CMake — recommended)

```cmake
cmake_minimum_required(VERSION 3.16)
project(mywidgets VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Quick Qml)

# ── Define the plugin target ────────────────────────────────────
qt_add_qml_module(mywidgets
    URI       com.example.widgets
    VERSION   1.0
    PLUGIN_TARGET mywidgets          # produces libmywidgets.so

    # C++ sources
    SOURCES
        plugin.h
        plugin.cpp
        mybutton.h
        mybutton.cpp
        myslider.h
        myslider.cpp
        myenums.h

    # Pure-QML files bundled into the module
    QML_FILES
        MyCard.qml
        MyDialog.qml

    # Resource prefix (for Qt resource system)
    RESOURCE_PREFIX "/com/example/widgets"
)

target_link_libraries(mywidgets
    PRIVATE
        Qt6::Quick
        Qt6::Qml
)

# ── Installation ────────────────────────────────────────────────
install(TARGETS mywidgets
    LIBRARY DESTINATION qml/com/example/widgets
)
install(FILES qmldir
    DESTINATION qml/com/example/widgets
)
```

### mywidgets.pro (qmake — Qt 5 / legacy)

```qmake
TEMPLATE = lib
CONFIG  += qt plugin c++17
QT      += quick qml

TARGET   = mywidgets
VERSION  = 1.0.0

HEADERS += \
    plugin.h       \
    mybutton.h     \
    myslider.h     \
    myenums.h

SOURCES += \
    plugin.cpp     \
    mybutton.cpp   \
    myslider.cpp

# Destination inside the QML import path
# e.g. /usr/lib/qt5/qml/com/example/widgets/
uri   = com.example.widgets
DESTPATH = $$[QT_INSTALL_QML]/$$replace(uri, \., /)

target.path         = $$DESTPATH
qmlfiles.files      = qmldir MyCard.qml MyDialog.qml
qmlfiles.path       = $$DESTPATH
INSTALLS           += target qmlfiles

# Generate the qmldir automatically (optional, manual is safer)
# qmltypes.commands = $$[QT_INSTALL_BINS]/qmlplugindump \
#                     com.example.widgets 1.0 . > plugins.qmltypes
```

---

## Advanced Topics

### Registering a Singleton with QML_SINGLETON (Qt 5.15+)

```cpp
// appconfig.h — modern singleton using Qt 5.15 annotations
#pragma once

#include <QObject>
#include <QString>
#include <QtQml/qqml.h>

class AppConfig : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString serverUrl READ serverUrl CONSTANT)
    Q_PROPERTY(int     timeout   READ timeout   CONSTANT)

public:
    static AppConfig *create(QQmlEngine *, QJSEngine *)
    {
        // Heap-allocate; engine takes ownership
        return new AppConfig();
    }

    QString serverUrl() const { return QStringLiteral("https://api.example.com"); }
    int     timeout()   const { return 5000; }
};
```

### Providing Type Information (plugins.qmltypes)

Generating a `plugins.qmltypes` file enables IDE auto-completion and Qt Design Studio support.

```bash
# Run after building the plugin:
qmlplugindump -nonrelocatable com.example.widgets 1.0 \
    /path/to/import/root > plugins.qmltypes
```

Then reference it in qmldir:

```
typeinfo plugins.qmltypes
```

### Lazy / Conditional Type Registration

```cpp
void MyWidgetsPlugin::registerTypes(const char *uri)
{
    // Register a type only when hardware supports it
    if (QOpenGLContext::openGLModuleType() == QOpenGLContext::LibGL) {
        qmlRegisterType<MyGLWidget>(uri, 1, 0, "MyGLWidget");
    } else {
        qmlRegisterTypeNotAvailable(
            uri, 1, 0, "MyGLWidget",
            "MyGLWidget requires an OpenGL desktop context."
        );
    }
}
```

### Using the Plugin from QML

After installing the plugin into the QML import path:

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Window 2.15
import com.example.widgets 1.1   // request version 1.1

Window {
    visible: true
    width: 400; height: 300
    title: "Plugin Demo"

    Column {
        anchors.centerIn: parent
        spacing: 16

        MyButton {
            width: 200; height: 50
            label: "Click Me"
            onClicked: console.log("button clicked!")
        }

        MySlider {
            width: 200
            from: 0; to: 100; value: 50
            onMoved: console.log("value:", value)
        }

        MyCard {
            label: "Card Component"
        }
    }
}
```

### Embedding the Plugin in Qt Resources (static / Qt 6 style)

```cpp
// main.cpp — for applications that ship the plugin embedded
#include <QGuiApplication>
#include <QQmlApplicationEngine>

// This function is generated by qt_add_qml_module() and
// pre-registers all types so no filesystem lookup is needed.
#include "mywidgets_plugin.h"   // generated header

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // No addImportPath() needed; types are compiled in.
    QQmlApplicationEngine engine;
    engine.loadFromModule("MyApp", "Main");
    return app.exec();
}
```

---

## Summary

```
  QML PLUGIN DEVELOPMENT — QUICK REFERENCE
  =========================================

  WHAT YOU BUILD:
  ┌───────────────────────────────────────────────────────────────┐
  │  plugin.h / plugin.cpp                                        │
  │    └─ QQmlExtensionPlugin subclass                            │
  │       └─ void registerTypes(const char *uri) override         │
  │            └─ qmlRegisterType<T>(uri, major, minor, "Name")   │
  │            └─ qmlRegisterSingletonType<T>(uri, ...)           │
  │            └─ qmlRegisterUncreatableType<T>(uri, ...)         │
  │                                                               │
  │  C++ types (QObject / QQuickItem subclasses)                  │
  │    └─ Q_PROPERTY  (exposes data to QML)                       │
  │    └─ Q_INVOKABLE (exposes methods to QML)                    │
  │    └─ signals     (QML onSignal: handlers)                    │
  │                                                               │
  │  qmldir  (text manifest)                                      │
  │    └─ module uri, plugin name, QML file list, versions        │
  │                                                               │
  │  Build system (CMake / qmake)                                 │
  │    └─ TEMPLATE=lib, CONFIG+=plugin (qmake)                    │
  │    └─ qt_add_qml_module()        (CMake / Qt 6)               │
  └───────────────────────────────────────────────────────────────┘

  HOW THE ENGINE FINDS IT:
  ┌───────────────────────────────────────────────────────────────┐
  │  1. import com.example.widgets 1.0  (QML file)                │
  │  2. Engine searches QML import paths                          │
  │     └─ QQmlEngine::addImportPath("/path/to/qml")              │
  │     └─ QML_IMPORT_PATH env variable                           │
  │     └─ Default: <Qt>/qml/                                     │
  │  3. Engine reads qmldir in com/example/widgets/               │
  │  4. Engine loads libmywidgets.so                              │
  │  5. Engine calls registerTypes("com.example.widgets")         │
  │  6. Types are available in QML                                │
  └───────────────────────────────────────────────────────────────┘

  VERSIONING RULES:
  ┌───────────────────────────────────────────────────────────────┐
  │  import M 1.0 → uses highest registered minor <= 0 in v1      │
  │  import M 1.1 → uses highest registered minor <= 1 in v1      │
  │  import M 2.0 → uses v2 registrations (independent)           │
  │  Same type name can be registered at multiple minor versions  │
  │  Use qmlRegisterTypeNotAvailable() to block obsolete types    │
  └───────────────────────────────────────────────────────────────┘

  CHECKLIST:
  [ ] QQmlExtensionPlugin subclass with Q_PLUGIN_METADATA macro
  [ ] registerTypes() registers all types with correct uri
  [ ] qmldir: module, plugin, classname, QML file entries
  [ ] Build as SHARED lib, install to QML import path
  [ ] Generate plugins.qmltypes for IDE support (optional)
  [ ] Re-register unchanged types at new minor versions
  [ ] Test with both qmlscene and your application
```

QML plugin development is the cornerstone of reusable Qt component libraries. By subclassing
`QQmlExtensionPlugin`, implementing `registerTypes()`, and pairing the shared library with a
`qmldir` manifest, you give the QML engine everything it needs to discover, load, and instantiate
your C++ types dynamically. Version-aware registration ensures that older QML files continue to
work as your library evolves, while `qmlRegisterTypeNotAvailable()` lets you communicate breaking
changes clearly. CMake's `qt_add_qml_module()` command (Qt 6) automates much of the boilerplate,
making it the preferred approach for new projects.