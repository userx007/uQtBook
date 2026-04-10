# 23. Context Properties & QQmlContext

**Classic approach** — `setContextProperty()` with a complete working example: a `Backend` QObject exposing a `Q_PROPERTY` and `Q_INVOKABLE`, injected into QML by name from `main.cpp`.

**How QQmlContext works** — ASCII diagram of the context as a named symbol table, the difference between individual named properties and `setContextObject()`, and how child contexts form a resolution hierarchy.

**Deprecation rationale** — Four concrete problems explained with ASCII annotation: no compile-time type info, invisible dependencies, order-sensitivity, and lack of composability.

**Modern Qt 6 approach** — `QML_ELEMENT` for instantiable types, `QML_SINGLETON` for application-wide services, the `create()` factory pattern, and `qmlRegisterSingletonInstance()` for injecting an already-constructed C++ object.

**Migration guide** — A complete before/after code pair showing the same feature set expressed in both styles, plus a structured list of what improves and why.

**Advanced patterns** — Dynamic context anti-pattern, exposing C++ enums via `Q_ENUM`, and replacing singletons with mocks for unit testing.

**Summary** — ASCII box summarising the tradeoffs, migration steps, and the narrow cases where `setContextProperty()` is still acceptable.


## Table of Contents

1. [Introduction](#introduction)
2. [Architecture Overview](#architecture-overview)
3. [The Classic Approach: setContextProperty()](#the-classic-approach-setcontextproperty)
4. [How QQmlContext Works](#how-qqmlcontext-works)
5. [Exposing C++ Objects to QML](#exposing-c-objects-to-qml)
6. [Exposing Simple Values](#exposing-simple-values)
7. [Context Hierarchy](#context-hierarchy)
8. [Deprecation in Qt 6](#deprecation-in-qt-6)
9. [The Modern Approach: QML_ELEMENT Singletons](#the-modern-approach-qml_element-singletons)
10. [Migration Guide](#migration-guide)
11. [Comparison Table](#comparison-table)
12. [Advanced Patterns](#advanced-patterns)
13. [Summary](#summary)

---

## Introduction

In Qt/QML applications, the C++ backend and the QML frontend live in different worlds.
QML is a declarative language with its own runtime, while C++ is the imperative engine
behind it. To connect the two, Qt provides a context system: **QQmlContext** and its
`setContextProperty()` method.

This mechanism allows C++ objects, values, and models to be "injected" into the QML
engine so that QML files can reference them by name — without any import statement.
While powerful and widely used in Qt 5 applications, this approach has significant
drawbacks that led to its **soft deprecation** in Qt 6. The modern replacement is
the **QML_ELEMENT / QML_SINGLETON** registration system.

This chapter covers both approaches thoroughly: the classic `setContextProperty()`
pattern, why it was deprecated, and how to migrate cleanly to the Qt 6-preferred method.

---

## Architecture Overview

```
+---------------------------------------------------------------+
|                      Qt Application                           |
|                                                               |
|   C++ Layer                      QML Layer                    |
|  +-----------------+            +--------------------+        |
|  |  QObject-based  |            |   QML Engine       |        |
|  |  C++ Objects    |            |  +------------+    |        |
|  |                 |            |  | Root       |    |        |
|  |  - MyBackend    |            |  | Context    |    |        |
|  |  - DataModel    |  inject    |  |            |    |        |
|  |  - AppSettings  +----------->+  | "backend"  |    |        |
|  |                 | via        |  | "model"    |    |        |
|  +-----------------+ context    |  | "settings" |    |        |
|                       property  |  +-----+------+    |        |
|                                 |        |           |        |
|                                 |  +-----v------+    |        |
|                                 |  | main.qml   |    |        |
|                                 |  |            |    |        |
|                                 |  | backend.doX|    |        |
|                                 |  | model.data |    |        |
|                                 |  +------------+    |        |
|                                 +--------------------+        |
+---------------------------------------------------------------+
```

The **QQmlContext** is the bridge. It holds a set of named properties that QML files
can resolve at runtime. Every QML engine has a **root context** accessible via
`engine.rootContext()`.

---

## The Classic Approach: setContextProperty()

### Basic Usage

The simplest use of `setContextProperty()` injects a named value or object into the
root context of the QML engine. The QML file can then refer to the injected name
as if it were a globally declared identifier.

```cpp
// main.cpp  —  Qt 5 / early Qt 6 style
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "backend.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Create the C++ object
    Backend backend;

    // Inject it into QML under the name "backend"
    engine.rootContext()->setContextProperty("backend", &backend);

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true
    width: 640
    height: 480

    Button {
        text: "Click Me"
        // 'backend' resolved from context — no import needed
        onClicked: backend.performAction()
    }

    Text {
        // Reading a property from the injected object
        text: backend.statusMessage
    }
}
```

### The Backend C++ Class

For this to work, the C++ class must inherit from `QObject` and expose its API
via `Q_PROPERTY` and `Q_INVOKABLE` (or slots).

```cpp
// backend.h
#pragma once
#include <QObject>
#include <QString>

class Backend : public QObject
{
    Q_OBJECT

    // Q_PROPERTY exposes read/write/notify to QML
    Q_PROPERTY(QString statusMessage
               READ statusMessage
               WRITE setStatusMessage
               NOTIFY statusMessageChanged)

public:
    explicit Backend(QObject *parent = nullptr);

    QString statusMessage() const;
    void setStatusMessage(const QString &msg);

    // Q_INVOKABLE makes the method callable from QML
    Q_INVOKABLE void performAction();

signals:
    void statusMessageChanged();

private:
    QString m_statusMessage;
};
```

```cpp
// backend.cpp
#include "backend.h"
#include <QDebug>

Backend::Backend(QObject *parent)
    : QObject(parent)
    , m_statusMessage("Ready")
{}

QString Backend::statusMessage() const
{
    return m_statusMessage;
}

void Backend::setStatusMessage(const QString &msg)
{
    if (m_statusMessage != msg) {
        m_statusMessage = msg;
        emit statusMessageChanged();   // triggers QML binding update
    }
}

void Backend::performAction()
{
    qDebug() << "Action triggered from QML!";
    setStatusMessage("Action performed!");
}
```

---

## How QQmlContext Works

### The Context Object

`QQmlContext` is essentially a symbol table. Each context has:

- A **parent context** (forming a hierarchy).
- A **context object** (a QObject whose properties become context properties).
- A set of **named properties** added via `setContextProperty()`.

```
+--------------------------------------------+
|  QQmlContext (root)                        |
|                                            |
|  Named Properties:                         |
|  +------------------+-----------------+    |
|  | Name             | Value / Object  |    |
|  +------------------+-----------------+    |
|  | "backend"        | Backend*        |    |
|  | "appVersion"     | "2.0.1"         |    |
|  | "itemModel"      | MyListModel*    |    |
|  +------------------+-----------------+    |
|                                            |
|  Context Object: (optional QObject*)       |
|  -> all Q_PROPERTYs become context props   |
+--------------------------------------------+
         ^
         | parent
+--------------------------------------------+
|  QQmlContext (child / component context)   |
|  Created automatically per component       |
+--------------------------------------------+
```

### Context Object vs. Named Properties

There are two ways to put things into a context:

```cpp
// Method 1: Named individual property
context->setContextProperty("myName", someQObject);

// Method 2: Set a context object — ALL its Q_PROPERTYs become accessible
context->setContextObject(someQObject);
// Now QML can access someQObject->foo() as just "foo"
```

Method 2 is less common but useful when an object acts as a "settings bundle."

---

## Exposing C++ Objects to QML

### List Models

A very common use case is injecting a `QAbstractListModel` subclass:

```cpp
// filelistmodel.h
#pragma once
#include <QAbstractListModel>
#include <QStringList>

class FileListModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles { NameRole = Qt::UserRole + 1, SizeRole };

    explicit FileListModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void loadDirectory(const QString &path);

private:
    struct FileEntry { QString name; qint64 size; };
    QVector<FileEntry> m_entries;
};
```

```cpp
// main.cpp — injecting the model
FileListModel model;
model.loadDirectory(QDir::homePath());
engine.rootContext()->setContextProperty("fileModel", &model);
```

```qml
// filelist.qml
ListView {
    model: fileModel        // resolved from context
    delegate: Row {
        Text { text: name } // "name" role from roleNames()
        Text { text: size }
    }
}
```

### Injecting Multiple Objects

```cpp
// main.cpp
AppSettings  settings;
UserSession  session;
NetworkManager net;
FileListModel  files;

auto *ctx = engine.rootContext();
ctx->setContextProperty("appSettings",  &settings);
ctx->setContextProperty("userSession",  &session);
ctx->setContextProperty("network",      &net);
ctx->setContextProperty("fileModel",    &files);

engine.load(QUrl("qrc:/main.qml"));
```

---

## Exposing Simple Values

`setContextProperty()` also accepts plain `QVariant` values — not just QObjects.

```cpp
engine.rootContext()->setContextProperty("appVersion",  QString("2.0.1"));
engine.rootContext()->setContextProperty("maxItems",    QVariant(100));
engine.rootContext()->setContextProperty("debugMode",   QVariant(true));
engine.rootContext()->setContextProperty("primaryColor",QColor("#3498db"));
```

```qml
Text {
    text: "Version: " + appVersion   // uses "appVersion" context property
    color: primaryColor
    visible: debugMode
}
```

> **Note:** Values set this way are **not live-bound**. If you call `setContextProperty()`
> again after the engine has loaded, QML will update — but this is expensive and not
> recommended for frequently-changing data. Use `Q_PROPERTY` + signals for reactive updates.

---

## Context Hierarchy

Every QML component that is created (via `Component`, `Loader`, `ListView` delegates,
etc.) gets its own child context. Name resolution walks the context chain upward.

```
Root Context  (engine.rootContext())
    |
    +-- "backend"  -> Backend*
    +-- "model"    -> MyModel*
    |
    +-- Component Context (for main.qml)
    |       |
    |       +-- Component Context (for MyDelegate.qml)
    |               |
    |               +-- "index"     (auto-injected by ListView)
    |               +-- "modelData" (auto-injected by ListView)
    |
    +-- Component Context (for SettingsPage.qml)
```

This hierarchy means that a child context can **shadow** a name from the parent.
This is a source of subtle bugs: if a delegate accidentally uses a name that also
exists in the root context with different semantics, resolution may not behave
as expected.

---

## Deprecation in Qt 6

### Why It Was Deprecated

Qt 6 introduced the **Qt Quick Compiler** and stronger emphasis on **type safety** and
**ahead-of-time (AOT) compilation** of QML. The `setContextProperty()` approach
conflicts with these goals in several ways:

```
Problem 1: No Type Information at Compile Time
----------------------------------------------
engine.rootContext()->setContextProperty("backend", &myObj);

  The QML compiler cannot know:
  - What type "backend" is
  - What properties/methods it has
  - Whether "backend.doSomething()" is valid
  => All checks deferred to runtime => no AOT optimization possible

Problem 2: Invisible Dependencies
-----------------------------------
main.qml uses "backend", "model", "settings"
  BUT:
  - There is no import statement
  - There is no declaration in the QML file
  - The names are "magic strings" set elsewhere in C++
  => Refactoring is fragile; rename in C++ silently breaks QML

Problem 3: Dynamic & Order-Sensitive
--------------------------------------
// This CRASHES if called AFTER engine.load():
engine.load(url);
engine.rootContext()->setContextProperty("backend", &obj); // Too late!

// Must be called BEFORE load — but compiler cannot enforce this

Problem 4: Not Compositional
-------------------------------
A reusable QML component cannot declare what context properties it needs.
A library component using "appSettings" forces any consumer to inject
that exact name — tight coupling with no interface contract.
```

### Formal Deprecation Status

In Qt 6.x, `setContextProperty()` is **not removed** but is marked with
`QT_DEPRECATED_SINCE(6, 4)` when `QT_DISABLE_DEPRECATED_BEFORE` is set
appropriately. The Qt documentation actively recommends migrating away from it.

---

## The Modern Approach: QML_ELEMENT Singletons

Qt 6 provides two registration macros that allow C++ types to be used in QML
via normal `import` statements, with full type information available at compile time.

### QML_ELEMENT — For Instantiable Types

```cpp
// counter.h  —  Qt 6 modern style
#pragma once
#include <QObject>
#include <QtQml/qqml.h>   // for QML_ELEMENT

class Counter : public QObject
{
    Q_OBJECT
    QML_ELEMENT             // registers this type for QML under module

    Q_PROPERTY(int value READ value WRITE setValue NOTIFY valueChanged)

public:
    explicit Counter(QObject *parent = nullptr);
    int value() const;
    void setValue(int v);
    Q_INVOKABLE void increment();
    Q_INVOKABLE void reset();

signals:
    void valueChanged();

private:
    int m_value = 0;
};
```

```cpp
// counter.cpp
#include "counter.h"

Counter::Counter(QObject *parent) : QObject(parent) {}
int Counter::value() const { return m_value; }

void Counter::setValue(int v) {
    if (m_value != v) { m_value = v; emit valueChanged(); }
}

void Counter::increment() { setValue(m_value + 1); }
void Counter::reset()     { setValue(0); }
```

```cmake
# CMakeLists.txt — Qt 6
qt_add_qml_module(myapp
    URI     com.example.myapp
    VERSION 1.0
    QML_FILES main.qml
    SOURCES   counter.h counter.cpp
)
```

```qml
// main.qml — import the module, use the type normally
import QtQuick 2.15
import com.example.myapp 1.0   // <-- explicit, type-safe import

Counter {
    id: counter
    onValueChanged: console.log("Count:", value)
}

Button {
    text: "Count: " + counter.value
    onClicked: counter.increment()
}
```

### QML_SINGLETON — For Application-Wide Services

For objects that should exist only once (like a settings object or a session manager),
use `QML_SINGLETON`. The engine will create and manage exactly one instance.

```cpp
// appsettings.h
#pragma once
#include <QObject>
#include <QtQml/qqml.h>

class AppSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON               // only one instance exists

    Q_PROPERTY(QString theme  READ theme  WRITE setTheme  NOTIFY themeChanged)
    Q_PROPERTY(int     fontSize READ fontSize WRITE setFontSize NOTIFY fontSizeChanged)
    Q_PROPERTY(bool    darkMode READ darkMode WRITE setDarkMode NOTIFY darkModeChanged)

public:
    // Singleton factory — called by the QML engine
    static AppSettings *create(QQmlEngine *engine, QJSEngine *scriptEngine)
    {
        Q_UNUSED(engine)
        Q_UNUSED(scriptEngine)
        static AppSettings instance;
        return &instance;
    }

    QString theme()    const { return m_theme; }
    int     fontSize() const { return m_fontSize; }
    bool    darkMode() const { return m_darkMode; }

    void setTheme(const QString &t)  { if(m_theme != t)   { m_theme=t;    emit themeChanged();    } }
    void setFontSize(int s)          { if(m_fontSize != s){ m_fontSize=s;  emit fontSizeChanged(); } }
    void setDarkMode(bool d)         { if(m_darkMode != d){ m_darkMode=d;  emit darkModeChanged(); } }

signals:
    void themeChanged();
    void fontSizeChanged();
    void darkModeChanged();

private:
    AppSettings() = default;
    QString m_theme    = "default";
    int     m_fontSize = 14;
    bool    m_darkMode = false;
};
```

```qml
// settingspage.qml
import com.example.myapp 1.0   // explicit import — compiler knows the type

Rectangle {
    color: AppSettings.darkMode ? "#1a1a2e" : "#ffffff"

    Column {
        Text {
            text: "Font size: " + AppSettings.fontSize
            font.pixelSize: AppSettings.fontSize
        }
        Switch {
            checked: AppSettings.darkMode
            onCheckedChanged: AppSettings.darkMode = checked
        }
    }
}
```

> Note: Because `AppSettings` is a singleton, QML accesses it by **type name** directly
> (not via an `id`). This is similar to how `Qt` global object works in QML.

### Providing an Existing C++ Instance as a Singleton

Sometimes you need the singleton to be a specific C++ object — perhaps one created
with constructor arguments or owned by the C++ side. Use `qmlRegisterSingletonInstance()`:

```cpp
// main.cpp  —  providing an existing instance
#include <QQmlApplicationEngine>
#include <QtQml>
#include "appsettings.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Create and configure the C++ object normally
    AppSettings settings;
    settings.setTheme("blue");
    settings.setFontSize(16);

    // Register the existing instance as a QML singleton
    qmlRegisterSingletonInstance("com.example.myapp", 1, 0,
                                 "AppSettings", &settings);

    engine.load(QUrl("qrc:/main.qml"));
    return app.exec();
}
```

```qml
// any QML file in the module
import com.example.myapp 1.0

Text {
    text: AppSettings.theme    // accesses the C++ instance
}
```

---

## Migration Guide

### Step-by-Step: setContextProperty → QML_SINGLETON

Below is a side-by-side migration of a typical application.

#### Before (Qt 5 / setContextProperty style)

```cpp
// --- C++ side (BEFORE) ---
// backend.h: plain QObject, no QML registration macros

// main.cpp
Backend    backend;
UserModel  userModel;
AppConfig  config;

engine.rootContext()->setContextProperty("backend",   &backend);
engine.rootContext()->setContextProperty("userModel", &userModel);
engine.rootContext()->setContextProperty("config",    &config);
engine.load(url);
```

```qml
// --- QML side (BEFORE) ---
// No imports for these — "magic" names appear from nowhere
Rectangle {
    color: config.primaryColor   // "config" from context
    ListView {
        model: userModel         // "userModel" from context
        delegate: Text {
            text: name
            onClicked: backend.selectUser(userId)
        }
    }
}
```

#### After (Qt 6 / QML_ELEMENT + QML_SINGLETON style)

```cpp
// --- C++ side (AFTER) ---

// backend.h
class Backend : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // ... same properties and methods ...
    static Backend *create(QQmlEngine*, QJSEngine*) {
        static Backend inst;
        return &inst;
    }
};

// usermodel.h
class UserModel : public QAbstractListModel {
    Q_OBJECT
    QML_ELEMENT           // instantiable — not a singleton
    // ... same implementation ...
};

// appconfig.h
class AppConfig : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    static AppConfig *create(QQmlEngine*, QJSEngine*) {
        static AppConfig inst;
        return &inst;
    }
};

// main.cpp — no context property calls needed
int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    engine.load(QUrl("qrc:/main.qml"));  // clean!
    return app.exec();
}
```

```qml
// --- QML side (AFTER) ---
import com.example.myapp 1.0   // explicit, one import covers all types

Rectangle {
    color: AppConfig.primaryColor   // type name, not magic string

    UserModel { id: userModel }     // instantiated in QML

    ListView {
        model: userModel
        delegate: Text {
            text: name
            onClicked: Backend.selectUser(userId)
        }
    }
}
```

### What Changes and Why It Is Better

```
BEFORE (setContextProperty)          AFTER (QML_SINGLETON)
------------------------------------  ------------------------------------
Magic string "backend" in C++         Type name Backend in QML — refactor-safe
No QML import needed (invisible)       Explicit import — self-documenting
Runtime name resolution                Compile-time type resolution
No AOT possible for these symbols      Full AOT compilation support
Must call before engine.load()         No ordering constraint
Context injection order matters        Independent of load order
Hard to test QML in isolation          QML components are self-contained
```

---

## Comparison Table

| Feature                         | setContextProperty()     | QML_SINGLETON            |
|---------------------------------|--------------------------|--------------------------|
| Qt version introduced           | Qt 4                     | Qt 5.15 / Qt 6           |
| Deprecation status              | Soft-deprecated Qt 6.4+  | Recommended              |
| Import required in QML          | No (magic string)        | Yes (explicit)           |
| Type information at compile time| No                       | Yes                      |
| AOT compilation support         | No                       | Yes                      |
| CMake integration               | Manual                   | qt_add_qml_module()      |
| Multiple instances possible     | Yes (different names)    | No (by design)           |
| Context hierarchy / shadowing   | Yes (risk of bugs)       | Not applicable           |
| Tooling (qmlls, Qt Creator)     | Limited                  | Full IDE support         |
| Boilerplate                     | Low                      | Moderate                 |

---

## Advanced Patterns

### Dynamic Context Properties (Anti-Pattern to Avoid)

Some code bases change context properties dynamically at runtime. This works
but is strongly discouraged:

```cpp
// --- DO NOT DO THIS in new code ---
// Updating a context property after load forces all QML bindings
// that depend on it to be re-evaluated.
void MyController::switchUser(User *newUser)
{
    // This re-evaluates every QML binding that touches "currentUser"
    engine->rootContext()->setContextProperty("currentUser", newUser);
}
```

The correct approach: expose a `Q_PROPERTY` on a stable singleton, and change
the property value, letting the normal `NOTIFY` signal propagate the update:

```cpp
// --- Correct approach ---
// AppSession is a QML_SINGLETON with Q_PROPERTY currentUser
void AppSession::switchUser(User *newUser)
{
    setCurrentUser(newUser);   // triggers currentUserChanged signal
}                               // QML bindings update automatically
```

### Exposing C++ Enums to QML

In Qt 6, registering an enum from a QObject subclass is clean with `QML_ELEMENT`:

```cpp
// status.h
class Status : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Status is an enum-only type")

public:
    enum Value {
        Idle,
        Loading,
        Ready,
        Error
    };
    Q_ENUM(Value)   // Exposes the enum to the QML type system
};
```

```qml
import com.example.myapp 1.0

Text {
    // Access enum values by type name
    color: appBackend.status === Status.Error ? "red" : "black"
    text:  appBackend.status === Status.Loading ? "Loading..." : "Done"
}
```

### Unit Testing QML with Registered Singletons

The QML_SINGLETON approach allows proper unit testing because dependencies
are declared rather than injected from outside:

```cpp
// test_main.cpp  —  replacing a singleton for testing
#include <QtTest>
#include <QQmlEngine>
#include "mockbackend.h"   // test double

class MyQmlTest : public QObject
{
    Q_OBJECT
private slots:
    void testButtonClick()
    {
        QQmlEngine engine;
        // Replace the real singleton with a mock for testing
        qmlRegisterSingletonInstance<Backend>(
            "com.example.myapp", 1, 0,
            "Backend",
            new MockBackend());

        QQmlComponent component(&engine, "qrc:/MainView.qml");
        auto *root = component.create();
        QVERIFY(root != nullptr);
        // ... interact and assert ...
    }
};
```

---

## Summary

```
+----------------------------------------------------------+
|            CONTEXT PROPERTIES — KEY TAKEAWAYS            |
+----------------------------------------------------------+
|                                                          |
|  CLASSIC WAY (Qt 4/5):                                   |
|  engine.rootContext()->setContextProperty("name", obj)   |
|                                                          |
|    + Simple, few lines of setup                          |
|    + Works with any QObject                              |
|    - Magic string names — invisible to QML tooling       |
|    - No compile-time type checking                       |
|    - Blocks AOT/QML compiler optimization                |
|    - Must be called before engine.load()                 |
|    - Soft-deprecated in Qt 6.4+                          |
|                                                          |
+----------------------------------------------------------+
|                                                          |
|  MODERN WAY (Qt 6):                                      |
|  QML_ELEMENT + QML_SINGLETON + qt_add_qml_module()       |
|                                                          |
|    + Explicit imports — self-documenting                 |
|    + Full type information for AOT compilation           |
|    + IDE autocomplete and qmlls support                  |
|    + No ordering constraint with engine.load()           |
|    + Better testability                                  |
|    - More boilerplate (CMakeLists, header macros)        |
|    - Requires Qt 5.15+ for full macro support            |
|                                                          |
+----------------------------------------------------------+
|                                                          |
|  MIGRATION PATH:                                         |
|                                                          |
|  1. Add QML_ELEMENT and QML_SINGLETON to the class       |
|  2. Add static create() factory method                   |
|  3. Register URI in qt_add_qml_module() in CMake         |
|  4. Replace context property calls in main.cpp           |
|  5. Add explicit import to each QML file                 |
|  6. Replace magic-string usage with type names           |
|                                                          |
|  KEEP setContextProperty() ONLY FOR:                     |
|  - Legacy Qt 5 codebases not yet migrated                |
|  - Rapid prototyping where AOT does not matter           |
|  - Third-party QObject types you cannot modify           |
|                                                          |
+----------------------------------------------------------+
```

The shift from `setContextProperty()` to `QML_SINGLETON` represents a broader
philosophical change in Qt 6: moving from **dynamic, stringly-typed glue** toward
**static, type-safe contracts** between C++ and QML. While the migration requires
more upfront setup, the payoff is better tooling, faster compilation, safer
refactoring, and a codebase that is easier to reason about as it grows.

---

*Qt Version Reference: Qt 5.15 / Qt 6.x — QML_ELEMENT, QML_SINGLETON, qt_add_qml_module()*