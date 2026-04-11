# 37. Offscreen Rendering & QQuickRenderControl

**Architecture diagrams** show the contrast between a normal `QQuickWindow` flow (tied to a swap chain) and the offscreen flow where `QQuickRenderControl` intercepts the render pipeline, plus a per-frame sequence diagram showing the polish → sync → render dance.

**Core C++ code** walks through the complete setup:
- `OffscreenRenderer` class — context creation, FBO setup, QML loading, and pixel readback
- `renderToImage()` — the canonical 6-step frame loop (polish → beginFrame → sync → render → endFrame → toImage)
- `renderToTexture()` — keeping results on the GPU with context sharing

**Three full use-case implementations:**
1. **Thumbnail generator** — 2× super-sampled render then smooth downscale
2. **Video frame exporter** — frame-by-frame loop with `ManualAnimationDriver` for deterministic time control
3. **Native GL embedding** — shared context pattern for overlaying Qt Quick inside a game engine

**Thread safety** section shows the render thread architecture with mutex/wait-condition coordination.

**Qt 6 RHI section** covers the `QRhiTexture` path and backend selection (Vulkan, Metal, D3D11, OpenGL) with a comparison table.

**Pitfalls section** documents the six most common mistakes: missing `makeCurrent`, forgetting `doneCurrent`, GL's bottom-up pixel order, missing `QGuiApplication`, wrong destruction order, and async QML loading races.

> Rendering a Qt Quick scene to a texture or image without a visible window:
> use cases for video export, thumbnails, and embedded GL contexts.

---

## Table of Contents

1. [Overview](#overview)
2. [Architecture & Rendering Pipeline](#architecture--rendering-pipeline)
3. [Core Classes](#core-classes)
4. [Setting Up QQuickRenderControl](#setting-up-qquickrendercontrol)
5. [Rendering to a QOffscreenSurface](#rendering-to-a-qoffscreensurface)
6. [Grabbing Frames as QImage](#grabbing-frames-as-qimage)
7. [Rendering to an OpenGL Texture](#rendering-to-an-opengl-texture)
8. [Use Case: Thumbnail Generator](#use-case-thumbnail-generator)
9. [Use Case: Video Frame Export](#use-case-video-frame-export)
10. [Use Case: Embedding into a Native GL Context](#use-case-embedding-into-a-native-gl-context)
11. [Thread Safety & Render Thread Pattern](#thread-safety--render-thread-pattern)
12. [RHI Backend Considerations (Qt 6)](#rhi-backend-considerations-qt-6)
13. [Common Pitfalls](#common-pitfalls)
14. [Summary](#summary)

---

## Overview

Normally a `QQuickWindow` drives its own rendering loop, tied to a visible OS
window and a swap chain. **Offscreen rendering** detaches the Qt Quick scene
graph from any visible surface, letting you render frames into:

- A raw `QImage` (CPU-side pixels)
- An OpenGL / Vulkan / Metal texture (GPU-side)
- A `QRhiTexture` via the RHI abstraction (Qt 6+)

The key enabler is **`QQuickRenderControl`**, which gives the application full
control over *when* and *where* the scene graph renders, replacing the
internal render loop entirely.

### Why offscreen?

| Scenario | Need |
|---|---|
| Video export / recording | Render each frame to a buffer, encode with FFmpeg |
| Thumbnail preview | Render a QML file once, save as PNG |
| AR / Game engine | Composite Qt UI as a texture onto a 3D scene |
| Automated UI screenshots | CI screenshot testing without a display server |
| Server-side rendering | Headless Linux server, no GPU display |

---

## Architecture & Rendering Pipeline

```
 ┌──────────────────────────────────────────────────────────────────┐
 │                    Normal QQuickWindow flow                      │
 │                                                                  │
 │  QQmlEngine  ──►  QQuickWindow  ──►  [Internal Render Loop]      │
 │                        │                       │                 │
 │                   Scene Graph               Swap Chain           │
 │                        │                  (visible window)       │
 │                    SGNode tree                                   │
 └──────────────────────────────────────────────────────────────────┘

 ┌──────────────────────────────────────────────────────────────────┐
 │              Offscreen flow with QQuickRenderControl             │
 │                                                                  │
 │  QQmlEngine  ──►  QQuickWindow (no show())                       │
 │                        │                                         │
 │              QQuickRenderControl  ◄──── YOUR code drives this    │
 │                        │                                         │
 │                   Scene Graph                                    │
 │                        │                                         │
 │           ┌────────────┴─────────────┐                           │
 │           ▼                          ▼                           │
 │    QOpenGLFramebufferObject    QRhiTexture (Qt 6)                │
 │    (FBO / texture)             (cross-API texture)               │
 │           │                          │                           │
 │           ▼                          ▼                           │
 │     toImage() ──► QImage       readback ──► QImage               │
 │     or use texture ID directly in GL calls                       │
 └──────────────────────────────────────────────────────────────────┘
```

### Render Control Sequence

```
 Application                QQuickRenderControl         Scene Graph
      │                            │                         │
      │── polishItems() ──────────►│                         │
      │                            │── polish pass ─────────►│
      │◄─ (sync needed signal) ────│                         │
      │── beginFrame() ───────────►│                         │
      │── sync() ─────────────────►│── sync SG ─────────────►│
      │── render() ───────────────►│── draw to FBO/texture ─►│
      │── endFrame() ─────────────►│                         │
      │                            │                         │
      │── grab FBO / readback ─────────────────────────────► GPU
      │◄─ QImage ─────────────────────────────────────────── │
```

---

## Core Classes

### `QQuickRenderControl`

```
 QObject
  └── QQuickRenderControl
        ├── initialize()          // attach to a QOpenGLContext or QRhi
        ├── polishItems()         // run Item polish pass
        ├── beginFrame()          // start RHI frame  (Qt 6)
        ├── sync()                // sync scene graph with QML items
        ├── render()              // draw scene graph into current RT
        ├── endFrame()            // finish RHI frame (Qt 6)
        └── grabWindow()          // convenience: returns QImage
```

### `QOffscreenSurface`

A "fake" OS surface that satisfies the OpenGL context requirement without
creating a visible window. Used as the surface for `QOpenGLContext::makeCurrent`.

### `QOpenGLFramebufferObject` (Qt 5 / OpenGL path)

An FBO that owns a color texture attachment. The scene graph renders into it.

### `QRhiTexture` + `QRhiTextureRenderTarget` (Qt 6 RHI path)

Backend-agnostic equivalents. Prefer these in new Qt 6 code.

---

## Setting Up QQuickRenderControl

```cpp
// offscreenrenderer.h
#pragma once
#include <QObject>
#include <QSize>
#include <QImage>
#include <QScopedPointer>

class QQmlEngine;
class QQmlComponent;
class QQuickWindow;
class QQuickRenderControl;
class QOpenGLContext;
class QOffscreenSurface;
class QOpenGLFramebufferObject;

class OffscreenRenderer : public QObject
{
    Q_OBJECT
public:
    explicit OffscreenRenderer(const QSize &size, QObject *parent = nullptr);
    ~OffscreenRenderer();

    bool loadQml(const QUrl &url);
    QImage renderToImage();

private:
    void createContext();
    void createFbo();
    void destroyFbo();

    QSize                                  m_size;
    QScopedPointer<QQuickRenderControl>    m_renderControl;
    QScopedPointer<QQuickWindow>           m_quickWindow;
    QScopedPointer<QQmlEngine>             m_qmlEngine;
    QScopedPointer<QQmlComponent>          m_qmlComponent;
    QScopedPointer<QOpenGLContext>         m_glContext;
    QScopedPointer<QOffscreenSurface>      m_offscreenSurface;
    QScopedPointer<QOpenGLFramebufferObject> m_fbo;
};
```

```cpp
// offscreenrenderer.cpp
#include "offscreenrenderer.h"
#include <QQuickRenderControl>
#include <QQuickWindow>
#include <QQmlEngine>
#include <QQmlComponent>
#include <QQuickItem>
#include <QOpenGLContext>
#include <QOffscreenSurface>
#include <QOpenGLFramebufferObject>
#include <QOpenGLFramebufferObjectFormat>
#include <QSurfaceFormat>
#include <stdexcept>

OffscreenRenderer::OffscreenRenderer(const QSize &size, QObject *parent)
    : QObject(parent)
    , m_size(size)
    , m_renderControl(new QQuickRenderControl(this))
    // QQuickWindow takes ownership of renderControl's rendering; pass our control
    , m_quickWindow(new QQuickWindow(m_renderControl.data()))
    , m_qmlEngine(new QQmlEngine)
{
    // No visible window: do NOT call m_quickWindow->show()
    m_quickWindow->setGeometry(0, 0, size.width(), size.height());

    createContext();
    createFbo();

    // Tell the window to use our FBO as the render target
    m_quickWindow->setRenderTarget(
        QQuickRenderTarget::fromOpenGLTexture(
            m_fbo->texture(),
            m_size));
}

void OffscreenRenderer::createContext()
{
    QSurfaceFormat fmt;
    fmt.setDepthBufferSize(24);
    fmt.setStencilBufferSize(8);
    fmt.setVersion(3, 3);
    fmt.setProfile(QSurfaceFormat::CoreProfile);

    m_glContext.reset(new QOpenGLContext);
    m_glContext->setFormat(fmt);
    if (!m_glContext->create())
        throw std::runtime_error("Failed to create OpenGL context");

    m_offscreenSurface.reset(new QOffscreenSurface);
    m_offscreenSurface->setFormat(m_glContext->format());
    m_offscreenSurface->create();

    if (!m_glContext->makeCurrent(m_offscreenSurface.data()))
        throw std::runtime_error("makeCurrent failed");

    // Initialize the render control with the current GL context
    m_renderControl->initialize();
}

void OffscreenRenderer::createFbo()
{
    m_glContext->makeCurrent(m_offscreenSurface.data());

    QOpenGLFramebufferObjectFormat fboFmt;
    fboFmt.setAttachment(QOpenGLFramebufferObject::CombinedDepthStencil);
    fboFmt.setSamples(4);  // MSAA

    m_fbo.reset(new QOpenGLFramebufferObject(m_size, fboFmt));
}

void OffscreenRenderer::destroyFbo()
{
    m_glContext->makeCurrent(m_offscreenSurface.data());
    m_fbo.reset();
}

OffscreenRenderer::~OffscreenRenderer()
{
    m_glContext->makeCurrent(m_offscreenSurface.data());
    // Destroy QML objects before GL context goes away
    m_qmlComponent.reset();
    m_qmlEngine.reset();
    m_quickWindow.reset();
    m_renderControl.reset();
    destroyFbo();
    m_glContext->doneCurrent();
}
```

---

## Rendering to a QOffscreenSurface

```cpp
bool OffscreenRenderer::loadQml(const QUrl &url)
{
    m_qmlComponent.reset(new QQmlComponent(m_qmlEngine.data(), url,
                                            QQmlComponent::PreferSynchronous));
    if (m_qmlComponent->isError()) {
        qWarning() << "QML errors:" << m_qmlComponent->errors();
        return false;
    }

    QObject *rootObject = m_qmlComponent->create();
    if (!rootObject) {
        qWarning() << "Failed to create QML root object";
        return false;
    }

    auto *rootItem = qobject_cast<QQuickItem *>(rootObject);
    if (!rootItem) {
        delete rootObject;
        qWarning() << "Root must be a visual Item";
        return false;
    }

    // Parent the root item to the window's content item
    rootItem->setParentItem(m_quickWindow->contentItem());
    rootItem->setSize(QSizeF(m_size));
    return true;
}
```

---

## Grabbing Frames as QImage

```cpp
QImage OffscreenRenderer::renderToImage()
{
    m_glContext->makeCurrent(m_offscreenSurface.data());

    // 1. Polish: let items adjust their geometry / bindings
    m_renderControl->polishItems();

    // 2. Sync: propagate QML state changes into the scene graph
    m_renderControl->beginFrame();
    m_renderControl->sync();

    // 3. Render: draw the scene graph into the FBO
    m_renderControl->render();
    m_renderControl->endFrame();

    // 4. Flush GL commands and read back pixels
    m_glContext->functions()->glFlush();

    QImage result = m_fbo->toImage();          // RGBA, bottom-up from GL
    result = result.mirrored(false, true);     // Flip to top-down
    return result;
}
```

### Usage

```cpp
int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    OffscreenRenderer renderer(QSize(1920, 1080));
    renderer.loadQml(QUrl("qrc:/main.qml"));

    QImage frame = renderer.renderToImage();
    frame.save("output.png");

    return 0;
}
```

---

## Rendering to an OpenGL Texture

Instead of reading pixels back to the CPU, keep the result on the GPU as a
texture that another renderer (e.g., a game engine or 3D scene) can sample.

```cpp
// Retrieve the OpenGL texture ID after rendering
GLuint OffscreenRenderer::renderToTexture()
{
    m_glContext->makeCurrent(m_offscreenSurface.data());

    m_renderControl->polishItems();
    m_renderControl->beginFrame();
    m_renderControl->sync();
    m_renderControl->render();
    m_renderControl->endFrame();

    m_glContext->functions()->glFlush();

    // The FBO's texture handle is valid until the FBO is destroyed or resized
    return m_fbo->texture();
}

// Example: draw Qt Quick UI as a texture on a quad in another GL context
void MyGLScene::drawQtUiQuad(GLuint qtTexture)
{
    glBindTexture(GL_TEXTURE_2D, qtTexture);
    // ... draw full-screen quad or 3D surface ...
}
```

**Sharing textures between contexts** requires both contexts to share a
`QOpenGLContext::shareContext()`, set before `context->create()`.

```cpp
// Share the offscreen context with the main render context
QOpenGLContext *mainCtx = ...; // existing context
m_glContext->setShareContext(mainCtx);
m_glContext->create();
// Now textures created in mainCtx are visible in m_glContext and vice-versa
```

---

## Use Case: Thumbnail Generator

Generate PNG thumbnails from QML files in batch (e.g., for a template gallery).

```cpp
// thumbnailgenerator.h
#pragma once
#include <QString>
#include <QSize>
#include <QImage>

class ThumbnailGenerator
{
public:
    ThumbnailGenerator(const QSize &thumbSize = {320, 180});

    // Returns a thumbnail image or a null QImage on failure
    QImage generate(const QString &qmlFilePath);

private:
    QSize m_size;
};
```

```cpp
// thumbnailgenerator.cpp
#include "thumbnailgenerator.h"
#include "offscreenrenderer.h"
#include <QFileInfo>
#include <QUrl>

ThumbnailGenerator::ThumbnailGenerator(const QSize &thumbSize)
    : m_size(thumbSize) {}

QImage ThumbnailGenerator::generate(const QString &qmlFilePath)
{
    if (!QFileInfo::exists(qmlFilePath))
        return {};

    // Full-res render then scale down for quality
    const QSize renderSize = m_size * 2;  // 2x super-sample

    OffscreenRenderer renderer(renderSize);
    if (!renderer.loadQml(QUrl::fromLocalFile(qmlFilePath)))
        return {};

    QImage fullRes = renderer.renderToImage();
    // High-quality downscale
    return fullRes.scaled(m_size,
                          Qt::IgnoreAspectRatio,
                          Qt::SmoothTransformation);
}
```

```cpp
// Batch usage
ThumbnailGenerator gen({320, 180});

for (const QString &path : qmlFiles) {
    QImage thumb = gen.generate(path);
    if (!thumb.isNull()) {
        QString outPath = path + ".thumb.png";
        thumb.save(outPath);
        qDebug() << "Saved:" << outPath;
    }
}
```

---

## Use Case: Video Frame Export

Render an animated QML scene frame-by-frame and feed each frame to an encoder.

```cpp
// videoexporter.h
#pragma once
#include <QObject>
#include <QSize>

class QQuickRenderControl;
class QQuickWindow;
class QQmlEngine;
class QOpenGLContext;
class QOffscreenSurface;
class QOpenGLFramebufferObject;

class VideoExporter : public QObject
{
    Q_OBJECT
public:
    explicit VideoExporter(const QUrl &qmlUrl,
                           const QSize &resolution,
                           int fps,
                           int durationMs,
                           const QString &outputPath,
                           QObject *parent = nullptr);
    ~VideoExporter();

    void exportVideo();

signals:
    void progressChanged(int currentFrame, int totalFrames);
    void exportFinished(bool success);

private:
    QImage renderFrame(qreal timeMs);
    bool   initEncoder(const QString &outputPath);
    void   encodeFrame(const QImage &frame);
    void   finalizeEncoder();

    QSize   m_resolution;
    int     m_fps;
    int     m_durationMs;
    QString m_outputPath;

    // Offscreen Qt Quick infrastructure
    QScopedPointer<QQuickRenderControl>       m_renderControl;
    QScopedPointer<QQuickWindow>              m_quickWindow;
    QScopedPointer<QQmlEngine>               m_qmlEngine;
    QScopedPointer<QOpenGLContext>           m_glContext;
    QScopedPointer<QOffscreenSurface>        m_offscreenSurface;
    QScopedPointer<QOpenGLFramebufferObject> m_fbo;
};
```

```cpp
// Core export loop
void VideoExporter::exportVideo()
{
    if (!initEncoder(m_outputPath)) {
        emit exportFinished(false);
        return;
    }

    const int totalFrames = (m_durationMs * m_fps) / 1000;
    const qreal msPerFrame = 1000.0 / m_fps;

    for (int f = 0; f < totalFrames; ++f) {
        qreal timeMs = f * msPerFrame;

        // Advance QML animations to the exact timestamp
        m_quickWindow->setProperty("currentTimeMs", timeMs);

        QImage frame = renderFrame(timeMs);
        encodeFrame(frame);

        emit progressChanged(f + 1, totalFrames);
    }

    finalizeEncoder();
    emit exportFinished(true);
}

QImage VideoExporter::renderFrame(qreal /*timeMs*/)
{
    m_glContext->makeCurrent(m_offscreenSurface.data());

    m_renderControl->polishItems();
    m_renderControl->beginFrame();
    m_renderControl->sync();
    m_renderControl->render();
    m_renderControl->endFrame();

    m_glContext->functions()->glFlush();
    return m_fbo->toImage().mirrored(false, true);
}
```

### Controlling Animation Time

To render deterministic frames (not real-time), advance the Qt Quick animation
system manually:

```cpp
#include <QAnimationDriver>

// Custom driver that lets us set time explicitly
class ManualAnimationDriver : public QAnimationDriver
{
public:
    void advance() override { advanceAnimation(); }
    qint64 elapsed() const override { return m_elapsed; }
    void setElapsed(qint64 ms) { m_elapsed = ms; }
private:
    qint64 m_elapsed = 0;
};

// Install before the render loop starts
ManualAnimationDriver driver;
driver.install();  // Replaces the default real-time driver

// In the frame loop:
driver.setElapsed(f * msPerFrame);
driver.advance();
```

---

## Use Case: Embedding into a Native GL Context

Render Qt Quick as a layer inside an existing OpenGL application (e.g., a game).

```
 ┌─────────────────────────────────────────────────────┐
 │                   Game Render Loop                  │
 │                                                     │
 │  ┌────────────────┐      ┌──────────────────────┐   │
 │  │  3D Scene      │      │  Qt Quick UI Overlay │   │
 │  │  (game world)  │      │  (rendered offscreen)│   │
 │  └───────┬────────┘      └──────────┬───────────┘   │
 │          │                          │               │
 │          └──────────┬───────────────┘               │
 │                     ▼                               │
 │              Composited Frame                       │
 │              (fullscreen quad or UI quads)          │
 └─────────────────────────────────────────────────────┘
```

```cpp
class QtQuickOverlay
{
public:
    QtQuickOverlay(QOpenGLContext *sharedContext, const QSize &size)
    {
        // Create a context that shares resources (textures) with the game context
        m_context.reset(new QOpenGLContext);
        m_context->setShareContext(sharedContext);
        m_context->setFormat(sharedContext->format());
        m_context->create();

        m_surface.reset(new QOffscreenSurface);
        m_surface->setFormat(m_context->format());
        m_surface->create();

        m_context->makeCurrent(m_surface.data());

        m_renderControl.reset(new QQuickRenderControl);
        m_window.reset(new QQuickWindow(m_renderControl.data()));
        m_window->setGeometry(0, 0, size.width(), size.height());

        m_renderControl->initialize();

        QOpenGLFramebufferObjectFormat fmt;
        fmt.setAttachment(QOpenGLFramebufferObject::CombinedDepthStencil);
        m_fbo.reset(new QOpenGLFramebufferObject(size, fmt));

        m_window->setRenderTarget(
            QQuickRenderTarget::fromOpenGLTexture(m_fbo->texture(), size));
    }

    // Call once per game frame BEFORE drawing the UI quad
    void renderFrame()
    {
        m_context->makeCurrent(m_surface.data());

        m_renderControl->polishItems();
        m_renderControl->beginFrame();
        m_renderControl->sync();
        m_renderControl->render();
        m_renderControl->endFrame();

        // Insert a fence so the game context can safely sample the texture
        m_context->functions()->glFlush();
    }

    // The texture ID is valid in any context sharing with m_context
    GLuint textureId() const { return m_fbo->texture(); }

private:
    QScopedPointer<QOpenGLContext>              m_context;
    QScopedPointer<QOffscreenSurface>           m_surface;
    QScopedPointer<QQuickRenderControl>         m_renderControl;
    QScopedPointer<QQuickWindow>                m_window;
    QScopedPointer<QOpenGLFramebufferObject>    m_fbo;
};

// In the game render loop:
void GameRenderer::render()
{
    // 1. Update Qt Quick
    m_qtOverlay->renderFrame();

    // 2. Render 3D scene normally using the game's GL context
    gameCtx->makeCurrent(gameWindow);
    render3DScene();

    // 3. Draw Qt UI on top using the shared texture
    GLuint uiTex = m_qtOverlay->textureId();
    m_uiQuadShader->bind();
    glBindTexture(GL_TEXTURE_2D, uiTex);
    drawFullscreenQuad();

    gameWindow->swapBuffers();
}
```

---

## Thread Safety & Render Thread Pattern

For smooth, non-blocking rendering, offscreen work should happen on a dedicated
**render thread**, away from the GUI thread.

```
 ┌──────────────────────────────────────────────────────────────────┐
 │                     Thread Architecture                          │
 │                                                                  │
 │  GUI Thread                    Render Thread                     │
 │  ──────────                    ─────────────                     │
 │  QQmlEngine                    QOpenGLContext                    │
 │  QQuickWindow  ─── sync ──►    QQuickRenderControl               │
 │  User Input                    QOffscreenSurface                 │
 │  Signals/Slots                 QOpenGLFramebufferObject          │
 │                                                                  │
 │       ◄──── frame ready signal ─────                             │
 └──────────────────────────────────────────────────────────────────┘
```

```cpp
// renderthread.h
#pragma once
#include <QThread>
#include <QMutex>
#include <QWaitCondition>
#include <QImage>

class QQuickRenderControl;
class QQuickWindow;
class QOpenGLContext;
class QOffscreenSurface;
class QOpenGLFramebufferObject;

class RenderThread : public QThread
{
    Q_OBJECT
public:
    explicit RenderThread(QQuickWindow *window,
                          QQuickRenderControl *renderControl,
                          QObject *parent = nullptr);

    void requestRender();   // called from GUI thread
    void stop();

signals:
    void frameReady(QImage frame);

protected:
    void run() override;

private:
    QQuickWindow          *m_window;
    QQuickRenderControl   *m_renderControl;

    QScopedPointer<QOpenGLContext>              m_context;
    QScopedPointer<QOffscreenSurface>           m_surface;
    QScopedPointer<QOpenGLFramebufferObject>    m_fbo;

    QMutex          m_mutex;
    QWaitCondition  m_cond;
    bool            m_renderRequested = false;
    bool            m_quit            = false;
};
```

```cpp
// renderthread.cpp
#include "renderthread.h"
#include <QQuickRenderControl>
#include <QQuickWindow>
#include <QOpenGLContext>
#include <QOffscreenSurface>
#include <QOpenGLFramebufferObject>

RenderThread::RenderThread(QQuickWindow *window,
                            QQuickRenderControl *renderControl,
                            QObject *parent)
    : QThread(parent)
    , m_window(window)
    , m_renderControl(renderControl)
{}

void RenderThread::requestRender()
{
    QMutexLocker lock(&m_mutex);
    m_renderRequested = true;
    m_cond.wakeOne();
}

void RenderThread::stop()
{
    QMutexLocker lock(&m_mutex);
    m_quit = true;
    m_cond.wakeOne();
}

void RenderThread::run()
{
    // All GL work happens here, on the render thread
    m_context.reset(new QOpenGLContext);
    m_context->setFormat(QSurfaceFormat::defaultFormat());
    m_context->create();

    m_surface.reset(new QOffscreenSurface);
    m_surface->setFormat(m_context->format());
    m_surface->create();

    m_context->makeCurrent(m_surface.data());
    m_renderControl->initialize();

    QOpenGLFramebufferObjectFormat fmt;
    fmt.setAttachment(QOpenGLFramebufferObject::CombinedDepthStencil);
    const QSize size = m_window->size();
    m_fbo.reset(new QOpenGLFramebufferObject(size, fmt));

    m_window->setRenderTarget(
        QQuickRenderTarget::fromOpenGLTexture(m_fbo->texture(), size));

    while (true) {
        {
            QMutexLocker lock(&m_mutex);
            while (!m_renderRequested && !m_quit)
                m_cond.wait(&m_mutex);

            if (m_quit) break;
            m_renderRequested = false;
        }

        m_context->makeCurrent(m_surface.data());

        // Must call polishItems() and sync() from GUI thread in real apps
        // (simplified here for clarity)
        m_renderControl->polishItems();
        m_renderControl->beginFrame();
        m_renderControl->sync();
        m_renderControl->render();
        m_renderControl->endFrame();

        m_context->functions()->glFlush();
        QImage frame = m_fbo->toImage().mirrored(false, true);

        emit frameReady(frame);
    }

    m_context->doneCurrent();
}
```

> **Important:** `polishItems()` and `sync()` must coordinate carefully
> between threads. In production, polishing happens on the GUI thread, and the
> render thread is woken only *after* a successful sync. See Qt's
> `qquickrendererexample` in the Qt sources for the full mutex dance.

---

## RHI Backend Considerations (Qt 6)

Qt 6 introduced the **Rendering Hardware Interface (RHI)**, abstracting over
OpenGL, Vulkan, Metal, and Direct3D 11. `QQuickRenderControl` works with all
backends.

```cpp
// Qt 6: select RHI backend before QGuiApplication
// (or set QSG_RHI_BACKEND env var)
qputenv("QSG_RHI_BACKEND", "vulkan");  // or "opengl", "metal", "d3d11"

// Qt 6 render target setup uses QRhiTexture
#include <rhi/qrhi.h>
#include <QQuickRenderTarget>

// After QRhi and texture creation:
QRhiTexture *colorTex = rhi->newTexture(QRhiTexture::RGBA8,
                                         QSize(1920, 1080),
                                         1,
                                         QRhiTexture::RenderTarget);
colorTex->create();

QQuickRenderTarget rt =
    QQuickRenderTarget::fromRhiRenderTarget(renderTarget);
m_quickWindow->setRenderTarget(rt);
```

### Qt 6 Frame Sequence

```cpp
// Qt 6 explicit frame begin/end (replaces implicit GL flush)
m_renderControl->polishItems();
if (m_renderControl->beginFrame() == QQuickRenderControl::FrameResult::Success) {
    m_renderControl->sync();
    m_renderControl->render();
    m_renderControl->endFrame();
}
```

### Backend Comparison

```
 ┌──────────────┬────────────┬───────────┬──────────────────────────┐
 │  Backend     │  Platform  │  Texture  │  Notes                   │
 ├──────────────┼────────────┼───────────┼──────────────────────────┤
 │  OpenGL      │  All       │  GLuint   │  Simplest; Qt 5 compat   │
 │  Vulkan      │  Win/Lin   │  VkImage  │  Explicit sync required  │
 │  Metal       │  macOS/iOS │  MTLTex.. │  Best macOS perf         │
 │  Direct3D 11 │  Windows   │  ID3D11.. │  Best Windows perf       │
 └──────────────┴────────────┴───────────┴──────────────────────────┘
```

---

## Common Pitfalls

### 1. GL Context Not Current

Always call `makeCurrent` before any rendering, FBO creation, or pixel readback.

```cpp
// BAD: context not current
QImage img = m_fbo->toImage();  // garbage or crash

// GOOD:
m_glContext->makeCurrent(m_offscreenSurface.data());
QImage img = m_fbo->toImage();
```

### 2. Forgetting `doneCurrent`

Leaving a context current on a thread that then goes idle can block other
threads from acquiring it.

```cpp
m_renderControl->render();
m_renderControl->endFrame();
QImage img = m_fbo->toImage();
m_glContext->doneCurrent();  // Always release when done
```

### 3. Pixel Order: OpenGL vs Qt

OpenGL textures are bottom-up. `QOpenGLFramebufferObject::toImage()` returns
a bottom-up `QImage`. Mirror it vertically:

```cpp
QImage raw   = m_fbo->toImage();
QImage fixed = raw.mirrored(false, true);  // flip Y axis
```

### 4. Missing `QGuiApplication`

`QQuickRenderControl` requires a `QGuiApplication` (not `QCoreApplication`),
even for headless rendering, because Qt Quick needs the platform plugin.

```cpp
// On headless Linux servers, set this before QGuiApplication
qputenv("QT_QPA_PLATFORM", "offscreen");
QGuiApplication app(argc, argv);  // required
```

### 5. Destroying Objects in the Wrong Order

Scene graph objects must be destroyed *before* the GL context is destroyed.

```cpp
// Correct destruction order:
m_glContext->makeCurrent(m_surface.data());
m_qmlComponent.reset();   // 1. QML objects first
m_qmlEngine.reset();      // 2. then engine
m_quickWindow.reset();    // 3. then window (destroys SG)
m_renderControl.reset();  // 4. then render control
m_fbo.reset();            // 5. then FBO
m_glContext->doneCurrent();
m_glContext.reset();      // 6. context last
m_surface.reset();        // 7. surface after context
```

### 6. QML Loading Must Be Synchronous or Waited On

Asynchronous component loading is not finished when `create()` returns.
Use `PreferSynchronous` or wait for `statusChanged`:

```cpp
QQmlComponent component(engine, url, QQmlComponent::PreferSynchronous);
// OR
QQmlComponent component(engine, url);
if (component.isLoading()) {
    QEventLoop loop;
    QObject::connect(&component, &QQmlComponent::statusChanged,
                     &loop, &QEventLoop::quit);
    loop.exec();
}
```

---

## Summary

`QQuickRenderControl` unlocks **fully headless Qt Quick rendering** by replacing
the internal render loop with application-driven frame control. The pattern is:

```
 ┌────────────────────────────────────────────────────────────┐
 │  SETUP                                                     │
 │  1. QGuiApplication  (platform plugin required)            │
 │  2. QOpenGLContext  +  QOffscreenSurface                   │
 │  3. QQuickRenderControl  +  QQuickWindow (no show())       │
 │  4. QQmlEngine  +  QQmlComponent  ──►  root QQuickItem     │
 │  5. QOpenGLFramebufferObject  (color + depth/stencil)      │
 │  6. renderControl->initialize()                            │
 │  7. window->setRenderTarget(...)                           │
 └────────────────────────────────────────────────────────────┘
            │
            ▼
 ┌────────────────────────────────────────────────────────────┐
 │  PER-FRAME RENDER LOOP                                     │
 │  1. makeCurrent(offscreenSurface)                          │
 │  2. renderControl->polishItems()                           │
 │  3. renderControl->beginFrame()                            │
 │  4. renderControl->sync()                                  │
 │  5. renderControl->render()                                │
 │  6. renderControl->endFrame()                              │
 │  7. glFlush()                                              │
 │  8. fbo->toImage()  OR  use texture ID directly            │
 │  9. doneCurrent()                                          │
 └────────────────────────────────────────────────────────────┘
```

| Use Case | Output | Key Detail |
|---|---|---|
| Thumbnail generation | `QImage` (PNG/JPEG) | Render once; 2× super-sample for quality |
| Video export | `QImage` per frame | Use `ManualAnimationDriver` for deterministic time |
| 3D engine overlay | `GLuint` texture | Share GL context with game engine |
| CI screenshot tests | `QImage` | Set `QT_QPA_PLATFORM=offscreen` on headless CI |
| Server-side rendering | `QImage` / bytes | No display required; GPU optional via Mesa |

**Qt 6 users** should prefer the RHI path (`QRhiTexture`,
`QQuickRenderTarget::fromRhiRenderTarget`) for backend portability across
OpenGL, Vulkan, Metal, and Direct3D 11, while the OpenGL FBO path remains
the simplest starting point and retains full Qt 5 compatibility.