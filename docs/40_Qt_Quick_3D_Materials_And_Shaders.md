# 40. Qt Quick 3D Materials & Shaders

- **Architecture diagram** — how `View3D → Model → Material → Texture → Lightmap` connects through the Qt Quick 3D render pipeline, shown in ASCII block form.
- **PrincipledMaterial** — all major PBR properties with a metalness/roughness ASCII grid visual, a QML scene with gold/plastic/glass spheres, and the C++ `QQuick3DPrincipledMaterial` API.
- **CustomMaterial** — the shader snippet hook points shown as an ASCII pipeline diagram, a wave-displacement vertex snippet, a toon/cel-shading fragment snippet, the QML wiring, and a C++ subclass (`WaveMaterial`) demonstrating uniform registration.
- **Texture** — all source modes (file, `sourceItem`, `textureData`), UV animation in QML, a live Qt Quick 2D→3D render-to-texture example, and a full C++ `QQuick3DTextureData` checkerboard generator.
- **Lightmapper** — the baking workflow as an ASCII flowchart, a UV2 atlas layout illustration, a full Cornell Box QML scene using `BakedLightmap`, a C++ `BakeController` class, and a quality-preset comparison table.
- **Advanced combined example** — Cornell Box ASCII layout + QML tying all four systems together with an emissive custom panel shader.
- **Summary** — a complexity/control trade-off ASCII chart, a feature comparison table, and a decision-flow diagram for choosing the right tool.


---

## Table of Contents

1. [Overview](#overview)
2. [Architecture of Qt Quick 3D Materials](#architecture-of-qt-quick-3d-materials)
3. [PrincipledMaterial](#principledmaterial)
4. [CustomMaterial with Vertex & Fragment Shader Snippets](#custommaterial-with-vertex--fragment-shader-snippets)
5. [Texture](#texture)
6. [Baking Lightmaps with the Lightmapper](#baking-lightmaps-with-the-lightmapper)
7. [Advanced: Combining Materials, Textures & Lightmaps](#advanced-combining-materials-textures--lightmaps)
8. [Summary](#summary)

---

## Overview

Qt Quick 3D provides a rich material and shader system that bridges the gap between high-level declarative QML and low-level GPU rendering. Materials define how surfaces respond to light, what textures they carry, and how custom GLSL shader snippets can alter geometry or shading at the pixel level. Lightmapping further enhances realism by pre-computing global illumination and storing the results in textures that are sampled at runtime.

The four pillars of this topic are:

```
 ┌─────────────────────────────────────────────────────────────────┐
 │              Qt Quick 3D  –  Material Pipeline                  │
 │                                                                 │
 │  ┌──────────────────┐    ┌──────────────────┐                   │
 │  │PrincipledMaterial│    │  CustomMaterial  │                   │
 │  │ (PBR ready-made) │    │ (GLSL snippets)  │                   │
 │  └────────┬─────────┘    └────────┬─────────┘                   │
 │           │                       │                             │
 │           └──────────┬────────────┘                             │
 │                      │                                          │
 │               ┌──────▼──────┐                                   │
 │               │   Texture   │  ← image / procedural / render    │
 │               └──────┬──────┘                                   │
 │                      │                                          │
 │               ┌──────▼──────┐                                   │
 │               │  Lightmap   │  ← baked GI via Lightmapper       │
 │               └─────────────┘                                   │
 └─────────────────────────────────────────────────────────────────┘
```

---

## Architecture of Qt Quick 3D Materials

Every `Model` node in a Qt Quick 3D scene references one or more materials through its `materials` list property. At render time the Qt Quick 3D renderer converts each material description into a RHI (Rendering Hardware Interface) pipeline with the appropriate vertex and fragment shaders.

```
 Scene graph traversal
 ──────────────────────────────────────────────────────────────
 View3D
  └─ Node
      └─ Model  ──────────────────┐
          ├─ source: "#Sphere"    │  materials list
          └─ materials: [  ───────┴───────────────────────────┐
                PrincipledMaterial { ... }                    │
              ]                                               │
                                                              │
                      Qt Quick 3D Renderer                    │
                  ┌───────────────────────┐  ◄───────────────-┘
                  │  Shader Generation    │
                  │  ┌─────────────────┐  │
                  │  │ Vertex Shader   │  │
                  │  │ Fragment Shader │  │
                  │  └─────────────────┘  │
                  │  RHI Pipeline         │
                  └───────────────────────┘
                              │
                  ┌───────────▼───────────┐
                  │     GPU / Display     │
                  └───────────────────────┘
```

### Key C++ Types

| QML Type             | C++ Class                        | Purpose                              |
|----------------------|----------------------------------|--------------------------------------|
| `PrincipledMaterial` | `QQuick3DPrincipledMaterial`     | Full PBR material, no shader writing |
| `CustomMaterial`     | `QQuick3DCustomMaterial`         | User-supplied GLSL snippet injection |
| `Texture`            | `QQuick3DTexture`                | 2-D image / render target binding    |
| `Lightmapper`        | `QQuick3DLightmapper`            | Bake-time GI configuration           |
| `Model`              | `QQuick3DModel`                  | Mesh + material host                 |

---

## PrincipledMaterial

`PrincipledMaterial` implements the industry-standard **metallic/roughness PBR** (Physically Based Rendering) model. It covers the vast majority of real-world surface appearances without a single line of GLSL.

### Key Properties

```
 PrincipledMaterial property map
 ─────────────────────────────────────────────────────────
  baseColor          ──►  diffuse colour / albedo (Color)
  metalness          ──►  0.0 = dielectric, 1.0 = metal
  roughness          ──►  0.0 = mirror, 1.0 = fully rough
  emissiveColor      ──►  self-illumination colour
  emissiveFactor     ──►  multiplier for emissive channel
  opacity            ──►  surface transparency
  normalMap          ──►  Texture for normal perturbation
  occlusionMap       ──►  ambient occlusion texture
  roughnessMap       ──►  per-texel roughness
  metalnessMap       ──►  per-texel metalness
  baseColorMap       ──►  albedo texture
  alphaMode          ──►  Opaque | Mask | Blend
  alphaCutoff        ──►  threshold for Mask mode
  cullMode           ──►  Back | Front | NoCulling
  depthDrawMode      ──►  OpaquePrePass | Always | Never
 ─────────────────────────────────────────────────────────
```

### QML Example — Basic PBR Material

```qml
// BasicPBR.qml
import QtQuick3D

View3D {
    anchors.fill: parent

    environment: SceneEnvironment {
        backgroundMode: SceneEnvironment.SkyBox
        lightProbe: Texture { source: ":/assets/skybox.hdr" }
    }

    PerspectiveCamera {
        position: Qt.vector3d(0, 100, 400)
        eulerRotation.x: -15
    }

    DirectionalLight {
        eulerRotation.x: -45
        brightness: 1.5
    }

    // Gold sphere
    Model {
        position: Qt.vector3d(-120, 0, 0)
        source: "#Sphere"
        materials: PrincipledMaterial {
            baseColor: "#FFD700"
            metalness: 1.0
            roughness: 0.15
        }
    }

    // Painted plastic cube
    Model {
        position: Qt.vector3d(0, 0, 0)
        source: "#Cube"
        materials: PrincipledMaterial {
            baseColor: "#E63946"
            metalness: 0.0
            roughness: 0.55
        }
    }

    // Frosted glass cylinder
    Model {
        position: Qt.vector3d(120, 0, 0)
        source: "#Cylinder"
        materials: PrincipledMaterial {
            baseColor: "#AADDFF"
            metalness: 0.0
            roughness: 0.05
            opacity: 0.4
            alphaMode: PrincipledMaterial.Blend
        }
    }
}
```

### C++ Equivalent — Creating a PrincipledMaterial Programmatically

```cpp
// main.cpp  –  setting up PrincipledMaterial from C++
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QtQuick3D/QQuick3DPrincipledMaterial>
#include <QtQuick3D/QQuick3DTexture>
#include <QColor>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Expose a factory function so QML can request C++-built materials
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}

// MaterialFactory.h
#pragma once
#include <QObject>
#include <QtQuick3D/QQuick3DPrincipledMaterial>

class MaterialFactory : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit MaterialFactory(QObject *parent = nullptr);

    // Returns a gold PBR material owned by 'parent'
    Q_INVOKABLE QQuick3DPrincipledMaterial *createGold(QObject *parent);

    // Returns a frosted-glass PBR material
    Q_INVOKABLE QQuick3DPrincipledMaterial *createFrostedGlass(QObject *parent);
};

// MaterialFactory.cpp
#include "MaterialFactory.h"

MaterialFactory::MaterialFactory(QObject *parent) : QObject(parent) {}

QQuick3DPrincipledMaterial *MaterialFactory::createGold(QObject *parent)
{
    auto *mat = new QQuick3DPrincipledMaterial(
        qobject_cast<QQuick3DObject *>(parent));

    mat->setBaseColor(QColor("#FFD700"));
    mat->setMetalness(1.0f);
    mat->setRoughness(0.12f);
    return mat;
}

QQuick3DPrincipledMaterial *MaterialFactory::createFrostedGlass(QObject *parent)
{
    auto *mat = new QQuick3DPrincipledMaterial(
        qobject_cast<QQuick3DObject *>(parent));

    mat->setBaseColor(QColor("#AADDFF"));
    mat->setMetalness(0.0f);
    mat->setRoughness(0.05f);
    mat->setOpacity(0.4f);
    mat->setAlphaMode(QQuick3DPrincipledMaterial::Blend);
    return mat;
}
```

### PBR Metalness/Roughness Visual Guide

```
                  roughness  →  0.0 ................. 1.0
                               mirror              matte
                  ┌───────────────────────────────────────────┐
      metalness   │ ◈◈◈◈◈◈◈◈◈ | ◉◉◉◉◉◉◉◉◉ | ░░░░░░░░░ │ 1.0
         ↑        │  chrome       brushed      raw iron       │
                  │                                           │
                  │ ◈◈◈◈◈◈◈◈◈ | ◉◉◉◉◉◉◉◉◉ | ░░░░░░░░░ │ 0.5
                  │  gloss coat   satin          egg shell    │
                  │                                           │
                  │ ◈◈◈◈◈◈◈◈◈ | ◉◉◉◉◉◉◉◉◉ | ░░░░░░░░░ │ 0.0
                  │  glass/wet    plastic         chalk       │
                  └───────────────────────────────────────────┘
```

---

## CustomMaterial with Vertex & Fragment Shader Snippets

When `PrincipledMaterial` is insufficient, `CustomMaterial` allows injection of GLSL **snippet** functions at specific points in the Qt Quick 3D built-in shader pipeline. You do **not** replace the entire shader; instead you hook into well-defined stages.

### Shader Snippet Hooks

```
 Qt Quick 3D built-in shader pipeline  (simplified)
 ──────────────────────────────────────────────────────────────────
 VERTEX STAGE
   [1] MAIN_WORLD_NORMAL_FUNC   ← override world normal
   [2] MAIN_UV0_FUNC            ← override / animate UV coords
   [3] MAIN_POSITION_FUNC  ◄──  your vertexShader snippet here
        │
        │  built-in: transform, normal matrix, shadow coords …
        ▼
 FRAGMENT STAGE
   [4] MAIN_FUNC           ◄──  your fragmentShader snippet here
        │  reads:  BASE_COLOR, METALNESS, ROUGHNESS,
        │          EMISSIVE_COLOR, NORMAL, UV0, UV1 …
        │  writes: BASE_COLOR, ROUGHNESS, METALNESS, EMISSIVE_COLOR …
        ▼
   [5] Lighting / IBL evaluation (built-in)
        ▼
   [6] Tone-mapping & output
 ──────────────────────────────────────────────────────────────────
```

### GLSL Snippet — Animated Wave Displacement (Vertex)

```glsl
// shaders/wave_vertex.vert  (snippet, not a full shader)
// Available built-in inputs:  VERTEX, NORMAL, UV0, MODEL_MATRIX,
//                             MODELVIEWPROJECTION_MATRIX, FRAME, TIME
void MAIN()
{
    // Displace vertices along world Y using a sine wave
    float freq      = 2.0;
    float amplitude = 10.0;
    float speed     = 1.5;

    float wave = sin(VERTEX.x * freq + TIME * speed)
               * cos(VERTEX.z * freq + TIME * speed)
               * amplitude;

    VERTEX.y += wave;

    // Approximate recalculated normal (flat normal for demo)
    float dx = freq * amplitude * cos(VERTEX.x * freq + TIME * speed);
    float dz = freq * amplitude * cos(VERTEX.z * freq + TIME * speed);
    NORMAL = normalize(vec3(-dx, 1.0, -dz));
}
```

### GLSL Snippet — Toon / Cel Shading (Fragment)

```glsl
// shaders/toon_fragment.frag  (snippet)
// Available built-in inputs:  BASE_COLOR, NORMAL, CAMERA_POSITION,
//                             VAR_WORLD_POSITION, UV0, FRESNEL_POWER …
// Available built-in outputs: BASE_COLOR, ROUGHNESS, METALNESS,
//                             EMISSIVE_COLOR, AMBIENT_COLOR
void MAIN()
{
    // Quantise diffuse shading into four tonal steps
    vec3  L        = normalize(vec3(1.0, 2.0, 1.0));   // hard-coded sun dir
    float NdotL    = max(dot(NORMAL, L), 0.0);
    float toon     = floor(NdotL * 4.0) / 4.0;         // 4-step quantise

    // Rim highlight
    vec3  V        = normalize(CAMERA_POSITION - VAR_WORLD_POSITION);
    float rim      = 1.0 - max(dot(NORMAL, V), 0.0);
    rim            = step(0.7, rim);

    BASE_COLOR.rgb = BASE_COLOR.rgb * (toon + 0.05)
                   + vec3(1.0) * rim * 0.4;

    // Force non-metallic, fully rough so PBR lighting is minimal
    METALNESS  = 0.0;
    ROUGHNESS  = 1.0;
}
```

### QML — Wiring CustomMaterial with Snippets

```qml
// CustomMaterialDemo.qml
import QtQuick3D
import QtQuick3D.Helpers

View3D {
    anchors.fill: parent

    environment: SceneEnvironment {
        backgroundMode: SceneEnvironment.Color
        clearColor: "#1a1a2e"
    }

    PerspectiveCamera {
        position: Qt.vector3d(0, 150, 500)
        eulerRotation.x: -15
    }

    DirectionalLight { eulerRotation.x: -45 }

    // ── Animated wave plane ───────────────────────────────────────
    Model {
        source: "#Rectangle"
        scale: Qt.vector3d(5, 5, 5)
        eulerRotation.x: -90

        materials: CustomMaterial {
            shadingMode: CustomMaterial.Shaded   // use built-in lighting
            vertexShader: "shaders/wave_vertex.vert"

            property color baseColor: "#2E86AB"

            // Expose TIME to shader via uniform
            property real time: 0.0
            NumberAnimation on time {
                from: 0; to: 100; duration: 100000; loops: Animation.Infinite
            }
        }
    }

    // ── Toon-shaded sphere ────────────────────────────────────────
    Model {
        position: Qt.vector3d(0, 80, 0)
        source: "#Sphere"

        materials: CustomMaterial {
            shadingMode: CustomMaterial.Shaded
            fragmentShader: "shaders/toon_fragment.frag"

            property color baseColor: "#E63946"
        }
    }

    // ── Unlit custom material (raw fragment output) ───────────────
    Model {
        position: Qt.vector3d(200, 80, 0)
        source: "#Sphere"

        materials: CustomMaterial {
            shadingMode: CustomMaterial.Unlit  // bypass all PBR lighting
            fragmentShader: "shaders/unlit_grid.frag"
        }
    }
}
```

### C++ — Registering Custom Shader Uniforms

```cpp
// CustomUniformMaterial.h
#pragma once
#include <QtQuick3D/QQuick3DCustomMaterial>

class WaveMaterial : public QQuick3DCustomMaterial
{
    Q_OBJECT
    Q_PROPERTY(float waveAmplitude READ waveAmplitude
               WRITE setWaveAmplitude NOTIFY waveAmplitudeChanged)
    Q_PROPERTY(float waveFrequency READ waveFrequency
               WRITE setWaveFrequency NOTIFY waveFrequencyChanged)
    QML_ELEMENT

public:
    explicit WaveMaterial(QQuick3DObject *parent = nullptr);

    float waveAmplitude() const  { return m_amplitude; }
    float waveFrequency() const  { return m_frequency; }

    void setWaveAmplitude(float v);
    void setWaveFrequency(float v);

signals:
    void waveAmplitudeChanged();
    void waveFrequencyChanged();

protected:
    // Called by the renderer; fill in uniform data here
    QSSGRenderGraphObject *updateSpatialNode(
        QSSGRenderGraphObject *node) override;

private:
    float m_amplitude = 10.0f;
    float m_frequency =  2.0f;
};

// CustomUniformMaterial.cpp
#include "CustomUniformMaterial.h"
#include <rhi/qrhi.h>

WaveMaterial::WaveMaterial(QQuick3DObject *parent)
    : QQuick3DCustomMaterial(parent)
{
    setVertexShader(QUrl("qrc:/shaders/wave_vertex.vert"));
    setShadingMode(QQuick3DCustomMaterial::Shaded);
}

void WaveMaterial::setWaveAmplitude(float v)
{
    if (qFuzzyCompare(m_amplitude, v)) return;
    m_amplitude = v;
    emit waveAmplitudeChanged();
    markAllDirty();          // tell renderer to re-upload uniforms
}

void WaveMaterial::setWaveFrequency(float v)
{
    if (qFuzzyCompare(m_frequency, v)) return;
    m_frequency = v;
    emit waveFrequencyChanged();
    markAllDirty();
}

QSSGRenderGraphObject *WaveMaterial::updateSpatialNode(
    QSSGRenderGraphObject *node)
{
    node = QQuick3DCustomMaterial::updateSpatialNode(node);
    // Additional per-frame uniform uploads would go here
    // using the QSSGRenderCustomMaterial API
    return node;
}
```

### Shader Snippet Execution Flow

```
 CustomMaterial  shadingMode: Shaded
 ─────────────────────────────────────────────────────────────
  Vertex shader snippet file (.vert)
  ┌───────────────────────────────────┐
  │  void MAIN() {                    │
  │    VERTEX.y += sin(TIME) * 10.0;  │  ← your code
  │  }                                │
  └──────────┬────────────────────────┘
             │  Qt Quick 3D wraps snippet in full shader
             │  adding: uniforms, attributes, varyings …
             ▼
  GPU Vertex Shader (compiled SPIR-V / GLSL)

  Fragment shader snippet file (.frag)
  ┌───────────────────────────────────┐
  │  void MAIN() {                    │
  │    float t = floor(NdotL*4.)/4.;  │  ← your code
  │    BASE_COLOR.rgb *= t;           │
  │  }                                │
  └──────────┬────────────────────────┘
             │  Qt Quick 3D wraps snippet
             ▼
  GPU Fragment Shader → PBR lighting → tone-map → framebuffer
 ─────────────────────────────────────────────────────────────
```

---

## Texture

`Texture` is the bridge between image data (files, render targets, procedural generators) and material inputs. It handles UV transformations, filtering, wrapping, MIP levels, and multi-layer formats.

### Texture Sources

```
 Texture source options
 ──────────────────────────────────────────────────────────────────
  source: "file://..."     ← local image file (PNG, JPG, KTX2, DDS)
  source: "qrc:/..."       ← embedded resource
  sourceItem: <Item>       ← live Qt Quick 2D subtree  (render-to-texture)
  textureData: <obj>       ← ProceduralTextureData / C++ QQuick3DTextureData
 ──────────────────────────────────────────────────────────────────
```

### QML — Texture with UV Animation

```qml
// TextureDemo.qml
import QtQuick3D

View3D {
    anchors.fill: parent

    PerspectiveCamera { position: Qt.vector3d(0, 0, 300) }
    DirectionalLight  { eulerRotation.x: -30 }

    Model {
        source: "#Cube"
        scale: Qt.vector3d(1.5, 1.5, 1.5)

        materials: PrincipledMaterial {

            // ── Albedo texture with scrolling UV ─────────────────
            baseColorMap: Texture {
                source: "qrc:/assets/brick_albedo.png"
                scaleU: 2.0   // tile twice along U
                scaleV: 2.0   // tile twice along V

                // Animate UV offset → scrolling effect
                SequentialAnimation on positionU {
                    loops: Animation.Infinite
                    NumberAnimation { from: 0.0; to: 1.0; duration: 4000 }
                }
            }

            // ── Normal map ────────────────────────────────────────
            normalMap: Texture {
                source: "qrc:/assets/brick_normal.png"
                scaleU: 2.0
                scaleV: 2.0
            }

            // ── Roughness map ─────────────────────────────────────
            roughnessMap: Texture {
                source: "qrc:/assets/brick_roughness.png"
                scaleU: 2.0
                scaleV: 2.0
            }

            roughness: 1.0   // multiplied with roughnessMap values
        }
    }
}
```

### QML — Live Qt Quick Item as Texture (Render-to-Texture)

```qml
// LiveTexture.qml  –  render a 2D UI panel onto a 3D surface
import QtQuick
import QtQuick3D

Item {
    width: 800
    height: 600

    // ── Off-screen 2D source item ─────────────────────────────────
    Rectangle {
        id: livePanel
        width:  512
        height: 256
        visible: false   // not shown directly; used as texture source
        color: "#222"

        Text {
            id: clockLabel
            anchors.centerIn: parent
            color: "lime"
            font.pixelSize: 60
            font.family: "Monospace"
            text: Qt.formatTime(new Date(), "hh:mm:ss")
        }

        Timer {
            interval: 1000
            repeat: true
            running: true
            onTriggered: clockLabel.text =
                Qt.formatTime(new Date(), "hh:mm:ss")
        }
    }

    // ── 3D scene displaying livePanel on a cube face ──────────────
    View3D {
        anchors.fill: parent

        PerspectiveCamera { position: Qt.vector3d(0, 0, 250) }
        DirectionalLight  { eulerRotation.x: -20 }

        Model {
            source: "#Cube"
            eulerRotation.y: 30

            materials: PrincipledMaterial {
                baseColorMap: Texture {
                    sourceItem: livePanel   // ← live 2D → GPU texture
                    flipV: true             // Qt Quick Y-axis correction
                }
                roughness: 0.3
            }
        }
    }
}
```

### C++ — Procedural Texture via QQuick3DTextureData

```cpp
// CheckerTextureData.h  –  generates a procedural checkerboard
#pragma once
#include <QtQuick3D/QQuick3DTextureData>
#include <QColor>

class CheckerTextureData : public QQuick3DTextureData
{
    Q_OBJECT
    Q_PROPERTY(int gridSize READ gridSize WRITE setGridSize
               NOTIFY gridSizeChanged)
    QML_ELEMENT

public:
    explicit CheckerTextureData(QQuick3DObject *parent = nullptr);

    int  gridSize() const       { return m_gridSize; }
    void setGridSize(int size);

signals:
    void gridSizeChanged();

private:
    void rebuild();

    int m_gridSize = 8;    // number of checker cells per axis
    int m_texSize  = 256;  // texture resolution in pixels
};

// CheckerTextureData.cpp
#include "CheckerTextureData.h"

CheckerTextureData::CheckerTextureData(QQuick3DObject *parent)
    : QQuick3DTextureData(parent)
{
    rebuild();
}

void CheckerTextureData::setGridSize(int size)
{
    if (m_gridSize == size) return;
    m_gridSize = size;
    emit gridSizeChanged();
    rebuild();
}

void CheckerTextureData::rebuild()
{
    // Tell Qt Quick 3D about format and dimensions
    setSize(QSize(m_texSize, m_texSize));
    setFormat(QQuick3DTextureData::RGBA8);
    setHasTransparency(false);

    QByteArray pixels(m_texSize * m_texSize * 4, Qt::Uninitialized);
    uchar *p = reinterpret_cast<uchar *>(pixels.data());

    int cellPx = m_texSize / m_gridSize;   // pixels per checker cell

    for (int y = 0; y < m_texSize; ++y) {
        for (int x = 0; x < m_texSize; ++x) {
            bool white = ((x / cellPx) + (y / cellPx)) % 2 == 0;
            *p++ = white ? 220 : 30;   // R
            *p++ = white ? 220 : 30;   // G
            *p++ = white ? 220 : 30;   // B
            *p++ = 255;                // A
        }
    }

    setTextureData(pixels);
}
```

```qml
// Using CheckerTextureData in QML
import QtQuick3D
import MyApp   // where CheckerTextureData is registered

Model {
    source: "#Sphere"
    materials: PrincipledMaterial {
        baseColorMap: Texture {
            textureData: CheckerTextureData { gridSize: 12 }
        }
        roughness: 0.6
    }
}
```

### Texture Property Reference

```
 Texture properties  (commonly used)
 ──────────────────────────────────────────────────────────────────
  source        URL            image file path or qrc resource
  sourceItem    Item           live Qt Quick 2D item
  textureData   TextureData    programmatic pixel data
  scaleU/V      real           UV tiling factors
  positionU/V   real           UV offset (0–1)
  rotationUV    real           UV rotation in degrees
  flipV         bool           flip vertical axis
  minFilter     Nearest|Linear|Mipmap  minification filter
  magFilter     Nearest|Linear         magnification filter
  mipFilter     None|Nearest|Linear    MIP selection filter
  tilingModeH/V Repeat|Mirror|ClampToEdge  wrapping mode
  generateMipmaps bool         auto-generate MIP chain
 ──────────────────────────────────────────────────────────────────
```

---

## Baking Lightmaps with the Lightmapper

**Lightmapping** pre-computes global illumination (GI) — indirect bounced light, area shadows, ambient occlusion — and stores the result in a texture atlas. At runtime, sampling this atlas is cheap compared to real-time ray tracing, giving high-quality static lighting.

### Lightmap Baking Workflow

```
 Lightmap baking pipeline
 ─────────────────────────────────────────────────────────────────
  1. Mark geometry as lightmap receiver / emitter
     └─ Model { usedInBakedLighting: true }

  2. Configure baking settings
     └─ Lightmapper { ... }   (child of View3D environment)

  3. Trigger bake (editor button OR BakedLightmap.requestBake())

  4. Renderer ray-traces the scene:
       ┌─────────────────────────────────────────┐
       │  For each texel in lightmap atlas:      │
       │    cast N rays into scene               │
       │    accumulate irradiance from lights    │
       │    store in EXR / KTX2 HDR image        │
       └─────────────────────────────────────────┘

  5. Save lightmap images to disk

  6. Runtime: PrincipledMaterial samples baked lightmap
     alongside direct lighting
 ─────────────────────────────────────────────────────────────────
```

### UV2 Lightmap Atlas Layout (ASCII Illustration)

```
 Lightmap atlas  (one texture covering all baked meshes)
 ┌─────────────────────────────────────────────────────────┐
 │░░░░░░░░░░░░░░┬────────────────┬░░░░░░░░░░░░░░░░░░░░░░░░░│
 │░░░░░░░░░░░░░░│  Floor patch   │░░░░░░░░░░░░░░░░░░░░░░░░░│
 │░░░░░░░░░░░░░░│  (soft shadow, │░░░░░░░░░░░░░░░░░░░░░░░░░│
 │░░░░░░░░░░░░░░│   bounced GI)  │░░░░░░░░░░░░░░░░░░░░░░░░░│
 │░░░░░░░░░░░░░░┴────────────────┼────────────────────────-┤
 │░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░│   Wall patch A          │
 │░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░│   (colour bleed from    │
 │░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░│    red wall to right)   │
 ├──────────────────────────┬────┴────────────────────────-┤
 │  Box patch               │░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░│
 │  (contact shadow below)  │░░░░░░░░░░░░░░░░░░░░░░░░░░░░░░│
 └──────────────────────────┴──────────────────────────────┘
  ░ = empty atlas space (padding / unused)
```

### QML — Configuring Baking

```qml
// BakedScene.qml
import QtQuick3D
import QtQuick3D.Baked   // required for BakedLightmap

View3D {
    anchors.fill: parent

    environment: SceneEnvironment {
        backgroundMode: SceneEnvironment.Color
        clearColor: "#101010"

        // ── Lightmapper bake settings ─────────────────────────────
        lightMapper: Lightmapper {
            quality: Lightmapper.High       // Low | Medium | High | VeryHigh
            indirectLightEnabled: true
            indirectLightFactor: 1.0
            indirectLightBounces: 3         // GI bounce depth
            sampleCount: 256                // ray samples per texel
        }
    }

    PerspectiveCamera {
        id: cam
        position: Qt.vector3d(0, 200, 600)
        eulerRotation.x: -20
    }

    // Area light (contributes to bake)
    AreaLight {
        position: Qt.vector3d(0, 300, 0)
        eulerRotation.x: -90
        width: 100; height: 100
        brightness: 5.0
        castsShadow: true
    }

    // ── Floor (receiver) ──────────────────────────────────────────
    Model {
        source: "#Rectangle"
        scale: Qt.vector3d(10, 10, 10)
        eulerRotation.x: -90
        usedInBakedLighting: true         // ← opt-in to GI system
        bakedLightmap: BakedLightmap {
            key: "floor_lightmap"         // unique identifier
            loadPrefix: "qrc:/lightmaps/" // where to load baked EXR
        }
        materials: PrincipledMaterial {
            baseColor: "#CCBBAA"
            roughness: 0.9
        }
    }

    // ── Back wall (colour bleed emitter + receiver) ───────────────
    Model {
        source: "#Rectangle"
        position: Qt.vector3d(0, 250, -500)
        scale: Qt.vector3d(10, 5, 1)
        usedInBakedLighting: true
        bakedLightmap: BakedLightmap {
            key: "wall_lightmap"
            loadPrefix: "qrc:/lightmaps/"
        }
        materials: PrincipledMaterial {
            baseColor: "#C0392B"    // red → colour bleed baked into atlas
            roughness: 0.85
        }
    }

    // ── Central box (receiver, casts contact shadow on floor) ─────
    Model {
        source: "#Cube"
        position: Qt.vector3d(0, 50, 0)
        scale: Qt.vector3d(1.5, 1.5, 1.5)
        usedInBakedLighting: true
        bakedLightmap: BakedLightmap {
            key: "box_lightmap"
            loadPrefix: "qrc:/lightmaps/"
        }
        materials: PrincipledMaterial {
            baseColor: "#F0E0C0"
            roughness: 0.5
        }
    }
}
```

### C++ — Triggering a Bake Programmatically

```cpp
// BakeController.h
#pragma once
#include <QObject>
#include <QQmlEngine>

class QQuick3DLightmapBaker;
class QQuick3DViewport;

class BakeController : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit BakeController(QObject *parent = nullptr);

public slots:
    // Call from QML button: BakeController.startBake(view3d)
    void startBake(QQuick3DViewport *view);

signals:
    void bakeProgress(float fraction);    // 0.0 – 1.0
    void bakeFinished(bool success);

private slots:
    void onProgress(int current, int total);
    void onFinished();
};

// BakeController.cpp
#include "BakeController.h"
#include <QtQuick3D/QQuick3DLightmapBaker>
#include <QtQuick3D/QQuick3DViewport>
#include <QDebug>

BakeController::BakeController(QObject *parent) : QObject(parent) {}

void BakeController::startBake(QQuick3DViewport *view)
{
    if (!view) return;

    // Retrieve (or create) the lightmap baker for this view
    QQuick3DLightmapBaker *baker = view->lightmapBaker();
    if (!baker) {
        qWarning() << "No lightmap baker available";
        return;
    }

    connect(baker, &QQuick3DLightmapBaker::progress,
            this,  &BakeController::onProgress,
            Qt::UniqueConnection);

    connect(baker, &QQuick3DLightmapBaker::finished,
            this,  &BakeController::onFinished,
            Qt::UniqueConnection);

    // Output EXR files to ./lightmaps/ directory
    baker->setOutputPath(QStringLiteral("lightmaps/"));
    baker->bake();

    qDebug() << "Lightmap bake started…";
}

void BakeController::onProgress(int current, int total)
{
    float f = total > 0 ? float(current) / float(total) : 0.f;
    emit bakeProgress(f);
}

void BakeController::onFinished()
{
    qDebug() << "Lightmap bake complete";
    emit bakeFinished(true);
}
```

```qml
// Trigger baking from UI
import MyApp

BakeController { id: baker }

Button {
    text: "Bake Lightmaps"
    onClicked: baker.startBake(myView3D)
}

ProgressBar {
    value: baker.bakeProgress
}
```

### Lightmapper Quality Presets

```
 quality setting  │  samples  │  bounces  │  bake time  │  quality
 ─────────────────┼───────────┼───────────┼─────────────┼──────────
 Low              │    32     │     1     │  seconds    │  draft
 Medium           │   128     │     2     │  minutes    │  preview
 High             │   256     │     3     │  minutes+   │  release
 VeryHigh         │  1024     │     4     │  hours      │  cinematic
 ─────────────────┴───────────┴───────────┴─────────────┴──────────
```

---

## Advanced: Combining Materials, Textures & Lightmaps

A production scene typically combines all four systems together. The following example shows a Cornell Box-style scene with PBR materials, a custom emissive shader, image textures, and baked lightmaps.

```
 Cornell Box — material layout overview
 ─────────────────────────────────────────────────────────────────
         ┌──────────────────────────────────┐
         │         ceiling (white)          │
         │  ┌──────────────────────┐        │
         │  │   area light panel   │        │
         │  └──────────────────────┘        │
  (red)  │                          │(green)│
  left   │      ┌──────┐            │ right │
  wall   │      │ tall │   ┌────┐   │ wall  │
         │      │ box  │   │box │   │       │
         │      └──────┘   └────┘   │       │
         │         floor (checker)  │       │
         └──────────────────────────────────┘

  Materials used:
  • Walls/Ceiling/Floor  → PrincipledMaterial + bakedLightmap
  • Boxes                → PrincipledMaterial + normalMap texture
  • Light panel          → CustomMaterial (emissive, unlit)
 ─────────────────────────────────────────────────────────────────
```

```qml
// CornellBox.qml  (condensed)
import QtQuick3D
import QtQuick3D.Baked

View3D {
    anchors.fill: parent
    id: cornellView

    environment: SceneEnvironment {
        backgroundMode: SceneEnvironment.Color
        clearColor: "black"
        lightMapper: Lightmapper {
            quality:              Lightmapper.High
            indirectLightEnabled: true
            indirectLightBounces: 4
            sampleCount:          512
        }
    }

    PerspectiveCamera {
        position:      Qt.vector3d(0, 250, 700)
        eulerRotation: Qt.vector3d(-10, 0, 0)
    }

    // ── Emissive light panel (CustomMaterial, Unlit) ──────────────
    Model {
        position: Qt.vector3d(0, 495, 0)
        source: "#Rectangle"
        scale: Qt.vector3d(1.5, 1, 1.5)
        eulerRotation.x: 90
        usedInBakedLighting: true
        materials: CustomMaterial {
            shadingMode: CustomMaterial.Unlit
            fragmentShader: "shaders/emissive_panel.frag"
            property color emissiveColor: "#FFF8E7"
            property real  intensity: 12.0
        }
    }

    // ── Floor: checker procedural texture + lightmap ──────────────
    Model {
        source: "#Rectangle"
        scale: Qt.vector3d(5, 5, 5)
        eulerRotation.x: -90
        usedInBakedLighting: true
        bakedLightmap: BakedLightmap {
            key:        "cornell_floor"
            loadPrefix: "qrc:/lightmaps/"
        }
        materials: PrincipledMaterial {
            baseColorMap: Texture {
                textureData: CheckerTextureData { gridSize: 10 }
                scaleU: 5; scaleV: 5
            }
            roughness: 0.9
        }
    }

    // ── Red left wall ─────────────────────────────────────────────
    Model {
        source: "#Rectangle"
        position: Qt.vector3d(-250, 250, 0)
        scale: Qt.vector3d(5, 5, 5)
        eulerRotation.y: 90
        usedInBakedLighting: true
        bakedLightmap: BakedLightmap {
            key: "cornell_left"; loadPrefix: "qrc:/lightmaps/"
        }
        materials: PrincipledMaterial {
            baseColor: "#C0392B"
            roughness: 0.85
        }
    }

    // ── Green right wall ──────────────────────────────────────────
    Model {
        source: "#Rectangle"
        position: Qt.vector3d(250, 250, 0)
        scale: Qt.vector3d(5, 5, 5)
        eulerRotation.y: -90
        usedInBakedLighting: true
        bakedLightmap: BakedLightmap {
            key: "cornell_right"; loadPrefix: "qrc:/lightmaps/"
        }
        materials: PrincipledMaterial {
            baseColor: "#27AE60"
            roughness: 0.85
        }
    }

    // ── Tall box with normal-mapped surface ───────────────────────
    Model {
        position: Qt.vector3d(-80, 150, -50)
        source: "#Cube"
        scale: Qt.vector3d(1.2, 3.0, 1.2)
        eulerRotation.y: -18
        usedInBakedLighting: true
        bakedLightmap: BakedLightmap {
            key: "cornell_tallbox"; loadPrefix: "qrc:/lightmaps/"
        }
        materials: PrincipledMaterial {
            baseColor: "#DDEEFF"
            roughness: 0.3
            normalMap: Texture {
                source: "qrc:/assets/concrete_normal.png"
                scaleU: 2; scaleV: 4
            }
        }
    }
}
```

### Emissive Panel Shader (used above)

```glsl
// shaders/emissive_panel.frag  (CustomMaterial Unlit snippet)
void MAIN()
{
    // Uniform inputs from QML properties
    vec3  col       = emissiveColor.rgb;   // property color emissiveColor
    float intens    = intensity;           // property real intensity

    // Soft vignette glow falloff from centre of panel
    float dx  = UV0.x - 0.5;
    float dy  = UV0.y - 0.5;
    float r   = sqrt(dx*dx + dy*dy);
    float att = 1.0 - smoothstep(0.2, 0.5, r);

    BASE_COLOR = vec4(col * intens * att, 1.0);
}
```

---

## Summary

Qt Quick 3D's material and shader system provides a layered, progressive approach to surface rendering:

```
 Complexity vs. control trade-off
 ─────────────────────────────────────────────────────────────────
  Low complexity                              High control
  ──────────────────────────────────────────────────────────────►
  │                    │                    │                    │
  PrincipledMaterial   PrincipledMaterial   CustomMaterial       CustomMaterial
  (no textures)        + Texture maps       (Shaded snippets)    (Unlit, full
                                                                  fragment ctrl)
  Perfect for:         Perfect for:         Perfect for:         Perfect for:
  prototyping,         realistic assets,    toon shading,        procedural FX,
  UI elements,         architectural        displacement,        data viz,
  simple objects       visualisation        stylised effects     HUD overlays
 ─────────────────────────────────────────────────────────────────
```

| Topic                | Key Points                                                                      |
|----------------------|---------------------------------------------------------------------------------|
| **PrincipledMaterial** | Full PBR without GLSL; `baseColor`, `metalness`, `roughness` are the core trio |
| **CustomMaterial**   | Inject GLSL snippets into vertex (`MAIN()`) or fragment (`MAIN()`) stages; use `Shaded` to keep PBR lighting or `Unlit` for full control |
| **Texture**          | Bind images, live Qt Quick items, or procedural `QQuick3DTextureData`; UV tiling, scrolling, and MIP filtering all configurable in QML |
| **Lightmapper**      | Pre-bake GI (indirect bounce, colour bleed, soft shadow) into atlas textures; mark models with `usedInBakedLighting` and `BakedLightmap`; quality scales from draft to cinematic |

**Workflow recommendation:**

```
 Start here
     │
     ▼
 PrincipledMaterial           →  good enough?  YES → done
     │ NO
     ▼
 Add Texture maps              →  good enough?  YES → done
     │ NO
     ▼
 CustomMaterial snippets       →  good enough?  YES → done
     │ NO
     ▼
 Bake lightmaps                →  static scene with rich GI
```

With these four tools — `PrincipledMaterial`, `CustomMaterial`, `Texture`, and the `Lightmapper` — Qt Quick 3D covers everything from simple coloured shapes to fully lit, shader-augmented, photorealistic 3D scenes, all within the familiar QML declarative paradigm with opt-in C++ extensibility wherever fine-grained control is required.

---

*Qt 6.x — QtQuick3D module — requires `QT += quick3d` in the `.pro` / `find_package(Qt6 COMPONENTS Quick3D)` in CMake*