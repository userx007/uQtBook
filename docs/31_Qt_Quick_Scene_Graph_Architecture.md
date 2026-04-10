Now I'll create the detailed markdown document on Qt Quick Scene Graph Architecture.The document covers the full topic across 10 sections with ASCII diagrams and working C++ code throughout:

**Structure of the document:**

- **Two-Thread Model** — ASCII diagram showing GUI thread vs. render thread with the sync point between them
- **Two Separate Trees** — side-by-side ASCII map of the QML object tree and the SG node tree, showing how they mirror each other
- **Node Type Hierarchy** — ASCII tree of all `QSGNode` subclasses and what they own
- **Sync Phase Timeline** — ASCII timing diagram of how the frame pipeline interleaves both threads
- **Thread Safety Rules** — a race condition diagram and a clear table of what is allowed where and when
- **Custom Item in C++** — complete `ColorItem` example: header, implementation, and QML usage, demonstrating the full `updatePaintNode()` lifecycle
- **Geometry & Material Nodes** — per-vertex colour triangle and a texture material example
- **updatePaintNode() Contract** — box diagram summarising what the function must and must not do
- **Render Loop Variants** — table comparing `threaded`, `basic`, and `windows` loops, with env-var overrides
- **Practical Patterns & Pitfalls** — six annotated code snippets covering the most common mistakes (forgetting `ItemHasContents`, leaking nodes, touching nodes from timers/signals, emitting signals from the render thread)
- **Summary** — a final ASCII box with all key rules and a custom-item checklist

# 31. Qt Quick Scene Graph Architecture

> **Topics covered:** The render thread, scene graph node tree vs. QML object tree,
> synchronisation phase, and why you must never touch scene graph nodes on the GUI thread.

---

## Table of Contents

1. [Overview](#overview)
2. [The Two-Thread Model](#the-two-thread-model)
3. [The QML Object Tree vs. the Scene Graph Node Tree](#the-qml-object-tree-vs-the-scene-graph-node-tree)
4. [The Scene Graph Node Types](#the-scene-graph-node-types)
5. [The Synchronisation Phase](#the-synchronisation-phase)
6. [Thread Safety Rules — Why You Must Never Touch SG Nodes on the GUI Thread](#thread-safety-rules)
7. [Custom Scene Graph Nodes in C++](#custom-scene-graph-nodes-in-c)
8. [Geometry and Material Nodes](#geometry-and-material-nodes)
9. [The updatePaintNode() Contract](#the-updatepaintnode-contract)
10. [Render Loop Variants](#render-loop-variants)
11. [Practical Patterns and Pitfalls](#practical-patterns-and-pitfalls)
12. [Summary](#summary)

---

## Overview

Qt Quick's rendering engine is built on a **retained-mode scene graph** rather than
an immediate-mode painting API. Every visible QML item contributes one or more
*scene graph nodes* to a tree that is traversed and rendered — typically on a
dedicated **render thread** — using OpenGL, Vulkan, Metal, or Direct3D depending
on the platform backend.

Understanding the architecture is essential whenever you:

- Write a custom `QQuickItem` subclass that draws its own content.
- Animate properties at full frame rate without stalling the UI.
- Integrate native graphics resources (textures, framebuffer objects) into a QML scene.
- Debug rendering artefacts or frame-drop problems.

---

## The Two-Thread Model

Qt Quick uses (by default) a **threaded render loop** where:

- The **GUI thread** runs QML/JavaScript, handles input events, and drives animations.
- The **render thread** owns and traverses the scene graph, issues draw calls, and
  calls `QOpenGLContext::swapBuffers()` (or equivalent).

```
 ┌─────────────────────────────────────────────────────────────────┐
 │                        APPLICATION PROCESS                      │
 │                                                                 │
 │   ┌──────────────────────────┐   ┌──────────────────────────┐   │
 │   │       GUI THREAD         │   │      RENDER THREAD       │   │
 │   │                          │   │                          │   │
 │   │  QML Engine              │   │  Scene Graph Renderer    │   │
 │   │  QML Object Tree         │   │  Node Tree Traversal     │   │
 │   │  JavaScript / Bindings   │   │  OpenGL / Vulkan calls   │   │
 │   │  Input Handling          │   │  Buffer swap             │   │
 │   │  Animation System        │   │                          │   │
 │   │                          │   │                          │   │
 │   │       ▼                  │   │       ▲                  │   │
 │   │  [SYNC POINT] ◄──────────┼───┼──────►[SYNC POINT]       │   │
 │   │   updatePaintNode()      │   │   (GUI thread blocked)   │   │
 │   └──────────────────────────┘   └──────────────────────────┘   │
 │                                                                 │
 └─────────────────────────────────────────────────────────────────┘
```

The two threads **never run simultaneously during the sync phase**. Outside of that
brief window they run fully in parallel, which is why frame rendering can overlap
with the next frame's QML evaluation.

---

## The QML Object Tree vs. the Scene Graph Node Tree

These are **two completely separate trees** that live in separate memory and on
separate threads.

```
  QML OBJECT TREE (GUI thread)          SCENE GRAPH NODE TREE (render thread)
  ─────────────────────────────         ──────────────────────────────────────

  Window                                RootNode
  └── Rectangle  (id: root)             └── TransformNode       ← Rectangle
        ├── color: "steelblue"                ├── RectangleNode  ← Rectangle fill
        └── Image  (id: img)                  └── TransformNode  ← Image
              source: "logo.png"                    └── ImageNode

  • Lives in QQmlEngine                 • Lives in QSGRenderContext
  • Driven by JS / bindings             • Driven by the renderer
  • Properties → change notifications  • Geometry + materials only
  • Can be read/written from GUI thread • Must only be touched on render thread
    at any time                           (or during sync)
```

Key points:

- A `QQuickItem` (the C++ backing of a QML item) lives on the **GUI thread** and
  has properties like `x`, `y`, `width`, `opacity`, etc.
- `QSGNode` and its subclasses form the scene graph tree on the **render thread**.
- Each `QQuickItem` that renders something overrides `updatePaintNode()` to
  create or update its subtree of `QSGNode` objects during the sync phase.
- Deleting a `QQuickItem` does **not** immediately delete its nodes; deletion is
  scheduled through the render thread.

---

## The Scene Graph Node Types

```
 QSGNode  (base)
 ├── QSGTransformNode     — Applies a 4×4 matrix to its subtree
 ├── QSGClipNode          — Clips its subtree to a geometry region
 ├── QSGOpacityNode       — Multiplies opacity across its subtree
 ├── QSGGeometryNode      — Leaf node: holds geometry + material → draw call
 │     owns ──► QSGGeometry      (vertex buffer, index buffer, primitive type)
 │     owns ──► QSGMaterial      (shader + uniforms)
 │              ├── QSGFlatColorMaterial
 │              ├── QSGVertexColorMaterial
 │              ├── QSGTextureMaterial
 │              └── QSGOpaqueTextureMaterial
 └── QSGRenderNode        — Raw render-thread callback (escape hatch)
```

The renderer batches `QSGGeometryNode` objects that share the same material into
a single draw call — this is the main performance benefit of the scene graph over
immediate-mode painting.

---

## The Synchronisation Phase

The sync phase is the **only safe window** for transferring state between the QML
object tree and the scene graph node tree.

```
  Frame N timeline
  ─────────────────────────────────────────────────────────────────────►

  GUI thread:
  ┌───────────────────────┐         ┌──────────┐
  │  Process events,      │ BLOCK   │  SYNC    │  (free to run next frame logic)
  │  evaluate bindings,   │◄───────►│  updatePaintNode() called here
  │  run animations       │         └──────────┘
  └───────────────────────┘              │
                                         │ nodes transferred / updated
  Render thread:                         ▼
  ──────────────────────────────────────┌──────┐─────────────────────────
  (rendering frame N-1)                 │ SYNC │  render frame N
  ──────────────────────────────────────└──────┘─────────────────────────
```

During the sync:

1. Qt calls `QQuickItem::updatePaintNode(oldNode, updateData)` on every item
   whose geometry is dirty.
2. The GUI thread is **blocked** (mutex held by render thread).
3. The render thread does **not** traverse the tree during this window.
4. After sync, both threads run in parallel again.

---

## Thread Safety Rules

### Why You Must Never Touch Scene Graph Nodes on the GUI Thread

```
 ┌──────────────────────────────────────────────────────────────────┐
 │  RULE: QSGNode objects are OWNED by the render thread.           │
 │        Touching them outside updatePaintNode() is a DATA RACE.  │
 └──────────────────────────────────────────────────────────────────┘

  Timeline showing the race condition:

  GUI thread   ──────── writes node->setColor() ─────────────────────►
                                  │
                             DATA RACE! ✗
                                  │
  Render thread ──────────────────┼──── reads node->color() ─────────►
                              (renderer traversing the tree)
```

**Rules to live by:**

| Where | Allowed |
|---|---|
| GUI thread, any time | Read/write `QQuickItem` properties |
| Inside `updatePaintNode()` | Read/write `QSGNode` objects freely |
| Render thread callback (`QSGRenderNode::render()`) | Read/write `QSGNode` objects |
| GUI thread, outside sync | **NEVER** touch `QSGNode` objects |
| `QQuickItem::itemChange()` | Only touch `QQuickItem` properties, not nodes |

---

## Custom Scene Graph Nodes in C++

### Minimal Custom Item Example

```cpp
// coloritem.h
#pragma once
#include <QQuickItem>
#include <QColor>

class ColorItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    QML_ELEMENT

public:
    explicit ColorItem(QQuickItem *parent = nullptr);

    QColor color() const { return m_color; }
    void   setColor(const QColor &c);

signals:
    void colorChanged();

protected:
    // Called on render thread during sync phase
    QSGNode *updatePaintNode(QSGNode *oldNode,
                             UpdatePaintNodeData *data) override;

private:
    QColor m_color{Qt::red};
};
```

```cpp
// coloritem.cpp
#include "coloritem.h"
#include <QSGGeometryNode>
#include <QSGFlatColorMaterial>

ColorItem::ColorItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    // Without this flag the item is invisible (optimisation: skip items
    // that do not contribute to the scene graph)
    setFlag(ItemHasContents, true);
}

void ColorItem::setColor(const QColor &c)
{
    if (m_color == c) return;
    m_color = c;
    emit colorChanged();
    update();   // schedules updatePaintNode() for next frame sync
}

QSGNode *ColorItem::updatePaintNode(QSGNode *oldNode,
                                    UpdatePaintNodeData * /*data*/)
{
    // Re-use existing node if possible (avoid heap allocation every frame)
    auto *node = static_cast<QSGGeometryNode *>(oldNode);

    if (!node) {
        node = new QSGGeometryNode;

        // Geometry: a simple quad (2 triangles = 4 vertices, QSGGeometry::DrawTriangleStrip)
        auto *geometry = new QSGGeometry(
            QSGGeometry::defaultAttributes_Point2D(), 4);
        geometry->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        node->setGeometry(geometry);
        node->setFlag(QSGNode::OwnsGeometry);   // node will delete geometry

        auto *material = new QSGFlatColorMaterial;
        node->setMaterial(material);
        node->setFlag(QSGNode::OwnsMaterial);   // node will delete material
    }

    // Update geometry to current item size
    QSGGeometry::Point2D *v =
        node->geometry()->vertexDataAsPoint2D();
    v[0].set(0,         0);
    v[1].set(width(),   0);
    v[2].set(0,         height());
    v[3].set(width(),   height());
    node->markDirty(QSGNode::DirtyGeometry);

    // Update material colour
    auto *mat = static_cast<QSGFlatColorMaterial *>(node->material());
    mat->setColor(m_color);
    node->markDirty(QSGNode::DirtyMaterial);

    return node;   // MUST return the node (may be same as oldNode)
}
```

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Window 2.15
import com.example 1.0   // registers ColorItem via QML_ELEMENT

Window {
    visible: true; width: 400; height: 300

    ColorItem {
        anchors.fill: parent
        color: "steelblue"

        // Animating a QQuickItem property is always safe on GUI thread
        ColorAnimation on color {
            from: "steelblue"; to: "darkorange"
            duration: 2000; loops: Animation.Infinite
        }
    }
}
```

---

## Geometry and Material Nodes

### Using QSGGeometry Directly

```cpp
// Draw a triangle with per-vertex colours
QSGNode *TriangleItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGGeometryNode *>(old);

    if (!node) {
        node = new QSGGeometryNode;

        // Attribute set: position (2 floats) + colour (4 bytes)
        auto *geo = new QSGGeometry(
            QSGGeometry::defaultAttributes_ColoredPoint2D(), 3);
        geo->setDrawingMode(QSGGeometry::DrawTriangles);
        node->setGeometry(geo);
        node->setFlag(QSGNode::OwnsGeometry);

        auto *mat = new QSGVertexColorMaterial;
        node->setMaterial(mat);
        node->setFlag(QSGNode::OwnsMaterial);
    }

    float cx = width()  / 2.f;
    float cy = height() / 2.f;
    float r  = std::min(cx, cy) * 0.9f;

    QSGGeometry::ColoredPoint2D *v =
        node->geometry()->vertexDataAsColoredPoint2D();

    // Top vertex — red
    v[0].set(cx,           cy - r,   255, 0,   0,   255);
    // Bottom-left — green
    v[1].set(cx - r*0.87f, cy + r*0.5f, 0, 200, 0, 255);
    // Bottom-right — blue
    v[2].set(cx + r*0.87f, cy + r*0.5f, 0, 0,   255, 255);

    node->markDirty(QSGNode::DirtyGeometry);
    return node;
}
```

### Texture Material (for image content)

```cpp
QSGNode *TexturedItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(old);
    if (!node)
        node = new QSGSimpleTextureNode;

    // window()->createTextureFromImage() is safe here (inside sync)
    if (m_imageDirty) {
        delete node->texture();
        QSGTexture *tex = window()->createTextureFromImage(m_image);
        node->setTexture(tex);
        m_imageDirty = false;
    }

    node->setRect(boundingRect());
    return node;
}
```

---

## The updatePaintNode() Contract

```
 Called from:       Render thread, during the sync phase
 GUI thread state:  Blocked (safe to read QQuickItem members)
 Must return:       A valid QSGNode* (may recycle oldNode)
 Must NOT:          Emit signals, call QMetaObject::invokeMethod,
                    allocate GUI-thread objects, touch other QQuickItems

 ┌─────────────────────────────────────────────────────────────────┐
 │  updatePaintNode(oldNode, data)                                 │
 │                                                                 │
 │   if (!oldNode) ──► allocate new QSGGeometryNode subtree        │
 │   else          ──► update existing node in-place               │
 │                                                                 │
 │   always        ──► markDirty(DirtyGeometry | DirtyMaterial)    │
 │                     for changed parts                           │
 │   always        ──► return the (possibly new) root node         │
 └─────────────────────────────────────────────────────────────────┘
```

If you return `nullptr` from `updatePaintNode()`, Qt destroys the old subtree —
use this to make the item invisible without removing it from the QML tree.

To transfer state safely from the GUI thread into `updatePaintNode()`:

```cpp
// ── GUI thread ──────────────────────────────────────────────────
void MyItem::setRadius(qreal r)
{
    m_radius = r;           // write member variable on GUI thread
    update();               // schedule sync — safe
}

// ── Render thread (sync phase) ──────────────────────────────────
QSGNode *MyItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    // Reading m_radius here is safe because GUI thread is blocked
    qreal r = m_radius;
    // ... use r to build geometry ...
}
```

---

## Render Loop Variants

Qt Quick ships three render loop implementations, selected automatically:

```
  ┌────────────────┬──────────────────────────────────────────────────┐
  │ Loop           │ Description                                      │
  ├────────────────┼──────────────────────────────────────────────────┤
  │ threaded       │ Default on most platforms. Separate render       │
  │                │ thread. Full parallelism. Described above.       │
  ├────────────────┼──────────────────────────────────────────────────┤
  │ basic          │ Single-threaded. GUI and render run on the same  │
  │                │ thread. No sync phase needed. Simpler but no     │
  │                │ parallelism. Used when threading is unsupported. │
  ├────────────────┼──────────────────────────────────────────────────┤
  │ windows        │ Windows-specific. Uses a timer to drive the      │
  │                │ render loop rather than vsync blocking. Avoids   │
  │                │ driver issues on some GPU/driver combos.         │
  └────────────────┴──────────────────────────────────────────────────┘
```

Force a specific loop for debugging:

```cpp
// In main.cpp, before QGuiApplication construction
qputenv("QSG_RENDER_LOOP", "basic");   // or "threaded" / "windows"
```

Or check at runtime:

```cpp
#include <private/qsgcontext_p.h>
qDebug() << QSGContext::backend();
```

Enable verbose scene graph logging:

```
QSG_RENDER_TIMING=1          // per-frame timing breakdown
QML_IMPORT_TRACE=1           // import resolution
QT_LOGGING_RULES="qt.scenegraph.*=true"
```

---

## Practical Patterns and Pitfalls

### Pattern 1 — Dirtying State Correctly

```cpp
// ✓ CORRECT — dirty flag pattern
class GradientItem : public QQuickItem
{
    Q_OBJECT
public:
    void setStartColor(QColor c) {
        if (m_start == c) return;
        m_start = c;
        m_colorsDirty = true;   // flag for updatePaintNode
        update();
    }

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override {
        auto *node = /* ... create or recycle ... */;
        if (m_colorsDirty) {
            /* update material */
            m_colorsDirty = false;
        }
        return node;
    }

private:
    QColor m_start, m_end;
    bool   m_colorsDirty = false;
};
```

### Pattern 2 — Posting Work to the GUI Thread from Render Thread

```cpp
// Inside QSGRenderNode::render() — on render thread:
// WRONG: directly calling a slot
//   item->someSlot();       ← DATA RACE

// CORRECT: use Qt::QueuedConnection or invokeMethod
QMetaObject::invokeMethod(m_item, "onRenderComplete",
                          Qt::QueuedConnection);
```

### Pattern 3 — Reading Window Size Safely

```cpp
QSGNode *MyItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    // width() and height() are QQuickItem members on GUI thread —
    // safe to read here because GUI thread is blocked during sync.
    QRectF bounds(0, 0, width(), height());
    // ...
}
```

### Pitfall 1 — Forgetting setFlag(ItemHasContents)

```cpp
// Without this, updatePaintNode() is NEVER called
MyItem::MyItem(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);   // ← mandatory
}
```

### Pitfall 2 — Leaking Nodes

```cpp
// WRONG — creates new node every frame, leaks old ones
QSGNode *MyItem::updatePaintNode(QSGNode * /*old*/, UpdatePaintNodeData *)
{
    auto *node = new QSGGeometryNode;   // ← leak!
    // ...
    return node;
}

// CORRECT — recycle oldNode
QSGNode *MyItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGGeometryNode *>(old);
    if (!node) node = new QSGGeometryNode;
    // update node in-place
    return node;
}
```

### Pitfall 3 — Touching Nodes from a Timer or Signal

```cpp
// WRONG — Timer fires on GUI thread, accesses render-thread node
connect(&m_timer, &QTimer::timeout, this, [this]() {
    m_sgNode->setFlag(QSGNode::DirtyGeometry);  // ← data race!
});

// CORRECT — update item state, let Qt handle the sync
connect(&m_timer, &QTimer::timeout, this, [this]() {
    m_value += 0.01;   // update item member (GUI thread)
    update();          // request sync → updatePaintNode() called next frame
});
```

### Pitfall 4 — Emitting Signals from updatePaintNode()

```cpp
// WRONG — render thread emitting a signal connected to a GUI-thread slot
QSGNode *MyItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    emit frameRendered();   // ← undefined behaviour: GUI thread may be running
    // ...
}

// CORRECT — use Qt::QueuedConnection via invokeMethod (see Pattern 2)
```

---

## Summary

```
 ╔══════════════════════════════════════════════════════════════════╗
 ║           Qt Quick Scene Graph — Key Takeaways                   ║
 ╠══════════════════════════════════════════════════════════════════╣
 ║                                                                  ║
 ║  1. TWO SEPARATE TREES                                           ║
 ║     • QML Object Tree  → GUI thread → QQuickItem hierarchy       ║
 ║     • SG Node Tree     → render thread → QSGNode hierarchy       ║
 ║                                                                  ║
 ║  2. BRIDGE = updatePaintNode()                                   ║
 ║     • Called during sync phase (GUI thread blocked)              ║
 ║     • Only safe place to create/modify QSGNode objects           ║
 ║     • Transfer state via member variables + dirty flags          ║
 ║                                                                  ║
 ║  3. THREAD OWNERSHIP                                             ║
 ║     • QQuickItem members → GUI thread, any time                  ║
 ║     • QSGNode objects   → render thread only                     ║
 ║     • Cross-thread comms → Qt::QueuedConnection                  ║
 ║                                                                  ║
 ║  4. BATCHING & PERFORMANCE                                       ║
 ║     • Renderer batches same-material nodes → fewer draw calls    ║
 ║     • Recycle nodes (avoid alloc/free per frame)                 ║
 ║     • Use markDirty() only for changed subsets                   ║
 ║                                                                  ║
 ║  5. RENDER LOOP                                                  ║
 ║     • "threaded" (default) — max parallelism                     ║
 ║     • "basic" — single-threaded, simpler, for debugging          ║
 ║     • Override with QSG_RENDER_LOOP env var                      ║
 ║                                                                  ║
 ║  6. CHECKLIST FOR CUSTOM ITEMS                                   ║
 ║     ☑ setFlag(ItemHasContents, true)  in constructor             ║
 ║     ☑ call update() when state changes on GUI thread             ║
 ║     ☑ recycle oldNode in updatePaintNode()                       ║
 ║     ☑ set OwnsGeometry / OwnsMaterial flags                      ║
 ║     ☑ return valid node (or nullptr to hide)                     ║
 ║     ☑ NEVER touch QSGNode outside updatePaintNode()              ║
 ╚══════════════════════════════════════════════════════════════════╝
```

### Further Reading

- [Qt Quick Scene Graph](https://doc.qt.io/qt-6/qtquick-visualcanvas-scenegraph.html) — official Qt documentation
- [Scene Graph and Rendering](https://doc.qt.io/qt-6/qtquick-visualcanvas-scenegraph-renderer.html) — renderer internals
- `QQuickItem::updatePaintNode()` API reference
- `QSGGeometryNode`, `QSGMaterial`, `QSGRenderNode` API references
- Qt example: `examples/quick/scenegraph/customgeometry`