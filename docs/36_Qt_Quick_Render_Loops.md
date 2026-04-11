# 36. Qt Quick Render Loops

**Architecture diagrams** show each loop's threading model in ASCII — the `basic` single-thread cycle, the `threaded` two-thread pipeline with its mutex sync barrier explicitly labelled, the `windows` DXGI vsync path, and the complete `QQuickRenderControl` offscreen pipeline from `polishItems()` through to a ready FBO/texture.

**Five code examples** progress from simple to advanced:

1. Querying which loop is active at runtime (`QSGRendererInterface`, `QSG_INFO=1`)
2. A self-contained `OffscreenRenderer` class using `QQuickRenderControl` + OpenGL FBO with the full `polishItems()` → `sync()` → `render()` sequence
3. A thread-safe custom `QSGNode` (`ColorRectItem`) that demonstrates the correct `update()` → `updatePaintNode()` pattern for the threaded loop
4. Forcing a specific render loop via `qputenv`, `setGraphicsApi()`, and environment variables
5. A Qt 6 RHI render-to-texture pipeline using `QRhiTexture` / `QQuickRenderTarget`

**Five common pitfalls** are shown with wrong/correct code pairs, covering the most frequent sources of crashes and data races (accessing nodes off-thread, `beforeRendering` signal threading, missing `makeCurrent`, missing `polishItems`, and wrong teardown order).


## Table of Contents

1. [Introduction](#introduction)
2. [What Is a Render Loop?](#what-is-a-render-loop)
3. [The Three Render Loop Types](#the-three-render-loop-types)
   - [basic](#basic-render-loop)
   - [threaded](#threaded-render-loop)
   - [windows](#windows-render-loop)
4. [Selecting a Render Loop via QSG_RENDER_LOOP](#selecting-a-render-loop-via-qsg_render_loop)
5. [Render Loop Architecture (ASCII Diagrams)](#render-loop-architecture-ascii-diagrams)
6. [QQuickRenderControl and Offscreen Rendering](#qqquickrendercontrol-and-offscreen-rendering)
   - [synchronize() Callback](#synchronize-callback)
   - [render() Callback](#render-callback)
7. [Complete Code Examples](#complete-code-examples)
   - [Example 1 – Querying the Active Render Loop](#example-1--querying-the-active-render-loop)
   - [Example 2 – Custom QQuickRenderControl (Offscreen)](#example-2--custom-qqquickrendercontrol-offscreen)
   - [Example 3 – Thread-Safe Scene Graph Node](#example-3--thread-safe-scene-graph-node)
   - [Example 4 – Forcing a Specific Render Loop](#example-4--forcing-a-specific-render-loop)
   - [Example 5 – Render-to-Texture Pipeline](#example-5--render-to-texture-pipeline)
8. [Synchronisation Points Deep Dive](#synchronisation-points-deep-dive)
9. [Choosing the Right Render Loop](#choosing-the-right-render-loop)
10. [Common Pitfalls and Best Practices](#common-pitfalls-and-best-practices)
11. [Summary](#summary)

---

## Introduction

Qt Quick's scene graph is a retained-mode, GPU-accelerated rendering system. Behind every
`QQuickWindow` there is a *render loop* — an engine that coordinates when frames are produced,
how the GUI thread and (possibly) a dedicated render thread interact, and how vertical sync is
handled. Understanding the render loop is essential for:

- Writing correct, thread-safe custom scene-graph nodes (`QSGNode` subclasses).
- Implementing offscreen / render-to-texture pipelines with `QQuickRenderControl`.
- Diagnosing stuttering, tearing, or deadlocks in Qt Quick applications.

Qt ships three render loop implementations: **basic**, **threaded**, and **windows**.

---

## What Is a Render Loop?

A render loop is an internal Qt object (implementing the private
`QSGRenderLoop` interface) that owns the main event-driven cycle:

```
Poll events  →  Animate  →  Sync GUI↔SG  →  Render GPU  →  Present  →  repeat
```

It decides:

| Concern | Example decision |
|---|---|
| Threading model | Render on GUI thread vs. dedicated render thread |
| Vsync strategy | Block on swap, use timer, use platform vsync signal |
| Window multiplexing | One loop for all windows vs. one per window |
| Lifecycle hooks | When to call `synchronize()` / `render()` on `QQuickRenderControl` |

---

## The Three Render Loop Types

### basic Render Loop

The simplest implementation. Everything — event processing, animation, scene-graph sync, and
GPU rendering — happens on the **GUI thread**.

- **When Qt selects it automatically:** Software rasteriser (`QSG_RENDER_MODE=software`),
  some embedded platforms, or when the threaded loop would cause problems.
- **Vsync:** Achieved by blocking the GUI thread on `swapBuffers()`.
- **Thread safety:** No render thread; all `QSGNode` manipulation is safe from the GUI thread.
- **Drawback:** Heavy rendering blocks the event loop; UI input can feel laggy.

### threaded Render Loop

The default on most desktop platforms (Linux/xcb, macOS, Windows with OpenGL). A separate
**render thread** drives GPU work while the GUI thread remains responsive.

- **Sync barrier:** Qt inserts a mutex-based sync point where GUI → SG data is copied.
- **Vsync:** The render thread blocks on `swapBuffers()`; the GUI thread is free meanwhile.
- **Consequence for custom nodes:** All `QSGNode` modifications must happen inside
  `QQuickItem::updatePaintNode()` (called on the render thread while the GUI is blocked).

### windows Render Loop

A Windows-specific loop (used automatically with Direct3D / ANGLE on Windows) that is
conceptually similar to `basic` but uses platform-specific swap-chain timing (DXGI). It can
also run on the GUI thread but exploits Windows' `DwmFlush()` / `IDXGIOutput::WaitForVBlank`
for low-latency vsync.

- **When Qt selects it:** RHI backend is D3D11/D3D12 on Windows.
- **Threading:** GUI thread only (like `basic`), but vsync timing is superior to a simple swap
  block.

---

## Selecting a Render Loop via QSG_RENDER_LOOP

### Environment variable (runtime)

```bash
# Force the basic (single-threaded) loop
export QSG_RENDER_LOOP=basic

# Force the threaded loop
export QSG_RENDER_LOOP=threaded

# Force the windows loop (Windows only)
set QSG_RENDER_LOOP=windows

# Run the app
./myapp
```

### From code (must be set before QGuiApplication)

```cpp
#include <QGuiApplication>
#include <QQuickWindow>

int main(int argc, char *argv[])
{
    // Must be set BEFORE QGuiApplication is constructed.
    qputenv("QSG_RENDER_LOOP", "basic");

    QGuiApplication app(argc, argv);
    // ...
}
```

### Qt 6 RHI-aware selection

Qt 6 chooses the render loop after negotiating the RHI backend
(`QSG_RHI_BACKEND` env var or `QQuickWindow::setGraphicsApi()`). The mapping is roughly:

```
OpenGL  + Linux/xcb   →  threaded
OpenGL  + macOS       →  threaded
D3D11   + Windows     →  windows   (or threaded with recent Qt)
Vulkan  + Linux       →  threaded
Software              →  basic
```

You can log the selection at runtime:

```bash
export QSG_INFO=1   # Qt Quick scene-graph diagnostics
./myapp
# Output example:
# QSGContext::createRenderLoop: threaded
```

---

## Render Loop Architecture (ASCII Diagrams)

### basic loop

```
GUI Thread
┌────────────────────────────────────────────────────────────────────┐
│                                                                    │
│  ┌──────────┐   ┌───────────┐   ┌──────────┐   ┌──────────────┐    │
│  │  Events  │──▶│  Animate  │──▶│   Sync   │──▶│  Render+Swap │    │
│  │  (Qt loop│   │  (timers, │   │ GUI→SG   │   │  (blocks on  │    │
│  │   poll)  │   │  QPA vsync│   │  nodes)  │   │  swapBuffers)│    │
│  └──────────┘   └───────────┘   └──────────┘   └──────┬───────┘    │
│        ▲                                              │            │
│        └──────────────────────────────────────────────┘            │
└────────────────────────────────────────────────────────────────────┘
```

### threaded loop

```
GUI Thread                         Render Thread
┌──────────────────────────┐       ┌──────────────────────────────┐
│                          │       │                              │
│  ┌──────────┐            │       │  ┌───────────┐               │
│  │  Events  │            │       │  │  Prepare  │               │
│  │  + Anim  │            │       │  │  (upload  │               │
│  └────┬─────┘            │       │  │  textures)│               │
│       │                  │       │  └─────┬─────┘               │
│  ┌────▼─────────────┐    │  (1)  │        │                     │
│  │  updatePaintNode │◀───┼───────┼────────┘  ← GUI blocked      │
│  │  (GUI blocked,   │    │       │                              │
│  │  render thread   │    │       │  ┌─────────────────────┐     │
│  │  waiting at      │    │  (2)  │  │  Render (GPU cmds)  │     │
│  │  sync barrier)   │────┼───────▶  │  + swapBuffers      │     │
│  └──────────────────┘    │       │  │  (blocks on vsync)  │     │
│                          │       │  └─────────────────────┘     │
│  (GUI free to process    │       │                              │
│   events while render    │       │       ▲ loop back            │
│   thread draws)          │       │       │                      │
└──────────────────────────┘       └───────┴──────────────────────┘

  (1) Sync barrier: GUI thread is frozen; render thread copies QML state → SG nodes
  (2) After sync, GUI thread is released; render thread drives GPU independently
```

### windows loop

```
GUI Thread (Windows only)
┌────────────────────────────────────────────────────────────────────┐
│                                                                    │
│  ┌──────────┐   ┌──────────┐   ┌──────────┐   ┌───────────────┐    │
│  │  Events  │──▶│  Animate │──▶│   Sync   │──▶│ Render + DXGI │    │
│  │  (Win32  │   │          │   │  GUI→SG  │   │ WaitForVBlank │    │
│  │   msg lp)│   │          │   │          │   │ / DwmFlush    │    │
│  └──────────┘   └──────────┘   └──────────┘   └────────┬──────┘    │
│        ▲                                               │           │
│        └───────────────────────────────────────────────┘           │
└────────────────────────────────────────────────────────────────────┘
  Conceptually like "basic" but vsync is driven by DXGI swap-chain
  timing rather than blocking in glFinish / eglSwapBuffers.
```

### QQuickRenderControl offscreen pipeline

```
Your Application Thread(s)
┌──────────────────────────────────────────────────────────────────────┐
│                                                                      │
│  QQuickRenderControl rc;                                             │
│  QQuickWindow    win(&rc);   ← headless, no screen surface           │
│                                                                      │
│  ┌───────────┐  ┌─────────────────────────────────────────────┐      │
│  │ QML Engine│  │        Your Render Loop (custom)            │      │
│  │ loads QML │  │                                             │      │
│  └─────┬─────┘  │  rc.polishItems()  ← runs QQuickItem        │      │
│        │        │                       polish passes         │      │
│        │        │         │                                   │      │
│        │        │  rc.beginFrame()   ← RHI frame start        │      │
│        │        │         │                                   │      │
│        │        │  rc.sync()         ← GUI→SG sync            │      │
│        │        │         │           (your synchronize hook) │      │
│        │        │         │                                   │      │
│        │        │  rc.render()       ← GPU commands           │      │
│        │        │         │           (your render hook)      │      │
│        │        │         │                                   │      │
│        │        │  rc.endFrame()     ← submit & resolve       │      │
│        │        │         │           → texture / FBO ready   │      │
│        │        └─────────┼───────────────────────────────────┘      │
│                           │                                          │
│                    ┌──────▼───────┐                                  │
│                    │  Your FBO /  │  → encode to video               │
│                    │  texture     │  → display in custom window      │
│                    └──────────────┘  → send over network             │
└──────────────────────────────────────────────────────────────────────┘
```

---

## QQuickRenderControl and Offscreen Rendering

`QQuickRenderControl` (Qt Quick Controls module, `#include <QQuickRenderControl>`) lets you
drive the entire Qt Quick rendering pipeline yourself — without a visible window and without
Qt's internal render loop. This is the canonical approach for:

- Rendering Qt Quick UI into a texture / FBO used by a 3-D engine (e.g. OpenXR, Ogre, custom
  Vulkan renderer).
- Encoding Qt Quick frames to video (e.g. FFmpeg pipe).
- Server-side / headless rendering (CI screenshot testing, PDF generation).

### Key class overview

```
QQuickRenderControl
    ├── polishItems()       – run QQuickItem::updatePolish() on all dirty items
    ├── beginFrame()        – start RHI frame; must be called before sync/render
    ├── sync()              – synchronise GUI state → scene-graph nodes
    │                         (triggers QQuickItem::updatePaintNode internally)
    ├── render()            – record GPU draw commands for the current frame
    ├── endFrame()          – submit commands; texture/FBO is ready after this
    └── invalidate()        – destroy scene-graph resources
```

### synchronize() Callback

When you subclass `QQuickRenderControl` you can override `QQuickRenderControl::initialize()`
and connect to internal signals. More commonly you call `rc.sync()` yourself in your loop;
`sync()` internally calls the equivalent of the threaded loop's sync barrier:

1. Locks the scene graph.
2. Calls `QQuickItem::updatePaintNode()` on every dirty item.
3. Updates animation states.
4. Unlocks.

This is the synchronise step — it is where you must NOT touch QSG nodes from another thread.

### render() Callback

After `sync()`, call `rc.render()`. This traverses the scene graph and records draw calls into
the current RHI command buffer. Nothing is presented to a screen; instead the output goes to
the FBO / texture you set on the `QQuickWindow`.

---

## Complete Code Examples

### Example 1 – Querying the Active Render Loop

```cpp
// main.cpp
// Build: qmake / cmake with Qt6::Quick
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QDebug>

// Private Qt header — available only in Qt source builds or Qt5Compat.
// In Qt 6 the public surface is QSGRendererInterface.
#include <private/qsgcontext_p.h>   // QSGContext::createRenderLoop

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // ── Option A: read environment variable set by Qt itself ──────────────
    const QByteArray loopName = qgetenv("QSG_RENDER_LOOP");
    if (!loopName.isEmpty())
        qDebug() << "Forced render loop:" << loopName;
    else
        qDebug() << "No QSG_RENDER_LOOP override; Qt will auto-select.";

    QQmlApplicationEngine engine;
    engine.loadData("import QtQuick 2.15; Window { visible: true; width: 400; height: 300 }");

    // ── Option B: use QSGRendererInterface after window is shown ──────────
    // Grab the first root-object window
    if (!engine.rootObjects().isEmpty()) {
        if (auto *win = qobject_cast<QQuickWindow*>(engine.rootObjects().first())) {
            // QSGRendererInterface is available once the scene graph is initialised.
            QObject::connect(win, &QQuickWindow::sceneGraphInitialized, [win]() {
                QSGRendererInterface *ri = win->rendererInterface();
                qDebug() << "Graphics API:"
                         << ri->graphicsApi();   // e.g. OpenGL, Vulkan, Direct3D11 …
                // Qt does not expose the loop name via public API after Qt 5.
                // Use QSG_INFO=1 env var or check the loop from the source.
            });
        }
    }

    return app.exec();
}
```

**Run with diagnostics:**

```bash
QSG_INFO=1 QSG_RENDER_LOOP=threaded ./renderloop_demo
```

Expected console output (excerpt):

```
QSGContext::createRenderLoop: threaded
Graphics API: 3        # 3 == QSGRendererInterface::OpenGL
```

---

### Example 2 – Custom QQuickRenderControl (Offscreen)

This is the most important pattern — a self-contained offscreen renderer that grabs each
frame to a `QImage`.

```cpp
// offscreen_renderer.h
#pragma once
#include <QObject>
#include <QImage>
#include <QScopedPointer>
#include <QQuickRenderControl>
#include <QQuickWindow>
#include <QQmlEngine>
#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>

class OffscreenRenderer : public QObject
{
    Q_OBJECT
public:
    explicit OffscreenRenderer(QSize size, QObject *parent = nullptr);
    ~OffscreenRenderer() override;

    bool loadQml(const QString &qmlSource);
    QImage grabFrame();

private slots:
    void onSceneGraphInitialized();
    void onSceneGraphInvalidated();

private:
    void createFbo();
    void destroyFbo();

    QSize                              m_size;

    QScopedPointer<QOpenGLContext>     m_context;
    QScopedPointer<QOffscreenSurface>  m_surface;
    QScopedPointer<QQuickRenderControl> m_rc;
    QScopedPointer<QQuickWindow>       m_window;
    QScopedPointer<QQmlEngine>         m_engine;
    QScopedPointer<QQmlComponent>      m_component;
    QScopedPointer<QOpenGLFramebufferObject> m_fbo;
};
```

```cpp
// offscreen_renderer.cpp
#include "offscreen_renderer.h"
#include <QQmlComponent>
#include <QQuickItem>
#include <QOpenGLFunctions>
#include <QDebug>

OffscreenRenderer::OffscreenRenderer(QSize size, QObject *parent)
    : QObject(parent), m_size(size)
{
    // ── 1. OpenGL context ──────────────────────────────────────────────────
    m_context.reset(new QOpenGLContext);
    m_context->setFormat(QSurfaceFormat::defaultFormat());
    if (!m_context->create())
        qFatal("Failed to create OpenGL context");

    // ── 2. Offscreen surface (needed so the context has somewhere to be
    //       current even when no real window exists) ─────────────────────
    m_surface.reset(new QOffscreenSurface);
    m_surface->setFormat(m_context->format());
    m_surface->create();

    // ── 3. QQuickRenderControl — the heart of the offscreen renderer ──────
    m_rc.reset(new QQuickRenderControl(this));

    // ── 4. Headless QQuickWindow associated with the render control ────────
    //    Pass the render control to the window constructor.
    m_window.reset(new QQuickWindow(m_rc.get()));
    m_window->setGeometry(0, 0, m_size.width(), m_size.height());

    // ── 5. QML engine ─────────────────────────────────────────────────────
    m_engine.reset(new QQmlEngine);
    if (!m_engine->incubationController())
        m_engine->setIncubationController(m_window->incubationController());

    // ── 6. Scene-graph lifecycle signals ──────────────────────────────────
    connect(m_window.get(), &QQuickWindow::sceneGraphInitialized,
            this, &OffscreenRenderer::onSceneGraphInitialized);
    connect(m_window.get(), &QQuickWindow::sceneGraphInvalidated,
            this, &OffscreenRenderer::onSceneGraphInvalidated);
}

OffscreenRenderer::~OffscreenRenderer()
{
    m_context->makeCurrent(m_surface.get());
    m_rc->invalidate();   // Destroy scene-graph resources while context is current
    destroyFbo();
    m_context->doneCurrent();
}

bool OffscreenRenderer::loadQml(const QString &qmlSource)
{
    m_component.reset(new QQmlComponent(m_engine.get()));
    m_component->setData(qmlSource.toUtf8(), QUrl());
    if (m_component->isError()) {
        qWarning() << "QML errors:" << m_component->errors();
        return false;
    }

    QObject *rootObj = m_component->create();
    if (!rootObj) {
        qWarning() << "Failed to create QML root object";
        return false;
    }

    auto *rootItem = qobject_cast<QQuickItem*>(rootObj);
    if (!rootItem) {
        qWarning() << "Root object is not a QQuickItem";
        delete rootObj;
        return false;
    }

    rootItem->setParentItem(m_window->contentItem());
    rootItem->setSize(QSizeF(m_size));

    // ── Initialise the scene graph (creates OpenGL resources) ─────────────
    m_context->makeCurrent(m_surface.get());
    m_rc->initialize(m_context.get());   // Qt 5 API; Qt 6: initialize() is parameterless

    return true;
}

// ── Called by Qt when the scene graph is ready ────────────────────────────
void OffscreenRenderer::onSceneGraphInitialized()
{
    createFbo();
    // Tell the window to render into our FBO
    m_window->setRenderTarget(m_fbo.get());
}

void OffscreenRenderer::onSceneGraphInvalidated()
{
    destroyFbo();
}

void OffscreenRenderer::createFbo()
{
    m_fbo.reset(new QOpenGLFramebufferObject(
        m_size,
        QOpenGLFramebufferObject::CombinedDepthStencil));
}

void OffscreenRenderer::destroyFbo()
{
    m_fbo.reset();
}

// ── The main grab-frame entry point ───────────────────────────────────────
QImage OffscreenRenderer::grabFrame()
{
    m_context->makeCurrent(m_surface.get());

    // ── synchronize() step ────────────────────────────────────────────────
    // polishItems runs QQuickItem::updatePolish() — layout pass.
    m_rc->polishItems();

    // sync() triggers updatePaintNode() on every dirty item.
    // This IS the "synchronise GUI state → scene-graph" step.
    // After this call the scene-graph nodes are up to date.
    bool syncOk = m_rc->sync();
    if (!syncOk)
        qWarning() << "sync() returned false — scene may be incomplete";

    // ── render() step ─────────────────────────────────────────────────────
    // Record OpenGL draw calls into the current FBO.
    m_rc->render();

    // Ensure all GPU commands have completed before we read pixels.
    m_window->resetOpenGLState();
    QOpenGLContext::currentContext()->functions()->glFlush();

    // Grab the rendered image from the FBO.
    QImage img = m_fbo->toImage();
    m_context->doneCurrent();

    return img;
}
```

```cpp
// main.cpp  — drive the offscreen renderer
#include <QGuiApplication>
#include <QDebug>
#include "offscreen_renderer.h"

int main(int argc, char *argv[])
{
    // Required: offscreen rendering still needs a QGuiApplication.
    QGuiApplication app(argc, argv);

    const QString qml = R"(
        import QtQuick 2.15
        Rectangle {
            width: 640; height: 480
            color: "#2c3e50"
            Text {
                anchors.centerIn: parent
                text: "Offscreen Qt Quick"
                color: "white"
                font.pixelSize: 32
            }
        }
    )";

    OffscreenRenderer renderer(QSize(640, 480));
    if (!renderer.loadQml(qml)) {
        qCritical() << "Failed to load QML";
        return 1;
    }

    QImage frame = renderer.grabFrame();
    if (frame.isNull()) {
        qCritical() << "grabFrame() returned null image";
        return 1;
    }

    const QString outPath = "/tmp/offscreen_frame.png";
    if (frame.save(outPath))
        qDebug() << "Saved" << outPath;
    else
        qCritical() << "Failed to save image";

    return 0;
}
```

---

### Example 3 – Thread-Safe Scene Graph Node

When using the `threaded` loop, custom `QSGNode` subclasses must only be created/modified
inside `QQuickItem::updatePaintNode()`, which is called on the **render thread** while the
GUI thread is blocked at the sync barrier.

```cpp
// colorrect_item.h
#pragma once
#include <QQuickItem>
#include <QColor>

class ColorRectItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)
public:
    explicit ColorRectItem(QQuickItem *parent = nullptr);

    QColor color() const { return m_color; }
    void setColor(const QColor &c);

signals:
    void colorChanged();

protected:
    // Called on RENDER THREAD (threaded loop) or GUI thread (basic loop).
    // Either way, you must not call it directly — Qt calls it for you.
    QSGNode *updatePaintNode(QSGNode *oldNode,
                             UpdatePaintNodeData *) override;

private:
    QColor m_color { Qt::red };
};
```

```cpp
// colorrect_item.cpp
#include "colorrect_item.h"
#include <QSGSimpleRectNode>  // convenience node: coloured rectangle

ColorRectItem::ColorRectItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    // Without this flag Qt Quick won't call updatePaintNode at all.
    setFlag(QQuickItem::ItemHasContents, true);
}

void ColorRectItem::setColor(const QColor &c)
{
    if (m_color == c) return;
    m_color = c;
    emit colorChanged();

    // Mark this item dirty so updatePaintNode is called next frame.
    // This is the only safe thing to do from the GUI thread while
    // the render thread might be running.
    update();
}

QSGNode *ColorRectItem::updatePaintNode(QSGNode *oldNode,
                                         UpdatePaintNodeData * /*data*/)
{
    // ── We are now inside the sync barrier. ──────────────────────────────
    // The GUI thread is BLOCKED. We may freely read QQuickItem properties
    // (m_color, boundingRect(), etc.) and modify QSGNode objects.

    auto *node = static_cast<QSGSimpleRectNode *>(oldNode);
    if (!node) {
        // First call — create the node.
        // QSGSimpleRectNode is owned by the scene graph; do NOT delete it.
        node = new QSGSimpleRectNode;
    }

    node->setRect(boundingRect());
    node->setColor(m_color);

    return node;   // Return updated node back to the scene graph.
    // ── Sync barrier ends after return. GUI thread is released. ──────────
}
```

**QML usage:**

```qml
// main.qml
import QtQuick 2.15
import MyComponents 1.0   // registered via qmlRegisterType<ColorRectItem>

Window {
    width: 400; height: 300; visible: true
    ColorRectItem {
        anchors.fill: parent
        color: "steelblue"
        // Toggle colour every second — safe: goes through update() → sync barrier
        Timer {
            interval: 1000; running: true; repeat: true
            onTriggered: parent.color = (parent.color === "steelblue") ? "tomato"
                                                                        : "steelblue"
        }
    }
}
```

---

### Example 4 – Forcing a Specific Render Loop

```cpp
// force_loop.cpp
// Demonstrates three ways to influence render loop selection.
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QSGRendererInterface>

int main(int argc, char *argv[])
{
    // ── Method 1: environment variable (most portable) ────────────────────
    // This MUST be done before QGuiApplication is constructed.
    qputenv("QSG_RENDER_LOOP", "basic");

    // ── Method 2: Qt 6 — choose RHI backend, which implies loop type ──────
    // Setting the API before app construction influences loop selection.
    // (Remove Method 1 if using this.)
    //
    // QQuickWindow::setGraphicsApi(QSGRendererInterface::Software);
    // → forces "basic" loop with software rasteriser
    //
    // QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
    // → allows threaded loop (default on most platforms)

    QGuiApplication app(argc, argv);

    // ── Method 3: Qt 5 only — QSGContext::setDefaultRenderContext ─────────
    // Not available in Qt 6; use the env var or setGraphicsApi instead.

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));

    // ── Inspect what was actually chosen ──────────────────────────────────
    const auto roots = engine.rootObjects();
    if (!roots.isEmpty()) {
        if (auto *win = qobject_cast<QQuickWindow *>(roots.first())) {
            QObject::connect(win, &QQuickWindow::sceneGraphInitialized, [win]() {
                auto *ri = win->rendererInterface();
                static const QMetaEnum apiEnum =
                    QMetaEnum::fromType<QSGRendererInterface::GraphicsApi>();
                qDebug() << "Active graphics API:"
                         << apiEnum.valueToKey(ri->graphicsApi());
            });
        }
    }

    return app.exec();
}
```

---

### Example 5 – Render-to-Texture Pipeline

A Qt 6 / RHI version of `QQuickRenderControl` that renders Qt Quick into a
`QRhiTexture` and then uses it as an input in a second render pass. This is the
pattern for compositing Qt Quick UI inside a 3-D engine.

```cpp
// rhi_offscreen.h  (Qt 6, RHI-based)
#pragma once
#include <QObject>
#include <QQuickRenderControl>
#include <QQuickWindow>
#include <QQmlEngine>
#include <QRhi>
#include <QRhiTexture>
#include <QRhiRenderBuffer>
#include <QRhiTextureRenderTarget>

class RhiOffscreen : public QObject
{
    Q_OBJECT
public:
    explicit RhiOffscreen(QSize size, QObject *parent = nullptr);
    ~RhiOffscreen() override;

    void initialize();   // Call once, on render thread (or GUI thread for basic loop)
    void renderFrame();  // Call each frame; output is in m_colorTex
    QRhiTexture *outputTexture() const { return m_colorTex; }

private:
    QSize                    m_size;
    QQuickRenderControl     *m_rc     = nullptr;
    QQuickWindow            *m_win    = nullptr;
    QQmlEngine              *m_engine = nullptr;

    QRhi                    *m_rhi    = nullptr;
    QRhiTexture             *m_colorTex = nullptr;
    QRhiRenderBuffer        *m_dsBuf    = nullptr;
    QRhiTextureRenderTarget *m_rt       = nullptr;
};
```

```cpp
// rhi_offscreen.cpp  (Qt 6)
#include "rhi_offscreen.h"
#include <QRhiInitParams>      // platform-specific init, e.g. QRhiVulkanInitParams
#include <QQmlComponent>
#include <QQuickItem>
#include <QDebug>

RhiOffscreen::RhiOffscreen(QSize size, QObject *parent)
    : QObject(parent), m_size(size)
{
    m_rc     = new QQuickRenderControl(this);
    m_win    = new QQuickWindow(m_rc);
    m_engine = new QQmlEngine(this);

    m_win->setGeometry(0, 0, size.width(), size.height());

    if (!m_engine->incubationController())
        m_engine->setIncubationController(m_win->incubationController());
}

RhiOffscreen::~RhiOffscreen()
{
    // Tear down in reverse order, RHI resources first.
    delete m_rt;
    delete m_dsBuf;
    delete m_colorTex;
    m_rc->invalidate();
    delete m_rhi;
}

void RhiOffscreen::initialize()
{
    // ── Create RHI instance (Vulkan shown; swap for D3D11/Metal as needed) ─
    QRhiVulkanInitParams vkParams;
    // vkParams.inst = …; // populate with a QVulkanInstance
    m_rhi = QRhi::create(QRhi::Vulkan, &vkParams);
    if (!m_rhi) qFatal("Failed to create RHI");

    // ── Colour texture (the render target) ────────────────────────────────
    m_colorTex = m_rhi->newTexture(QRhiTexture::RGBA8,
                                   m_size,
                                   1,
                                   QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource);
    m_colorTex->create();

    // ── Depth-stencil renderbuffer ─────────────────────────────────────────
    m_dsBuf = m_rhi->newRenderBuffer(QRhiRenderBuffer::DepthStencil, m_size);
    m_dsBuf->create();

    // ── Render target ─────────────────────────────────────────────────────
    QRhiColorAttachment colorAtt(m_colorTex);
    QRhiTextureRenderTargetDescription rtDesc(colorAtt);
    rtDesc.setDepthStencilBuffer(m_dsBuf);
    m_rt = m_rhi->newTextureRenderTarget(rtDesc);
    m_rt->create();

    // ── Point the Qt Quick window at this render target ───────────────────
    QQuickRenderTarget quickRt =
        QQuickRenderTarget::fromRhiRenderTarget(m_rt);
    m_win->setRenderTarget(quickRt);

    // ── Initialise QQuickRenderControl (Qt 6: no context argument) ────────
    m_rc->initialize();
}

void RhiOffscreen::renderFrame()
{
    // ── 1. Polish ─────────────────────────────────────────────────────────
    m_rc->polishItems();

    // ── 2. Begin RHI frame ────────────────────────────────────────────────
    if (m_rc->beginFrame() != QQuickRenderControl::FrameResult::Success) {
        qWarning() << "beginFrame() failed";
        return;
    }

    // ── 3. Synchronise (GUI→SG)  ← the synchronize() step ───────────────
    //    updatePaintNode() is called on every dirty QQuickItem here.
    m_rc->sync();

    // ── 4. Render  ← the render() step ────────────────────────────────────
    //    GPU commands are recorded into the RHI command buffer.
    //    Output goes to m_colorTex via m_rt.
    m_rc->render();

    // ── 5. End frame ──────────────────────────────────────────────────────
    //    Commands are submitted; after this m_colorTex contains the frame.
    m_rc->endFrame();
}
```

---

## Synchronisation Points Deep Dive

The sync barrier is the most subtle part of the threaded render loop. Here is a precise
timeline showing what each thread does:

```
GUI Thread                         Render Thread
────────────────────────────────   ──────────────────────────────────────────
t=0   QML property changed
      → item.update() called
      → dirty flag set

t=1   Animation tick fires
      (QAnimationDriver::advance)

t=2   ┌─ requestSync() signal ───▶  wakes up, calls QSGThreadedRenderLoop
      │                              ::sync()
      │
      │  GUI thread BLOCKS           rc.polishItems() — still GUI thread safe
      │  on mutex/wait cond          ↓
      │                              ┌─ SYNC BARRIER STARTS ─────────────────
      │                              │  updatePaintNode() called for each item
      │                              │  GUI properties → SG nodes (safe copy)
      │                              │  Geometry, material, transforms updated
      │                              └─ SYNC BARRIER ENDS ───────────────────
      │
      └── GUI thread UNBLOCKED ◀───  signals GUI to continue
                                     ↓
t=3   GUI processes events           prepare() — upload pending textures
      QML bindings re-evaluate       ↓
      More items may call update()   render() — record GPU draw calls
                                     ↓
                                     swapBuffers() — blocks until vsync
                                     ↓
                                     repeat from top
```

Key rules derived from this timeline:

1. **Never write to a `QSGNode` outside `updatePaintNode()`** — doing so from the GUI thread
   while the render thread is in `render()` is a data race.
2. **Never call QML-side functions from the render thread** — the GUI thread is free during
   `render()` and is running the event loop.
3. **`Qt::DirectConnection` signals from `QQuickWindow`** (like `beforeRendering`) fire on
   the render thread — do not call GUI objects from these slots.
4. **`QSGNode` deletion** — use `oldNode != nullptr` logic in `updatePaintNode()` and return
   `nullptr` if you want to delete the subtree; let Qt manage the lifetime.

---

## Choosing the Right Render Loop

```
Are you targeting Windows with D3D11/12?
  └── Yes → "windows" loop (auto-selected; best platform vsync)
  └── No
       │
       Do you need maximum UI responsiveness under heavy GPU load?
         └── Yes → "threaded" (render doesn't block input handling)
         └── No
              │
              Are you on an embedded platform / software rasteriser?
                └── Yes → "basic" (simpler, fewer threads, easier debugging)
                └── No → "threaded" (safe default on desktop)

Offscreen / no screen at all?
  └── Yes → QQuickRenderControl (roll your own loop; works with any backend)
```

---

## Common Pitfalls and Best Practices

**Pitfall 1 — Accessing QSGNode from the wrong thread**

```cpp
// ❌ WRONG — called from a QTimer in the GUI thread while render thread
//           may be in render() — data race!
void MyItem::onTimer()
{
    m_node->setColor(Qt::blue);   // NEVER do this
}

// ✅ CORRECT — schedule via update(); Qt will call updatePaintNode at the
//             next sync barrier when it is safe.
void MyItem::onTimer()
{
    m_pendingColor = Qt::blue;
    update();   // sets dirty flag; updatePaintNode() will be called safely
}

QSGNode *MyItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleRectNode *>(old);
    if (!node) node = new QSGSimpleRectNode;
    node->setColor(m_pendingColor);   // safe — inside sync barrier
    return node;
}
```

**Pitfall 2 — Connecting to `beforeRendering` and calling QML**

```cpp
// ❌ WRONG — beforeRendering fires on the render thread (threaded loop)
connect(window, &QQuickWindow::beforeRendering, this, [this]() {
    m_engine->rootContext()->setContextProperty("x", 42);  // CRASH
}, Qt::DirectConnection);

// ✅ CORRECT — use Qt::QueuedConnection to post to GUI thread
connect(window, &QQuickWindow::afterFrameEnd, this, [this]() {
    m_engine->rootContext()->setContextProperty("x", 42);  // safe
}, Qt::QueuedConnection);
```

**Pitfall 3 — Not calling `makeCurrent` before `rc.initialize()`**

```cpp
// ❌ WRONG (OpenGL path)
m_rc->initialize(m_context.get());   // OpenGL context is not current → crash

// ✅ CORRECT
m_context->makeCurrent(m_surface.get());
m_rc->initialize(m_context.get());
```

**Pitfall 4 — Forgetting `polishItems()` before `sync()`**

```cpp
// ❌ WRONG — items with deferred layout (e.g. anchors) may be wrong
m_rc->sync();
m_rc->render();

// ✅ CORRECT
m_rc->polishItems();   // resolve layout/anchors first
m_rc->sync();
m_rc->render();
```

**Pitfall 5 — Destroying `QQuickWindow` before `rc.invalidate()`**

```cpp
// ❌ WRONG — deleting the window while SG resources still exist → OpenGL
//           objects leaked or freed without a current context
delete m_window;
delete m_rc;

// ✅ CORRECT
m_context->makeCurrent(m_surface.get());
m_rc->invalidate();     // destroys all scene-graph OpenGL resources
m_context->doneCurrent();
delete m_window;
delete m_rc;
```

---

## Summary

Qt Quick's rendering pipeline is driven by one of three **render loops**:

| Loop | Thread model | Vsync mechanism | Typical platform |
|---|---|---|---|
| **basic** | GUI thread only | `swapBuffers()` blocks | Embedded / software |
| **threaded** | GUI + render thread | Render thread blocks on swap | Desktop (Linux, macOS, Windows/GL) |
| **windows** | GUI thread only | DXGI `WaitForVBlank` | Windows D3D11/12 |

The loop is selected automatically but can be overridden at runtime with the
`QSG_RENDER_LOOP` environment variable or, in Qt 6, by calling
`QQuickWindow::setGraphicsApi()` before constructing `QGuiApplication`.

The **sync barrier** (triggered by `QQuickRenderControl::sync()` or Qt's internal
equivalent) is the critical synchronisation point: the GUI thread is frozen while
the render thread copies updated QML state into scene-graph nodes via
`QQuickItem::updatePaintNode()`. All custom node manipulation must happen here —
nowhere else.

`QQuickRenderControl` exposes the entire pipeline for **offscreen rendering** without
a visible window. Its `polishItems()` → `sync()` → `render()` sequence maps directly
to the steps inside any render loop, giving you complete control over timing and
target surface. This is the foundation for embedding Qt Quick UI into 3-D engines,
video pipelines, or headless CI test harnesses.

Key takeaways:

- Set `QSG_INFO=1` to log which loop and graphics API Qt has chosen.
- Only touch `QSGNode` objects inside `updatePaintNode()`.
- When using `QQuickRenderControl` always call `polishItems()` → `sync()` → `render()` in
  order, with the OpenGL context current (Qt 5) or after `beginFrame()` (Qt 6 RHI).
- For Qt 6 offscreen rendering prefer the RHI path (`QRhiTexture` / `QQuickRenderTarget`)
  over the raw OpenGL FBO path for portability across Vulkan, Metal, and D3D12.