Now let me create the detailed markdown document:The document covers all the major pillars of the topic across 8 sections:

**Inline JS** — binding expressions, inline functions, and the critical binding-vs-assignment distinction, with an ASCII diagram showing how a broken binding can never recover.

**External `.js` library files** — stateful vs. stateless modules, the effect of `.pragma library` on shared bytecode, and how to list `.js` files in CMake resources.

**`pragma Singleton`** — all three flavours: QML singleton (`.qml` with `pragma Singleton`), JS singleton (`.js` with both pragmas), and C++ singleton (`QML_SINGLETON` macro with a factory method). Each includes the `qmldir` wiring and usage example.

**`import as`** — namespace aliasing for modules and `.js` files side by side, showing exactly how to avoid name collisions and how C++ modules fit in.

**QML-managed vs JS-managed memory** — the two-domain ASCII diagram, the ownership transfer problem with `QQmlEngine::setObjectOwnership()`, a safe dynamic-object management pattern, and a checklist of rules.

**C++↔JS interop** — `Q_INVOKABLE`, `QJSValue` callbacks, returning lists, `QJSEngine` for pure JS evaluation, calling QML functions from C++ via `invokeMethod`, and a full C++↔JS type conversion table.

**Pitfalls** — broken bindings, heavy computation in bindings, `.pragma library` requirements, and signal/slot connections from JS.

# 15. JavaScript Integration in QML

---

## Table of Contents

1. [Overview](#overview)
2. [Inline JavaScript in QML](#1-inline-javascript-in-qml)
3. [External JavaScript Library Files](#2-external-javascript-library-files)
4. [pragma Singleton](#3-pragma-singleton)
5. [import as — Namespace Aliasing](#4-import-as--namespace-aliasing)
6. [QML-Managed vs JS-Managed Memory](#5-qml-managed-vs-js-managed-memory)
7. [Exposing C++ to QML/JS](#6-exposing-c-to-qmljs)
8. [Calling JS from C++](#7-calling-js-from-c)
9. [Common Pitfalls and Best Practices](#8-common-pitfalls-and-best-practices)
10. [Summary](#summary)

---

## Overview

Qt's QML language is a declarative UI language that is tightly coupled with JavaScript (ECMAScript 5.1, with some ES6+ additions). JavaScript serves as the *imperative glue* between QML's declarative structure and the application's business logic. Understanding how JavaScript integrates into QML—and where its boundaries lie—is essential for building maintainable, performant Qt applications.

```
  ┌─────────────────────────────────────────────────────────────┐
  │                    Qt Application Stack                      │
  │                                                             │
  │  ┌───────────────────────────────────────────────────────┐  │
  │  │                    QML Layer                          │  │
  │  │   ┌──────────────┐    ┌────────────────────────────┐  │  │
  │  │   │  Declarative │    │   JavaScript (Imperative)  │  │  │
  │  │   │  Properties  │◄──►│   Inline / .js files       │  │  │
  │  │   │  Bindings    │    │   Singletons / Namespaces   │  │  │
  │  │   └──────────────┘    └────────────────────────────┘  │  │
  │  └────────────────────────┬──────────────────────────────┘  │
  │                           │  QML/C++ boundary               │
  │  ┌────────────────────────▼──────────────────────────────┐  │
  │  │               C++ / Qt Backend Layer                   │  │
  │  │   QObject subclasses, Q_PROPERTY, Q_INVOKABLE          │  │
  │  │   QQmlEngine, QQmlContext, QJSEngine                   │  │
  │  └───────────────────────────────────────────────────────┘  │
  └─────────────────────────────────────────────────────────────┘
```

JavaScript in QML can appear in three main forms:

- **Inline** — small expressions and function bodies directly inside `.qml` files
- **Library files** — shared `.js` files imported into QML components
- **Singleton JS modules** — stateful modules shared across the whole application

---

## 1. Inline JavaScript in QML

### 1.1 Property Binding Expressions

The simplest and most common use of JavaScript in QML is a binding expression — a JS expression that automatically re-evaluates whenever any of its dependencies change.

```qml
// main.qml
import QtQuick 2.15

Rectangle {
    id: root
    width: 400
    height: 300

    // Binding: height is always half of width
    property real aspectRatio: width / height      // pure JS expression

    // Conditional binding
    color: mouseArea.containsMouse ? "#3daee9" : "#232629"

    Text {
        // Multi-dependency binding: re-evaluates when width OR font changes
        text: "Area = " + (root.width * root.height).toFixed(0)
        anchors.centerIn: parent
    }

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        hoverEnabled: true

        // Inline JS in signal handler
        onClicked: {
            var newW = root.width === 400 ? 600 : 400;
            root.width = newW;
            console.log("Width changed to", newW);
        }
    }
}
```

### 1.2 Inline Functions

Functions defined directly inside a QML component become methods of that component's object.

```qml
// Counter.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    id: root

    property int count: 0
    property int step: 1

    // Inline JS function — becomes a method of this QML object
    function increment() {
        count += step;
    }

    function reset() {
        count = 0;
    }

    function formatCount(n) {
        // JS can use standard ECMAScript features
        return n.toString().padStart(4, '0');
    }

    Column {
        spacing: 8
        anchors.centerIn: parent

        Text {
            text: "Count: " + root.formatCount(root.count)
            font.pixelSize: 24
        }

        Row {
            spacing: 8
            Button { text: "+"; onClicked: root.increment() }
            Button { text: "Reset"; onClicked: root.reset() }
        }
    }
}
```

### 1.3 Binding vs. Assignment — A Critical Distinction

```
  Binding                         Assignment
  ───────────────────────         ───────────────────────
  x: someOtherProperty * 2        onClicked: x = 42

  • Reactive: auto-updates        • One-shot: static value
  • QML engine tracks deps        • DESTROYS the binding!
  • Declarative style             • Imperative style

  ⚠️  Writing to a bound property from JS breaks the binding permanently.
      Use intermediate properties or Binding{} objects to avoid this.
```

**C++ side — understanding how bindings compile:**

```cpp
// The QML engine compiles binding expressions into QV4 bytecode.
// From C++ you can inspect/set properties, but you must be careful
// not to break JS bindings by calling setProperty() directly.

#include <QQmlEngine>
#include <QQmlComponent>
#include <QQmlProperty>

void inspectBinding()
{
    QQmlEngine engine;
    QQmlComponent component(&engine);
    component.setData(R"(
        import QtQuick 2.15
        Rectangle {
            id: r
            width: 200
            height: width / 2   // binding
        }
    )", QUrl());

    QObject *obj = component.create();

    // Reading a property — safe, does not break binding
    QQmlProperty prop(obj, "height");
    qDebug() << "height:" << prop.read();   // 100

    // Writing via QQmlProperty DOES break the binding on "height":
    // prop.write(50);  // binding is now gone!

    // To avoid breaking bindings, use Q_INVOKABLE methods instead
    delete obj;
}
```

---

## 2. External JavaScript Library Files

### 2.1 Basic Import

Large or reusable logic should live in `.js` files, not scattered across QML files.

```
  Project layout:
  ┌── qml/
  │   ├── main.qml
  │   ├── MathUtils.js        ← shared library
  │   ├── Formatter.js        ← shared library
  │   └── components/
  │       └── Chart.qml
```

```javascript
// MathUtils.js
// .pragma library is NOT used here — this is a stateful module (per-component instance)

function clamp(value, min, max) {
    return Math.min(Math.max(value, min), max);
}

function lerp(a, b, t) {
    return a + (b - a) * t;
}

function isPrime(n) {
    if (n < 2) return false;
    for (var i = 2; i <= Math.sqrt(n); i++) {
        if (n % i === 0) return false;
    }
    return true;
}
```

```qml
// main.qml
import QtQuick 2.15
import "MathUtils.js" as MathUtils    // import with namespace alias

Rectangle {
    width: 400; height: 200

    property real rawValue: 1.75

    Text {
        // Call the imported JS function
        text: "Clamped: " + MathUtils.clamp(rawValue, 0.0, 1.0).toFixed(3)
        anchors.centerIn: parent
    }

    Component.onCompleted: {
        // JS library functions available in any handler
        console.log("lerp(0,100,0.3):", MathUtils.lerp(0, 100, 0.3));
        console.log("isPrime(97):", MathUtils.isPrime(97));
    }
}
```

### 2.2 Stateful vs. Stateless Library Files

```
  Without .pragma library (default — stateful):
  ┌──────────────────────────────────────────────────────────────┐
  │  ComponentA.qml         ComponentB.qml                       │
  │  import "Lib.js"        import "Lib.js"                      │
  │                                                              │
  │  Each import gets its OWN copy of Lib.js's state.            │
  │  Variables defined in Lib.js are NOT shared.                 │
  └──────────────────────────────────────────────────────────────┘

  With .pragma library (stateless, shared bytecode):
  ┌──────────────────────────────────────────────────────────────┐
  │  ComponentA.qml         ComponentB.qml                       │
  │  import "Lib.js"        import "Lib.js"                      │
  │           │                   │                              │
  │           └────────┬──────────┘                              │
  │                    ▼                                         │
  │             Single compiled module                           │
  │             (no mutable module-level state allowed)          │
  └──────────────────────────────────────────────────────────────┘
```

```javascript
// Formatter.js  — stateless utility library
.pragma library   // ← marks this as a shared, stateless module

// ALLOWED: pure functions, no module-level mutable state
function formatCurrency(amount, symbol) {
    symbol = symbol || "€";
    return symbol + amount.toFixed(2).replace(/\B(?=(\d{3})+(?!\d))/g, ",");
}

function formatDuration(seconds) {
    var h = Math.floor(seconds / 3600);
    var m = Math.floor((seconds % 3600) / 60);
    var s = seconds % 60;
    return [h, m, s].map(function(v){ return v < 10 ? "0"+v : v; }).join(":");
}

// NOT ALLOWED with .pragma library:
// var _cache = {};   // mutable module-level state → runtime error
```

**C++ project setup — ensuring .js files are deployed:**

```cpp
// In your CMakeLists.txt, .js files must be listed as QML resources:

// CMakeLists.txt
/*
qt_add_qml_module(myapp
    URI MyApp
    VERSION 1.0
    QML_FILES
        qml/main.qml
        qml/components/Chart.qml
    RESOURCES                        # <-- JS files go here
        qml/MathUtils.js
        qml/Formatter.js
)
*/

// Alternatively, using Qt resource system (.qrc):
/*
<RCC>
  <qresource prefix="/qml">
    <file>main.qml</file>
    <file>MathUtils.js</file>
    <file>Formatter.js</file>
  </qresource>
</RCC>
*/
```

---

## 3. `pragma Singleton`

### 3.1 What Is a QML Singleton?

A **singleton** in QML is a component (QML or JS) that has exactly one shared instance across the entire application. This is the preferred mechanism for application-wide state, constants, and services.

```
  Without Singleton:
  ┌─────────┐   ┌─────────┐   ┌─────────┐
  │ Page A  │   │ Page B  │   │ Page C  │
  │ Settings│   │ Settings│   │ Settings│  ← 3 separate instances,
  │ {x:10} │   │ {x:10} │   │ {x:10} │     no shared state
  └─────────┘   └─────────┘   └─────────┘

  With pragma Singleton:
  ┌─────────┐   ┌─────────┐   ┌─────────┐
  │ Page A  │   │ Page B  │   │ Page C  │
  └────┬────┘   └────┬────┘   └────┬────┘
       │              │              │
       └──────────────┼──────────────┘
                      ▼
              ┌───────────────┐
              │  Settings     │  ← ONE shared instance
              │  singleton    │     all pages see same state
              └───────────────┘
```

### 3.2 QML Singleton (`.qml` with `pragma Singleton`)

```qml
// AppSettings.qml — must be registered in qmldir
pragma Singleton
import QtQuick 2.15

QtObject {
    // Application-wide constants
    readonly property color primaryColor:   "#3daee9"
    readonly property color secondaryColor: "#232629"
    readonly property color accentColor:    "#27ae60"
    readonly property int   baseFontSize:   14
    readonly property int   borderRadius:   6

    // Mutable application state
    property bool darkMode: true
    property string currentUser: ""
    property int sessionTimeout: 1800   // seconds

    function toggleDarkMode() {
        darkMode = !darkMode;
    }
}
```

```
// qmldir — required registration file (same directory as AppSettings.qml)
module MyApp
singleton AppSettings 1.0 AppSettings.qml
```

```qml
// AnyPage.qml — using the singleton
import QtQuick 2.15
import MyApp 1.0    // imports the module that contains AppSettings

Rectangle {
    color: AppSettings.darkMode ? AppSettings.secondaryColor
                                 : "white"

    Text {
        text: "User: " + AppSettings.currentUser
        font.pixelSize: AppSettings.baseFontSize
        color: AppSettings.primaryColor
    }

    MouseArea {
        anchors.fill: parent
        onClicked: AppSettings.toggleDarkMode()   // affects ALL components
    }
}
```

### 3.3 JavaScript Singleton (`.js` with `pragma Singleton`)

```javascript
// AppState.js — JS-based singleton
.pragma library
.pragma singleton    // must come AFTER .pragma library

// Module-level state IS allowed in a JS singleton
// (the singleton pragma grants the one-instance guarantee)
var _history   = [];
var _bookmarks = {};

function pushHistory(url) {
    _history.push({ url: url, timestamp: new Date().getTime() });
    if (_history.length > 100) _history.shift();
}

function getHistory() {
    return _history.slice();   // return a copy
}

function addBookmark(id, data) {
    _bookmarks[id] = data;
}

function getBookmark(id) {
    return _bookmarks[id] || null;
}

function clearAll() {
    _history   = [];
    _bookmarks = {};
}
```

```qml
// Usage anywhere in the app
import "AppState.js" as AppState

Button {
    text: "Go"
    onClicked: {
        AppState.pushHistory("qrc:/qml/Page2.qml");
        console.log("History length:", AppState.getHistory().length);
    }
}
```

### 3.4 C++ Singleton Registration

```cpp
// AppConfig.h — C++ singleton exposed to QML
#pragma once
#include <QObject>
#include <QColor>
#include <QtQml/qqml.h>

class AppConfig : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON                        // Qt 6 macro — registers as QML singleton

    Q_PROPERTY(QString apiEndpoint READ apiEndpoint CONSTANT)
    Q_PROPERTY(int     maxRetries   READ maxRetries   CONSTANT)
    Q_PROPERTY(QColor  brandColor   READ brandColor   CONSTANT)

public:
    // Qt 6 singleton factory — QML engine calls this
    static AppConfig *create(QQmlEngine *engine, QJSEngine *scriptEngine)
    {
        Q_UNUSED(engine)
        Q_UNUSED(scriptEngine)
        // Could load from QSettings, environment variables, etc.
        static AppConfig instance;
        return &instance;
    }

    QString apiEndpoint() const { return m_apiEndpoint; }
    int     maxRetries()  const { return m_maxRetries;  }
    QColor  brandColor()  const { return m_brandColor;  }

    Q_INVOKABLE QString buildUrl(const QString &path) const {
        return m_apiEndpoint + path;
    }

private:
    explicit AppConfig(QObject *parent = nullptr)
        : QObject(parent)
        , m_apiEndpoint("https://api.example.com")
        , m_maxRetries(3)
        , m_brandColor("#3daee9")
    {}

    QString m_apiEndpoint;
    int     m_maxRetries;
    QColor  m_brandColor;
};
```

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "AppConfig.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Qt 6: QML_SINGLETON + QML_ELEMENT handles registration automatically
    // Qt 5 alternative (manual registration):
    // qmlRegisterSingletonType<AppConfig>("MyApp", 1, 0, "AppConfig",
    //     [](QQmlEngine*, QJSEngine*) -> QObject* {
    //         return new AppConfig();
    //     });

    engine.loadFromModule("MyApp", "Main");
    return app.exec();
}
```

```qml
// Usage of the C++ singleton in QML
import MyApp   // module declared in CMakeLists via qt_add_qml_module

Button {
    text: "Fetch Data"
    onClicked: {
        var url = AppConfig.buildUrl("/v1/users");
        console.log("Calling:", url);
        console.log("Max retries:", AppConfig.maxRetries);
    }
}
```

---

## 4. `import as` — Namespace Aliasing

### 4.1 Why Use Namespaces?

Without namespaces, importing multiple QML modules or JS files can cause name collisions. The `import ... as Alias` syntax creates an explicit namespace.

```
  Without alias:                   With alias:
  ──────────────────────           ──────────────────────────
  import "Utils.js"                import "Utils.js" as Utils
  import "StringUtils.js"          import "StringUtils.js" as Str

  clamp(...)      ← ambiguous!     Utils.clamp(...)    ← unambiguous
                                   Str.clamp(...)      ← unambiguous
```

### 4.2 Module Aliasing

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15 as Controls   // alias the controls module
import QtQuick.Layouts 1.15  as Layouts    // alias the layouts module
import MyApp.Backend 1.0     as Backend    // alias custom C++ module

Controls.ApplicationWindow {
    id: root
    width: 800; height: 600
    title: "Namespace Demo"
    visible: true

    Layouts.ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16

        Controls.Label {
            text: "Hello from Controls"
        }

        Controls.Button {
            text: "Do Backend Work"
            onClicked: Backend.DataService.fetchAll()
        }
    }
}
```

### 4.3 JS File Aliasing

```javascript
// geometry.js
.pragma library

function circleArea(r)  { return Math.PI * r * r; }
function rectArea(w, h) { return w * h; }
function triangleArea(b, h) { return 0.5 * b * h; }
```

```javascript
// statistics.js
.pragma library

function mean(arr) {
    return arr.reduce(function(a, b){ return a + b; }, 0) / arr.length;
}
function variance(arr) {
    var m = mean(arr);
    return mean(arr.map(function(x){ return (x - m) * (x - m); }));
}
```

```qml
// Dashboard.qml
import QtQuick 2.15
import "geometry.js"   as Geo    // both imported safely under different names
import "statistics.js" as Stats

Item {
    Component.onCompleted: {
        var data = [3, 7, 5, 12, 9, 4, 8];

        // No ambiguity — clear namespacing
        console.log("Circle area (r=5):", Geo.circleArea(5).toFixed(2));
        console.log("Data mean:",         Stats.mean(data).toFixed(2));
        console.log("Data variance:",     Stats.variance(data).toFixed(2));
    }
}
```

### 4.4 Selective Aliasing with C++ Modules

```cpp
// NetworkService.h
#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QtQml/qqml.h>

class NetworkService : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

public:
    static NetworkService *create(QQmlEngine*, QJSEngine*) {
        static NetworkService inst;
        return &inst;
    }

    Q_INVOKABLE void get(const QString &url);
    Q_INVOKABLE void post(const QString &url, const QVariantMap &payload);

signals:
    void responseReceived(int statusCode, const QVariant &data);
    void errorOccurred(const QString &message);

private:
    explicit NetworkService(QObject *p = nullptr) : QObject(p) {}
    QNetworkAccessManager m_nam{this};
};
```

```qml
// A page that uses the aliased C++ singleton
import QtQuick 2.15
import MyApp.Network 1.0 as Net   // explicit namespace for the Network module

Item {
    Component.onCompleted: {
        Net.NetworkService.responseReceived.connect(function(code, data) {
            console.log("HTTP", code, JSON.stringify(data));
        });
        Net.NetworkService.get("https://api.example.com/status");
    }
}
```

---

## 5. QML-Managed vs JS-Managed Memory

This is the most subtle and error-prone aspect of JavaScript integration in QML. Understanding the two garbage collection domains is critical.

### 5.1 Two Memory Worlds

```
  ┌─────────────────────────────────────────────────────────────┐
  │                    QML / C++ World                          │
  │                                                             │
  │  QObject hierarchy — deterministic ownership                │
  │                                                             │
  │   QQmlEngine (root owner)                                   │
  │       │                                                     │
  │       ├── Rectangle (parent owns child)                     │
  │       │       ├── Text                                      │
  │       │       └── MouseArea                                 │
  │       └── MyModel : QObject                                 │
  │                                                             │
  │  Lifetime: destroyed when parent is destroyed               │
  │  OR when QML component goes out of scope                    │
  └──────────────────────────────┬──────────────────────────────┘
                                 │  JS can hold references across
                                 │  this boundary — DANGER ZONE
  ┌──────────────────────────────▼──────────────────────────────┐
  │                JavaScript / V4 World                        │
  │                                                             │
  │  Plain JS objects — GC-managed, non-deterministic           │
  │                                                             │
  │   var obj = { x: 1, y: 2 }                                 │
  │   var arr = [1, 2, 3]                                       │
  │   var fn  = function() { ... }                              │
  │                                                             │
  │  Lifetime: collected when no more JS references exist       │
  └─────────────────────────────────────────────────────────────┘
```

### 5.2 QML Objects Created in JavaScript

```qml
// DynamicObjects.qml
import QtQuick 2.15

Item {
    id: root

    // ── PATTERN 1: createObject() — parent-owned, QML-managed ──
    // The created object is owned by the QML engine via its parent.
    // It will be destroyed when the parent is destroyed, OR explicitly.

    function createManaged() {
        var component = Qt.createComponent("Box.qml");
        if (component.status === Component.Ready) {
            // parent: root — QML engine tracks this object
            var box = component.createObject(root, {
                x: Math.random() * 300,
                y: Math.random() * 200,
                color: "steelblue"
            });
            console.log("Created, parent:", box.parent);  // root Item
        }
    }

    // ── PATTERN 2: createQmlObject() — inline, parent-owned ──
    function createInline() {
        var obj = Qt.createQmlObject(
            'import QtQuick 2.15; Rectangle { width: 60; height: 60; color: "red" }',
            root,           // parent — required, determines lifetime
            "DynamicInline" // source URL for error reporting
        );
        // obj.destroy() to remove explicitly
        return obj;
    }

    // ── PATTERN 3: JS-managed object — NO QML parent ──
    // ⚠️  DANGEROUS: engine may GC this at any time once the
    //     JS variable goes out of scope, even if it's visible!
    function createOrphaned() {
        var component = Qt.createComponent("Box.qml");
        var box = component.createObject(null);  // null parent!

        // The JS engine now exclusively manages this object.
        // If 'box' goes out of scope, it may be garbage-collected
        // even while it's still rendering — causing crashes.
        return box;
    }
}
```

### 5.3 The Ownership Transfer Problem

```cpp
// C++ side: returning QObject* to QML — ownership rules
// -------------------------------------------------------

// ownership.h
#pragma once
#include <QObject>
#include <QVariant>
#include <QtQml/qqml.h>

class DataItem : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString name READ name WRITE setName NOTIFY nameChanged)
public:
    explicit DataItem(const QString &name, QObject *parent = nullptr)
        : QObject(parent), m_name(name) {}

    QString name() const { return m_name; }
    void setName(const QString &n) { if(m_name != n){ m_name = n; emit nameChanged(); } }

signals:
    void nameChanged();

private:
    QString m_name;
};

class ItemFactory : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    // ── Case 1: C++ retains ownership ──
    // Return raw pointer with no QML_UNCREATABLE — QML must NOT delete it.
    // The engine does NOT take ownership by default for Q_INVOKABLE returns.
    Q_INVOKABLE DataItem *createManaged() {
        auto *item = new DataItem("managed", this); // parent = this factory
        return item;  // QML gets a non-owning reference
    }

    // ── Case 2: Transfer ownership to QML ──
    // Set CppOwnership::JavaScriptOwnership so the JS GC manages lifetime.
    Q_INVOKABLE DataItem *createOwned() {
        auto *item = new DataItem("owned", nullptr); // NO parent
        // Tell QML engine: JS GC now owns this object
        QQmlEngine::setObjectOwnership(item, QQmlEngine::JavaScriptOwnership);
        return item;
    }

    // ── Case 3: Wrap in QVariant — safer for transfer ──
    Q_INVOKABLE QVariant createVariant() {
        auto *item = new DataItem("variant-wrapped", nullptr);
        QQmlEngine::setObjectOwnership(item, QQmlEngine::JavaScriptOwnership);
        return QVariant::fromValue(item);
    }
};
```

### 5.4 Ownership Rules — Quick Reference

```
  QQmlEngine::CppOwnership (default for objects WITH a C++ parent):
  ┌──────────────────────────────────────────────────────────────┐
  │ • C++ destructs the object (via parent hierarchy or manually) │
  │ • QML may hold a reference but must NOT delete it            │
  │ • Safe to return from C++ to QML if lifetime > QML scope     │
  └──────────────────────────────────────────────────────────────┘

  QQmlEngine::JavaScriptOwnership (GC-managed):
  ┌──────────────────────────────────────────────────────────────┐
  │ • JS garbage collector destroys the object                   │
  │ • Object must have NO C++ parent                             │
  │ • Destroyed when no more JS references exist                 │
  │ • Never store raw pointer on C++ side after transfer!        │
  └──────────────────────────────────────────────────────────────┘

  createObject(parent) — always give a parent:
  ┌──────────────────────────────────────────────────────────────┐
  │ • Returned object has QML/C++ parent → CppOwnership          │
  │ • Destroyed with parent, or via .destroy() explicitly        │
  │ • This is the SAFEST pattern for dynamic QML objects         │
  └──────────────────────────────────────────────────────────────┘
```

### 5.5 Avoiding the Dangling Reference Trap

```qml
// MemorySafe.qml — patterns for safe dynamic object management
import QtQuick 2.15

Item {
    id: root

    property var managedItems: []   // JS array holds references

    function addItem(color) {
        var component = Qt.createComponent("Box.qml");
        if (component.status !== Component.Ready) {
            console.error(component.errorString());
            return;
        }

        var item = component.createObject(root, { color: color });
        managedItems.push(item);   // keep JS reference alive
        managedItemsChanged();     // notify bindings (manual trigger)
        return item;
    }

    function removeItem(item) {
        var idx = managedItems.indexOf(item);
        if (idx >= 0) {
            managedItems.splice(idx, 1);
            managedItemsChanged();
            item.destroy();         // explicit destruction — do not rely on GC
        }
    }

    Component.onDestruction: {
        // Clean up all managed objects when this component is destroyed
        for (var i = 0; i < managedItems.length; i++) {
            managedItems[i].destroy();
        }
        managedItems = [];
    }
}
```

---

## 6. Exposing C++ to QML/JS

### 6.1 Q_INVOKABLE Methods and Q_PROPERTY

```cpp
// Calculator.h — full example of C++ ↔ QML/JS integration
#pragma once
#include <QObject>
#include <QVariantList>
#include <QJSValue>
#include <QtQml/qqml.h>

class Calculator : public QObject
{
    Q_OBJECT
    QML_ELEMENT   // auto-registration in Qt 6

    // Properties are readable/writable from JS
    Q_PROPERTY(double result   READ result   NOTIFY resultChanged)
    Q_PROPERTY(QString history READ history  NOTIFY historyChanged)

public:
    explicit Calculator(QObject *parent = nullptr) : QObject(parent) {}

    double  result()  const { return m_result;  }
    QString history() const { return m_history; }

    // Q_INVOKABLE — callable from QML and JS
    Q_INVOKABLE double add(double a, double b) {
        m_result = a + b;
        appendHistory(QString("%1 + %2 = %3").arg(a).arg(b).arg(m_result));
        emit resultChanged();
        return m_result;
    }

    Q_INVOKABLE double factorial(int n) {
        if (n < 0) return -1;
        double r = 1;
        for (int i = 2; i <= n; ++i) r *= i;
        return r;
    }

    // Accepting a JS callback function
    Q_INVOKABLE void computeAsync(double input, QJSValue callback) {
        // In a real app, this would run on a worker thread.
        // Here we simulate an async call.
        double result = input * input;   // simple computation
        if (callback.isCallable()) {
            callback.call(QJSValueList() << result);
        }
    }

    // Returning a list — automatically converted to JS Array
    Q_INVOKABLE QVariantList lastNResults(int n) const {
        QVariantList out;
        auto lines = m_history.split('\n', Qt::SkipEmptyParts);
        int start = qMax(0, lines.size() - n);
        for (int i = start; i < lines.size(); ++i)
            out << lines[i];
        return out;
    }

signals:
    void resultChanged();
    void historyChanged();

private:
    void appendHistory(const QString &entry) {
        m_history += entry + "\n";
        emit historyChanged();
    }

    double  m_result  = 0.0;
    QString m_history;
};
```

```qml
// Usage in QML
import QtQuick 2.15
import QtQuick.Controls 2.15
import MyApp   // module containing Calculator

ApplicationWindow {
    visible: true; width: 400; height: 300

    Calculator {
        id: calc
    }

    Column {
        anchors.centerIn: parent
        spacing: 12

        Text { text: "Result: " + calc.result.toFixed(4) }

        Button {
            text: "Add 3.14 + 2.71"
            onClicked: {
                var r = calc.add(3.14, 2.71);
                console.log("Got:", r);
            }
        }

        Button {
            text: "Async square of 7"
            onClicked: {
                // Pass a JS function as callback to C++
                calc.computeAsync(7, function(result) {
                    console.log("Async result:", result);
                });
            }
        }

        Button {
            text: "Show last 3"
            onClicked: {
                var history = calc.lastNResults(3);
                history.forEach(function(line) { console.log(line); });
            }
        }
    }
}
```

---

## 7. Calling JS from C++

### 7.1 QJSEngine for Pure JS Evaluation

```cpp
// jsengine_demo.cpp
#include <QJSEngine>
#include <QJSValue>
#include <QDebug>

void pureJSEvaluation()
{
    QJSEngine engine;

    // Evaluate a JS expression
    QJSValue result = engine.evaluate("2 + 2");
    qDebug() << "2+2 =" << result.toInt();   // 4

    // Define a function and call it
    engine.evaluate(R"(
        function greet(name) {
            return "Hello, " + name + "!";
        }
    )");

    QJSValue greetFn = engine.globalObject().property("greet");
    QJSValue greeting = greetFn.call(QJSValueList() << "World");
    qDebug() << greeting.toString();   // "Hello, World!"

    // Pass a C++ object into JS
    QJSValue jsObj = engine.newObject();
    jsObj.setProperty("x", 10);
    jsObj.setProperty("y", 20);
    engine.globalObject().setProperty("point", jsObj);

    QJSValue dist = engine.evaluate("Math.sqrt(point.x*point.x + point.y*point.y)");
    qDebug() << "distance:" << dist.toNumber();   // ~22.36
}
```

### 7.2 Calling QML-Defined JS Functions from C++

```cpp
// Calling JS functions defined in QML from C++

#include <QQmlEngine>
#include <QQmlComponent>
#include <QMetaObject>

void callQMLFunction()
{
    QQmlEngine engine;
    QQmlComponent component(&engine, QUrl("qrc:/qml/main.qml"));
    QObject *root = component.create();

    if (!root) {
        qWarning() << component.errorString();
        return;
    }

    // ── Method 1: QMetaObject::invokeMethod ──
    // Calls a Q_INVOKABLE or a QML function declared at root level
    QVariant returnVal;
    bool ok = QMetaObject::invokeMethod(
        root,
        "formatCount",           // function name in QML
        Qt::DirectConnection,
        Q_RETURN_ARG(QVariant, returnVal),
        Q_ARG(QVariant, 42)      // pass arguments
    );
    if (ok) qDebug() << "formatCount(42):" << returnVal.toString();

    // ── Method 2: QQmlProperty / evaluate via engine ──
    // Useful for one-off expressions in the context of a component
    QQmlContext *ctx = engine.rootContext();
    ctx->setContextProperty("myValue", 100);

    // Evaluate JS that references the QML object
    QJSValue jsRoot = engine.newQObject(root);
    engine.globalObject().setProperty("root", jsRoot);
    QJSValue r = engine.evaluate("root.formatCount(root.count)");
    qDebug() << "From engine.evaluate:" << r.toString();

    delete root;
}
```

### 7.3 Type Conversion Table

```
  C++ Type          ←→   JS / QML Type
  ──────────────────────────────────────────────────────────────
  bool                    boolean
  int, long, ...          number (integer)
  float, double           number (floating point)
  QString                 string
  QUrl                    string (URL form)
  QColor                  color  (e.g. "#rrggbb" or Qt.rgba())
  QDateTime               Date object
  QVariantList            Array
  QVariantMap             Object  { key: value, ... }
  QJSValue                any JS value (passthrough)
  QObject*                JS wrapper object (properties → props)
  Q_GADGET struct         value type — copied, not reference
  QVector<T>              Array (if T is a convertible type)
  nullptr / null pointer  null
  ──────────────────────────────────────────────────────────────

  ⚠️  QObject* returned to QML: ownership must be explicit.
  ⚠️  QVariantMap keys must be strings; nested maps are fine.
  ⚠️  QDateTime → JS Date: timezone may shift; use Qt.formatDate()
       for display to avoid surprises.
```

---

## 8. Common Pitfalls and Best Practices

### 8.1 Breaking Bindings Accidentally

```qml
// WRONG — assignment inside a handler destroys the binding
Rectangle {
    width: 200
    height: width / 2   // binding: height tracks width

    MouseArea {
        onClicked: parent.height = 50   // ← BINDING DESTROYED!
        // After this click, height will NEVER update with width again.
    }
}

// RIGHT — use a Binding object for conditional override
Rectangle {
    id: rect
    width: 200

    property bool fixedHeight: false

    Binding {
        target: rect
        property: "height"
        value: rect.width / 2
        when: !rect.fixedHeight   // binding only active when condition is true
    }

    MouseArea {
        onClicked: rect.fixedHeight = true   // disables binding without destroying it
    }
}
```

### 8.2 Avoid Heavy Computation in Bindings

```qml
// WRONG — expensive work runs every time ANY dependency changes
Text {
    text: expensiveSearch(model.items, searchField.text)  // called on every keystroke
}

// RIGHT — debounce or cache results
Item {
    property string cachedResult: ""
    property var searchTimer: Timer {
        interval: 300
        onTriggered: cachedResult = expensiveSearch(model.items, searchField.text)
    }

    Text { text: cachedResult }

    Connections {
        target: searchField
        function onTextChanged() { searchTimer.restart() }
    }
}
```

### 8.3 JS Object Lifetime — Checklist

```
  ┌────────────────────────────────────────────────────────────┐
  │          Dynamic Object Safety Checklist                   │
  │                                                            │
  │  ✓ Always provide a parent to createObject()               │
  │  ✓ Keep JS reference if you need the object to persist     │
  │  ✓ Call .destroy() explicitly rather than relying on GC    │
  │  ✓ Disconnect signals before destroying signal sources     │
  │  ✓ Use QQmlEngine::setObjectOwnership() when transferring  │
  │    QObject* from C++ to QML                                │
  │  ✗ Never store raw C++ pointer after JavaScriptOwnership   │
  │  ✗ Never use null parent for objects that must persist     │
  │  ✗ Never assume GC timing — it is non-deterministic        │
  └────────────────────────────────────────────────────────────┘
```

### 8.4 `.pragma library` — Rules

```
  .pragma library REQUIRES:
  ┌──────────────────────────────────────────────────────────────┐
  │  • No 'this' references at module level                      │
  │  • No Qt, qsTr(), or other QML-specific globals              │
  │  • No access to the importing component's properties         │
  │  • No mutable module-level state (unless also .pragma        │
  │    singleton)                                                │
  │  • Only pure ECMAScript and Qt.* static functions            │
  └──────────────────────────────────────────────────────────────┘

  Use .pragma library when:
    → Logic is pure/algorithmic (math, string formatting, parsing)
    → The same functions are used from many different components
    → You want the engine to share compiled bytecode (performance)

  Do NOT use .pragma library when:
    → The JS file needs access to the QML component's state
    → You need Qt.createComponent or similar QML globals
    → The file has module-level mutable variables (use singleton instead)
```

### 8.5 Signal/Slot Connections from JS

```qml
// Connecting signals from JavaScript
import QtQuick 2.15

Item {
    id: root

    signal dataReady(var payload)

    Component.onCompleted: {
        // ── Connecting a signal to a JS function ──
        root.dataReady.connect(function(payload) {
            console.log("Got data:", JSON.stringify(payload));
        });

        // ── Connecting to a named function (allows disconnection) ──
        function handler(payload) {
            console.log("Named handler:", payload.id);
        }
        root.dataReady.connect(handler);

        // ── Disconnect when done (avoid memory leaks) ──
        // root.dataReady.disconnect(handler);
    }

    Timer {
        interval: 1000
        running: true
        onTriggered: root.dataReady({ id: 42, value: "hello" })
    }
}
```

---

## Summary

JavaScript integration in QML operates on several interacting layers:

**Inline JS** is best kept small — binding expressions and short signal handlers. Longer logic should be factored out. Remember that assigning to a bound property from JS permanently destroys that binding unless a `Binding {}` object is used.

**External `.js` files** provide modularity. Mark pure utility files with `.pragma library` to enable shared bytecode compilation and prevent accidental state coupling. Stateful JS modules that should share data across the app need both `.pragma library` and `.pragma singleton`.

**`pragma Singleton`** (in both QML and JS) creates a single shared instance accessible from anywhere in the application. This is the idiomatic pattern for application-wide settings, state, and service objects. C++ singletons registered via `QML_SINGLETON` integrate seamlessly with the same mechanism.

**`import ... as Alias`** prevents name collisions when multiple modules or JS files export similarly named functions. It is especially valuable in large projects where dozens of modules may be in play.

**Memory management** is the most error-prone boundary. QML-managed objects (those with a QML parent) are destroyed deterministically with their parent. JS-managed objects (those created with `null` parent or transferred with `JavaScriptOwnership`) are governed by the V4 GC and may be collected at any time once no JS references remain. Always: give dynamic objects a parent; call `.destroy()` explicitly; never hold raw C++ pointers to GC-owned objects; and use `QQmlEngine::setObjectOwnership()` explicitly whenever a `QObject*` crosses the C++/QML boundary.

```
  ┌─────────────────────────────────────────────────────────────────┐
  │                 Concept Quick-Reference                         │
  │                                                                 │
  │  Inline JS          → small expressions, signal handlers        │
  │  .js library        → shared utility functions (stateless)      │
  │  .pragma library    → shared bytecode, no mutable module state  │
  │  .pragma singleton  → app-wide shared state module              │
  │  import X as Alias  → namespace isolation, collision prevention │
  │  QML-managed obj    → parent owns, deterministic lifetime       │
  │  JS-managed obj     → GC owns, non-deterministic lifetime       │
  │  QML_SINGLETON      → C++ singleton exposed to QML engine       │
  │  Q_INVOKABLE        → C++ method callable from JS/QML           │
  │  QJSEngine          → run JS outside the QML rendering tree     │
  └─────────────────────────────────────────────────────────────────┘
```

---

*Document: 15 — JavaScript Integration in QML | Qt QML Series*