# 49. QML Behaviour & SmoothedAnimation

- **Section 1** — `Behavior on {}` syntax, how it intercepts property changes, enabling/disabling at runtime, and use with colors
- **Section 2** — `SmoothedAnimation`: velocity model, `reversingMode` enum (Eased / Immediate / Sync), and a live-tracking follower demo
- **Section 3** — `SpringAnimation`: the spring/damping/mass physics model with oscillation diagrams and a `modulus` rotation example
- **Section 4** — Side-by-side comparison table and a combined demo showing both types simultaneously
- **Section 5** — Conflict resolution: how explicit animations, `Transition`s, and `SequentialAnimation` suspend and resume a `Behavior`, with code patterns to disable `Behavior` selectively
- **Section 6** — Advanced patterns: anchors, avoiding binding loops, multi-property coordination, and a performance tips table
- **Summary** — Priority hierarchy diagram and a decision flowchart for choosing the right animation type

---

## Table of Contents

1. [Introduction](#introduction)
2. [Behavior on {} — Implicit Property Transitions](#1-behavior-on----implicit-property-transitions)
3. [SmoothedAnimation — Velocity-Based Smoothing](#2-smoothedanimation--velocity-based-smoothing)
4. [SpringAnimation — Physics-Based Motion](#3-springanimation--physics-based-motion)
5. [SmoothedAnimation vs. SpringAnimation — Comparison](#4-smoothedanimation-vs-springanimation--comparison)
6. [Behavior Conflicts with Explicit Animations](#5-behavior-conflicts-with-explicit-animations)
7. [Advanced Patterns & Best Practices](#6-advanced-patterns--best-practices)
8. [Summary](#summary)

---

## Introduction

Qt Quick's animation system is built around the idea that **property changes can be animated implicitly**. Rather than manually triggering `PropertyAnimation` every time a value changes, the `Behavior` element lets you attach an animation to any property so that every change to that property is automatically interpolated.

On top of the basic `NumberAnimation` or `PropertyAnimation`, Qt Quick provides two physics-flavoured animation types:

- **`SmoothedAnimation`** — smooths abrupt value jumps at a constant velocity
- **`SpringAnimation`** — simulates a spring with configurable stiffness and damping

Understanding when to use each, and how they interact with explicit animations, is essential for polished Qt Quick UIs.

---

## 1. Behavior on {} — Implicit Property Transitions

### 1.1 Concept

A `Behavior` element wraps an animation and attaches it to a single property of its parent item. Whenever that property's **target value** changes — regardless of what caused the change — the `Behavior` intercepts it and runs the animation from the old value to the new one.

```
  Property value
       |
  +-----------+       Without Behavior:  instant jump
  |  old: 50  |  -->  new: 200            ____________
  +-----------+                          |
                                         | (step change)
                       With Behavior:   /
                         smooth ramp:  /
                                      /
                       old___________/ new
```

### 1.2 Basic Syntax

```qml
// BasicBehavior.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    id: root
    width: 400; height: 200
    color: "#1e1e2e"

    Rectangle {
        id: box
        width: 60; height: 60
        color: "#cba6f7"
        y: 70

        // Attach a NumberAnimation to the 'x' property
        Behavior on x {
            NumberAnimation {
                duration: 500
                easing.type: Easing.InOutQuad
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: (mouse) => {
            // Just set the property — Behavior handles the animation
            box.x = mouse.x - box.width / 2
        }
    }
}
```

**ASCII diagram — implicit animation flow:**

```
  User clicks at x=300
        |
        v
  box.x = 300  (assignment)
        |
        v
  +---------------------+
  |   Behavior on x {}  |
  |  NumberAnimation    |  <-- intercepts and animates
  |  duration: 500ms    |
  +---------------------+
        |
        v
  box.x smoothly goes: 60 --> 80 --> 130 --> 200 --> 260 --> 300
```

### 1.3 Behavior with Color

`Behavior` works with any animatable property, including colors:

```qml
// ColorBehavior.qml
import QtQuick 2.15

Rectangle {
    id: rect
    width: 200; height: 200

    // Animate color changes smoothly
    Behavior on color {
        ColorAnimation { duration: 800 }
    }

    color: mouseArea.containsMouse ? "#a6e3a1" : "#f38ba8"

    MouseArea {
        id: mouseArea
        anchors.fill: parent
        hoverEnabled: true
    }
}
```

### 1.4 Enabling and Disabling Behavior

A `Behavior` can be switched off at runtime via its `enabled` property:

```qml
// ToggleBehavior.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    width: 400; height: 300

    Rectangle {
        id: indicator
        width: 50; height: 50; color: "#89b4fa"; radius: 25
        y: 125

        Behavior on x {
            id: moveBehavior
            enabled: animToggle.checked   // runtime toggle
            NumberAnimation { duration: 600; easing.type: Easing.OutBounce }
        }
    }

    Switch {
        id: animToggle
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        text: "Animate movement"
        checked: true
    }

    MouseArea {
        anchors.fill: parent
        onClicked: (mouse) => indicator.x = mouse.x - 25
    }
}
```

---

## 2. SmoothedAnimation — Velocity-Based Smoothing

### 2.1 Concept

`SmoothedAnimation` does **not** have a fixed duration. Instead, it moves the property toward its target at a constant **velocity** (units per second). This makes it ideal for tracking scenarios — e.g., a camera following a moving target — because abrupt target changes are absorbed smoothly rather than causing a duration-mismatch jump.

```
  SmoothedAnimation: velocity = 200 px/s

  Target jumps from 0 to 400:
  Time:   0ms    500ms   1000ms   1500ms   2000ms
  Value:  0 ----100-----200------300------400

  Target jumps mid-flight from 200 to 0:
  Time:   0ms    500ms   1000ms  1500ms
  Value:  0------100----200\
                             \
                              150---100---50---0   (reverses at velocity)
```

### 2.2 Key Properties

| Property      | Type   | Description                                      |
|---------------|--------|--------------------------------------------------|
| `velocity`    | real   | Max speed in property units/second. Default: 200 |
| `duration`    | int    | Optional max duration cap (ms). Default: -1      |
| `maximumEasingTime` | int | Ease-in/out window at start/end (ms)         |
| `reversingMode` | enumeration | `SmoothedAnimation.Eased`, `.Immediate`, `.Sync` |

### 2.3 Code Example — Smooth Tracking

```qml
// SmoothedTracking.qml
import QtQuick 2.15

Item {
    width: 500; height: 400
    id: root

    // "Target" square — draggable
    Rectangle {
        id: target
        width: 40; height: 40; color: "#f38ba8"; opacity: 0.6
        radius: 4

        MouseArea {
            anchors.fill: parent
            drag.target: parent
        }
    }

    // "Follower" — always chases target with SmoothedAnimation
    Rectangle {
        id: follower
        width: 40; height: 40; color: "#89dceb"; radius: 20

        Behavior on x {
            SmoothedAnimation {
                velocity: 300        // 300 px/s
                duration: -1         // no time cap
                reversingMode: SmoothedAnimation.Eased
            }
        }

        Behavior on y {
            SmoothedAnimation { velocity: 300 }
        }

        // Bind to target center
        x: target.x
        y: target.y
    }
}
```

**ASCII diagram — velocity-based smoothing:**

```
  Target position (x):
  ___________
             \________
                      \_______________

  Follower position (x) with SmoothedAnimation velocity=300:
  __________
            ~~~~~~~~~~
                      ~~~_____________
        (smooth lag)        (catches up)

  Legend:  ___ target   ~~~ follower
```

### 2.4 SmoothedAnimation Reversing Modes

```qml
// ReversingModes.qml — compare reversingMode values
import QtQuick 2.15
import QtQuick.Controls 2.15

Column {
    spacing: 20; padding: 20

    // Eased: decelerates, then re-accelerates to new target
    Rectangle {
        width: 400; height: 50; color: "#313244"; radius: 4
        Rectangle {
            id: easedDot
            width: 20; height: 20; radius: 10; color: "#a6e3a1"; y: 15
            Behavior on x {
                SmoothedAnimation {
                    velocity: 150
                    reversingMode: SmoothedAnimation.Eased  // default
                }
            }
        }
    }

    // Immediate: reverses direction instantly at max velocity
    Rectangle {
        width: 400; height: 50; color: "#313244"; radius: 4
        Rectangle {
            id: immediateDot
            width: 20; height: 20; radius: 10; color: "#fab387"; y: 15
            Behavior on x {
                SmoothedAnimation {
                    velocity: 150
                    reversingMode: SmoothedAnimation.Immediate
                }
            }
        }
    }

    // Sync: snaps to current target if a new reversal is requested
    Rectangle {
        width: 400; height: 50; color: "#313244"; radius: 4
        Rectangle {
            id: syncDot
            width: 20; height: 20; radius: 10; color: "#cba6f7"; y: 15
            Behavior on x {
                SmoothedAnimation {
                    velocity: 150
                    reversingMode: SmoothedAnimation.Sync
                }
            }
        }
    }

    Button {
        text: "Move Right"
        onClicked: { easedDot.x = 360; immediateDot.x = 360; syncDot.x = 360 }
    }
    Button {
        text: "Reverse Left"
        onClicked: { easedDot.x = 0; immediateDot.x = 0; syncDot.x = 0 }
    }
}
```

---

## 3. SpringAnimation — Physics-Based Motion

### 3.1 Concept

`SpringAnimation` simulates a **mass–spring–damper** system. The animated property oscillates around its target value, with the amount of oscillation controlled by:

- **`spring`** — stiffness (higher = faster, snappier)
- **`damping`** — energy loss per oscillation (higher = less bounce)
- **`mass`** — inertia of the simulated object

```
  SpringAnimation with low damping:

  Target ─────────────────────────────
           /\        /\
          /  \      /  \
  Start  /    \    /    \___________  (settles at target)
              \/  \/

  SpringAnimation with high damping:

  Target ─────────────────────────────
           /\
          /  \_______________________  (barely overshoots)
  Start  /
```

### 3.2 Key Properties

| Property    | Type   | Description                                    |
|-------------|--------|------------------------------------------------|
| `spring`    | real   | Spring constant. Default: 0 (no spring)        |
| `damping`   | real   | Damping coefficient 0..1. Default: 0           |
| `mass`      | real   | Simulated mass. Default: 1.0                   |
| `velocity`  | real   | Initial velocity to apply at each new target   |
| `epsilon`   | real   | Threshold for "close enough" to stop. Default: 0.01 |
| `modulus`   | real   | For circular properties (e.g., angles)         |

### 3.3 Code Example — Spring Button

```qml
// SpringButton.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    width: 300; height: 300
    color: "#1e1e2e"

    Rectangle {
        id: springBox
        width: 80; height: 80
        color: "#a6e3a1"; radius: 12
        anchors.horizontalCenter: parent.horizontalCenter

        Behavior on y {
            SpringAnimation {
                spring: 4.0     // moderate stiffness
                damping: 0.15   // low damping = visible bounce
                mass: 1.2
                epsilon: 0.25
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: {
            // Toggle between top and bottom
            springBox.y = (springBox.y < 150) ? 200 : 20
        }
    }
}
```

**ASCII oscillation diagram:**

```
  spring=4, damping=0.15, mass=1.2

  y position over time after target = 200:

  20  |*
  60  | *
  100 |  *
  140 |   *
  180 |    *
  200 |-----*----*----  <-- target
  220 |      *  *
  210 |       **
      +----------------------------> time
         0   200 400 600 800ms
```

### 3.4 SpringAnimation with modulus (Rotation)

```qml
// RotatingDial.qml
import QtQuick 2.15

Rectangle {
    width: 200; height: 200
    color: "#1e1e2e"

    Rectangle {
        id: needle
        width: 4; height: 80; color: "#f38ba8"
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.verticalCenter
        transformOrigin: Item.Bottom

        Behavior on rotation {
            SpringAnimation {
                spring: 2.0
                damping: 0.4
                modulus: 360     // wraps correctly at 0/360 boundary
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: (mouse) => {
            var dx = mouse.x - 100
            var dy = mouse.y - 100
            needle.rotation = Math.atan2(dx, -dy) * 180 / Math.PI
        }
    }
}
```

---

## 4. SmoothedAnimation vs. SpringAnimation — Comparison

### 4.1 Side-by-Side Comparison

```
+---------------------------+---------------------------+---------------------------+
|  Property                 |  SmoothedAnimation        |  SpringAnimation          |
+---------------------------+---------------------------+---------------------------+
|  Motion model             |  Constant velocity        |  Spring physics           |
|  Overshoot                |  Never                    |  Yes (with low damping)   |
|  Duration control         |  Velocity-based (px/s)    |  spring + damping + mass  |
|  Best for                 |  Tracking, live follow    |  Tactile, playful UI      |
|  Reversal handling        |  reversingMode enum       |  Natural deceleration     |
|  Circular properties      |  No built-in modulus      |  modulus property         |
|  Predictable end time     |  Yes (distance/velocity)  |  No (oscillates)          |
+---------------------------+---------------------------+---------------------------+
```

### 4.2 Combined Demo

```qml
// ComparisonDemo.qml
import QtQuick 2.15

Item {
    width: 500; height: 300

    // Label row
    Text { text: "SmoothedAnimation"; x: 10; y: 10; color: "#cdd6f4" }
    Text { text: "SpringAnimation";   x: 10; y: 160; color: "#cdd6f4" }

    // Track for SmoothedAnimation
    Rectangle {
        y: 40; width: 480; height: 60; color: "#313244"; radius: 6
        Rectangle {
            id: smoothDot
            width: 30; height: 30; radius: 15; color: "#89b4fa"; y: 15
            Behavior on x { SmoothedAnimation { velocity: 200 } }
        }
    }

    // Track for SpringAnimation
    Rectangle {
        y: 190; width: 480; height: 60; color: "#313244"; radius: 6
        Rectangle {
            id: springDot
            width: 30; height: 30; radius: 15; color: "#a6e3a1"; y: 15
            Behavior on x {
                SpringAnimation { spring: 3; damping: 0.2 }
            }
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: (mouse) => {
            smoothDot.x = mouse.x - 15
            springDot.x = mouse.x - 15
        }
    }
}
```

---

## 5. Behavior Conflicts with Explicit Animations

### 5.1 The Conflict Problem

When you run an explicit animation (`PropertyAnimation`, `SequentialAnimation`, `Transition`, etc.) on a property that also has a `Behavior`, **both** try to control the same property. Qt Quick resolves this with a clear priority rule:

> **Explicit animations always win over Behavior.**

When an explicit animation starts, the `Behavior` is automatically paused/interrupted. When the explicit animation ends, the `Behavior` resumes control.

```
  Timeline:

  t=0s  Behavior active (controls x smoothly on each assignment)
        |
  t=1s  Explicit NumberAnimation starts (x: 0 --> 400, 2s)
        |   Behavior is SUSPENDED
        |   Explicit anim has full control
        |
  t=3s  Explicit animation ends
        |   Behavior RESUMES
        |
  t=4s  User triggers x change --> Behavior animates again
```

### 5.2 Code Example — Explicit vs Behavior

```qml
// ExplicitVsBehavior.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    width: 420; height: 200; color: "#1e1e2e"

    Rectangle {
        id: rect
        width: 50; height: 50; color: "#cba6f7"; radius: 6; y: 75

        // Behavior: gentle ease for normal clicks
        Behavior on x {
            NumberAnimation { duration: 400; easing.type: Easing.InOutQuad }
        }
    }

    // Explicit animation — overrides Behavior
    NumberAnimation {
        id: explicitAnim
        target: rect
        property: "x"
        from: 0; to: 350
        duration: 1200
        easing.type: Easing.OutBounce
        // While this runs, the Behavior is suspended
    }

    Row {
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 12; padding: 10

        Button {
            text: "Behavior (click)"
            onClicked: rect.x = (rect.x > 200) ? 20 : 350
        }

        Button {
            text: "Explicit Anim"
            onClicked: {
                rect.x = 0          // reset (via Behavior — ignored if anim running)
                explicitAnim.start() // takes over
            }
        }
    }
}
```

### 5.3 Behavior Inside State Transitions

The most common conflict scenario is combining `Behavior` with Qt Quick **States** and **Transitions**. A `Transition` is an explicit animation, so it will override any `Behavior` during the state change:

```qml
// StateTransitionConflict.qml
import QtQuick 2.15

Rectangle {
    id: root
    width: 400; height: 300; color: "#1e1e2e"

    Rectangle {
        id: panel
        width: 100; height: 100; color: "#89b4fa"; radius: 8

        // Behavior for casual x-changes
        Behavior on x {
            NumberAnimation { duration: 300 }
        }

        // Behavior for casual y-changes
        Behavior on y {
            NumberAnimation { duration: 300 }
        }
    }

    states: [
        State {
            name: "bottomRight"
            PropertyChanges { target: panel; x: 280; y: 180 }
        },
        State {
            name: "topLeft"
            PropertyChanges { target: panel; x: 10; y: 10 }
        }
    ]

    // Transition OVERRIDES Behavior during state switches
    transitions: [
        Transition {
            from: "*"; to: "*"
            NumberAnimation {
                properties: "x,y"
                duration: 800
                easing.type: Easing.InOutElastic  // different easing than Behavior
            }
        }
    ]

    MouseArea {
        anchors.fill: parent
        onClicked: root.state = (root.state === "bottomRight") ? "topLeft" : "bottomRight"
    }
}
```

**Conflict resolution diagram:**

```
  State change triggered:
  +-------------------------------------------------+
  |  Transition fires (explicit)                    |
  |    x: 10 --> 280, y: 10 --> 180, 800ms Elastic  |
  |                                                 |
  |  Behavior on x: SUSPENDED                       |
  |  Behavior on y: SUSPENDED                       |
  +-------------------------------------------------+
  |  Transition ends                                |
  |  Behavior on x: RESUMED                         |
  |  Behavior on y: RESUMED                         |
  +-------------------------------------------------+
```

### 5.4 Preventing Behavior from Interfering

Sometimes you want `Behavior` for casual changes but NOT during state transitions. Use `Behavior.enabled`:

```qml
// SelectiveBehavior.qml
import QtQuick 2.15

Rectangle {
    id: root
    width: 400; height: 300; color: "#1e1e2e"
    property bool inTransition: false

    Rectangle {
        id: block
        width: 60; height: 60; color: "#f9e2af"; radius: 4

        Behavior on x {
            enabled: !root.inTransition    // disabled during state transitions
            SmoothedAnimation { velocity: 250 }
        }
    }

    states: State {
        name: "right"
        PropertyChanges { target: block; x: 320 }
    }

    transitions: Transition {
        SequentialAnimation {
            ScriptAction { script: root.inTransition = true }
            NumberAnimation { property: "x"; duration: 500; easing.type: Easing.OutBack }
            ScriptAction { script: root.inTransition = false }
        }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: root.state = (root.state === "right") ? "" : "right"
    }
}
```

### 5.5 SequentialAnimation and Behavior

When a `SequentialAnimation` targets a property with a `Behavior`, only the active sub-animation overrides it. Once the `SequentialAnimation` finishes, the `Behavior` retakes control:

```qml
// SequentialWithBehavior.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    width: 400; height: 200; color: "#1e1e2e"

    Rectangle {
        id: dot
        width: 40; height: 40; radius: 20; color: "#a6e3a1"; y: 80

        Behavior on x {
            NumberAnimation { duration: 500; easing.type: Easing.OutQuad }
        }
        Behavior on opacity {
            NumberAnimation { duration: 300 }
        }
    }

    SequentialAnimation {
        id: seq
        // Phase 1: flash — overrides Behavior on opacity
        NumberAnimation { target: dot; property: "opacity"; to: 0.1; duration: 150 }
        NumberAnimation { target: dot; property: "opacity"; to: 1.0; duration: 150 }
        // Phase 2: move — overrides Behavior on x
        NumberAnimation { target: dot; property: "x"; to: 340; duration: 700; easing.type: Easing.InOutBack }
        // After seq ends: Behavior resumes on both x and opacity
    }

    Button {
        text: "Run Sequence"
        anchors.bottom: parent.bottom; anchors.horizontalCenter: parent.horizontalCenter
        onClicked: { dot.x = 0; seq.start() }
    }
}
```

---

## 6. Advanced Patterns & Best Practices

### 6.1 Behavior on Anchors (via AnchorAnimation)

Standard `Behavior` does not work directly on anchors. Use `AnchorAnimation` inside an `AnchorChanges` `Transition`:

```qml
// AnchorBehavior.qml
import QtQuick 2.15

Item {
    id: root
    width: 400; height: 300

    Rectangle {
        id: panel
        width: 100; height: 100; color: "#cba6f7"
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
    }

    states: State {
        name: "right"
        AnchorChanges {
            target: panel
            anchors.left: undefined
            anchors.right: root.right
        }
    }

    transitions: Transition {
        AnchorAnimation { duration: 500; easing.type: Easing.OutCubic }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: root.state = (root.state === "right") ? "" : "right"
    }
}
```

### 6.2 Behavior with Binding Loops — What to Avoid

Assigning a property inside its own `Behavior`-driven animation can cause a binding loop:

```qml
// WRONG — can cause binding loop or stuttering
Rectangle {
    id: bad
    x: someCalculation()          // binding
    Behavior on x { NumberAnimation { duration: 300 } }
    // Changing x inside onXChanged re-triggers the binding
    // which re-triggers the Behavior — loop!
}

// CORRECT — use explicit assignment, not a binding
Rectangle {
    id: good
    Behavior on x { NumberAnimation { duration: 300 } }

    function moveTo(newX) {
        good.x = newX   // explicit assignment, not a binding
    }
}
```

### 6.3 Combining Multiple Behaviors

Each property can have at most **one** `Behavior`. For coordinated multi-property animation, use `ParallelAnimation` inside a single `Behavior` — but you cannot put a `ParallelAnimation` inside `Behavior`; instead synchronize by triggering a `SequentialAnimation` on a dummy property:

```qml
// MultiPropertyBehavior.qml — synchronized x+y via Behavior on a point property
import QtQuick 2.15

Item {
    width: 400; height: 300

    // Use separate Behaviors per property — they run in parallel naturally
    Rectangle {
        id: dot
        width: 30; height: 30; radius: 15; color: "#89b4fa"

        Behavior on x { SmoothedAnimation { velocity: 300 } }
        Behavior on y { SmoothedAnimation { velocity: 300 } }
    }

    MouseArea {
        anchors.fill: parent
        onClicked: (mouse) => {
            dot.x = mouse.x - 15   // Both behaviors fire simultaneously
            dot.y = mouse.y - 15
        }
    }
}
```

### 6.4 Performance Tips

```
+----------------------------------------+---------------------------------------+
|  Guideline                             |  Why                                  |
+----------------------------------------+---------------------------------------+
|  Prefer SmoothedAnimation over         |  Smoother mid-flight target changes;  |
|  NumberAnimation for tracking          |  no duration mismatch artifacts       |
+----------------------------------------+---------------------------------------+
|  Set epsilon on SpringAnimation        |  Stops the simulation early;          |
|                                        |  saves CPU on oscillating properties  |
+----------------------------------------+---------------------------------------+
|  Disable Behavior during bulk updates  |  Prevents N simultaneous animations   |
|  (data model refresh, etc.)            |  from hammering the render thread     |
+----------------------------------------+---------------------------------------+
|  Avoid Behavior on frequently changing |  Properties driven at 60fps (e.g.     |
|  properties                            |  sensor data) — animate the data,     |
|                                        |  not the display binding              |
+----------------------------------------+---------------------------------------+
|  Use SmoothedAnimation.duration cap    |  Prevents "catching up" animations    |
|  when velocity alone isn't enough      |  from running too long                |
+----------------------------------------+---------------------------------------+
```

---

## Summary

### Core Concepts at a Glance

```
  QML Animation Hierarchy
  ========================

  Any property change
          |
          v
  +-------------------+
  |   Behavior on {}  |  <-- implicit, always-on interceptor
  +-------------------+
          |
          |--- SmoothedAnimation   velocity-based, no overshoot
          |--- SpringAnimation     physics-based, can overshoot
          |--- NumberAnimation     duration-based, simple
          |--- ColorAnimation      color interpolation
          `--- (any Animation)     extensible

  Priority (highest wins):
  ========================
  1. Explicit animation (PropertyAnimation, SequentialAnimation, Transition)
  2. Behavior on {}
  3. Instant property assignment (Behavior disabled)
```

### Decision Guide

```
  Which animation type should I use in a Behavior?
  =================================================

  Is the target value continuously changing (live tracking)?
    YES --> SmoothedAnimation { velocity: N }
    NO  |
        |
        v
  Do I want a tactile/springy/bouncy feel?
    YES --> SpringAnimation { spring: N; damping: M }
    NO  |
        |
        v
  Do I need precise duration control?
    YES --> NumberAnimation { duration: N }
    NO  --> SmoothedAnimation or SpringAnimation
```

### Key Rules to Remember

1. **`Behavior on prop {}`** wraps any animation and fires automatically on every property change.
2. **Explicit animations always override a `Behavior`** — the `Behavior` is suspended while the explicit animation runs, then resumes.
3. **`SmoothedAnimation`** uses velocity (px/s), never has a fixed duration, and never overshoots. Best for live-tracking scenarios.
4. **`SpringAnimation`** uses `spring`, `damping`, and `mass` to simulate physics. It can overshoot and oscillate, making UI feel tactile.
5. **Disable `Behavior` during state transitions** if the `Transition`'s easing should take full effect without interference.
6. **One `Behavior` per property** — you cannot stack multiple `Behavior` elements on the same property.
7. **Avoid binding the same property that has a `Behavior`** — use explicit function-call assignments to prevent binding loops.
8. **Use `epsilon`** on `SpringAnimation` to stop the simulation promptly and save GPU/CPU cycles.

---

*Qt version referenced: Qt 6.x / Qt Quick 2.15+*
*Document: 49_QML_Behaviour_And_SmoothedAnimation.md*