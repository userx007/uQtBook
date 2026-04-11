# 46. State Machine Framework (Qt SCXML / QStateMachine)

**C++ API (`QStateMachine` family)**
- `QStateMachine` lifecycle (`start()` → running → `finished()`)
- `QState` with `assignProperty()` and entry/exit signal actions
- `QSignalTransition` with custom guard conditions via `eventTest()`
- `QEventTransition` for `QEvent`-driven transitions
- `QFinalState` — both top-level and nested (inner completion)
- Hierarchical, parallel, and history states with ASCII diagrams

**Qt SCXML Module**
- SCXML XML format with `<state>`, `<transition>`, `<onentry>`, `<send>`, `<assign>`
- Compile-time generation via `qt_add_statecharts()` CMake
- Runtime dynamic loading via `QScxmlStateMachine::fromFile()`
- ECMAScript data model with guards and retry counters

**QML Declarative API**
- `State` + `PropertyChanges` + animated `Transition`
- `StateGroup` for multiple orthogonal state dimensions
- `StateMachineLoader` to connect SCXML machines to QML bindings

Three practical examples — traffic light, TCP connection manager, and SCXML order processing — all with ASCII state diagrams illustrating the flow.


## Table of Contents

1. [Introduction](#introduction)
2. [Core Concepts](#core-concepts)
3. [QStateMachine](#qstatemachine)
4. [QState](#qstate)
5. [QSignalTransition and QEventTransition](#qsignaltransition-and-qeventtransition)
6. [QFinalState](#qfinalstate)
7. [Hierarchical States](#hierarchical-states)
8. [Parallel States](#parallel-states)
9. [History States](#history-states)
10. [Qt SCXML Module](#qt-scxml-module)
11. [QML State Machine (StateGroup / State / Transition)](#qml-state-machine)
12. [Practical Examples](#practical-examples)
13. [Summary](#summary)

---

## Introduction

A **State Machine** is a computational model that describes a system as a finite set of *states*, *transitions* between those states triggered by *events*, and optional *actions* executed on entry/exit. Qt provides two complementary frameworks for state machines:

- **QStateMachine / QState** — A C++ API in the `QtCore` module for programmatic state machine construction.
- **Qt SCXML** — A separate module that parses W3C SCXML (State Chart XML) documents and executes them at runtime.
- **QML StateGroup / State / Transition** — A declarative QML API for driving UI visual states.

All three are grounded in **Harel Statecharts**, which extend classical FSMs with hierarchy, parallelism, and history.

---

## Core Concepts

```
            Event / Signal
               |
   +-----------v-----------+
   |   Q S t a t e         |
   |  +-----------------+  |     onEntry()
   |  |   entry action  |  |  <-----------+
   |  +-----------------+  |              |
   |  |   internal      |  |   [guard]    |
   |  |   activities    |  |  ----------->  QSignalTransition
   |  +-----------------+  |              |
   |  |   exit  action  |  |  +---------->+
   |  +-----------------+  |  |
   +-----------+-----------+  |
               |              |
               +-- transition-+  -->  next QState
```

Key classes:

| Class                  | Role                                           |
|------------------------|------------------------------------------------|
| `QStateMachine`        | Engine that drives the state chart             |
| `QState`               | A single state node (may contain children)     |
| `QFinalState`          | Terminal state; machine emits `finished()`     |
| `QSignalTransition`    | Fires on a Qt signal                           |
| `QEventTransition`     | Fires on a `QEvent` sent to a `QObject`        |
| `QHistoryState`        | Remembers the last active child state          |
| `QAbstractTransition`  | Base class for custom transitions              |

---

## QStateMachine

`QStateMachine` is the **engine**. It owns a *configuration* — the set of currently active states — and processes events from a queue.

### Lifecycle

```
  construct()
      |
   addState()         -- register top-level states
      |
   setInitialState()  -- nominate the starting state
      |
   start()            -- begin; emits started()
      |
   [running]          -- processes events, fires transitions
      |
   stop() / reaches QFinalState
      |
   finished() / stopped()
```

### Minimal Example

```cpp
#include <QCoreApplication>
#include <QStateMachine>
#include <QState>
#include <QFinalState>
#include <QDebug>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QStateMachine machine;

    // Create states
    QState *stateA = new QState(&machine);
    QState *stateB = new QState(&machine);
    QFinalState *done = new QFinalState(&machine);

    stateA->setObjectName("A");
    stateB->setObjectName("B");

    // Assign properties on entry (any QObject property)
    // (here just debug output via entered/exited signals)
    QObject::connect(stateA, &QState::entered,
        []{ qDebug() << "Entered state A"; });
    QObject::connect(stateB, &QState::entered,
        []{ qDebug() << "Entered state B"; });

    // Transitions (driven programmatically here via postEvent)
    // We use QSignalTransition in a real app; for demo use addTransition(signal, target)
    stateA->addTransition(stateA, &QState::entered, stateB); // immediate demo hop

    stateB->addTransition(stateB, &QState::entered, done);

    // Stop app when machine finishes
    QObject::connect(&machine, &QStateMachine::finished,
                     &app, &QCoreApplication::quit);

    machine.setInitialState(stateA);
    machine.start();

    return app.exec();
}
```

### Property Assignment

A powerful Qt-specific feature: states can automatically set `QObject` properties when entered, and `QStateMachine` will **animate** those changes if a `QPropertyAnimation` is registered.

```cpp
// Assign widget opacity when entering a state
stateVisible->assignProperty(widget, "opacity", 1.0);
stateHidden->assignProperty(widget, "opacity", 0.0);

// Optionally animate the transition
QPropertyAnimation *anim = new QPropertyAnimation(widget, "opacity");
anim->setDuration(300);
machine.addDefaultAnimation(anim);
```

---

## QState

`QState` represents a node in the statechart. It can be a **simple** (leaf) state or a **compound** (parent) state containing child states.

### Creating and Configuring States

```cpp
// Top-level state parented to machine
QState *idle     = new QState(&machine);
QState *running  = new QState(&machine);
QState *error    = new QState(&machine);

idle->setObjectName("Idle");

// Entry / exit actions via signals
QObject::connect(idle, &QState::entered, []{
    qDebug() << "[ENTRY] Idle";
});
QObject::connect(idle, &QState::exited, []{
    qDebug() << "[EXIT]  Idle";
});

// Assign Qt properties on entry
idle->assignProperty(statusLabel, "text", "Idle");
running->assignProperty(statusLabel, "text", "Running");
error->assignProperty(statusLabel, "text", "Error!");
```

### State Diagram — Traffic Light

```
  +-----------------------------------------------+
  |             QStateMachine: trafficLight        |
  |                                                |
  |   +--------+   timerOut   +--------+           |
  |   |  Red   |+------------>| Green  |           |
  |   +--------+              +--------+           |
  |       ^                       |                |
  |       |      timerOut         v                |
  |       |   +-----------+  timerOut              |
  |       +---|  Yellow   |<---------+             |
  |           +-----------+                        |
  +-----------------------------------------------+
```

```cpp
#include <QTimer>
#include <QStateMachine>
#include <QState>

class TrafficLight : public QObject
{
    Q_OBJECT
public:
    explicit TrafficLight(QObject *parent = nullptr)
        : QObject(parent)
    {
        // States
        QState *red    = new QState(&m_machine);
        QState *green  = new QState(&m_machine);
        QState *yellow = new QState(&m_machine);

        // Property assignments (assume a QLabel* m_label)
        red->assignProperty(   this, "color", "Red");
        green->assignProperty( this, "color", "Green");
        yellow->assignProperty(this, "color", "Yellow");

        // Transitions driven by a QTimer
        // red -> green after 3 s
        QTimer *redTimer = new QTimer(this);
        redTimer->setInterval(3000);
        redTimer->setSingleShot(false);
        connect(red,   &QState::entered,  redTimer,   &QTimer::start);
        connect(red,   &QState::exited,   redTimer,   &QTimer::stop);
        red->addTransition(redTimer, &QTimer::timeout, green);

        // green -> yellow after 2 s
        QTimer *greenTimer = new QTimer(this);
        greenTimer->setInterval(2000);
        connect(green, &QState::entered,  greenTimer, &QTimer::start);
        connect(green, &QState::exited,   greenTimer, &QTimer::stop);
        green->addTransition(greenTimer, &QTimer::timeout, yellow);

        // yellow -> red after 1 s
        QTimer *yellowTimer = new QTimer(this);
        yellowTimer->setInterval(1000);
        connect(yellow, &QState::entered, yellowTimer, &QTimer::start);
        connect(yellow, &QState::exited,  yellowTimer, &QTimer::stop);
        yellow->addTransition(yellowTimer, &QTimer::timeout, red);

        m_machine.setInitialState(red);
        m_machine.start();
    }

    Q_PROPERTY(QString color READ color WRITE setColor NOTIFY colorChanged)
    QString color() const { return m_color; }
    void setColor(const QString &c) {
        if (m_color != c) { m_color = c; emit colorChanged(c); }
    }

signals:
    void colorChanged(const QString &color);

private:
    QStateMachine m_machine;
    QString m_color;
};
```

---

## QSignalTransition and QEventTransition

### QSignalTransition

`QSignalTransition` fires when a specific signal is emitted on a specific sender.

```cpp
// Form: state->addTransition(sender, &Sender::signal, targetState)
// This is a convenience wrapper returning a QSignalTransition*

QPushButton *startBtn = new QPushButton("Start");
QPushButton *stopBtn  = new QPushButton("Stop");

QSignalTransition *t1 = idleState->addTransition(startBtn, &QPushButton::clicked, runningState);
QSignalTransition *t2 = runningState->addTransition(stopBtn,  &QPushButton::clicked, idleState);

// Custom guard: subclass QSignalTransition and override eventTest()
class GuardedTransition : public QSignalTransition
{
public:
    GuardedTransition(QObject *sender, const char *signal,
                      QState *source, QState *target,
                      std::function<bool()> guard)
        : QSignalTransition(sender, signal, source)
        , m_guard(std::move(guard))
    {
        setTargetState(target);
    }
protected:
    bool eventTest(QEvent *e) override {
        return QSignalTransition::eventTest(e) && m_guard();
    }
private:
    std::function<bool()> m_guard;
};

// Usage: only transition if temperature > threshold
auto *guardedT = new GuardedTransition(
    sensor, SIGNAL(valueChanged(int)),
    activeState, errorState,
    [sensor]{ return sensor->value() > 100; }
);
```

### QEventTransition

`QEventTransition` fires when a `QEvent` of a specific type is delivered to a `QObject`.

```cpp
// Transition when a widget receives a mouse press
QEventTransition *press = new QEventTransition(button, QEvent::MouseButtonPress);
press->setTargetState(highlightedState);
normalState->addTransition(press);

QEventTransition *release = new QEventTransition(button, QEvent::MouseButtonRelease);
release->setTargetState(normalState);
highlightedState->addTransition(release);
```

### Custom Transition (subclassing QAbstractTransition)

```cpp
class TimeoutTransition : public QAbstractTransition
{
    Q_OBJECT
public:
    explicit TimeoutTransition(int msec, QState *source)
        : QAbstractTransition(source)
        , m_timer(new QTimer(this))
    {
        m_timer->setInterval(msec);
        m_timer->setSingleShot(true);

        // Restart timer on source entry/exit
        connect(source, &QState::entered, m_timer, [this]{ m_timer->start(); });
        connect(source, &QState::exited,  m_timer, &QTimer::stop);

        connect(m_timer, &QTimer::timeout, this, [this]{
            QStateMachine::SignalEvent *ev =
                new QStateMachine::SignalEvent(m_timer, QMetaMethod(), {});
            Q_UNUSED(ev);
            machine()->postEvent(new QEvent(QEvent::Type(QEvent::User + 1)));
        });
    }

protected:
    bool eventTest(QEvent *e) override {
        return e->type() == QEvent::Type(QEvent::User + 1);
    }
    void onTransition(QEvent *) override {}

private:
    QTimer *m_timer;
};
```

---

## QFinalState

`QFinalState` is a terminal node. When the machine enters a `QFinalState` that is a direct child of the machine itself, `QStateMachine::finished()` is emitted.

```
  [Initial] --start()--> [Processing] --done--> [QFinalState]
                                                       |
                                           machine.finished() emitted
```

```cpp
QStateMachine machine;

QState      *processing = new QState(&machine);
QFinalState *done       = new QFinalState(&machine);

// Transition to final state when work signal fires
processing->addTransition(worker, &Worker::finished, done);

// React to completion
QObject::connect(&machine, &QStateMachine::finished, &app, []{
    qDebug() << "Machine finished — cleaning up";
    QCoreApplication::quit();
});

machine.setInitialState(processing);
machine.start();
```

### Nested Final States

If a compound state contains a `QFinalState`, the *parent state* emits its `finished()` signal when that child is reached. This lets outer transitions be triggered by inner completion:

```
  +---[ Wizard ]-----------------------------------+
  |  [Step1] --> [Step2] --> [Step3] --> [Done*]   |
  +------------------------------------------------+
         |                                |
         |  Wizard::finished()            |
         +--------------------------------+--> [QFinalState of machine]

  * Done is a QFinalState child of Wizard state
```

```cpp
QState      *wizard = new QState(&machine);
QState      *step1  = new QState(wizard);
QState      *step2  = new QState(wizard);
QFinalState *wizDone = new QFinalState(wizard);   // inner final

wizard->setInitialState(step1);

step1->addTransition(nextBtn, &QPushButton::clicked, step2);
step2->addTransition(nextBtn, &QPushButton::clicked, wizDone);

// wizDone reached -> wizard emits finished() -> outer transition fires
QState *afterWizard = new QState(&machine);
wizard->addTransition(wizard, &QState::finished, afterWizard);
```

---

## Hierarchical States

Hierarchical (compound) states allow common transitions and actions to be factored into a parent state, avoiding duplication.

### Diagram

```
  +------ Operational --------------------------------+
  |                                                   |
  |  [Idle] ---start---> [Running] ---pause---> [Paused]
  |    ^                    |                         |
  |    +------stop----------+                         |
  |                                                   |
  +---------------------------------------------------+
       |
     error (from ANY child) --> [Error]
```

```cpp
QStateMachine machine;

QState *operational = new QState(&machine);    // parent
QState *idle        = new QState(operational);
QState *running     = new QState(operational);
QState *paused      = new QState(operational);

QState      *errorState = new QState(&machine);
QFinalState *finalState = new QFinalState(&machine);

operational->setInitialState(idle);

// Transitions within operational
idle->addTransition(   startBtn, &QPushButton::clicked, running);
running->addTransition(stopBtn,  &QPushButton::clicked, idle);
running->addTransition(pauseBtn, &QPushButton::clicked, paused);
paused->addTransition( pauseBtn, &QPushButton::clicked, running); // toggle

// Error transition on the PARENT — applies to all children
operational->addTransition(engine, &Engine::errorOccurred, errorState);

errorState->addTransition(resetBtn, &QPushButton::clicked, operational);

machine.setInitialState(operational);
machine.start();
```

---

## Parallel States

`QState::ParallelStates` activates **all** children simultaneously. All child regions run concurrently and independently.

```
  +------- ParallelGroup ----------------------------+
  |                                                  |
  |  Region A:  [A1] <--event1--> [A2]               |
  |                                                  |
  |  Region B:  [B1] <--event2--> [B2]               |
  |                                                  |
  +--------------------------------------------------+
```

```cpp
// Create a parallel state
QState *parallel = new QState(QState::ParallelStates, &machine);

// Region A
QState *regionA = new QState(parallel);
QState *a1 = new QState(regionA);
QState *a2 = new QState(regionA);
regionA->setInitialState(a1);
a1->addTransition(sensorA, &Sensor::triggered, a2);
a2->addTransition(sensorA, &Sensor::triggered, a1);

// Region B — runs independently of A
QState *regionB = new QState(parallel);
QState *b1 = new QState(regionB);
QState *b2 = new QState(regionB);
regionB->setInitialState(b1);
b1->addTransition(sensorB, &Sensor::triggered, b2);
b2->addTransition(sensorB, &Sensor::triggered, b1);

machine.setInitialState(parallel);
machine.start();
// Both regions are active simultaneously; each responds to its own event.
```

---

## History States

`QHistoryState` remembers the last active child of a compound state so that re-entering resumes from where it left off.

```
  [Running] (compound)
    |
    +-- [Downloading] <-- history restores to here on re-entry
    +-- [Installing]
    +-- [Verifying]

  [Paused] -- resume --> [Running/History]
```

```cpp
QState *running  = new QState(&machine);
QState *paused   = new QState(&machine);

QState *downloading = new QState(running);
QState *installing  = new QState(running);
QState *verifying   = new QState(running);

running->setInitialState(downloading);

// Shallow history — remembers direct child only
QHistoryState *runHistory = new QHistoryState(running);
runHistory->setDefaultState(downloading); // fallback if never visited

// Transition: pause interrupts running
running->addTransition(pauseBtn, &QPushButton::clicked, paused);
// Resume: go back to wherever we left off
paused->addTransition(resumeBtn, &QPushButton::clicked, runHistory);

// Deep history — remembers entire sub-configuration
QHistoryState *deepHistory = new QHistoryState(QHistoryState::DeepHistory, running);
deepHistory->setDefaultState(downloading);
```

---

## Qt SCXML Module

The `Qt SCXML` module lets you define state machines **declaratively** in XML (W3C SCXML format) and compile them into C++ classes, or load them dynamically at runtime.

### Typical SCXML File (`trafficlight.scxml`)

```xml
<?xml version="1.0" encoding="UTF-8"?>
<scxml xmlns="http://www.w3.org/2005/07/scxml"
       version="1.0" initial="red">

  <state id="red">
    <onentry>
      <send event="timeout" delay="3s"/>
    </onentry>
    <transition event="timeout" target="green"/>
  </state>

  <state id="green">
    <onentry>
      <send event="timeout" delay="2s"/>
    </onentry>
    <transition event="timeout" target="yellow"/>
  </state>

  <state id="yellow">
    <onentry>
      <send event="timeout" delay="1s"/>
    </onentry>
    <transition event="timeout" target="red"/>
  </state>

</scxml>
```

### CMake Integration (compile-time generation)

```cmake
find_package(Qt6 REQUIRED COMPONENTS Scxml)

qt_add_statecharts(myapp
    trafficlight.scxml
)

target_link_libraries(myapp PRIVATE Qt6::Scxml)
```

This generates `trafficlight.h` / `trafficlight.cpp` with a class derived from `QScxmlStateMachine`.

### Using the Generated Class

```cpp
#include "trafficlight.h"
#include <QScxmlStateMachine>

TrafficLight machine;

// Connect to state-entered signals (generated per state ID)
QObject::connect(&machine, &TrafficLight::redChanged,
    [](bool active){ if (active) qDebug() << "Red light on"; });

QObject::connect(&machine, &TrafficLight::greenChanged,
    [](bool active){ if (active) qDebug() << "Green light on"; });

machine.start();
```

### Dynamic Loading (runtime SCXML)

```cpp
#include <QScxmlStateMachine>

auto *machine = QScxmlStateMachine::fromFile("trafficlight.scxml");
if (!machine || machine->parseErrors().isEmpty() == false) {
    qWarning() << machine->parseErrors();
    return;
}

// Connect dynamically using string-based state names
machine->connectToState("red", [](bool active){
    if (active) qDebug() << "State: Red";
});

machine->connectToEvent("timeout", [](const QScxmlEvent &e){
    qDebug() << "Event:" << e.name();
});

machine->start();
```

### SCXML Data Model (ECMAScript variables)

```xml
<scxml xmlns="http://www.w3.org/2005/07/scxml"
       datamodel="ecmascript" initial="idle">

  <datamodel>
    <data id="retries" expr="0"/>
  </datamodel>

  <state id="idle">
    <transition event="connect" target="connecting"/>
  </state>

  <state id="connecting">
    <transition event="success" target="connected"/>
    <transition event="failure" cond="retries &lt; 3" target="connecting">
      <assign location="retries" expr="retries + 1"/>
    </transition>
    <transition event="failure" cond="retries &gt;= 3" target="failed"/>
  </state>

  <state id="connected"/>
  <final id="failed"/>
</scxml>
```

---

## QML State Machine

QML provides a declarative, binding-friendly API for state machines, tightly integrated with the visual property system.

### Core QML Types

| Type              | Purpose                                              |
|-------------------|------------------------------------------------------|
| `StateGroup`      | Container for states; attached to a non-Item object  |
| `State`           | A named configuration of property changes            |
| `Transition`      | Animated change between named states                 |
| `PropertyChanges` | Declares property values active in a state           |
| `AnchorChanges`   | Changes anchors in a state                           |

### Simple Button State Example

```
  State diagram:
  
  [normal] --pressed--> [highlighted] --released--> [normal]
                                                       |
                                              (hover optional)
```

```qml
// Button.qml
import QtQuick 2.15

Rectangle {
    id: root
    width: 120; height: 40
    radius: 6
    color: "steelblue"

    property string currentState: "normal"

    Text {
        anchors.centerIn: parent
        text: "Click me"
        color: "white"
    }

    // --- States ---
    states: [
        State {
            name: "normal"
            PropertyChanges { target: root; color: "steelblue"; scale: 1.0 }
        },
        State {
            name: "hovered"
            PropertyChanges { target: root; color: "#4a90d9"; scale: 1.02 }
        },
        State {
            name: "pressed"
            PropertyChanges { target: root; color: "#2c5f8a"; scale: 0.97 }
        }
    ]

    // --- Transitions ---
    transitions: [
        Transition {
            from: "*"; to: "hovered"
            NumberAnimation { properties: "scale, opacity"; duration: 120 }
            ColorAnimation { duration: 120 }
        },
        Transition {
            from: "*"; to: "pressed"
            NumberAnimation { properties: "scale"; duration: 80 }
            ColorAnimation { duration: 80 }
        },
        Transition {
            from: "pressed"; to: "normal"
            NumberAnimation { properties: "scale"; duration: 200; easing.type: Easing.OutBounce }
        }
    ]

    MouseArea {
        anchors.fill: parent
        hoverEnabled: true
        onEntered:  root.state = "hovered"
        onExited:   root.state = "normal"
        onPressed:  root.state = "pressed"
        onReleased: root.state = "hovered"
    }
}
```

### StateGroup — Multiple Orthogonal States

A single `Item` can only have one `state` property, but `StateGroup` allows **multiple independent state dimensions**.

```qml
Item {
    id: panel
    width: 300; height: 200

    // Dimension 1: visibility
    StateGroup {
        id: visibilityGroup
        states: [
            State { name: "visible";   PropertyChanges { target: panel; opacity: 1.0 } },
            State { name: "invisible"; PropertyChanges { target: panel; opacity: 0.0 } }
        ]
        transitions: Transition {
            NumberAnimation { property: "opacity"; duration: 250 }
        }
        state: "visible"
    }

    // Dimension 2: selection
    StateGroup {
        id: selectionGroup
        states: [
            State { name: "selected";
                PropertyChanges { target: border; color: "orange"; width: 3 } },
            State { name: "unselected";
                PropertyChanges { target: border; color: "transparent"; width: 0 } }
        ]
        state: "unselected"
    }

    Rectangle {
        id: border
        anchors.fill: parent
        color: "transparent"
        border.color: "orange"
        border.width: 0
        radius: 4
    }
}
```

### QML + Qt SCXML Integration

```qml
import QtScxml 5.15

Item {
    StateMachineLoader {
        id: loader
        source: "trafficlight.scxml"
    }

    // Bind UI to SCXML states
    Rectangle {
        id: redLight
        color: loader.stateMachine && loader.stateMachine.activeStateNames.includes("red")
               ? "red" : "darkred"
    }

    // Send events into the machine
    Button {
        text: "Force Green"
        onClicked: loader.stateMachine.submitEvent("forceGreen")
    }
}
```

---

## Practical Examples

### Example 1 — TCP Connection Manager

```
  ASCII State Diagram:

  +-------------------------------------------------------------+
  |                QStateMachine: ConnectionManager             |
  |                                                             |
  |  [Disconnected]                                             |
  |       |                                                     |
  |  connectRequested                                           |
  |       |                                                     |
  |       v                                                     |
  |  [Connecting] ---timeout/error---> [Error]                  |
  |       |                               |                     |
  |  connected                       retryClicked               |
  |       |                               |                     |
  |       v                               |                     |
  |  [Connected] <------------------------+                     |
  |       |                                                     |
  |  disconnected / error                                       |
  |       |                                                     |
  |       v                                                     |
  |  [Disconnected]                                             |
  +-------------------------------------------------------------+
```

```cpp
#include <QStateMachine>
#include <QState>
#include <QFinalState>
#include <QTimer>
#include <QTcpSocket>

class ConnectionManager : public QObject
{
    Q_OBJECT
public:
    explicit ConnectionManager(QObject *parent = nullptr)
        : QObject(parent)
        , m_socket(new QTcpSocket(this))
        , m_connectTimer(new QTimer(this))
    {
        m_connectTimer->setInterval(5000); // 5s connection timeout
        m_connectTimer->setSingleShot(true);

        // ---- States ----
        auto *disconnected = new QState(&m_machine);
        auto *connecting   = new QState(&m_machine);
        auto *connected    = new QState(&m_machine);
        auto *error        = new QState(&m_machine);

        disconnected->setObjectName("Disconnected");
        connecting->setObjectName("Connecting");
        connected->setObjectName("Connected");
        error->setObjectName("Error");

        // ---- Entry/Exit actions ----
        connect(connecting, &QState::entered, this, [this]{
            qDebug() << "Connecting to host...";
            m_socket->connectToHost("example.com", 8080);
            m_connectTimer->start();
        });
        connect(connecting, &QState::exited, m_connectTimer, &QTimer::stop);

        connect(connected, &QState::entered, this, [this]{
            qDebug() << "Connected!";
            emit connectionEstablished();
        });
        connect(error, &QState::entered, this, [this]{
            qDebug() << "Error:" << m_socket->errorString();
            m_socket->abort();
        });

        // ---- Transitions ----
        // disconnected -> connecting
        disconnected->addTransition(this, &ConnectionManager::connectRequested, connecting);

        // connecting -> connected (TCP handshake done)
        connecting->addTransition(m_socket, &QTcpSocket::connected, connected);

        // connecting -> error (socket error or timeout)
        connecting->addTransition(m_socket,
            QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::errorOccurred), error);
        connecting->addTransition(m_connectTimer, &QTimer::timeout, error);

        // connected -> disconnected (graceful close)
        connected->addTransition(m_socket, &QTcpSocket::disconnected, disconnected);

        // connected -> error (runtime error)
        connected->addTransition(m_socket,
            QOverload<QAbstractSocket::SocketError>::of(&QTcpSocket::errorOccurred), error);

        // error -> disconnected (manual retry)
        error->addTransition(this, &ConnectionManager::retryRequested, connecting);

        m_machine.setInitialState(disconnected);
        m_machine.start();
    }

    bool isConnected() const {
        return m_machine.configuration().contains(
            m_machine.findChild<QState*>("Connected"));
    }

public slots:
    void connectToServer() { emit connectRequested(); }
    void retry()           { emit retryRequested(); }

signals:
    void connectRequested();
    void retryRequested();
    void connectionEstablished();

private:
    QStateMachine m_machine;
    QTcpSocket   *m_socket;
    QTimer       *m_connectTimer;
};
```

### Example 2 — Animated UI Panel (QML)

```
  ASCII State Diagram:

  [collapsed] ---expandClicked---> [expanded]
      ^                                |
      +--------collapseClicked---------+

  Properties that change:
    height:  80    <-->  300
    opacity: 0.6   <-->  1.0
    icon rotation: 0 <-> 180 degrees
```

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    id: panel
    width: 400
    height: 80          // default (collapsed)
    color: "#1e2d3e"
    radius: 8
    clip: true

    // Arrow icon that rotates
    Text {
        id: arrow
        anchors { right: parent.right; rightMargin: 16; verticalCenter: header.verticalCenter }
        text: "\u25BC"  // ▼
        color: "white"
        font.pixelSize: 14
        rotation: 0
    }

    Rectangle {
        id: header
        width: parent.width; height: 80
        color: "transparent"

        Text {
            anchors { left: parent.left; leftMargin: 16; verticalCenter: parent.verticalCenter }
            text: "Details"
            color: "white"
            font.pixelSize: 16; font.bold: true
        }

        MouseArea {
            anchors.fill: parent
            onClicked: panel.state = (panel.state === "expanded") ? "" : "expanded"
        }
    }

    Column {
        anchors { top: header.bottom; left: parent.left; right: parent.right; margins: 16 }
        spacing: 8
        opacity: panel.state === "expanded" ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: 200 } }

        Text { text: "Item 1"; color: "#aac" }
        Text { text: "Item 2"; color: "#aac" }
        Text { text: "Item 3"; color: "#aac" }
    }

    states: [
        State {
            name: "expanded"
            PropertyChanges { target: panel;  height: 300; opacity: 1.0 }
            PropertyChanges { target: arrow;  rotation: 180 }
        }
    ]

    transitions: [
        Transition {
            to: "expanded"
            NumberAnimation { target: panel; property: "height";   duration: 300; easing.type: Easing.OutCubic }
            NumberAnimation { target: arrow; property: "rotation"; duration: 300; easing.type: Easing.OutCubic }
        },
        Transition {
            from: "expanded"; to: ""
            NumberAnimation { target: panel; property: "height";   duration: 250; easing.type: Easing.InCubic }
            NumberAnimation { target: arrow; property: "rotation"; duration: 250; easing.type: Easing.InCubic }
        }
    ]
}
```

### Example 3 — SCXML-Driven Order Processing

```
  ASCII State Diagram (SCXML):

  [pending] ---submit----> [processing]
                               |       \
                           success    failure
                               |          \
                           [shipped]    [cancelled]
                               |
                           delivered
                               |
                           [completed*]   (* = QFinalState)
```

```xml
<!-- order.scxml -->
<?xml version="1.0" encoding="UTF-8"?>
<scxml xmlns="http://www.w3.org/2005/07/scxml"
       version="1.0"
       datamodel="ecmascript"
       initial="pending">

  <datamodel>
    <data id="orderId"  expr="''"/>
    <data id="attempts" expr="0"/>
  </datamodel>

  <state id="pending">
    <transition event="submit" target="processing">
      <assign location="orderId" expr="_event.data.id"/>
    </transition>
  </state>

  <state id="processing">
    <onentry>
      <log expr="'Processing order: ' + orderId"/>
    </onentry>
    <transition event="payment.success" target="shipped"/>
    <transition event="payment.failure" cond="attempts &lt; 3" target="processing">
      <assign location="attempts" expr="attempts + 1"/>
      <send event="retry.payment" delay="2s"/>
    </transition>
    <transition event="payment.failure" cond="attempts &gt;= 3" target="cancelled"/>
  </state>

  <state id="shipped">
    <transition event="delivery.confirmed" target="completed"/>
  </state>

  <state id="cancelled">
    <onentry>
      <send event="notify.customer" namelist="orderId"/>
    </onentry>
  </state>

  <final id="completed">
    <onentry>
      <log expr="'Order ' + orderId + ' completed.'"/>
    </onentry>
  </final>
</scxml>
```

```cpp
// C++ host
#include <QScxmlStateMachine>

auto *orderMachine = QScxmlStateMachine::fromFile("order.scxml");

orderMachine->connectToState("processing", [](bool active){
    if (active) statusBar->showMessage("Processing payment...");
});
orderMachine->connectToState("shipped", [](bool active){
    if (active) statusBar->showMessage("Order shipped!");
});
orderMachine->connectToState("cancelled", [](bool active){
    if (active) { statusBar->showMessage("Order cancelled."); }
});
orderMachine->connectToState("completed", [](bool active){
    if (active) { statusBar->showMessage("Delivered. Thank you!"); }
});

orderMachine->start();

// Submit order
QVariantMap data;
data["id"] = "ORD-2024-001";
orderMachine->submitEvent("submit", data);

// Simulate payment result
orderMachine->submitEvent("payment.success");
```

---

## Summary

The Qt State Machine Framework offers a layered toolkit for managing application logic and UI state:

### QStateMachine / QState (C++ API)

- `QStateMachine` is the **event-processing engine**. Call `start()` after configuring states and transitions; stop with `stop()` or by reaching a `QFinalState`.
- `QState` is a node that can be **simple** (leaf) or **compound** (parent). Use `assignProperty()` to bind state entry to `QObject` property changes, and optionally pair with `QPropertyAnimation` for smooth visual transitions.
- `QSignalTransition` fires on Qt signals (most common case). `QEventTransition` fires on `QEvent` delivery. Both can be subclassed to add **guard conditions** via `eventTest()`.
- `QFinalState` terminates a machine or sub-machine, emitting `finished()`. Nested finals enable modular, composable state sub-charts.
- **Hierarchy** factors shared transitions onto parent states; **parallelism** (`QState::ParallelStates`) runs orthogonal regions concurrently; **history** (`QHistoryState`) restores prior sub-configurations on re-entry.

### Qt SCXML

- Machines are described in **W3C SCXML XML** files, decoupled from C++ code.
- `qt_add_statecharts()` compiles SCXML to strongly-typed C++ classes at build time (preferred for production).
- `QScxmlStateMachine::fromFile()` enables **dynamic, runtime loading** for plugin-like architectures.
- Supports ECMAScript and null data models, `<send>` for delayed events, and `<assign>` / `<foreach>` for data manipulation inside the chart.

### QML State / StateGroup / Transition

- `State` + `PropertyChanges` declaratively define visual configurations; the engine interpolates between them automatically.
- `Transition` with `NumberAnimation`, `ColorAnimation`, etc. provides smooth, easing-curve-driven animations between states — zero manual timer code.
- `StateGroup` allows **multiple independent state axes** on a single `Item` (e.g., `visibilityGroup` + `selectionGroup`), avoiding combinatorial state explosion.
- SCXML machines can be loaded into QML via `StateMachineLoader` and bound directly to UI properties, combining the power of hierarchical statecharts with declarative property bindings.

### When to Use Which

| Need                                             | Recommended Approach         |
|--------------------------------------------------|------------------------------|
| Simple UI toggle / hover / press states          | QML `State` + `Transition`   |
| Multiple orthogonal UI dimensions                | QML `StateGroup`             |
| Application logic in C++, widget/console apps    | `QStateMachine` / `QState`   |
| Complex hierarchical logic, team collaboration   | Qt SCXML (compile-time)      |
| Pluggable / user-scriptable state machines       | Qt SCXML (runtime loading)   |
| Tightly integrated SCXML + QML UI               | `StateMachineLoader` in QML  |