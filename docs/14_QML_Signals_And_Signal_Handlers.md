# 14. QML Signals & Signal Handlers

- **Signal Fundamentals** — lifecycle diagram (declare → emit → dispatch → handle), synchronous delivery model
- **Declaring Signals in QML** — typed/untyped parameters, naming convention table (`clicked` → `onClicked`), signals vs auto-property signals
- **`on<Signal>` Handlers** — inline handlers, scope rules, extending vs overriding handlers in subcomponents
- **`Connections{}` Element** — cross-object wiring architecture diagram, Qt 5.14 vs 5.15+ syntax, dynamic `null` target, `Loader` integration
- **`connect()` from JavaScript** — programmatic wiring, `disconnect()` cleanup, signal-to-signal relay
- **C++ Integration** — full `Q_OBJECT` class with `Q_PROPERTY` + `signals:`, `main.cpp` registration, QML consumption via `Connections{}`; includes a data-flow ASCII diagram
- **Signal Parameters & Return Values** — typed parameters, the no-return-value constraint with request/response and callback workarounds, `QVariantMap` for complex C++ types
- **Signal Chaining & Propagation** — forwarding up component hierarchy, fan-out diagram
- **Common Patterns** — Model-View bridge, state machine, debounced signal with `Timer`, do/avoid table, anti-pattern loop guard
- **Summary** — full at-a-glance reference table

---

## Table of Contents

1. [Overview](#overview)
2. [Signal Fundamentals in QML](#signal-fundamentals-in-qml)
3. [Declaring Signals in QML](#declaring-signals-in-qml)
4. [on\<Signal\> Handlers](#onsignal-handlers)
5. [The Connections{} Element](#the-connections-element)
6. [connect() from JavaScript](#connect-from-javascript)
7. [C++ Integration: Exposing Signals to QML](#cpp-integration-exposing-signals-to-qml)
8. [Signal Parameters & Return Values](#signal-parameters--return-values)
9. [Signal Chaining & Propagation](#signal-chaining--propagation)
10. [Common Patterns & Best Practices](#common-patterns--best-practices)
11. [Summary](#summary)

---

## Overview

In Qt/QML, **signals and signal handlers** are the primary mechanism for event-driven communication.
A signal announces that something happened; a handler reacts to it. This decouples emitters from
receivers — the emitting object knows nothing about who listens.

```
  ┌─────────────────────────────────────────────────────────────────┐
  │                    QML Signal System                            │
  │                                                                 │
  │   ┌──────────┐   emit signal    ┌──────────────────────────┐    │
  │   │  Object  │ ───────────────► │  on<Signal> handler      │    │
  │   │  (QML /  │                  │  Connections {}          │    │
  │   │   C++)   │                  │  JS connect()            │    │
  │   └──────────┘                  └──────────────────────────┘    │
  │                                                                 │
  │   Loose coupling: emitter does not know its receivers           │
  └─────────────────────────────────────────────────────────────────┘
```

QML signals integrate seamlessly with:
- **QML-declared signals** (pure QML components)
- **Qt property-change signals** (`onXChanged`)
- **C++ `Q_SIGNAL` methods** exposed via `QObject`
- **JavaScript `connect()` / `disconnect()`**

---

## Signal Fundamentals in QML

Every `QtObject` and `Item` in QML automatically gains a signal for each property:
`<property>Changed`. Beyond those automatic signals, you can declare custom signals.

```
  Signal lifecycle:
  ─────────────────────────────────────────────────────────
   1. DECLARED   signal mySignal(type arg)
                        │
   2. EMITTED    mySignal(value)          ← anywhere in JS/QML
                        │
   3. DISPATCHED Qt event loop routes to connected handlers
                        │
   4. HANDLED    onMySignal: { ... }      ← synchronous call
  ─────────────────────────────────────────────────────────
```

Signal delivery is **synchronous** within the same thread. All connected handlers execute
before the line after `emit` (or `mySignal()` in QML JS) returns.

---

## Declaring Signals in QML

### Basic Syntax

```qml
// MyButton.qml
import QtQuick 2.15

Rectangle {
    id: root
    width: 120; height: 40
    color: "#3a7bd5"

    // ── Declare a signal with no parameters ──────────────────────
    signal clicked

    // ── Declare a signal with typed parameters ────────────────────
    signal pressed(int x, int y)

    // ── Declare a signal with a string parameter ──────────────────
    signal labelChanged(string newLabel)

    property string label: "Click Me"

    Text {
        anchors.centerIn: parent
        text: root.label
        color: "white"
    }

    MouseArea {
        anchors.fill: parent

        onClicked: {
            // Emit signals by calling them like functions
            root.clicked()
            root.pressed(mouseX, mouseY)
        }
    }

    onLabelChanged: {
        // React to our own signal if needed
        console.log("Label changed to:", newLabel)
    }
}
```

### Signal Naming Rules

```
  ┌─────────────────────────────────────────────────────────┐
  │  Naming Convention                                      │
  │                                                         │
  │  signal name        →  handler name                     │
  │  ───────────────────────────────────────────────────    │
  │  clicked            →  onClicked                        │
  │  valueChanged       →  onValueChanged                   │
  │  itemSelected       →  onItemSelected                   │
  │  dataReady          →  onDataReady                      │
  │                                                         │
  │  Rule: on + Capitalize first letter of signal name      │
  └─────────────────────────────────────────────────────────┘
```

### Signals vs Properties

```qml
Item {
    // Property automatically provides a "changed" signal
    property int count: 0          // → signal: countChanged
                                   // → handler: onCountChanged

    // Explicit signal for semantic events
    signal thresholdReached(int threshold)

    onCountChanged: {
        if (count > 100) thresholdReached(count)
    }
}
```

---

## on\<Signal\> Handlers

The `on<Signal>` syntax is the most direct and common way to handle a signal. It is placed
**on the object that emits the signal**, or on a child object that inherits it.

### Inline Handler

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    width: 400; height: 200
    visible: true
    title: "Signal Handler Demo"

    // ── Built-in signal handlers ─────────────────────────────────
    Component.onCompleted: {
        console.log("Window fully constructed")
    }

    Column {
        anchors.centerIn: parent
        spacing: 10

        Button {
            text: "Click Me"

            // on<Signal> placed directly on the emitting object
            onClicked: {
                console.log("Button was clicked!")
                resultText.text = "Clicked!"
            }

            // Property-change signal handler
            onTextChanged: {
                console.log("Button text is now:", text)
            }

            onHoveredChanged: {
                console.log("Hover state:", hovered)
            }
        }

        Text {
            id: resultText
            text: "Waiting..."
        }
    }
}
```

### Handler Scope and `this`

```qml
Rectangle {
    id: container
    property int clickCount: 0

    MouseArea {
        anchors.fill: parent

        onClicked: {
            // 'this' inside a handler refers to the MouseArea
            // Access parent via its id
            container.clickCount++
            console.log("Container clicks:", container.clickCount)
        }
    }
}
```

### Overriding vs Extending Built-in Handlers

When you subclass or instantiate a component, you can **add** to a handler without replacing it:

```qml
// SpecialButton.qml — extends a Button
import QtQuick.Controls 2.15

Button {
    text: "Special"

    // This handler is ADDITIONAL — the base Button's onClicked still fires
    onClicked: {
        console.log("SpecialButton additional handler")
    }
}
```

For components you define yourself, multiple handlers are **not** natively stacked in QML —
use `Connections{}` or `connect()` for multi-handler scenarios.

---

## The Connections{} Element

`Connections{}` lets you attach signal handlers **to an object from outside that object's
definition**. This is essential for:

- Cross-component wiring
- Dynamically created objects
- Keeping handler logic in a different file
- Attaching multiple independent handlers to the same signal

### Architecture

```
  Without Connections{}:           With Connections{}:
  ──────────────────────           ────────────────────────────────
  Handler must be inside           Handler can live anywhere:
  the emitting object.
                                   ┌─ ComponentA.qml ──────────┐
  ┌─ Button ──────────┐            │  Button { id: myBtn }     │
  │  onClicked: ...   │            └───────────────────────────┘
  └───────────────────┘                         │
                                   ┌─ ComponentB.qml ──────────┐
                                   │  Connections {            │
                                   │    target: myBtn          │
                                   │    onClicked: ...         │
                                   │  }                        │
                                   └───────────────────────────┘
```

### Basic Connections{} Usage

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    id: root
    width: 400; height: 300

    // ── Signal emitter ───────────────────────────────────────────
    Button {
        id: actionButton
        text: "Fire Signal"
        anchors.centerIn: parent
    }

    // ── Handler in a different part of the tree ──────────────────
    Connections {
        target: actionButton          // Which object to watch

        // Qt 5.15+ syntax (recommended)
        function onClicked() {
            statusLabel.text = "Button was clicked!"
        }

        // For signals with parameters:
        // function onPressed(mouse) { console.log(mouse.x, mouse.y) }
    }

    // ── Another independent Connections block ────────────────────
    Connections {
        target: actionButton

        function onClicked() {
            console.log("Logger: button clicked at", new Date())
        }
    }

    Text {
        id: statusLabel
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        text: "Waiting..."
    }
}
```

### Connections{} Syntax: Qt 5.14 vs Qt 5.15+

```qml
// ── Qt 5.14 and earlier (old-style property syntax) ─────────────
Connections {
    target: myObject
    onMySignal: {
        console.log("Old style")
    }
}

// ── Qt 5.15+ (function syntax — preferred, avoids name collisions) ─
Connections {
    target: myObject
    function onMySignal(arg1, arg2) {
        console.log("New style:", arg1, arg2)
    }
}
```

### Dynamic Target

`target` can be `null` to safely disable a `Connections{}` block at runtime:

```qml
property var activeItem: null

Connections {
    target: activeItem   // null = no connections active, no errors

    function onClicked() {
        console.log("Active item clicked")
    }
}

Button {
    text: "Activate"
    onClicked: activeItem = someOtherItem
}
```

### Cross-File Wiring with Loader

```qml
// main.qml
Loader {
    id: pageLoader
    source: "PageA.qml"
}

Connections {
    target: pageLoader.item   // the dynamically loaded component

    function onPageReady(data) {
        console.log("Page reported ready:", data)
    }
}
```

---

## connect() from JavaScript

`connect()` and `disconnect()` are JavaScript methods available on every QML signal object.
They provide the most flexible, fully programmatic signal wiring.

### Basic connect() Syntax

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    id: root
    width: 400; height: 300

    Button {
        id: btn
        text: "Connected Button"
        anchors.centerIn: parent
    }

    // ── Named function ───────────────────────────────────────────
    function handleClick() {
        console.log("handleClick called")
    }

    // ── Arrow function stored in property ────────────────────────
    property var logClick: () => console.log("Arrow handler fired")

    Component.onCompleted: {
        // Connect a named function
        btn.clicked.connect(root.handleClick)

        // Connect an anonymous function
        btn.clicked.connect(function() {
            resultText.text = "Clicked via connect()!"
        })

        // Connect a property-stored arrow function
        btn.clicked.connect(root.logClick)
    }

    Text {
        id: resultText
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        text: "Waiting..."
    }
}
```

### disconnect()

Always `disconnect()` handlers you no longer need — especially for dynamically created objects —
to avoid memory leaks and stale references.

```qml
Item {
    id: root

    property var tempHandler: null

    Button {
        id: btn
        text: "Start"
    }

    Button {
        text: "Stop Listening"
        onClicked: {
            if (root.tempHandler) {
                btn.clicked.disconnect(root.tempHandler)
                root.tempHandler = null
                console.log("Disconnected")
            }
        }
    }

    Component.onCompleted: {
        root.tempHandler = function() {
            console.log("Temporary handler fired")
        }
        btn.clicked.connect(root.tempHandler)
    }
}
```

### Connecting Two Signals Together (Signal Relay)

```qml
// You can connect a signal directly to another signal
// When sourceSignal fires, targetSignal also fires automatically

Item {
    id: root
    signal myRelay()

    Button {
        id: btn
        text: "Relay"
    }

    Component.onCompleted: {
        // btn.clicked → root.myRelay (signal to signal)
        btn.clicked.connect(root.myRelay)
    }

    onMyRelay: {
        console.log("Relay signal received!")
    }
}
```

### Comparison of All Three Approaches

```
  ┌─────────────────┬──────────────────────────────┬────────────────┐
  │  Mechanism      │  Use When                    │  Scope         │
  ├─────────────────┼──────────────────────────────┼────────────────┤
  │ on<Signal>      │  Simple, same-object handling│  Declarative   │
  │                 │  Most readable & idiomatic   │  Static        │
  ├─────────────────┼──────────────────────────────┼────────────────┤
  │ Connections {}  │  Cross-object / cross-file   │  Declarative   │
  │                 │  Multiple independent blocks │  Semi-dynamic  │
  │                 │  target can be null          │                │
  ├─────────────────┼──────────────────────────────┼────────────────┤
  │ connect() JS    │  Runtime-created objects     │  Programmatic  │
  │                 │  Conditional wiring          │  Fully dynamic │
  │                 │  Needs disconnect() cleanup  │                │
  └─────────────────┴──────────────────────────────┴────────────────┘
```

---

## C++ Integration: Exposing Signals to QML

The most powerful use of QML signals comes from connecting QML UI to C++ business logic.

### C++ Class with Signals

```cpp
// backend.h
#pragma once
#include <QObject>
#include <QString>

class Backend : public QObject
{
    Q_OBJECT

    // ── Property (auto-generates <prop>Changed signal) ────────────
    Q_PROPERTY(int progress
               READ  progress
               WRITE setProgress
               NOTIFY progressChanged)

public:
    explicit Backend(QObject *parent = nullptr);

    int  progress() const { return m_progress; }
    void setProgress(int value);

public slots:
    // Callable from QML as backend.startWork()
    void startWork();

signals:
    // ── Custom signals visible in QML ─────────────────────────────
    void progressChanged(int progress);
    void workCompleted(const QString &result);
    void errorOccurred(int code, const QString &message);

private:
    int m_progress = 0;
};
```

```cpp
// backend.cpp
#include "backend.h"
#include <QTimer>

Backend::Backend(QObject *parent) : QObject(parent) {}

void Backend::setProgress(int value)
{
    if (m_progress == value) return;   // Guard against redundant signals
    m_progress = value;
    emit progressChanged(m_progress);  // Emit the NOTIFY signal
}

void Backend::startWork()
{
    // Simulate async work with a timer
    QTimer *timer = new QTimer(this);
    int *tick = new int(0);

    connect(timer, &QTimer::timeout, this, [this, timer, tick]() {
        (*tick)++;
        setProgress(*tick * 10);       // Emits progressChanged

        if (*tick >= 10) {
            timer->stop();
            timer->deleteLater();
            delete tick;
            emit workCompleted("All done!");
        }
    });

    timer->start(200);
}
```

### Registering and Using in QML

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "backend.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    Backend backend;

    // ── Option A: Context property (single instance) ──────────────
    engine.rootContext()->setContextProperty("backend", &backend);

    // ── Option B: Registered type (instantiate in QML) ────────────
    // qmlRegisterType<Backend>("MyApp", 1, 0, "Backend");

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

```qml
// main.qml — consuming C++ signals
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    width: 400; height: 200
    visible: true
    title: "C++ Signal Demo"

    Column {
        anchors.centerIn: parent
        spacing: 12
        width: 300

        // ── Bound to C++ property (progressChanged signal drives it) ─
        ProgressBar {
            width: parent.width
            from: 0; to: 100
            value: backend.progress     // auto-binds via progressChanged
        }

        Text {
            id: statusText
            text: "Ready"
            horizontalAlignment: Text.AlignHCenter
            width: parent.width
        }

        Button {
            text: "Start Work"
            width: parent.width
            onClicked: backend.startWork()   // call C++ slot
        }
    }

    // ── Connections to C++ signals ────────────────────────────────
    Connections {
        target: backend

        function onWorkCompleted(result) {
            statusText.text = "Done: " + result
        }

        function onErrorOccurred(code, message) {
            statusText.text = "Error " + code + ": " + message
        }
    }
}
```

### Signal Data Flow Diagram

```
  C++ Backend                          QML Frontend
  ──────────────────────               ─────────────────────────────
  setProgress(value)
       │
  emit progressChanged(value)  ───►   backend.progress (binding)
                                            │
                                       ProgressBar.value updates
                                            │
                                       ProgressBar repaints

  emit workCompleted(result)   ───►   Connections.onWorkCompleted
                                            │
                                       statusText.text = "Done:..."

  QML: backend.startWork()     ───►   Backend::startWork() [slot]
                                            │
                                       QTimer starts
```

---

## Signal Parameters & Return Values

### Typed Parameters in QML Signals

```qml
Item {
    id: root

    // Typed parameters (QML basic types)
    signal userLoggedIn(string username, int userId)
    signal positionChanged(real x, real y)
    signal itemSelected(var item)          // 'var' accepts any type

    // Emitting with arguments
    Component.onCompleted: {
        userLoggedIn("alice", 42)
        positionChanged(100.5, 200.75)
        itemSelected({ name: "Widget", value: 99 })
    }

    // Handling with named parameters
    onUserLoggedIn: function(username, userId) {
        console.log("User:", username, "ID:", userId)
    }

    onPositionChanged: function(x, y) {
        console.log("Moved to:", x, y)
    }
}
```

### Signals Do Not Return Values

Signals in Qt are fire-and-forget — they have no return value. If you need a response,
use one of these patterns:

```qml
// Pattern A: Request/Response with two signals
Item {
    signal dataRequested(int id)
    signal dataReceived(var data)

    onDataRequested: function(id) {
        // fetch data, then emit the response signal
        let result = fetchData(id)
        dataReceived(result)
    }
}

// Pattern B: Callback property (JS function as parameter)
Item {
    signal operationRequested(int id, var callback)

    onOperationRequested: function(id, callback) {
        let result = doWork(id)
        if (typeof callback === "function") callback(result)
    }
}
```

### C++ Signal with Complex Types

```cpp
// Expose a struct via Q_GADGET or use QVariantMap for flexibility
#include <QVariantMap>

signals:
    void recordFetched(const QVariantMap &record);
    void listUpdated(const QVariantList &items);
```

```qml
Connections {
    target: backend
    function onRecordFetched(record) {
        console.log("Name:", record["name"])
        console.log("Age:",  record["age"])
    }
}
```

---

## Signal Chaining & Propagation

### Forwarding Signals Up the Component Hierarchy

```qml
// ToggleSwitch.qml  — inner component
import QtQuick 2.15

Rectangle {
    id: root
    signal toggled(bool isOn)    // public API signal

    property bool isOn: false
    width: 60; height: 30
    color: isOn ? "#4caf50" : "#9e9e9e"
    radius: 15

    MouseArea {
        anchors.fill: parent
        onClicked: {
            root.isOn = !root.isOn
            root.toggled(root.isOn)   // forward to public signal
        }
    }
}
```

```qml
// SettingsPage.qml — outer component
import QtQuick 2.15

Item {
    signal settingChanged(string key, bool value)  // page-level API

    ToggleSwitch {
        id: notifSwitch

        // Chain inner signal to outer signal
        onToggled: function(isOn) {
            settingChanged("notifications", isOn)
        }
    }
}
```

### Signal Fan-Out

```
  One signal, many receivers:

  btn.clicked ──┬──► Logger.onClicked        (Connections #1)
                ├──► Analytics.onClicked     (Connections #2)
                ├──► UIUpdater.onClicked     (Connections #3)
                └──► root.handleClick        (connect() #4)

  All handlers execute synchronously in connection order.
```

```qml
// Demonstrating fan-out
Button { id: btn; text: "Fan Out" }

Connections { target: btn; function onClicked() { console.log("Logger") } }
Connections { target: btn; function onClicked() { console.log("Analytics") } }
Connections { target: btn; function onClicked() { console.log("UI Update") } }
Component.onCompleted {
    btn.clicked.connect(() => console.log("JS connect() handler"))
}
```

---

## Common Patterns & Best Practices

### Pattern 1: Model-View Signal Bridge

```cpp
// DataModel.h — C++ model emits signals
class DataModel : public QObject {
    Q_OBJECT
public:
    Q_INVOKABLE void refresh();
signals:
    void dataLoaded(const QVariantList &items);
    void loadFailed(const QString &reason);
};
```

```qml
// DataView.qml — QML view reacts
ListView {
    id: listView
    model: ListModel { id: dataModel }

    Connections {
        target: cppModel    // exposed via context property

        function onDataLoaded(items) {
            dataModel.clear()
            for (let item of items) dataModel.append(item)
        }

        function onLoadFailed(reason) {
            errorBanner.text = "Failed: " + reason
            errorBanner.visible = true
        }
    }

    Component.onCompleted: cppModel.refresh()
}
```

### Pattern 2: State Machine via Signals

```qml
QtObject {
    id: stateMachine

    // States represented as a property
    property string state: "idle"

    // Transition signals
    signal started()
    signal paused()
    signal stopped()
    signal errorOccurred(string msg)

    onStarted:        state = "running"
    onPaused:         state = "paused"
    onStopped:        state = "idle"
    onErrorOccurred:  state = "error"
}

// Consumers just react to signal-driven state changes
Text {
    text: stateMachine.state
    color: stateMachine.state === "error" ? "red" : "black"
}
```

### Pattern 3: Debounced Signal with Timer

```qml
// Prevent rapid-fire signal handling (e.g., search-as-you-type)
Item {
    id: root
    signal searchRequested(string query)

    TextField {
        id: searchField
        placeholderText: "Search..."

        onTextChanged: debounceTimer.restart()
    }

    Timer {
        id: debounceTimer
        interval: 300
        onTriggered: root.searchRequested(searchField.text)
    }

    onSearchRequested: function(query) {
        console.log("Searching for:", query)
        backend.search(query)
    }
}
```

### Best Practices

```
  ┌──────────────────────────────────────────────────────────────────┐
  │  DO                              │  AVOID                        │
  ├──────────────────────────────────┼───────────────────────────────┤
  │  Use typed signal parameters     │  Untyped 'var' for known types│
  │  Disconnect() dynamic handlers   │  Leaving stale connections    │
  │  Null-guard Connections targets  │  Hard-coding object paths     │
  │  Keep handlers short; delegate   │  Heavy logic inside handlers  │
  │  to functions or C++ slots       │                               │
  │  Prefer Connections{} for        │  Deep item id references      │
  │  cross-component wiring          │  across file boundaries       │
  │  Use Qt 5.15+ function syntax    │  Old on<Signal>: property     │
  │  in Connections{}                │  syntax (shadowing issues)    │
  └──────────────────────────────────┴───────────────────────────────┘
```

### Anti-Pattern: Signal Loops

```qml
// DANGER: circular signal chain → stack overflow
Item {
    property int a: 0
    property int b: 0

    // ❌ BAD: a changes b, b changes a, infinite loop
    onAChanged: b = a + 1
    onBChanged: a = b + 1

    // ✅ GOOD: guard with a condition
    onAChanged: if (b !== a + 1) b = a + 1
}
```

---

## Summary

```
  ┌─────────────────────────────────────────────────────────────────┐
  │             QML Signals & Signal Handlers  —  At a Glance       │
  ├─────────────────────────────────────────────────────────────────┤
  │                                                                 │
  │  DECLARE (QML)          signal clicked(int x, int y)            │
  │                                                                 │
  │  EMIT    (QML JS)       clicked(mouseX, mouseY)                 │
  │  EMIT    (C++)          emit clicked(event.x(), event.y());     │
  │                                                                 │
  │  HANDLE — same object   onClicked: function(x, y) { ... }       │
  │                                                                 │
  │  HANDLE — cross-object  Connections {                           │
  │                             target: myObject                    │
  │                             function onClicked(x, y) { ... }    │
  │                         }                                       │
  │                                                                 │
  │  HANDLE — dynamic JS    myObject.clicked.connect(handler)       │
  │                         myObject.clicked.disconnect(handler)    │
  │                                                                 │
  │  C++ EXPOSE             Q_OBJECT + signals: void sig(args);     │
  │                         emit sig(args);                         │
  │  C++ RECEIVE QML sig    Connect in C++ via QML engine or        │
  │                         use Q_INVOKABLE slot as handler target  │
  │                                                                 │
  │  PROPERTY SIGNALS       property int x  →  onXChanged auto      │
  │                                                                 │
  ├─────────────────────────────────────────────────────────────────┤
  │  Key Characteristics                                            │
  │  ─────────────────────────────────────────────────────────────  │
  │  • Synchronous delivery within a thread                         │
  │  • Many-to-many: one signal, many handlers                      │
  │  • Signal-to-signal connection supported                        │
  │  • Null target in Connections{} is safe (no error)              │
  │  • C++ Q_SIGNAL automatically visible in QML                    │
  │  • Always disconnect() dynamically created handlers             │
  └─────────────────────────────────────────────────────────────────┘
```

QML signals and signal handlers form the backbone of reactive Qt/QML applications.
By understanding when to use `on<Signal>` (simple, local), `Connections{}` (cross-component,
declarative), and `connect()` (fully programmatic), you can build cleanly decoupled, maintainable
UIs that integrate naturally with C++ business logic through Qt's signal/slot mechanism.