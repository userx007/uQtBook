# 32. Custom QQuickItem in C++

- **Architecture Overview** — ASCII diagram showing the GUI/render thread split and how data flows across the synchronization barrier
- **Subclassing QQuickItem** — header layout, constructor, property setters, and the `update()` trigger pattern
- **`updatePaintNode()`** — its contract, threading rules, and what `oldNode` means
- **`QSGGeometryNode`** — vertex buffer setup, drawing modes, and coordinate-space ASCII diagram
- **`QSGFlatColorMaterial`** — usage and the full material hierarchy for context
- **`ItemHasContents`** — why it's non-negotiable and the other relevant flags
- **Complete working example** — full header, `.cpp`, `CMakeLists.txt`, `main.cpp`, and QML, plus an ASCII render of the triangle result
- **Exposing to QML** — Qt 6 `QML_ELEMENT` vs Qt 5 `qmlRegisterType`
- **Advanced techniques** — per-vertex color, indexed geometry (quad), and multi-node hierarchies
- **Common pitfalls** — the four most frequent mistakes with fixes, and a `markDirty()` reference table
- **Summary** — step-by-step checklist and a quick-reference card


## Table of Contents

1. [Introduction](#introduction)
2. [Architecture Overview](#architecture-overview)
3. [Subclassing QQuickItem](#subclassing-qqquickitem)
4. [The Scene Graph and updatePaintNode()](#the-scene-graph-and-updatepaintnode)
5. [QSGGeometryNode](#qsggeometrynode)
6. [QSGFlatColorMaterial](#qsgflatcolormaterial)
7. [The ItemHasContents Flag](#the-itemhascontents-flag)
8. [Complete Working Example](#complete-working-example)
9. [Exposing to QML](#exposing-to-qml)
10. [Advanced Techniques](#advanced-techniques)
11. [Common Pitfalls](#common-pitfalls)
12. [Summary](#summary)

---

## Introduction

Qt Quick's visual items are underpinned by a retained-mode **Scene Graph** that renders via OpenGL, Vulkan, Metal, or Direct3D depending on the platform. While the QML engine ships with a rich library of ready-made items (`Rectangle`, `Image`, `Canvas`, …), there are scenarios where you need pixel-perfect control over geometry, shaders, or GPU-accelerated drawing that QML alone cannot provide:

- Custom GPU-drawn shapes (e.g., waveforms, gauges, graph plots)
- High-performance particle systems
- Integration of third-party rendering libraries
- Hardware-accelerated effects not covered by Qt's built-in items

The solution is to subclass **`QQuickItem`** in C++ and hook into Qt's Scene Graph by overriding **`updatePaintNode()`**. This document walks through every layer of that mechanism with detailed examples.

---

## Architecture Overview

```
 ┌─────────────────────────────────────────────────────────┐
 │                    QML Engine Thread                    │
 │                                                         │
 │   QQuickItem subclass                                   │
 │   ┌──────────────────────────────────────┐              │
 │   │  Properties / geometry / state       │              │
 │   │  setFlag(ItemHasContents)            │              │
 │   │  update()  ──────────────────────────┼──────────┐   │
 │   └──────────────────────────────────────┘          │   │
 └─────────────────────────────────────────────────────────┘
                                                       │
              synchronization barrier                  │
                                                       ▼
 ┌─────────────────────────────────────────────────────────┐
 │                   Render Thread                         │
 │                                                         │
 │   updatePaintNode(oldNode, data)                        │
 │   ┌──────────────────────────────────────┐              │
 │   │  QSGGeometryNode                     │              │
 │   │  ┌───────────────┐ ┌─────────────┐   │              │
 │   │  │ QSGGeometry   │ │ QSGMaterial │   │              │
 │   │  │ (vertices /   │ │ (flat color,│   │              │
 │   │  │  indices)     │ │  texture,   │   │              │
 │   │  └───────────────┘ │  shader...) │   │              │
 │   │                    └─────────────┘   │              │
 │   └──────────────────────────────────────┘              │
 │                        │                                │
 │                        ▼                                │
 │              GPU Draw Calls                             │
 └─────────────────────────────────────────────────────────┘
```

Key insight: **`QQuickItem` lives on the GUI thread; `QSGNode` lives on the render thread.** The only safe place to hand data between them is inside `updatePaintNode()`, which Qt calls while the GUI thread is blocked.

---

## Subclassing QQuickItem

### Minimal Header

```cpp
// coloredtriangle.h
#pragma once
#include <QQuickItem>
#include <QColor>

class ColoredTriangle : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    QML_ELEMENT   // Qt 6: automatic QML registration

public:
    explicit ColoredTriangle(QQuickItem *parent = nullptr);

    QColor color() const { return m_color; }
    void   setColor(const QColor &c);

signals:
    void colorChanged();

protected:
    // The ONE method you must override to draw anything
    QSGNode *updatePaintNode(QSGNode *oldNode,
                             UpdatePaintNodeData *data) override;

private:
    QColor m_color { Qt::red };
};
```

### Constructor — Setting the Flag

```cpp
// coloredtriangle.cpp
#include "coloredtriangle.h"
#include <QSGGeometryNode>
#include <QSGFlatColorMaterial>

ColoredTriangle::ColoredTriangle(QQuickItem *parent)
    : QQuickItem(parent)
{
    // CRITICAL: without this flag Qt will NEVER call updatePaintNode()
    setFlag(ItemHasContents, true);
}
```

### Property Setter — Triggering a Repaint

```cpp
void ColoredTriangle::setColor(const QColor &c)
{
    if (m_color == c)
        return;
    m_color = c;
    emit colorChanged();
    update();   // schedules a call to updatePaintNode() on the render thread
}
```

`update()` does **not** repaint immediately. It posts a request that is coalesced with other pending updates and honoured once per frame before rendering.

---

## The Scene Graph and updatePaintNode()

```
  GUI thread                      Render thread
  ──────────────────────────────────────────────
  item.update()  ─────────────►  [frame begins]
                                  updatePaintNode(old, data)
                                    └─► returns new/modified node
                                  [render scene graph]
                                  [swap buffers]
  ◄────────────── GUI unblocked ──
```

### Signature and Contract

```cpp
QSGNode *QQuickItem::updatePaintNode(QSGNode *oldNode,
                                     UpdatePaintNodeData *data);
```

| Parameter | Meaning |
|-----------|---------|
| `oldNode` | The node returned last frame (or `nullptr` on first call). Reuse it if possible to avoid GPU allocations. |
| `data`    | Carries the `transformNode` that maps the item into the scene; rarely needed directly. |
| **return**| The root `QSGNode` for this item. Return `nullptr` to remove this item from the scene graph. |

**Rules:**
- Never access `QQuickItem` members (or any GUI-thread objects) from here — only data you copied *before* this call.
- Never delete `oldNode` manually — Qt manages scene graph node ownership.
- Always return a valid node (or `nullptr`) — never leave it dangling.

---

## QSGGeometryNode

`QSGGeometryNode` is the standard node for drawable geometry. It combines:

- a **`QSGGeometry`** (vertex buffer description + data)
- a **`QSGMaterial`** (how to shade those vertices)

```
QSGNode  (base, can have children)
  └── QSGGeometryNode
        ├── QSGGeometry       ← "what shape?"
        └── QSGMaterial       ← "what color/texture/shader?"
```

### Creating a Triangle Geometry

```cpp
// 3 vertices, using the built-in "Point2D" attribute set
// (QSGGeometry::defaultAttributes_Point2D provides x,y floats)

auto *geometry = new QSGGeometry(
    QSGGeometry::defaultAttributes_Point2D(),
    3);                                // vertex count

geometry->setDrawingMode(QSGGeometry::DrawTriangles);

// Fill vertex positions (in item-local coordinates, pixels)
QSGGeometry::Point2D *v = geometry->vertexDataAsPoint2D();

float w = static_cast<float>(width());
float h = static_cast<float>(height());

v[0].set(w / 2.0f, 0.0f);   // top-center
v[1].set(0.0f,     h);       // bottom-left
v[2].set(w,        h);       // bottom-right
```

Vertex coordinate space:

```
  (0,0) ──────────────► x  (width)
    │        *  ← v[0] top
    │       / \
    │      /   \
    │     /     \
    ▼   v[1]───v[2]
   y
 (height)
```

### Drawing Modes

| Mode | Description |
|------|-------------|
| `DrawPoints` | One point per vertex |
| `DrawLines` | Pairs of vertices form line segments |
| `DrawLineStrip` | Connected line strip |
| `DrawTriangles` | Every 3 vertices = one triangle |
| `DrawTriangleStrip` | Shared-edge triangles |
| `DrawTriangleFan` | Fan from first vertex |

---

## QSGFlatColorMaterial

`QSGFlatColorMaterial` is the simplest material: it fills every pixel of the geometry with a single solid colour, ignoring lighting and textures.

```cpp
auto *material = new QSGFlatColorMaterial;
material->setColor(m_color);
```

### Material Hierarchy (for reference)

```
QSGMaterial  (abstract)
  ├── QSGFlatColorMaterial    ← solid color, no texture
  ├── QSGOpaqueTextureMaterial
  ├── QSGTextureMaterial      ← textured, with alpha
  ├── QSGVertexColorMaterial  ← per-vertex color
  └── QSGMaterial (custom)    ← your own GLSL/SPIR-V shader
```

For anything beyond flat color (gradients, textures, custom shaders) you would use or subclass a different material.

---

## The ItemHasContents Flag

```cpp
setFlag(ItemHasContents, true);
```

This single line tells the Qt Quick scene graph renderer that this item produces geometry. Without it:

- `updatePaintNode()` is **never called**, even if `update()` is invoked.
- The item exists in the item tree but is completely invisible.
- No warning or error is emitted — it silently does nothing.

Other relevant flags:

| Flag | Effect |
|------|--------|
| `ItemHasContents` | Enable `updatePaintNode()` |
| `ItemClipsChildrenToShape` | Clip child items to this item's bounding rect |
| `ItemAcceptsInputMethod` | Accept virtual keyboard input |
| `ItemIsFocusScope` | Act as a focus scope |

---

## Complete Working Example

### coloredtriangle.h

```cpp
#pragma once
#include <QQuickItem>
#include <QColor>

class ColoredTriangle : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QColor  color  READ color  WRITE setColor  NOTIFY colorChanged)
    Q_PROPERTY(qreal   border READ border WRITE setBorder NOTIFY borderChanged)
    QML_ELEMENT

public:
    explicit ColoredTriangle(QQuickItem *parent = nullptr);

    QColor color()  const { return m_color;  }
    qreal  border() const { return m_border; }

    void setColor (const QColor &c);
    void setBorder(qreal b);

signals:
    void colorChanged();
    void borderChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *oldNode,
                             UpdatePaintNodeData *) override;

private:
    QColor m_color  { Qt::steelblue };
    qreal  m_border { 0.0 };
};
```

### coloredtriangle.cpp

```cpp
#include "coloredtriangle.h"
#include <QSGGeometryNode>
#include <QSGFlatColorMaterial>

// ── Constructor ─────────────────────────────────────────────────────────────

ColoredTriangle::ColoredTriangle(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);

    // Re-render when bounding rectangle changes
    connect(this, &QQuickItem::widthChanged,  this, &QQuickItem::update);
    connect(this, &QQuickItem::heightChanged, this, &QQuickItem::update);
}

// ── Property setters ─────────────────────────────────────────────────────────

void ColoredTriangle::setColor(const QColor &c)
{
    if (m_color == c) return;
    m_color = c;
    emit colorChanged();
    update();
}

void ColoredTriangle::setBorder(qreal b)
{
    if (qFuzzyCompare(m_border, b)) return;
    m_border = b;
    emit borderChanged();
    update();
}

// ── Scene Graph ──────────────────────────────────────────────────────────────

QSGNode *ColoredTriangle::updatePaintNode(QSGNode *oldNode,
                                          UpdatePaintNodeData *)
{
    // ── 1. Reuse or create the geometry node ──────────────────────────────
    auto *node = static_cast<QSGGeometryNode *>(oldNode);

    if (!node) {
        node = new QSGGeometryNode;

        // Geometry: 3 vertices, Point2D (x,y)
        auto *geo = new QSGGeometry(
            QSGGeometry::defaultAttributes_Point2D(), 3);
        geo->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(geo);
        node->setFlag(QSGNode::OwnsGeometry);   // node deletes geo

        // Material: flat color
        auto *mat = new QSGFlatColorMaterial;
        node->setMaterial(mat);
        node->setFlag(QSGNode::OwnsMaterial);   // node deletes mat
    }

    // ── 2. Update geometry (vertices) ────────────────────────────────────
    const float b = static_cast<float>(m_border);
    const float w = static_cast<float>(width());
    const float h = static_cast<float>(height());

    QSGGeometry::Point2D *v =
        node->geometry()->vertexDataAsPoint2D();

    v[0].set(w / 2.0f,  b);      // top-center
    v[1].set(b,         h - b);  // bottom-left
    v[2].set(w - b,     h - b);  // bottom-right

    node->markDirty(QSGNode::DirtyGeometry);

    // ── 3. Update material (color) ────────────────────────────────────────
    auto *mat = static_cast<QSGFlatColorMaterial *>(node->material());
    mat->setColor(m_color);
    node->markDirty(QSGNode::DirtyMaterial);

    return node;
}
```

### CMakeLists.txt (Qt 6)

```cmake
cmake_minimum_required(VERSION 3.16)
project(CustomQQuickItem LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Quick)

qt_add_executable(app main.cpp)

qt_add_qml_module(app
    URI CustomShapes
    VERSION 1.0
    QML_FILES main.qml
    SOURCES coloredtriangle.h coloredtriangle.cpp
)

target_link_libraries(app PRIVATE Qt6::Quick)
```

### main.cpp

```cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    engine.loadFromModule("CustomShapes", "Main");
    return app.exec();
}
```

### main.qml

```qml
import QtQuick
import CustomShapes

Window {
    width: 400; height: 400
    visible: true
    title: "Custom QQuickItem"

    ColoredTriangle {
        anchors.centerIn: parent
        width: 200; height: 200
        color: "steelblue"
        border: 8

        // Animate the color to demonstrate live scene graph updates
        ColorAnimation on color {
            from: "steelblue"; to: "tomato"
            duration: 2000
            loops: Animation.Infinite
        }
    }
}
```

### Visual Result (ASCII)

```
   ┌────────────────────────────┐
   │                            │
   │           *                │  ← v[0] top-center
   │          / \               │
   │         /   \              │
   │        /     \             │
   │       /       \            │
   │      /         \           │
   │     *───────────*          │  ← v[1] bottom-left, v[2] bottom-right
   │                            │
   └────────────────────────────┘
   (color animates blue → red → blue)
```

---

## Exposing to QML

### Qt 6: QML_ELEMENT (Recommended)

```cpp
// In your class definition:
#include <QtQml/qqmlregistration.h>

class ColoredTriangle : public QQuickItem {
    Q_OBJECT
    QML_ELEMENT
    // ...
};
```

Then in CMakeLists.txt the `SOURCES` entry under `qt_add_qml_module` is sufficient — no `qmlRegisterType()` call needed.

### Qt 5 / Manual Registration

```cpp
// main.cpp
#include <QQmlEngine>
// ...
qmlRegisterType<ColoredTriangle>("CustomShapes", 1, 0, "ColoredTriangle");
```

### QML Usage

```qml
import CustomShapes 1.0   // Qt 5 style

ColoredTriangle {
    width: 200
    height: 150
    color: "#e74c3c"
}
```

---

## Advanced Techniques

### 1. Per-Vertex Color with QSGVertexColorMaterial

When you need each vertex to carry its own color (useful for gradients):

```cpp
#include <QSGVertexColorMaterial>

// Attribute set includes x, y, r, g, b, a
auto *geo = new QSGGeometry(
    QSGGeometry::defaultAttributes_ColoredPoint2D(), 3);

QSGGeometry::ColoredPoint2D *v =
    geo->vertexDataAsColoredPoint2D();

v[0].set(w/2, 0,   255,   0,   0, 255);  // red top
v[1].set(0,   h,     0, 255,   0, 255);  // green bottom-left
v[2].set(w,   h,     0,   0, 255, 255);  // blue bottom-right

auto *mat = new QSGVertexColorMaterial;
node->setMaterial(mat);
```

### 2. Indexed Geometry (Quad / Rectangle)

Drawing a rectangle as two triangles sharing vertices:

```cpp
// 4 unique vertices, 6 indices (2 triangles)
auto *geo = new QSGGeometry(
    QSGGeometry::defaultAttributes_Point2D(),
    4,    // vertex count
    6,    // index count
    QSGGeometry::UnsignedShortType);

geo->setDrawingMode(QSGGeometry::DrawTriangles);

// Vertices
auto *v = geo->vertexDataAsPoint2D();
v[0].set(0, 0);        // top-left
v[1].set(w, 0);        // top-right
v[2].set(0, h);        // bottom-left
v[3].set(w, h);        // bottom-right

// Indices: two triangles
//   TL─TR        TL
//   │ / │  →   /│
//   BL─BR    BL─BR
auto *idx = geo->indexDataAsUShort();
idx[0] = 0; idx[1] = 2; idx[2] = 1;  // triangle 1
idx[3] = 1; idx[4] = 2; idx[5] = 3;  // triangle 2
```

### 3. Multiple Geometry Nodes (Node Hierarchy)

```cpp
QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) override
{
    QSGNode *root = oldNode ? oldNode : new QSGNode;

    // First child: filled triangle
    QSGGeometryNode *fill = ...;

    // Second child: outline (line strip)
    QSGGeometryNode *outline = ...;

    if (!oldNode) {
        root->appendChildNode(fill);
        root->appendChildNode(outline);
    }

    return root;
}
```

Node tree:

```
QSGNode (root, returned by updatePaintNode)
  ├── QSGGeometryNode  (filled triangle)
  └── QSGGeometryNode  (outline)
```

### 4. Clipping

```cpp
// In constructor or property setter:
setClip(true);   // clips rendering to boundingRect()
```

Or add a `QSGClipNode` to the node tree for custom clip shapes.

---

## Common Pitfalls

### Forgetting `setFlag(ItemHasContents)`

```
Symptom : Item renders nothing, no error.
Fix     : setFlag(ItemHasContents, true) in the constructor.
```

### Accessing QQuickItem Members on the Render Thread

```cpp
// ❌ WRONG — width() is a GUI-thread property
QSGNode *updatePaintNode(...) {
    float w = width();  // data race if GUI thread also reads/writes it
}

// ✅ CORRECT — copy values in a GUI-thread override and use locally
// Qt guarantees the GUI thread is blocked during updatePaintNode,
// so reading item geometry here is actually safe in practice,
// but do NOT call slots, emit signals, or touch non-trivial state.
```

### Not Calling `markDirty()`

```cpp
// ❌ WRONG — geometry changed but renderer doesn't know
v[0].set(newX, newY);

// ✅ CORRECT
v[0].set(newX, newY);
node->markDirty(QSGNode::DirtyGeometry);
```

| Dirty flag | When to use |
|------------|-------------|
| `DirtyGeometry` | Vertex positions or count changed |
| `DirtyMaterial` | Material color, texture, or shader changed |
| `DirtyMatrix` | Node's transform changed |
| `DirtyOpacity` | Node's opacity changed |

### Returning `nullptr` Accidentally

```cpp
// If oldNode is non-null and you need to remove the item:
if (shouldBeInvisible) {
    delete oldNode;       // must delete manually when returning nullptr
    return nullptr;
}
```

### Not Connecting Width/Height Changes

```cpp
// Without these, resizing the window won't update the shape:
connect(this, &QQuickItem::widthChanged,  this, [this]{ update(); });
connect(this, &QQuickItem::heightChanged, this, [this]{ update(); });
```

---

## Summary

Creating a custom `QQuickItem` in C++ involves four coordinated steps:

```
Step 1 — Declare the class
  └── Subclass QQuickItem
  └── Declare Q_PROPERTY for bindable state
  └── Declare QML_ELEMENT (Qt 6) or call qmlRegisterType (Qt 5)

Step 2 — Enable rendering
  └── setFlag(ItemHasContents, true)   ← in constructor, non-negotiable
  └── call update() whenever visual state changes

Step 3 — Override updatePaintNode()
  └── Reuse oldNode if non-null (avoids GPU allocation every frame)
  └── Build / update QSGGeometryNode
        ├── QSGGeometry      — vertex positions / indices
        └── QSGFlatColorMaterial (or other) — shading
  └── markDirty() for every changed aspect
  └── Return the node

Step 4 — Register and use in QML
  └── import the module URI
  └── Use like any built-in item; bind properties with animations, etc.
```

### Quick Reference Card

```
┌─────────────────────────────────────────────────────────────┐
│  Class        │  Role                                       │
├───────────────┼─────────────────────────────────────────────┤
│ QQuickItem    │ GUI-thread item: properties, input, layout  │
│ QSGNode       │ Render-thread base node (scene graph tree)  │
│ QSGGeometryNode│ Node that holds geometry + material        │
│ QSGGeometry   │ Vertex/index buffer + drawing mode          │
│ QSGFlatColorMaterial│ Solid-color material (simplest)       │
│ QSGVertexColorMaterial│ Per-vertex color material           │
│ QSGTextureMaterial│ Textured material                       │
├───────────────┼─────────────────────────────────────────────┤
│  Flag                   │  Effect                           │
├─────────────────────────┼───────────────────────────────────┤
│ ItemHasContents         │ Enable updatePaintNode()          │
│ OwnsGeometry            │ Node auto-deletes QSGGeometry     │
│ OwnsMaterial            │ Node auto-deletes QSGMaterial     │
├─────────────────────────┼───────────────────────────────────┤
│  Method       │  When to call                               │
├───────────────┼─────────────────────────────────────────────┤
│ update()      │ GUI thread: request next-frame repaint      │
│ markDirty(f)  │ Render thread: tell renderer what changed   │
└─────────────────────────────────────────────────────────────┘
```

The pattern scales from a single colored triangle all the way to complex, shader-driven visualisations: the architecture stays the same — only the geometry, material, and number of nodes grow.