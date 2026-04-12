# 99. QML Shaders & Visual Effects (Qt 6.5+ MultiEffect)

**Structure highlights:**

- **Architecture Overview** — ASCII diagrams showing the old multi-pass chain vs. the new single-pass `MultiEffect`, plus the Qt Quick Scene Graph / RHI layer stack
- **MultiEffect sections** — blur, colorize/brightness, drop shadow, mask, and how all four combine in one shader pass, with annotated QML examples and a `BlurController` C++ class using `QQmlProperty`
- **Qt Quick Effect Maker (QQEM)** — workflow diagram, how to consume exported `.qml`/`.qsb` files, and a `ShaderCompiler` C++ class wrapping the `qsb` CLI tool
- **Raw ShaderEffect** — full GLSL 440 fragment shaders (pixelate, chromatic aberration, wave distortion), a `ShaderEffectController` for driving uniforms from C++, and a ping-pong feedback loop pattern
- **Performance Comparison** — ASCII table comparing FBO count, draw calls, and GPU/memory cost across all approaches
- **C++ Scene Graph integration** — `QQuickItem` + `QSGMaterial` + `QSGMaterialShader` subclassing for fully custom effects
- **Debugging** — env vars, logging categories, `SceneGraphBenchmark` measuring per-frame render times, shader hot-reload watcher
- **Summary** — decision tree for choosing the right API, a boxed key-takeaways table, and reference links

---

## Table of Contents

1. [Introduction](#introduction)
2. [Architecture Overview](#architecture-overview)
3. [MultiEffect: All-in-One Visual Effects](#multieffect-all-in-one-visual-effects)
4. [Blur Effects](#blur-effects)
5. [Colorize & Brightness Effects](#colorize--brightness-effects)
6. [Drop Shadow Effects](#drop-shadow-effects)
7. [Mask Effects](#mask-effects)
8. [Combining Multiple Effects in One Pass](#combining-multiple-effects-in-one-pass)
9. [Qt Quick Effect Maker (QQEM)](#qt-quick-effect-maker-qqem)
10. [ShaderEffect: Raw GLSL Usage](#shadereffect-raw-glsl-usage)
11. [Performance Comparison](#performance-comparison)
12. [C++ Integration with QQuickItem](#c-integration-with-qquickitem)
13. [Custom Effect Authoring Patterns](#custom-effect-authoring-patterns)
14. [Debugging & Profiling](#debugging--profiling)
15. [Summary](#summary)

---

## Introduction

Qt 6.5 introduced `MultiEffect`, a high-performance single-pass visual effect
component for Qt Quick (QML). Before its arrival, developers had to chain
multiple `GraphicalEffect` items — each requiring its own render pass — to
achieve combined results such as blur + shadow + colorization. The result was
heavy GPU overhead and complex scene graphs.

`MultiEffect` consolidates the most commonly needed visual effects into a
**single fragment shader pass**, dramatically reducing draw calls and improving
frame rates. Paired with the **Qt Quick Effect Maker (QQEM)** visual tool for
authoring custom GLSL-based effects, Qt 6.5+ gives developers a powerful and
approachable effects pipeline.

```
  Qt 5 / Qt 6.4 (Old approach)        Qt 6.5+ (New approach)
  ─────────────────────────────        ──────────────────────
  ┌──────────────────────────┐         ┌──────────────────────────┐
  │  Source Image            │         │  Source Image            │
  └────────────┬─────────────┘         └────────────┬─────────────┘
               │                                    │
               ▼  (render pass 1)                   ▼  (single pass)
  ┌──────────────────────────┐         ┌──────────────────────────┐
  │  BlurEffect              │         │  MultiEffect             │
  └────────────┬─────────────┘         │  ● blur                  │
               │                       │  ● shadow                │
               ▼  (render pass 2)      │  ● colorize              │
  ┌──────────────────────────┐         │  ● mask                  │
  │  DropShadow              │         └────────────┬─────────────┘
  └────────────┬─────────────┘                      │
               │                                    ▼
               ▼  (render pass 3)       ┌──────────────────────────┐
  ┌──────────────────────────┐          │  Composited Output       │
  │  ColorizeEffect          │          └──────────────────────────┘
  └────────────┬─────────────┘
               │
               ▼
  ┌──────────────────────────┐
  │  Composited Output       │
  └──────────────────────────┘
  Cost: 3 FBOs + 3 draw calls         Cost: 1 FBO + 1 draw call
```

---

## Architecture Overview

The Qt Quick rendering pipeline uses the **Qt Quick Scene Graph**, which
translates QML item trees into GPU commands via RHI (Rendering Hardware
Interface). RHI abstracts over Vulkan, Metal, Direct3D 11/12, and OpenGL.

```
  QML Scene Graph Architecture
  ═════════════════════════════

  ┌─────────────────────────────────────────────────────┐
  │                    QML Engine                       │
  │  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐  │
  │  │  Rectangle  │  │   Image     │  │ MultiEffect │  │
  │  └──────┬──────┘  └──────┬──────┘  └──────┬──────┘  │
  └─────────┼────────────────┼────────────────┼─────────┘
            │                │                │
            └────────────────┴────────────────┘
                             │
                             ▼
  ┌─────────────────────────────────────────────────────┐
  │              Qt Quick Scene Graph                   │
  │   QSGNode tree  ──►  QSGMaterial  ──►  Shaders      │
  └────────────────────────────┬────────────────────────┘
                               │
                               ▼
  ┌─────────────────────────────────────────────────────┐
  │                  Qt RHI Layer                       │
  │   QRhiGraphicsPipeline  /  QRhiShaderResourceBind.  │
  └──────┬──────────────┬──────────────┬────────────────┘
         │              │              │
         ▼              ▼              ▼
     Vulkan          Metal       Direct3D 11/12
     OpenGL ES
```

`MultiEffect` is implemented as a `QQuickItem` subclass. It reads from a
`source` item, renders into an offscreen FBO (Framebuffer Object), and applies
all enabled effects in one combined fragment shader.

---

## MultiEffect: All-in-One Visual Effects

### QML Import and Basic Setup

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import Qt5Compat.GraphicalEffects   // OLD (Qt 5 style)
import QtQuick.Effects              // NEW (Qt 6.5+ MultiEffect)

ApplicationWindow {
    width: 640; height: 480
    visible: true
    title: "MultiEffect Demo"

    Image {
        id: sourceImage
        source: "qrc:/assets/photo.jpg"
        anchors.centerIn: parent
        width: 300; height: 300
        visible: false   // hide original; MultiEffect renders it
    }

    MultiEffect {
        source: sourceImage
        anchors.fill: sourceImage

        // Blur
        blurEnabled: true
        blur: 0.5          // 0.0 (none) to 1.0 (maximum)
        blurMax: 32        // Max blur radius in pixels

        // Shadow
        shadowEnabled: true
        shadowColor: "#80000000"
        shadowBlur: 0.8
        shadowHorizontalOffset: 4
        shadowVerticalOffset: 4

        // Colorize
        colorizeEnabled: true
        colorize: 0.3
        colorizationColor: "#2060ff"

        // Brightness / Contrast / Saturation
        brightness: 0.1
        contrast: 0.1
        saturation: -0.2
    }
}
```

---

## Blur Effects

MultiEffect provides Gaussian blur with configurable radius. The blur quality
is tunable for performance vs. visual fidelity.

```
  Blur Effect Visualization (ASCII)
  ══════════════════════════════════

  blur: 0.0 (no blur)          blur: 0.4 (medium)         blur: 1.0 (max)
  ┌────────────────────┐        ┌────────────────────┐     ┌────────────────────┐
  │ ██████  ██████     │        │ ▓▓▒▒░░  ▓▓▒▒░░     │     │ ░░░░░░░░░░░░░░░░░░ │
  │ ██████  ██████     │        │ ▓▓▒▒░░  ▓▓▒▒░░     │     │ ░░░░░░░░░░░░░░░░░░ │
  │ ██████████████     │        │ ▓▓▒▒░░░░▓▓▒▒░░     │     │ ░░░░░░░░░░░░░░░░░░ │
  │ ██████  ██████     │        │ ░░▒▒░░  ░░▒▒░░     │     │ ░░░░░░░░░░░░░░░░░░ │
  └────────────────────┘        └────────────────────┘     └────────────────────┘
  Sharp edges                   Soft edges                  Fully blurred
```

### QML: Animated Blur

```qml
// AnimatedBlur.qml
import QtQuick 2.15
import QtQuick.Effects

Item {
    width: 400; height: 300

    Image {
        id: img
        source: "qrc:/photo.jpg"
        anchors.fill: parent
        visible: false
    }

    MultiEffect {
        id: blurEffect
        source: img
        anchors.fill: img
        blurEnabled: true
        blur: 0.0         // starts sharp
        blurMax: 64
        blurMultiplier: 1.0

        SequentialAnimation on blur {
            loops: Animation.Infinite
            NumberAnimation { to: 1.0; duration: 1500; easing.type: Easing.InOutSine }
            NumberAnimation { to: 0.0; duration: 1500; easing.type: Easing.InOutSine }
        }
    }
}
```

### C++: Controlling Blur Programmatically

```cpp
// blurcontroller.h
#pragma once
#include <QObject>
#include <QQuickItem>

class BlurController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(qreal blurAmount READ blurAmount WRITE setBlurAmount
               NOTIFY blurAmountChanged)
public:
    explicit BlurController(QObject *parent = nullptr);

    qreal blurAmount() const { return m_blurAmount; }

    // Find MultiEffect in the QML scene and update blur
    Q_INVOKABLE void applyBlurToItem(QQuickItem *multiEffect, qreal blur);

public slots:
    void setBlurAmount(qreal amount);

signals:
    void blurAmountChanged(qreal amount);

private:
    qreal m_blurAmount = 0.0;
};

// blurcontroller.cpp
#include "blurcontroller.h"
#include <QQmlProperty>

BlurController::BlurController(QObject *parent) : QObject(parent) {}

void BlurController::setBlurAmount(qreal amount)
{
    if (qFuzzyCompare(m_blurAmount, amount))
        return;
    m_blurAmount = qBound(0.0, amount, 1.0);
    emit blurAmountChanged(m_blurAmount);
}

void BlurController::applyBlurToItem(QQuickItem *multiEffect, qreal blur)
{
    if (!multiEffect) return;
    // QQmlProperty gives type-safe access to QML properties from C++
    QQmlProperty blurProp(multiEffect, "blur");
    QQmlProperty blurEnabledProp(multiEffect, "blurEnabled");

    blurEnabledProp.write(blur > 0.0);
    blurProp.write(qBound(0.0, blur, 1.0));
}
```

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "blurcontroller.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    BlurController controller;
    engine.rootContext()->setContextProperty("blurController", &controller);

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

---

## Colorize & Brightness Effects

```
  Colorize Effect Visualization (ASCII)
  ══════════════════════════════════════

  Original              Colorize (blue)        Colorize (red, high)
  ┌──────────────┐      ┌──────────────┐        ┌──────────────┐
  │  ████  ████  │      │  ████  ████  │        │  ████  ████  │
  │  ████  ████  │  ──► │  ████  ████  │   ──►  │  ████  ████  │
  │  ████████    │      │  (blue tint) │        │  (red tint)  │
  │  (RGB color) │      │  c = 0.4     │        │  c = 0.9     │
  └──────────────┘      └──────────────┘        └──────────────┘

  Brightness / Contrast / Saturation pipeline:
  ┌──────────┐   brightness   ┌──────────┐   contrast   ┌──────────┐
  │  Source  │ ────────────── │  Brighter│ ───────────  │  Output  │
  │  pixel   │   +0.0..+1.0   │  /darker │  -1.0..+1.0  │  pixel   │
  └──────────┘                └──────────┘              └──────────┘
                                    │  saturation
                                    │  -1.0 (greyscale) .. +1.0
                                    ▼
                              ┌──────────┐
                              │ Saturated│
                              └──────────┘
```

### QML: Color Grading Panel

```qml
// ColorGradePanel.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtQuick.Effects

Rectangle {
    width: 640; height: 500
    color: "#1e1e1e"

    Image {
        id: srcImg
        source: "qrc:/landscape.jpg"
        visible: false
        width: 400; height: 300
    }

    MultiEffect {
        id: effect
        source: srcImg
        x: 120; y: 20
        width: 400; height: 300

        colorizeEnabled: colorizeSlider.value > 0
        colorize: colorizeSlider.value
        colorizationColor: colorPicker.currentColor

        brightness: brightnessSlider.value
        contrast: contrastSlider.value
        saturation: saturationSlider.value
    }

    ColumnLayout {
        anchors { top: effect.bottom; topMargin: 20; horizontalCenter: parent.horizontalCenter }
        spacing: 8

        Slider { id: colorizeSlider;   from: 0;   to: 1;   value: 0;    stepSize: 0.01 }
        Slider { id: brightnessSlider; from: -1;  to: 1;   value: 0;    stepSize: 0.01 }
        Slider { id: contrastSlider;   from: -1;  to: 1;   value: 0;    stepSize: 0.01 }
        Slider { id: saturationSlider; from: -1;  to: 1;   value: 0;    stepSize: 0.01 }
    }
}
```

---

## Drop Shadow Effects

```
  Drop Shadow Visualization (ASCII)
  ══════════════════════════════════

  No shadow               Soft shadow             Hard shadow + offset
  ┌──────────────────┐    ┌──────────────────┐    ┌──────────────────┐
  │                  │    │                  │    │                  │
  │   ┌────────┐     │    │   ┌────────┐     │    │   ┌────────┐     │
  │   │ BUTTON │     │    │   │ BUTTON │░░   │    │   │ BUTTON │▓▓▓  │
  │   └────────┘     │    │   └────────┘░░   │    │   └────────┘▓▓▓  │
  │                  │    │      ░░░░░░░     │    │      ▓▓▓▓▓▓▓     │
  └──────────────────┘    └──────────────────┘    └──────────────────┘

  shadowBlur: 0               shadowBlur: 0.8         shadowBlur: 0.1
  shadowOffset: 0,0           shadowOffset: 3,3       shadowOffset: 6,6
  ░ = soft penumbra pixels    ▓ = hard shadow pixels
```

### QML: Elevated Card with Shadow

```qml
// ElevatedCard.qml
import QtQuick 2.15
import QtQuick.Effects

Item {
    width: 320; height: 200

    // Source item — hidden, used as MultiEffect input
    Rectangle {
        id: cardSource
        width: 280; height: 160
        x: 20; y: 20
        radius: 12
        color: "#ffffff"
        visible: false

        Text {
            anchors.centerIn: parent
            text: "Elevated Card"
            font.pixelSize: 20
            color: "#333333"
        }
    }

    MultiEffect {
        source: cardSource
        anchors.fill: cardSource

        shadowEnabled: true
        shadowColor: "#55000000"
        shadowBlur: 0.7
        shadowHorizontalOffset: 0
        shadowVerticalOffset: 4
        shadowScale: 1.02   // Slightly larger shadow gives "lifted" feeling
    }
}
```

### C++: QQuickItem Subclass with Drop Shadow

```cpp
// shadowitem.h
#pragma once
#include <QQuickItem>
#include <QColor>

// A custom QQuickItem that exposes shadow properties to QML.
// MultiEffect is typically used purely in QML, but properties
// can be driven from C++ via Q_PROPERTY bindings.

class ShadowItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QColor shadowColor   READ shadowColor   WRITE setShadowColor
               NOTIFY shadowColorChanged)
    Q_PROPERTY(qreal  shadowBlur    READ shadowBlur    WRITE setShadowBlur
               NOTIFY shadowBlurChanged)
    Q_PROPERTY(qreal  elevation     READ elevation     WRITE setElevation
               NOTIFY elevationChanged)
    QML_ELEMENT

public:
    explicit ShadowItem(QQuickItem *parent = nullptr);

    QColor shadowColor() const { return m_shadowColor; }
    qreal  shadowBlur()  const { return m_shadowBlur; }
    qreal  elevation()   const { return m_elevation; }

public slots:
    void setShadowColor(const QColor &color);
    void setShadowBlur (qreal blur);
    void setElevation  (qreal elev);

    // Material Design-inspired: map elevation (0–24dp) to shadow params
    void applyMaterialElevation(qreal dp);

signals:
    void shadowColorChanged(QColor color);
    void shadowBlurChanged (qreal blur);
    void elevationChanged  (qreal elevation);

private:
    QColor m_shadowColor { "#55000000" };
    qreal  m_shadowBlur  { 0.5 };
    qreal  m_elevation   { 2.0 };
};

// shadowitem.cpp
#include "shadowitem.h"
#include <QtMath>

ShadowItem::ShadowItem(QQuickItem *parent) : QQuickItem(parent) {}

void ShadowItem::setShadowColor(const QColor &color)
{
    if (m_shadowColor == color) return;
    m_shadowColor = color;
    emit shadowColorChanged(color);
}

void ShadowItem::setShadowBlur(qreal blur)
{
    blur = qBound(0.0, blur, 1.0);
    if (qFuzzyCompare(m_shadowBlur, blur)) return;
    m_shadowBlur = blur;
    emit shadowBlurChanged(blur);
}

void ShadowItem::setElevation(qreal elev)
{
    if (qFuzzyCompare(m_elevation, elev)) return;
    m_elevation = elev;
    emit elevationChanged(elev);
    applyMaterialElevation(elev);
}

// Material Design: elevation in dp → blur & offset
void ShadowItem::applyMaterialElevation(qreal dp)
{
    // Approximate Material Design shadow curves
    // blur  = log2(dp+1) / 5
    // alpha = lerp(0.2, 0.4, dp/24)
    qreal blur  = qLn(dp + 1.0) / qLn(2.0) / 5.0;
    blur = qBound(0.0, blur, 1.0);

    qreal alpha = 0.2 + (dp / 24.0) * 0.2;
    alpha = qBound(0.0, alpha, 0.5);

    m_shadowColor = QColor::fromRgbF(0, 0, 0, alpha);
    m_shadowBlur  = blur;

    emit shadowColorChanged(m_shadowColor);
    emit shadowBlurChanged(m_shadowBlur);
}
```

---

## Mask Effects

Masking restricts rendering to the alpha channel of a mask image, useful for
revealing shapes, vignettes, and transitions.

```
  Mask Effect Visualization (ASCII)
  ══════════════════════════════════

  Source Image          Mask (circle)           Result
  ┌──────────────┐      ┌──────────────┐         ┌──────────────┐
  │▓▓▓▓▓▓▓▓▓▓▓▓▓ │      │░░░░░░░░░░░░░ │         │░░░░░░░░░░░░░ │
  │▓▓▓▓▓▓▓▓▓▓▓▓▓ │      │░░░░████░░░░░ │         │░░░░▓▓▓▓░░░░░ │
  │▓▓▓▓▓▓▓▓▓▓▓▓▓ │  ──► │░░██████████░ │  ──►    │░░▓▓▓▓▓▓▓▓▓▓░ │
  │▓▓▓▓▓▓▓▓▓▓▓▓▓ │      │░░██████████░ │         │░░▓▓▓▓▓▓▓▓▓▓░ │
  │▓▓▓▓▓▓▓▓▓▓▓▓▓ │      │░░░░████░░░░░ │         │░░░░▓▓▓▓░░░░░ │
  │▓▓▓▓▓▓▓▓▓▓▓▓▓ │      │░░░░░░░░░░░░░ │         │░░░░░░░░░░░░░ │
  └──────────────┘      └──────────────┘         └──────────────┘
  ▓ = visible pixels    ░ = mask alpha=0          Only circle region visible
                        █ = mask alpha=1
```

### QML: Circular Avatar with Mask

```qml
// CircularAvatar.qml
import QtQuick 2.15
import QtQuick.Effects

Item {
    width: 120; height: 120

    Image {
        id: avatarSource
        source: "qrc:/avatar.jpg"
        width: 120; height: 120
        visible: false
    }

    // A circle drawn in QML used as mask
    Rectangle {
        id: circleMask
        width: 120; height: 120
        radius: 60
        color: "white"
        visible: false
        layer.enabled: true     // Must be a layer to be used as mask source
    }

    MultiEffect {
        source: avatarSource
        anchors.fill: avatarSource

        maskEnabled: true
        maskSource: circleMask
        maskThresholdMin: 0.5   // Pixels where mask alpha > 0.5 are visible
        maskSpreadAtMin: 0.0    // Soft edge spread
    }
}
```

### QML: Vignette Effect via Radial Gradient Mask

```qml
// VignetteEffect.qml
import QtQuick 2.15
import QtQuick.Effects

Item {
    width: 600; height: 400

    Image {
        id: photo
        source: "qrc:/photo.jpg"
        width: 600; height: 400
        visible: false
    }

    // RadialGradient as mask: white center, black edges
    Rectangle {
        id: vignetteMask
        width: 600; height: 400
        visible: false
        layer.enabled: true

        gradient: Gradient {
            orientation: Gradient.Radial
            GradientStop { position: 0.0; color: "white" }
            GradientStop { position: 0.7; color: "white" }
            GradientStop { position: 1.0; color: "black" }
        }
    }

    MultiEffect {
        source: photo
        anchors.fill: photo
        maskEnabled: true
        maskSource: vignetteMask
        maskThresholdMin: 0.1
        maskSpreadAtMin: 1.0   // Smooth gradient transition
        maskInverted: false
    }
}
```

---

## Combining Multiple Effects in One Pass

The key advantage of MultiEffect is that **all enabled effects execute inside a
single fragment shader invocation** per pixel.

```
  MultiEffect Internals – Single Shader Pass
  ═══════════════════════════════════════════

  Input texture (source item FBO)
         │
         ▼
  ┌──────────────────────────────────────────────────────┐
  │              FRAGMENT SHADER (one draw call)         │
  │                                                      │
  │  1. Sample source texture (with blur kernel)         │
  │         │                                            │
  │         ▼                                            │
  │  2. Apply colorize / brightness / contrast /         │
  │     saturation color matrix                          │
  │         │                                            │
  │         ▼                                            │
  │  3. Sample shadow offset, accumulate blurred alpha   │
  │         │                                            │
  │         ▼                                            │
  │  4. Sample mask texture, multiply alpha              │
  │         │                                            │
  │         ▼                                            │
  │  5. Write final RGBA to output                       │
  └──────────────────────────────────────────────────────┘
         │
         ▼
  Output to scene graph compositor
```

### QML: Full Combined Effect

```qml
// CombinedEffect.qml
import QtQuick 2.15
import QtQuick.Effects

Item {
    width: 500; height: 400

    Image {
        id: src
        source: "qrc:/hero_image.jpg"
        width: 460; height: 340
        anchors.centerIn: parent
        visible: false
    }

    Rectangle {
        id: roundedMask
        width: 460; height: 340
        radius: 24
        color: "white"
        visible: false
        layer.enabled: true
    }

    MultiEffect {
        source: src
        anchors.fill: src

        // All four effect categories active in ONE pass:

        // 1. Soft blur (frosted glass look)
        blurEnabled: true
        blur: 0.05
        blurMax: 8

        // 2. Drop shadow
        shadowEnabled: true
        shadowColor: "#88000000"
        shadowBlur: 0.6
        shadowHorizontalOffset: 2
        shadowVerticalOffset: 6

        // 3. Color grading
        brightness: 0.05
        contrast: 0.1
        saturation: 0.2
        colorizeEnabled: false   // colorize off, but color grading on

        // 4. Rounded-corner mask
        maskEnabled: true
        maskSource: roundedMask
        maskThresholdMin: 0.5
        maskSpreadAtMin: 0.0
    }
}
```

---

## Qt Quick Effect Maker (QQEM)

Qt Quick Effect Maker (QQEM) is a standalone visual tool for authoring custom
GPU effects without manually writing shader code. It ships with Qt 6.5+ as part
of Qt Design Studio or as a standalone application.

```
  QQEM Workflow
  ═════════════

  ┌─────────────────────────────────────────────────────────────┐
  │                  Qt Quick Effect Maker                      │
  │                                                             │
  │  [Nodes Panel]      [Canvas / Preview]    [Properties]      │
  │  ┌──────────┐       ┌─────────────────┐   ┌─────────────┐   │
  │  │ Source   │──────►│                 │   │ blurAmount  │   │
  │  │ Blur     │──────►│  Live Preview   │   │ [slider]    │   │
  │  │ Colorize │──────►│  of combined    │   │ shadowOpac. │   │
  │  │ Shadow   │──────►│  effect         │   │ [slider]    │   │
  │  │ Output   │       │                 │   └─────────────┘   │
  │  └──────────┘       └─────────────────┘                     │
  │                                                             │
  │  [GLSL Editor]                                              │
  │  ┌──────────────────────────────────────────────────────┐   │
  │  │ void main() {                                        │   │
  │  │   vec4 c = texture(iSource, texCoord);               │   │
  │  │   c.rgb = mix(c.rgb, customColor.rgb, colorAmount);  │   │
  │  │   fragColor = c;                                     │   │
  │  │ }                                                    │   │
  │  └──────────────────────────────────────────────────────┘   │
  └─────────────────────────────────────────────────────────────┘
         │
         │  Export
         ▼
  ┌──────────────────────────────┐
  │  MyEffect.qml                │
  │  MyEffect.frag.qsb           │  ← compiled shader binary
  │  MyEffect.vert.qsb           │
  └──────────────────────────────┘
```

### Using a QQEM-Generated Effect

When QQEM exports an effect, it produces a `.qml` wrapper and compiled `.qsb`
shader files. The QML file is used directly as a component:

```qml
// Using a QQEM-exported custom effect
import QtQuick 2.15

// MyCustomEffect is the .qml file exported from QQEM
// placed in the same qrc: resource tree
MyCustomEffect {
    id: myEffect
    source: targetItem
    anchors.fill: targetItem

    // Properties exposed by the QQEM effect
    blurAmount: 0.5
    glowColor: "#ff4488"
    glowIntensity: 1.2
    timeValue: animTimer.elapsed / 1000.0   // for animated effects
}

FrameAnimation {
    id: animTimer
    running: true
}
```

### QQEM-Generated QML Structure (Typical)

QQEM generates a QML component wrapping `ShaderEffect` with typed properties:

```qml
// MyCustomEffect.qml  (auto-generated by QQEM, shown for understanding)
import QtQuick 2.15

Item {
    id: rootItem
    property var source: null
    property real blurAmount: 0.0
    property color glowColor: "#ff0000"
    property real glowIntensity: 1.0

    ShaderEffect {
        id: shaderEffect
        anchors.fill: parent
        property var iSource: rootItem.source
        property real iBlur: rootItem.blurAmount
        property color iGlowColor: rootItem.glowColor
        property real iGlowIntensity: rootItem.glowIntensity

        vertexShader:   "qrc:/shaders/MyCustomEffect.vert.qsb"
        fragmentShader: "qrc:/shaders/MyCustomEffect.frag.qsb"
    }
}
```

### C++: Compiling Shaders for QQEM/ShaderEffect via qsb Tool

```cpp
// CMakeLists.txt additions for shader compilation

# Qt provides qt_add_shaders() to auto-compile .glsl → .qsb
qt_add_shaders(myapp "my_shaders"
    BATCHABLE
    PRECOMPILE
    OPTIMIZED
    PREFIX "/shaders"
    FILES
        "shaders/MyCustomEffect.vert"
        "shaders/MyCustomEffect.frag"
)

# The .qsb files are embedded in the binary via the Qt resource system.
# Reference them as "qrc:/shaders/MyCustomEffect.frag.qsb" in QML.
```

```cpp
// shadercompiler.h — Optional C++ class to compile shaders at runtime (dev tools)
#pragma once
#include <QObject>
#include <QString>
#include <QProcess>

class ShaderCompiler : public QObject
{
    Q_OBJECT
public:
    explicit ShaderCompiler(QObject *parent = nullptr);

    // Compile a GLSL file to .qsb using the qsb command-line tool
    bool compile(const QString &inputGlsl, const QString &outputQsb,
                 bool optimize = true);

    QString lastError() const { return m_lastError; }

signals:
    void compilationFinished(bool success, const QString &outputPath);

private:
    QString m_lastError;
};

// shadercompiler.cpp
#include "shadercompiler.h"

ShaderCompiler::ShaderCompiler(QObject *parent) : QObject(parent) {}

bool ShaderCompiler::compile(const QString &inputGlsl,
                              const QString &outputQsb,
                              bool optimize)
{
    QProcess proc;
    QStringList args;

    // qsb is the Qt Shader Baker CLI tool
    // It produces platform-independent .qsb shader packages
    args << "-o" << outputQsb;
    if (optimize) args << "--optimize";
    args << "--glsl" << "100es,120,150"   // Target GL/GLES versions
         << "--hlsl" << "50"              // Target HLSL shader model
         << "--msl"  << "12";            // Target Metal shader language
    args << inputGlsl;

    proc.start("qsb", args);
    if (!proc.waitForFinished(10000)) {
        m_lastError = "Timeout waiting for qsb";
        return false;
    }

    if (proc.exitCode() != 0) {
        m_lastError = proc.readAllStandardError();
        emit compilationFinished(false, {});
        return false;
    }

    emit compilationFinished(true, outputQsb);
    return true;
}
```

---

## ShaderEffect: Raw GLSL Usage

`ShaderEffect` gives direct access to custom GLSL fragment and vertex shaders.
It is more flexible but requires manual shader authoring and compilation.

```
  ShaderEffect Pipeline
  ══════════════════════

  QML Properties ───────────────────────────────────────────────┐
  (property var tex, property real amount, ...)                 │
                                                                │
                                                                ▼
  ┌───────────────────────────────────────────────────────────────┐
  │                     ShaderEffect Item                         │
  │                                                               │
  │  Vertex Shader (.vert.qsb)         Fragment Shader (.frag.qsb)│
  │  ┌──────────────────────┐          ┌──────────────────────┐   │
  │  │ #version 440         │          │ #version 440         │   │
  │  │ layout(location=0)   │          │ layout(binding=1)    │   │
  │  │   in vec4 qt_Vertex; │          │   uniform sampler2D  │   │
  │  │ layout(location=0)   │          │       iSource;       │   │
  │  │   out vec2 texCoord; │          │ layout(location=0)   │   │
  │  │                      │    ──►   │   in vec2 texCoord;  │   │
  │  │ void main() {        │          │ layout(location=0)   │   │
  │  │   texCoord =         │          │   out vec4 fragColor;│   │
  │  │    qt_MultiTexCoord0;│          │                      │   │
  │  │   gl_Position = ...  │          │ void main() { ... }  │   │
  │  │ }                    │          └──────────────────────┘   │
  │  └──────────────────────┘                                     │
  └───────────────────────────────────────────────────────────────┘
```

### GLSL Fragment Shader: Pixelate Effect

```glsl
// pixelate.frag  (GLSL 440 for Qt RHI / qsb)
#version 440

layout(location = 0) in  vec2 texCoord;
layout(location = 0) out vec4 fragColor;

layout(binding = 1) uniform sampler2D iSource;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float pixelSize;      // 1.0 = no pixelation, 32.0 = large blocks
    vec2  resolution;     // viewport size in pixels
};

void main()
{
    // Snap UV coordinates to pixel-block grid
    vec2 blockUV = floor(texCoord * resolution / pixelSize)
                   * pixelSize / resolution;

    vec4 color = texture(iSource, blockUV);
    fragColor  = color * qt_Opacity;
}
```

### QML: Using ShaderEffect with Pixelate

```qml
// PixelateEffect.qml
import QtQuick 2.15

Item {
    id: root
    property var source: null
    property real pixelSize: 1.0    // Animate this to "pixelate in"

    ShaderEffect {
        anchors.fill: parent

        property var  iSource:     root.source
        property real pixelSize:   root.pixelSize
        property var  resolution:  Qt.size(root.width, root.height)

        fragmentShader: "qrc:/shaders/pixelate.frag.qsb"

        // Culling and blending
        blending: true
        supportsAtlasTextures: false
    }
}
```

### GLSL Fragment Shader: Chromatic Aberration

```glsl
// chromatic_aberration.frag
#version 440

layout(location = 0) in  vec2 texCoord;
layout(location = 0) out vec4 fragColor;

layout(binding = 1) uniform sampler2D iSource;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float aberrationStrength;   // 0.0 = off, 0.01 = subtle, 0.05 = strong
};

void main()
{
    vec2 direction = texCoord - vec2(0.5);  // Vector from center
    float dist     = length(direction);

    // Offset R, G, B channels by different amounts along radial direction
    vec2 offset = normalize(direction) * dist * aberrationStrength;

    float r = texture(iSource, texCoord + offset       ).r;
    float g = texture(iSource, texCoord                ).g;
    float b = texture(iSource, texCoord - offset       ).b;
    float a = texture(iSource, texCoord                ).a;

    fragColor = vec4(r, g, b, a) * qt_Opacity;
}
```

### C++: Dynamic Shader Uniform Updates

```cpp
// shadereffectcontroller.h
#pragma once
#include <QObject>
#include <QQuickItem>
#include <QQmlProperty>

// Controller for updating ShaderEffect uniform properties from C++
class ShaderEffectController : public QObject
{
    Q_OBJECT
public:
    explicit ShaderEffectController(QObject *parent = nullptr);

    // Connect to a ShaderEffect item and update uniforms
    Q_INVOKABLE void bindToShaderEffect(QQuickItem *shaderEffectItem);
    Q_INVOKABLE void setUniform(const QString &name, const QVariant &value);

    // Animate a float uniform over time (calls setUniform on each frame)
    Q_INVOKABLE void animateUniform(const QString &name,
                                    qreal fromVal, qreal toVal,
                                    int durationMs);

private:
    QQuickItem *m_shaderEffect = nullptr;
};

// shadereffectcontroller.cpp
#include "shadereffectcontroller.h"
#include <QPropertyAnimation>

ShaderEffectController::ShaderEffectController(QObject *parent)
    : QObject(parent) {}

void ShaderEffectController::bindToShaderEffect(QQuickItem *item)
{
    m_shaderEffect = item;
}

void ShaderEffectController::setUniform(const QString &name,
                                         const QVariant &value)
{
    if (!m_shaderEffect) return;

    // ShaderEffect exposes QML properties directly — we use QQmlProperty
    // to write typed values that the RHI shader system picks up
    QQmlProperty prop(m_shaderEffect, name);
    if (!prop.isValid()) {
        qWarning() << "ShaderEffect has no property:" << name;
        return;
    }
    prop.write(value);
}

void ShaderEffectController::animateUniform(const QString &name,
                                             qreal fromVal, qreal toVal,
                                             int durationMs)
{
    if (!m_shaderEffect) return;

    // QPropertyAnimation works on QObject properties.
    // ShaderEffect items are QObject-based, so we can animate
    // their dynamic properties directly.
    auto *anim = new QPropertyAnimation(m_shaderEffect,
                                         name.toUtf8(), this);
    anim->setStartValue(fromVal);
    anim->setEndValue(toVal);
    anim->setDuration(durationMs);
    anim->setEasingCurve(QEasingCurve::InOutSine);
    anim->start(QAbstractAnimation::DeleteWhenStopped);
}
```

---

## Performance Comparison

```
  MultiEffect vs. Chained GraphicalEffects vs. Raw ShaderEffect
  ═══════════════════════════════════════════════════════════════

  Scenario: blur + shadow + colorize on a 400x300 source

  ┌─────────────────────────────────┬──────────┬──────────┬───────────┐
  │ Approach                        │ FBO Uses │Draw Calls│ Relative  │
  │                                 │          │          │ GPU Cost  │
  ├─────────────────────────────────┼──────────┼──────────┼───────────┤
  │ Qt5Compat.GraphicalEffects      │    3     │    3     │  ████████ │
  │ (Blur + DropShadow + Colorize)  │          │          │  HIGH     │
  ├─────────────────────────────────┼──────────┼──────────┼───────────┤
  │ MultiEffect (all 3 in one)      │    1     │    1     │  ██░░░░░░ │
  │                                 │          │          │  LOW      │
  ├─────────────────────────────────┼──────────┼──────────┼───────────┤
  │ Raw ShaderEffect (hand-crafted  │    1     │    1     │  █░░░░░░░ │
  │ combined shader, optimal)       │          │          │  LOWEST   │
  ├─────────────────────────────────┼──────────┼──────────┼───────────┤
  │ Raw ShaderEffect (naively       │    3     │    3     │  ████████ │
  │ chained multiple ShaderEffects) │          │          │  HIGH     │
  └─────────────────────────────────┴──────────┴──────────┴───────────┘

  Memory:
  ┌──────────────────────────────────────────────────────────────────┐
  │ Chained effects: each effect allocates its own FBO texture       │
  │                                                                  │
  │ ┌────────┐  ┌────────┐  ┌────────┐  = 3 × (W×H×4 bytes)          │
  │ │ FBO_1  │  │ FBO_2  │  │ FBO_3  │  = 3 × 480KB (400×300 RGBA)   │
  │ └────────┘  └────────┘  └────────┘  ≈ 1.44 MB extra GPU RAM      │
  │                                                                  │
  │ MultiEffect:  1 FBO  = 1 × 480KB = 480 KB GPU RAM                │
  └──────────────────────────────────────────────────────────────────┘
```

### C++: Benchmarking Scene Graph Render Time

```cpp
// scenegraphbenchmark.h
#pragma once
#include <QObject>
#include <QQuickWindow>
#include <QElapsedTimer>
#include <QVector>

// Attach to a QQuickWindow to measure per-frame scene graph render times.
// Use this to compare MultiEffect vs. old GraphicalEffects performance.
class SceneGraphBenchmark : public QObject
{
    Q_OBJECT
    Q_PROPERTY(qreal averageFrameMs READ averageFrameMs NOTIFY statsUpdated)
    Q_PROPERTY(qreal maxFrameMs     READ maxFrameMs     NOTIFY statsUpdated)

public:
    explicit SceneGraphBenchmark(QObject *parent = nullptr);

    void attachToWindow(QQuickWindow *window);

    qreal averageFrameMs() const;
    qreal maxFrameMs()     const;

signals:
    void statsUpdated();

private slots:
    void onBeforeRendering();
    void onAfterRendering();

private:
    QElapsedTimer   m_timer;
    QVector<qreal>  m_samples;   // ring buffer of last N frame times
    int             m_samplePos = 0;
    static constexpr int kSamples = 60;
};

// scenegraphbenchmark.cpp
#include "scenegraphbenchmark.h"
#include <numeric>
#include <algorithm>

SceneGraphBenchmark::SceneGraphBenchmark(QObject *parent)
    : QObject(parent)
{
    m_samples.resize(kSamples, 0.0);
}

void SceneGraphBenchmark::attachToWindow(QQuickWindow *window)
{
    // These signals are emitted on the render thread
    connect(window, &QQuickWindow::beforeRendering,
            this,   &SceneGraphBenchmark::onBeforeRendering,
            Qt::DirectConnection);
    connect(window, &QQuickWindow::afterRendering,
            this,   &SceneGraphBenchmark::onAfterRendering,
            Qt::DirectConnection);
}

void SceneGraphBenchmark::onBeforeRendering()
{
    m_timer.restart();
}

void SceneGraphBenchmark::onAfterRendering()
{
    qreal ms = m_timer.nsecsElapsed() / 1e6;
    m_samples[m_samplePos % kSamples] = ms;
    ++m_samplePos;

    if (m_samplePos % 30 == 0)   // update stats every 30 frames
        emit statsUpdated();
}

qreal SceneGraphBenchmark::averageFrameMs() const
{
    qreal sum = std::accumulate(m_samples.begin(), m_samples.end(), 0.0);
    return sum / kSamples;
}

qreal SceneGraphBenchmark::maxFrameMs() const
{
    return *std::max_element(m_samples.begin(), m_samples.end());
}
```

---

## C++ Integration with QQuickItem

For advanced use cases, custom visual effects can be implemented by subclassing
`QQuickItem` and providing a custom `QSGNode` tree with a custom `QSGMaterial`.

```
  Custom QQuickItem Effect Architecture
  ═══════════════════════════════════════

  ┌──────────────────────────────────────────────────────────┐
  │  MyEffectItem : QQuickItem                               │
  │  ┌────────────────────────────────────────────────────┐  │
  │  │ Q_PROPERTY(qreal intensity ...) ─── QML binding    │  │
  │  │ QSGNode* updatePaintNode(...)   ─── scene graph    │  │
  │  └────────────────────────────────────────────────────┘  │
  │           │                                              │
  │           ▼  creates / updates                           │
  │  ┌──────────────────────────────────────────────────┐    │
  │  │  QSGGeometryNode                                 │    │
  │  │  ├── QSGGeometry  (fullscreen quad)              │    │
  │  │  └── MyEffectMaterial : QSGMaterial              │    │
  │  │       ├── QSGMaterialShader  (GLSL via QShader)  │    │
  │  │       └── texture + uniforms                     │    │
  │  └──────────────────────────────────────────────────┘    │
  └──────────────────────────────────────────────────────────┘
```

```cpp
// customeffectitem.h
#pragma once
#include <QQuickItem>
#include <QSGGeometryNode>
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QSGTexture>

// ── Material holding uniforms ──────────────────────────────────────────────
class GlowMaterial : public QSGMaterial
{
public:
    QSGMaterialType *type() const override;
    QSGMaterialShader *createShader(QSGRendererInterface::RenderMode) const override;

    float  intensity = 0.5f;
    QColor glowColor { 255, 100, 0 };
    QSGTexture *texture = nullptr;
};

// ── Shader pairing the material to GLSL ───────────────────────────────────
class GlowMaterialShader : public QSGMaterialShader
{
public:
    GlowMaterialShader();

    bool updateUniformData(RenderState &state,
                           QSGMaterial *newMaterial,
                           QSGMaterial *oldMaterial) override;
    void updateSampledImage(RenderState &state, int binding,
                            QSGTexture **texture,
                            QSGMaterial *newMaterial,
                            QSGMaterial *oldMaterial) override;
};

// ── QQuickItem exposing the effect to QML ─────────────────────────────────
class GlowEffectItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(qreal intensity READ intensity WRITE setIntensity
               NOTIFY intensityChanged)
    Q_PROPERTY(QColor glowColor READ glowColor WRITE setGlowColor
               NOTIFY glowColorChanged)
    QML_ELEMENT

public:
    explicit GlowEffectItem(QQuickItem *parent = nullptr);

    qreal  intensity()  const { return m_intensity; }
    QColor glowColor()  const { return m_glowColor; }

public slots:
    void setIntensity(qreal v);
    void setGlowColor(const QColor &c);

signals:
    void intensityChanged(qreal v);
    void glowColorChanged(QColor c);

protected:
    QSGNode *updatePaintNode(QSGNode *old,
                              UpdatePaintNodeData *) override;

private:
    qreal  m_intensity = 0.5;
    QColor m_glowColor { 255, 100, 0 };
};

// customeffectitem.cpp  (abbreviated — focus on updatePaintNode)
#include "customeffectitem.h"
#include <QSGGeometry>

GlowEffectItem::GlowEffectItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);
}

void GlowEffectItem::setIntensity(qreal v)
{
    if (qFuzzyCompare(m_intensity, v)) return;
    m_intensity = qBound(0.0, v, 1.0);
    emit intensityChanged(m_intensity);
    update();   // schedule QSG sync
}

void GlowEffectItem::setGlowColor(const QColor &c)
{
    if (m_glowColor == c) return;
    m_glowColor = c;
    emit glowColorChanged(c);
    update();
}

QSGNode *GlowEffectItem::updatePaintNode(QSGNode *old,
                                          UpdatePaintNodeData *)
{
    // Called on the render thread under scene graph lock.
    // Build or update the geometry node.
    QSGGeometryNode *node = static_cast<QSGGeometryNode *>(old);

    if (!node) {
        node = new QSGGeometryNode;

        // Fullscreen quad geometry (2 triangles, 4 vertices)
        auto *geometry = new QSGGeometry(
            QSGGeometry::defaultAttributes_TexturedPoint2D(), 4);
        geometry->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        node->setGeometry(geometry);
        node->setFlag(QSGNode::OwnsGeometry);

        auto *mat = new GlowMaterial;
        node->setMaterial(mat);
        node->setFlag(QSGNode::OwnsMaterial);
    }

    // Update geometry to match current item bounds
    auto *geometry = node->geometry();
    QSGGeometry::updateTexturedRectGeometry(
        geometry,
        QRectF(0, 0, width(), height()),
        QRectF(0, 0, 1, 1));

    // Update material uniforms
    auto *mat = static_cast<GlowMaterial *>(node->material());
    mat->intensity  = float(m_intensity);
    mat->glowColor  = m_glowColor;
    node->markDirty(QSGNode::DirtyMaterial | QSGNode::DirtyGeometry);

    return node;
}
```

---

## Custom Effect Authoring Patterns

### Pattern 1: Time-Based Animated Effect

```qml
// WaveDistortionEffect.qml
import QtQuick 2.15

Item {
    id: root
    property var source: null
    property real waveAmplitude: 0.02
    property real waveFrequency: 8.0
    property real time: 0.0

    ShaderEffect {
        anchors.fill: parent
        property var  iSource:    root.source
        property real iAmplitude: root.waveAmplitude
        property real iFrequency: root.waveFrequency
        property real iTime:      root.time

        fragmentShader: "qrc:/shaders/wave_distortion.frag.qsb"
    }

    FrameAnimation {
        running: true
        onTriggered: root.time = elapsedTime
    }
}
```

```glsl
// wave_distortion.frag
#version 440

layout(location = 0) in  vec2 texCoord;
layout(location = 0) out vec4 fragColor;
layout(binding = 1) uniform sampler2D iSource;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float iAmplitude;
    float iFrequency;
    float iTime;
};

void main()
{
    // Horizontal sine-wave distortion of UV coordinates
    vec2 uv = texCoord;
    uv.x += sin(uv.y * iFrequency + iTime * 3.14159) * iAmplitude;
    fragColor = texture(iSource, uv) * qt_Opacity;
}
```

### Pattern 2: Render-to-Texture Feedback Loop

```
  Feedback Loop Pattern (e.g., trails / echo effects)
  ══════════════════════════════════════════════════════

  Frame N-1                Frame N
  ┌──────────────┐         ┌──────────────┐
  │  FBO_prev    │──────►  │  ShaderEffect│
  │  (old frame) │  mix    │  + source    │──► FBO_next ──► display
  └──────────────┘  0.85   └──────────────┘
                            ▲
                            │ current source item
                            │
                       ┌──────────┐
                       │ Camera / │
                       │ Dynamic  │
                       │ content  │
                       └──────────┘
  Result: ghost trail of previous frames fading out
```

```qml
// TrailEffect.qml
import QtQuick 2.15

Item {
    id: root
    property var source: null

    // Two ShaderEffectSources swap roles each frame (ping-pong)
    ShaderEffectSource {
        id: ping
        sourceItem: pongEffect   // read from pong
        live: false
        hideSource: true
    }

    ShaderEffect {
        id: pongEffect
        anchors.fill: parent
        property var iCurrent:  root.source
        property var iPrevious: ping

        fragmentShader: "qrc:/shaders/trail.frag.qsb"
    }

    FrameAnimation {
        running: true
        onTriggered: ping.scheduleUpdate()   // grab pong's output each frame
    }
}
```

---

## Debugging & Profiling

```
  Debugging Tools Overview
  ═════════════════════════

  ┌─────────────────────────────────────────────────────┐
  │  QML_IMPORT_TRACE=1   (env var)                     │
  │  → prints shader import paths                       │
  ├─────────────────────────────────────────────────────┤
  │  QSG_INFO=1           (env var)                     │
  │  → prints scene graph renderer info + RHI backend   │
  ├─────────────────────────────────────────────────────┤
  │  QSG_RHI_DEBUG_LAYER=1 (Vulkan validation layers)   │
  │  → GPU API validation errors                        │
  ├─────────────────────────────────────────────────────┤
  │  Qt Quick Profiler (Qt Creator)                     │
  │  → flame graph of scene graph sync + render         │
  ├─────────────────────────────────────────────────────┤
  │  RenderDoc / Metal Frame Capture / Nsight           │
  │  → GPU frame debugger: inspect FBO, draw calls,     │
  │    shader inputs/outputs, texture bindings          │
  └─────────────────────────────────────────────────────┘
```

### C++: Enabling Scene Graph Debug Output

```cpp
// main.cpp with debug instrumentation
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>

int main(int argc, char *argv[])
{
    // Force a specific RHI backend for testing
    // QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);
    // QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

    // Enable scene graph debug output
    qputenv("QSG_INFO", "1");

    // For shader compilation errors, enable verbose RHI logging
    QLoggingCategory::setFilterRules(
        "qt.scenegraph.general=true\n"
        "qt.rhi.*=true\n"
        "qt.quick.effects=true"
    );

    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Connect to scene graph error signal for runtime shader issues
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated,
                     &app, [](QObject *obj, const QUrl &url) {
        if (!obj) {
            qCritical() << "Failed to create QML object from" << url;
        }
    });

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

### C++: Shader Hot-Reload for Development

```cpp
// shaderhotreload.h
#pragma once
#include <QObject>
#include <QFileSystemWatcher>
#include <QQuickItem>

// Watches a .frag file on disk and triggers a ShaderEffect
// to reload when the file changes — useful during development.
class ShaderHotReload : public QObject
{
    Q_OBJECT
public:
    explicit ShaderHotReload(QObject *parent = nullptr);

    void watch(const QString &fragFilePath, QQuickItem *shaderEffectItem);

private slots:
    void onFileChanged(const QString &path);

private:
    QFileSystemWatcher m_watcher;
    QQuickItem        *m_shaderEffect = nullptr;
    QString            m_fragPath;
};

// shaderhotreload.cpp
#include "shaderhotreload.h"
#include <QQmlProperty>
#include <QUrl>

ShaderHotReload::ShaderHotReload(QObject *parent) : QObject(parent)
{
    connect(&m_watcher, &QFileSystemWatcher::fileChanged,
            this, &ShaderHotReload::onFileChanged);
}

void ShaderHotReload::watch(const QString &fragFilePath,
                             QQuickItem *shaderEffectItem)
{
    m_fragPath     = fragFilePath;
    m_shaderEffect = shaderEffectItem;
    m_watcher.addPath(fragFilePath);
}

void ShaderHotReload::onFileChanged(const QString &path)
{
    if (!m_shaderEffect) return;

    // Re-set the fragmentShader property with a cache-busting URL
    // The ShaderEffect will re-read and re-upload the .qsb file
    QQmlProperty prop(m_shaderEffect, "fragmentShader");
    prop.write(QString());                  // clear first
    prop.write(QUrl::fromLocalFile(path));  // re-assign
}
```

---

## Summary

Qt 6.5+ `MultiEffect` represents a significant leap forward for Qt Quick
visual effects:

```
  ╔══════════════════════════════════════════════════════════════════╗
  ║          QML Shaders & Visual Effects — Key Takeaways            ║
  ╠══════════════════════════════════════════════════════════════════╣
  ║                                                                  ║
  ║  1. MULTIEFFECT (import QtQuick.Effects)                         ║
  ║     • Single-pass GPU shader combining blur, shadow,             ║
  ║       colorize, mask                                             ║
  ║     • Replaces chained Qt5Compat.GraphicalEffects                ║
  ║     • 1 FBO + 1 draw call vs. N FBOs + N draw calls              ║
  ║     • Best choice for 90% of everyday UI effects                 ║
  ║                                                                  ║
  ║  2. QT QUICK EFFECT MAKER (QQEM)                                 ║
  ║     • Visual node-based tool for authoring custom GLSL effects   ║
  ║     • Exports ready-to-use .qml + .qsb shader packages           ║
  ║     • Bridges design and engineering workflows                   ║
  ║     • Ships with Qt Design Studio                                ║
  ║                                                                  ║
  ║  3. SHADEREFFECT (raw GLSL)                                      ║
  ║     • Maximum flexibility: full control of vertex/fragment ops   ║
  ║     • Requires qsb (Qt Shader Baker) to compile .glsl → .qsb     ║
  ║     • Supports animated uniforms, texture feedback loops         ║
  ║     • Higher development cost; use for truly custom effects      ║
  ║                                                                  ║
  ║  4. PERFORMANCE GUIDELINES                                       ║
  ║     • Prefer MultiEffect over chained effects always             ║
  ║     • Minimize live: true ShaderEffectSources                    ║
  ║     • Use layer.enabled + layer.effect for static content        ║
  ║     • Profile with Qt Quick Profiler + RenderDoc                 ║
  ║     • Enable QSG_INFO=1 to verify RHI backend                    ║
  ║                                                                  ║
  ║  5. C++ INTEGRATION                                              ║
  ║     • Drive QML MultiEffect / ShaderEffect via QQmlProperty      ║
  ║     • Subclass QQuickItem + QSGMaterial for full custom effects  ║
  ║     • Use qt_add_shaders() in CMake for shader compilation       ║
  ║     • SceneGraph signals (beforeRendering / afterRendering)      ║
  ║       for performance measurement                                ║
  ║                                                                  ║
  ╚══════════════════════════════════════════════════════════════════╝
```

### Choosing the Right Approach

```
  Decision Tree: Which Effect API to Use?
  ════════════════════════════════════════

  Need a visual effect on a QML item?
             │
             ▼
  Is it blur, shadow, colorize, or mask
  (or any combination)?
       │               │
      YES              NO
       │               │
       ▼               ▼
  Use MultiEffect   Do you need complete
  (Qt 6.5+)        shader control?
                       │          │
                      YES         NO
                       │          │
                       ▼          ▼
               Author in QQEM   Qt5Compat
               then ShaderEffect GraphicalEffects
               (or hand-write    (legacy only)
               GLSL + qsb)
```

### References

- Qt Documentation: `QtQuick.Effects` — MultiEffect
- Qt Documentation: `QQuickItem` / `QSGMaterial` / `QSGMaterialShader`
- Qt Blog: "Introducing MultiEffect" (Qt 6.5 release notes)
- Qt Quick Effect Maker: `Qt Design Studio` toolchain
- `qsb` tool documentation: Qt Shader Baker
- Qt RHI documentation: `QRhi`, `QRhiGraphicsPipeline`