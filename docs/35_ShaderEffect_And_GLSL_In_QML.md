# 35. ShaderEffect & GLSL in QML

**Structure overview:**
- **ShaderEffect item** — property table, minimal QML usage, and how QML properties auto-bind as GLSL uniforms
- **GLSL fundamentals** — NDC vs UV coordinate diagrams (ASCII), built-in `qt_Matrix`, `qt_Opacity`, and interface blocks
- **qsb tool** — full compilation pipeline diagram, CLI usage, and `qt6_add_shaders` CMake integration
- **Fragment shaders** — three complete examples: colour cycling, greyscale + vignette, pixelation
- **Vertex shaders** — wave distortion shader with ASCII diagram comparing `GridMesh` densities (4 vs 24 vertices)
- **Animated uniforms** — full ripple effect with QML/GLSL pairing; a type-mapping table (QML ↔ GLSL)
- **Texture sampling** — `ShaderEffectSource` with a two-texture blend shader; wrap/filter modes
- **Qt Quick Effects** — `MultiEffect` property map (ASCII), complete QML usage (blur + shadow + colour)
- **C++ integration** — `ShaderController` Q_PROPERTY binding, custom `QQuickItem`, runtime `.qsb` verification, complete `CMakeLists.txt`
- **Performance** — cost hierarchy diagram, best-practice checklist, `layer.effect` vs explicit `ShaderEffect` comparison
- **Summary** — reference table + full architecture ASCII diagram tying all the pieces together


## Table of Contents

1. [Introduction](#1-introduction)
2. [The ShaderEffect Item](#2-the-shadereffect-item)
3. [GLSL Shader Fundamentals](#3-glsl-shader-fundamentals)
4. [The qsb Tool & Compiled Shaders](#4-the-qsb-tool--compiled-shaders)
5. [Fragment Shaders](#5-fragment-shaders)
6. [Vertex Shaders](#6-vertex-shaders)
7. [Animated Uniforms](#7-animated-uniforms)
8. [Texture Sampling](#8-texture-sampling)
9. [The Qt Quick Effects Module](#9-the-qt-quick-effects-module)
10. [C++ Integration](#10-c-integration)
11. [Performance Considerations](#11-performance-considerations)
12. [Summary](#12-summary)

---

## 1. Introduction

Qt Quick's `ShaderEffect` item allows developers to apply custom GLSL (OpenGL Shading Language)
shaders directly to QML scene graph items. This opens the door to GPU-accelerated visual
effects — ripples, blurs, color grading, warping, and more — all composited within the Qt Quick
scene graph without leaving the QML declarative paradigm.

Starting with **Qt 6**, shaders are no longer embedded as raw GLSL strings. Instead, they are
pre-compiled into a portable binary format called **QSB (Qt Shader Bytecode)** using the `qsb`
command-line tool. This allows Qt to target multiple graphics backends (Vulkan, Metal, Direct3D,
OpenGL) from a single shader source.

```
  ┌─────────────────────────────────────────────────────────────────┐
  │                     Qt Quick Render Pipeline                    │
  │                                                                 │
  │  QML Scene Graph                                                │
  │  ┌──────────────┐    ┌──────────────┐    ┌──────────────────┐   │
  │  │  QML Items   │───▶│ Scene Graph  │───▶│  RHI Backend     │   │
  │  │  (Rectangle, │    │  Node Tree   │    │  (Vulkan/Metal/  │   │
  │  │  Image, etc.)│    │              │    │   D3D/OpenGL)    │   │
  │  └──────────────┘    └──────────────┘    └──────────────────┘   │
  │          │                                        ▲             │
  │          ▼                                        │             │
  │  ┌──────────────┐    ┌──────────────┐    ┌──────────────────┐   │
  │  │ ShaderEffect │───▶│  .qsb File   │───▶│  GPU Shader Prog │   │
  │  │    Item      │    │  (compiled)  │    │  (vert + frag)   │   │
  │  └──────────────┘    └──────────────┘    └──────────────────┘   │
  └─────────────────────────────────────────────────────────────────┘
```

---

## 2. The ShaderEffect Item

`ShaderEffect` is a QML item that renders its bounding rectangle using custom GPU shaders.
It exposes two key properties:

| Property           | Type     | Description                                      |
|--------------------|----------|--------------------------------------------------|
| `fragmentShader`   | `url`    | Path to `.qsb` compiled fragment shader          |
| `vertexShader`     | `url`    | Path to `.qsb` compiled vertex shader            |
| `blending`         | `bool`   | Enable alpha blending (default: `true`)          |
| `cullMode`         | `enum`   | Face culling: `NoCulling`, `BackFaceCulling`, etc.|
| `supportsAtlasTextures` | `bool` | Allow atlas textures from `ShaderEffectSource` |

Any QML property declared on a `ShaderEffect` that matches a `uniform` name in the shader
source is automatically bound and transferred to the GPU each frame.

### Minimal Example (QML)

```qml
// HelloShader.qml
import QtQuick 2.15

ShaderEffect {
    width:  300
    height: 300

    // This property maps to 'uniform float uTime' in the fragment shader
    property real uTime: 0.0

    NumberAnimation on uTime {
        from: 0.0; to: 6.2832   // 2π
        duration: 3000
        loops: Animation.Infinite
    }

    fragmentShader: "qrc:/shaders/color_cycle.frag.qsb"
}
```

---

## 3. GLSL Shader Fundamentals

Qt Quick uses **GLSL 450** syntax for shader source files (which `qsb` can transpile to older
GLSL versions or to HLSL/MSL as needed).

### Coordinate System

```
  NDC (Normalized Device Coordinates) after vertex shader:
  
  (-1,+1)──────────(+1,+1)
     │                  │
     │   Qt maps the    │
     │   ShaderEffect   │
     │   rect here      │
     │                  │
  (-1,-1)──────────(+1,-1)

  Texture coordinates (qt_TexCoord0):
  
  (0,0)────────────(1,0)
    │    top-left        │
    │    is (0,0)        │
    │                    │
  (0,1)────────────(1,1)
         bottom-right
```

### Built-in Vertex Shader Inputs/Outputs

Qt Quick provides a default vertex shader. When you supply your own, you must handle these
standard interfaces:

```glsl
// Vertex shader inputs (provided by Qt Quick scene graph)
layout(location = 0) in vec4 qt_Vertex;       // vertex position (x,y,z,w)
layout(location = 1) in vec2 qt_MultiTexCoord0;// texture coordinate

// Outputs to fragment shader
layout(location = 0) out vec2 qt_TexCoord0;

// Uniform block provided by Qt Quick
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;    // combined model-view-projection matrix
    float qt_Opacity;  // item opacity from QML
};
```

### Built-in Fragment Shader Outputs

```glsl
// Fragment shader output
layout(location = 0) out vec4 fragColor;  // final RGBA pixel color

// Fragment shader input (from vertex shader)
layout(location = 0) in vec2 qt_TexCoord0;
```

---

## 4. The qsb Tool & Compiled Shaders

The `qsb` tool (Qt Shader Baker) compiles GLSL source into `.qsb` binary packages that contain
shader bytecode for multiple target APIs simultaneously.

### Compilation Pipeline

```
  ┌────────────────────────────────────────────────────────────────┐
  │                     qsb Compilation Flow                       │
  │                                                                │
  │  .vert / .frag                                                 │
  │  (GLSL 450)                                                    │
  │       │                                                        │
  │       ▼                                                        │
  │  ┌─────────┐   glslang    ┌──────────────┐                     │
  │  │  qsb    │─────────────▶│ SPIR-V blob  │                     │
  │  │  tool   │              └──────────────┘                     │
  │  └─────────┘                    │                              │
  │       │              ┌──────────┼──────────┐                   │
  │       │              ▼          ▼          ▼                   │
  │       │         ┌────────┐ ┌────────┐ ┌────────┐               │
  │       │         │GLSL ES │ │  HLSL  │ │  MSL   │               │
  │       │         │(OpenGL)│ │(D3D11) │ │(Metal) │               │
  │       │         └────────┘ └────────┘ └────────┘               │
  │       │              │          │          │                   │
  │       └──────────────▼──────────▼──────────▼───────────────┐   │
  │                           .qsb file                        │   │
  │                  (all targets in one package)              │   │
  └────────────────────────────────────────────────────────────┘   │
  └────────────────────────────────────────────────────────────────┘
```

### Installation & Usage

```bash
# qsb is part of Qt's shader tools package
# Usually at: $QTDIR/bin/qsb

# Compile a fragment shader for all backends
qsb --glsl "100 es,120,150" \
    --hlsl 50 \
    --msl  12 \
    -o color_cycle.frag.qsb \
    color_cycle.frag

# Compile a vertex shader
qsb --glsl "100 es,120,150" \
    --hlsl 50 \
    --msl  12 \
    -o wave.vert.qsb \
    wave.vert

# Inspect what's inside a .qsb file
qsb --dump color_cycle.frag.qsb
```

### CMake Integration

```cmake
# CMakeLists.txt

find_package(Qt6 REQUIRED COMPONENTS Quick ShaderTools)

qt_add_executable(MyApp main.cpp)

# Automatically compile .vert/.frag → .qsb at build time
qt6_add_shaders(MyApp "myapp_shaders"
    BATCHABLE
    PRECOMPILE
    OPTIMIZED
    PREFIX "/shaders"
    FILES
        shaders/color_cycle.frag
        shaders/wave.vert
        shaders/ripple.frag
)

target_link_libraries(MyApp PRIVATE Qt6::Quick Qt6::ShaderTools)
```

The `qt6_add_shaders` CMake function runs `qsb` on the listed files and embeds the
`.qsb` output into the Qt Resource System automatically.

### qrc Resource File (Manual Approach)

```xml
<!-- resources.qrc -->
<RCC>
  <qresource prefix="/shaders">
    <file>shaders/color_cycle.frag.qsb</file>
    <file>shaders/wave.vert.qsb</file>
  </qresource>
</RCC>
```

---

## 5. Fragment Shaders

The fragment shader runs once per pixel inside the `ShaderEffect` bounding rectangle.
It reads uniforms and texture samples, then writes a final colour to `fragColor`.

### Example 1 — Colour Cycling Shader

```glsl
// color_cycle.frag  (GLSL 450 source, compile with qsb)
#version 450

layout(location = 0) in  vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

// Qt Quick standard uniform block (binding = 0)
layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    // Custom uniforms appended here
    float uTime;
};

void main()
{
    vec2 uv = qt_TexCoord0;

    // Animated RGB colour based on UV position and time
    float r = 0.5 + 0.5 * sin(uTime + uv.x * 6.28318);
    float g = 0.5 + 0.5 * sin(uTime + uv.y * 6.28318 + 2.094);
    float b = 0.5 + 0.5 * sin(uTime + (uv.x + uv.y) * 3.14 + 4.189);

    fragColor = vec4(r, g, b, 1.0) * qt_Opacity;
}
```

### Example 2 — Greyscale + Vignette

```glsl
// greyscale_vignette.frag
#version 450

layout(location = 0) in  vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float uVignetteStrength; // 0.0 = none, 1.0 = strong
};

layout(binding = 1) uniform sampler2D uSource; // source texture

void main()
{
    vec2  uv      = qt_TexCoord0;
    vec4  color   = texture(uSource, uv);

    // Convert to greyscale using perceptual luminance weights
    float grey    = dot(color.rgb, vec3(0.299, 0.587, 0.114));

    // Vignette: dark at edges, bright in centre
    vec2  centre  = uv - 0.5;
    float vignette = 1.0 - dot(centre, centre) * 2.0 * uVignetteStrength;
    vignette       = clamp(vignette, 0.0, 1.0);

    fragColor = vec4(vec3(grey) * vignette, color.a) * qt_Opacity;
}
```

```qml
// GreyscaleEffect.qml
import QtQuick 2.15

ShaderEffect {
    width:  source.width
    height: source.height

    property var   uSource:          source       // ShaderEffectSource or Image
    property real  uVignetteStrength: 0.6

    fragmentShader: "qrc:/shaders/greyscale_vignette.frag.qsb"
}
```

### Example 3 — Pixelation

```glsl
// pixelate.frag
#version 450

layout(location = 0) in  vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float uPixelSize; // number of pixels per "block", e.g. 8.0
    vec2  uResolution;
};

layout(binding = 1) uniform sampler2D uSource;

void main()
{
    // Snap UV to nearest pixel block
    vec2 blockSize = uPixelSize / uResolution;
    vec2 snappedUV = floor(qt_TexCoord0 / blockSize) * blockSize + blockSize * 0.5;

    fragColor = texture(uSource, snappedUV) * qt_Opacity;
}
```

---

## 6. Vertex Shaders

The vertex shader runs once per vertex of the `ShaderEffect` geometry (by default a simple quad
with 4 vertices). Custom vertex shaders are used to deform the geometry — creating waves,
wobbles, or displacement effects.

### Wave Distortion Vertex Shader

```glsl
// wave.vert
#version 450

layout(location = 0) in vec4 qt_Vertex;
layout(location = 1) in vec2 qt_MultiTexCoord0;

layout(location = 0) out vec2 qt_TexCoord0;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float uTime;
    float uAmplitude; // wave height, e.g. 0.05
    float uFrequency; // wave frequency, e.g. 10.0
};

void main()
{
    qt_TexCoord0 = qt_MultiTexCoord0;

    // Displace Y by a sine wave based on X position and time
    vec4 pos = qt_Vertex;
    pos.y += sin(pos.x * uFrequency + uTime) * uAmplitude * 100.0;

    gl_Position = qt_Matrix * pos;
}
```

> **Note:** For smooth vertex displacement, `ShaderEffect` supports a `mesh` property that
> subdivides the quad into a denser grid, giving the vertex shader more vertices to deform.

```qml
// WaveEffect.qml
import QtQuick 2.15

ShaderEffect {
    width:  400
    height: 200

    // Subdivide geometry: 40 columns × 20 rows of quads
    mesh: GridMesh { resolution: Qt.size(40, 20) }

    property real uTime:      0.0
    property real uAmplitude: 0.03
    property real uFrequency: 8.0

    NumberAnimation on uTime {
        from: 0; to: 6.2832; duration: 2000; loops: Animation.Infinite
    }

    vertexShader:   "qrc:/shaders/wave.vert.qsb"
    fragmentShader: "qrc:/shaders/wave_frag.frag.qsb"
}
```

### GridMesh Visualised

```
  Without mesh (default 1×1):     With mesh: Qt.size(5,3):
  
  ┌──────────────┐                ┌──┬──┬──┬──┬──┐
  │              │                ├──┼──┼──┼──┼──┤
  │   4 verts    │                ├──┼──┼──┼──┼──┤
  │              │                └──┴──┴──┴──┴──┘
  └──────────────┘                24 verts (6×4)
  Vertex shader runs 4×           Vertex shader runs 24×
  → poor wave deformation         → smooth wave deformation
```

---

## 7. Animated Uniforms

Any QML property on a `ShaderEffect` item that matches a `uniform` name in the shader is
automatically transferred each frame. Combined with QML animations, this creates smooth,
GPU-driven effects with zero C++ code.

### Full Animated Ripple Example

```glsl
// ripple.frag
#version 450

layout(location = 0) in  vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float uTime;
    float uAmplitude;   // ripple height
    float uSpeed;       // wave speed
    float uFrequency;   // ripple rings per unit
    vec2  uCenter;      // ripple origin in UV space [0..1]
};

layout(binding = 1) uniform sampler2D uSource;

void main()
{
    vec2  uv   = qt_TexCoord0;
    float dist = distance(uv, uCenter);

    // Radial sine-wave UV displacement
    float wave = sin(dist * uFrequency - uTime * uSpeed) * uAmplitude;
    vec2  dir  = normalize(uv - uCenter);
    vec2  displaced = uv + dir * wave;

    fragColor = texture(uSource, displaced) * qt_Opacity;
}
```

```qml
// RippleDemo.qml
import QtQuick 2.15

Item {
    width:  512
    height: 512

    // Source item — anything in QML can be used as a texture
    Image {
        id: sourceImage
        source: "qrc:/images/landscape.jpg"
        visible: false   // hidden; used only as texture source
    }

    ShaderEffectSource {
        id: effectSource
        sourceItem:  sourceImage
        hideSource:  true
        width:  512
        height: 512
    }

    ShaderEffect {
        anchors.fill: parent

        // Texture input — name must match sampler2D in shader
        property var   uSource:    effectSource
        property real  uTime:      0.0
        property real  uAmplitude: 0.008
        property real  uSpeed:     3.0
        property real  uFrequency: 60.0
        property point uCenter:    Qt.point(0.5, 0.5) // centre of item

        SequentialAnimation on uAmplitude {
            loops: Animation.Infinite
            NumberAnimation { from: 0.0; to: 0.012; duration: 400; easing.type: Easing.OutQuad }
            NumberAnimation { from: 0.012; to: 0.0; duration: 1600; easing.type: Easing.InQuad }
        }

        NumberAnimation on uTime {
            from: 0; to: 100; duration: 100000; loops: Animation.Infinite
        }

        fragmentShader: "qrc:/shaders/ripple.frag.qsb"
    }
}
```

### Uniform Binding Rules

```
  QML Property Declaration         Shader Uniform Match
  ──────────────────────           ────────────────────
  property real  uTime       ───▶  float  uTime
  property point uCenter     ───▶  vec2   uCenter
  property size  uResolution ───▶  vec2   uResolution
  property color uTintColor  ───▶  vec4   uTintColor
  property var   uSource     ───▶  sampler2D uSource
  property bool  uInvert     ───▶  bool   uInvert

  Qt QML type → GLSL type mapping:
  ┌─────────────┬──────────────┐
  │  QML Type   │  GLSL Type   │
  ├─────────────┼──────────────┤
  │ real/double │ float        │
  │ int         │ int          │
  │ bool        │ bool         │
  │ point/size  │ vec2         │
  │ vector3d    │ vec3         │
  │ vector4d    │ vec4         │
  │ color       │ vec4         │
  │ matrix4x4   │ mat4         │
  │ var (Item)  │ sampler2D    │
  └─────────────┴──────────────┘
```

---

## 8. Texture Sampling

### Using ShaderEffectSource

`ShaderEffectSource` renders any QML item (including entire sub-trees) into an off-screen
texture, which can then be fed into a `ShaderEffect` as a `sampler2D` uniform.

```qml
// TextureBlend.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    width: 600; height: 400

    Rectangle {
        id: layerA
        width: 600; height: 400
        color: "#2196F3"
        visible: false
        Text { anchors.centerIn: parent; text: "Layer A"; font.pixelSize: 40; color: "white" }
    }

    Rectangle {
        id: layerB
        width: 600; height: 400
        color: "#FF5722"
        visible: false
        Text { anchors.centerIn: parent; text: "Layer B"; font.pixelSize: 40; color: "white" }
    }

    ShaderEffectSource { id: srcA; sourceItem: layerA; hideSource: true }
    ShaderEffectSource { id: srcB; sourceItem: layerB; hideSource: true }

    ShaderEffect {
        anchors.fill: parent
        property var  uSourceA:    srcA
        property var  uSourceB:    srcB
        property real uBlendFactor: 0.5   // 0.0 = full A, 1.0 = full B

        NumberAnimation on uBlendFactor {
            from: 0.0; to: 1.0; duration: 2000
            loops: Animation.Infinite; easing.type: Easing.InOutSine
        }

        fragmentShader: "qrc:/shaders/blend.frag.qsb"
    }
}
```

```glsl
// blend.frag
#version 450

layout(location = 0) in  vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4  qt_Matrix;
    float qt_Opacity;
    float uBlendFactor;
};

layout(binding = 1) uniform sampler2D uSourceA;
layout(binding = 2) uniform sampler2D uSourceB;

void main()
{
    vec4 colorA = texture(uSourceA, qt_TexCoord0);
    vec4 colorB = texture(uSourceB, qt_TexCoord0);

    // Linear interpolation between the two layers
    fragColor   = mix(colorA, colorB, uBlendFactor) * qt_Opacity;
}
```

### Wrap Modes & Filtering

```qml
ShaderEffectSource {
    id: src
    sourceItem: myItem
    // Texture wrap mode:
    //   ShaderEffectSource.ClampToEdge  (default)
    //   ShaderEffectSource.RepeatHorizontally
    //   ShaderEffectSource.RepeatVertically
    //   ShaderEffectSource.Repeat
    wrapMode:   ShaderEffectSource.ClampToEdge
    // Texture filtering:
    //   ShaderEffectSource.Nearest
    //   ShaderEffectSource.Linear       (default)
    //   ShaderEffectSource.LinearMipmapLinear
    mipmap:     true
    smooth:     true
}
```

---

## 9. The Qt Quick Effects Module

Qt 6.5+ ships the **Qt Quick Effects** module (`import QtQuick.Effects`), which provides
`MultiEffect` — a high-level, hardware-accelerated item built on `ShaderEffect` internally,
requiring no raw GLSL authorship.

```
  MultiEffect Property Map:
  ┌──────────────────────────────────────────────────────────┐
  │                       MultiEffect                        │
  │  ┌────────────┐  ┌─────────────┐  ┌──────────────────┐   │
  │  │   Blur     │  │   Shadow    │  │  Colour Adjust   │   │
  │  │ blurEnabled│  │shadowEnabled│  │ colorization     │   │
  │  │ blurMax    │  │shadowBlur   │  │ brightness       │   │
  │  │ blur       │  │shadowColor  │  │ contrast         │   │
  │  │            │  │shadowHoriz  │  │ saturation       │   │
  │  │            │  │shadowVert   │  │                  │   │
  │  └────────────┘  └─────────────┘  └──────────────────┘   │
  │  ┌────────────┐  ┌─────────────┐                         │
  │  │  Mask      │  │  Glow       │                         │
  │  │ maskEnabled│  │glowEnabled  │                         │
  │  │ maskSource │  │             │                         │
  │  └────────────┘  └─────────────┘                         │
  └──────────────────────────────────────────────────────────┘
```

### MultiEffect Example

```qml
// MultiEffectDemo.qml
import QtQuick 2.15
import QtQuick.Effects 1.0

Item {
    width: 400; height: 400

    Image {
        id: photo
        source: "qrc:/images/photo.jpg"
        anchors.fill: parent
        visible: false
    }

    MultiEffect {
        source:       photo
        anchors.fill: photo

        // Gaussian blur
        blurEnabled:  true
        blurMax:      32
        blur:         0.4   // 0.0..1.0 maps to 0..blurMax pixels

        // Drop shadow
        shadowEnabled:   true
        shadowBlur:      0.5
        shadowColor:     Qt.rgba(0, 0, 0, 0.8)
        shadowHorizontalOffset: 6
        shadowVerticalOffset:   6

        // Brightness / contrast / saturation
        brightness:   0.1   // -1.0 .. +1.0
        contrast:     0.1   // -1.0 .. +1.0
        saturation:   0.5   // -1.0 .. +1.0

        // Animated blur
        NumberAnimation on blur {
            from: 0.0; to: 1.0; duration: 2000
            easing.type: Easing.InOutQuad
            loops: Animation.Infinite
        }
    }
}
```

---

## 10. C++ Integration

### 10.1 Exposing Uniforms from C++

Custom types registered with QML can expose properties that bind directly to shader uniforms.

```cpp
// ShaderController.h
#pragma once
#include <QObject>
#include <QColor>
#include <qqml.h>

class ShaderController : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(float time         READ time         WRITE setTime         NOTIFY timeChanged)
    Q_PROPERTY(float amplitude    READ amplitude    WRITE setAmplitude    NOTIFY amplitudeChanged)
    Q_PROPERTY(QColor tintColor   READ tintColor    WRITE setTintColor    NOTIFY tintColorChanged)

public:
    explicit ShaderController(QObject* parent = nullptr);

    float  time()      const { return m_time; }
    float  amplitude() const { return m_amplitude; }
    QColor tintColor() const { return m_tintColor; }

    void setTime(float t);
    void setAmplitude(float a);
    void setTintColor(const QColor& c);

signals:
    void timeChanged();
    void amplitudeChanged();
    void tintColorChanged();

private:
    float  m_time      = 0.0f;
    float  m_amplitude = 0.05f;
    QColor m_tintColor = Qt::white;
};
```

```cpp
// ShaderController.cpp
#include "ShaderController.h"

ShaderController::ShaderController(QObject* parent)
    : QObject(parent)
{}

void ShaderController::setTime(float t)
{
    if (qFuzzyCompare(m_time, t)) return;
    m_time = t;
    emit timeChanged();
}

void ShaderController::setAmplitude(float a)
{
    if (qFuzzyCompare(m_amplitude, a)) return;
    m_amplitude = a;
    emit amplitudeChanged();
}

void ShaderController::setTintColor(const QColor& c)
{
    if (m_tintColor == c) return;
    m_tintColor = c;
    emit tintColorChanged();
}
```

```qml
// main.qml — using ShaderController
import QtQuick 2.15
import MyApp 1.0   // registered namespace

ShaderController { id: ctrl; amplitude: 0.03 }

ShaderEffect {
    width: 400; height: 300

    // Bind C++ properties directly as uniforms
    property real  uTime:      ctrl.time
    property real  uAmplitude: ctrl.amplitude
    property color uTintColor: ctrl.tintColor

    fragmentShader: "qrc:/shaders/tinted_wave.frag.qsb"
}
```

### 10.2 Custom QQuickItem with ShaderEffect Backing

```cpp
// WaveItem.h — A custom QQuickItem that manages its own shader
#pragma once
#include <QQuickItem>
#include <QTimer>

class WaveItem : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(float frequency READ frequency WRITE setFrequency NOTIFY frequencyChanged)
    Q_PROPERTY(float amplitude READ amplitude WRITE setAmplitude NOTIFY amplitudeChanged)

public:
    explicit WaveItem(QQuickItem* parent = nullptr);

    float frequency() const { return m_frequency; }
    float amplitude() const { return m_amplitude; }

    void setFrequency(float f);
    void setAmplitude(float a);

signals:
    void frequencyChanged();
    void amplitudeChanged();

protected:
    QSGNode* updatePaintNode(QSGNode* old,
                             UpdatePaintNodeData* data) override;

private slots:
    void onTick();

private:
    float  m_frequency = 10.0f;
    float  m_amplitude = 0.05f;
    float  m_time      = 0.0f;
    QTimer m_timer;
};
```

```cpp
// WaveItem.cpp
#include "WaveItem.h"
#include <QSGSimpleTextureNode>
#include <QtMath>

WaveItem::WaveItem(QQuickItem* parent)
    : QQuickItem(parent)
{
    setFlag(ItemHasContents, true);

    // Drive time uniform at ~60 fps
    connect(&m_timer, &QTimer::timeout, this, &WaveItem::onTick);
    m_timer.start(16);
}

void WaveItem::onTick()
{
    m_time += 0.016f;   // ~1/60 s per tick
    update();           // trigger scene graph repaint
}

void WaveItem::setFrequency(float f)
{
    if (qFuzzyCompare(m_frequency, f)) return;
    m_frequency = f;
    emit frequencyChanged();
    update();
}

void WaveItem::setAmplitude(float a)
{
    if (qFuzzyCompare(m_amplitude, a)) return;
    m_amplitude = a;
    emit amplitudeChanged();
    update();
}

// updatePaintNode is called on the render thread
QSGNode* WaveItem::updatePaintNode(QSGNode* old,
                                   UpdatePaintNodeData*)
{
    // Real implementation would use QSGRenderNode or custom geometry;
    // For ShaderEffect-based items, prefer pure QML composition.
    // This stub shows the override pattern.
    Q_UNUSED(old)
    return nullptr;
}
```

### 10.3 Programmatic QSB Loading

```cpp
// main.cpp — Load and verify a .qsb shader at runtime
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QFile>
#include <QDebug>

static bool verifyShader(const QString& resourcePath)
{
    QFile f(resourcePath);
    if (!f.open(QIODevice::ReadOnly)) {
        qWarning() << "Cannot open shader:" << resourcePath;
        return false;
    }
    const QByteArray data = f.readAll();
    // QSB files start with the magic bytes 'Q', 'S', 'B', ' '
    if (data.size() < 4 || data.left(4) != QByteArray("QSB ", 4)) {
        qWarning() << "File is not a valid .qsb shader:" << resourcePath;
        return false;
    }
    qDebug() << "Shader OK:" << resourcePath
             << "(" << data.size() << "bytes )";
    return true;
}

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);

    // Verify shaders before starting QML engine
    const QStringList shaders = {
        ":/shaders/ripple.frag.qsb",
        ":/shaders/wave.vert.qsb",
        ":/shaders/blend.frag.qsb"
    };
    for (const auto& s : shaders)
        verifyShader(s);

    QQmlApplicationEngine engine;
    engine.load(QUrl("qrc:/main.qml"));
    return app.exec();
}
```

### 10.4 Complete CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.21)
project(ShaderDemo LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core Gui Quick ShaderTools QuickEffects)

qt_standard_project_setup()

qt_add_executable(ShaderDemo
    main.cpp
    ShaderController.cpp  ShaderController.h
    WaveItem.cpp          WaveItem.h
)

qt_add_qml_module(ShaderDemo
    URI MyApp
    VERSION 1.0
    QML_FILES
        main.qml
        RippleDemo.qml
        GreyscaleEffect.qml
        MultiEffectDemo.qml
    SOURCES
        ShaderController.cpp  ShaderController.h
        WaveItem.cpp          WaveItem.h
)

# Auto-compile GLSL sources to .qsb at build time
qt6_add_shaders(ShaderDemo "shaders"
    BATCHABLE
    PRECOMPILE
    OPTIMIZED
    PREFIX "/shaders"
    FILES
        shaders/ripple.frag
        shaders/wave.vert
        shaders/wave_frag.frag
        shaders/blend.frag
        shaders/color_cycle.frag
        shaders/greyscale_vignette.frag
        shaders/pixelate.frag
)

target_link_libraries(ShaderDemo PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::ShaderTools
    Qt6::QuickEffects
)
```

---

## 11. Performance Considerations

### Shader Cost Hierarchy

```
  Least expensive                          Most expensive
  ──────────────────────────────────────────────────────▶
  Solid     Simple      Texture      Multi-pass    Full-screen
  colour    math op     sample       effects       blur/glow
  fill      (add/mul)   per pixel    (ping-pong)   (many taps)

  GPU cost is proportional to:
  ┌──────────────────────────────────────────────────────┐
  │  Screen pixels covered  ×  Instructions per pixel    │
  │        +  Texture fetches  ×  Texture resolution     │
  └──────────────────────────────────────────────────────┘
```

### Best Practices

```
  ┌─────────────────────────────────────────────────────────┐
  │                 Performance Checklist                   │
  │                                                         │
  │  ✔ Keep ShaderEffect size as small as possible          │
  │    (clip to visible area; avoid full-screen needlessly) │
  │                                                         │
  │  ✔ Use layer { enabled: true } on the source item       │
  │    instead of ShaderEffectSource for simpler cases      │
  │                                                         │
  │  ✔ Use ShaderEffectSource.live = false for static       │
  │    source items (avoids re-render each frame)           │
  │                                                         │
  │  ✔ Limit texture samples in fragment shader             │
  │    (each texture() call is a memory read)               │
  │                                                         │
  │  ✔ Prefer ShaderEffectSource over repeated renders      │
  │    of complex sub-trees                                 │
  │                                                         │
  │  ✔ Compile shaders at build time (qt6_add_shaders)      │
  │    never at runtime                                     │
  │                                                         │
  │  ✔ Use MultiEffect instead of custom GLSL for common    │
  │    effects (blur, shadow, colour adjust) — it's         │
  │    internally optimised                                 │
  │                                                         │
  │  ✗ Avoid branching (if/else) in hot fragment shaders    │
  │  ✗ Avoid dependent texture reads in vertex shaders      │
  │  ✗ Avoid extremely high mesh resolution on mobile       │
  └─────────────────────────────────────────────────────────┘
```

### Disabling Effects When Off-Screen

```qml
// Pause shader animation when item is not visible
ShaderEffect {
    id: effect
    visible: someCondition

    NumberAnimation on uTime {
        running: effect.visible   // stops when hidden
        from: 0; to: 6.2832; duration: 2000; loops: Animation.Infinite
    }

    fragmentShader: "qrc:/shaders/ripple.frag.qsb"
}
```

### layer.effect vs ShaderEffect

```
  Two ways to apply a shader to an existing Item:

  Option A — ShaderEffect (explicit):
  ┌──────────────────────────────────────┐
  │  ShaderEffectSource { id: src; ... } │
  │  ShaderEffect {                      │
  │      property var uSource: src       │
  │      fragmentShader: "..."           │
  │  }                                   │
  └──────────────────────────────────────┘
  → Full control; requires explicit source management.

  Option B — layer.effect (declarative):
  ┌──────────────────────────────────────┐
  │  Rectangle {                         │
  │      layer.enabled: true             │
  │      layer.effect: ShaderEffect {    │
  │          fragmentShader: "..."       │
  │      }                               │
  │  }                                   │
  └──────────────────────────────────────┘
  → Simpler syntax; Qt manages the texture automatically.
  → Slightly less control over texture parameters.
```

---

## 12. Summary

| Concept | Key Points |
|---|---|
| **ShaderEffect** | QML item that renders via custom GPU shaders; any matching QML property auto-binds as a uniform |
| **fragmentShader** | Runs per pixel; reads uniforms & textures; outputs final RGBA colour |
| **vertexShader** | Runs per vertex; deforms geometry; needs `GridMesh` for smooth displacement |
| **qsb tool** | Compiles GLSL 450 → portable `.qsb` binary (SPIR-V + GLSL ES + HLSL + MSL) |
| **qt6_add_shaders** | CMake macro that runs `qsb` at build time and embeds results into Qt resources |
| **Uniform binding** | QML `property real uX` → GLSL `float uX` (matched by name); `var` → `sampler2D` |
| **Animated uniforms** | Drive any QML property with `NumberAnimation`, `SequentialAnimation`, etc. |
| **ShaderEffectSource** | Renders any QML Item into an off-screen texture for use as `sampler2D` |
| **GridMesh** | Subdivides `ShaderEffect` quad into a grid for smooth vertex displacement |
| **MultiEffect** | High-level Qt 6.5+ item: blur, shadow, glow, colour adjust — no GLSL needed |
| **layer.effect** | Declarative alternative to explicit `ShaderEffect` + `ShaderEffectSource` |
| **Performance** | Minimise covered pixels; disable animations when off-screen; prefer `MultiEffect` for common effects |

### Overall Architecture at a Glance

```
  ┌─────────────────────────────────────────────────────────────┐
  │                  ShaderEffect Ecosystem                     │
  │                                                             │
  │   QML Layer               Build Layer         GPU Layer     │
  │                                                             │
  │  ┌───────────┐           ┌──────────┐       ┌───────────┐   │
  │  │ShaderEffect│ ◀─qsb─── │  .frag   │ ────▶ │ Fragment  │   │
  │  │  item     │           │  .vert   │       │  Shader   │   │
  │  └───────────┘           └──────────┘       └───────────┘   │
  │       │                                           │         │
  │       │ uniform                                   │ reads   │
  │       │ binding                                   ▼         │
  │  ┌───────────┐                            ┌───────────────┐ │
  │  │QML props  │                            │ sampler2D /   │ │
  │  │(animated) │                            │ uniforms      │ │
  │  └───────────┘                            └───────────────┘ │
  │       │                                           ▲         │
  │       │ source                                    │ texture │
  │       ▼                                           │         │
  │  ┌───────────────────┐                   ┌──────────────┐   │
  │  │ShaderEffectSource │ ─────────────────▶│ Off-screen   │   │
  │  │  (any QML Item)   │                   │ FBO/Texture  │   │
  │  └───────────────────┘                   └──────────────┘   │
  │                                                             │
  │   High-level alternative:                                   │
  │  ┌─────────────────────────────────────────────────────┐    │
  │  │  MultiEffect (Qt Quick Effects)                     │    │
  │  │  blur / shadow / glow / colour — no GLSL needed     │    │
  │  └─────────────────────────────────────────────────────┘    │
  └─────────────────────────────────────────────────────────────┘
```

`ShaderEffect` gives Qt Quick applications direct access to the GPU, enabling effects that are
impossible or too slow in pure CPU-bound QML. The `qsb` compilation pipeline and `qt6_add_shaders`
CMake integration make the workflow robust and cross-platform. For common use cases, `MultiEffect`
from the Qt Quick Effects module provides a no-GLSL shortcut with production-quality, internally
optimised implementations of blur, shadow, glow, and colour adjustment.