# 33. QSGNode Hierarchy & Materials

**Node Types** — `QSGGeometryNode`, `QSGTransformNode`, `QSGClipNode`, and `QSGOpacityNode` are each explained with an ASCII diagram showing their internal structure or how they interact in the tree, plus working C++ code examples.

**Materials** — Built-in materials (`QSGFlatColorMaterial`, `QSGTextureMaterial`, etc.) are tabulated and demonstrated with a textured quad example. The custom material section walks through both `QSGMaterial` and `QSGMaterialShader` subclasses, including the exact UBO struct that must mirror the GLSL `std140` uniform block.

**Qt RHI / SPIR-V pipeline** — The GLSL → `qsb` → `.qsb bundle` → GPU flow is shown as an ASCII diagram, with the `qsb` command line, CMake `qt_add_shaders()` integration, and runtime backend selection.

**Complete example** — A `QQuickItem` named `CheckerItem` chains all four node types into a single `updatePaintNode()` implementation, driven from QML with a rotating, fading checkerboard pattern.


## Table of Contents

1. [Introduction](#introduction)
2. [The Scene Graph Node Hierarchy](#the-scene-graph-node-hierarchy)
3. [QSGGeometryNode](#qsggeometrynode)
4. [QSGTransformNode](#qsgtransformnode)
5. [QSGClipNode](#qsgclipnode)
6. [QSGOpacityNode](#qsgopacitynode)
7. [Built-in QSGMaterial Types](#built-in-qsgmaterial-types)
8. [Custom QSGMaterial and QSGMaterialShader](#custom-qsgmaterial-and-qsgmaterialshader)
9. [GLSL Shaders via Qt RHI and SPIR-V](#glsl-shaders-via-qt-rhi-and-spir-v)
10. [Putting It All Together: A Custom Item](#putting-it-all-together-a-custom-item)
11. [Summary](#summary)

---

## Introduction

Qt's **Scene Graph** (QSG) is the rendering backbone for Qt Quick. Every `QQuickItem` that
draws something contributes one or more `QSGNode` objects to an internal tree that the
render thread traverses each frame. Understanding the node hierarchy and the material
system is essential when you need to write high-performance custom visuals that go beyond
what the built-in Qt Quick elements provide.

The rendering pipeline looks like this at a high level:

```
  QQuickWindow
       |
       v
  QSGRootNode
  /    |     \
 ...  ...    QSGTransformNode
               |
          QSGGeometryNode  <-- holds geometry + material
               |
          QSGClipNode
               |
          QSGGeometryNode  <-- another drawable
```

Qt uses the **Qt Rendering Hardware Interface (RHI)** as an abstraction over OpenGL,
Vulkan, Metal, and Direct3D. Shaders are authored as GLSL and compiled to SPIR-V offline
with the `qsb` tool, making them portable across all backends.

---

## The Scene Graph Node Hierarchy

All node types inherit from `QSGNode`. The class hierarchy is:

```
QSGNode
 ├── QSGBasicGeometryNode
 │    ├── QSGGeometryNode        <- visible geometry
 │    └── QSGClipNode            <- stencil / scissor clip region
 ├── QSGTransformNode            <- 4x4 matrix transform
 ├── QSGOpacityNode              <- multiplicative opacity
 ├── QSGRootNode                 <- implicit root of every window
 └── QSGRenderNode               <- direct render calls (advanced)
```

**Ownership and lifecycle rules:**

- Parent nodes *own* their children by default — deleting a parent deletes its subtree.
- You must only create / delete scene-graph nodes on the **render thread** (inside
  `QQuickItem::updatePaintNode()`).
- Mark nodes dirty with `QSGNode::markDirty()` flags so the renderer knows what changed.

---

## QSGGeometryNode

`QSGGeometryNode` is the fundamental drawable unit. It pairs a `QSGGeometry` (vertex
buffer description and data) with a `QSGMaterial` (shader + uniform state).

### ASCII Diagram — GeometryNode Internals

```
  ┌──────────────────────────────────────────────────────┐
  │                  QSGGeometryNode                     │
  │                                                      │
  │  ┌───────────────────────┐  ┌─────────────────────┐  │
  │  │     QSGGeometry       │  │    QSGMaterial      │  │
  │  │  ┌─────────────────┐  │  │  (opaque pass)      │  │
  │  │  │ AttributeSet    │  │  ├─────────────────────┤  │
  │  │  │  pos  : vec2    │  │  │  QSGMaterial        │  │
  │  │  │  uv   : vec2    │  │  │  (alpha pass)       │  │
  │  │  │  color: vec4    │  │  └─────────────────────┘  │
  │  │  └─────────────────┘  │                           │
  │  │  vertex count: N      │                           │
  │  │  draw mode: Triangles │                           │
  │  └───────────────────────┘                           │
  └──────────────────────────────────────────────────────┘
```

### Code Example — Creating a Colored Triangle

```cpp
// colortrianglenode.h
#pragma once
#include <QSGGeometryNode>
#include <QSGFlatColorMaterial>

class ColorTriangleNode : public QSGGeometryNode
{
public:
    ColorTriangleNode();
    void setColor(const QColor &color);
    void setRect(const QRectF &rect);

private:
    QSGGeometry         m_geometry;
    QSGFlatColorMaterial m_material;
};
```

```cpp
// colortrianglenode.cpp
#include "colortrianglenode.h"

ColorTriangleNode::ColorTriangleNode()
    : m_geometry(QSGGeometry::defaultAttributes_Point2D(), 3)
{
    // The geometry owns its vertex buffer
    m_geometry.setDrawingMode(QSGGeometry::DrawTriangles);

    setGeometry(&m_geometry);          // attach geometry
    setMaterial(&m_material);          // attach material (opaque)
    setFlag(OwnsGeometry, false);      // we manage lifetime ourselves
    setFlag(OwnsMaterial, false);
}

void ColorTriangleNode::setColor(const QColor &color)
{
    m_material.setColor(color);
    markDirty(QSGNode::DirtyMaterial);
}

void ColorTriangleNode::setRect(const QRectF &r)
{
    // Three vertices: bottom-left, bottom-right, top-center
    QSGGeometry::Point2D *v = m_geometry.vertexDataAsPoint2D();
    v[0].set(r.left(),          r.bottom());
    v[1].set(r.right(),         r.bottom());
    v[2].set(r.center().x(),    r.top());
    markDirty(QSGNode::DirtyGeometry);
}
```

---

## QSGTransformNode

`QSGTransformNode` applies a `QMatrix4x4` to all nodes in its subtree. Multiple transform
nodes can be nested to compose translations, rotations, and scales without copying
geometry.

### ASCII Diagram — Transform Hierarchy

```
  QSGTransformNode  (translate to item origin)
         |
  QSGTransformNode  (rotate 45 deg around center)
         |
    ┌────┴────┐
    │         │
  Geom A    Geom B       <- both receive the combined transform
```

### Code Example — Rotating a Node Subtree

```cpp
#include <QSGTransformNode>
#include <QMatrix4x4>

// Called from QQuickItem::updatePaintNode()
QSGNode *MyItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    // --- Root transform node (reused across frames) ---
    QSGTransformNode *root = static_cast<QSGTransformNode *>(oldNode);
    if (!root) {
        root = new QSGTransformNode;

        // Child: geometry node
        auto *geo = new ColorTriangleNode;
        geo->setRect(boundingRect());
        geo->setColor(Qt::steelblue);
        root->appendChildNode(geo);
    }

    // Update rotation each frame (m_angle incremented elsewhere)
    QMatrix4x4 mat;
    mat.translate(width() / 2.0f, height() / 2.0f);   // pivot to center
    mat.rotate(m_angle, 0, 0, 1);                       // Z-axis rotation
    mat.translate(-width() / 2.0f, -height() / 2.0f);
    root->setMatrix(mat);

    return root;
}
```

---

## QSGClipNode

`QSGClipNode` masks its subtree to a clipping region. It can use either a rectangle
(scissor test) or a geometry (stencil buffer).

### ASCII Diagram — Clip in Action

```
  ┌──────────────────────────────────────┐
  │          QSGClipNode                 │
  │     clip rect: [50,50,200,200]       │
  │                                      │
  │   ╔══════════════════════════╗       │
  │   ║  Only this area renders  ║       │
  │   ║                          ║       │
  │   ║   QSGGeometryNode (big   ║       │
  │   ║   rectangle behind clip) ║       │
  │   ╚══════════════════════════╝       │
  │                                      │
  │  [ areas outside clip: invisible ]   │
  └──────────────────────────────────────┘
```

### Code Example — Rectangular Clip

```cpp
#include <QSGClipNode>
#include <QSGSimpleRectNode>

QSGNode *ClippedItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    QSGClipNode *clip = static_cast<QSGClipNode *>(oldNode);
    if (!clip) {
        clip = new QSGClipNode;

        // The child is a big gradient rectangle
        auto *content = new QSGSimpleRectNode(
            QRectF(0, 0, 400, 400), Qt::darkCyan);
        clip->appendChildNode(content);
    }

    // Clip to the visible item area only
    clip->setClipRect(boundingRect());
    clip->setIsRectangular(true);   // use fast scissor path
    clip->markDirty(QSGNode::DirtyGeometry);

    return clip;
}
```

---

## QSGOpacityNode

`QSGOpacityNode` multiplies a 0.0–1.0 opacity value into all children without the cost
of re-uploading vertex colors.

```cpp
#include <QSGOpacityNode>

QSGNode *FadeItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    QSGOpacityNode *opNode = static_cast<QSGOpacityNode *>(oldNode);
    if (!opNode) {
        opNode = new QSGOpacityNode;

        auto *rect = new QSGSimpleRectNode(
            QRectF(0, 0, 100, 100), Qt::red);
        opNode->appendChildNode(rect);
    }

    // m_opacity driven by a QPropertyAnimation or NumberAnimation in QML
    opNode->setOpacity(m_opacity);
    opNode->markDirty(QSGNode::DirtyOpacity);
    return opNode;
}
```

---

## Built-in QSGMaterial Types

Qt ships several ready-to-use materials:

```
  Built-in Material          Description
  ─────────────────────────────────────────────────────────────
  QSGFlatColorMaterial       Solid color, no texture
  QSGVertexColorMaterial     Per-vertex RGBA color
  QSGOpaqueTextureMaterial   Textured, no alpha blend
  QSGTextureMaterial         Textured with alpha blending
  QSGDistanceFieldTextMaterial  (internal, SDF font rendering)
```

### Code Example — Textured Quad with QSGTextureMaterial

```cpp
#include <QSGGeometry>
#include <QSGGeometryNode>
#include <QSGTextureMaterial>
#include <QQuickWindow>

// Build a unit quad with position + UV coordinates
static QSGGeometry *makeQuadGeometry(const QRectF &r)
{
    auto *geo = new QSGGeometry(
        QSGGeometry::defaultAttributes_TexturedPoint2D(), 4);
    geo->setDrawingMode(QSGGeometry::DrawTriangleStrip);

    QSGGeometry::TexturedPoint2D *v =
        geo->vertexDataAsTexturedPoint2D();

    // pos          UV
    v[0].set(r.left(),  r.top(),    0.0f, 0.0f);
    v[1].set(r.right(), r.top(),    1.0f, 0.0f);
    v[2].set(r.left(),  r.bottom(), 0.0f, 1.0f);
    v[3].set(r.right(), r.bottom(), 1.0f, 1.0f);
    return geo;
}

QSGNode *TexturedItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGGeometryNode *>(oldNode);
    QSGTextureMaterial *mat = nullptr;

    if (!node) {
        node = new QSGGeometryNode;
        mat  = new QSGTextureMaterial;

        // Create QSGTexture from a QImage
        QSGTexture *tex = window()->createTextureFromImage(
            QImage(":/textures/logo.png"),
            QQuickWindow::TextureHasAlphaChannel);
        tex->setParent(node);           // node takes ownership of texture
        mat->setTexture(tex);

        node->setGeometry(makeQuadGeometry(boundingRect()));
        node->setMaterial(mat);
        node->setFlag(QSGNode::OwnsMaterial);
        node->setFlag(QSGNode::OwnsGeometry);
    }

    return node;
}
```

---

## Custom QSGMaterial and QSGMaterialShader

When built-in materials are insufficient (e.g., you need a custom GLSL effect), you
subclass both `QSGMaterial` and `QSGMaterialShader`.

### Architecture Overview

```
  Your C++ Code                       GPU
  ─────────────────────────────────────────────────────────────
  QSGMaterial          ──supplies──>  uniform data (per instance)
    └── type() key                    pipeline state flags
  QSGMaterialShader    ──compiles──>  vertex shader
    └── updateUniformData()           fragment shader
        updateSampledImage()
```

### Shader Source Files (GLSL → SPIR-V via qsb)

**vertex shader** `checkerboard.vert`:

```glsl
#version 440

layout(location = 0) in  vec4 qt_Vertex;
layout(location = 1) in  vec2 qt_MultiTexCoord0;

layout(location = 0) out vec2 v_texcoord;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    vec2  u_tileSize;   // custom uniform
};

void main()
{
    v_texcoord  = qt_MultiTexCoord0;
    gl_Position = qt_Matrix * qt_Vertex;
}
```

**fragment shader** `checkerboard.frag`:

```glsl
#version 440

layout(location = 0) in  vec2 v_texcoord;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    vec2  u_tileSize;
};

void main()
{
    // Checkerboard pattern driven by u_tileSize
    vec2  cell   = floor(v_texcoord / u_tileSize);
    float check  = mod(cell.x + cell.y, 2.0);
    vec3  color  = mix(vec3(0.9), vec3(0.3), check);
    fragColor    = vec4(color, 1.0) * qt_Opacity;
}
```

Compile with (add to CMakeLists or run manually):

```bash
qsb --glsl "100 es,120,150" --hlsl 50 --msl 12 \
    -o checkerboard.vert.qsb checkerboard.vert
qsb --glsl "100 es,120,150" --hlsl 50 --msl 12 \
    -o checkerboard.frag.qsb checkerboard.frag
```

### C++ — QSGMaterial Subclass

```cpp
// checkerboardmaterial.h
#pragma once
#include <QSGMaterial>
#include <QSGMaterialShader>

// ── Shader (one instance shared across all nodes with same state) ───────────
class CheckerShader : public QSGMaterialShader
{
public:
    CheckerShader()
    {
        setShaderFileName(VertexStage,   ":/shaders/checkerboard.vert.qsb");
        setShaderFileName(FragmentStage, ":/shaders/checkerboard.frag.qsb");
    }

    bool updateUniformData(RenderState &state,
                           QSGMaterial  *newMat,
                           QSGMaterial  *oldMat) override;
};

// ── Material (per-node instance, carries uniform values) ────────────────────
class CheckerMaterial : public QSGMaterial
{
public:
    QSGMaterialType *type() const override
    {
        static QSGMaterialType s_type;
        return &s_type;
    }

    int compare(const QSGMaterial *other) const override
    {
        const auto *o = static_cast<const CheckerMaterial *>(other);
        // Shader cache key: different tile sizes → different pipeline
        if (m_tileSize != o->m_tileSize)
            return m_tileSize.width() < o->m_tileSize.width() ? -1 : 1;
        return 0;
    }

    QSGMaterialShader *createShader(
        QSGRendererInterface::RenderMode) const override
    {
        return new CheckerShader;
    }

    // --- per-instance state ---
    QSizeF m_tileSize { 0.1f, 0.1f };  // in UV space
    float  m_opacity  { 1.0f };
};
```

```cpp
// checkerboardmaterial.cpp
#include "checkerboardmaterial.h"
#include <QSGMaterialShader>

// UBO layout must match the GLSL `uniform buf` block exactly
struct UniformBlock {
    float matrix[16];   // qt_Matrix
    float opacity;      // qt_Opacity
    float pad[3];       // std140 alignment padding
    float tileW;        // u_tileSize.x
    float tileH;        // u_tileSize.y
    float pad2[2];
};

bool CheckerShader::updateUniformData(RenderState  &state,
                                      QSGMaterial  *newMat,
                                      QSGMaterial  *oldMat)
{
    auto *mat = static_cast<CheckerMaterial *>(newMat);
    bool changed = false;

    QByteArray *buf = state.uniformData();
    Q_ASSERT(buf->size() >= (int)sizeof(UniformBlock));
    auto *ub = reinterpret_cast<UniformBlock *>(buf->data());

    // qt_Matrix  (provided by the renderer)
    if (state.isMatrixDirty()) {
        const QMatrix4x4 m = state.combinedMatrix();
        memcpy(ub->matrix, m.constData(), 64);
        changed = true;
    }

    // qt_Opacity
    if (state.isOpacityDirty()) {
        ub->opacity = state.opacity();
        changed = true;
    }

    // Custom uniforms — always upload when material changed
    if (!oldMat || mat->m_tileSize !=
        static_cast<CheckerMaterial *>(oldMat)->m_tileSize)
    {
        ub->tileW = mat->m_tileSize.width();
        ub->tileH = mat->m_tileSize.height();
        changed = true;
    }

    return changed;
}
```

---

## GLSL Shaders via Qt RHI and SPIR-V

Qt's **RHI** layer provides a single C++ API that targets OpenGL, Vulkan, Metal, and
Direct3D 11/12. Shaders are stored in **QSB (Qt Shader Bake)** files which bundle all
backend variants (SPIR-V for Vulkan, MSL for Metal, HLSL for D3D, plain GLSL for
OpenGL).

### Build System Integration (CMakeLists.txt)

```cmake
qt_add_shaders(myapp "myapp_shaders"
    BATCHABLE          # enable Qt Quick batching
    PRECOMPILE         # compile SPIR-V at build time
    OPTIMIZED          # run spirv-opt
    PREFIX "/shaders"
    FILES
        checkerboard.vert
        checkerboard.frag
)
```

### Choosing a Rendering Backend at Runtime

```cpp
// main.cpp
#include <QGuickWindow>
#include <QApplication>

int main(int argc, char *argv[])
{
    // Force Vulkan backend (uses SPIR-V directly)
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);

    // Or: OpenGL (RHI transpiles SPIR-V → GLSL at runtime)
    // QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

    QApplication app(argc, argv);
    // ... load QML engine ...
    return app.exec();
}
```

### SPIR-V Flow Diagram

```
  GLSL source (.vert / .frag)
         │
         │  qsb tool (build time)
         ▼
  ┌─────────────────────────────────────────┐
  │          .qsb bundle file               │
  │  ┌──────────┐  ┌────────┐  ┌─────────┐ │
  │  │ SPIR-V   │  │  HLSL  │  │   MSL   │ │
  │  │(Vulkan)  │  │ (D3D)  │  │ (Metal) │ │
  │  └──────────┘  └────────┘  └─────────┘ │
  │  ┌──────────────────────────────────┐   │
  │  │   GLSL variants (100es/120/150)  │   │
  │  └──────────────────────────────────┘   │
  └─────────────────────────────────────────┘
         │
         │  Qt RHI (runtime)  selects correct variant
         ▼
     GPU Driver
```

---

## Putting It All Together: A Custom Item

Here is a complete `QQuickItem` subclass that uses all the node types discussed above: a
transform node for rotation, an opacity node for fade, a clip node to constrain
rendering, and a geometry node with a custom checkerboard material.

```cpp
// checkeritem.h
#pragma once
#include <QQuickItem>

class CheckerItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(qreal   angle    READ angle    WRITE setAngle    NOTIFY angleChanged)
    Q_PROPERTY(qreal   opacity2 READ opacity2 WRITE setOpacity2 NOTIFY opacity2Changed)
    Q_PROPERTY(QSizeF  tileSize READ tileSize WRITE setTileSize NOTIFY tileSizeChanged)
    QML_ELEMENT

public:
    explicit CheckerItem(QQuickItem *parent = nullptr);

    qreal  angle()    const { return m_angle; }
    qreal  opacity2() const { return m_opacity2; }
    QSizeF tileSize() const { return m_tileSize; }

    void setAngle   (qreal a)         { if (qFuzzyCompare(m_angle, a))    return;
                                        m_angle = a;    emit angleChanged();
                                        update(); }
    void setOpacity2(qreal o)         { if (qFuzzyCompare(m_opacity2, o)) return;
                                        m_opacity2 = o; emit opacity2Changed();
                                        update(); }
    void setTileSize(const QSizeF &s) { m_tileSize = s; emit tileSizeChanged();
                                        update(); }

signals:
    void angleChanged();
    void opacity2Changed();
    void tileSizeChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *, UpdatePaintNodeData *) override;

private:
    qreal  m_angle   { 0.0 };
    qreal  m_opacity2{ 1.0 };
    QSizeF m_tileSize{ 0.1, 0.1 };
};
```

```cpp
// checkeritem.cpp
#include "checkeritem.h"
#include "checkerboardmaterial.h"
#include <QSGGeometryNode>
#include <QSGTransformNode>
#include <QSGOpacityNode>
#include <QSGClipNode>

CheckerItem::CheckerItem(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);  // essential: opt-in to scene graph rendering
}

QSGNode *CheckerItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    // ── Node structure (built once, mutated every frame) ────────────────────
    //
    //   QSGTransformNode  (root)
    //     └── QSGOpacityNode
    //           └── QSGClipNode
    //                 └── QSGGeometryNode  (checker quad)
    //

    QSGTransformNode *root = static_cast<QSGTransformNode *>(oldNode);
    QSGOpacityNode   *opNode  = nullptr;
    QSGClipNode      *clipNode = nullptr;
    QSGGeometryNode  *geoNode  = nullptr;
    CheckerMaterial  *mat      = nullptr;

    if (!root) {
        // ── First frame: build the full subtree ───────────────────────────
        root = new QSGTransformNode;

        opNode = new QSGOpacityNode;
        root->appendChildNode(opNode);

        clipNode = new QSGClipNode;
        clipNode->setIsRectangular(true);
        opNode->appendChildNode(clipNode);

        geoNode = new QSGGeometryNode;

        // Geometry: textured quad (4 vertices, triangle-strip)
        auto *geo = new QSGGeometry(
            QSGGeometry::defaultAttributes_TexturedPoint2D(), 4);
        geo->setDrawingMode(QSGGeometry::DrawTriangleStrip);
        geoNode->setGeometry(geo);
        geoNode->setFlag(QSGNode::OwnsGeometry);

        mat = new CheckerMaterial;
        geoNode->setMaterial(mat);
        geoNode->setFlag(QSGNode::OwnsMaterial);

        clipNode->appendChildNode(geoNode);
    } else {
        // ── Subsequent frames: retrieve existing nodes ────────────────────
        opNode   = static_cast<QSGOpacityNode  *>(root->firstChild());
        clipNode = static_cast<QSGClipNode     *>(opNode->firstChild());
        geoNode  = static_cast<QSGGeometryNode *>(clipNode->firstChild());
        mat      = static_cast<CheckerMaterial *>(geoNode->material());
    }

    // ── Update transform ───────────────────────────────────────────────────
    QMatrix4x4 m;
    const float cx = float(width())  / 2.0f;
    const float cy = float(height()) / 2.0f;
    m.translate(cx, cy);
    m.rotate(float(m_angle), 0, 0, 1);
    m.translate(-cx, -cy);
    root->setMatrix(m);

    // ── Update opacity ─────────────────────────────────────────────────────
    opNode->setOpacity(float(m_opacity2));
    opNode->markDirty(QSGNode::DirtyOpacity);

    // ── Update clip rect ───────────────────────────────────────────────────
    clipNode->setClipRect(boundingRect());
    clipNode->markDirty(QSGNode::DirtyGeometry);

    // ── Update geometry (vertex positions + UVs) ──────────────────────────
    const QRectF r = boundingRect();
    auto *v = geoNode->geometry()->vertexDataAsTexturedPoint2D();
    v[0].set(r.left(),  r.top(),    0.0f, 0.0f);
    v[1].set(r.right(), r.top(),    1.0f, 0.0f);
    v[2].set(r.left(),  r.bottom(), 0.0f, 1.0f);
    v[3].set(r.right(), r.bottom(), 1.0f, 1.0f);
    geoNode->markDirty(QSGNode::DirtyGeometry);

    // ── Update material uniforms ───────────────────────────────────────────
    mat->m_tileSize = m_tileSize;
    geoNode->markDirty(QSGNode::DirtyMaterial);

    return root;
}
```

### Exposing to QML

```qml
// main.qml
import QtQuick 2.15
import MyApp 1.0       // module where CheckerItem is registered

Window {
    width: 480; height: 480; visible: true

    CheckerItem {
        anchors.fill: parent
        tileSize: Qt.size(0.08, 0.08)
        opacity2: 0.85

        NumberAnimation on angle {
            from: 0; to: 360
            duration: 4000
            loops: Animation.Infinite
            running: true
        }
    }
}
```

### CMakeLists Integration

```cmake
cmake_minimum_required(VERSION 3.21)
project(CheckerApp LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Quick ShaderTools)

qt_add_executable(CheckerApp main.cpp checkeritem.cpp checkerboardmaterial.cpp)

qt_add_qml_module(CheckerApp
    URI "MyApp"
    VERSION "1.0"
    SOURCES checkeritem.h checkeritem.cpp
    QML_FILES main.qml
)

qt_add_shaders(CheckerApp "checker_shaders"
    BATCHABLE PRECOMPILE OPTIMIZED
    PREFIX "/shaders"
    FILES checkerboard.vert checkerboard.frag
)

target_link_libraries(CheckerApp PRIVATE Qt6::Quick)
```

---

## Summary

| Concept | Key Class(es) | Purpose |
|---|---|---|
| Visible primitive | `QSGGeometryNode` + `QSGGeometry` | Holds vertex buffer and material for one draw call |
| Spatial transform | `QSGTransformNode` | Applies a 4×4 matrix to all child nodes |
| Stencil / scissor | `QSGClipNode` | Restricts rendering of child nodes to a region |
| Transparency | `QSGOpacityNode` | Multiplies opacity down through the subtree |
| Simple materials | `QSGFlatColorMaterial`, `QSGVertexColorMaterial`, `QSGTextureMaterial` | Common shading without custom GLSL |
| Custom shading | `QSGMaterial` + `QSGMaterialShader` | Full control: custom GLSL uniforms, samplers, pipeline flags |
| Portable shaders | `qsb` tool + Qt RHI | One GLSL source → SPIR-V / HLSL / MSL bundles, works on all backends |
| Build integration | `qt_add_shaders()` CMake function | Automates `qsb` compilation at build time |

**Key rules to remember:**

- Always call `setFlag(ItemHasContents, true)` on a `QQuickItem` that renders custom nodes.
- Create and mutate scene-graph nodes **only** inside `updatePaintNode()` (render thread).
- Call `markDirty()` with the appropriate flags (`DirtyGeometry`, `DirtyMaterial`, `DirtyOpacity`) whenever data changes so the renderer can batch and upload efficiently.
- Match your C++ UBO struct layout precisely to the `std140` block in your GLSL shader.
- Use `QSGMaterial::type()` to return a stable per-class `QSGMaterialType` pointer; the renderer uses it as a pipeline cache key.
- Use the `qsb` tool (or `qt_add_shaders`) rather than runtime-compiling GLSL — it enables precompiled SPIR-V for Vulkan and Metal backends.