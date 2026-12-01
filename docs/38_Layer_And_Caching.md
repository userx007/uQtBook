# 38. Layer & Caching (`layer.enabled`) in Qt/QML

---

## Table of Contents

1. [Overview](#overview)
2. [How the Qt Scene Graph Renders](#how-the-qt-scene-graph-renders)
3. [What `layer.enabled` Does](#what-layerenabled-does)
4. [When to Use `layer.enabled`](#when-to-use-layerenabled)
5. [When NOT to Use `layer.enabled`](#when-not-to-use-layerenabled)
6. [GPU Memory & Overdraw Trade-offs](#gpu-memory--overdraw-trade-offs)
7. [layer.effect – Post-Processing](#layereffect--post-processing)
8. [layer Properties Reference](#layer-properties-reference)
9. [C++ Integration – Custom Layer Effects](#c-integration--custom-layer-effects)
10. [C++ Integration – QQuickItem Layer Control](#c-integration--qquickitem-layer-control)
11. [C++ Integration – Custom QSGNode Caching](#c-integration--custom-qsgnode-caching)
12. [Performance Profiling with Qt Quick Scenegraph](#performance-profiling-with-qt-quick-scenegraph)
13. [Advanced: Shader Effects via C++](#advanced-shader-effects-via-c)
14. [Common Pitfalls](#common-pitfalls)
15. [Summary](#summary)

---

## Overview

Qt Quick's rendering pipeline is GPU-accelerated via the **Qt Scene Graph**. By default,
every `Item` in a QML tree contributes its geometry directly to the scene graph each frame.
This is efficient for simple, dynamic content — but for complex, rarely-changing subtrees
it can waste GPU bandwidth re-drawing geometry that hasn't changed.

`layer.enabled` tells the scene graph to **flatten a subtree into an off-screen texture
(FBO – Framebuffer Object)** and reuse that texture as a single textured quad in subsequent
frames — as long as the subtree content remains unchanged.

`layer.effect` extends this by applying a **shader** (a `ShaderEffect`) to that cached
texture, enabling post-processing effects (blur, glow, color grading, distortion) with no
per-pixel CPU cost. In Qt 6 the shader must be pre-compiled to a `.qsb` file.

---

## How the Qt Scene Graph Renders

Without layers, the scene graph traverses the item tree and emits draw calls for every
visible primitive each frame:

```
Frame N:
  Scene Graph Traversal
  ┌─────────────────────────────────────────────────────┐
  │  Root Item                                          │
  │   ├── Background Rectangle  ──► draw call #1       │
  │   ├── Complex Widget                               │
  │   │    ├── Shadow Rect      ──► draw call #2       │
  │   │    ├── Image            ──► draw call #3       │
  │   │    ├── Text (30 glyphs) ──► draw call #4..#6  │
  │   │    └── Border Rect      ──► draw call #7       │
  │   └── Button               ──► draw call #8       │
  └─────────────────────────────────────────────────────┘
  Total: 8 draw calls, all geometry re-submitted every frame
```

With `layer.enabled: true` on "Complex Widget":

```
Frame 0  (layer cold – must render to FBO):
  ┌─────────────────────────────────────────────────────┐
  │  Complex Widget ──► rendered into FBO texture       │
  │   ├── Shadow Rect      ──► draw call (offscreen)   │
  │   ├── Image            ──► draw call (offscreen)   │
  │   ├── Text (30 glyphs) ──► draw calls (offscreen)  │
  │   └── Border Rect      ──► draw call (offscreen)   │
  └─────────────────────────────────────────────────────┘

Frame 1..N  (layer warm – subtree unchanged):
  ┌─────────────────────────────────────────────────────┐
  │  Background Rectangle  ──► draw call #1            │
  │  Complex Widget FBO    ──► draw call #2 (1 quad!)  │
  │  Button                ──► draw call #3            │
  └─────────────────────────────────────────────────────┘
  Total: 3 draw calls — subtree collapsed to single quad
```

The FBO is **invalidated and re-rendered** only when any property of any item inside
the layered subtree changes.

---

## What `layer.enabled` Does

```
  Item Subtree (before layer)          GPU Memory (after layer)
  ┌──────────────────────┐            ┌──────────────────────────┐
  │  Rectangle           │            │  Off-Screen FBO          │
  │   ├── Image          │  ────────► │  ┌────────────────────┐  │
  │   ├── Text           │  render    │  │  RGBA Texture      │  │
  │   └── ShaderEffect   │  once      │  │  (width x height)  │  │
  └──────────────────────┘            │  └────────────────────┘  │
                                      └──────────────────────────┘
                                               │
                                      On-screen composite:
                                      ┌────────────────────┐
                                      │  [  FBO Quad  ]    │ ← single textured rect
                                      └────────────────────┘
```

Internally Qt creates a `QSGLayer` object backed by an offscreen RHI render target (OpenGL, Vulkan, Metal or Direct3D). The
`QQuickItem`'s subtree is rendered into it using a separate render pass. The result is
a `QSGTexture` that the parent scene can use like any other texture.

---

## When to Use `layer.enabled`

### ✅ Good candidates

| Scenario | Reason |
|---|---|
| Complex static widget (many children, rarely changes) | Amortises draw calls over many frames |
| Item that is animated as a whole (translate, scale, opacity) | Children don't change; only the quad transform changes |
| `opacity` animations on a group | Without layer, Qt blends each child independently — with layer, one FBO quad is blended |
| `layer.effect` post-processing (blur, glow) | Requires a texture to sample from |
| Thumbnail/preview of a subtree | FBO can be sampled elsewhere |

### Opacity Without vs. With Layer

```
  WITHOUT layer.enabled (opacity: 0.5 on parent)
  ┌─────────────────────────────────────────────────────┐
  │  Each child blended individually at 50% opacity     │
  │  Overlapping children "double-blend" → wrong look   │
  │                                                     │
  │   [Child A 50%]                                     │
  │        [Child B 50%] ← blends on top of A          │
  │   Result: overlapping region appears at 75% alpha   │
  └─────────────────────────────────────────────────────┘

  WITH layer.enabled (opacity: 0.5 on parent)
  ┌─────────────────────────────────────────────────────┐
  │  All children rendered opaque into FBO              │
  │  FBO quad blended once at 50%                       │
  │                                                     │
  │   [FBO: A+B composited at 100%]                     │
  │   FBO quad drawn at 50% → correct group opacity     │
  └─────────────────────────────────────────────────────┘
```

This is one of the **most important** reasons to enable layers: correct group opacity.

---

## When NOT to Use `layer.enabled`

### ❌ Poor candidates

| Scenario | Reason |
|---|---|
| Item that changes every frame | FBO invalidated every frame → extra overhead vs. direct rendering |
| Very large items | FBO texture consumes significant GPU memory |
| Simple items (1–3 draw calls) | Overhead of FBO setup outweighs saving 1–2 draw calls |
| Many simultaneous layered items | GPU memory pressure; risk of FBO allocation failure |
| Items smaller than a pixel or clipped entirely | Wasted allocation |

```
  Cost/Benefit Analysis:

  Direct render cost  = Σ(draw calls for all children) × frame_rate
  Layer render cost   = FBO_render_cost (once) + quad_draw_cost × frame_rate
                        + FBO_invalidation_cost × change_rate

  Use layer when:
  FBO_render_cost + quad_draw_cost × N  <  Σ(draw_calls) × N
  (where N = frames between changes)

  Rule of thumb only: the break-even N depends on subtree complexity and GPU; measure it.
```

---

## GPU Memory & Overdraw Trade-offs

### GPU Memory

An FBO for a 400×300 item at RGBA8 costs:

```
  Memory = width × height × bytes_per_pixel
         = 400  × 300   × 4
         = 480,000 bytes  ≈ 469 KB

  With mip-maps (layer.mipmap: true):
         ≈ 469 × (4/3) ≈ 625 KB

  On a 1080p screen, a full-screen layer:
         = 1920 × 1080 × 4 ≈ 7.9 MB per layer
```

GPU memory is typically limited (especially on mobile/embedded). Accumulating many
layers can cause:

- **Texture eviction** — GPU driver discards other textures, causing stutters
- **Allocation failure** — on a memory-starved GPU the texture may fail to allocate and the layer will not render correctly
- **Increased memory bandwidth** — more data transferred per frame

### Overdraw

Overdraw occurs when the same screen pixel is written more than once per frame.

```
  WITHOUT layer (transparent items stack):
  ┌─────────────────────────────────────────────────────┐
  │  Background  ──────────────────────────── 1× write  │
  │  Panel shadow (semi-transparent) ───────── 2× write  │
  │  Panel body ────────────────────────────── 3× write  │
  │  Panel border ──────────────────────────── 4× write  │
  │  Text glyphs ───────────────────────────── 5× write  │
  │                               avg overdraw ≈ 3–4×   │
  └─────────────────────────────────────────────────────┘

  WITH layer (panel collapsed to one quad):
  ┌─────────────────────────────────────────────────────┐
  │  Background  ──────────────────────────── 1× write  │
  │  Panel FBO quad ────────────────────────── 2× write  │
  │  (offscreen FBO overdraw is irrelevant)             │
  │                               avg overdraw ≈ 1–2×   │
  └─────────────────────────────────────────────────────┘
```

However, the FBO itself has internal overdraw. This is acceptable because the FBO is
rendered infrequently, while the on-screen overdraw reduction benefits every frame.

---

## layer.effect – Post-Processing

`layer.effect` accepts a `Component` whose root is a `ShaderEffect`. When set, the cached
FBO texture is passed to the shader as `source`. This enables arbitrary shader post-processing.
In Qt 6 the effect's `fragmentShader` is the URL of a `.qsb` file (compiled from Vulkan-style GLSL
with the `qsb` tool or the CMake `qt_add_shaders` command); inline GLSL strings as used in Qt 5 are not supported.

### Conceptual Pipeline

```
  ┌─────────────────┐     FBO render      ┌──────────────────┐
  │  Item Subtree   │ ─────────────────►  │  Off-Screen FBO  │
  │  (children)     │                     │  (RGBA texture)  │
  └─────────────────┘                     └────────┬─────────┘
                                                   │ sampler2D source
                                          ┌────────▼─────────┐
                                          │  ShaderEffect     │
                                          │  (GLSL fragment)  │
                                          │  e.g., blur,glow  │
                                          └────────┬─────────┘
                                                   │
                                          ┌────────▼─────────┐
                                          │  On-screen quad  │
                                          └──────────────────┘
```

### QML Example – Gaussian Blur Effect

```qml
// BlurEffect.qml
import QtQuick

Item {
    id: root
    width: 300
    height: 200

    // The complex subtree to be blurred
    Rectangle {
        id: content
        anchors.fill: parent
        color: "steelblue"

        layer.enabled: true
        layer.effect: ShaderEffect {
            // 3x3 weighted blur (single pass). Qt 6: a pre-compiled .qsb file,
            // not an inline GLSL string (see the shader source below).
            fragmentShader: "blur3x3.frag.qsb"
        }

        Text {
            anchors.centerIn: parent
            text: "Blurred Content"
            font.pixelSize: 24
            color: "white"
        }
    }
}
```

```glsl
// blur3x3.frag  --  compile with:
//   qsb --qt6 -o blur3x3.frag.qsb blur3x3.frag
#version 440
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
};
layout(binding = 1) uniform sampler2D source;

void main()
{
    vec2 uv = qt_TexCoord0;
    vec2 o = vec2(0.003, 0.003);
    vec4 c = vec4(0.0);
    c += texture(source, uv + vec2(-o.x, -o.y)) * 0.0625;
    c += texture(source, uv + vec2( 0.0, -o.y)) * 0.125;
    c += texture(source, uv + vec2( o.x, -o.y)) * 0.0625;
    c += texture(source, uv + vec2(-o.x,  0.0)) * 0.125;
    c += texture(source, uv)                    * 0.25;
    c += texture(source, uv + vec2( o.x,  0.0)) * 0.125;
    c += texture(source, uv + vec2(-o.x,  o.y)) * 0.0625;
    c += texture(source, uv + vec2( 0.0,  o.y)) * 0.125;
    c += texture(source, uv + vec2( o.x,  o.y)) * 0.0625;
    fragColor = c * qt_Opacity;
}
```

---

## layer Properties Reference

| Property | Type | Default | Description |
|---|---|---|---|
| `layer.enabled` | `bool` | `false` | Enables FBO caching |
| `layer.effect` | `Component` | `null` | ShaderEffect applied to FBO |
| `layer.format` | `enumeration` | `ShaderEffectSource.RGBA8` | FBO pixel format (`RGBA8`, `RGBA16F`, `RGBA32F`; the Qt 5 values `RGBA`, `RGB`, `Alpha` are ignored in Qt 6) |
| `layer.mipmap` | `bool` | `false` | Generate mipmaps (useful for scaled-down items) |
| `layer.smooth` | `bool` | `false` | Bilinear filtering of FBO texture |
| `layer.sourceRect` | `rect` | empty (whole item) | Which region of the item to capture |
| `layer.samplerName` | `string` | `"source"` | Name of the effect property that receives the texture |
| `layer.textureSize` | `size` | item size | Override FBO resolution (downscale for cheaper effects) |
| `layer.wrapMode` | `enumeration` | `ShaderEffectSource.ClampToEdge` | Texture wrap mode |
| `layer.live` | `bool` | `true` | If `false`, the texture is not updated when the subtree changes (since Qt 6.5) |
| `layer.samples` | `int` | `0` | Multisampling sample count for the layer |

---

## C++ Integration – Custom Layer Effects

### Registering a C++ ShaderEffect Component

You can create reusable effect items in C++ by subclassing `QQuickItem` and implementing
a custom shader pipeline via `QSGSimpleMaterialShader` (Qt 5, removed in Qt 6) or `QSGMaterial` + `QSGMaterialShader` (Qt 6).
Note that `layer.effect` instantiates a `Component` and feeds the layer texture to its `source`
property, so a C++ item used there must declare a `source` property (typically a `QQuickItem*` provider)
and render it; the stub below only shows the structural pattern and does not do that.

```cpp
// colormatrixeffect.h
#pragma once
#include <QQuickItem>
#include <QMatrix4x4>
#include <QtQml/qqmlregistration.h>

/**
 * ColorMatrixEffect – applies a 4x4 color matrix to a layer's FBO texture.
 * Usage in QML:
 *   layer.enabled: true
 *   layer.effect: ColorMatrixEffect { matrix: ... }
 */
class ColorMatrixEffect : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QMatrix4x4 matrix READ matrix WRITE setMatrix NOTIFY matrixChanged)
    QML_ELEMENT

public:
    explicit ColorMatrixEffect(QQuickItem* parent = nullptr);

    QMatrix4x4 matrix() const { return m_matrix; }
    void setMatrix(const QMatrix4x4& m);

signals:
    void matrixChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* old, UpdatePaintNodeData*) override;

private:
    QMatrix4x4 m_matrix;
};
```

```cpp
// colormatrixeffect.cpp
#include "colormatrixeffect.h"
#include <QSGSimpleTextureNode>
#include <QQuickWindow>

ColorMatrixEffect::ColorMatrixEffect(QQuickItem* parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

void ColorMatrixEffect::setMatrix(const QMatrix4x4& m)
{
    if (m_matrix == m) return;
    m_matrix = m;
    emit matrixChanged();
    update(); // trigger re-render
}

QSGNode* ColorMatrixEffect::updatePaintNode(QSGNode* old, UpdatePaintNodeData*)
{
    // In a real implementation you would use a custom QSGMaterial
    // with a GLSL shader that multiplies the color matrix.
    // This stub shows the structural pattern.
    auto* node = static_cast<QSGSimpleTextureNode*>(old);
    if (!node) node = new QSGSimpleTextureNode();
    node->setRect(boundingRect());
    return node;
}
```

```cpp
// main.cpp – register and run
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "colormatrixeffect.h"

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);

    // Qt 6: QML_ELEMENT macro handles registration automatically.
    // Qt 5: qmlRegisterType<ColorMatrixEffect>("MyEffects", 1, 0, "ColorMatrixEffect");

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

---

## C++ Integration – QQuickItem Layer Control

In QML, every `Item` exposes a `layer` grouped property. In C++, the backing class `QQuickItemLayer`
and `QQuickItem::layer()` are **private API** (`<private/qquickitem_p.h>`, no compatibility guarantee, and there is no
public `<QQuickItemLayer>` header). The portable way to drive it from C++ is through the property system
(`QQmlProperty` handles the `layer.enabled` grouped-property syntax).

```cpp
// layercontroller.h
#pragma once
#include <QObject>
#include <QDebug>
#include <QQmlProperty>
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>

/**
 * LayerController – dynamically enables/disables caching on a target QQuickItem.
 *
 * QML usage:
 *   LayerController {
 *       id: ctrl
 *       target: complexWidget
 *   }
 *   Button { onClicked: ctrl.enableCaching(true) }
 */
class LayerController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QQuickItem* target READ target WRITE setTarget NOTIFY targetChanged)
    QML_ELEMENT

public:
    explicit LayerController(QObject* parent = nullptr) : QObject(parent) {}

    QQuickItem* target() const { return m_target; }

    void setTarget(QQuickItem* item)
    {
        if (m_target == item) return;
        m_target = item;
        emit targetChanged();
    }

public slots:
    /**
     * Enable or disable layer caching on the target item.
     * @param enable  true  → render subtree into FBO and cache it
     *                false → resume direct scene graph rendering
     * @param smooth  enable bilinear filtering on the FBO texture
     * @param mipmap  generate mipmaps (useful when item is scaled down)
     */
    void enableCaching(bool enable, bool smooth = true, bool mipmap = false)
    {
        if (!m_target) return;

        // Grouped property access via QQmlProperty ("layer.enabled" etc.)
        QQmlProperty(m_target, "layer.enabled").write(enable);

        if (enable) {
            QQmlProperty(m_target, "layer.smooth").write(smooth);
            QQmlProperty(m_target, "layer.mipmap").write(mipmap);

            // Format: the enum value is ShaderEffectSource.RGBA8 (1) by default
            // QQmlProperty(m_target, "layer.format").write(1);

            // Optionally downsample the FBO to save memory (e.g., half-resolution)
            // QQmlProperty(m_target, "layer.textureSize")
            //     .write(QSize(int(m_target->width() / 2), int(m_target->height() / 2)));
        }

        qDebug() << "[LayerController] Caching"
                 << (enable ? "ENABLED" : "DISABLED")
                 << "on" << m_target->objectName();
    }

    /**
     * Force the layer to invalidate and re-render its FBO on the next frame.
     * Useful after manually updating content that the scene graph cannot detect.
     */
    void invalidateCache()
    {
        if (!m_target) return;
        // Toggling enabled off/on forces a full FBO re-render
        QQmlProperty enabled(m_target, "layer.enabled");
        if (enabled.read().toBool()) {
            enabled.write(false);
            enabled.write(true);
        }
    }

signals:
    void targetChanged();

private:
    QQuickItem* m_target = nullptr;
};
```

---

## C++ Integration – Custom QSGNode Caching

For maximum control, you can implement your own caching strategy inside `updatePaintNode`.
The pattern below keeps fine-grained dirty flags to decide, on each `updatePaintNode()` call, whether to
rebuild parts of the node tree or reuse the existing nodes.

```cpp
// cachedcontentitem.h
#pragma once
#include <QQuickItem>
#include <QColor>
#include <QSGNode>
#include <QtQml/qqmlregistration.h>

/**
 * CachedContentItem – a QQuickItem that manually tracks dirty state
 * and only rebuilds its QSGNode subtree when content actually changes.
 *
 * This is the C++ analogue of layer.enabled but gives you full control
 * over *which* parts of the node tree to invalidate.
 */
class CachedContentItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
    Q_PROPERTY(QString text  READ text  WRITE setText  NOTIFY textChanged)
    QML_ELEMENT

public:
    explicit CachedContentItem(QQuickItem* parent = nullptr);

    QColor  color() const { return m_color; }
    QString text()  const { return m_text;  }

    void setColor(const QColor& c);
    void setText(const QString& t);

signals:
    void colorChanged();
    void textChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData* data) override;

private:
    QColor  m_color { Qt::white };
    QString m_text;

    // Fine-grained dirty flags: only rebuild changed portions
    bool m_colorDirty { true };
    bool m_textDirty  { true };
};
```

```cpp
// cachedcontentitem.cpp
#include "cachedcontentitem.h"
#include <QSGSimpleRectNode>
#include <QSGTransformNode>
#include <QDebug>

void CachedContentItem::setColor(const QColor& c)
{
    if (m_color == c) return;
    m_color = c;
    m_colorDirty = true;  // only background needs rebuild
    emit colorChanged();
    update();
}

void CachedContentItem::setText(const QString& t)
{
    if (m_text == t) return;
    m_text = t;
    m_textDirty = true;   // only text node needs rebuild
    emit textChanged();
    update();
}

QSGNode* CachedContentItem::updatePaintNode(QSGNode* oldNode, UpdatePaintNodeData*)
{
    // Root container node — never recreated
    QSGNode* root = oldNode;
    if (!root) {
        root = new QSGNode();
        m_colorDirty = true;
        m_textDirty  = true;
    }

    // --- Background rect node (child 0) ---
    if (m_colorDirty) {
        // Remove stale background node if present
        if (root->childCount() > 0)
            root->removeChildNode(root->firstChild());

        auto* bg = new QSGSimpleRectNode();
        bg->setRect(boundingRect());
        bg->setColor(m_color);
        root->prependChildNode(bg);  // always first child

        m_colorDirty = false;
        qDebug() << "[Cache] Rebuilt background node";
    }

    // --- Text node (child 1) ---
    // In production: use QSGGlyphNode or a QQuickText child item.
    // Dirty-flag pattern prevents unnecessary QSGNode rebuilds.
    if (m_textDirty) {
        // Text node rebuild logic here ...
        m_textDirty = false;
        qDebug() << "[Cache] Rebuilt text node";
    }

    return root;
}
```

---

## Performance Profiling with Qt Quick Scenegraph

Qt provides built-in environment variables to visualise rendering overhead:

```bash
# Visualise overdraw (3D-box view of how often pixels are drawn)
QSG_VISUALIZE=overdraw ./myapp

# Colour-code render batches (fewer, larger batches are better)
QSG_VISUALIZE=batches ./myapp

# Other values: clip (clipped items) and changes (flash items when they change)
QSG_VISUALIZE=changes ./myapp

# Print scene graph timing information to stdout
QSG_RENDER_TIMING=1 ./myapp

# Force the software renderer (no GPU; ShaderEffect is not supported) for comparison
QT_QUICK_BACKEND=software ./myapp
```

### Reading the Overdraw Visualizer Output

```
  Screen view with QSG_VISUALIZE=overdraw:

  ┌────────────────────────────────────────────────────┐
  │░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░│  ░ = 1x (green)
  │░░░▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒░░░│  ▒ = 2x (yellow)
  │░░░▒▒▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▒▒░░░│  ▓ = 3x (orange)
  │░░░▒▒▓▓███████████████████████████████████▓▓▒▒░░░│  █ = 4x+ (red) ← problem area
  │░░░▒▒▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▒▒░░░│
  │░░░▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒░░░│
  │░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░│
  └────────────────────────────────────────────────────┘
  (Illustrative only: the real visualizer draws the scene as a 3D view with colour-coded overdraw.)
  Red area = 4+ layers of overdraw → candidate for layer.enabled
```

### C++ Profiling Hook

```cpp
// Attach a frame timer to the QQuickWindow's afterRendering signal
#include <QQuickWindow>
#include <QElapsedTimer>
#include <QDebug>

class FrameProfiler : public QObject
{
    Q_OBJECT
public:
    explicit FrameProfiler(QQuickWindow* window, QObject* parent = nullptr)
        : QObject(parent)
    {
        // beforeRendering fires before the scene graph records its render pass
        connect(window, &QQuickWindow::beforeRendering,
                this, &FrameProfiler::onBeforeRender, Qt::DirectConnection);

        // afterRendering fires after the scene graph has recorded its commands
        // (CPU-side recording time, not GPU execution time)
        connect(window, &QQuickWindow::afterRendering,
                this, &FrameProfiler::onAfterRender, Qt::DirectConnection);
    }

private slots:
    void onBeforeRender() { m_timer.restart(); }

    void onAfterRender()
    {
        qint64 elapsed = m_timer.nsecsElapsed();
        double ms = elapsed / 1'000'000.0;

        if (ms > 16.0) {
            qWarning() << "[FrameProfiler] Frame time" << ms
                       << "ms (>" << 16.0 << "ms target for 60 Hz!) — consider layer.enabled";
        }
    }

private:
    QElapsedTimer m_timer;
};
```

---

## Advanced: Shader Effects via C++

For production-quality effects, implement a `QSGMaterial` + `QSGMaterialShader` pair: the shader
sources are pre-compiled `.qsb` files, and uniform values are uploaded from C++ in `updateUniformData()`.

```cpp
// glowshader.h
#pragma once
#include <QSGMaterial>
#include <QSGMaterialShader>
#include <QColor>
#include <QMatrix4x4>
#include <cstring>

struct GlowState
{
    QColor glowColor { Qt::white };
    float  radius    { 8.0f };
    float  intensity { 1.5f };
};

// ── Qt 6 RHI-based material shader ──────────────────────────────────────────
class GlowShader : public QSGMaterialShader
{
public:
    GlowShader()
    {
        // Shaders pre-compiled from Vulkan-style GLSL with the qsb tool
        setShaderFileName(VertexStage,   ":/shaders/glow.vert.qsb");
        setShaderFileName(FragmentStage, ":/shaders/glow.frag.qsb");
    }

    /**
     * updateUniformData() is called when the scene graph prepares a batch that uses this material.
     * Write all uniforms into the provided QByteArray (mapped to a UBO).
     */
    bool updateUniformData(RenderState& state,
                           QSGMaterial* newMaterial,
                           QSGMaterial* oldMaterial) override
    {
        Q_UNUSED(oldMaterial)
        auto* mat = static_cast<QSGMaterial*>(newMaterial);
        // Cast to your concrete material to access GlowState
        // (omitted here for brevity — see QSGMaterial subclass pattern)
        Q_UNUSED(mat)

        bool changed = false;
        QByteArray* buf = state.uniformData();

        // Offset 0: MVP matrix (64 bytes)
        if (state.isMatrixDirty()) {
            const QMatrix4x4 mvp = state.combinedMatrix();
            memcpy(buf->data(), mvp.constData(), 64);
            changed = true;
        }

        // Offset 64: opacity (4 bytes)
        if (state.isOpacityDirty()) {
            const float opacity = state.opacity();
            memcpy(buf->data() + 64, &opacity, 4);
            changed = true;
        }

        // Offset 68: glow color (16 bytes as vec4)
        // Offset 84: radius (4 bytes)
        // Offset 88: intensity (4 bytes)
        // ... populate from GlowState ...

        return changed;
    }
};
```

---

## Common Pitfalls

### 1. Enabling Layer on Animated Items

```
  Timeline:
  Frame  0: FBO rendered           ← cost: HIGH (full subtree render)
  Frame  1: property changed       → FBO invalidated
  Frame  1: FBO re-rendered        ← cost: HIGH again
  Frame  2: property changed       → FBO invalidated
  Frame  2: FBO re-rendered        ← cost: HIGH again
  ...

  Result: double cost every frame — worse than no layer at all!

  Fix: Animate the item as a whole (x, y, rotation, scale, opacity)
       rather than animating properties of its children.
```

### 2. Forgetting sourceRect on Partially Visible Items

```
  Item (400×400)
  ┌──────────────────────────────────────────────────┐
  │                                                  │
  │  Visible region (clipped by parent)              │
  │  ┌────────────────────────────────────┐          │
  │  │  Only this part is on-screen       │          │
  │  └────────────────────────────────────┘          │
  │                                                  │
  │  Full 400×400 FBO allocated ← wasted memory!    │
  └──────────────────────────────────────────────────┘

  Fix:
  layer.sourceRect: Qt.rect(0, 0, visibleWidth, visibleHeight)
```

### 3. Layer + clip: true Interaction

```qml
// QML
Rectangle {
    clip: true         // clips children visually
    layer.enabled: true

    // The layer texture is sized from the item (or layer.sourceRect / layer.textureSize),
    // not from the visible region. Combining clip with layer.enabled is legal but verify
    // the result with QSG_VISUALIZE=clip, and set layer.sourceRect explicitly if
    // you need to control which part of the content is captured.
}
```

### 4. Not Checking Qt Version Compatibility

```cpp
// Layer/ShaderEffect differences (QQuickItemLayer itself is private API in both versions):

// Qt 5.x
#if QT_VERSION < QT_VERSION_CHECK(6, 0, 0)
    // effect is a QQmlComponent*; the ShaderEffect carries inline GLSL strings
    QQmlComponent* effectComp = new QQmlComponent(engine, this);
    effectComp->setData("import QtQuick 2.15; ShaderEffect { /* GLSL strings */ }", QUrl());
    QQmlProperty(item, "layer.effect").write(QVariant::fromValue(effectComp));
#else
    // Qt 6.x: same property, but the ShaderEffect must reference .qsb files
    // (RHI-based pipeline); QtQuick imports are version-less.
    QQmlComponent* effectComp = new QQmlComponent(engine, this);
    effectComp->setData("import QtQuick; ShaderEffect { fragmentShader: \"fx.frag.qsb\" }", QUrl());
    QQmlProperty(item, "layer.effect").write(QVariant::fromValue(effectComp));
#endif
```

---

## Summary

`layer.enabled` is a powerful but surgical tool in Qt Quick's performance toolkit.

```
  Decision flowchart for layer.enabled:

  Is the item subtree complex?          ──► NO  ──► Don't use layer
  (many draw calls / children)                       (overhead > benefit)
         │
         YES
         ▼
  Does the subtree change every frame?  ──► YES ──► Don't use layer
  (animations inside children)                       (FBO invalidated each frame)
         │
         NO
         ▼
  Is the item animated as a whole?      ──► YES ──► USE layer ✓
  (opacity, transform, scale)                        (children stay cached)
         │
         NO
         ▼
  Does the item use group opacity?      ──► YES ──► USE layer ✓
  (overlapping semi-transparent         (prevents incorrect alpha blending)
  children must composite correctly)
         │
         NO
         ▼
  Do you need a post-process effect?    ──► YES ──► USE layer + layer.effect ✓
  (blur, glow, color grade)
         │
         NO
         ▼
  Does profiling show this item         ──► YES ──► USE layer ✓
  causes significant frame time?                     (verify with QSG_VISUALIZE)
         │
         NO
         ▼
                   Don't use layer (premature optimisation)
```

### Key Rules

| Rule | Detail |
|---|---|
| **Layer = FBO** | An off-screen texture is allocated; content rendered once, reused as a quad |
| **Correct group opacity** | The most overlooked reason to use a layer |
| **Invalidation = re-render** | Any child property change re-renders the entire FBO |
| **Memory cost is real** | Width × Height × 4 bytes minimum; beware on mobile/embedded |
| **layer.effect requires layer.enabled** | The FBO is the input to the ShaderEffect |
| **Animate the item, not its children** | Keep children static; animate the layered item itself |
| **Profile before adding** | Use `QSG_RENDER_TIMING`, `QSG_VISUALIZE`, and frame timers |
| **Qt 6 = RHI shaders** | Pre-compiled `.qsb` files replace inline GLSL strings for effects |

Used correctly, `layer.enabled` can reduce per-frame draw calls from dozens to one,
eliminate incorrect alpha-blending artifacts, and enable GPU post-processing effects
that would be prohibitively expensive to implement any other way.

---

*Written for Qt 6 (Qt 5.15 differences noted where relevant) — C++17.*