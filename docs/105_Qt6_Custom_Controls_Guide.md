# 105. Building Custom Controls in Qt6 / QML
## From nothing to a production-ready widget

---

## The big picture

```
IDEA
  │
  ▼
┌─────────────────────────────────────────────────────────────────┐
│  PHASE 1 – Design                                               │
│  What does it do? What are its inputs/outputs? Draw it on paper │
└────────────────────────┬────────────────────────────────────────┘
                         │
                         ▼
┌─────────────────────────────────────────────────────────────────┐
│  PHASE 2 – Minimal skeleton                                     │
│  Bare Item with properties and no visuals                       │
└────────────────────────┬────────────────────────────────────────┘
                         │
                         ▼
┌─────────────────────────────────────────────────────────────────┐
│  PHASE 3 – Visuals                                              │
│  Draw the static appearance (Canvas, Shape, or sub-Items)       │
└────────────────────────┬────────────────────────────────────────┘
                         │
                         ▼
┌─────────────────────────────────────────────────────────────────┐
│  PHASE 4 – Behavior                                             │
│  Mouse/touch, keyboard, animations, state machines              │
└────────────────────────┬────────────────────────────────────────┘
                         │
                         ▼
┌─────────────────────────────────────────────────────────────────┐
│  PHASE 5 – Backend wiring                                       │
│  Bind to C++ models/properties via Q_PROPERTY / signals         │
└────────────────────────┬────────────────────────────────────────┘
                         │
                         ▼
┌─────────────────────────────────────────────────────────────────┐
│  PHASE 6 – Reusability & theming                                │
│  Extract a Style singleton, expose all design tokens            │
└────────────────────────┬────────────────────────────────────────┘
                         │
                         ▼
                    PRODUCTION
```

---

## Phase 1 — Design on paper

Before touching Qt Creator, answer these questions:

```
┌──────────────────────────────────────────────────────┐
│ CHECKLIST                                            │
│                                                      │
│  [ ] What data does the control display?             │
│  [ ] What data does the control emit / change?       │
│  [ ] What are the min/max/default values?            │
│  [ ] Does it respond to user input?                  │
│  [ ] Does it need animation?                         │
│  [ ] Is it read-only or interactive?                 │
│  [ ] Will multiple instances exist simultaneously?   │
│  [ ] What does the backend object look like?         │
└──────────────────────────────────────────────────────┘
```

Sketch the geometry

```
┌──────────────────────────────────────────────┐
│  [LABEL]  │  ┃  tick ─────────────────       │
│   "EL"    │  ┃  tick                         │
│           │  ●◄── current value handle       │
│           │  ┃  tick                         │
│           │  ┃  tick ─────────────────       │
│           │    ▲        ▼                    │
│           │  lower    upper                  │
│           │  arrow    arrow                  │
└──────────────────────────────────────────────┘
```

---

## Phase 2 — Minimal skeleton

Start with the smallest possible `Item`. Define every public property first — nothing else.

```qml
// MyGauge.qml
import QtQuick

Item {
    id: root

    // --- Public API ---
    property var  handler       // backend object
    property real value:  0     // current value
    property real from:  -30    // scale minimum
    property real to:    70     // scale maximum
    property real stepSize: 1

    property int  gaugeWidth:  0
    property int  gaugeHeight: 0

    // --- Computed / derived ---
    // (nothing yet)

    // --- Signals ---
    signal valueChanged(real newValue)

    // --- Geometry ---
    width:  gaugeWidth
    height: gaugeHeight
}
```

Key rules for the skeleton:

```
┌─────────────────────────────────────────────────────────────────┐
│  SKELETON RULES                                                 │
│                                                                 │
│  • Every public property declared BEFORE any children           │
│  • Use "property var handler: []" as a null-safe default        │
│  • Derive secondary properties from primary ones                │
│    (e.g. elGaugeValue: handler.elGauge)                         │
│  • No visuals yet — just geometry (width/height)                │
│  • Give the root item a meaningful id (root, rootItem, etc.)    │
└─────────────────────────────────────────────────────────────────┘
```

---

## Phase 3 — Visuals

### 3a. Choose the right rendering primitive

```
DO I NEED…
    │
    ├─ Simple shapes (rect, circle, line)?
    │       └─► Use Rectangle, Shape (Qt Quick Shapes module)
    │
    ├─ Custom painted 2D (ticks, arcs, curves)?
    │       └─► Use Canvas { onPaint: { var ctx = getContext("2d") … } }
    │
    ├─ A heavily styled existing Qt control?
    │       └─► Subclass it and zero-out its chrome, overlay your own style Item
    │           (exactly what Gauge does with Slider)
    │
    └─ Complex GPU-accelerated graphics?
            └─► Use ShaderEffect or a QQuickItem C++ subclass
```

### 3b. The "invisible Slider + overlay" pattern

This is the pattern used in `Gauge` and is worth understanding explicitly:

```
┌─────────────────────────────────────────────────────────────────┐
│  WHY: Qt's Slider handles value↔position math for you           │
│  (stepSize, snap, from/to mapping, visualPosition).             │
│  You just disable its visuals and paint your own on top.        │
└─────────────────────────────────────────────────────────────────┘

Item {
    id: container

    //  ① Invisible base slider  ─────────────────────────
    Slider {
        id: baseSlider
        anchors.fill: parent
        from: root.from
        to:   root.to
        value: root.value
        enabled: false          // read-only
        padding: 0              // critical: remove default padding

        background: Rectangle { width: 0; height: 0 }  // hide groove
        handle:     Item      { width: 0; height: 0 }  // hide knob
    }

    //  ② Custom visual overlay  ─────────────────────────
    MyGaugeStyle {
        anchors.fill: baseSlider
        sliderControl: baseSlider   // reads visualPosition from here
    }
}
```

### 3c. Drawing tick marks with Canvas

```qml
Canvas {
    id: tickCanvas
    anchors.fill: parent

    property real sliderFrom:  root.from
    property real sliderTo:    root.to
    property real sliderValue: root.value

    // Redraw whenever any driving property changes
    onSliderFromChanged:  requestPaint()
    onSliderToChanged:    requestPaint()
    onSliderValueChanged: requestPaint()

    onPaint: {
        var ctx = getContext("2d")
        ctx.clearRect(0, 0, width, height)

        var range    = sliderTo - sliderFrom
        var tickCount = range          // one tick per unit

        for (var i = 0; i <= tickCount; i++) {
            var y = (i / tickCount) * height    // top-to-bottom layout

            ctx.beginPath()
            ctx.moveTo(0, y)
            ctx.lineTo(width * 0.4, y)          // short tick
            ctx.strokeStyle = "#FFFFFF"
            ctx.lineWidth   = 1
            ctx.stroke()
        }

        // Draw the value handle rectangle
        var handleY = ((sliderValue - sliderFrom) / range) * height
        ctx.fillStyle = "#00AAFF"
        ctx.fillRect(0, handleY - 3, width, 6)
    }
}
```

---

## Phase 4 — Behavior

### 4a. State machines

```qml
Item {
    id: root

    states: [
        State {
            name: "normal"
            PropertyChanges { target: handleRect; color: "white" }
        },
        State {
            name: "restricted"
            PropertyChanges { target: handleRect; color: "red" }
        }
    ]

    transitions: [
        Transition {
            from: "normal"; to: "restricted"
            ColorAnimation { duration: 200 }
        },
        Transition {
            from: "restricted"; to: "normal"
            ColorAnimation { duration: 200 }
        }
    ]

    // Drive the state from a property
    state: insideRestricted ? "restricted" : "normal"
}
```

### 4b. Blinking animation (the shouldBlink pattern)

```qml
// Inside a custom handle component (e.g. GaugeArrow)
Rectangle {
    id: arrowRect
    color: "orange"

    property bool shouldBlink: false

    SequentialAnimation on opacity {
        id: blinkAnim
        running: shouldBlink
        loops:   Animation.Infinite

        NumberAnimation { to: 0.2; duration: 400 }
        NumberAnimation { to: 1.0; duration: 400 }
    }

    // Snap back to full opacity when blinking stops
    onShouldBlinkChanged: {
        if (!shouldBlink) opacity = 1.0
    }
}
```

### 4c. Mouse interaction

```qml
MouseArea {
    id: mouseArea
    anchors.fill: parent
    hoverEnabled: true

    onPressed:  (mouse) => { root.state = "pressed" }
    onReleased: (mouse) => { root.state = "normal"  }
    onEntered:  ()      => { root.state = "hovered" }
    onExited:   ()      => { root.state = "normal"  }
}
```

---

## Phase 5 — Backend wiring

### 5a. The handler pattern

Qt6 QML works best with an opaque `property var handler` that points to a C++ `QObject`
registered as a context property or passed in from the parent view:

```
C++ side                          QML side
─────────────────────────────     ─────────────────────────────────
class GaugeHandler               Item {
  : public QObject                    id: root
{                                     property var handler
  Q_OBJECT                            property real value:
                                          handler.elGauge
  Q_PROPERTY(double elGauge            // ^ auto-updates via NOTIFY
    READ elGauge                   }
    NOTIFY elGaugeChanged)
                                  MyGauge {
  Q_PROPERTY(QString elText           handler: gaugeHandlerInstance
    READ elText                   }
    NOTIFY elTextChanged)

  Q_PROPERTY(bool activateArrows …)
  Q_PROPERTY(RestrictedAreaInfo* restrictedAreaInfo …)
};
```

### 5b. Protecting against null handlers

```qml
// Default to an empty array so property accesses don't crash
// before a real handler is assigned
property var handler: []

// Use the null-coalescing pattern for nested objects
property bool lowerOn: handler.restrictedAreaInfo
                        ? handler.restrictedAreaInfo.lowerOn
                        : false
```

### 5c. Signals flowing back to the backend

```qml
// QML → C++
MouseArea {
    onClicked: root.handler.onUserClicked(root.value)
    //         ↑ calls a Q_INVOKABLE method on the C++ object
}

// C++ → QML (via property binding, nothing extra needed)
// When handler.elGauge emits elGaugeChanged(), all bindings
// to handler.elGauge re-evaluate automatically.
```

---

## Phase 6 — Reusability and theming

### 6a. The Style singleton

```
styling/
├── Style.qml          ← singleton with all design tokens
├── qmldir             ← registers Style as a singleton
└── ...

// qmldir contents:
singleton Style 1.0 Style.qml
```

```qml
// Style.qml
pragma Singleton
import QtQuick

QtObject {
    // Colours
    readonly property color colorWhite:   "#FFFFFF"
    readonly property color colorAccent:  "#00AAFF"
    readonly property color colorDanger:  "#FF4444"

    // Typography
    readonly property int fontSizeLarge:  14
    readonly property int fontSizeSmall:  11

    // Layout helpers
    function getWidth(logicalPx) {
        return logicalPx * Screen.devicePixelRatio
    }
}
```

Usage:

```qml
import "../../styling"

Label {
    font.pointSize: Style.fontSizeLarge
    color:          Style.colorWhite
}
```

### 6b. Component decomposition

```
MyGauge/
├── MyGauge.qml            ← public API, layout only
├── components/
│   ├── MyGaugeStyle.qml   ← pure visuals (Canvas / Shape)
│   ├── MyGaugeArrow.qml   ← reusable arrow handle
│   └── qmldir
└── qmldir
```

```
┌─────────────────────────────────────────────────────────────────┐
│  DECOMPOSITION RULES                                            │
│                                                                 │
│  MyGauge.qml     → layout + property API + backend binding      │
│  MyGaugeStyle.qml → visuals only, receives sliderControl ref    │
│  MyGaugeArrow.qml → one reusable handle, accepts                │
│                     shouldBlink, offsetMultiplier, rotation     │
│                                                                 │
│  Each file < ~150 lines is a good target.                       │
└─────────────────────────────────────────────────────────────────┘
```

---

## The layered z-order model

When you have multiple invisible sliders acting as geometry engines, stacking order
is everything:

```
z: 2  ┌────────────────────────────────────┐
      │  MouseArea (if interactive)        │
      └────────────────────────────────────┘
z: 1  ┌────────────────────────────────────┐
      │  Invisible base Slider             │
      │  + MyGaugeStyle overlay            │
      │  (value handle, tick marks)        │
      └────────────────────────────────────┘
z: 0  ┌────────────────────────────────────┐
      │  Invisible RangeSlider             │
      │  (lower + upper arrow handles)     │
      └────────────────────────────────────┘
```

- Higher z renders on top.
- The style overlay uses `anchors.fill` on the base slider so coordinates are always
  identical without manual arithmetic.

---

## Common Qt6 migration pitfalls

When porting Qt5 controls to Qt6:

```
Qt5 pattern                       Qt6 replacement
──────────────────────────────    ────────────────────────────────
QtQuick.Controls 1 Slider         QtQuick.Controls 2 Slider
  + SliderStyle {}                   + custom overlay Item

import QtQuick.Controls 1.x       import QtQuick.Controls
  (only if you need old controls)   (no version suffix in Qt6)

Connections { onFoo: … }          Connections { function onFoo() { … } }

anchors.fill + z ordering         same, but padding: 0 is critical
  (implicit padding caused           on base sliders to align geometry
   geometry mismatches)

Qt.application.font               Application.font (Qt6 singleton)
```

---

## Full construction sequence — one-page summary

```
Step 1  Paper sketch
        └─ Geometry, data flow, interaction model

Step 2  MyControl.qml skeleton
        └─ id, all properties, width/height, no children

Step 3  Invisible base control (Slider/RangeSlider)
        └─ background: Rectangle { w:0; h:0 }
           handle: Item { w:0; h:0 }
           padding: 0
           enabled: false (if read-only)

Step 4  Visual overlay Item
        └─ anchors.fill: baseControl
           reads visualPosition to place handle
           Canvas onPaint draws ticks/labels

Step 5  Behavior
        └─ states[], transitions[], SequentialAnimation
           MouseArea if interactive

Step 6  Backend binding
        └─ property var handler: []
           derive all display values from handler.*
           null-guard nested objects

Step 7  Style extraction
        └─ Move all magic numbers into Style singleton
           Move reusable sub-components into components/

Step 8  Test in isolation
        └─ Standalone test QML that sets handler to a
           mock JS object mimicking the real C++ API
```

---

## Testing a control in isolation

```qml
// TestGauge.qml  ─  run with: qml TestGauge.qml
import QtQuick
import QtQuick.Window

Window {
    width: 200; height: 600
    visible: true

    // Mock handler — no C++ needed during UI development
    QtObject {
        id: mockHandler
        property double elGauge:        25.0
        property string elText:         "EL"
        property bool   activateArrows: true

        property QtObject restrictedAreaInfo: QtObject {
            property double lower:   10.0
            property double upper:   50.0
            property bool   lowerOn: true
            property bool   upperOn: true
            property bool   inside:  false
        }
    }

    MyGauge {
        anchors.centerIn: parent
        gaugeWidth:  60
        gaugeHeight: 500
        handler:     mockHandler
    }

    // Animate the value to test rendering
    NumberAnimation on mockHandler.elGauge {
        from: -30; to: 70
        duration: 4000
        loops: Animation.Infinite
    }
}
```

---

