Now I'll create the detailed markdown document about Qt Animations:The document covers all eight animation types with the following structure for each:

- **PropertyAnimation** — the universal baseline; any animatable QML property, with both QML and C++ examples and an ASCII easing timeline.
- **NumberAnimation** — numeric-optimised; shows custom `Q_PROPERTY` in C++ and an ASCII easing comparison chart (Linear / OutBounce / InOutElastic).
- **ColorAnimation** — RGBA interpolation; includes a C++ `QPropertyAnimation` pattern for a custom `QColor` property and an ASCII RGB-change diagram.
- **PathAnimation** — motion along cubic-Bézier paths; includes the C++ `QVariantAnimation`+`QPainterPath::pointAtPercent` workaround and an ASCII path shape.
- **SequentialAnimation** — step-chaining with `PauseAnimation`; both QML and C++ (`QSequentialAnimationGroup`) with an ASCII timeline ruler.
- **ParallelAnimation** — simultaneous effects; C++ `QParallelAnimationGroup` and an ASCII multi-lane timeline showing differing durations.
- **Animator types** — scene-graph-thread animation (`OpacityAnimator`, `XAnimator`, etc.); architecture diagram showing main-thread bypass to GPU.
- **SmoothedAnimation / SpringAnimation** — physics-style followers; ASCII oscillation and damping-comparison diagrams.

The document closes with a full C++ backend integration example and a summary reference table.

# 48. Qt Animations: Types & Composition

---

## Table of Contents

1. [Introduction](#introduction)
2. [The Qt Animation Framework Architecture](#architecture)
3. [PropertyAnimation](#propertyanimation)
4. [NumberAnimation](#numberanimation)
5. [ColorAnimation](#coloranimation)
6. [PathAnimation](#pathanimation)
7. [SequentialAnimation](#sequentialanimation)
8. [ParallelAnimation](#parallelanimation)
9. [Animator (Scene-Graph Thread)](#animator)
10. [SmoothedAnimation](#smoothedanimation)
11. [SpringAnimation](#springanimation)
12. [Composition Patterns](#composition-patterns)
13. [C++ Backend Integration](#cpp-backend)
14. [Summary](#summary)

---

## 1. Introduction <a name="introduction"></a>

Qt provides a rich animation system that spans both QML (declarative) and C++ (imperative) layers.
Animations in Qt are not mere timers — they integrate with the property system, the scene graph
render thread, and the Qt Quick visual engine to produce smooth, hardware-accelerated transitions.

The animation framework revolves around three key ideas:

- **Target + Property**: every animation drives a named property on a QObject or QML item.
- **Duration + Easing**: time curve control over the interpolation.
- **Composition**: animations can be chained (sequential) or overlapped (parallel).

The class hierarchy in C++ looks roughly like this:

```
QAbstractAnimation
 ├── QVariantAnimation
 │    └── QPropertyAnimation        ← drives any Q_PROPERTY
 ├── QAnimationGroup
 │    ├── QSequentialAnimationGroup ← one after another
 │    └── QParallelAnimationGroup   ← all at once
 └── QPauseAnimation               ← time gap inside a group
```

In QML the equivalent types live in the `QtQuick` module and are used inline inside item
declarations or triggered from JavaScript / states.

---

## 2. The Qt Animation Framework Architecture <a name="architecture"></a>

```
  ┌─────────────────────────────────────────────────────────────┐
  │                   Qt Animation Stack                        │
  │                                                             │
  │  QML Layer                  C++ Layer                       │
  │  ─────────────────          ────────────────────────────    │
  │  PropertyAnimation          QPropertyAnimation              │
  │  NumberAnimation            QVariantAnimation               │
  │  ColorAnimation             (custom interpolation)          │
  │  PathAnimation              (QPainterPath + timer)          │
  │  SequentialAnimation        QSequentialAnimationGroup       │
  │  ParallelAnimation          QParallelAnimationGroup         │
  │  Animator  ─────────────►  Scene Graph Thread (render)      │
  │  SmoothedAnimation          (physics-style, QML only)       │
  │  SpringAnimation            (physics-style, QML only)       │
  │                                                             │
  │  ┌──────────┐   ┌─────────────┐   ┌──────────────────────┐ │
  │  │ Behavior │──►│ Transition  │──►│ State + StateGroup   │ │
  │  └──────────┘   └─────────────┘   └──────────────────────┘ │
  └─────────────────────────────────────────────────────────────┘
        │                                       │
        ▼                                       ▼
  QTimeLine / QTimer               Qt Scene Graph (GPU thread)
```

All standard animations run on the **main (GUI) thread** and update properties at each timer tick
(typically 60 Hz). The `Animator` subtypes are an exception — they run their interpolation on the
**scene graph render thread**, which avoids stalls caused by main-thread JavaScript or C++ logic.

---

## 3. PropertyAnimation <a name="propertyanimation"></a>

`PropertyAnimation` is the most general QML animation type. It interpolates *any* animatable
property (position, opacity, scale, rotation, custom numeric/color properties).

### Key Properties

| Property   | Type     | Description                              |
|------------|----------|------------------------------------------|
| `target`   | object   | The item whose property is animated      |
| `property` | string   | Name of the property (e.g. `"opacity"`)  |
| `from`     | variant  | Start value (optional, uses current)     |
| `to`       | variant  | End value                                |
| `duration` | int (ms) | Animation duration in milliseconds       |
| `easing`   | Easing   | Easing curve (e.g. `Easing.OutBounce`)   |
| `loops`    | int      | Number of repeats (`Animation.Infinite`) |

### QML Example

```qml
// PropertyAnimation – fade a rectangle in/out on click
import QtQuick 2.15

Rectangle {
    id: box
    width: 120; height: 120
    color: "steelblue"
    opacity: 1.0

    PropertyAnimation {
        id: fadeAnim
        target:   box
        property: "opacity"
        from:     1.0
        to:       0.0
        duration: 800
        easing.type: Easing.InOutQuad
    }

    MouseArea {
        anchors.fill: parent
        onClicked: fadeAnim.running = !fadeAnim.running
    }
}
```

### C++ Equivalent

```cpp
#include <QPropertyAnimation>
#include <QWidget>

// Animate the "windowOpacity" property of a QWidget
auto *anim = new QPropertyAnimation(myWidget, "windowOpacity", this);
anim->setDuration(800);
anim->setStartValue(1.0);
anim->setEndValue(0.0);
anim->setEasingCurve(QEasingCurve::InOutQuad);
anim->start(QAbstractAnimation::DeleteWhenStopped);
```

### ASCII Timeline

```
t=0ms          t=400ms        t=800ms
  |               |               |
  ●───────────────────────────────►  opacity
  1.0   InOutQuad easing        0.0

  fast at start, decelerates at end:
  ████████████▓▓▓▒▒░░░░░  (visual fade)
```

---

## 4. NumberAnimation <a name="numberanimation"></a>

`NumberAnimation` is a specialisation of `PropertyAnimation` for `real` (floating-point) values.
It is optimised for numeric interpolation — position, scale, angle, progress values, etc.

```qml
// Slide a rectangle 200 px to the right when clicked
Rectangle {
    id: slider
    width: 80; height: 80
    color: "tomato"
    x: 50

    NumberAnimation on x {
        id: slideRight
        to: 250
        duration: 600
        easing.type: Easing.OutCubic
        running: false
    }

    MouseArea { anchors.fill: parent; onClicked: slideRight.running = true }
}
```

### C++ – Animating a Custom Q_PROPERTY

```cpp
// myitem.h
class MyItem : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal progress READ progress WRITE setProgress NOTIFY progressChanged)
public:
    qreal progress() const { return m_progress; }
    void  setProgress(qreal v) { if (m_progress != v) { m_progress = v; emit progressChanged(); } }
signals:
    void progressChanged();
private:
    qreal m_progress = 0.0;
};

// main.cpp
MyItem item;
auto *anim = new QPropertyAnimation(&item, "progress");
anim->setDuration(1200);
anim->setStartValue(0.0);
anim->setEndValue(1.0);
anim->setLoopCount(-1);  // infinite
anim->start();
```

### ASCII – Easing Comparison

```
  Easing.Linear        Easing.OutBounce       Easing.InOutElastic
  ─────────────        ────────────────       ───────────────────
  value                value                  value
  1.0 ┤         ●      1.0 ┤      ●●●●●       1.0 ┤           ●●●
      │       ╱            │    ●●             0.8 ┤         ●●
  0.5 ┤     ╱         0.5 ┤  ●●               0.5 ┤   ──────
      │   ╱                │●                 0.2 ┤●●
  0.0 ●─╱             0.0 ●─────────────      0.0 ●───────────────
      0    duration        0    duration           0    duration
```

---

## 5. ColorAnimation <a name="coloranimation"></a>

`ColorAnimation` interpolates between two `color` values, smoothly transitioning hue, saturation,
and lightness (internally Qt uses RGBA linear interpolation).

```qml
// Animate a rectangle's colour from blue to red on hover
Rectangle {
    id: colorBox
    width: 140; height: 80
    color: "steelblue"

    ColorAnimation on color {
        id: colorShift
        to:       "crimson"
        duration: 500
        easing.type: Easing.InOutSine
        running: false
    }

    HoverHandler {
        onHoveredChanged: colorShift.running = hovered
    }
}
```

### C++ Colour Animation

```cpp
// ColorAnimation is not a distinct C++ class – use QPropertyAnimation
// with a Q_PROPERTY(QColor ...) target.

class ColorWidget : public QWidget {
    Q_OBJECT
    Q_PROPERTY(QColor bgColor READ bgColor WRITE setBgColor)
public:
    QColor bgColor() const { return palette().window().color(); }
    void setBgColor(const QColor &c) {
        QPalette p = palette();
        p.setColor(QPalette::Window, c);
        setPalette(p);
        update();
    }
};

// Usage:
auto *anim = new QPropertyAnimation(colorWidget, "bgColor");
anim->setDuration(500);
anim->setStartValue(QColor("steelblue"));
anim->setEndValue(QColor("crimson"));
anim->setEasingCurve(QEasingCurve::InOutSine);
anim->start();
```

### ASCII – RGB Interpolation

```
  t=0                  t=250ms              t=500ms
  ┌────────────┐       ┌────────────┐       ┌────────────┐
  │ steelblue  │  ───► │  purple    │  ───► │  crimson   │
  │ R:70 G:130 │       │ R:162 G:67 │       │ R:220 G:20 │
  │ B:180      │       │ B:100      │       │ B:60       │
  └────────────┘       └────────────┘       └────────────┘
```

---

## 6. PathAnimation <a name="pathanimation"></a>

`PathAnimation` moves an item along a `Path` (which may include lines, curves, arcs, and
`PathCurve` / `PathQuad` / `PathCubic` segments). The item can be made to auto-rotate to follow
the tangent direction.

```qml
import QtQuick 2.15

Item {
    width: 400; height: 300

    // The path itself (not visible unless stroked by PathView or Shape)
    Path {
        id: motionPath
        startX: 40; startY: 150
        PathCubic {
            x: 360; y: 150
            control1X: 120; control1Y: 40
            control2X: 280; control2Y: 260
        }
    }

    Rectangle {
        id: mover
        width: 30; height: 30
        color: "darkorange"
        radius: 6

        PathAnimation {
            id: pathAnim
            target:    mover
            path:      motionPath
            duration:  2000
            loops:     Animation.Infinite
            orientToPath: true   // rotate to follow the curve tangent
            easing.type: Easing.InOutSine
        }
        Component.onCompleted: pathAnim.start()
    }
}
```

### C++ Path Animation (Manual)

Qt does not expose a direct C++ `PathAnimation` class matching the QML type. The pattern is to use
`QVariantAnimation` with a custom interpolation callback on a `QPainterPath`:

```cpp
#include <QVariantAnimation>
#include <QPainterPath>
#include <QPointF>

QPainterPath path;
path.moveTo(40, 150);
path.cubicTo(120, 40, 280, 260, 360, 150);

auto *anim = new QVariantAnimation(this);
anim->setDuration(2000);
anim->setStartValue(0.0);
anim->setEndValue(1.0);
anim->setLoopCount(-1);

connect(anim, &QVariantAnimation::valueChanged, [=](const QVariant &v) {
    qreal t = v.toReal();
    QPointF pos = path.pointAtPercent(t);
    myItem->setPosition(pos);  // apply to your item
});

anim->start();
```

### ASCII – Path Shape

```
  startX=40,y=150           control1(120,40)
       ●                        *
        ╲                      ╱
         ╲_____________________╱
         ╱                      ╲
        ╱                        ╲_____●  endX=360,y=150
       *                     control2(280,260)

  Item travels: ●──╮──╯──╰──╮──●
                     S-curve path
```

---

## 7. SequentialAnimation <a name="sequentialanimation"></a>

`SequentialAnimation` runs its child animations **one after another**. Child animations may be any
animation type — including nested `ParallelAnimation` or `SequentialAnimation` groups.
`PauseAnimation` inserts a delay between steps.

```qml
// Move right, pause, fade out – in sequence
Rectangle {
    id: seqBox
    width: 80; height: 80
    color: "mediumseagreen"
    x: 20; opacity: 1.0

    SequentialAnimation {
        id: seqAnim
        loops: 1

        NumberAnimation {
            target: seqBox; property: "x"
            to: 280; duration: 500
            easing.type: Easing.OutQuad
        }

        PauseAnimation { duration: 300 }

        PropertyAnimation {
            target: seqBox; property: "opacity"
            to: 0.0; duration: 400
        }
    }

    Component.onCompleted: seqAnim.start()
}
```

### C++ Sequential Group

```cpp
#include <QSequentialAnimationGroup>
#include <QPropertyAnimation>
#include <QPauseAnimation>

auto *seq = new QSequentialAnimationGroup(this);

auto *moveAnim = new QPropertyAnimation(myWidget, "pos");
moveAnim->setDuration(500);
moveAnim->setEndValue(QPoint(280, myWidget->y()));
moveAnim->setEasingCurve(QEasingCurve::OutQuad);

auto *pause = new QPauseAnimation(300);

auto *fadeAnim = new QPropertyAnimation(myWidget, "windowOpacity");
fadeAnim->setDuration(400);
fadeAnim->setEndValue(0.0);

seq->addAnimation(moveAnim);
seq->addAnimation(pause);
seq->addAnimation(fadeAnim);

connect(seq, &QSequentialAnimationGroup::finished, this, [=]() {
    qDebug() << "Sequence complete";
});

seq->start(QAbstractAnimation::DeleteWhenStopped);
```

### ASCII – Timeline

```
  0ms        500ms  800ms     1200ms
  │           │      │          │
  │──[MOVE]──►│──[■]─│──[FADE]──►
     x: 20→280  pause   opacity
                300ms   1.0 → 0.0
```

---

## 8. ParallelAnimation <a name="parallelanimation"></a>

`ParallelAnimation` starts all child animations **simultaneously**. Animations with different
durations finish independently; the group finishes when the *longest* child completes.

```qml
// Simultaneously move right AND rotate AND scale
Rectangle {
    id: parBox
    width: 80; height: 80
    color: "mediumpurple"
    x: 20; rotation: 0; scale: 1.0

    ParallelAnimation {
        id: parAnim

        NumberAnimation {
            target: parBox; property: "x"
            to: 280; duration: 700
            easing.type: Easing.OutCubic
        }

        NumberAnimation {
            target: parBox; property: "rotation"
            to: 360; duration: 700
        }

        NumberAnimation {
            target: parBox; property: "scale"
            to: 1.5; duration: 400   // finishes earlier
            easing.type: Easing.OutElastic
        }
    }

    MouseArea { anchors.fill: parent; onClicked: parAnim.start() }
}
```

### C++ Parallel Group

```cpp
#include <QParallelAnimationGroup>
#include <QPropertyAnimation>

auto *group = new QParallelAnimationGroup(this);

// Geometry animation
auto *geomAnim = new QPropertyAnimation(myWidget, "geometry");
geomAnim->setDuration(700);
geomAnim->setEndValue(QRect(280, myWidget->y(), 80, 80));
geomAnim->setEasingCurve(QEasingCurve::OutCubic);

// Opacity animation (shorter – finishes at 400ms)
auto *opacAnim = new QPropertyAnimation(myWidget, "windowOpacity");
opacAnim->setDuration(400);
opacAnim->setEndValue(0.5);

group->addAnimation(geomAnim);
group->addAnimation(opacAnim);
group->start();
```

### ASCII – Timeline

```
  0ms             400ms          700ms
  │                 │              │
  ├──────[MOVE x]───────────────►  │
  │                                │
  ├──────[ROTATE]────────────────► │
  │                                │
  ├──[SCALE]──────►                │
       ends early!          group ends

  All start at t=0; group ends at t=700ms (longest child)
```

---

## 9. Animator (Scene-Graph Thread) <a name="animator"></a>

Standard QML animations update properties on the **main thread**. If the main thread is busy (JS
computations, model loading, etc.), animations can stutter.

`Animator` subtypes solve this by driving interpolation on the **Qt Scene Graph render thread**,
in sync with the GPU's vsync. Available Animator types:

| Animator Type      | Drives property  |
|--------------------|-----------------|
| `OpacityAnimator`  | `opacity`        |
| `XAnimator`        | `x`              |
| `YAnimator`        | `y`              |
| `ScaleAnimator`    | `scale`          |
| `RotationAnimator` | `rotation`       |
| `UniformAnimator`  | ShaderEffect uniform |

```qml
// OpacityAnimator – smooth fade even under main-thread load
Rectangle {
    id: gpuBox
    width: 100; height: 100
    color: "dodgerblue"
    opacity: 1.0

    OpacityAnimator on opacity {
        from: 1.0; to: 0.2
        duration: 1000
        loops: Animation.Infinite
        easing.type: Easing.InOutSine
        running: true
    }
}
```

```qml
// SequentialAnimation containing Animator types
Rectangle {
    id: animatorItem
    width: 80; height: 80
    color: "coral"

    SequentialAnimation {
        loops: Animation.Infinite

        XAnimator {
            target: animatorItem
            from: 20; to: 300; duration: 600
        }

        XAnimator {
            target: animatorItem
            from: 300; to: 20; duration: 600
        }
    }
}
```

### Architecture Diagram

```
  ┌──────────────────────────────────────┐
  │           Main Thread                │
  │  JS / C++ logic   PropertyAnimation  │
  │         │                │           │
  │         │         Property updates   │
  └─────────┼────────────────┼───────────┘
            │                │  (stall risk!)
  ┌─────────▼────────────────▼───────────┐
  │       Scene Graph Render Thread      │
  │                                      │
  │   OpacityAnimator  XAnimator  ...    │
  │           │                          │
  │     Interpolation at vsync rate      │
  │           │                          │
  │   ┌───────▼────────────────────┐     │
  │   │     GPU / OpenGL / Vulkan  │     │
  │   └────────────────────────────┘     │
  └──────────────────────────────────────┘
  Animators bypass main-thread entirely!
```

> **Constraint**: Animator types can only target immediate visual properties of `Item` (`x`, `y`,
> `opacity`, `scale`, `rotation`). They cannot animate arbitrary properties.

---

## 10. SmoothedAnimation <a name="smoothedanimation"></a>

`SmoothedAnimation` continuously tracks a changing target value and smoothly follows it with
velocity-limited interpolation. Unlike a fixed-duration animation, it adapts when the target
changes mid-animation — always reaching the new target smoothly.

```qml
// A square follows the mouse with SmoothedAnimation
Item {
    width: 400; height: 400

    Rectangle {
        id: follower
        width: 50; height: 50
        color: "limegreen"
        radius: 8

        SmoothedAnimation on x {
            velocity: 200    // pixels per second (max speed)
            duration: -1     // -1 = velocity-controlled, not duration-controlled
        }

        SmoothedAnimation on y {
            velocity: 200
        }
    }

    MouseArea {
        anchors.fill: parent
        onMouseXChanged: follower.x = mouseX - 25
        onMouseYChanged: follower.y = mouseY - 25
    }
}
```

### Key Properties

| Property   | Description                                           |
|------------|-------------------------------------------------------|
| `velocity` | Maximum speed in units/second (`-1` = unlimited)      |
| `duration` | Max time to reach target (overrides velocity if set)  |
| `reversingDuration` | Duration when reversing direction               |

### ASCII – SmoothedAnimation vs Abrupt Change

```
  Without SmoothedAnimation:        With SmoothedAnimation (velocity=200):
  position                          position
  300 ┤     ●────────────────        300 ┤              ╭──────────●
      │                                  │            ╭╯
  150 ┤                                  │          ╭╯
      │                                  │        ╭╯
   50 ●────●                          50 ●──────╯
      0   t                              0              t
      (instant jump)                     (smooth follow)
```

---

## 11. SpringAnimation <a name="springanimation"></a>

`SpringAnimation` simulates a **physics-based spring** that overshoots and oscillates around the
target value before settling. It is defined by:

- `spring` — stiffness coefficient (higher = faster oscillation)
- `damping` — energy loss per oscillation (higher = stops sooner)
- `mass` — virtual mass (higher = slower, more momentum)
- `epsilon` — threshold below which the animation is considered settled

```qml
// Ball springs toward cursor position
Item {
    width: 400; height: 400

    Rectangle {
        id: springBall
        width: 40; height: 40
        radius: 20
        color: "orangered"

        SpringAnimation on x {
            spring:  2.0
            damping: 0.2
            mass:    1.0
            epsilon: 0.5
        }

        SpringAnimation on y {
            spring:  2.0
            damping: 0.2
            mass:    1.0
            epsilon: 0.5
        }
    }

    MouseArea {
        anchors.fill: parent
        onMouseXChanged: springBall.x = mouseX - 20
        onMouseYChanged: springBall.y = mouseY - 20
    }
}
```

### ASCII – Spring Oscillation (underdamped)

```
  position
  target+30 ┤    ●
            │   ╱ ╲
  target+15 ┤  ╱   ╲       ●
            │ ╱     ╲     ╱ ╲
  target    ┤╱       ╲───╱   ╲──●────── (settles)
            │               ╲ ╱
  target-10 ┤                ●
            0                          time
             ◄──overshoot──►◄──damp──►
```

### Damping Behaviour

```
  spring=2, damping=0.1  (under-damped) → many oscillations
  spring=2, damping=0.5  (balanced)     → 1–2 overshoots
  spring=2, damping=1.0  (over-damped)  → approaches without overshoot
  spring=2, damping=2.0  (critically)   → fastest settle, no bounce
```

---

## 12. Composition Patterns <a name="composition-patterns"></a>

Real UIs combine animation types. Below are two practical composition patterns.

### Pattern A – Button Press Feedback (Parallel + Sequential)

```qml
Rectangle {
    id: btn
    width: 160; height: 50
    color: "#3498db"
    radius: 8

    Text { anchors.centerIn: parent; text: "Click Me"; color: "white" }

    // On press: quickly shrink + darken; on release: bounce back + lighten
    SequentialAnimation {
        id: pressAnim

        ParallelAnimation {
            NumberAnimation { target: btn; property: "scale"; to: 0.93; duration: 80 }
            ColorAnimation  { target: btn; property: "color"; to: "#2980b9"; duration: 80 }
        }

        ParallelAnimation {
            NumberAnimation {
                target: btn; property: "scale"; to: 1.0; duration: 300
                easing.type: Easing.OutElastic; easing.amplitude: 1.2
            }
            ColorAnimation  { target: btn; property: "color"; to: "#3498db"; duration: 180 }
        }
    }

    MouseArea {
        anchors.fill: parent
        onPressed:  pressAnim.start()
    }
}
```

### Pattern B – Loading Spinner (Parallel loops + Animator)

```qml
Item {
    id: spinner
    width: 60; height: 60

    // 3 dots, staggered phase using SequentialAnimation + PauseAnimation
    Repeater {
        model: 3
        Rectangle {
            property int idx: index
            width: 14; height: 14; radius: 7
            color: "white"
            x: 23; y: 23

            transform: [
                Translate { x: -23 + idx * 23 }
            ]

            SequentialAnimation {
                loops: Animation.Infinite

                PauseAnimation      { duration: idx * 180 }
                NumberAnimation     { target: parent; property: "scale"; to: 1.4; duration: 250 }
                NumberAnimation     { target: parent; property: "scale"; to: 0.8; duration: 250 }
                PauseAnimation      { duration: (2 - idx) * 180 }
            }
        }
    }
}
```

### ASCII – Staggered Dot Phases

```
  t:   0ms  180ms  360ms  540ms  720ms  900ms
  dot0: ▲    ▼     ──     ▲     ▼     ──
  dot1: ──   ▲     ▼      ──    ▲     ▼
  dot2: ──   ──    ▲      ▼     ──    ▲
           ▲=scale up  ▼=scale down  ──=pause
```

---

## 13. C++ Backend Integration <a name="cpp-backend"></a>

Often a QML UI front-end is backed by C++ logic. Animations can be driven from C++ via
`QMetaObject::invokeMethod` or by exposing `Q_PROPERTY` targets.

### Exposing an Animated Progress Property to QML

```cpp
// progressmodel.h
#pragma once
#include <QObject>
#include <QPropertyAnimation>

class ProgressModel : public QObject {
    Q_OBJECT
    Q_PROPERTY(qreal progress READ progress WRITE setProgress NOTIFY progressChanged)

public:
    explicit ProgressModel(QObject *parent = nullptr);

    qreal progress() const { return m_progress; }
    void  setProgress(qreal v);

    Q_INVOKABLE void animateTo(qreal target, int duration = 600);

signals:
    void progressChanged();

private:
    qreal              m_progress = 0.0;
    QPropertyAnimation m_anim;
};
```

```cpp
// progressmodel.cpp
#include "progressmodel.h"

ProgressModel::ProgressModel(QObject *parent)
    : QObject(parent), m_anim(this, "progress")
{
    m_anim.setEasingCurve(QEasingCurve::OutCubic);
}

void ProgressModel::setProgress(qreal v) {
    if (qFuzzyCompare(m_progress, v)) return;
    m_progress = v;
    emit progressChanged();
}

void ProgressModel::animateTo(qreal target, int duration) {
    m_anim.stop();
    m_anim.setDuration(duration);
    m_anim.setStartValue(m_progress);
    m_anim.setEndValue(target);
    m_anim.start();
}
```

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "progressmodel.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    ProgressModel model;
    engine.rootContext()->setContextProperty("progressModel", &model);

    engine.load(QUrl("qrc:/main.qml"));
    return app.exec();
}
```

```qml
// main.qml — consuming the C++ animated property
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true; width: 400; height: 200

    Column {
        anchors.centerIn: parent
        spacing: 12

        Rectangle {
            width: 300 * progressModel.progress
            height: 24
            color: "steelblue"
            radius: 4
            Behavior on width { NumberAnimation { duration: 50 } }
        }

        Text { text: Math.round(progressModel.progress * 100) + "%" }

        Button {
            text: "Animate to 80%"
            onClicked: progressModel.animateTo(0.8, 900)
        }
    }
}
```

---

## 14. Summary <a name="summary"></a>

```
  ┌─────────────────────────────────────────────────────────────────────────┐
  │               Qt Animation Types – Quick Reference                      │
  ├───────────────────────┬────────────────────┬───────────────────────────┤
  │ Type                  │ Use Case           │ Key Trait                 │
  ├───────────────────────┼────────────────────┼───────────────────────────┤
  │ PropertyAnimation     │ Any QML property   │ Most general type         │
  │ NumberAnimation       │ Numeric (real)     │ Optimised interpolation   │
  │ ColorAnimation        │ Color values       │ RGBA smooth transition    │
  │ PathAnimation         │ Curved paths       │ orientToPath support      │
  │ SequentialAnimation   │ Step-by-step chain │ Order-dependent flow      │
  │ ParallelAnimation     │ Concurrent effects │ All start at t=0          │
  │ Animator subtypes     │ GPU-thread smooth  │ No main-thread dependency │
  │ SmoothedAnimation     │ Follow target      │ Velocity-limited tracking │
  │ SpringAnimation       │ Bouncy / physical  │ spring+damping+mass model │
  └───────────────────────┴────────────────────┴───────────────────────────┘
```

### Key Takeaways

**PropertyAnimation / NumberAnimation / ColorAnimation** are the bread-and-butter of Qt Quick UI
polish. They are simple, predictable, and duration-controlled.

**PathAnimation** is best for guided motion along curves — ideal for tutorial overlays, game
objects, or custom loaders.

**SequentialAnimation and ParallelAnimation** are the composition primitives. Nesting them freely
allows complex, multi-stage transitions with no imperative timer management.

**Animator types** (OpacityAnimator, XAnimator, etc.) should be used for always-running visual
effects (spinners, pulsing indicators) where main-thread activity must not cause visible stutter.

**SmoothedAnimation** is ideal for data-driven UIs where a displayed value changes at arbitrary
times and should always transition gracefully (e.g. live dashboards, map views).

**SpringAnimation** brings physical realism to pointer-following or gesture-driven elements, making
UIs feel tangible and alive with minimal configuration.

**C++ integration** via `QPropertyAnimation` and `QAnimationGroup` mirrors the QML API completely,
making it straightforward to drive animations from business logic without coupling the view layer.

---

*Document covers Qt 5.15 / Qt 6.x — API is largely identical across versions.*