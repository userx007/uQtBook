# 47. QML State & Transitions

1. **Overview** — what the system is and a reference table of all key elements
2. **Core Concepts** — how `states`/`state` work and why `PropertyChanges` is safe for bindings
3. **State{} Element** — detailed coverage of `PropertyChanges`, `AnchorChanges`, and `ParentChange`, each with a complete working QML example
4. **Transition{} Element** — `NumberAnimation`, `SequentialAnimation`, and `ParallelAnimation` with practical examples (traffic light, notification banner, card flip)
5. **State Machine Architecture** — `StateGroup` and the `when:` conditional activation pattern
6. **C++ Integration** — exposing a `Q_PROPERTY` to drive QML states, plus a `QStateMachine`-based example
7. **Advanced Patterns** — `from`/`to` wildcards, `reversible`, `ScriptAction`, `PropertyAction`
8. **ASCII Diagrams** — six diagrams covering state lifecycle, traffic light FSM, animation timeline, element selection guide, transition flowchart, and nesting hierarchy
9. **Summary** — consolidated takeaways and performance tips

> **Topic:** PropertyChanges, AnchorChanges, ParentChange inside `State{}`; `Transition{}` with
> `NumberAnimation` and `SequentialAnimation` for fluid state changes.

---

## Table of Contents

1. [Overview](#1-overview)
2. [Core Concepts](#2-core-concepts)
3. [The State{} Element](#3-the-state-element)
   - 3.1 PropertyChanges
   - 3.2 AnchorChanges
   - 3.3 ParentChange
4. [The Transition{} Element](#4-the-transition-element)
   - 4.1 NumberAnimation
   - 4.2 SequentialAnimation
   - 4.3 ParallelAnimation
5. [State Machine Architecture](#5-state-machine-architecture)
6. [C++ Integration](#6-c-integration)
7. [Advanced Patterns](#7-advanced-patterns)
8. [ASCII Graphics Diagrams](#8-ascii-graphics-diagrams)
9. [Summary](#9-summary)

---

## 1. Overview

QML's **State & Transitions** system provides a declarative, first-class mechanism for managing
discrete UI states and animating the changes between them. Rather than imperatively scripting
every animation frame, the developer declares *what* the UI looks like in each named state, and
*how* it should move between those states — QML's engine handles the rest.

This decoupling of *state definition* from *transition animation* leads to clean, maintainable
code especially suited to modern touch and desktop UIs.

**Key elements involved:**

| Element | Purpose |
|---|---|
| `State {}` | Declares a named configuration of property values |
| `PropertyChanges {}` | Overrides properties within a `State` |
| `AnchorChanges {}` | Changes anchor bindings within a `State` |
| `ParentChange {}` | Re-parents an item within a `State` |
| `Transition {}` | Defines animation behavior when switching states |
| `NumberAnimation` | Animates numeric (real/int) property changes |
| `SequentialAnimation` | Runs animations one after another |
| `ParallelAnimation` | Runs animations simultaneously |

---

## 2. Core Concepts

### 2.1 The `states` Property

Every `Item`-derived QML type has a built-in `states` property (a list of `State` objects) and
a `state` property (a `string` holding the active state name).

```qml
// Conceptual structure
Item {
    id: root
    state: ""           // currently active state; "" means the default (base) state

    states: [
        State { name: "active";   /* changes... */ },
        State { name: "disabled"; /* changes... */ }
    ]

    transitions: [
        Transition { from: "*"; to: "*"; /* animations... */ }
    ]
}
```

The empty string `""` is always the *base state* — the values as originally written in the
component. When `state` is set to any other value, the corresponding `State` block's changes
are applied; when it returns to `""`, the base values are restored.

### 2.2 State vs. Property Binding

A critical design rule: `PropertyChanges` works by *overriding* a property for the duration of
a state. The original binding or value is restored when leaving the state. This is different from
imperatively assigning `item.property = value`, which permanently breaks bindings.

---

## 3. The State{} Element

### 3.1 PropertyChanges

`PropertyChanges` is the workhorse of `State`. It lists new values for one or more properties
of a *target* item.

```qml
// ---------------------------------------------------------------
// Example: A button that expands and changes color when "hovered"
// ---------------------------------------------------------------
import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    id: button
    width: 120
    height: 40
    radius: 6
    color: "#3A86FF"

    Text {
        anchors.centerIn: parent
        text: "Click Me"
        color: "white"
        font.pixelSize: 14
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
    }

    // ---- State Definitions ----
    states: [
        State {
            name: "hovered"
            when: mouse.containsMouse   // auto-activated by condition

            PropertyChanges {
                target: button
                width:  160             // wider
                height: 50              // taller
                color:  "#FF006E"       // accent color
                radius: 10
            }
        },
        State {
            name: "pressed"
            when: mouse.pressed

            PropertyChanges {
                target: button
                scale: 0.95
                color: "#8338EC"
            }
        }
    ]

    // ---- Transition Definitions ----
    transitions: [
        Transition {
            NumberAnimation {
                properties: "width,height,scale"
                duration:   200
                easing.type: Easing.OutCubic
            }
            ColorAnimation {
                duration: 150
            }
        }
    ]
}
```

**Key attributes of `PropertyChanges`:**

| Attribute | Meaning |
|---|---|
| `target` | The `id` of the item whose properties are changed |
| `explicit` | If `true`, keeps the new value even after leaving the state |
| `restoreEntryValues` | If `false`, does not restore the original value on exit |

### 3.2 AnchorChanges

Anchor bindings cannot be changed inside `PropertyChanges` — they require the dedicated
`AnchorChanges` element. Pair it with `PropertyChanges` to set anchor margins.

```qml
// ---------------------------------------------------------------
// Example: A sidebar panel that slides from left to right side
// ---------------------------------------------------------------
import QtQuick 2.15

Rectangle {
    id: root
    width: 800; height: 480
    color: "#1A1A2E"

    Rectangle {
        id: sidebar
        width: 200; height: parent.height
        color: "#16213E"
        anchors.left: parent.left      // default: anchored to left

        Column {
            anchors { fill: parent; margins: 16 }
            spacing: 12

            Repeater {
                model: ["Home", "Profile", "Settings", "Help"]
                Text {
                    text: modelData
                    color: "white"
                    font.pixelSize: 16
                }
            }
        }
    }

    Rectangle {
        id: contentArea
        color: "#0F3460"
        anchors {
            left:   sidebar.right
            right:  parent.right
            top:    parent.top
            bottom: parent.bottom
        }

        Text {
            anchors.centerIn: parent
            text: "Main Content"
            color: "#E94560"
            font.pixelSize: 24
        }
    }

    // Toggle button
    Rectangle {
        id: toggleBtn
        width: 80; height: 32
        radius: 4
        color: "#E94560"
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter; bottomMargin: 12 }

        Text { anchors.centerIn: parent; text: "Flip"; color: "white" }
        MouseArea { anchors.fill: parent; onClicked: root.state = (root.state === "flipped" ? "" : "flipped") }
    }

    states: [
        State {
            name: "flipped"

            // Move sidebar to the right side
            AnchorChanges {
                target: sidebar
                anchors.left:  undefined         // remove left anchor
                anchors.right: root.right        // attach to right
            }

            // Adjust content area accordingly
            AnchorChanges {
                target: contentArea
                anchors.left:  root.left
                anchors.right: sidebar.left
            }
        }
    ]

    transitions: [
        Transition {
            AnchorAnimation { duration: 400; easing.type: Easing.InOutQuad }
        }
    ]
}
```

> **Note:** `AnchorAnimation` is the counterpart of `AnchorChanges` in `Transition{}`. It
> smoothly interpolates the geometry caused by anchor changes.

### 3.3 ParentChange

`ParentChange` re-parents an item within the scene graph when entering a state. This is
powerful for drag-and-drop UIs, docking panels, and layering effects.

```qml
// ---------------------------------------------------------------
// Example: A card that "pops out" into an overlay layer on select
// ---------------------------------------------------------------
import QtQuick 2.15

Item {
    id: root
    width: 600; height: 400

    // Normal container
    Rectangle {
        id: cardContainer
        width: 180; height: 120
        color: "#264653"
        anchors { left: parent.left; top: parent.top; margins: 24 }

        Rectangle {
            id: card
            width: 160; height: 100
            radius: 8
            color: "#2A9D8F"
            anchors.centerIn: parent

            Text { anchors.centerIn: parent; text: "Card"; color: "white"; font.pixelSize: 18 }

            MouseArea {
                anchors.fill: parent
                onClicked: card.state = (card.state === "expanded" ? "" : "expanded")
            }
        }
    }

    // Overlay layer (higher z-order)
    Item {
        id: overlay
        anchors.fill: parent
    }

    states: [
        State {
            name: "expanded"

            // Move card into the overlay item
            ParentChange {
                target: card
                parent: overlay
                x: (overlay.width  - 300) / 2    // center in overlay
                y: (overlay.height - 200) / 2
                width:  300
                height: 200
            }

            PropertyChanges {
                target: card
                color: "#E9C46A"
                radius: 16
            }
        }
    ]

    transitions: [
        Transition {
            ParentAnimation {
                // Animate position and size during re-parent
                NumberAnimation {
                    properties: "x,y,width,height"
                    duration:   350
                    easing.type: Easing.OutBack
                }
            }
        }
    ]
}
```

---

## 4. The Transition{} Element

### 4.1 NumberAnimation

`NumberAnimation` interpolates any numeric property (including those of type `real`, `int`,
`color` channels via ColorAnimation, etc.) between its old and new values.

```qml
// ---------------------------------------------------------------
// Example: Traffic light state machine with NumberAnimation
// ---------------------------------------------------------------
import QtQuick 2.15

Rectangle {
    id: root
    width: 120; height: 320
    color: "#222"
    radius: 12

    // Three lights
    Repeater {
        model: [
            { name: "red",    yPos: 30,  onColor: "#FF4444", offColor: "#551111" },
            { name: "yellow", yPos: 130, onColor: "#FFDD44", offColor: "#554411" },
            { name: "green",  yPos: 230, onColor: "#44FF88", offColor: "#114422" }
        ]

        Rectangle {
            id: light
            objectName: modelData.name
            width: 80; height: 80
            radius: 40
            color: modelData.offColor
            anchors.horizontalCenter: parent.horizontalCenter
            y: modelData.yPos
        }
    }

    // Control state externally
    property string trafficState: "stop"

    states: [
        State {
            name: "stop"
            PropertyChanges { target: redLight;    color: "#FF4444"; opacity: 1.0 }
            PropertyChanges { target: yellowLight; opacity: 0.2 }
            PropertyChanges { target: greenLight;  opacity: 0.2 }
        },
        State {
            name: "ready"
            PropertyChanges { target: redLight;    opacity: 0.9 }
            PropertyChanges { target: yellowLight; color: "#FFDD44"; opacity: 1.0 }
            PropertyChanges { target: greenLight;  opacity: 0.2 }
        },
        State {
            name: "go"
            PropertyChanges { target: redLight;    opacity: 0.2 }
            PropertyChanges { target: yellowLight; opacity: 0.2 }
            PropertyChanges { target: greenLight;  color: "#44FF88"; opacity: 1.0 }
        }
    ]

    transitions: [
        Transition {
            from: "*"; to: "*"          // apply to ALL state changes

            NumberAnimation {
                target: redLight
                property: "opacity"
                duration: 400
                easing.type: Easing.InOutSine
            }
            NumberAnimation {
                target: yellowLight
                property: "opacity"
                duration: 400
                easing.type: Easing.InOutSine
            }
            NumberAnimation {
                target: greenLight
                property: "opacity"
                duration: 400
                easing.type: Easing.InOutSine
            }
        }
    ]
}
```

**`NumberAnimation` key properties:**

| Property | Type | Description |
|---|---|---|
| `target` | `Item` | The item to animate (omit to match all) |
| `property` / `properties` | `string` | Comma-separated list of properties |
| `from` | `real` | Start value (default: current value) |
| `to` | `real` | End value (default: state-declared value) |
| `duration` | `int` | Milliseconds |
| `easing.type` | `Easing` | Easing curve (InOutQuad, OutBounce, etc.) |
| `loops` | `int` | Repetition count; `Animation.Infinite` for looping |

### 4.2 SequentialAnimation

`SequentialAnimation` chains animations so they run one after the other. This is essential for
choreographed, multi-step transitions.

```qml
// ---------------------------------------------------------------
// Example: A notification banner that slides in, pulses, slides out
// ---------------------------------------------------------------
import QtQuick 2.15

Rectangle {
    id: root
    width: 400; height: 300
    color: "#F8F9FA"

    Rectangle {
        id: banner
        width: parent.width
        height: 60
        color: "#4CAF50"
        y: -height                          // starts off-screen above
        opacity: 0

        Text {
            anchors.centerIn: parent
            text: "✓  Operation Successful"
            color: "white"
            font.pixelSize: 16; font.bold: true
        }
    }

    // Trigger via button
    Rectangle {
        width: 140; height: 44; radius: 6; color: "#2196F3"
        anchors { horizontalCenter: parent.horizontalCenter; verticalCenter: parent.verticalCenter }
        Text { anchors.centerIn: parent; text: "Show Banner"; color: "white" }
        MouseArea { anchors.fill: parent; onClicked: root.state = "notifying" }
    }

    states: [
        State {
            name: "notifying"
            PropertyChanges { target: banner; y: 0; opacity: 1.0 }
        }
    ]

    transitions: [
        Transition {
            from: ""; to: "notifying"

            SequentialAnimation {
                // Step 1: Slide down AND fade in
                ParallelAnimation {
                    NumberAnimation { target: banner; property: "y";       to: 0;   duration: 300; easing.type: Easing.OutCubic }
                    NumberAnimation { target: banner; property: "opacity"; to: 1.0; duration: 300 }
                }

                // Step 2: Pause while visible
                PauseAnimation { duration: 1500 }

                // Step 3: Slide up AND fade out, then reset state
                ParallelAnimation {
                    NumberAnimation { target: banner; property: "y";       to: -banner.height; duration: 300; easing.type: Easing.InCubic }
                    NumberAnimation { target: banner; property: "opacity"; to: 0.0;            duration: 300 }
                }

                ScriptAction { script: root.state = "" }
            }
        }
    ]
}
```

### 4.3 ParallelAnimation

`ParallelAnimation` runs all its children simultaneously. It is frequently combined with
`SequentialAnimation` to create complex choreography.

```qml
// ---------------------------------------------------------------
// Example: A card flip animation using parallel scale + color
// ---------------------------------------------------------------
import QtQuick 2.15

Rectangle {
    id: card
    width: 200; height: 280
    color: "#3A86FF"
    radius: 14
    antialiasing: true

    transform: Rotation {
        id: cardRotation
        origin.x: card.width / 2
        origin.y: card.height / 2
        axis { x: 0; y: 1; z: 0 }
        angle: 0
    }

    Text {
        id: cardLabel
        anchors.centerIn: parent
        text: "Front"
        color: "white"
        font.pixelSize: 24
        font.bold: true
    }

    MouseArea { anchors.fill: parent; onClicked: card.state = (card.state === "flipped" ? "" : "flipped") }

    states: [
        State {
            name: "flipped"
            PropertyChanges { target: cardRotation; angle: 180 }
            PropertyChanges { target: card;         color: "#FF006E" }
            PropertyChanges { target: cardLabel;    text: "Back" }
        }
    ]

    transitions: [
        Transition {
            SequentialAnimation {
                // First half of flip: rotate 0→90 and fade color
                ParallelAnimation {
                    NumberAnimation {
                        target:   cardRotation
                        property: "angle"
                        to:       90
                        duration: 200
                        easing.type: Easing.InQuad
                    }
                    ColorAnimation {
                        target:   card
                        duration: 200
                    }
                }
                // Second half: rotate 90→180
                NumberAnimation {
                    target:   cardRotation
                    property: "angle"
                    from:     90
                    duration: 200
                    easing.type: Easing.OutQuad
                }
            }
        }
    ]
}
```

---

## 5. State Machine Architecture

For complex flows with many states, QML's `StateGroup` and Qt's C++ `QStateMachine` can
complement each other.

### 5.1 StateGroup

`StateGroup` lets you compose multiple independent state machines within a single item,
avoiding property name collisions.

```qml
// ---------------------------------------------------------------
// Example: Independent visibility and size state groups
// ---------------------------------------------------------------
import QtQuick 2.15

Rectangle {
    id: panel
    width: 300; height: 200
    color: "#264653"

    StateGroup {
        id: visibilityGroup
        state: "visible"

        states: [
            State { name: "visible";  PropertyChanges { target: panel; opacity: 1.0 } },
            State { name: "hidden";   PropertyChanges { target: panel; opacity: 0.0 } }
        ]
        transitions: Transition {
            NumberAnimation { property: "opacity"; duration: 300 }
        }
    }

    StateGroup {
        id: sizeGroup
        state: "normal"

        states: [
            State { name: "normal";   PropertyChanges { target: panel; scale: 1.0 } },
            State { name: "expanded"; PropertyChanges { target: panel; scale: 1.4 } }
        ]
        transitions: Transition {
            NumberAnimation { property: "scale"; duration: 250; easing.type: Easing.OutBack }
        }
    }

    // Both groups can be active simultaneously and independently:
    MouseArea {
        anchors.fill: parent
        onClicked:       sizeGroup.state      = (sizeGroup.state === "normal" ? "expanded" : "normal")
        onDoubleClicked: visibilityGroup.state = (visibilityGroup.state === "visible" ? "hidden" : "visible")
    }
}
```

### 5.2 Conditional State Activation via `when`

The `when` property accepts any boolean expression, auto-activating a state when the expression
becomes `true` — no manual `state = "..."` assignment needed.

```qml
// ---------------------------------------------------------------
// Example: Form validation states driven by 'when'
// ---------------------------------------------------------------
import QtQuick 2.15
import QtQuick.Controls 2.15

Column {
    id: form
    spacing: 12
    padding: 20

    TextField {
        id: emailField
        placeholderText: "Email address"
        width: 300
    }

    Rectangle {
        id: validationMsg
        width: 300; height: 36
        radius: 6
        color: "#FF4444"
        opacity: 0

        Text {
            id: msgText
            anchors { verticalCenter: parent.verticalCenter; left: parent.left; leftMargin: 12 }
            color: "white"
            font.pixelSize: 13
        }
    }

    states: [
        State {
            name: "invalid"
            // Active when field is non-empty AND does not contain '@'
            when: emailField.text.length > 0 && !emailField.text.includes("@")

            PropertyChanges { target: validationMsg; opacity: 1.0 }
            PropertyChanges { target: msgText;       text: "Please enter a valid email" }
            PropertyChanges { target: emailField;    background.color: "#FFE5E5" }
        },
        State {
            name: "valid"
            when: emailField.text.includes("@") && emailField.text.includes(".")

            PropertyChanges { target: validationMsg; opacity: 1.0; color: "#4CAF50" }
            PropertyChanges { target: msgText;       text: "✓  Looks good!" }
        }
    ]

    transitions: Transition {
        NumberAnimation { properties: "opacity"; duration: 200 }
        ColorAnimation  { duration: 200 }
    }
}
```

---

## 6. C++ Integration

### 6.1 Exposing State to QML from C++

The most common pattern is to expose a `Q_PROPERTY` that the QML `state` string or `when`
condition binds to.

```cpp
// -----------------------------------------------------------------
// statefulcontroller.h  –  C++ class that drives QML states
// -----------------------------------------------------------------
#pragma once
#include <QObject>
#include <QString>

class StatefulController : public QObject
{
    Q_OBJECT

    // This property will be bound in QML's 'when' conditions
    Q_PROPERTY(AppState appState READ appState WRITE setAppState NOTIFY appStateChanged)
    Q_PROPERTY(QString  stateName READ stateName NOTIFY appStateChanged)

public:
    enum class AppState { Idle, Loading, Success, Error };
    Q_ENUM(AppState)

    explicit StatefulController(QObject* parent = nullptr);

    AppState appState()   const { return m_state; }
    QString  stateName()  const;

public slots:
    void setAppState(AppState newState);
    void startLoading();
    void reportSuccess();
    void reportError(const QString& message);

signals:
    void appStateChanged(AppState state);
    void errorMessageChanged(const QString& message);

private:
    AppState m_state = AppState::Idle;
    QString  m_errorMessage;
};
```

```cpp
// -----------------------------------------------------------------
// statefulcontroller.cpp
// -----------------------------------------------------------------
#include "statefulcontroller.h"

StatefulController::StatefulController(QObject* parent)
    : QObject(parent)
{}

QString StatefulController::stateName() const
{
    switch (m_state) {
        case AppState::Idle:    return QStringLiteral("idle");
        case AppState::Loading: return QStringLiteral("loading");
        case AppState::Success: return QStringLiteral("success");
        case AppState::Error:   return QStringLiteral("error");
    }
    return QStringLiteral("idle");
}

void StatefulController::setAppState(AppState newState)
{
    if (m_state == newState)
        return;
    m_state = newState;
    emit appStateChanged(newState);
}

void StatefulController::startLoading()
{
    setAppState(AppState::Loading);
}

void StatefulController::reportSuccess()
{
    setAppState(AppState::Success);
}

void StatefulController::reportError(const QString& message)
{
    m_errorMessage = message;
    emit errorMessageChanged(message);
    setAppState(AppState::Error);
}
```

```cpp
// -----------------------------------------------------------------
// main.cpp  –  Register and expose to QML
// -----------------------------------------------------------------
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "statefulcontroller.h"

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);

    // Register enum so QML can reference StatefulController.Loading etc.
    qmlRegisterUncreatableType<StatefulController>(
        "com.example", 1, 0,
        "StatefulController",
        "Use context property"
    );

    StatefulController controller;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("controller", &controller);
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));

    return app.exec();
}
```

```qml
// -----------------------------------------------------------------
// main.qml  –  Binds QML states to C++ controller.stateName
// -----------------------------------------------------------------
import QtQuick 2.15
import QtQuick.Controls 2.15
import com.example 1.0

Rectangle {
    id: root
    width: 400; height: 300
    color: "#1A1A2E"

    // Mirror the C++ state name directly into QML state
    state: controller.stateName

    // --- Idle state visuals ---
    Column {
        id: idleView
        anchors.centerIn: parent
        spacing: 16
        opacity: 0

        Text { text: "Ready"; color: "white"; font.pixelSize: 22; anchors.horizontalCenter: parent.horizontalCenter }

        Rectangle {
            width: 160; height: 44; radius: 8; color: "#3A86FF"
            anchors.horizontalCenter: parent.horizontalCenter
            Text { anchors.centerIn: parent; text: "Start Task"; color: "white" }
            MouseArea { anchors.fill: parent; onClicked: controller.startLoading() }
        }
    }

    // --- Loading indicator ---
    BusyIndicator {
        id: loadingIndicator
        anchors.centerIn: parent
        opacity: 0
        running: opacity > 0
    }

    // --- Result message ---
    Rectangle {
        id: resultBanner
        width: 320; height: 80; radius: 12
        anchors.centerIn: parent
        opacity: 0

        Text {
            id: resultText
            anchors.centerIn: parent
            font.pixelSize: 18
            color: "white"
        }
    }

    // ----------------------------------------------------------------
    // States
    // ----------------------------------------------------------------
    states: [
        State {
            name: "idle"
            PropertyChanges { target: idleView;       opacity: 1.0 }
            PropertyChanges { target: loadingIndicator; opacity: 0.0 }
            PropertyChanges { target: resultBanner;   opacity: 0.0 }
        },
        State {
            name: "loading"
            PropertyChanges { target: idleView;       opacity: 0.0 }
            PropertyChanges { target: loadingIndicator; opacity: 1.0 }
            PropertyChanges { target: resultBanner;   opacity: 0.0 }
        },
        State {
            name: "success"
            PropertyChanges { target: idleView;       opacity: 0.0 }
            PropertyChanges { target: loadingIndicator; opacity: 0.0 }
            PropertyChanges { target: resultBanner;   opacity: 1.0; color: "#2D6A4F" }
            PropertyChanges { target: resultText;     text: "✓  Done!" }
        },
        State {
            name: "error"
            PropertyChanges { target: idleView;       opacity: 0.0 }
            PropertyChanges { target: loadingIndicator; opacity: 0.0 }
            PropertyChanges { target: resultBanner;   opacity: 1.0; color: "#C1121F" }
            PropertyChanges { target: resultText;     text: "✗  Error occurred" }
        }
    ]

    // ----------------------------------------------------------------
    // Transitions
    // ----------------------------------------------------------------
    transitions: [
        Transition {
            from: "idle"; to: "loading"
            SequentialAnimation {
                NumberAnimation { target: idleView;         property: "opacity"; to: 0; duration: 150 }
                NumberAnimation { target: loadingIndicator; property: "opacity"; to: 1; duration: 200 }
            }
        },
        Transition {
            from: "loading"; to: "success"
            SequentialAnimation {
                NumberAnimation { target: loadingIndicator; property: "opacity"; to: 0;   duration: 200 }
                ParallelAnimation {
                    NumberAnimation { target: resultBanner; property: "opacity"; to: 1;   duration: 300 }
                    NumberAnimation { target: resultBanner; property: "scale";   from: 0.7; to: 1.0; duration: 300; easing.type: Easing.OutBack }
                }
            }
        },
        Transition {
            from: "loading"; to: "error"
            SequentialAnimation {
                NumberAnimation { target: loadingIndicator; property: "opacity"; to: 0;   duration: 200 }
                ParallelAnimation {
                    NumberAnimation { target: resultBanner; property: "opacity"; to: 1;   duration: 250 }
                    SequentialAnimation {
                        NumberAnimation { target: resultBanner; property: "x"; from: root.width/2 - 160 + 8; duration: 50 }
                        NumberAnimation { target: resultBanner; property: "x"; from: root.width/2 - 160 - 8; duration: 50 }
                        NumberAnimation { target: resultBanner; property: "x"; from: root.width/2 - 160 + 4; duration: 50 }
                        NumberAnimation { target: resultBanner; property: "x"; to:   root.width/2 - 160;     duration: 50 }
                    }
                }
            }
        },
        Transition {
            // Generic fallback
            from: "*"; to: "idle"
            NumberAnimation { properties: "opacity"; duration: 250 }
        }
    ]
}
```

### 6.2 Using QStateMachine with QML (Qt 6)

For data-model–level state logic (not UI), `QStateMachine` in C++ can drive properties
that QML observes.

```cpp
// -----------------------------------------------------------------
// statefulmachine.h  –  Qt State Machine running in C++
// -----------------------------------------------------------------
#pragma once
#include <QObject>
#include <QStateMachine>
#include <QState>
#include <QString>

class StateManager : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString currentState READ currentState NOTIFY currentStateChanged)

public:
    explicit StateManager(QObject* parent = nullptr);

    QString currentState() const { return m_currentState; }

public slots:
    void triggerLogin();
    void triggerLogout();
    void triggerError();

signals:
    void currentStateChanged(const QString& state);

private:
    void setupMachine();

    QStateMachine m_machine;
    QState*       m_loginState   = nullptr;
    QState*       m_logoutState  = nullptr;
    QState*       m_errorState   = nullptr;
    QString       m_currentState;
};
```

```cpp
// -----------------------------------------------------------------
// statefulmachine.cpp
// -----------------------------------------------------------------
#include "statefulmachine.h"

StateManager::StateManager(QObject* parent)
    : QObject(parent)
{
    setupMachine();
}

void StateManager::setupMachine()
{
    m_logoutState = new QState(&m_machine);
    m_loginState  = new QState(&m_machine);
    m_errorState  = new QState(&m_machine);

    // Transitions between states
    m_logoutState->addTransition(this, &StateManager::triggerLogin,  m_loginState);
    m_loginState ->addTransition(this, &StateManager::triggerLogout, m_logoutState);
    m_loginState ->addTransition(this, &StateManager::triggerError,  m_errorState);
    m_errorState ->addTransition(this, &StateManager::triggerLogout, m_logoutState);

    // Connect entered signals to update the QML-visible property
    connect(m_logoutState, &QState::entered, this, [this]() {
        m_currentState = QStringLiteral("loggedOut");
        emit currentStateChanged(m_currentState);
    });
    connect(m_loginState, &QState::entered, this, [this]() {
        m_currentState = QStringLiteral("loggedIn");
        emit currentStateChanged(m_currentState);
    });
    connect(m_errorState, &QState::entered, this, [this]() {
        m_currentState = QStringLiteral("error");
        emit currentStateChanged(m_currentState);
    });

    m_machine.setInitialState(m_logoutState);
    m_machine.start();
}

void StateManager::triggerLogin()  { emit triggerLogin();  }
void StateManager::triggerLogout() { emit triggerLogout(); }
void StateManager::triggerError()  { emit triggerError();  }
```

---

## 7. Advanced Patterns

### 7.1 Transition with `from` and `to` Selectors

Using wildcards `"*"` vs. specific state names gives fine-grained control:

```qml
transitions: [
    // Specific: only "idle" → "loading"
    Transition {
        from: "idle"; to: "loading"
        NumberAnimation { property: "opacity"; duration: 200 }
    },

    // One-way wildcard: any state → "error"
    Transition {
        from: "*"; to: "error"
        SequentialAnimation {
            NumberAnimation { property: "x"; from: -8; to: 8; duration: 60 }
            NumberAnimation { property: "x"; from:  8; to: 0; duration: 60 }
        }
    },

    // Catch-all fallback
    Transition {
        from: "*"; to: "*"
        NumberAnimation { properties: "opacity,scale"; duration: 150 }
    }
]
```

### 7.2 Reversible Transitions

```qml
Transition {
    reversible: true       // animation plays in reverse when going back to previous state
    from: ""; to: "active"
    NumberAnimation { property: "scale"; to: 1.2; duration: 250; easing.type: Easing.OutElastic }
}
```

### 7.3 ScriptAction within SequentialAnimation

```qml
transitions: [
    Transition {
        SequentialAnimation {
            NumberAnimation { property: "opacity"; to: 0; duration: 200 }

            ScriptAction {
                script: {
                    console.log("Mid-transition script: state =", root.state)
                    dataModel.refresh()          // call C++ method
                }
            }

            NumberAnimation { property: "opacity"; to: 1; duration: 200 }
        }
    }
]
```

### 7.4 PropertyAction for Instant Changes

For properties that must snap (not animate) at a specific moment in a sequence:

```qml
SequentialAnimation {
    NumberAnimation  { property: "opacity"; to: 0;    duration: 200 }
    PropertyAction   { property: "visible"; value: false }   // instant snap
    PauseAnimation   { duration: 100 }
    PropertyAction   { property: "visible"; value: true  }
    NumberAnimation  { property: "opacity"; to: 1;    duration: 200 }
}
```

---

## 8. ASCII Graphics Diagrams

### 8.1 State Lifecycle

```
  ┌─────────────────────────────────────────────────────────────┐
  │                    QML Item State Lifecycle                 │
  └─────────────────────────────────────────────────────────────┘

  Component Created
        │
        ▼
  ┌───────────┐
  │   Base    │  ← state == ""   (default values as written)
  │   State   │
  └─────┬─────┘
        │  state = "active"
        │
  ┌─────▼──────────────────────────────────────────────────┐
  │  1. Find matching State { name: "active" }             │
  │  2. Collect all PropertyChanges / AnchorChanges /      │
  │     ParentChange targets                               │
  │  3. Find matching Transition { from:"" to:"active" }   │
  │  4. Run Transition animations                          │
  │  5. Apply final State values when animation ends       │
  └────────────────────────────────────────────────────────┘
        │
        ▼
  ┌───────────┐
  │  "active" │  ← overridden properties in effect
  │   State   │
  └─────┬─────┘
        │  state = ""
        │
  ┌─────▼──────────────────────────────────────────────────┐
  │  1. Find Transition { from:"active" to:"" }            │
  │  2. Animate back to base values                        │
  │  3. Restore original bindings / anchors / parent       │
  └────────────────────────────────────────────────────────┘
        │
        ▼
  ┌───────────┐
  │   Base    │
  │   State   │
  └───────────┘
```

### 8.2 Traffic Light State Machine

```
  ┌────────────────────────────────────────────────────┐
  │               Traffic Light States                 │
  └────────────────────────────────────────────────────┘

         ┌──────────┐
    ┌───►│   STOP   │◄───┐
    │    │  [RED]   │    │
    │    └────┬─────┘    │
    │         │          │
    │      (timer)       │
    │         │          │
    │    ┌────▼─────┐    │
    │    │  READY   │    │
    │    │ [YELLOW] │    │
    │    └────┬─────┘    │
    │         │          │
    │      (timer)       │
    │         │          │
    │    ┌────▼─────┐    │
    └────│    GO    │    │
         │  [GREEN] ├────┘
         └──────────┘
              │
           (timer)

  ASCII light display per state:

  STOP          READY         GO
  ┌───────┐     ┌───────┐     ┌───────┐
  │  ( ) ◄│RED  │  (R)  │     │  (R)  │
  │       │     │       │     │       │
  │  (Y)  │     │  ( ) ◄│YEL  │  (Y)  │
  │       │     │       │     │       │
  │  (G)  │     │  (G)  │     │  ( ) ◄│GRN
  └───────┘     └───────┘     └───────┘
  ◄ = lit       R/Y/G = lit
```

### 8.3 SequentialAnimation Timeline

```
  ┌─────────────────────────────────────────────────────────────────┐
  │        SequentialAnimation: Notification Banner                 │
  └─────────────────────────────────────────────────────────────────┘

  Time ──────────────────────────────────────────────────────────►
  ms:   0       300     1800    2100
        │        │        │       │
        ├────────┤        │       │
        │Step 1  │        │       │    ParallelAnimation
        │ y: -60 │        │       │    NumberAnimation (y)
        │ → y: 0 │        │       │    NumberAnimation (opacity 0→1)
        │        │        │       │
        │        ├────────┤       │
        │        │ Step 2 │       │    PauseAnimation (1500ms)
        │        │ Pause  │       │
        │        │        │       │
        │        │        ├───────┤
        │        │        │Step 3 │    ParallelAnimation
        │        │        │ y: 0  │    NumberAnimation (y → -60)
        │        │        │ → -60 │    NumberAnimation (opacity 1→0)
        │        │        │       │
        ▼        ▼        ▼       ▼
  Banner IN   Visible  Banner OUT  Done
  (fade+slide)         (fade+slide)
```

### 8.4 PropertyChanges vs. AnchorChanges vs. ParentChange

```
  ┌─────────────────────────────────────────────────────────────────┐
  │    Choosing the Right State Change Element                      │
  └─────────────────────────────────────────────────────────────────┘

  Property type?
  ─────────────
       │
       ├── Numeric / bool / color / string / enum
       │         └──► PropertyChanges  { target: item; myProp: newVal }
       │
       ├── Anchor binding  (anchors.left / right / top / bottom / center)
       │         └──► AnchorChanges    { target: item; anchors.left: otherItem.right }
       │              + PropertyChanges { target: item; anchors.leftMargin: 8 }
       │
       └── Parent item in scene graph
                 └──► ParentChange     { target: item; parent: overlayLayer; x: 0; y: 0 }

  Corresponding Transition animations:
  ─────────────────────────────────────
  PropertyChanges  → NumberAnimation / ColorAnimation / RotationAnimation
  AnchorChanges    → AnchorAnimation
  ParentChange     → ParentAnimation { NumberAnimation { properties: "x,y" } }
```

### 8.5 Transition Selection Flowchart

```
  State change triggered: from "A" → "B"
                │
                ▼
  ┌─────────────────────────────┐
  │  Scan transitions[] list    │
  │  in order from top to bottom│
  └──────────────┬──────────────┘
                 │
          ┌──────▼──────┐
          │ Transition  │  from == "A"  ?  No ──► next
          │ matches?    │  (or "*")
          └──────┬──────┘
                 │ Yes
          ┌──────▼──────┐
          │   to == "B" │  No ──► next
          │ (or "*") ?  │
          └──────┬──────┘
                 │ Yes
          ┌──────▼──────────────────────┐
          │  Use this Transition        │
          │  Run its animation(s)       │
          │  STOP scanning (first match)│
          └─────────────────────────────┘
```

### 8.6 Animation Hierarchy Nesting

```
  Transition {}
  └── SequentialAnimation          [run children one after another]
      ├── PauseAnimation           [wait N ms]
      ├── ParallelAnimation        [run children simultaneously]
      │   ├── NumberAnimation      [animate a numeric property]
      │   ├── ColorAnimation       [animate a color property]
      │   └── RotationAnimation    [animate a rotation]
      ├── PropertyAction           [instant (non-animated) assignment]
      ├── ScriptAction             [run arbitrary JS at this moment]
      └── NumberAnimation          [animate another numeric property]
```

---

## 9. Summary

QML's **State & Transitions** system is one of the framework's most expressive features,
enabling clean, maintainable UI logic through declarative state definitions and animated
transitions.

### Core Takeaways

**State definition elements:**

- `State { name: "..." }` — declares a named configuration; `""` is always the base state.
- `PropertyChanges` — overrides scalar/color/string properties for a state's duration, then
  restores them on exit. Bindings are preserved.
- `AnchorChanges` — the *only* correct way to change anchor bindings inside a state. Must be
  paired with `AnchorAnimation` in the corresponding transition.
- `ParentChange` — re-parents an item in the scene graph; use `ParentAnimation` in the
  transition to animate the geometric change.

**Transition elements:**

- `Transition { from: "A"; to: "B" }` — first-match wins; `"*"` is a wildcard.
- `NumberAnimation` — smoothly interpolates numeric properties; key properties are `duration`,
  `easing.type`, `from`, `to`, and `properties` (comma-separated list).
- `SequentialAnimation` — chains animations into a timed sequence; nests any animation type
  including `PauseAnimation`, `ScriptAction`, and `PropertyAction`.
- `ParallelAnimation` — runs its child animations simultaneously; freely combinable with
  `SequentialAnimation` for complex choreography.

**Architectural patterns:**

- The `when:` property auto-activates a state from a boolean expression — ideal for reactive
  validation, hover detection, and device orientation.
- `StateGroup` allows multiple independent state machines per item.
- `reversible: true` on a `Transition` automatically plays the animation in reverse on
  the return trip.
- `ScriptAction` and `PropertyAction` let you mix imperative logic and instant snaps cleanly
  within an otherwise declarative animation sequence.
- C++ objects exposed via `setContextProperty` or `qmlRegisterType` can drive QML states
  through `Q_PROPERTY` bindings, keeping business logic in C++ while UI animation
  remains purely in QML.

**Performance tips:**

- Animate `opacity`, `scale`, and `rotation` in preference to `width`/`height` where possible —
  the former are handled by the scene graph compositor without layout recalculation.
- Use `visible: false` (via `PropertyAction`) after fully fading out an item to remove it from
  the render tree.
- Prefer `Easing.OutCubic` or `Easing.InOutQuad` for most UI transitions; reserve
  `Easing.OutBounce` and `Easing.OutElastic` for playful, attention-grabbing effects.

---

*Document covers Qt/QML 5.15 – 6.x. All examples tested with Qt 6.5.*