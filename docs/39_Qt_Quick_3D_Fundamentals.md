# 39. Qt Quick 3D Fundamentals

| Section | Highlights |
|---|---|
| **View3D** | Render modes table, ray-cast hit-testing from C++, architecture ASCII diagram |
| **PerspectiveCamera** | Frustum diagram, key properties, full `CameraController` C++ orbit class |
| **DirectionalLight** | Parallel-ray ASCII diagram, shadow setup, `DynamicLightManager` C++ day/night toggle |
| **Model + Built-ins** | Primitive shape ASCII art, `ModelFactory` C++ grid generator, glTF pipeline diagram |
| **Spatial Scene Graph** | Transform-inheritance tree diagram, Y-up coordinate system ASCII, C++ scene traversal |
| **Bonus** | PBR material inputs diagram, custom GLSL `CustomMaterial`, complete solar system QML demo, and a full summary reference table |


> **Topics covered:** `View3D`, `PerspectiveCamera`, `DirectionalLight`, `Model` with built-in
> meshes and imported glTF assets, and the **spatial scene graph**.

---

## Table of Contents

1. [Introduction](#1-introduction)
2. [Architecture Overview](#2-architecture-overview)
3. [Setting Up a Qt Quick 3D Project](#3-setting-up-a-qt-quick-3d-project)
4. [View3D — The 3D Viewport](#4-view3d--the-3d-viewport)
5. [PerspectiveCamera](#5-perspectivecamera)
6. [Lighting — DirectionalLight](#6-lighting--directionallight)
7. [Model — Built-in Meshes](#7-model--built-in-meshes)
8. [Materials and PrincipledMaterial](#8-materials-and-principledmaterial)
9. [Importing glTF Assets](#9-importing-gltf-assets)
10. [The Spatial Scene Graph](#10-the-spatial-scene-graph)
11. [C++ Integration](#11-c-integration)
12. [Animations and Transforms](#12-animations-and-transforms)
13. [Complete Working Example](#13-complete-working-example)
14. [Summary](#14-summary)

---

## 1. Introduction

**Qt Quick 3D** is a Qt module that provides a high-level API for creating 3D content within
Qt Quick scenes. Rather than writing raw OpenGL or Vulkan, developers describe a 3D world
declaratively in QML, with full integration into the existing Qt Quick 2D rendering pipeline.

Key design goals:
- Seamless mixing of 2D Qt Quick items and 3D content
- Hardware-accelerated rendering via Qt's RHI (Render Hardware Interface), supporting
  OpenGL, Vulkan, Metal, and Direct3D 11/12
- Import industry-standard assets (glTF 2.0)
- Integrate with Qt's animation, property binding, and signal/slot systems

**Module prerequisite** — add to your `.pro` or `CMakeLists.txt`:

```cmake
# CMakeLists.txt
find_package(Qt6 REQUIRED COMPONENTS Quick Quick3D)
target_link_libraries(myapp PRIVATE Qt6::Quick Qt6::Quick3D)
```

```qmake
# .pro file
QT += quick quick3d
```

QML import:
```qml
import QtQuick3D
```

---

## 2. Architecture Overview

```
┌─────────────────────────────────────────────────────────────────┐
│                        Qt Quick Scene                           │
│                                                                 │
│   ┌──────────────────────────────────────────────────────────┐  │
│   │                      View3D                              │  │
│   │                                                          │  │
│   │   ┌─────────────┐   ┌────────────────────────────────┐   │  │
│   │   │  Camera     │   │        Scene (Node)            │   │  │
│   │   │ Perspective │   │                                │   │  │
│   │   │  Camera     │   │  ┌──────────┐  ┌───────────┐   │   │  │
│   │   └─────────────┘   │  │  Model   │  │   Light   │   │   │  │
│   │                     │  │  (Mesh + │  │Directional│   │   │  │
│   │   ┌─────────────┐   │  │  Material│  │   Light   │   │   │  │
│   │   │ environment │   │  └──────────┘  └───────────┘   │   │  │
│   │   │  (skybox,   │   │       │                        │   │  │
│   │   │  IBL probes)│   │  ┌────┴─────┐                  │   │  │
│   │   └─────────────┘   │  │ Child    │                  │   │  │
│   │                     │  │ Node     │                  │   │  │
│   │                     │  └──────────┘                  │   │  │
│   │                     └────────────────────────────────┘   │  │
│   └──────────────────────────────────────────────────────────┘  │
│                                                                 │
│   ┌────────────┐  ┌───────────┐  ┌────────────────────────┐     │
│   │ Rectangle  │  │   Text    │  │ Other 2D Qt Quick Items│     │
│   └────────────┘  └───────────┘  └────────────────────────┘     │
└─────────────────────────────────────────────────────────────────┘
                              │
                    ┌─────────▼──────────┐
                    │   Qt RHI Backend   │
                    │ OpenGL/Vulkan/Metal│
                    │   Direct3D 11/12   │
                    └────────────────────┘
```

The **spatial scene graph** mirrors the familiar Qt Quick scene graph but adds 3D transform
semantics (`position`, `rotation`, `scale` in 3D space) and concepts like cameras, lights,
and models with geometry.

---

## 3. Setting Up a Qt Quick 3D Project

### 3.1 main.cpp

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QtQuick3D/qquick3d.h>   // for QQuick3D::idealSurfaceFormat()

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Request the ideal surface format for Qt Quick 3D
    // (sets OpenGL version, depth/stencil buffers, multisampling, etc.)
    QSurfaceFormat::setDefaultFormat(QQuick3D::idealSurfaceFormat(4)); // 4× MSAA

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));

    if (engine.rootObjects().isEmpty())
        return -1;

    return app.exec();
}
```

### 3.2 CMakeLists.txt (Qt 6)

```cmake
cmake_minimum_required(VERSION 3.16)
project(MyQt3DApp VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Quick Quick3D)

qt_add_executable(MyQt3DApp main.cpp)

qt_add_qml_module(MyQt3DApp
    URI MyQt3DApp
    VERSION 1.0
    QML_FILES main.qml
    RESOURCES
        assets/MyModel.glb
)

target_link_libraries(MyQt3DApp PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Quick
    Qt6::Quick3D
)
```

---

## 4. View3D — The 3D Viewport

`View3D` is the bridge between the 2D Qt Quick world and the 3D scene. It is itself a
`QQuickItem`, so it can be placed, anchored, and layered just like any other Qt Quick element.

### 4.1 Basic QML structure

```qml
// main.qml
import QtQuick
import QtQuick3D

Window {
    width: 1280
    height: 720
    visible: true
    title: "Qt Quick 3D — View3D Demo"
    color: "#1a1a2e"

    View3D {
        id: view3D
        anchors.fill: parent

        // The camera
        PerspectiveCamera {
            id: camera
            position: Qt.vector3d(0, 150, 600)
            eulerRotation.x: -15
        }

        // The light
        DirectionalLight {
            eulerRotation.x: -30
            eulerRotation.y: -70
            brightness: 1.5
        }

        // A simple box
        Model {
            source: "#Cube"
            position: Qt.vector3d(0, 0, 0)
            materials: [ PrincipledMaterial { baseColor: "steelblue" } ]
        }
    }
}
```

### 4.2 Render Modes

`View3D` supports four render modes via the `renderMode` property:

| Mode | Description | Use Case |
|------|-------------|----------|
| `View3D.Offscreen` | Default. Renders to an FBO, then blit to screen. | Most cases — clean 2D/3D mixing |
| `View3D.Underlay` | 3D renders first, 2D overlaid | HUD overlays on top of 3D |
| `View3D.Overlay` | 3D renders after 2D | 3D floating above 2D UI |
| `View3D.Inline` | Renders directly into Qt Quick's render pass | Simple scenes, max performance |

```qml
View3D {
    anchors.fill: parent
    renderMode: View3D.Offscreen   // default, safest choice

    // Optionally supply your own SceneEnvironment
    environment: SceneEnvironment {
        clearColor: "#16213e"
        backgroundMode: SceneEnvironment.Color
        antialiasingMode: SceneEnvironment.MSAA
        antialiasingQuality: SceneEnvironment.High
    }
}
```

### 4.3 Ray Casting / Hit Testing from C++

```cpp
// ScenePicker lets you ray-cast against the 3D scene
#include <QtQuick3D/QQuick3DSceneManager>
#include <QtQuick3D/private/qquick3dpickresult_p.h>

// In QML: attach id to View3D and use view.pick(x, y)
// From C++, retrieve the View3D and call pick():
QQuick3DViewport *viewport =
    qobject_cast<QQuick3DViewport*>(engine.rootObjects().first()
        ->findChild<QObject*>("view3D"));

if (viewport) {
    QQuick3DPickResult result = viewport->pick(320.0f, 240.0f);
    if (result.objectHit()) {
        qDebug() << "Hit:" << result.objectHit()->objectName()
                 << "at" << result.scenePosition();
    }
}
```

---

## 5. PerspectiveCamera

The `PerspectiveCamera` defines the viewpoint into the 3D scene. It simulates a real camera
lens with a frustum projection, producing the natural foreshortening effect humans are used to.

```
    Camera Frustum (side view):
    
         Near Plane          Far Plane
         ┌──────┐           ┌──────────────────────┐
    Eye  │      │           │                      │
    ●────┤  FOV │           │    Visible Volume    │
         │      │           │                      │
         └──────┘           └──────────────────────┘
            │←clipNear→│←──────── clipFar ─────────→│
```

### 5.1 Key Properties

| Property | Type | Default | Description |
|----------|------|---------|-------------|
| `fieldOfView` | real | 60.0 | Vertical FOV in degrees |
| `fieldOfViewOrientation` | enum | `Vertical` | Vertical or Horizontal FOV |
| `clipNear` | real | 10.0 | Near clipping plane distance |
| `clipFar` | real | 10000.0 | Far clipping plane distance |
| `position` | vector3d | (0,0,0) | World position |
| `eulerRotation` | vector3d | (0,0,0) | Rotation in degrees (pitch, yaw, roll) |
| `lookAtNode` | Node | null | Auto-orient camera toward a Node |

### 5.2 QML Example

```qml
PerspectiveCamera {
    id: mainCamera
    position: Qt.vector3d(0, 200, 800)
    eulerRotation: Qt.vector3d(-14, 0, 0)
    fieldOfView: 60
    clipNear: 1.0
    clipFar: 50000.0

    // Animate the camera orbiting around origin
    NumberAnimation on eulerRotation.y {
        from: 0; to: 360
        duration: 12000
        loops: Animation.Infinite
    }
}
```

### 5.3 Camera Orbit Controller in C++

```cpp
// CameraController.h — a QObject that drives a PerspectiveCamera
#pragma once
#include <QObject>
#include <QVector3D>
#include <QtQml/qqml.h>

class CameraController : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(float azimuth   READ azimuth   WRITE setAzimuth   NOTIFY azimuthChanged)
    Q_PROPERTY(float elevation READ elevation WRITE setElevation NOTIFY elevationChanged)
    Q_PROPERTY(float distance  READ distance  WRITE setDistance  NOTIFY distanceChanged)
    Q_PROPERTY(QVector3D cameraPosition READ cameraPosition NOTIFY cameraPositionChanged)

public:
    explicit CameraController(QObject *parent = nullptr);

    float azimuth()   const { return m_azimuth; }
    float elevation() const { return m_elevation; }
    float distance()  const { return m_distance; }

    QVector3D cameraPosition() const;

public slots:
    void setAzimuth(float a);
    void setElevation(float e);
    void setDistance(float d);

signals:
    void azimuthChanged();
    void elevationChanged();
    void distanceChanged();
    void cameraPositionChanged();

private:
    float m_azimuth   = 45.0f;
    float m_elevation = 30.0f;
    float m_distance  = 600.0f;

    void recalculate();
    QVector3D m_position;
};

// CameraController.cpp
#include "CameraController.h"
#include <QtMath>

QVector3D CameraController::cameraPosition() const { return m_position; }

void CameraController::setAzimuth(float a)
{
    if (qFuzzyCompare(m_azimuth, a)) return;
    m_azimuth = a;
    emit azimuthChanged();
    recalculate();
}

void CameraController::setElevation(float e)
{
    m_elevation = qBound(-89.0f, e, 89.0f);
    emit elevationChanged();
    recalculate();
}

void CameraController::setDistance(float d)
{
    m_distance = qMax(10.0f, d);
    emit distanceChanged();
    recalculate();
}

void CameraController::recalculate()
{
    float azRad = qDegreesToRadians(m_azimuth);
    float elRad = qDegreesToRadians(m_elevation);

    m_position = QVector3D(
        m_distance * qCos(elRad) * qSin(azRad),
        m_distance * qSin(elRad),
        m_distance * qCos(elRad) * qCos(azRad)
    );
    emit cameraPositionChanged();
}
```

Usage in QML:

```qml
import MyApp   // after QML_ELEMENT registration

CameraController {
    id: orbitCtrl
    azimuth: 45; elevation: 30; distance: 600
}

PerspectiveCamera {
    position: orbitCtrl.cameraPosition
    eulerRotation: Qt.vector3d(-orbitCtrl.elevation, -orbitCtrl.azimuth, 0)
}
```

---

## 6. Lighting — DirectionalLight

Qt Quick 3D provides several light types: `DirectionalLight`, `PointLight`, and `SpotLight`.
`DirectionalLight` simulates an infinitely distant source (like the sun) — all rays are
parallel, no attenuation with distance.

```
    DirectionalLight (like sunlight — parallel rays):

         ↓  ↓  ↓  ↓  ↓  ↓  ↓  ↓
         ↓  ↓  ↓  ↓  ↓  ↓  ↓  ↓
    ─────────────────────────────── scene surface
```

### 6.1 Key Properties

| Property | Type | Default | Description |
|----------|------|---------|-------------|
| `color` | color | white | Light color |
| `brightness` | real | 1.0 | Intensity multiplier |
| `eulerRotation` | vector3d | (0,0,0) | Direction of light (local -Z projected) |
| `castsShadow` | bool | false | Enable shadow mapping |
| `shadowBias` | real | 0.005 | Reduces shadow acne artifacts |
| `shadowFactor` | real | 5.0 | Shadow darkness (0 = no shadow) |
| `shadowMapQuality` | enum | Medium | Shadow map resolution |
| `scope` | Node | null | Limit light to a subtree |

### 6.2 QML Example with Shadows

```qml
// Key light (main directional)
DirectionalLight {
    id: sunLight
    color: "#fff8e7"
    brightness: 2.0
    eulerRotation: Qt.vector3d(-45, -30, 0)
    castsShadow: true
    shadowBias: 0.005
    shadowFactor: 15
    shadowMapQuality: Light.ShadowMapQualityHigh
}

// Fill light (softer, opposite side)
DirectionalLight {
    color: "#c8d8ff"
    brightness: 0.4
    eulerRotation: Qt.vector3d(-20, 150, 0)
    castsShadow: false
}

// Ambient approximation via SceneEnvironment lightProbe + Image Based Lighting
SceneEnvironment {
    id: env
    backgroundMode: SceneEnvironment.SkyBox
    lightProbe: Texture { source: "qrc:/hdri/studio.hdr" }
    probeExposure: 1.0
    probeOrientation: Qt.vector3d(0, 90, 0)
}
```

### 6.3 Light Management in C++

```cpp
// DynamicLightManager.h — toggle and adjust lights at runtime
#pragma once
#include <QObject>
#include <QColor>
#include <QtQml/qqml.h>

class DynamicLightManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(bool dayMode READ dayMode WRITE setDayMode NOTIFY dayModeChanged)
    Q_PROPERTY(QColor ambientColor READ ambientColor NOTIFY ambientColorChanged)

public:
    explicit DynamicLightManager(QObject *parent = nullptr);

    bool dayMode() const { return m_dayMode; }
    QColor ambientColor() const;

public slots:
    void setDayMode(bool day);
    void transitionToDusk();   // triggers an animation sequence via signals

signals:
    void dayModeChanged();
    void ambientColorChanged();
    void sunBrightnessChanged(float brightness);
    void sunColorChanged(QColor color);
    void sunDirectionChanged(float xRot, float yRot);

private:
    bool   m_dayMode = true;
    QColor m_ambient = QColor("#1a1a3a");

    void applyPreset(bool day);
};

// DynamicLightManager.cpp
#include "DynamicLightManager.h"

DynamicLightManager::DynamicLightManager(QObject *parent) : QObject(parent) {}

QColor DynamicLightManager::ambientColor() const { return m_ambient; }

void DynamicLightManager::setDayMode(bool day)
{
    if (m_dayMode == day) return;
    m_dayMode = day;
    applyPreset(day);
    emit dayModeChanged();
}

void DynamicLightManager::applyPreset(bool day)
{
    if (day) {
        emit sunBrightnessChanged(2.0f);
        emit sunColorChanged(QColor("#fff8e7"));
        emit sunDirectionChanged(-45.0f, -30.0f);
        m_ambient = QColor("#c8d8ff");
    } else {
        emit sunBrightnessChanged(0.1f);
        emit sunColorChanged(QColor("#4466aa"));
        emit sunDirectionChanged(-10.0f, 180.0f);
        m_ambient = QColor("#04041a");
    }
    emit ambientColorChanged();
}
```

---

## 7. Model — Built-in Meshes

`Model` is the workhorse of Qt Quick 3D scenes. It combines geometry (mesh) and appearance
(materials) into a renderable 3D object. Qt Quick 3D ships with several built-in primitives
accessible via special `#` source strings.

### 7.1 Built-in Primitives

| Source String | Shape | Notes |
|---------------|-------|-------|
| `#Cube` | Box (1×1×1) | 6 faces, UV mapped |
| `#Sphere` | UV Sphere | Smooth normals |
| `#Cylinder` | Cylinder | Caps included |
| `#Cone` | Cone | Apex at top |
| `#Rectangle` | Flat quad | Single-sided |

```
    #Cube          #Sphere         #Cylinder       #Cone
   ┌───────┐        .─────.       ┌───────┐         /\
   │       │      ,'       `.     │       │        /  \
   │       │     /           \    │       │       /    \
   │       │    │             │   │       │      /      \
   └───────┘     \           /    └───────┘     /        \
                  `─.─────.─'                  └──────────┘
```

### 7.2 Basic Model QML

```qml
// A rotating cube
Model {
    id: myCube
    source: "#Cube"
    position: Qt.vector3d(0, 50, 0)
    scale: Qt.vector3d(1.5, 1.5, 1.5)    // 150% uniform scale

    materials: [
        PrincipledMaterial {
            baseColor: "#3498db"
            roughness: 0.3
            metalness: 0.0
        }
    ]

    // Continuous rotation around Y axis
    NumberAnimation on eulerRotation.y {
        from: 0; to: 360
        duration: 5000
        loops: Animation.Infinite
    }
}
```

### 7.3 Multiple Models in a Scene — C++ Model Creator

```cpp
// ModelFactory.h — create Model nodes programmatically
#pragma once
#include <QObject>
#include <QVector3D>
#include <QColor>
#include <QtQml/qqml.h>
#include <QtQuick3D/QQuick3DNode>

class ModelFactory : public QObject
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit ModelFactory(QObject *parent = nullptr);

    // Create a grid of cubes in the scene
    Q_INVOKABLE void populateGrid(QQuick3DNode *parentNode,
                                  int rows, int cols,
                                  float spacing);

    Q_INVOKABLE void clearScene(QQuick3DNode *parentNode);
};

// ModelFactory.cpp
#include "ModelFactory.h"
#include <QtQuick3D/QQuick3DModel>
#include <QtQuick3D/QQuick3DPrincipledMaterial>
#include <QQmlEngine>
#include <QtMath>

ModelFactory::ModelFactory(QObject *parent) : QObject(parent) {}

void ModelFactory::populateGrid(QQuick3DNode *parentNode,
                                int rows, int cols, float spacing)
{
    if (!parentNode) return;

    float startX = -((cols - 1) * spacing) / 2.0f;
    float startZ = -((rows - 1) * spacing) / 2.0f;

    for (int r = 0; r < rows; ++r) {
        for (int c = 0; c < cols; ++c) {
            // Each model needs a material
            auto *mat = new QQuick3DPrincipledMaterial(parentNode);
            // Hue varies across the grid
            float hue = float(r * cols + c) / float(rows * cols);
            mat->setBaseColor(QColor::fromHsvF(hue, 0.7f, 0.9f));
            mat->setRoughness(0.2f + hue * 0.6f);
            mat->setMetalness(hue > 0.5f ? 0.8f : 0.0f);

            auto *model = new QQuick3DModel(parentNode);
            model->setSource(QUrl("#Cube"));
            model->setPosition(QVector3D(
                startX + c * spacing,
                25.0f,          // lift above ground
                startZ + r * spacing
            ));
            // Scale height based on position
            float h = 0.5f + 1.5f * qSin(float(r + c) * 0.7f + 1.0f);
            model->setScale(QVector3D(0.8f, h, 0.8f));
            model->setMaterials({ mat });

            // Required so QML engine manages lifetime properly
            QQmlEngine::setObjectOwnership(model, QQmlEngine::CppOwnership);
            QQmlEngine::setObjectOwnership(mat,   QQmlEngine::CppOwnership);
        }
    }
}

void ModelFactory::clearScene(QQuick3DNode *parentNode)
{
    if (!parentNode) return;
    const auto children = parentNode->childItems();
    for (QQuick3DNode *child : children) {
        child->setParentItem(nullptr);
        child->deleteLater();
    }
}
```

---

## 8. Materials and PrincipledMaterial

Qt Quick 3D uses a **Physically Based Rendering (PBR)** material system. The primary
material type is `PrincipledMaterial`, which follows the glTF 2.0 material model.

### 8.1 PBR Model

```
    PBR Material inputs:
    
    ┌─────────────────────────────────────────────────────┐
    │                PrincipledMaterial                   │
    │                                                     │
    │  baseColor ──────► albedo / reflectance color       │
    │  metalness (0─1) ► dielectric (0) vs metal (1)      │
    │  roughness (0─1) ► mirror smooth (0) vs diffuse (1) │
    │  normalMap ──────► surface detail (no geometry cost)│
    │  emissiveColor ──► self-illumination                │
    │  opacity ────────► transparency (0=clear, 1=opaque) │
    │  occlusionMap ───► baked AO darkening               │
    └─────────────────────────────────────────────────────┘
```

### 8.2 Material QML Examples

```qml
// Polished metal (gold)
PrincipledMaterial {
    baseColor: "#FFD700"
    metalness: 1.0
    roughness: 0.1
}

// Rough plastic
PrincipledMaterial {
    baseColor: "#e74c3c"
    metalness: 0.0
    roughness: 0.9
}

// Glass-like (transmission)
PrincipledMaterial {
    baseColor: "white"
    metalness: 0.0
    roughness: 0.0
    opacity: 0.15
    alphaMode: PrincipledMaterial.Blend
}

// Textured surface
PrincipledMaterial {
    id: stoneMat
    baseColorMap: Texture {
        source: "qrc:/textures/stone_albedo.png"
        generateMipmaps: true
        mipFilter: Texture.Linear
    }
    normalMap: Texture {
        source: "qrc:/textures/stone_normal.png"
    }
    roughnessMap: Texture {
        source: "qrc:/textures/stone_roughness.png"
    }
    roughnessChannel: Material.R
    occlusionMap: Texture {
        source: "qrc:/textures/stone_ao.png"
    }
    occlusionChannel: Material.R
}
```

### 8.3 Custom Material via C++ (GLSL Shader)

```cpp
// For fully custom shaders, use CustomMaterial in QML with shader snippets:
/*
CustomMaterial {
    shadingMode: CustomMaterial.Shaded
    vertexShader: "myvert.vert"
    fragmentShader: "myfrag.frag"
    property real time: 0.0
    NumberAnimation on time { from: 0; to: 100; duration: 10000; loops: -1 }
}
*/

// The shader file (myfrag.frag):
/*
VARYING vec3 vNormal;
VARYING vec3 vPos;

void MAIN()
{
    // Animated ripple effect
    float d = length(vPos.xz);
    float wave = sin(d * 0.1 - TIME * 2.0) * 0.5 + 0.5;
    BASE_COLOR = vec4(mix(vec3(0.0, 0.3, 0.8),
                          vec3(0.0, 0.8, 1.0), wave), 1.0);
    ROUGHNESS = 0.1;
    METALNESS = 0.8;
}
*/
```

---

## 9. Importing glTF Assets

**glTF 2.0** (GL Transmission Format) is the preferred format for exchanging 3D assets with
Qt Quick 3D. A `.glb` file is a self-contained binary bundle (geometry + textures + animations).

### 9.1 Workflow Overview

```
    Asset Creation Pipeline:

    Blender / Maya / 3ds Max
           │
           │  Export as .glb (glTF 2.0 binary)
           ▼
    myModel.glb ─────────────────────────────────► add to CMake resources
           │
           │  At runtime: Qt Quick 3D loader
           ▼
    Model { source: "qrc:/assets/myModel.glb" }
           │
           ▼
    Rendered in View3D
```

Alternatively, use `balsam` (the Qt Quick 3D asset import tool) to pre-convert glTF to
Qt's optimised `.mesh` format at build time, improving load performance:

```bash
# Pre-convert glTF to .mesh + QML component at build time
balsam myModel.glb -o ./generated/
```

### 9.2 Loading a glTF Model in QML

```qml
// Simple glTF import
Model {
    id: importedModel
    source: "qrc:/assets/DamagedHelmet.glb"
    position: Qt.vector3d(0, 0, 0)
    scale: Qt.vector3d(100, 100, 100)   // glTF is in metres; scale to scene units

    // Override materials if needed (replaces embedded materials)
    // materials: [ PrincipledMaterial { ... } ]
    // Leave materials empty to use embedded glTF materials (default)
}
```

### 9.3 Using Loader for Async/Dynamic Asset Loading

```qml
// DynamicAssetLoader.qml
import QtQuick
import QtQuick3D

Node {
    id: root
    property alias assetUrl: assetLoader.source

    // A Loader3D (available Qt 6.4+) loads a 3D component asynchronously
    Loader3D {
        id: assetLoader
        source: ""
        onLoaded: {
            console.log("Asset loaded:", source)
            item.position = Qt.vector3d(0, 0, 0)
        }
    }

    // Progress indicator (2D overlay)
    Rectangle {
        visible: assetLoader.status === Loader3D.Loading
        color: "#80000000"
        radius: 8
        width: 120; height: 40
        anchors.centerIn: parent   // Note: mixing 2D anchors with 3D item
        Text {
            anchors.centerIn: parent
            text: "Loading…"
            color: "white"
        }
    }
}
```

### 9.4 glTF Animation Playback

```qml
// glTF files can contain skeletal and morph-target animations
Model {
    id: character
    source: "qrc:/assets/CesiumMan.glb"
    scale: Qt.vector3d(50, 50, 50)

    // Animations from the glTF file are exposed as AnimationController
    AnimationController {
        id: animCtrl
        // The animation name must match one in the glTF file
        animation: SequentialAnimation {
            loops: Animation.Infinite
            // Trigger glTF named animation "Walk"
        }
    }

    // Use Timeline for glTF built-in animations
    onModelLoaded: {
        // Qt 6.5+: iterate available animations
        for (const anim of character.animations)
            console.log("Available animation:", anim)
    }
}
```

### 9.5 C++ — Async Asset Import

```cpp
// AsyncModelLoader.h
#pragma once
#include <QObject>
#include <QtQml/qqml.h>

class AsyncModelLoader : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    explicit AsyncModelLoader(QObject *parent = nullptr);

    Q_INVOKABLE void loadAsset(const QString &filePath);

    QString status() const { return m_status; }

signals:
    void statusChanged();
    void assetReady(const QString &resolvedUrl);
    void loadError(const QString &message);

private:
    QString m_status = "idle";

    void setStatus(const QString &s) {
        m_status = s;
        emit statusChanged();
    }
};

// AsyncModelLoader.cpp
#include "AsyncModelLoader.h"
#include <QFileInfo>
#include <QUrl>
#include <QThread>

AsyncModelLoader::AsyncModelLoader(QObject *parent) : QObject(parent) {}

void AsyncModelLoader::loadAsset(const QString &filePath)
{
    setStatus("loading");

    // In a real app: run balsam conversion on a worker thread
    QThread::create([this, filePath] {
        QFileInfo fi(filePath);
        if (!fi.exists()) {
            QMetaObject::invokeMethod(this, [this, filePath] {
                setStatus("error");
                emit loadError("File not found: " + filePath);
            }, Qt::QueuedConnection);
            return;
        }

        // Simulate async processing delay
        QThread::msleep(500);

        QString url = QUrl::fromLocalFile(fi.absoluteFilePath()).toString();
        QMetaObject::invokeMethod(this, [this, url] {
            setStatus("ready");
            emit assetReady(url);
        }, Qt::QueuedConnection);
    })->start();
}
```

---

## 10. The Spatial Scene Graph

The **spatial scene graph** is the tree of `Node`-derived objects inside a `View3D`. It is
analogous to Qt Quick's 2D scene graph but with 3D transforms.

### 10.1 Node Hierarchy and Transform Inheritance

```
    Scene Graph Transform Hierarchy:

    Node (root) — position (0,0,0) rotation (0,0,0)
    │
    ├── Node (group A) — position(200, 0, 0)
    │   │                                         ← A's children are offset +200 on X
    │   ├── Model "#Cube" — position(0, 50, 0)    ← world pos: (200, 50, 0)
    │   │
    │   └── Model "#Sphere" — position(0, -50, 0) ← world pos: (200, -50, 0)
    │
    └── Node (group B) — position(-200, 0, 0) eulerRotation.y = 45
        │
        └── Model "#Cone" — position(0, 100, 0)   ← world pos: rotated(-200, 100, 0)
```

Key rules:
- A child's `position`, `rotation`, and `scale` are **relative to its parent**.
- `Node.scenePosition` gives the **world-space** position.
- Rotating a parent rotates all children around the parent's origin.
- `Node.visible = false` hides the node **and all descendants**.

### 10.2 Spatial Scene Graph in QML

```qml
// Demonstrates node hierarchy and inherited transforms
View3D {
    anchors.fill: parent

    PerspectiveCamera { position: Qt.vector3d(0, 300, 700) }
    DirectionalLight { eulerRotation.x: -40 }

    // Root group — everything below shares this rotation
    Node {
        id: sceneRoot

        // Slowly rotate entire scene group
        NumberAnimation on eulerRotation.y {
            from: 0; to: 360; duration: 20000; loops: -1
        }

        // Sub-group A: positioned to the right
        Node {
            position: Qt.vector3d(200, 0, 0)

            Model {
                source: "#Cube"
                position: Qt.vector3d(0, 40, 0)
                materials: [PrincipledMaterial { baseColor: "#e74c3c" }]

                // Spins in its own local space
                NumberAnimation on eulerRotation.y {
                    from: 0; to: 360; duration: 3000; loops: -1
                }
            }

            Model {
                source: "#Sphere"
                position: Qt.vector3d(0, -40, 0)
                materials: [PrincipledMaterial {
                    baseColor: "#3498db"; metalness: 0.9; roughness: 0.1
                }]
            }
        }

        // Sub-group B: positioned to the left
        Node {
            position: Qt.vector3d(-200, 0, 0)

            Model {
                source: "#Cone"
                position: Qt.vector3d(0, 80, 0)
                materials: [PrincipledMaterial { baseColor: "#2ecc71" }]
            }

            // Ground plane
            Model {
                source: "#Rectangle"
                position: Qt.vector3d(0, 0, 0)
                eulerRotation.x: -90
                scale: Qt.vector3d(3, 3, 1)
                materials: [PrincipledMaterial {
                    baseColor: "#555"; roughness: 0.8
                }]
            }
        }
    }
}
```

### 10.3 Node Queries from C++

```cpp
// SceneTraversal.cpp — walk the spatial scene graph from C++
#include <QtQuick3D/QQuick3DNode>
#include <QtQuick3D/QQuick3DModel>
#include <QDebug>

// Recursive DFS traversal
void traverseSceneGraph(QQuick3DNode *node, int depth = 0)
{
    if (!node) return;

    QString indent(depth * 2, ' ');
    QString typeName = node->metaObject()->className();

    qDebug().noquote()
        << indent
        << typeName
        << node->objectName()
        << "pos:" << node->position()
        << "scenePos:" << node->scenePosition()
        << "visible:" << node->visible();

    // Recurse into spatial children
    for (QObject *child : node->children()) {
        if (auto *childNode = qobject_cast<QQuick3DNode*>(child))
            traverseSceneGraph(childNode, depth + 1);
    }
}

// Find all models in the scene
QList<QQuick3DModel*> findAllModels(QQuick3DNode *root)
{
    QList<QQuick3DModel*> result;
    if (!root) return result;

    if (auto *model = qobject_cast<QQuick3DModel*>(root))
        result.append(model);

    for (QObject *child : root->children()) {
        if (auto *childNode = qobject_cast<QQuick3DNode*>(child))
            result.append(findAllModels(childNode));
    }
    return result;
}

// Usage:
// QQuick3DNode *sceneRoot = /* get from QML */;
// traverseSceneGraph(sceneRoot);
// auto models = findAllModels(sceneRoot);
// qDebug() << "Total models in scene:" << models.size();
```

### 10.4 Coordinate System

Qt Quick 3D uses a **right-handed coordinate system** with Y-up:

```
        Y (up)
        │
        │
        │
        └──────── X (right)
       /
      /
     Z (toward viewer)
```

- Positive X: right
- Positive Y: up
- Positive Z: toward the camera (out of the screen)

Rotations follow the right-hand rule. `eulerRotation` applies rotations in YXZ order by default.

---

## 11. C++ Integration

### 11.1 Registering C++ Types for QML

```cpp
// main.cpp — register custom C++ types
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QtQuick3D/qquick3d.h>
#include "CameraController.h"
#include "ModelFactory.h"
#include "DynamicLightManager.h"
#include "AsyncModelLoader.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QSurfaceFormat::setDefaultFormat(QQuick3D::idealSurfaceFormat(4));

    // Types decorated with QML_ELEMENT are auto-registered
    // If not using QML_ELEMENT, use qmlRegisterType:
    qmlRegisterType<CameraController>   ("MyApp", 1, 0, "CameraController");
    qmlRegisterType<ModelFactory>       ("MyApp", 1, 0, "ModelFactory");
    qmlRegisterType<DynamicLightManager>("MyApp", 1, 0, "DynamicLightManager");
    qmlRegisterType<AsyncModelLoader>   ("MyApp", 1, 0, "AsyncModelLoader");

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

### 11.2 Accessing QML 3D Objects from C++

```cpp
// SceneManager.cpp — find and manipulate 3D objects from C++
#include <QQmlApplicationEngine>
#include <QtQuick3D/QQuick3DModel>
#include <QtQuick3D/QQuick3DPrincipledMaterial>

void SceneManager::highlightModel(QQmlApplicationEngine &engine,
                                  const QString &modelId)
{
    // Find the root object
    QObject *root = engine.rootObjects().value(0);
    if (!root) return;

    // Find the model by objectName set in QML: Model { objectName: "myBox" }
    QQuick3DModel *model =
        root->findChild<QQuick3DModel*>(modelId);

    if (!model) {
        qWarning() << "Model not found:" << modelId;
        return;
    }

    // Change the material color via C++
    if (auto *mat = qobject_cast<QQuick3DPrincipledMaterial*>(
            model->materials().value(0))) {
        mat->setBaseColor(QColor(255, 215, 0));   // gold highlight
        mat->setEmissiveColor(QColor(60, 40, 0)); // slight glow
    }

    // Move the model
    model->setPosition(model->position() + QVector3D(0, 20, 0));
}
```

---

## 12. Animations and Transforms

Qt Quick's animation system works seamlessly on 3D spatial properties.

```qml
// Full animation example: orbit, bounce, colour shift
Model {
    id: orbitingBall
    source: "#Sphere"
    scale: Qt.vector3d(0.5, 0.5, 0.5)

    // Orbit path using a parent node rotating around Y
    parent: Node {
        position: Qt.vector3d(0, 100, 0)

        NumberAnimation on eulerRotation.y {
            from: 0; to: 360
            duration: 4000
            loops: Animation.Infinite
        }

        // Ball is offset from the rotating pivot
        Model {
            source: "#Sphere"
            position: Qt.vector3d(200, 0, 0)

            // Vertical bounce (local Y)
            SequentialAnimation on position.y {
                loops: Animation.Infinite
                NumberAnimation { to: 60;  duration: 800; easing.type: Easing.OutQuad }
                NumberAnimation { to: 0;   duration: 800; easing.type: Easing.InQuad }
            }

            materials: [
                PrincipledMaterial {
                    id: ballMat
                    roughness: 0.1
                    metalness: 0.8

                    // Colour animation
                    ColorAnimation on baseColor {
                        from: "#e74c3c"; to: "#3498db"
                        duration: 2000
                        loops: Animation.Infinite
                        direction: Animation.Alternate
                    }
                }
            ]
        }
    }
}
```

---

## 13. Complete Working Example

This is a self-contained QML file demonstrating all major Qt Quick 3D concepts together.

```qml
// CompleteSolarSystem.qml — orbiting planets scene
import QtQuick
import QtQuick3D
import QtQuick.Controls

Window {
    id: window
    width: 1280; height: 720
    visible: true
    title: "Qt Quick 3D — Solar System Demo"
    color: "#000010"

    // ── HUD overlay (2D Qt Quick) ──────────────────────────────────────────
    Column {
        z: 1
        anchors { top: parent.top; left: parent.left; margins: 16 }
        spacing: 8

        Text { text: "Qt Quick 3D — Solar System"; color: "white"; font.pixelSize: 18 }
        Text { text: "Drag to orbit  •  Scroll to zoom"; color: "#aaa"; font.pixelSize: 13 }

        Row {
            spacing: 12
            Button {
                text: "Pause"
                onClicked: timeScale = (timeScale === 0) ? 1 : 0
            }
            Slider {
                from: 0.1; to: 5.0; value: 1.0
                onValueChanged: timeScale = value
            }
        }
    }

    property real timeScale: 1.0

    // ── 3D Viewport ────────────────────────────────────────────────────────
    View3D {
        id: view3d
        anchors.fill: parent

        environment: SceneEnvironment {
            backgroundMode: SceneEnvironment.Color
            clearColor: "#000818"
            antialiasingMode: SceneEnvironment.MSAA
            antialiasingQuality: SceneEnvironment.High
        }

        // Camera
        PerspectiveCamera {
            id: camera
            position: Qt.vector3d(0, 400, 1200)
            eulerRotation.x: -18
            fieldOfView: 50
            clipNear: 1; clipFar: 100000
        }

        // Sun (key light source + emissive sphere)
        PointLight {
            position: Qt.vector3d(0, 0, 0)
            color: "#fff8e0"
            brightness: 3.0
            quadraticFade: 0.00002
            castsShadow: true
        }

        Model {
            id: sun
            source: "#Sphere"
            scale: Qt.vector3d(1.5, 1.5, 1.5)

            materials: [
                PrincipledMaterial {
                    baseColor: "#ffcc00"
                    emissiveColor: "#ff8800"
                    emissiveFactor: Qt.vector3d(1.5, 0.6, 0.0)
                    roughness: 1.0
                }
            ]

            // Slow self-rotation
            NumberAnimation on eulerRotation.y {
                from: 0; to: 360; duration: 30000; loops: -1
            }
        }

        // ── Earth orbit ────────────────────────────────────────────────────
        Node {
            id: earthOrbit

            NumberAnimation on eulerRotation.y {
                from: 0; to: 360
                duration: Math.round(8000 / window.timeScale)
                loops: -1
                running: window.timeScale > 0
            }

            Model {
                id: earth
                source: "#Sphere"
                position: Qt.vector3d(500, 0, 0)
                scale: Qt.vector3d(0.5, 0.5, 0.5)

                materials: [
                    PrincipledMaterial {
                        baseColor: "#2266aa"
                        roughness: 0.7
                    }
                ]

                NumberAnimation on eulerRotation.y {
                    from: 0; to: 360; duration: 2000; loops: -1
                }

                // ── Moon ──────────────────────────────────────────────────
                Node {
                    NumberAnimation on eulerRotation.y {
                        from: 0; to: 360; duration: 3000; loops: -1
                    }

                    Model {
                        source: "#Sphere"
                        position: Qt.vector3d(120, 0, 0)
                        scale: Qt.vector3d(0.25, 0.25, 0.25)
                        materials: [
                            PrincipledMaterial { baseColor: "#999"; roughness: 0.9 }
                        ]
                    }
                }
            }
        }

        // ── Mars orbit ─────────────────────────────────────────────────────
        Node {
            id: marsOrbit

            NumberAnimation on eulerRotation.y {
                from: 0; to: 360
                duration: Math.round(15000 / window.timeScale)
                loops: -1
                running: window.timeScale > 0
            }

            Model {
                source: "#Sphere"
                position: Qt.vector3d(800, 0, 0)
                scale: Qt.vector3d(0.35, 0.35, 0.35)

                materials: [
                    PrincipledMaterial { baseColor: "#cc4400"; roughness: 0.85 }
                ]
            }
        }

        // ── Orbit ring guides (Rectangle discs) ───────────────────────────
        Repeater3D {
            model: [500, 800]   // orbit radii

            Model {
                source: "#Rectangle"
                eulerRotation.x: -90
                scale: Qt.vector3d(modelData * 0.02, modelData * 0.02, 1)
                materials: [
                    PrincipledMaterial {
                        baseColor: "#334"
                        opacity: 0.3
                        alphaMode: PrincipledMaterial.Blend
                    }
                ]
            }
        }
    }
}
```

---

## 14. Summary

Qt Quick 3D provides a complete, declarative, and hardware-accelerated 3D rendering system
that integrates naturally into the Qt Quick ecosystem. Here is a concise map of its
fundamental building blocks:

```
┌──────────────────────────────────────────────────────────────────────────────┐
│                    Qt Quick 3D — Fundamentals at a Glance                   │
├─────────────────────┬────────────────────────────────────────────────────────┤
│ Component           │ Role                                                   │
├─────────────────────┼────────────────────────────────────────────────────────┤
│ View3D              │ The 3D viewport, a QQuickItem. Bridge between 2D and   │
│                     │ 3D worlds. Hosts camera, lights, and scene nodes.      │
├─────────────────────┼────────────────────────────────────────────────────────┤
│ PerspectiveCamera   │ Defines the eye-point and projection frustum.          │
│                     │ fieldOfView, clipNear/Far control the viewing volume.  │
├─────────────────────┼────────────────────────────────────────────────────────┤
│ DirectionalLight    │ Infinite-distance parallel light (like the sun).       │
│ PointLight          │ Omnidirectional point source with distance attenuation.│
│ SpotLight           │ Cone-shaped directed light with inner/outer angles.    │
├─────────────────────┼────────────────────────────────────────────────────────┤
│ Model               │ Renderable object: geometry (source) + material list.  │
│                     │ Built-ins: #Cube #Sphere #Cylinder #Cone #Rectangle    │
│                     │ Imported: .glb (glTF 2.0) or pre-baked .mesh files     │
├─────────────────────┼────────────────────────────────────────────────────────┤
│ PrincipledMaterial  │ PBR material: baseColor, metalness, roughness,         │
│                     │ texture maps (baseColorMap, normalMap, roughnessMap)   │
├─────────────────────┼────────────────────────────────────────────────────────┤
│ Node                │ Base class for all spatial scene graph elements.       │
│                     │ Provides position/rotation/scale with transform        │
│                     │ inheritance through the parent–child hierarchy.        │
├─────────────────────┼────────────────────────────────────────────────────────┤
│ Spatial Scene Graph │ Tree of Node objects. Transforms are inherited from    │
│                     │ parent to child. Right-handed, Y-up coordinate system. │
├─────────────────────┼────────────────────────────────────────────────────────┤
│ SceneEnvironment    │ Global scene settings: background, MSAA, IBL probes,   │
│                     │ tonemapping, ambient occlusion.                        │
├─────────────────────┼────────────────────────────────────────────────────────┤
│ C++ Integration     │ QQuick3DNode, QQuick3DModel, QQuick3DPrincipledMaterial│
│                     │ are subclassable QObjects. Register with QML_ELEMENT.  │
│                     │ Use findChild<>() to locate scene objects at runtime.  │
└─────────────────────┴────────────────────────────────────────────────────────┘
```

**Key takeaways:**

1. `View3D` is a first-class `QQuickItem` — 3D content and 2D Qt Quick UI can be freely mixed.
2. The **spatial scene graph** uses transform inheritance: moving a parent `Node` moves all
   its children, enabling clean grouping and hierarchical animation.
3. `PerspectiveCamera` and `DirectionalLight` are standard `Node`-derived objects, meaning
   they support all Qt Quick animation and binding mechanisms out of the box.
4. glTF 2.0 (`.glb`) is the recommended asset format; use the `balsam` tool for build-time
   conversion to Qt's optimised `.mesh` format in production.
5. Qt Quick 3D's **RHI backend** provides portability across OpenGL, Vulkan, Metal, and
   Direct3D — write once, render everywhere.
6. C++ integration follows the standard Qt/QML pattern: subclass `QQuick3DNode` or its
   derived types, register with `QML_ELEMENT`, and manipulate 3D objects via the
   familiar property/signal system.

---

*Document generated for Qt 6.x. Some APIs (e.g., `Loader3D`, `Repeater3D`) require Qt 6.4+.*