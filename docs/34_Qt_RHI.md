# 34. Qt RHI (Rendering Hardware Interface)

- **Architecture overview** with ASCII diagrams showing the abstraction stack over Vulkan, Metal, D3D11/12, and OpenGL
- **Backend availability matrix** per platform
- **Core classes reference table** (`QRhi`, `QRhiBuffer`, `QRhiTexture`, `QRhiCommandBuffer`, etc.)
- **Detailed C++ code examples** for:
  - Creating a `QRhi` instance (all backends, auto-selection)
  - Vertex and uniform buffers with correct alignment
  - Texture upload, mipmap generation, and render target textures
  - Shader compilation with `qsb`, loading `.qsb` files
  - Building a full `QRhiGraphicsPipeline` with vertex layout and blending
  - The per-frame `beginFrame` → `beginPass` → draw → `endPass` → `endFrame` loop
  - **Qt Quick integration** via `QSGRenderNode`, custom `QQuickItem`, and `beforeRendering()`
  - A **full self-contained spinning triangle** example
  - **Offscreen rendering** to `QImage`
  - Debugging, validation layers, Null backend for CI
- **Summary** with a concise mental model mapping RHI classes to native API equivalents


---

## Table of Contents

1. [Introduction](#introduction)
2. [Architecture Overview](#architecture-overview)
3. [Backend Abstraction Layer](#backend-abstraction-layer)
4. [Core RHI Classes](#core-rhi-classes)
5. [Creating a QRhi Instance](#creating-a-qrhi-instance)
6. [QRhiBuffer — GPU Buffers](#qrhibuffer--gpu-buffers)
7. [QRhiTexture — GPU Textures](#qrhitexture--gpu-textures)
8. [Render Passes and Pipelines](#render-passes-and-pipelines)
9. [Shader Resource Bindings](#shader-resource-bindings)
10. [Command Recording and Submission](#command-recording-and-submission)
11. [Integrating with Qt Quick's Render Loop](#integrating-with-qt-quicks-render-loop)
12. [Full Example: Triangle with QRhi](#full-example-triangle-with-qrhi)
13. [Advanced: Offscreen Rendering](#advanced-offscreen-rendering)
14. [Error Handling and Debugging](#error-handling-and-debugging)
15. [Summary](#summary)

---

## Introduction

Qt RHI (Rendering Hardware Interface) is a **portable, low-level graphics abstraction layer** introduced
in Qt 6. It provides a single, unified API that sits above platform-specific graphics APIs, allowing
developers to write rendering code once and run it on multiple backends:

- **Vulkan** (Linux, Android, Windows)
- **Metal** (macOS, iOS)
- **Direct3D 11/12** (Windows)
- **OpenGL / OpenGL ES** (cross-platform fallback)

Qt RHI is the foundation upon which Qt Quick's scene graph renderer is built in Qt 6. It is exposed
publicly (under the `rhi/` include path) so that application developers and custom Qt Quick items can
leverage it directly, without resorting to raw Vulkan or platform-specific code.

### Why Qt RHI?

```
  Traditional Approach                Qt RHI Approach
  ─────────────────────               ─────────────────────────────────
  App Code                            App Code
     │                                   │
     ├─── #ifdef Q_OS_WIN ───► D3D11     └─── QRhi ──────────────────┐
     ├─── #ifdef Q_OS_MACOS ─► Metal                                  │
     ├─── #ifdef Q_OS_LINUX ─► Vulkan    ┌──────────────────────────┐ │
     └─── fallback ──────────► OpenGL    │  QRhi Backend Selector   │◄┘
                                         ├──────────────────────────┤
  Lots of duplicated code,              │ Vulkan │ Metal │ D3D │ GL │
  #ifdef hell, no portability           └──────────────────────────┘
```

---

## Architecture Overview

```
┌────────────────────────────────────────────────────────────┐
│                     Application Layer                      │
│       (Qt Quick items, custom renderers, shaders)          │
└───────────────────────────┬────────────────────────────────┘
                            │  uses
┌───────────────────────────▼────────────────────────────────┐
│                    Qt RHI Public API                        │
│   QRhi  QRhiBuffer  QRhiTexture  QRhiRenderPassDescriptor  │
│   QRhiGraphicsPipeline  QRhiShaderStage  QRhiCommandBuffer │
│   QRhiSwapChain  QRhiResourceUpdateBatch  ...              │
└──────┬──────────┬──────────┬──────────────┬────────────────┘
       │          │          │              │
  ┌────▼───┐ ┌───▼───┐ ┌────▼──┐  ┌────────▼──────┐
  │ Vulkan │ │ Metal │ │  D3D  │  │ OpenGL / GLES │
  │Backend │ │Backend│ │Backend│  │    Backend    │
  └────────┘ └───────┘ └───────┘  └───────────────┘
       │          │          │              │
  ┌────▼───┐ ┌───▼───┐ ┌────▼──┐  ┌────────▼──────┐
  │  GPU   │ │  GPU  │ │  GPU  │  │      GPU      │
  └────────┘ └───────┘ └───────┘  └───────────────┘
```

Qt RHI follows a **deferred resource model**: resources are described and created on the CPU side,
then uploaded and used on the GPU through command buffers recorded each frame.

---

## Backend Abstraction Layer

The backend is selected at runtime (or compile-time), not at source level. The same C++ source file
compiles and links identically regardless of target platform.

```cpp
// CMakeLists.txt — link Qt RHI
find_package(Qt6 REQUIRED COMPONENTS Gui)
target_link_libraries(myapp PRIVATE Qt6::Gui)
// Note: QRhi is part of Qt6::Gui since Qt 6.6 (public API)
```

### Backend Availability Matrix

```
Backend       │ Windows │ Linux │ macOS │ iOS │ Android │ WebAssembly
──────────────┼─────────┼───────┼───────┼─────┼─────────┼────────────
Vulkan        │   ✓     │   ✓   │   –   │  –  │    ✓    │     –
Metal         │   –     │   –   │   ✓   │  ✓  │    –    │     –
D3D 11        │   ✓     │   –   │   –   │  –  │    –    │     –
D3D 12        │   ✓     │   –   │   –   │  –  │    –    │     –
OpenGL/ES     │   ✓     │   ✓   │   ✓   │  ✓  │    ✓    │     ✓
Null (test)   │   ✓     │   ✓   │   ✓   │  ✓  │    ✓    │     ✓
```

---

## Core RHI Classes

| Class | Purpose |
|---|---|
| `QRhi` | The central factory and context object |
| `QRhiBuffer` | GPU-side buffer (vertex, index, uniform) |
| `QRhiTexture` | GPU-side texture / render target texture |
| `QRhiSampler` | Texture sampling configuration |
| `QRhiRenderBuffer` | Depth/stencil buffer (not directly samplable) |
| `QRhiRenderPassDescriptor` | Describes the attachments of a render pass |
| `QRhiSwapChain` | Manages the window surface and presentation |
| `QRhiGraphicsPipeline` | The complete rasterization pipeline state |
| `QRhiComputePipeline` | Compute dispatch pipeline |
| `QRhiShaderResourceBindings` | Descriptor set / binding layout |
| `QRhiCommandBuffer` | Records render commands per frame |
| `QRhiResourceUpdateBatch` | CPU-to-GPU data upload queue |

---

## Creating a QRhi Instance

The first step in any RHI application is creating a `QRhi` object. This is the central context.

```cpp
#include <rhi/qrhi.h>

// ----- Vulkan backend -----
QRhiVulkanInitParams vulkanParams;
vulkanParams.inst = vulkanInstance;       // QVulkanInstance*
vulkanParams.window = window;             // QWindow* (optional)

QRhi *rhi = QRhi::create(QRhi::Vulkan, &vulkanParams);

// ----- Metal backend -----
QRhiMetalInitParams metalParams;
QRhi *rhi = QRhi::create(QRhi::Metal, &metalParams);

// ----- D3D11 backend -----
QRhiD3D11InitParams d3dParams;
d3dParams.enableDebugLayer = true;        // useful during development
QRhi *rhi = QRhi::create(QRhi::D3D11, &d3dParams);

// ----- OpenGL backend -----
QRhiGles2InitParams glParams;
glParams.fallbackSurface = QRhiGles2InitParams::newFallbackSurface();
glParams.window = window;
QRhi *rhi = QRhi::create(QRhi::OpenGLES2, &glParams);

// ----- Platform-agnostic auto-selection -----
QRhi *createBestRhi(QWindow *window)
{
    // Try preferred order
#if defined(Q_OS_WIN)
    QRhiD3D11InitParams p;
    p.enableDebugLayer = false;
    if (auto *r = QRhi::create(QRhi::D3D11, &p))
        return r;
#elif defined(Q_OS_MACOS) || defined(Q_OS_IOS)
    QRhiMetalInitParams p;
    if (auto *r = QRhi::create(QRhi::Metal, &p))
        return r;
#endif
    // Fallback: OpenGL
    QRhiGles2InitParams p;
    p.fallbackSurface = QRhiGles2InitParams::newFallbackSurface();
    return QRhi::create(QRhi::OpenGLES2, &p);
}
```

### QRhi Capabilities Query

```cpp
// Ask the RHI what it can do before relying on features
qDebug() << "Backend:" << rhi->backendName();
qDebug() << "Max 2D texture size:" << rhi->resourceLimit(QRhi::TextureSizeMax);
qDebug() << "Uniform buffer alignment:"
         << rhi->ubufAlignment();                    // important for UBO layout

// Feature flags
if (rhi->isFeatureSupported(QRhi::Compute))
    qDebug() << "Compute shaders supported";
if (rhi->isFeatureSupported(QRhi::WideLines))
    qDebug() << "Wide lines supported";
if (rhi->isFeatureSupported(QRhi::VertexShaderPointSize))
    qDebug() << "gl_PointSize writeable in vertex shader";
```

---

## QRhiBuffer — GPU Buffers

`QRhiBuffer` represents a buffer on the GPU. Buffers can hold vertex data, index data, or
uniform/constant data.

### Buffer Types

```
UsageFlag        │ Meaning
─────────────────┼──────────────────────────────────────────
VertexBuffer     │ Input to vertex shader (position, UV, …)
IndexBuffer      │ Triangle indices
UniformBuffer    │ Per-draw or per-frame constants (MVP matrix, etc.)
StorageBuffer    │ Read/write from compute or fragment shader
```

### Buffer Types (immutability)

```
Type         │ Meaning
─────────────┼──────────────────────────────────────────────────────
Immutable    │ Uploaded once; fastest; no CPU updates after creation
Static       │ Rarely updated; good for geometry that changes infrequently
Dynamic      │ Updated every frame (e.g., uniform buffers with MVP matrix)
```

### Creating and Uploading a Vertex Buffer

```cpp
// Define interleaved vertex layout: X, Y, R, G, B
static const float vertexData[] = {
//    X      Y      R     G     B
     0.0f,  0.5f,  1.0f, 0.0f, 0.0f,   // top    — red
    -0.5f, -0.5f,  0.0f, 1.0f, 0.0f,   // left   — green
     0.5f, -0.5f,  0.0f, 0.0f, 1.0f,   // right  — blue
};

// 1. Create the buffer object (no GPU memory yet)
QRhiBuffer *vbuf = rhi->newBuffer(
    QRhiBuffer::Immutable,
    QRhiBuffer::VertexBuffer,
    sizeof(vertexData)
);
vbuf->create();   // allocate GPU memory

// 2. Schedule the upload via a resource update batch
QRhiResourceUpdateBatch *batch = rhi->nextResourceUpdateBatch();
batch->uploadStaticBuffer(vbuf, vertexData);

// 3. Commit the batch inside a beginPass() / endPass() block (see later)
```

### Creating a Dynamic Uniform Buffer

```cpp
// Uniform buffer for a 4x4 MVP matrix (16 floats = 64 bytes)
// QRhi requires alignment — use ubufAligned() to pad correctly
const int MATRIX_SIZE = 16 * sizeof(float);         // 64 bytes
const int ubufSize    = rhi->ubufAligned(MATRIX_SIZE); // padded to HW alignment

QRhiBuffer *ubuf = rhi->newBuffer(
    QRhiBuffer::Dynamic,
    QRhiBuffer::UniformBuffer,
    ubufSize
);
ubuf->create();

// Update per frame:
QMatrix4x4 mvp;
mvp.perspective(45.0f, aspect, 0.01f, 1000.0f);
mvp.translate(0, 0, -5);
mvp.rotate(angle, 0, 1, 0);

QRhiResourceUpdateBatch *u = rhi->nextResourceUpdateBatch();
u->updateDynamicBuffer(ubuf, 0, MATRIX_SIZE, mvp.constData());
```

---

## QRhiTexture — GPU Textures

`QRhiTexture` represents an image stored on the GPU. It can be a sampled texture, a render target,
or both.

### Common Texture Formats

```
Format              │ Channels │ Bits/ch │ Use case
────────────────────┼──────────┼─────────┼───────────────────────────
RGBA8               │  4       │  8      │ Standard color texture
BGRA8               │  4       │  8      │ Swapchain native (D3D/Metal)
RGBA16F             │  4       │  16     │ HDR / bloom buffers
R8                  │  1       │  8      │ Grayscale / alpha mask
D24S8               │  2       │  24/8   │ Depth + stencil buffer
D32F                │  1       │  32     │ High-precision depth
```

### Creating and Uploading a 2D Texture

```cpp
// Load image data from a QImage
QImage img(":/textures/brickwall.png");
img = img.convertToFormat(QImage::Format_RGBA8888);

// 1. Create QRhiTexture
QRhiTexture *tex = rhi->newTexture(
    QRhiTexture::RGBA8,
    QSize(img.width(), img.height()),
    1,                                      // sample count (1 = no MSAA)
    QRhiTexture::MipMapped                  // generate mipmaps
);
tex->create();

// 2. Schedule upload
QRhiResourceUpdateBatch *u = rhi->nextResourceUpdateBatch();

QRhiTextureUploadDescription desc;
QRhiTextureUploadEntry entry(
    0, 0,   // layer=0, mipLevel=0
    QRhiTextureSubresourceUploadDescription(img)
);
desc.setEntries({ entry });
u->uploadTexture(tex, desc);
u->generateMips(tex);   // auto-generate all mip levels

// 3. Create a sampler
QRhiSampler *sampler = rhi->newSampler(
    QRhiSampler::Linear,    // mag filter
    QRhiSampler::Linear,    // min filter
    QRhiSampler::Linear,    // mip filter
    QRhiSampler::Repeat,    // address U
    QRhiSampler::Repeat     // address V
);
sampler->create();
```

### Render Target Texture (FBO-equivalent)

```cpp
// Create a texture to render into
QRhiTexture *colorTex = rhi->newTexture(
    QRhiTexture::RGBA8,
    QSize(1024, 1024),
    1,
    QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource
);
colorTex->create();

// Depth buffer for the render target
QRhiRenderBuffer *depthBuf = rhi->newRenderBuffer(
    QRhiRenderBuffer::DepthStencil,
    QSize(1024, 1024),
    1
);
depthBuf->create();

// Create the render target
QRhiTextureRenderTargetDescription rtDesc;
rtDesc.setColorAttachments({ QRhiColorAttachment(colorTex) });
rtDesc.setDepthStencilBuffer(depthBuf);

QRhiTextureRenderTarget *rt = rhi->newTextureRenderTarget(rtDesc);
QRhiRenderPassDescriptor *rpDesc = rt->newCompatibleRenderPassDescriptor();
rt->setRenderPassDescriptor(rpDesc);
rt->create();
```

---

## Render Passes and Pipelines

A **render pass** describes what color/depth attachments are being rendered into. A **pipeline** is
the full GPU state machine: shaders, vertex layout, blending, depth test, etc.

### Shader Compilation

Qt RHI uses `QShader` — a container that holds the shader bytecode/source for all backends at once.
Shaders are compiled offline using the `qsb` tool (Qt Shader Baker):

```bash
# Compile a GLSL vertex shader to .qsb (all backends)
qsb --glsl "100 es,120,150" --hlsl 50 --msl 12 -o color.vert.qsb color.vert
qsb --glsl "100 es,120,150" --hlsl 50 --msl 12 -o color.frag.qsb color.frag
```

Example GLSL vertex shader (`color.vert`):
```glsl
#version 440

layout(location = 0) in vec2 position;
layout(location = 1) in vec3 color;

layout(std140, binding = 0) uniform buf {
    mat4 mvp;
} ubuf;

layout(location = 0) out vec3 vColor;

void main()
{
    gl_Position = ubuf.mvp * vec4(position, 0.0, 1.0);
    vColor = color;
}
```

Example GLSL fragment shader (`color.frag`):
```glsl
#version 440

layout(location = 0) in  vec3 vColor;
layout(location = 0) out vec4 fragColor;

void main()
{
    fragColor = vec4(vColor, 1.0);
}
```

### Loading QShader at Runtime

```cpp
static QShader loadShader(const QString &name)
{
    QFile f(name);
    if (!f.open(QIODevice::ReadOnly))
        qFatal("Cannot open shader: %s", qPrintable(name));
    return QShader::fromSerialized(f.readAll());
}

QShader vs = loadShader(":/shaders/color.vert.qsb");
QShader fs = loadShader(":/shaders/color.frag.qsb");
```

### Building a Graphics Pipeline

```cpp
// 1. Describe the vertex input layout
QRhiVertexInputLayout inputLayout;
inputLayout.setBindings({
    { 5 * sizeof(float) }   // stride: 5 floats per vertex (X,Y,R,G,B)
});
inputLayout.setAttributes({
    { 0, 0, QRhiVertexInputAttribute::Float2, 0 },               // location 0: position (offset 0)
    { 0, 1, QRhiVertexInputAttribute::Float3, 2 * sizeof(float)} // location 1: color   (offset 8)
});

// 2. Shader resource bindings (uniform buffer at binding 0)
QRhiShaderResourceBindings *srb = rhi->newShaderResourceBindings();
srb->setBindings({
    QRhiShaderResourceBinding::uniformBuffer(
        0,                                           // binding number
        QRhiShaderResourceBinding::VertexStage,      // visible to vertex shader
        ubuf                                         // QRhiBuffer*
    )
});
srb->create();

// 3. Create the pipeline
QRhiGraphicsPipeline *ps = rhi->newGraphicsPipeline();

ps->setShaderStages({
    { QRhiShaderStage::Vertex,   vs },
    { QRhiShaderStage::Fragment, fs }
});
ps->setVertexInputLayout(inputLayout);
ps->setShaderResourceBindings(srb);
ps->setRenderPassDescriptor(rpDesc);  // from swapchain or render target

// Optional state:
ps->setDepthTest(true);
ps->setDepthWrite(true);
ps->setCullMode(QRhiGraphicsPipeline::Back);
ps->setFrontFace(QRhiGraphicsPipeline::CCW);

// Blending (alpha transparency)
QRhiGraphicsPipeline::TargetBlend blend;
blend.enable = true;
blend.srcColor = QRhiGraphicsPipeline::SrcAlpha;
blend.dstColor = QRhiGraphicsPipeline::OneMinusSrcAlpha;
ps->setTargetBlends({ blend });

ps->create();   // compile / link on the GPU driver side
```

---

## Shader Resource Bindings

`QRhiShaderResourceBindings` is the RHI equivalent of Vulkan descriptor sets or HLSL register bindings.

```
Binding   │ Resource type       │ Shader stage
──────────┼─────────────────────┼─────────────────────────────────
0         │ Uniform buffer      │ Vertex (MVP matrix)
1         │ Combined img+sampler│ Fragment (diffuse texture)
2         │ Combined img+sampler│ Fragment (normal map)
3         │ Storage buffer      │ Compute (particle positions)
```

```cpp
QRhiShaderResourceBindings *srb = rhi->newShaderResourceBindings();
srb->setBindings({
    // Binding 0: MVP matrix (vertex stage)
    QRhiShaderResourceBinding::uniformBuffer(
        0,
        QRhiShaderResourceBinding::VertexStage,
        ubuf, 0, sizeof(float) * 16
    ),
    // Binding 1: diffuse texture (fragment stage)
    QRhiShaderResourceBinding::sampledTexture(
        1,
        QRhiShaderResourceBinding::FragmentStage,
        diffuseTex, diffuseSampler
    ),
    // Binding 2: normal map (fragment stage)
    QRhiShaderResourceBinding::sampledTexture(
        2,
        QRhiShaderResourceBinding::FragmentStage,
        normalTex, normalSampler
    )
});
srb->create();
```

---

## Command Recording and Submission

Rendering in Qt RHI follows a **record / submit** model. Commands are recorded into a
`QRhiCommandBuffer` and the RHI translates them to the native API on submission.

```
Per-frame flow:
┌──────────────────────────────────────────────────────────────────────┐
│  beginFrame(swapChain)                                               │
│    │                                                                 │
│    ├─ nextResourceUpdateBatch()  ─► upload VBOs, update UBOs         │
│    │                                                                 │
│    ├─ beginPass(rt, clearColor, clearDepth, resourceUpdateBatch)     │
│    │    │                                                            │
│    │    ├─ setGraphicsPipeline(ps)                                   │
│    │    ├─ setViewport(...)                                          │
│    │    ├─ setShaderResources(srb)                                   │
│    │    ├─ setVertexInput(vbuf, ibuf)                                │
│    │    └─ draw(vertexCount) / drawIndexed(indexCount)               │
│    │                                                                 │
│    ├─ endPass()                                                      │
│    │                                                                 │
│  endFrame(swapChain)   ─► present to screen                          │
└──────────────────────────────────────────────────────────────────────┘
```

### Frame Rendering Code

```cpp
void renderFrame()
{
    // 1. Begin frame — acquire swapchain image
    QRhi::FrameOpResult result = rhi->beginFrame(swapChain);
    if (result == QRhi::FrameOpSwapChainOutOfDate) {
        resizeSwapChain();
        return;
    }
    if (result != QRhi::FrameOpSuccess)
        return;

    QRhiCommandBuffer *cb = swapChain->currentFrameCommandBuffer();
    QRhiRenderTarget  *rt = swapChain->currentFrameRenderTarget();

    // 2. CPU → GPU uploads
    QRhiResourceUpdateBatch *u = rhi->nextResourceUpdateBatch();
    // update MVP matrix
    QMatrix4x4 mvp = camera.projectionMatrix() * camera.viewMatrix() * modelMatrix;
    u->updateDynamicBuffer(ubuf, 0, 64, mvp.constData());

    // 3. Begin render pass
    const QColor clearColor = QColor::fromRgbF(0.1f, 0.1f, 0.1f, 1.0f);
    const QRhiDepthStencilClearValue clearDS(1.0f, 0);

    cb->beginPass(rt, clearColor, clearDS, u);

    // 4. Record draw commands
    cb->setGraphicsPipeline(pipeline);

    const QSize outputSize = swapChain->currentPixelSize();
    cb->setViewport(QRhiViewport(0, 0, outputSize.width(), outputSize.height()));

    cb->setShaderResources(srb);

    const QRhiCommandBuffer::VertexInput vbufBinding(vertexBuffer, 0);
    cb->setVertexInput(0, 1, &vbufBinding);

    cb->draw(3);   // draw 3 vertices = 1 triangle

    // 5. End pass and present
    cb->endPass();
    rhi->endFrame(swapChain);
}
```

---

## Integrating with Qt Quick's Render Loop

Qt Quick uses QRhi internally for all scene graph rendering. Custom `QQuickItem` subclasses can
participate in this render loop via `QSGRenderNode` or `QQuickWindow::beforeRendering()` signal.

### Approach 1: QSGRenderNode (recommended)

```cpp
// Custom scene graph node that issues its own QRhi draw calls
class MyRenderNode : public QSGRenderNode
{
public:
    // Called from the render thread with a valid QRhi
    void render(const RenderState *state) override
    {
        QRhi *rhi = state->rhi();  // NOT owned, do not destroy

        if (!m_pipeline) {
            // Lazily initialize pipeline using rhi
            initializePipeline(rhi, compatibleRenderPassDescriptor());
        }

        QRhiCommandBuffer *cb = commandBuffer();  // provided by Qt Quick

        // Record draw commands — Qt Quick manages beginPass/endPass
        cb->setGraphicsPipeline(m_pipeline);
        cb->setViewport(/* ... */);
        cb->setShaderResources(m_srb);

        const QRhiCommandBuffer::VertexInput vb(m_vbuf, 0);
        cb->setVertexInput(0, 1, &vb);
        cb->draw(3);
    }

    void releaseResources() override
    {
        // Release all RHI resources
        delete m_pipeline;  m_pipeline = nullptr;
        delete m_srb;       m_srb       = nullptr;
        delete m_vbuf;      m_vbuf      = nullptr;
    }

    StateFlags changedStates() const override
    {
        // Tell Qt Quick which GPU state we change
        return ViewportState | ScissorState;
    }

private:
    QRhiGraphicsPipeline        *m_pipeline = nullptr;
    QRhiShaderResourceBindings  *m_srb      = nullptr;
    QRhiBuffer                  *m_vbuf     = nullptr;

    void initializePipeline(QRhi *rhi, QRhiRenderPassDescriptor *rpDesc)
    {
        m_vbuf = rhi->newBuffer(QRhiBuffer::Immutable,
                                QRhiBuffer::VertexBuffer, sizeof(s_vertData));
        m_vbuf->create();
        // ... create pipeline, srb, upload vertex data ...
    }
};
```

### Approach 2: Custom QQuickItem with RHI

```cpp
class RhiItem : public QQuickItem
{
    Q_OBJECT
public:
    RhiItem(QQuickItem *parent = nullptr) : QQuickItem(parent)
    {
        setFlag(ItemHasContents, true);
    }

    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *) override
    {
        MyRenderNode *node = static_cast<MyRenderNode *>(oldNode);
        if (!node)
            node = new MyRenderNode;

        // Pass updated properties to the render node
        node->setRect(boundingRect());
        node->markDirty(QSGNode::DirtyMaterial);
        return node;
    }
};
```

### Approach 3: QQuickWindow::beforeRendering()

```cpp
// In your QQuickItem or top-level class:
connect(window(), &QQuickWindow::beforeRendering,
        this,     &MyItem::render, Qt::DirectConnection);
// Qt::DirectConnection is CRITICAL — must be called from render thread

void MyItem::render()
{
    QRhi *rhi = window()->rhi();  // Qt 6.6+
    if (!rhi) return;

    // rhi is valid, currently inside a frame
    // Use window()->beginExternalCommands() / endExternalCommands()
    // if mixing with native API calls
    window()->beginExternalCommands();
    // ... issue native Vulkan/Metal/D3D commands directly ...
    window()->endExternalCommands();
}
```

### Qt Quick Render Loop Architecture

```
Main Thread                     Render Thread
────────────────────────────    ────────────────────────────────────────
QQuickItem::update()            QRhi::beginFrame(swapChain)
QQuickItem::updatePaintNode()     │
  └─ returns QSGNode tree         QSGRenderer::render()
                                    ├─ traverse QSGNode tree
                                    ├─ batch draw calls
                                    ├─ cb->beginPass(...)
                                    ├─ cb->setGraphicsPipeline(...)
                                    │     QSGRenderNode::render()  ◄── your code
                                    └─ cb->endPass()
                                  QRhi::endFrame(swapChain)  → present
```

---

## Full Example: Triangle with QRhi

Below is a self-contained window that renders a colored triangle using QRhi with whichever
backend is available.

```cpp
// RhiWindow.h
#pragma once
#include <QWindow>
#include <rhi/qrhi.h>

class RhiWindow : public QWindow
{
public:
    explicit RhiWindow(QRhi::Implementation backend);
    ~RhiWindow() override;

protected:
    void exposeEvent(QExposeEvent *) override;
    void resizeEvent(QResizeEvent *) override;

private:
    void init();
    void render();
    void cleanup();
    void ensureSwapChain();

    QRhi::Implementation        m_backend;
    std::unique_ptr<QRhi>       m_rhi;
    QRhiSwapChain              *m_sc       = nullptr;
    QRhiRenderPassDescriptor   *m_rpDesc   = nullptr;
    QRhiBuffer                 *m_vbuf     = nullptr;
    QRhiBuffer                 *m_ubuf     = nullptr;
    QRhiShaderResourceBindings *m_srb      = nullptr;
    QRhiGraphicsPipeline       *m_ps       = nullptr;
    bool                        m_hasSwapChain = false;
    float                       m_rotation = 0.0f;
};
```

```cpp
// RhiWindow.cpp
#include "RhiWindow.h"
#include <QFile>
#include <QMatrix4x4>
#include <QPlatformSurfaceEvent>

// Interleaved: X Y R G B
static const float s_verts[] = {
     0.0f,  0.5f,  1.0f, 0.0f, 0.0f,
    -0.5f, -0.5f,  0.0f, 1.0f, 0.0f,
     0.5f, -0.5f,  0.0f, 0.0f, 1.0f,
};

static QShader loadShader(const char *path)
{
    QFile f(path);
    Q_ASSERT(f.open(QIODevice::ReadOnly));
    return QShader::fromSerialized(f.readAll());
}

RhiWindow::RhiWindow(QRhi::Implementation backend)
    : m_backend(backend)
{
    switch (backend) {
    case QRhi::Vulkan:  setSurfaceType(VulkanSurface);      break;
    case QRhi::Metal:   setSurfaceType(MetalSurface);       break;
    case QRhi::D3D11:   setSurfaceType(Direct3DSurface);    break;
    default:            setSurfaceType(OpenGLSurface);      break;
    }
}

RhiWindow::~RhiWindow() { cleanup(); }

void RhiWindow::exposeEvent(QExposeEvent *)
{
    if (isExposed() && !m_rhi) {
        init();
        ensureSwapChain();
    }
    if (isExposed() && m_hasSwapChain)
        render();
}

void RhiWindow::resizeEvent(QResizeEvent *)
{
    if (m_hasSwapChain) {
        m_sc->setWindow(this);
        m_sc->createOrResize();
    }
}

void RhiWindow::init()
{
    // Create QRhi
    if (m_backend == QRhi::Vulkan) {
        QRhiVulkanInitParams p;
        p.inst = vulkanInstance();
        p.window = this;
        m_rhi.reset(QRhi::create(QRhi::Vulkan, &p));
    } else {
        QRhiGles2InitParams p;
        p.fallbackSurface = QRhiGles2InitParams::newFallbackSurface();
        p.window = this;
        m_rhi.reset(QRhi::create(QRhi::OpenGLES2, &p));
    }

    // Vertex buffer
    m_vbuf = m_rhi->newBuffer(QRhiBuffer::Immutable,
                               QRhiBuffer::VertexBuffer, sizeof(s_verts));
    m_vbuf->create();

    // Uniform buffer: one mat4
    m_ubuf = m_rhi->newBuffer(QRhiBuffer::Dynamic,
                               QRhiBuffer::UniformBuffer,
                               m_rhi->ubufAligned(64));
    m_ubuf->create();

    // Upload vertex data
    QRhiResourceUpdateBatch *u = m_rhi->nextResourceUpdateBatch();
    u->uploadStaticBuffer(m_vbuf, s_verts);
    // (committed below in first render pass)

    // Shader resource bindings
    m_srb = m_rhi->newShaderResourceBindings();
    m_srb->setBindings({
        QRhiShaderResourceBinding::uniformBuffer(
            0,
            QRhiShaderResourceBinding::VertexStage,
            m_ubuf)
    });
    m_srb->create();
}

void RhiWindow::ensureSwapChain()
{
    if (!m_sc) {
        m_sc = m_rhi->newSwapChain();
        m_sc->setWindow(this);

        QRhiRenderBuffer *ds = m_rhi->newRenderBuffer(
            QRhiRenderBuffer::DepthStencil,
            QSize(), 1,
            QRhiRenderBuffer::UsedWithSwapChainOnly);
        m_sc->setDepthStencil(ds);
        m_rpDesc = m_sc->newCompatibleRenderPassDescriptor();
        m_sc->setRenderPassDescriptor(m_rpDesc);
    }
    m_hasSwapChain = m_sc->createOrResize();

    if (!m_ps) {
        QRhiVertexInputLayout layout;
        layout.setBindings({ { 5 * sizeof(float) } });
        layout.setAttributes({
            { 0, 0, QRhiVertexInputAttribute::Float2, 0 },
            { 0, 1, QRhiVertexInputAttribute::Float3, 2 * sizeof(float) }
        });

        m_ps = m_rhi->newGraphicsPipeline();
        m_ps->setShaderStages({
            { QRhiShaderStage::Vertex,   loadShader(":/shaders/color.vert.qsb") },
            { QRhiShaderStage::Fragment, loadShader(":/shaders/color.frag.qsb") }
        });
        m_ps->setVertexInputLayout(layout);
        m_ps->setShaderResourceBindings(m_srb);
        m_ps->setRenderPassDescriptor(m_rpDesc);
        m_ps->create();
    }
}

void RhiWindow::render()
{
    if (!m_hasSwapChain)
        return;

    QRhi::FrameOpResult r = m_rhi->beginFrame(m_sc);
    if (r == QRhi::FrameOpSwapChainOutOfDate) {
        m_sc->createOrResize();
        r = m_rhi->beginFrame(m_sc);
    }
    if (r != QRhi::FrameOpSuccess)
        return;

    QRhiCommandBuffer *cb = m_sc->currentFrameCommandBuffer();
    QRhiRenderTarget  *rt = m_sc->currentFrameRenderTarget();

    // Upload MVP
    m_rotation += 1.0f;
    QMatrix4x4 mvp;
    const QSize sz = m_sc->currentPixelSize();
    mvp.perspective(45.0f, sz.width() / float(sz.height()), 0.01f, 100.0f);
    mvp.translate(0, 0, -2);
    mvp.rotate(m_rotation, 0, 1, 0);

    QRhiResourceUpdateBatch *u = m_rhi->nextResourceUpdateBatch();
    u->updateDynamicBuffer(m_ubuf, 0, 64, mvp.constData());

    cb->beginPass(rt, QColor(25, 25, 25), { 1.0f, 0 }, u);
    cb->setGraphicsPipeline(m_ps);
    cb->setViewport({ 0, 0, float(sz.width()), float(sz.height()) });
    cb->setShaderResources(m_srb);

    const QRhiCommandBuffer::VertexInput vb(m_vbuf, 0);
    cb->setVertexInput(0, 1, &vb);
    cb->draw(3);

    cb->endPass();
    m_rhi->endFrame(m_sc);

    requestUpdate();   // keep animating
}

void RhiWindow::cleanup()
{
    if (m_rhi) {
        m_rhi->finish();   // wait for GPU idle before releasing
        delete m_ps;
        delete m_srb;
        delete m_ubuf;
        delete m_vbuf;
        delete m_rpDesc;
        delete m_sc;
    }
}
```

---

## Advanced: Offscreen Rendering

Offscreen rendering writes to a texture instead of a window surface. This is useful for shadows,
reflections, post-processing, and thumbnail generation.

```
Offscreen Pipeline:
┌──────────────────────────────────────────────────────────┐
│                                                          │
│  beginOffscreenFrame(cmdBuf)                             │
│     │                                                    │
│     ├─ beginPass(textureRenderTarget, ...)               │
│     │     draw scene ─► colorTex (1024×1024)             │
│     └─ endPass()                                         │
│                                                          │
│  endOffscreenFrame()                                     │
│     │                                                    │
│     └─ readBackTexture(colorTex) ─► QImage               │
│                                                          │
└──────────────────────────────────────────────────────────┘
```

```cpp
// Offscreen rendering to a QImage
QImage renderOffscreen(QRhi *rhi, int width, int height)
{
    // Create color texture + depth buffer + render target
    QRhiTexture *colorTex = rhi->newTexture(
        QRhiTexture::RGBA8, QSize(width, height), 1,
        QRhiTexture::RenderTarget | QRhiTexture::UsedAsTransferSource);
    colorTex->create();

    QRhiRenderBuffer *depthBuf = rhi->newRenderBuffer(
        QRhiRenderBuffer::DepthStencil, QSize(width, height), 1);
    depthBuf->create();

    QRhiTextureRenderTargetDescription rtDesc;
    rtDesc.setColorAttachments({ QRhiColorAttachment(colorTex) });
    rtDesc.setDepthStencilBuffer(depthBuf);

    QRhiTextureRenderTarget *rt = rhi->newTextureRenderTarget(rtDesc);
    QRhiRenderPassDescriptor *rpDesc = rt->newCompatibleRenderPassDescriptor();
    rt->setRenderPassDescriptor(rpDesc);
    rt->create();

    // --- Render offscreen ---
    QRhiCommandBuffer *cb;
    rhi->beginOffscreenFrame(&cb);

    cb->beginPass(rt, Qt::black, { 1.0f, 0 });
    // ... draw commands here ...
    cb->endPass();

    // Readback
    QRhiReadbackDescription readDesc(colorTex);
    QRhiReadbackResult readResult;
    QRhiResourceUpdateBatch *u2 = rhi->nextResourceUpdateBatch();
    u2->readBackTexture(readDesc, &readResult);
    cb->resourceUpdate(u2);

    rhi->endOffscreenFrame();

    // readResult.data now contains the pixel data
    QImage img(reinterpret_cast<const uchar *>(readResult.data.constData()),
               readResult.pixelSize.width(), readResult.pixelSize.height(),
               QImage::Format_RGBA8888);
    img = img.mirrored();   // flip Y (RHI coordinate origin is top-left)

    // Cleanup
    delete rt; delete rpDesc; delete depthBuf; delete colorTex;

    return img.copy();   // deep copy since readResult.data owns the memory
}
```

---

## Error Handling and Debugging

### Checking Resource Creation

```cpp
QRhiBuffer *buf = rhi->newBuffer(QRhiBuffer::Dynamic,
                                  QRhiBuffer::UniformBuffer, 256);
if (!buf->create()) {
    qCritical("Failed to create uniform buffer");
    return false;
}
```

### Debug / Validation Layers

```cpp
// Vulkan: enable validation layers via QVulkanInstance
QVulkanInstance inst;
inst.setLayers({ "VK_LAYER_KHRONOS_validation" });
inst.create();

// D3D11: enable debug layer
QRhiD3D11InitParams params;
params.enableDebugLayer = true;   // catches D3D API misuse

// Query RHI info
qDebug() << "Backend:" << rhi->backendName();
qDebug() << "Device:"  << rhi->driverInfo().deviceName;
qDebug() << "Vendor:"  << rhi->driverInfo().vendorId;
```

### Null Backend for Unit Tests

```cpp
// Use the Null backend for CI/headless testing
QRhiNullInitParams nullParams;
QRhi *testRhi = QRhi::create(QRhi::Null, &nullParams);
// All API calls succeed, nothing is rendered
// Useful for testing resource creation logic without a GPU
```

### RHI Statistics and Profiling

```cpp
// Print RHI resource statistics
const QRhiStats stats = rhi->statistics();
qDebug() << "Buffers allocated:"  << stats.totalPipelineCreationTime;
qDebug() << "Pipeline count:"     << stats.numberOfActiveGraphicsPipelines;
qDebug() << "GPU memory in use:"  << stats.allocCount;
```

---

## Summary

Qt RHI provides a clean, portable, production-grade abstraction over Vulkan, Metal, D3D11/12,
and OpenGL. Key points to remember:

**Architecture**
- `QRhi` is the central factory. Create one per window/context.
- All RHI resources (`QRhiBuffer`, `QRhiTexture`, etc.) are created through `QRhi::new*()` and
  must be explicitly `create()`-d and `delete`-d.
- The backend is selected at runtime; the same source code compiles for all platforms.

**Data Flow**
- CPU data reaches the GPU via `QRhiResourceUpdateBatch`. Always batch uploads and attach the batch
  to `beginPass()`.
- Dynamic uniform buffers must be aligned to `rhi->ubufAlignment()` bytes.
- Shaders are compiled offline with `qsb` into `.qsb` files containing bytecode for all backends.

**Rendering Loop**
- Each frame follows: `beginFrame()` → `beginPass()` → draw calls → `endPass()` → `endFrame()`.
- Always call `rhi->finish()` before deleting resources to ensure the GPU is idle.

**Qt Quick Integration**
- Implement `QSGRenderNode` for custom QRhi draw calls within Qt Quick's scene graph.
- Use `QQuickWindow::rhi()` (Qt 6.6+) to access the shared QRhi instance.
- Ensure any Qt Quick render thread connections use `Qt::DirectConnection`.

**Portability Tips**
- Test against at least two backends during development (e.g., Vulkan + OpenGL).
- Use the Null backend for headless CI unit tests.
- Query feature flags before using optional capabilities (compute, wide lines, MSAA).

```
Qt RHI Mental Model:
─────────────────────────────────────────────────────────────
QRhi          ≈  Device / Context
QRhiSwapChain ≈  Framebuffer / Swapchain
QRhiBuffer    ≈  VkBuffer / ID3D11Buffer / MTLBuffer
QRhiTexture   ≈  VkImage  / ID3D11Texture / MTLTexture
QRhiPipeline  ≈  VkPipeline / PSO / MTLRenderPipelineState
QRhiSRB       ≈  VkDescriptorSet / Root Signature / ArgumentTable
QRhiCmdBuf    ≈  VkCommandBuffer / ID3D11DeviceContext / MTLCommandBuffer
QRhiRUBatch   ≈  Staging buffer + copy commands
─────────────────────────────────────────────────────────────
```

---

*Qt version reference: Qt 6.6+ (QRhi public API). Header: `#include <rhi/qrhi.h>`. Link: `Qt6::Gui`.*