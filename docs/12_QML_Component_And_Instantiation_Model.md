# 12. QML Component & Instantiation Model

| Section | What's covered |
|---|---|
| **Component{}** | Blueprint vs. instance distinction, lifecycle state machine, `createObject()` with initial properties, C++ `QQmlComponent` usage |
| **Loader{}** | `active`/`source`/`sourceComponent` API, page-switching, collapsible panels, `setSource()` with property injection |
| **Dynamic Creation** | Sync and async `Qt.createComponent()`, `incubateObject()` for large subtrees, correct `destroy()` pairing |
| **Lazy-Loading Patterns** | Four named patterns — Tab keep-alive, virtual list rows, plugin/module registry, progressive splash-screen chaining |
| **C++ Integration** | `QML_ELEMENT`/`QML_SINGLETON` registration, factory invokables, programmatic `QQuickItem` embedding, C++-driven `Loader` navigation |
| **Summary** | ASCII quick-reference table + six core principles |

---

## Table of Contents

1. [Overview](#overview)
2. [Component{}](#1-component)
3. [Loader{}](#2-loader)
4. [Dynamic Creation via Qt.createComponent() / createObject()](#3-dynamic-creation)
5. [Lazy-Loading Patterns for Large UIs](#4-lazy-loading-patterns-for-large-uis)
6. [C++ Integration & Backend Control](#5-c-integration--backend-control)
7. [Summary](#summary)

---

## Overview

QML's **Component & Instantiation Model** is the architectural backbone of every
non-trivial Qt/QML application. It separates the *definition* of a UI fragment
from the *act of placing it on screen*, giving developers fine-grained control
over memory allocation, startup time, and runtime behaviour.

```
 ┌──────────────────────────────────────────────────────────────────┐
 │                    QML Instantiation Landscape                   │
 │                                                                  │
 │   ┌─────────────┐    ┌──────────────┐    ┌────────────────────┐  │
 │   │ Component{} │    │   Loader {}  │    │ Qt.createComponent │  │
 │   │  (inline    │    │  (declarative│    │  createObject()    │  │
 │   │  blueprint) │    │   lazy load) │    │  (imperative/dyn.) │  │
 │   └──────┬──────┘    └──────┬───────┘    └────────┬───────────┘  │
 │          │                  │                      │             │
 │          └──────────────────┴──────────────────────┘             │
 │                             │                                    │
 │                    ┌────────▼────────┐                           │
 │                    │   QQmlEngine    │                           │
 │                    │  (owns object   │                           │
 │                    │   tree & types) │                           │
 │                    └────────┬────────┘                           │
 │                             │  instantiates                      │
 │                    ┌────────▼────────┐                           │
 │                    │  QObject tree   │                           │
 │                    │  (live items on │                           │
 │                    │   the scene)    │                           │
 │                    └─────────────────┘                           │
 └──────────────────────────────────────────────────────────────────┘
```

The three pillars of the model are:

| Mechanism | Style | Best For |
|-----------|-------|----------|
| `Component {}` | Declarative | Inline reusable blueprints |
| `Loader {}` | Declarative | Conditional / swappable subtrees |
| `Qt.createComponent()` + `createObject()` | Imperative | Fully dynamic, data-driven UIs |

---

## 1. Component{}

### What it is

`Component` is a QML type that wraps a *definition* — a blueprint — without
immediately creating any visual object. It behaves like an anonymous `.qml`
file embedded directly inside another file.

```
 ┌─────────────────────────────────────┐
 │  MyView.qml                         │
 │                                     │
 │  Component {           ← blueprint  │
 │      id: cardBlueprint              │
 │      Rectangle { … }                │
 │  }              │                   │
 │                 │ createObject()    │
 │  Repeater {     ▼                   │
 │    model: 5  [Card][Card][Card]...  │
 │    delegate: cardBlueprint          │
 │  }                                  │
 └─────────────────────────────────────┘
```

### Key Properties

| Property / Signal | Description |
|-------------------|-------------|
| `status` | `Component.Null`, `Component.Loading`, `Component.Ready`, `Component.Error` |
| `progress` | Loading progress 0.0 – 1.0 (async) |
| `statusChanged` | Fires on status transitions |
| `Component.onCompleted` | Attached signal: emitted on an *object* once it has been fully created (not when the Component itself becomes `Ready`) |
| `Component.onDestruction` | Attached signal: emitted on an *object* just before it is destroyed |

### Basic QML Usage

```qml
// BasicComponent.qml
import QtQuick 2.15
import QtQuick.Window 2.15

Window {
    width: 400; height: 300
    visible: true
    title: "Component Demo"

    // ── 1. Define a reusable blueprint ──────────────────────────────────
    Component {
        id: labelBlueprint

        Rectangle {
            // Interface: callers may bind these properties
            property string labelText: "default"
            property color  labelColor: "steelblue"

            width: 160; height: 40
            radius: 6
            color: labelColor

            Text {
                anchors.centerIn: parent
                text: labelText
                color: "white"
                font.pixelSize: 14
            }
        }
    }

    // ── 2. Instantiate lazily via Repeater delegate ──────────────────────
    Column {
        anchors.centerIn: parent
        spacing: 8

        Repeater {
            model: ["Alpha", "Beta", "Gamma"]

            delegate: labelBlueprint   // each iteration creates one instance
        }
    }

    // ── 3. Imperative creation ───────────────────────────────────────────
    Component.onCompleted: {
        // Creates one extra instance at runtime
        var item = labelBlueprint.createObject(null, {
            labelText:  "Dynamic",
            labelColor: Qt.rgba(0.8, 0.3, 0.1, 1.0),
            x: 10, y: 10
        });
        // item.parent must be set or it floats detached (a Window has no
        // `parent` Item; use its contentItem)
        item.parent = contentItem;
    }
}
```

### Component Lifecycle

```
  Status transitions
  ──────────────────

  [Null] ──load()──► [Loading] ──parse OK──► [Ready] ──createObject()──► [Instance]
                                  │                                           │
                              parse error                              destroy() called
                                  │                                           │
                              [Error]                                    [Destroyed]
                         (status == Error,                        (Component.onDestruction fires,
                          errorString() set)                       QObject deleted)
```

### C++ Side — Accessing Component Status

```cpp
// main.cpp  (excerpt)
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QDebug>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // ── Build a component from a QML string ────────────────────────────
    const QByteArray qml = R"QML(
        import QtQuick 2.15
        Rectangle {
            property string greeting: "hello"
            width: 100; height: 100
            color: "teal"
        }
    )QML";

    QQmlComponent comp(&engine);
    comp.setData(qml, QUrl());          // parse immediately (synchronous)

    if (comp.status() == QQmlComponent::Ready) {
        // ── Instantiate with initial property values ────────────────────
        QVariantMap initialValues;
        initialValues["greeting"] = "world";

        QObject *obj = comp.createWithInitialProperties(initialValues);

        if (obj) {
            qDebug() << "greeting =" << obj->property("greeting").toString();
            // obj is now a live QQuickItem in memory;
            // parent it or it will leak
            delete obj;     // explicit cleanup when not parented to engine
        }
    } else {
        qDebug() << "Component error:" << comp.errorString();
    }

    return 0;   // simplified: no event loop needed for this demo
}
```

---

## 2. Loader{}

### What it is

`Loader` is a QML item that owns *one optional child* — loaded from either a
`source` URL or a `sourceComponent` reference. Setting `active: false` destroys
the child and frees its memory; setting it back to `true` recreates it on
demand.

```
 ┌─────────────────────────────────────────────────────────┐
 │  Loader  state machine                                  │
 │                                                         │
 │    active:false          active:true                    │
 │   ┌──────────┐  ──────► ┌────────────────────────────┐  │
 │   │  (empty) │          │  loading source/component  │  │
 │   │  item==  │  ◄─────  │  status: Loading → Ready   │  │
 │   │   null   │          │  item == loaded QML object │  │
 │   └──────────┘          └────────────────────────────┘  │
 │        ▲                         │                      │
 │        │    active = false       │ loaded() signal      │
 │        └─────────────────────────┘                      │
 └─────────────────────────────────────────────────────────┘
```

### Key Properties & Signals

| API | Description |
|-----|-------------|
| `source: url` | QML file to load |
| `sourceComponent: Component` | Inline component reference |
| `active: bool` | Controls creation / destruction |
| `asynchronous: bool` | Non-blocking load (default `false`) |
| `status` | `Loader.Null / Loading / Ready / Error` |
| `item` | The live instantiated object (or `null`) |
| `loaded()` | Fires when status becomes `Ready` |
| `setSource(url, props)` | Load URL *and* pass initial properties |

### Switching Between Views

```qml
// PageSwitcher.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    width: 480; height: 320

    // ── Simple view model ──────────────────────────────────────────────
    property int currentPage: 0   // 0 = Home, 1 = Settings, 2 = Profile

    // ── Loader that swaps pages on demand ─────────────────────────────
    Loader {
        id: pageLoader
        anchors.fill: parent
        asynchronous: true          // don't block the UI thread

        // Map integer → QML file
        source: {
            if      (currentPage === 0) return "pages/HomePage.qml"
            else if (currentPage === 1) return "pages/SettingsPage.qml"
            else                        return "pages/ProfilePage.qml"
        }

        onLoaded: console.log("Page ready:", source)

        // ── Show a spinner while the new page is loading ───────────────
        BusyIndicator {
            anchors.centerIn: parent
            running: pageLoader.status === Loader.Loading
        }
    }

    // ── Navigation bar ────────────────────────────────────────────────
    Row {
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
        spacing: 16

        Repeater {
            model: ["Home", "Settings", "Profile"]
            Button {
                text: modelData
                onClicked: currentPage = index
            }
        }
    }
}
```

### Conditional Lazy Panel

```qml
// CollapsiblePanel.qml — the heavy content is never created until opened
import QtQuick 2.15

Column {
    spacing: 0

    Rectangle {
        id: header
        width: 320; height: 40
        color: "darkslategray"

        Text { anchors.centerIn: parent; text: "Advanced Options ▼"; color: "white" }

        MouseArea {
            anchors.fill: parent
            // Toggle the Loader's active flag
            onClicked: heavyContent.active = !heavyContent.active
        }
    }

    // ── The Loader only allocates when active == true ──────────────────
    Loader {
        id: heavyContent
        active: false                       // starts unloaded → zero memory
        sourceComponent: advancedPanelComp
        width: 320
    }

    Component {
        id: advancedPanelComp

        Rectangle {
            width: 320; height: 200
            color: "#1e1e1e"
            // … lots of controls, charts, etc. …
            Text { anchors.centerIn: parent; text: "Heavy content here"; color: "lime" }
        }
    }
}
```

### Passing Properties into a Loader

```qml
Loader {
    id: dynLoader
    // Using setSource() to pass initial property values
    Component.onCompleted: {
        dynLoader.setSource("UserCard.qml", {
            userName: "Alice",
            avatarUrl: "qrc:/avatars/alice.png"
        })
    }
    onLoaded: {
        // After load, access via item
        console.log("Loaded user:", item.userName)
    }
}
```

---

## 3. Dynamic Creation

### Qt.createComponent() / createObject()

Imperative creation lets JavaScript decide *at runtime* which component to
build and where to put it — indispensable for data-driven lists, drag-and-drop
editors, and plugin-style architectures.

```
  Imperative creation flow
  ─────────────────────────────────────────────────────────

  JS code                  QQmlEngine                 Scene
  ────────                 ──────────                 ─────
  Qt.createComponent(url)
        │                      │
        │  ── parse & cache ──►│
        │  ◄── Component* ─────│
        │
  comp.createObject(parent, props)
        │                      │
        │  ── instantiate ────►│
        │  ◄── QObject* ───────│
        │                               ──► Item appears on screen
        │
  (optional) obj.destroy()
                                         ──► Item removed & freed
```

### Synchronous Creation

```qml
// DynamicCreation.qml
import QtQuick 2.15

Item {
    width: 480; height: 400

    property var spawnedItems: []   // keep JS references to avoid GC surprise

    // ── Component defined inline ────────────────────────────────────────
    Component {
        id: bubbleComp

        Rectangle {
            id: bubble
            property int bubbleId: 0
            width: 60; height: 60; radius: 30
            color: Qt.hsla(Math.random(), 0.7, 0.55, 0.9)

            Text {
                anchors.centerIn: parent
                text: "#" + bubbleId
                color: "white"; font.bold: true
            }

            // Self-destruct after 3 seconds
            Timer {
                interval: 3000; running: true; repeat: false
                onTriggered: bubble.destroy()
            }
        }
    }

    // ── Spawn button ────────────────────────────────────────────────────
    MouseArea {
        anchors.fill: parent
        onClicked: (mouse) => spawnBubble(mouse.x, mouse.y)
    }

    function spawnBubble(px, py) {
        var obj = bubbleComp.createObject(parent, {
            x:        px - 30,
            y:        py - 30,
            bubbleId: spawnedItems.length + 1
        });

        if (obj === null) {
            console.error("createObject failed:", bubbleComp.errorString());
            return;
        }

        spawnedItems.push(obj);
        console.log("Spawned bubble", obj.bubbleId, "at", px, py);
    }
}
```

### Asynchronous Creation from a URL

```qml
// AsyncLoader.qml — load a remote/large component without blocking the UI
import QtQuick 2.15

Item {
    id: root

    function loadHeavyPanel() {
        // ── Step 1: start component creation (non-blocking) ─────────────
        var comp = Qt.createComponent("HeavyPanel.qml",
                                      Component.Asynchronous,   // async flag
                                      root);                    // parent for lifetime

        if (comp.status === Component.Ready) {
            // Already cached — create immediately
            finishCreate(comp);
        } else if (comp.status === Component.Loading) {
            // Wire up the callback
            comp.statusChanged.connect(function() {
                if (comp.status === Component.Ready) {
                    finishCreate(comp);
                } else if (comp.status === Component.Error) {
                    console.error("Load error:", comp.errorString());
                }
            });
        } else {
            console.error("Immediate error:", comp.errorString());
        }
    }

    function finishCreate(comp) {
        var panel = comp.createObject(root, { x: 0, y: 0 });
        if (!panel) console.error("createObject failed");
    }
}
```

### incubateObject() — Non-Blocking with Incubator

For very large subtrees, `incubateObject` spreads instantiation across multiple
event-loop ticks, keeping the frame rate smooth.

```qml
// Incubation keeps the UI at 60 fps during heavy object creation
function spawnLargeTree() {
    var comp = Qt.createComponent("BigDashboard.qml");
    if (comp.status !== Component.Ready) return;

    var incubator = comp.incubateObject(root, { x: 0, y: 0 },
                                        Qt.Asynchronous);  // spread over ticks

    if (incubator && incubator.status !== Component.Ready) {
        incubator.onStatusChanged = function(status) {
            if (status === Component.Ready) {
                console.log("Dashboard ready:", incubator.object);
                // incubator.object is the live instance
            }
        };
    }
}
```

### Destroying Dynamic Objects

```qml
// Call destroy() to delete a dynamically created object deterministically.
// Objects created with a parent are also deleted with that parent; objects
// created without one are owned by the JS engine and collected by the GC only
// once no references remain. Setting parent = null does NOT delete anything.

var obj = comp.createObject(root);

// … later …
obj.destroy();          // schedules deletion after current event; safe from JS

// With a delay (milliseconds):
obj.destroy(2000);      // destroy after 2 s — useful for exit animations
```

---

## 4. Lazy-Loading Patterns for Large UIs

Large applications must balance *time-to-first-frame* against *total memory*.
The patterns below combine `Loader`, `Component`, and dynamic creation to
achieve both goals.

### Pattern A — Tab-Based Lazy Loading

```
  Tab bar state machine
  ─────────────────────────────────────────────────────────────────
                   user clicks Tab 2
                         │
  ┌──────────┐           ▼           ┌──────────────────────────┐
  │  Tab 1   │   Loader[0].active    │  Tab 1  │  Tab 2  │ Tab3 │
  │ (loaded) │    stays true         └──────────────────────────┘
  └──────────┘
  ┌──────────┐
  │  Tab 2   │   Loader[1].active = true  ──► create Tab2 content
  │ (created │
  │ on first │   active stays true after first visit (keep-alive)
  │  visit)  │
  └──────────┘
  ┌──────────┐
  │  Tab 3   │   Loader[2].active = false  (never visited → zero memory)
  │ (not yet │
  │  loaded) │
  └──────────┘
```

```qml
// LazyTabView.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    width: 640; height: 480; visible: true

    property int selectedTab: 0
    readonly property var tabSources: [
        "tabs/DashboardTab.qml",
        "tabs/ReportsTab.qml",
        "tabs/SettingsTab.qml"
    ]

    header: TabBar {
        id: tabBar
        Repeater {
            model: ["Dashboard", "Reports", "Settings"]
            TabButton { text: modelData }
        }
        onCurrentIndexChanged: selectedTab = currentIndex
    }

    // ── One Loader per tab; only activate when first selected ──────────
    Repeater {
        model: tabSources

        Loader {
            anchors.fill: parent
            source: modelData
            // ── Key trick: become active on first visit, stay active ────
            property bool visited: false
            active: visited || selectedTab === index   // once visited, stays active
            onActiveChanged: if (active) visited = true
            visible: selectedTab === index // hide, but don't destroy, visited tabs
            asynchronous: true
        }
    }
}
```

### Pattern B — Virtual List with On-Demand Rows

```
  Viewport scrolling
  ──────────────────────────────────────────────
  ┌────────────────────────────────────────┐  ▲
  │  Row 0   [visible, loaded]             │  │
  │  Row 1   [visible, loaded]             │  │  visible
  │  Row 2   [visible, loaded]             │  │  window
  │  Row 3   [visible, loaded]             │  ▼
  ├────────────────────────────────────────┤ ─ ─  ← scroll position
  │  Row 4   [pooled / not instantiated]   │
  │  Row 5   [pooled / not instantiated]   │
  │    …                                   │
  └────────────────────────────────────────┘
```

```qml
// Use ListView with cacheBuffer + asynchronous delegates
ListView {
    anchors.fill: parent
    model: bigModel          // could be 10 000+ items

    // ── Only create delegates close to the viewport ─────────────────
    cacheBuffer: 200         // pixels above/below viewport to pre-create

    delegate: Loader {
        width: ListView.view.width
        height: 60
        asynchronous: true   // don't stall scrolling while constructing row
        sourceComponent: rowComp

        onLoaded: item.rowData = model   // pass model data after load
    }

    Component {
        id: rowComp
        RowDelegate {}       // your actual delegate content
    }
}
```

### Pattern C — Plugin/Module Lazy Loading with Qt.createComponent()

```
  Module registry
  ──────────────────────────────────────────────────────────────
  ┌────────────────────┐        ┌─────────────────────────────┐
  │  moduleRegistry    │        │  QML Engine cache           │
  │  {                 │        │  ┌──────────────────────┐   │
  │   "chart": url1,   │──────► │  │ ComponentA (cached)  │   │
  │   "table": url2,   │        │  │ ComponentB (cached)  │   │
  │   "map":   url3    │        │  └──────────────────────┘   │
  │  }                 │        └─────────────────────────────┘
  └────────────────────┘
          │
          │  loadModule("chart")
          ▼
   Qt.createComponent(url1) → createObject(container)
```

```qml
// PluginLoader.qml
import QtQuick 2.15

Item {
    id: pluginHost

    // ── Module registry: name → QML file ───────────────────────────────
    property var moduleRegistry: ({
        "chart":  "modules/ChartModule.qml",
        "table":  "modules/TableModule.qml",
        "map":    "modules/MapModule.qml"
    })

    property var loadedModules: ({})   // name → live object

    function loadModule(name) {
        if (name in loadedModules) {
            console.log(name, "already loaded");
            return;
        }

        var url = moduleRegistry[name];
        if (!url) { console.error("Unknown module:", name); return; }

        var comp = Qt.createComponent(url, Component.Asynchronous, pluginHost);

        var onReady = function() {
            if (comp.status === Component.Ready) {
                var obj = comp.createObject(pluginHost);
                if (obj) {
                    loadedModules[name] = obj;
                    console.log("Module loaded:", name);
                }
            } else if (comp.status === Component.Error) {
                console.error("Failed to load", name, comp.errorString());
            }
        };

        if (comp.status === Component.Loading) {
            comp.statusChanged.connect(onReady);
        } else {
            onReady();
        }
    }

    function unloadModule(name) {
        if (!(name in loadedModules)) return;
        loadedModules[name].destroy();
        delete loadedModules[name];
        console.log("Module unloaded:", name);
    }
}
```

### Pattern D — Splash Screen with Progressive Loading

```
  Application startup timeline
  ─────────────────────────────────────────────────────────────────►
  t=0ms      t=50ms         t=200ms            t=800ms
    │           │               │                  │
  [Show]   [Loader A        [Loader B           [Loader C
  [Splash]  active=true]     active=true]        active=true]
    │           │               │                  │
    │       Dashboard        Charts &           Heavy data
    │       shell ready      widgets ready      grids ready
    │                                              │
    └──────────────────────────────────────────────►
                                              [Hide Splash]
```

```qml
// ProgressiveApp.qml
ApplicationWindow {
    id: appWindow
    visible: true; width: 800; height: 600

    property int loadStage: 0

    // ── Stage 0: always present shell ────────────────────────────────
    AppShell { id: shell; anchors.fill: parent }

    // ── Stage 1: load dashboard after shell is painted ───────────────
    Loader {
        id: dashLoader
        anchors.fill: parent
        source: "DashboardPanel.qml"
        active: loadStage >= 1
        asynchronous: true
        onLoaded: loadStage = 2       // trigger next stage
    }

    // ── Stage 2: load charts after dashboard ─────────────────────────
    Loader {
        id: chartLoader
        source: "ChartPanel.qml"
        active: loadStage >= 2
        asynchronous: true
        onLoaded: loadStage = 3
    }

    // ── Stage 3: load data grids last ────────────────────────────────
    Loader {
        id: gridLoader
        source: "DataGridPanel.qml"
        active: loadStage >= 3
        asynchronous: true
        onLoaded: splashScreen.visible = false
    }

    // ── Kick off the chain once the window is ready ───────────────────
    Component.onCompleted: loadStage = 1

    // ── Splash (always on top until everything loaded) ────────────────
    Rectangle {
        id: splashScreen
        anchors.fill: parent; color: "#1a1a2e"; z: 99

        Column {
            anchors.centerIn: parent; spacing: 16
            Text { text: "Loading…"; color: "white"; font.pixelSize: 24 }
            ProgressBar { value: loadStage / 3.0; width: 200 }
        }
    }
}
```

---

## 5. C++ Integration & Backend Control

### Registering a C++ Type for use as a QML Component

```cpp
// Card.h
#pragma once
#include <QObject>
#include <QString>
#include <qqml.h>

class Card : public QObject
{
    Q_OBJECT
    QML_ELEMENT                          // auto-registers with CMake/qmltypes
    Q_PROPERTY(QString title  READ title  WRITE setTitle  NOTIFY titleChanged)
    Q_PROPERTY(int     value  READ value  WRITE setValue  NOTIFY valueChanged)

public:
    explicit Card(QObject *parent = nullptr);

    QString title() const  { return m_title; }
    int     value() const  { return m_value; }

    void setTitle(const QString &t) { if(m_title!=t){m_title=t; emit titleChanged();} }
    void setValue(int v)            { if(m_value!=v){m_value=v; emit valueChanged();} }

signals:
    void titleChanged();
    void valueChanged();

private:
    QString m_title;
    int     m_value = 0;
};
```

```cpp
// CardFactory.h — creates Card objects on behalf of QML
#pragma once
#include <QObject>
#include <QVariant>
#include <qqml.h>
#include "Card.h"

class CardFactory : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON                        // single instance shared across QML

public:
    explicit CardFactory(QObject *parent = nullptr) : QObject(parent) {}

    // ── Called from QML: CardFactory.create("My Card", 42) ───────────
    Q_INVOKABLE Card* create(const QString &title, int value)
    {
        auto *c = new Card(this);       // parent = factory → memory managed
        c->setTitle(title);
        c->setValue(value);
        return c;
    }
};
```

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "CardFactory.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QQmlApplicationEngine engine;

    // With QML_ELEMENT the type is registered automatically;
    // for older Qt, use:
    // qmlRegisterType<Card>("com.example", 1, 0, "Card");
    // qmlRegisterSingletonType<CardFactory>(...);

    engine.load(QUrl(u"qrc:/main.qml"_qs));
    return app.exec();
}
```

### Programmatic Component Embedding from C++

```cpp
// Embed a QML component into a C++ widget hierarchy
#include <QQmlEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QDebug>

void embedQmlPanel(QQmlEngine &engine, QQuickItem *parentItem)
{
    // ── Build the component ────────────────────────────────────────────
    QQmlComponent comp(&engine, QUrl(u"qrc:/StatusPanel.qml"_qs));

    if (comp.status() != QQmlComponent::Ready) {
        qWarning() << "Component not ready:" << comp.errorString();
        return;
    }

    // ── Instantiate ────────────────────────────────────────────────────
    QVariantMap props;
    props["statusText"] = "Initialized";
    props["showDebug"]  = true;

    QObject *obj = comp.createWithInitialProperties(props, engine.rootContext());
    auto *item = qobject_cast<QQuickItem *>(obj);

    if (!item) {
        qWarning() << "Root object is not a QQuickItem";
        delete obj;
        return;
    }

    // ── Attach to scene ────────────────────────────────────────────────
    item->setParentItem(parentItem);
    item->setWidth(parentItem->width());
    item->setHeight(parentItem->height());

    // ── Monitor property changes ───────────────────────────────────────
    QObject::connect(item, SIGNAL(statusTextChanged()), item,
                     [item]() {
                         qDebug() << "statusText changed to"
                                  << item->property("statusText").toString();
                     });
}
```

### Controlling Loader from C++

```cpp
// Expose a page-index property to QML so C++ drives the Loader
#include <QObject>
#include <qqml.h>

class AppController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    Q_PROPERTY(int currentPage READ currentPage
                               WRITE setCurrentPage
                               NOTIFY currentPageChanged)
public:
    int currentPage() const { return m_page; }
    void setCurrentPage(int page) { navigateTo(page); }

    Q_INVOKABLE void navigateTo(int page) {
        if (m_page != page) {
            m_page = page;
            emit currentPageChanged();
        }
    }

signals:
    void currentPageChanged();

private:
    int m_page = 0;
};
```

```qml
// Driven by C++ AppController singleton
Loader {
    source: AppController.currentPage === 0 ? "HomePage.qml"
          : AppController.currentPage === 1 ? "DetailPage.qml"
          :                                   "ErrorPage.qml"
    asynchronous: true
}
```

---

## Summary

```
 ┌─────────────────────────────────────────────────────────────────────────┐
 │                  QML Component & Instantiation — Quick Reference        │
 ├──────────────────┬──────────────────────────────┬───────────────────────┤
 │  Mechanism       │  When to use                 │  Key API              │
 ├──────────────────┼──────────────────────────────┼───────────────────────┤
 │  Component {}    │  Inline reusable blueprint,  │  .createObject()      │
 │                  │  delegate definitions        │  .incubateObject()    │
 │                  │                              │  status, errorString  │
 ├──────────────────┼──────────────────────────────┼───────────────────────┤
 │  Loader {}       │  Conditional subtrees,       │  active, source,      │
 │                  │  page switching,             │  sourceComponent,     │
 │                  │  keep-alive tabs             │  asynchronous, item,  │
 │                  │                              │  loaded(), setSource()│
 ├──────────────────┼──────────────────────────────┼───────────────────────┤
 │  Qt.create-      │  Data-driven / plugin UIs,   │  Qt.createComponent() │
 │  Component()     │  runtime file selection,     │  comp.createObject()  │
 │                  │  async large component load  │  comp.incubateObject()│
 │                  │                              │  obj.destroy()        │
 ├──────────────────┼──────────────────────────────┼───────────────────────┤
 │  C++ QQml-       │  Type registration,          │  QQmlComponent        │
 │  Component       │  programmatic embedding,     │  createWithInitial-   │
 │                  │  hybrid widget/QML apps      │  Properties()         │
 └──────────────────┴──────────────────────────────┴───────────────────────┘
```

### Core Principles

**1. Blueprint vs. Instance.** A `Component` is never a live object — it is a
factory. Confusing the two leads to trying to set properties on the blueprint
that only make sense on instances, or parenting a Component instead of its
created object.

**2. active is your memory switch.** The single most impactful optimisation in
large QML apps: keep `Loader.active = false` for UI regions the user has not
yet opened. This is free — the QML source is still on disk; only RAM is saved.

**3. Prefer asynchronous for anything non-trivial.** Both `Loader.asynchronous:
true` and `Component.Asynchronous` spread parsing and construction across event
loop ticks, preventing frame drops during navigation. Always wire `onLoaded` or
`statusChanged` accordingly.

**4. Match creation with destruction.** Every call to `createObject()` should
eventually be paired with `obj.destroy()` (or a parented lifetime). Objects
created with a parent live as long as that parent (so they accumulate if the
parent is long-lived); objects created without one are owned by the JS engine
and are only collected once all references are gone. Keep them in a managed
list or parent them to a scoped owner, and destroy them explicitly.

**5. incubateObject() for large subtrees.** When a subtree contains hundreds of
sub-items (dashboards, data grids), prefer `incubateObject()` over
`createObject()` to maintain rendering throughput while construction completes
in the background.

**6. C++ drives, QML renders.** Expose navigation state (page index, feature
flags, user roles) from C++ via `QML_ELEMENT` + `QML_SINGLETON`. QML's
`Loader` binds declaratively to that state, ensuring the backend always has
authoritative control while the UI stays purely presentational.

---

*Qt 6.x — tested with Qt 6.5 LTS. All QML examples require `import QtQuick 2.15`
or later; C++ examples target C++17 with CMake + `qt_add_qml_module`.*