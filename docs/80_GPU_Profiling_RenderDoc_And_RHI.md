# 80. GPU Profiling: RenderDoc & Qt RHI Statistics

- **Qt Rendering Stack** — ASCII architecture diagram showing where RenderDoc and the RHI stats API sit between your app, Qt's scene graph, and the GPU driver.
- **RenderDoc Integration** — how to launch your Qt app through RenderDoc, force a Vulkan/OpenGL backend via `QQuickWindow::setGraphicsApi`, and a full `RenderDocHelper` class implementing the programmatic `renderdoc_app.h` API for in-code capture triggering.
- **Inspecting Draw Calls & Shaders** — annotated ASCII Event Browser layout, a custom `QSGMaterialShader` example showing how shader uniform data maps to what you see in RenderDoc's pipeline state tabs.
- **All four QSG_VISUALIZE modes** — each with an ASCII visualisation of what you'd see on screen, plus C++ code showing how to fix the issue each mode reveals (overdraw → opacity flags, batches → `compare()` implementation, clip → stencil cost, changes → guard clauses in `markDirty`).
- **QRhi Statistics API** — the full `QRhiStats` struct annotated, a `RhiStatsDisplay` polling class, window wiring via `QSGRendererInterface::RhiResource`, and a `RhiPerfMonitor` with a Unicode sparkline for draw call history.
- **Combined Workflow** — ASCII decision tree tying all tools together, with a code snippet that fires a RenderDoc capture automatically when a stats threshold is exceeded.
- **GPU Timestamps** — a `FrameTimer` class using `QRhiQueryPool` with an ASCII frame-budget bar chart.
- **Summary** — a cohesive prose recap of when to use each tool.

---

## Table of Contents

1. [Introduction](#introduction)
2. [The Qt Rendering Stack Overview](#the-qt-rendering-stack-overview)
3. [RenderDoc Integration with Qt](#renderdoc-integration-with-qt)
   - [What is RenderDoc?](#what-is-renderdoc)
   - [Capturing Frames from a Qt Application](#capturing-frames-from-a-qt-application)
   - [Programmatic RenderDoc API in Qt](#programmatic-renderdoc-api-in-qt)
   - [Inspecting Draw Calls](#inspecting-draw-calls)
   - [Shader Invocations and Pipeline State](#shader-invocations-and-pipeline-state)
4. [QSG_VISUALIZE Modes](#qsg_visualize-modes)
   - [overdraw](#overdraw-mode)
   - [batches](#batches-mode)
   - [clip](#clip-mode)
   - [changes](#changes-mode)
5. [Qt RHI Statistics API](#qt-rhi-statistics-api)
   - [QRhiStats Structure](#qrhistats-structure)
   - [Retrieving Statistics at Runtime](#retrieving-statistics-at-runtime)
   - [Monitoring Memory and Draw Calls](#monitoring-memory-and-draw-calls)
6. [Combining RenderDoc and RHI Stats](#combining-renderdoc-and-rhi-stats)
7. [Practical Profiling Workflow](#practical-profiling-workflow)
8. [Advanced: Custom Timing with QElapsedTimer and GPU Timestamps](#advanced-custom-timing-with-qelapsedtimer-and-gpu-timestamps)
9. [Summary](#summary)

---

## Introduction

Modern Qt applications that use the Scene Graph (QML), Qt Quick 3D, or direct Qt RHI rendering
can produce complex GPU workloads. Without proper profiling tools, performance bottlenecks such
as overdraw, excessive draw calls, large texture uploads, or inefficient batching remain invisible.

This chapter covers two complementary profiling approaches:

- **RenderDoc** — an external, cross-platform GPU frame capture and analysis tool that integrates
  cleanly with Qt's RHI backends (Vulkan, D3D11/12, Metal, OpenGL).
- **Qt RHI Statistics API** — a built-in mechanism that exposes live counters for GPU memory
  allocation, pipeline cache hits, draw call counts, and texture usage from within your
  Qt application code.

Together, these tools provide both a micro-level view (individual draw calls and shader
invocations captured in RenderDoc) and a macro-level runtime view (aggregate counters via
the RHI stats API).

---

## The Qt Rendering Stack Overview

Before diving into profiling, it helps to understand where the profiling hooks sit in Qt's
rendering architecture.

```
  ┌─────────────────────────────────────────────────┐
  │              Your Qt/QML Application            │
  ├─────────────────────────────────────────────────┤
  │         Qt Quick Scene Graph (QSG)              │
  │   Batcher → Renderer → QRhi Commands            │
  ├─────────────────────────────────────────────────┤
  │              Qt RHI (Render Hardware Interface) │
  │   QRhi | QRhiBuffer | QRhiTexture | QRhiPipeline│
  ├──────────┬──────────┬──────────┬────────────────┤
  │  Vulkan  │ D3D11/12 │  Metal   │    OpenGL      │
  └──────────┴──────────┴──────────┴────────────────┘
             ↕ RenderDoc capture layer (optional)
  ┌─────────────────────────────────────────────────┐
  │              GPU Hardware / Driver              │
  └─────────────────────────────────────────────────┘
```

Qt RHI is the abstraction layer introduced in Qt 6. All QSG rendering and Qt Quick 3D
rendering flows through QRhi, which means a single RenderDoc capture works across all
supported backends.

---

## RenderDoc Integration with Qt

### What is RenderDoc?

RenderDoc is an open-source, MIT-licensed GPU frame debugger developed by Baldur Karlsson.
It supports Vulkan, D3D11, D3D12, OpenGL, and Metal. It allows you to:

- Capture a single rendered frame from any running application
- Inspect the full command buffer / draw call list
- View per-draw call input/output resources (vertex buffers, textures, render targets)
- Step through shader invocations with a software debugger
- View GPU timing, bandwidth, and utilization statistics (vendor-dependent)

RenderDoc injects itself as a layer/interceptor between your application and the GPU driver.

### Capturing Frames from a Qt Application

**Step 1 — Launch your Qt app through RenderDoc**

In the RenderDoc UI, open *File → Launch Application* and point it to your Qt executable.
For Vulkan, RenderDoc automatically inserts the validation/capture layer.

For Qt applications that use OpenGL, set the environment variable:

```bash
# Linux / macOS
export QSG_RHI_BACKEND=opengl    # or vulkan, d3d11, metal
./myQtApp

# Windows (PowerShell)
$env:QSG_RHI_BACKEND="vulkan"
.\myQtApp.exe
```

**Step 2 — Set preferred RHI backend explicitly in code**

```cpp
// main.cpp — force Vulkan so RenderDoc capture layer is active
#include <QGuiApplication>
#include <QQuickWindow>
#include <rhi/qrhi.h>

int main(int argc, char *argv[])
{
    // Tell Qt to use Vulkan as the RHI backend before QGuiApplication is created
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);

    QGuiApplication app(argc, argv);
    // ... rest of setup
    return app.exec();
}
```

**Step 3 — Capture a frame**

Press **F12** in the RenderDoc overlay, or call the programmatic API (see below).
RenderDoc saves a `.rdc` capture file that you open in the RenderDoc UI.

---

### Programmatic RenderDoc API in Qt

RenderDoc exposes a C API via `renderdoc_app.h`. You can embed it in a Qt application
to trigger captures from code — useful for automated tests or capturing a specific
problematic frame.

```cpp
// renderdoc_helper.h
#pragma once

#ifdef Q_OS_LINUX
  #include <dlfcn.h>
#endif

#include <renderdoc_app.h>   // from RenderDoc SDK
#include <QString>
#include <QDebug>

class RenderDocHelper
{
public:
    static RenderDocHelper &instance()
    {
        static RenderDocHelper s_instance;
        return s_instance;
    }

    bool isAvailable() const { return m_rdoc != nullptr; }

    // Call once at startup — tries to load the RenderDoc in-application API
    bool initialize()
    {
#ifdef Q_OS_LINUX
        void *mod = dlopen("librenderdoc.so", RTLD_NOW | RTLD_NOLOAD);
        if (!mod) {
            qDebug() << "[RenderDoc] Not injected into this process.";
            return false;
        }
        pRENDERDOC_GetAPI getApi =
            reinterpret_cast<pRENDERDOC_GetAPI>(dlsym(mod, "RENDERDOC_GetAPI"));
#elif defined(Q_OS_WIN)
        HMODULE mod = GetModuleHandleA("renderdoc.dll");
        if (!mod) {
            qDebug() << "[RenderDoc] Not injected into this process.";
            return false;
        }
        pRENDERDOC_GetAPI getApi =
            reinterpret_cast<pRENDERDOC_GetAPI>(
                GetProcAddress(mod, "RENDERDOC_GetAPI"));
#endif
        if (!getApi) return false;

        int ok = getApi(eRENDERDOC_API_Version_1_6_0,
                        reinterpret_cast<void **>(&m_rdoc));
        if (ok != 1) {
            qWarning() << "[RenderDoc] API version mismatch.";
            return false;
        }

        // Disable the default overlay so it doesn't interfere with Qt Quick UI
        m_rdoc->MaskOverlayBits(RENDERDOC_Overlay_None, RENDERDOC_Overlay_None);
        qDebug() << "[RenderDoc] Programmatic API initialised.";
        return true;
    }

    // Begin a frame capture — call before issuing GPU commands
    void startCapture()
    {
        if (m_rdoc)
            m_rdoc->StartFrameCapture(nullptr, nullptr);
    }

    // End capture — RenderDoc writes a .rdc file to the configured capture path
    void endCapture()
    {
        if (m_rdoc)
            m_rdoc->EndFrameCapture(nullptr, nullptr);
    }

    // Trigger capture of the NEXT N frames (simpler than start/end)
    void captureNextFrames(int count = 1)
    {
        if (m_rdoc)
            m_rdoc->TriggerMultiFrameCapture(static_cast<uint32_t>(count));
    }

    void setCaptureFilePath(const QString &path)
    {
        if (m_rdoc)
            m_rdoc->SetCaptureFilePathTemplate(path.toUtf8().constData());
    }

private:
    RenderDocHelper() = default;
    RENDERDOC_API_1_6_0 *m_rdoc = nullptr;
};
```

**Usage in a QQuickItem or QRhi-based renderer:**

```cpp
// In your render loop or QQuickItem::updatePaintNode, triggered by a key press:
void MyRenderer::onProfileKeyPressed()
{
    auto &rd = RenderDocHelper::instance();
    if (!rd.isAvailable()) {
        qWarning() << "RenderDoc not available — launch app via RenderDoc UI.";
        return;
    }

    rd.setCaptureFilePath("/tmp/myapp_capture");
    rd.captureNextFrames(3);   // Capture 3 consecutive frames
    qDebug() << "RenderDoc capture triggered.";
}
```

---

### Inspecting Draw Calls

Once a capture is open in the RenderDoc UI, the **Event Browser** lists every GPU command
in submission order. For a typical Qt Quick scene you will see:

```
  [Frame 1]
  ├── BeginRenderPass  (Shadow Map pass, if Qt Quick 3D)
  │   ├── DrawIndexed  mesh_0  (vertices: 2048, indices: 6144)
  │   └── DrawIndexed  mesh_1
  ├── EndRenderPass
  ├── BeginRenderPass  (Main Color pass)
  │   ├── DrawIndexed  QSGBatchRenderer::opaqueElements   [batch 0]
  │   ├── DrawIndexed  QSGBatchRenderer::opaqueElements   [batch 1]
  │   ├── DrawIndexed  QSGBatchRenderer::alphaElements    [batch 0]
  │   └── Draw         text_glyphs  (Qt text rendering)
  └── EndRenderPass
```

Each `DrawIndexed` entry can be expanded to inspect:

- **VS Input** — vertex buffer layout and attribute bindings
- **VS Output / GS Input** — post-transform positions
- **FS / PS Output** — final rendered pixels for that draw
- **Pipeline State** — bound vertex/fragment shaders, blend state, depth/stencil state
- **Bound Resources** — textures, uniform buffers, samplers

**Reading the Texture Viewer for a specific draw call:**

```
  ┌─────────────────────────────────────┐
  │  Texture Viewer — Output (RT 0)     │
  │                                     │
  │  Format : R8G8B8A8_UNORM            │
  │  Dim    : 1920 x 1080               │
  │  Mips   : 1                         │
  │                                     │
  │  ┌───────────────────────────────┐  │
  │  │  [ rendered tile fragment ]   │  │
  │  │  Pixel (320, 240):            │  │
  │  │    R=0.92  G=0.85  B=0.70     │  │
  │  │    A=1.00                     │  │
  │  └───────────────────────────────┘  │
  └─────────────────────────────────────┘
```

---

### Shader Invocations and Pipeline State

RenderDoc lets you select any pixel in the output and trace back through the shader that
produced it — including individual fragment shader invocations.

```cpp
// Example: a custom QSGMaterialShader whose GLSL you want to debug in RenderDoc
// Qt 6 uses SPIR-V or MSL through QShader; RenderDoc understands both.

class MyMaterialShader : public QSGMaterialShader
{
public:
    MyMaterialShader()
    {
        // Qt 6 loads compiled .qsb (Qt Shader Bakery) files
        setShaderFileName(VertexStage,   QLatin1String(":/shaders/mymaterial.vert.qsb"));
        setShaderFileName(FragmentStage, QLatin1String(":/shaders/mymaterial.frag.qsb"));
    }

    bool updateUniformData(RenderState &state,
                           QSGMaterial *newMaterial,
                           QSGMaterial * /*oldMaterial*/) override
    {
        auto *m = static_cast<MyMaterial *>(newMaterial);
        QByteArray *buf = state.uniformData();

        // Offset 0: MVP matrix (64 bytes)
        if (state.isMatrixDirty()) {
            const QMatrix4x4 mvp = state.combinedMatrix();
            memcpy(buf->data(), mvp.constData(), 64);
        }

        // Offset 64: custom tint color (16 bytes)
        const QVector4D tint = m->tintColor();
        memcpy(buf->data() + 64, &tint, 16);

        return true;   // uniform data changed
    }
};
```

When you capture this draw call in RenderDoc and open the shader debugger, you can
step through `mymaterial.frag` line by line for a selected pixel, watching all
interpolated varyings and uniform values.

---

## QSG_VISUALIZE Modes

Qt Quick's scene graph renderer has four built-in diagnostic visualisation modes
controlled by the `QSG_VISUALIZE` environment variable. They do not require RenderDoc
and work with any backend.

```bash
# Set before launching your Qt application:
export QSG_VISUALIZE=overdraw    # Linux/macOS
set    QSG_VISUALIZE=overdraw    # Windows CMD
$env:QSG_VISUALIZE="overdraw"   # Windows PowerShell
```

You can also toggle modes at runtime:

```cpp
// Via QQuickWindow after the window is created:
#include <QQuickWindow>
#include <private/qsgdefaultrenderer_p.h>  // internal API — use with care

QQuickWindow *w = /* your window */;
// QSG_VISUALIZE is read at renderer initialisation — changing at runtime
// requires re-creating the renderer (generally easiest via env var at launch).
qputenv("QSG_VISUALIZE", "batches");
```

---

### Overdraw Mode

`QSG_VISUALIZE=overdraw` renders each pixel brighter for every layer that drew to it,
revealing depth-sorting inefficiencies and needless background repaints.

```
  QSG_VISUALIZE=overdraw output (ASCII approximation):
  ┌────────────────────────────────────────────────────┐
  │ · · · · · · · · · · · · · · · · · · · · · · · · ·  │  ← 1 draw (dim)
  │ · · · ░░░░░░░░░░░░░░░░░░░░░░░ · · · · · · · · · ·  │
  │ · · · ░░░▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒░░░ · · · · · · · · · ·    │
  │ · · · ░░░▒▒▒▓▓▓▓▓▓▓▓▓▒▒▒░░░ · · · · · · · · · ·    │  ← 3 draws (bright)
  │ · · · ░░░▒▒▒▓▓▓████▓▓▓▒▒▒░░░ · · · · · · · · · ·   │  ← 4 draws (brightest)
  │ · · · ░░░▒▒▒▓▓▓▓▓▓▓▓▓▒▒▒░░░ · · · · · · · · · ·    │
  │ · · · ░░░▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒░░░ · · · · · · · · · ·    │
  │ · · · ░░░░░░░░░░░░░░░░░░░░░░░ · · · · · · · · · ·  │
  │ · · · · · · · · · · · · · · · · · · · · · · · · ·  │
  └────────────────────────────────────────────────────┘
  Legend: · (1x)  ░ (2x)  ▒ (3x)  ▓ (4x)  █ (5x+)
```

**How to act on overdraw data:**

```cpp
// Problem: stacked opaque Rectangle items all paint to the same pixels
// Bad QML pattern:
//   Rectangle { color: "white"; anchors.fill: parent }  // background
//   Rectangle { color: "blue";  width: 100; height: 100 }  // on top

// Fix 1: Mark opaque items so the scene graph can skip underlying draws
// In C++ custom QSGMaterial:
QSGMaterial::Flags MyMaterial::flags() const
{
    // Declaring the material opaque allows the SG renderer to cull
    // lower-priority layers automatically.
    return QSGMaterial::Blending == 0
               ? QSGMaterial::Flags{}
               : QSGMaterial::Blending;
}

// Fix 2: Use 'layer.enabled: false' in QML and avoid unnecessary clipping
// Fix 3: Set clip:false on items that don't require it (clipping = extra draw call)
```

---

### Batches Mode

`QSG_VISUALIZE=batches` colour-codes each scene graph batch with a distinct colour.
Items that share a colour are merged into a single draw call; items with unique colours
generate their own draw call.

```
  QSG_VISUALIZE=batches output (ASCII approximation):
  ┌───────────────────────────────────────────────────────┐
  │ ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓     │ Batch A
  │ ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓     │ (all text items)
  │ ░░░░░░░░░░░ ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓ ▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒       │ B / A / C
  │ ░░░░░░░░░░░ ▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓▓ ▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒▒       │
  │ ████████████████████████████████████████████████      │ Batch D (images, 1 atlas)
  │ ████████████████████████████████████████████████      │
  └───────────────────────────────────────────────────────┘
  Each unique ASCII shade = 1 separate draw call on the GPU.
  Goal: as few distinct shades as possible!
```

**Improving batch density in C++:**

```cpp
// Ensure custom QSGGeometryNode materials are batchable.
// The scene graph can only batch nodes that use compatible (same) materials.

class MyBatchableMaterial : public QSGFlatColorMaterial
{
    // QSGFlatColorMaterial is already batchable by default.
    // For custom materials, implement compare() so the SG can detect
    // whether two material instances are truly identical:
    int compare(const QSGMaterial *other) const override
    {
        const auto *o = static_cast<const MyBatchableMaterial *>(other);
        // Return 0 only if the GPU state (shader uniforms, textures) is identical.
        if (m_color != o->m_color) return m_color < o->m_color ? -1 : 1;
        if (m_texture != o->m_texture) return m_texture < o->m_texture ? -1 : 1;
        return 0;  // identical — safe to batch
    }

    QColor   m_color;
    QSGTexture *m_texture = nullptr;
};
```

**Why items break batching (and fixes):**

| Root Cause                          | Fix                                                   |
|-------------------------------------|-------------------------------------------------------|
| Different z-values (depth ordering) | Use `z:` only when necessary; flatten hierarchy       |
| `clip: true` on intermediate item   | Remove unnecessary clips                              |
| Each Image has a unique texture     | Use a texture atlas (Qt Quick Image's `atlas` prop)   |
| `smooth: true` changes sampler state| Set `smooth` consistently across similar items        |
| Custom materials with unique UBOs   | Share material instances via `QSGMaterialType`        |

---

### Clip Mode

`QSG_VISUALIZE=clip` highlights which regions of the scene are subject to scissor or
stencil clipping. Clipped regions appear with a coloured tint.

```
  QSG_VISUALIZE=clip output (ASCII approximation):
  ┌───────────────────────────────────────────────────┐
  │                                                   │  No clip
  │     ╔═══════════════════════════╗                 │
  │     ║ ░░░░░░░░░░░░░░░░░░░░░░░   ║                 │
  │     ║ ░░░ clip region 1 ░░░░░   ║                 │  clip: true
  │     ║ ░░░░░░░░░░░░░░░░░░░░░░░   ║                 │
  │     ║    ╔══════════════╗       ║                 │
  │     ║    ║ ▒▒▒▒▒▒▒▒▒▒   ║       ║                 │
  │     ║    ║ ▒ clip 2  ▒  ║       ║                 │  nested clip
  │     ║    ║ ▒▒▒▒▒▒▒▒▒▒   ║       ║                 │
  │     ║    ╚══════════════╝       ║                 │
  │     ╚═══════════════════════════╝                 │
  │                                                   │
  └───────────────────────────────────────────────────┘
  Tinted areas have clipping active.  Each nested clip level
  adds a stencil write pass — minimise nesting depth.
```

Every `clip: true` in QML costs an extra stencil render pass. Prefer parent-level
clipping over per-child clipping.

---

### Changes Mode

`QSG_VISUALIZE=changes` flashes items whenever their scene graph node is marked dirty
(i.e., re-uploaded to the GPU). This reveals unnecessary node updates that cause wasted
GPU bandwidth.

```
  QSG_VISUALIZE=changes — frame timeline (ASCII):

  Frame 1: ░░░░░░░░░░░░░ [all items flash — initial upload]
  Frame 2: · · · · · · · [nothing changes — quiet frame]
  Frame 3: · · · █████ · [animated item updates its geometry node]
  Frame 4: · · · █████ · [still animating]
  Frame 5: · · · · · · · [animation stopped]
  Frame 6: · ░░░ · · · · [unrelated property binding fires → unexpected repaint!]

  █ = expected dirty node (animated content)
  ░ = unexpected dirty node (binding loop / property churn)
```

**Diagnosing unexpected changes in C++:**

```cpp
// QSGNode subclasses must mark themselves dirty *only* when data actually changes.

void MyGeometryNode::setRadius(float r)
{
    if (qFuzzyCompare(m_radius, r))
        return;   // No change — avoid marking dirty needlessly!

    m_radius = r;
    rebuildGeometry();
    markDirty(QSGNode::DirtyGeometry);   // Only mark what changed
}

// Avoid marking DirtyMaterial when only geometry changed:
void MyGeometryNode::setColor(const QColor &c)
{
    if (m_color == c) return;
    m_color = c;
    m_material.setColor(c);
    markDirty(QSGNode::DirtyMaterial);  // NOT DirtyGeometry
}
```

---

## Qt RHI Statistics API

Qt 6.6+ exposes the `QRhiStats` struct via `QRhi::statistics()`. It provides aggregate
counters that you can poll at runtime and log, display in an overlay, or pipe into a
time-series performance dashboard.

### QRhiStats Structure

```cpp
// From <rhi/qrhi.h>  (Qt 6.6+)
struct QRhiStats
{
    // --- GPU memory ---
    qint64 totalPipelineCreationTime = 0; // ms spent compiling shaders/pipelines total
    qint64 blockCount              = 0;   // number of VkDeviceMemory / ID3D12Heap blocks
    qint64 allocCount              = 0;   // number of individual sub-allocations
    qint64 usedBytes               = 0;   // bytes in use by live resources
    qint64 unusedBytes             = 0;   // wasted bytes in allocated blocks (fragmentation)

    // --- Pipeline cache ---
    quint32 pipelineCount          = 0;   // graphics + compute pipelines created
    quint32 drawCallCount          = 0;   // draw calls submitted this frame (reset per frame)

    // --- Texture ---
    qint64 textureSizeInBytes      = 0;   // total size of live textures
    quint32 textureCount           = 0;   // number of live QRhiTexture objects
};
```

> **Note:** Not all fields are populated on every backend. Vulkan with VMA (Vulkan Memory
> Allocator) provides the richest data. OpenGL populates only a subset.

---

### Retrieving Statistics at Runtime

```cpp
// rhistatsdisplay.h
#pragma once
#include <QObject>
#include <QTimer>
#include <rhi/qrhi.h>

class RhiStatsDisplay : public QObject
{
    Q_OBJECT
public:
    explicit RhiStatsDisplay(QRhi *rhi, QObject *parent = nullptr)
        : QObject(parent), m_rhi(rhi)
    {
        // Poll statistics every second
        m_timer.setInterval(1000);
        connect(&m_timer, &QTimer::timeout, this, &RhiStatsDisplay::poll);
        m_timer.start();
    }

    void stop() { m_timer.stop(); }

signals:
    void statsUpdated(const QRhiStats &stats);

private slots:
    void poll()
    {
        if (!m_rhi) return;
        const QRhiStats s = m_rhi->statistics();
        printStats(s);
        emit statsUpdated(s);
    }

private:
    void printStats(const QRhiStats &s) const
    {
        qDebug().nospace()
            << "=== QRhiStats ==="
            << "\n  GPU memory used    : " << s.usedBytes / 1024 << " KB"
            << "\n  GPU memory wasted  : " << s.unusedBytes / 1024 << " KB"
            << "\n  Alloc blocks       : " << s.blockCount
            << "\n  Sub-allocations    : " << s.allocCount
            << "\n  Live textures      : " << s.textureCount
            << "\n  Texture memory     : " << s.textureSizeInBytes / 1024 << " KB"
            << "\n  Live pipelines     : " << s.pipelineCount
            << "\n  Draw calls (frame) : " << s.drawCallCount
            << "\n  Pipeline compile   : " << s.totalPipelineCreationTime << " ms (total)";
    }

    QRhi   *m_rhi;
    QTimer  m_timer;
};
```

**Wiring it to a QQuickWindow:**

```cpp
// In your QQuickWindow subclass or main.cpp
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <rhi/qrhi.h>
#include "rhistatsdisplay.h"

class MyWindow : public QQuickWindow
{
    Q_OBJECT
public:
    MyWindow(QWindow *parent = nullptr) : QQuickWindow(parent)
    {
        // sceneGraphInitialized fires once the RHI is set up
        connect(this, &QQuickWindow::sceneGraphInitialized,
                this, &MyWindow::onSgInitialized);
        connect(this, &QQuickWindow::sceneGraphInvalidated,
                this, &MyWindow::onSgInvalidated);
    }

private slots:
    void onSgInitialized()
    {
        // Retrieve the QRhi pointer from the scene graph's renderer interface
        QSGRendererInterface *ri = rendererInterface();
        QRhi *rhi = static_cast<QRhi *>(
            ri->getResource(this, QSGRendererInterface::RhiResource));

        if (rhi) {
            m_statsDisplay = new RhiStatsDisplay(rhi, this);
            connect(m_statsDisplay, &RhiStatsDisplay::statsUpdated,
                    this, &MyWindow::onStatsUpdated);
            qDebug() << "RHI stats monitoring started. Backend:"
                     << ri->graphicsApi();
        } else {
            qWarning() << "Could not retrieve QRhi from scene graph.";
        }
    }

    void onSgInvalidated()
    {
        if (m_statsDisplay) {
            m_statsDisplay->stop();
            delete m_statsDisplay;
            m_statsDisplay = nullptr;
        }
    }

    void onStatsUpdated(const QRhiStats &s)
    {
        // Update an in-app overlay, send to a metrics service, etc.
        setTitle(QString("GPU: %1 KB used | %2 draws | %3 textures")
                     .arg(s.usedBytes / 1024)
                     .arg(s.drawCallCount)
                     .arg(s.textureCount));
    }

private:
    RhiStatsDisplay *m_statsDisplay = nullptr;
};
```

---

### Monitoring Memory and Draw Calls

A more advanced use case is tracking stats over time and alerting when thresholds are exceeded.

```cpp
// rhiperfmonitor.h — tracks a rolling window of stats
#pragma once
#include <QObject>
#include <QQueue>
#include <rhi/qrhi.h>

struct StatsSnapshot
{
    qint64  timestamp;    // QDateTime::currentMSecsSinceEpoch()
    QRhiStats stats;
};

class RhiPerfMonitor : public QObject
{
    Q_OBJECT
public:
    struct Thresholds {
        qint64  maxUsedBytes        = 512LL * 1024 * 1024; // 512 MB
        quint32 maxDrawCallsPerFrame = 500;
        quint32 maxTextureCount      = 200;
    };

    RhiPerfMonitor(QRhi *rhi, Thresholds t = {}, QObject *parent = nullptr)
        : QObject(parent), m_rhi(rhi), m_thresholds(t) {}

    // Call once per frame, e.g. from QQuickWindow::afterRendering
    void sample()
    {
        QRhiStats s = m_rhi->statistics();
        StatsSnapshot snap{ QDateTime::currentMSecsSinceEpoch(), s };
        m_history.enqueue(snap);
        if (m_history.size() > 300)   // Keep 5 minutes at 1 sample/sec
            m_history.dequeue();

        checkThresholds(s);
    }

    // Compute average draw calls over the last N samples
    double averageDrawCalls(int n = 60) const
    {
        if (m_history.isEmpty()) return 0.0;
        int count = qMin(n, m_history.size());
        double sum = 0;
        auto it = m_history.end();
        for (int i = 0; i < count; ++i)
            sum += (--it)->stats.drawCallCount;
        return sum / count;
    }

    // Dump an ASCII sparkline of draw call history to qDebug
    void printSparkline(int width = 40) const
    {
        const QString bars = " ▁▂▃▄▅▆▇█";
        if (m_history.size() < 2) return;

        quint32 maxDC = 1;
        for (const auto &snap : m_history)
            maxDC = qMax(maxDC, snap.stats.drawCallCount);

        QString line;
        int step = qMax(1, m_history.size() / width);
        for (int i = 0; i < m_history.size(); i += step) {
            double ratio = static_cast<double>(m_history[i].stats.drawCallCount) / maxDC;
            int idx = static_cast<int>(ratio * (bars.size() - 1));
            line += bars[idx];
        }
        qDebug() << "Draw calls [" << maxDC << " max]:" << line;
    }

signals:
    void thresholdExceeded(const QString &metric, double value, double limit);

private:
    void checkThresholds(const QRhiStats &s)
    {
        if (s.usedBytes > m_thresholds.maxUsedBytes)
            emit thresholdExceeded("usedBytes",
                                   s.usedBytes, m_thresholds.maxUsedBytes);
        if (s.drawCallCount > m_thresholds.maxDrawCallsPerFrame)
            emit thresholdExceeded("drawCallCount",
                                   s.drawCallCount, m_thresholds.maxDrawCallsPerFrame);
        if (s.textureCount > m_thresholds.maxTextureCount)
            emit thresholdExceeded("textureCount",
                                   s.textureCount, m_thresholds.maxTextureCount);
    }

    QRhi       *m_rhi;
    Thresholds  m_thresholds;
    QQueue<StatsSnapshot> m_history;
};
```

---

## Combining RenderDoc and RHI Stats

RenderDoc and RHI stats address different diagnostic questions:

```
  ┌─────────────────────────────────────────────────────────────────┐
  │              GPU Profiling Decision Tree                        │
  │                                                                 │
  │  High frame time noticed?                                       │
  │       │                                                         │
  │       ▼                                                         │
  │  QRhiStats: drawCallCount high? ──YES──► RenderDoc: which       │
  │       │                                  draws are redundant?   │
  │       │ NO                                                      │
  │       ▼                                                         │
  │  QRhiStats: usedBytes growing? ──YES──► RenderDoc: texture      │
  │       │                                  viewer, check atlasing │
  │       │ NO                                                      │
  │       ▼                                                         │
  │  QSG_VISUALIZE=overdraw ─────────────► Fix stacking/z-order     │
  │       │                                                         │
  │  QSG_VISUALIZE=batches ──────────────► Consolidate materials    │
  │       │                                                         │
  │  QSG_VISUALIZE=changes ──────────────► Remove spurious dirty    │
  │                                         mark calls              │
  └─────────────────────────────────────────────────────────────────┘
```

A practical combined workflow:

```cpp
// Emit a RenderDoc capture exactly when a QRhiStats threshold fires,
// capturing the problematic frame for offline analysis:

connect(m_perfMonitor, &RhiPerfMonitor::thresholdExceeded,
        this, [this](const QString &metric, double val, double limit) {
    qWarning() << "Threshold exceeded:" << metric
               << val << ">" << limit;
    // Trigger a 2-frame RenderDoc capture centred on this spike
    RenderDocHelper::instance().captureNextFrames(2);
});
```

---

## Practical Profiling Workflow

A recommended end-to-end workflow for diagnosing a Qt Quick performance issue:

**Phase 1 — Baseline measurement**

```bash
# 1. Run with RHI stats logging enabled (no overhead)
export QSG_INFO=1              # prints scene graph batching info at startup
export QSG_RHI_BACKEND=vulkan
./myapp 2>&1 | tee baseline.log
```

**Phase 2 — Identify macro bottlenecks**

```bash
# 2. Enable overdraw visualisation
QSG_VISUALIZE=overdraw ./myapp   # look for bright hotspots

# 3. Check batching efficiency
QSG_VISUALIZE=batches ./myapp    # count distinct colours per frame

# 4. Find spurious scene graph updates
QSG_VISUALIZE=changes ./myapp    # any unexpected flashing?
```

**Phase 3 — Micro-level analysis with RenderDoc**

```bash
# 5. Launch through RenderDoc with Vulkan backend
# In RenderDoc UI: Launch → ./myapp → Capture (F12) when frame looks slow
```

Open the capture and:

1. Check **draw call count** in the Event Browser.
2. Look for redundant full-screen draws in the **Texture Viewer**.
3. Open a suspicious fragment shader → **Shader Debugger** → trace a pixel.
4. Use **Pipeline State** tab to verify depth testing and blending are correct.
5. Check **Performance Counters** (GPU vendor tools tab) for ALU / bandwidth data.

**Phase 4 — Apply fixes and regress**

```cpp
// After fixing: re-run RhiPerfMonitor and compare stats
void MyWindow::onStatsUpdated(const QRhiStats &s)
{
    const qint64 MB = 1024 * 1024;
    qDebug() << QString("Before fix: 320 draws, 280 MB | After: %1 draws, %2 MB")
                    .arg(s.drawCallCount)
                    .arg(s.usedBytes / MB);
}
```

---

## Advanced: Custom Timing with QElapsedTimer and GPU Timestamps

For CPU-side frame budget breakdown alongside RHI stats:

```cpp
// fraметimer.h — lightweight CPU + GPU frame timing
#pragma once
#include <QElapsedTimer>
#include <QDebug>
#include <rhi/qrhi.h>

class FrameTimer : public QObject
{
    Q_OBJECT
public:
    FrameTimer(QRhi *rhi, QObject *parent = nullptr)
        : QObject(parent), m_rhi(rhi)
    {}

    // Call at the start of QQuickWindow::beforeRendering
    void beginFrame()
    {
        m_cpuTimer.restart();

        // Create GPU timestamp query pool (Vulkan / D3D12 / Metal only)
        if (!m_gpuTimestamps && m_rhi->isFeatureSupported(QRhi::Timestamps)) {
            m_gpuTimestamps.reset(
                m_rhi->newQueryPool(QRhiQueryPool::Timestamp, 2));
            m_gpuTimestamps->create();
        }
    }

    // Call at QQuickWindow::afterRendering
    void endFrame()
    {
        m_lastCpuMs = m_cpuTimer.elapsed();

        // Read GPU timestamps from the previous frame (one frame latency)
        if (m_gpuTimestamps) {
            quint64 t[2];
            if (m_gpuTimestamps->lastCompletedGpuTime(&t[0], &t[1])) {
                // t[0] = start, t[1] = end, both in nanoseconds
                m_lastGpuMs = (t[1] - t[0]) / 1'000'000.0;
            }
        }

        if (m_frameIndex % 60 == 0)
            printReport();

        ++m_frameIndex;
    }

    double lastCpuMs()  const { return static_cast<double>(m_lastCpuMs); }
    double lastGpuMs()  const { return m_lastGpuMs; }

private:
    void printReport() const
    {
        qDebug() << QString("[Frame %1] CPU: %2 ms | GPU: %3 ms | Budget left: %4 ms")
                        .arg(m_frameIndex)
                        .arg(lastCpuMs(),  0, 'f', 2)
                        .arg(lastGpuMs(),  0, 'f', 2)
                        .arg(16.67 - qMax(lastCpuMs(), lastGpuMs()), 0, 'f', 2);
    }

    QRhi         *m_rhi;
    QElapsedTimer m_cpuTimer;
    qint64        m_lastCpuMs  = 0;
    double        m_lastGpuMs  = 0.0;
    quint64       m_frameIndex = 0;
    std::unique_ptr<QRhiQueryPool> m_gpuTimestamps;
};
```

**ASCII representation of a typical frame budget breakdown:**

```
  16.67 ms frame budget (60 FPS target)
  ├─[CPU] Scene graph sync & upload  ████░░░░░░░░░░░░  4.2 ms
  ├─[CPU] QRhi command recording     ██░░░░░░░░░░░░░░  2.1 ms
  ├─[GPU] Vertex + rasterise         ███░░░░░░░░░░░░░  3.5 ms
  ├─[GPU] Fragment shading           █████░░░░░░░░░░░  5.8 ms
  ├─[GPU] RenderTarget resolve       █░░░░░░░░░░░░░░░  0.9 ms
  └─[   ] Idle margin                ░░░░░░░░░░░░░░░░  0.17 ms ← too thin!
                                     ↑ target: ≥ 2 ms
```

---

## Summary

GPU profiling in Qt 6 combines several complementary tools, each suited to a different
level of analysis:

**RenderDoc** is the go-to tool for frame-level inspection. It captures the full GPU
command stream from Qt's RHI layer regardless of backend, and lets you examine individual
draw calls, step through shader invocations, and inspect every bound resource. It is
especially valuable for diagnosing incorrect rendering output alongside performance
problems. The programmatic API (`renderdoc_app.h`) allows captures to be triggered from
application code, enabling automated regression testing of GPU workloads.

**QSG_VISUALIZE modes** are zero-setup diagnostics built directly into Qt Quick's scene
graph renderer. `overdraw` reveals pixel coverage waste, `batches` shows draw call
consolidation (or the lack of it), `clip` highlights costly stencil operations, and
`changes` catches unnecessary scene graph re-uploads. These modes cost nothing to deploy
in development builds and should be the first stop when investigating QML render performance.

**The QRhi Statistics API** (`QRhi::statistics()` returning `QRhiStats`) provides
live runtime counters — GPU memory usage, fragmentation, pipeline count, draw calls per
frame, and texture inventory. Polling these counters in a `QTimer` slot and surfacing them
in an overlay or external dashboard gives continuous performance visibility without
requiring an external tool. Threshold-based alerting connected to a RenderDoc programmatic
capture provides a powerful hybrid: the stats detect *when* a regression occurs, and
RenderDoc captures *what* caused it.

Together, the recommended workflow is: use QSG_VISUALIZE to triage macro-level scene
graph inefficiencies, monitor QRhiStats at runtime to catch regressions in automated tests
or CI, and reach for RenderDoc when fine-grained per-draw-call or per-shader analysis is
required. GPU timestamps via `QRhiQueryPool` complete the picture by quantifying the
actual GPU-side frame budget consumed by Qt's rendering pipeline on the target hardware.

---

*Qt version references: Qt 6.6+ for QRhiStats; Qt 6.0+ for QRhi and QSG_VISUALIZE;
RenderDoc 1.x compatible with Qt Vulkan/D3D/OpenGL/Metal backends.*