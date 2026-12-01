# 44. Responsive & Adaptive Layouts in Qt

- **Section 2** — `devicePixelRatio`: querying DPR in both QML and C++, DPR-aware image loading (`@2x`/`@3x`), and an ASCII grid showing logical vs physical pixel mapping.
- **Section 3** — `Qt.ScreenOrientation`: a C++ `ScreenOrientationWatcher` class, QML orientation detection via `width > height`, and an ASCII diagram of portrait-to-landscape layout switching.
- **Section 4** — Breakpoints with `Layout.preferredWidth`: a reusable C++ `BreakpointManager` singleton, inline QML breakpoints, and an ASCII illustration of 1→2→3 column grid transitions.
- **Section 5** — Multi-form-factor patterns: Master-Detail (StackView ↔ RowLayout), Responsive Navigation (bottom bar → rail → drawer), and a Fluid Typography scaler combining DPR with breakpoints.
- **Section 6** — A complete integrated application wiring all concepts into one `AdaptiveApp` C++ singleton with a corresponding QML root.
- **Section 7** — A concise prose summary of all four mechanisms and the central architectural principle.


> **Topics covered:** Screen density (`Qt.application.devicePixelRatio`), `Qt.ScreenOrientation`,
> `Layout.preferredWidth` with breakpoints, and multi-form-factor design patterns.

---

## Table of Contents

1. [Introduction](#1-introduction)
2. [Screen Density and devicePixelRatio](#2-screen-density-and-devicepixelratio)
3. [Screen Orientation](#3-screen-orientation)
4. [Layout Breakpoints with Layout.preferredWidth](#4-layout-breakpoints-with-layoutpreferredwidth)
5. [Multi-Form-Factor Design Patterns](#5-multi-form-factor-design-patterns)
6. [Putting It All Together – A Complete Adaptive UI](#6-putting-it-all-together--a-complete-adaptive-ui)
7. [Summary](#7-summary)

---

## 1. Introduction

Modern Qt applications must run on a wide range of devices: desktop monitors, laptops, tablets,
and smartphones — each with different screen sizes, pixel densities, and orientations. Qt provides
a rich toolkit to handle this challenge through:

- **High-DPI awareness** via `Qt.application.devicePixelRatio` (QML) and `QGuiApplication`
  device pixel ratio APIs (C++).
- **Orientation-aware layouts** using `Qt.ScreenOrientation` and the `Screen` attached property.
- **Breakpoint-driven sizing** using `Layout.preferredWidth`, `Layout.fillWidth`, and conditional
  property bindings.
- **Form-factor patterns** such as master-detail, stacked navigation, and responsive grid layouts.

The goal is a single codebase that looks and feels native on every target, adapting both visually
and structurally to the available space.

---

## 2. Screen Density and devicePixelRatio

### 2.1 Concept

Physical screen pixels and logical (device-independent) pixels diverge on high-DPI displays.
A 4K monitor might report 3840 × 2160 physical pixels but present a logical resolution of
1920 × 1080. The ratio between them is the **device pixel ratio** (DPR).

```
Physical pixels = Logical pixels × devicePixelRatio

Example:
  Logical size  : 200 × 100 px
  DPR           : 2.0  (Retina / HiDPI)
  Physical size : 400 × 200 px
```

Qt's layout engine works in **logical pixels** automatically, so most layouts just work.
You must care about DPR when:

- Loading raster images (you want the @2x / @3x variant).
- Painting on a `QQuickPaintedItem` or `QPainter` canvas.
- Performing hit-testing or geometry math against raw framebuffer coordinates.

### 2.2 Querying DPR in QML

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Window 2.15

Window {
    id: root
    visible: true
    width: 800; height: 600
    title: "DPR Demo"

    Text {
        anchors.centerIn: parent
        font.pixelSize: 18
        text: {
            var dpr = Qt.application.devicePixelRatio;
            return "Device Pixel Ratio: " + dpr.toFixed(2)
                 + "\nPhysical: " + (width * dpr) + " × " + (height * dpr)
                 + "\nLogical:  " + width + " × " + height;
        }
    }
}
```

### 2.3 Querying DPR in C++

```cpp
// main.cpp
#include <QGuiApplication>
#include <QScreen>
#include <QDebug>

int main(int argc, char *argv[])
{
    // Enable high-DPI scaling BEFORE constructing QGuiApplication
    QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);

    QGuiApplication app(argc, argv);

    // Per-application DPR (primary screen)
    qreal appDpr = app.devicePixelRatio();
    qDebug() << "App DPR:" << appDpr;

    // Per-screen DPR (iterate all screens)
    const auto screens = app.screens();
    for (const QScreen *screen : screens) {
        qDebug() << "Screen:" << screen->name()
                 << "  DPR:"  << screen->devicePixelRatio()
                 << "  Size:" << screen->size()           // logical
                 << "  PhysicalSize:" << screen->physicalSize(); // mm
    }

    // ... load QML engine, show window, etc.
    return app.exec();
}
```

### 2.4 DPR-Aware Image Loading

Qt automatically selects `@2x` / `@3x` suffixed images when high-DPI scaling is active,
provided they exist alongside the base asset.

```
assets/
  icon.png          ← 32×32 px  (1× base)
  icon@2x.png       ← 64×64 px  (2× HiDPI)
  icon@3x.png       ← 96×96 px  (3× UHD)
```

```qml
Image {
    source: "qrc:/assets/icon.png"   // Qt picks @2x / @3x automatically
    width:  32                        // Always specify in LOGICAL pixels
    height: 32
    smooth: true
}
```

For manual control in C++:

```cpp
// ImageLoader.cpp
#include <QImage>
#include <QScreen>
#include <QGuiApplication>

QImage loadDprImage(const QString &basePath)
{
    qreal dpr = QGuiApplication::primaryScreen()->devicePixelRatio();

    QString path;
    if (dpr >= 3.0)
        path = basePath.chopped(4) + "@3x.png";  // strip .png, add suffix
    else if (dpr >= 2.0)
        path = basePath.chopped(4) + "@2x.png";
    else
        path = basePath;

    QImage img(path);
    img.setDevicePixelRatio(dpr);   // CRITICAL: mark the image with its DPR
    return img;
}
```

### 2.5 ASCII Illustration – Logical vs Physical Pixels

```
 devicePixelRatio = 1 (standard)          devicePixelRatio = 2 (HiDPI / Retina)
 ┌─────────────────────────┐              ┌─────────────────────────────────────────────┐
 │  Logical grid           │              │  Logical grid (same size to the user)       │
 │  ┌───┬───┬───┬───┐      │              │  ┌───┬───┬───┬───┐                          │
 │  │ L │ L │ L │ L │      │              │  │ L │ L │ L │ L │                          │
 │  ├───┼───┼───┼───┤      │              │  ├───┼───┼───┼───┤                          │
 │  │ L │ L │ L │ L │      │              │  │ L │ L │ L │ L │                          │
 │  └───┴───┴───┴───┘      │              │  └───┴───┴───┴───┘                          │
 │  4×2 logical pixels     │              │  4×2 logical pixels                         │
 │                         │              │                                             │
 │  Physical = Logical     │              │  Physical grid (4× more pixels)             │
 │  ┌─┬─┬─┬─┐              │              │  ┌─┬─┬─┬─┬─┬─┬─┬─┐                          │
 │  │P│P│P│P│              │              │  │P│P│P│P│P│P│P│P│                          │
 │  ├─┼─┼─┼─┤              │              │  ├─┼─┼─┼─┼─┼─┼─┼─┤                          │
 │  │P│P│P│P│              │              │  │P│P│P│P│P│P│P│P│                          │
 │  └─┴─┴─┴─┘              │              │  ├─┼─┼─┼─┼─┼─┼─┼─┤                          │
 │  4×2 physical pixels    │              │  │P│P│P│P│P│P│P│P│                          │
 └─────────────────────────┘              │  ├─┼─┼─┼─┼─┼─┼─┼─┤                          │
                                          │  │P│P│P│P│P│P│P│P│                          │
                                          │  └─┴─┴─┴─┴─┴─┴─┴─┘                          │
                                          │  8×4 physical pixels                        │
                                          └─────────────────────────────────────────────┘

  L = one logical pixel     P = one physical pixel
```

---

## 3. Screen Orientation

### 3.1 Concept

`Qt.ScreenOrientation` is an enum that describes how the screen is physically rotated relative
to its natural (primary) orientation. Applications need to react to orientation changes to
rearrange their layouts — typically switching between portrait (tall) and landscape (wide) stacking.

The relevant enum values are:

| Value | Description |
|---|---|
| `Qt.PrimaryOrientation` | Device's default / natural orientation |
| `Qt.LandscapeOrientation` | 90° counter-clockwise from primary |
| `Qt.PortraitOrientation` | 0° (or 180°) — tall/narrow |
| `Qt.InvertedLandscapeOrientation` | 90° clockwise from primary |
| `Qt.InvertedPortraitOrientation` | 180° upside down |

### 3.2 Detecting Orientation in QML

```qml
// OrientationAware.qml
import QtQuick 2.15
import QtQuick.Window 2.15
import QtQuick.Layouts 1.15

Window {
    id: root
    visible: true
    width:  Screen.desktopAvailableWidth  * 0.5
    height: Screen.desktopAvailableHeight * 0.5

    // True when the window is wider than it is tall
    readonly property bool isLandscape: width > height

    // Reacts to BOTH window resizing AND real device rotation
    onIsLandscapeChanged: console.log("Layout switched to",
                                      isLandscape ? "Landscape" : "Portrait")

    RowLayout {
        // Dynamically switch between horizontal (landscape) and
        // vertical (portrait) arrangement
        anchors.fill: parent
        spacing: 8
        layoutDirection: root.isLandscape ? Qt.LeftToRight : Qt.LeftToRight

        // Sidebar – narrow in landscape, full-width strip in portrait
        Rectangle {
            id: sidebar
            color: "#2c3e50"
            Layout.preferredWidth:  root.isLandscape ? 200 : parent.width
            Layout.preferredHeight: root.isLandscape ? parent.height : 60
            Layout.fillHeight: root.isLandscape
            Layout.fillWidth:  !root.isLandscape
        }

        // Content area – fills remaining space
        Rectangle {
            color: "#ecf0f1"
            Layout.fillWidth:  true
            Layout.fillHeight: true
        }
    }
}
```

### 3.3 Listening to Orientation Changes in C++

```cpp
// ScreenOrientationWatcher.h
#pragma once
#include <QObject>
#include <QScreen>

class ScreenOrientationWatcher : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool isLandscape READ isLandscape NOTIFY orientationChanged)

public:
    explicit ScreenOrientationWatcher(QScreen *screen, QObject *parent = nullptr)
        : QObject(parent), m_screen(screen)
    {
        connect(screen, &QScreen::orientationChanged,
                this,   &ScreenOrientationWatcher::onOrientationChanged);

        // Activate orientation tracking on this screen
        screen->setOrientationUpdateMask(
            Qt::LandscapeOrientation |
            Qt::PortraitOrientation  |
            Qt::InvertedLandscapeOrientation |
            Qt::InvertedPortraitOrientation);
    }

    bool isLandscape() const
    {
        Qt::ScreenOrientation o = m_screen->orientation();
        return o == Qt::LandscapeOrientation ||
               o == Qt::InvertedLandscapeOrientation;
    }

signals:
    void orientationChanged(Qt::ScreenOrientation orientation);

private slots:
    void onOrientationChanged(Qt::ScreenOrientation orientation)
    {
        qDebug() << "New orientation:" << orientation;
        emit orientationChanged(orientation);
    }

private:
    QScreen *m_screen;
};
```

### 3.4 ASCII Illustration – Portrait vs Landscape Layout

```
 PORTRAIT (height > width)            LANDSCAPE (width > height)
 ┌──────────────────┐                 ┌───────────────────────────────────┐
 │ ┌──────────────┐ │                 │ ┌───────┐ ┌─────────────────────┐ │
 │ │   Top Bar    │ │                 │ │       │ │                     │ │
 │ │  (nav strip) │ │                 │ │  Side │ │    Main Content     │ │
 │ └──────────────┘ │                 │ │  Bar  │ │                     │ │
 │ ┌──────────────┐ │                 │ │       │ │                     │ │
 │ │              │ │                 │ │       │ │                     │ │
 │ │    Main      │ │                 │ │       │ │                     │ │
 │ │   Content    │ │                 │ └───────┘ └─────────────────────┘ │
 │ │              │ │                 └───────────────────────────────────┘
 │ │              │ │                    Nav becomes a left sidebar
 │ └──────────────┘ │                    Content expands horizontally
 └──────────────────┘
   Nav collapses to a
   horizontal top strip
```

---

## 4. Layout Breakpoints with `Layout.preferredWidth`

### 4.1 Concept

Breakpoints are threshold values of available width (or height) at which the layout structure
changes — a technique borrowed from CSS responsive design. In Qt Quick Layouts, you express
breakpoints by binding `Layout.preferredWidth`, `Layout.preferredHeight`, `Layout.fillWidth`,
and visibility to the parent's current size.

Common breakpoints for form factors:

```
Width < 480  px  →  Phone (single column)
480–768      px  →  Tablet portrait / small tablet
768–1024     px  →  Tablet landscape / small desktop
> 1024       px  →  Desktop (sidebar + multi-column)
```

### 4.2 Breakpoint Helper Object (C++ / QML)

Define a reusable C++ class that exposes named breakpoints as properties:

```cpp
// BreakpointManager.h
#pragma once
#include <QObject>
#include <QQmlEngine>

class BreakpointManager : public QObject
{
    Q_OBJECT
    QML_ELEMENT                     // Qt 6: registers for QML as "BreakpointManager"

    Q_PROPERTY(int  windowWidth  READ windowWidth  WRITE setWindowWidth
               NOTIFY windowWidthChanged)
    Q_PROPERTY(bool isPhone      READ isPhone      NOTIFY windowWidthChanged)
    Q_PROPERTY(bool isTablet     READ isTablet     NOTIFY windowWidthChanged)
    Q_PROPERTY(bool isDesktop    READ isDesktop    NOTIFY windowWidthChanged)

public:
    explicit BreakpointManager(QObject *parent = nullptr) : QObject(parent) {}

    int  windowWidth() const { return m_width; }
    bool isPhone()     const { return m_width < 480; }
    bool isTablet()    const { return m_width >= 480 && m_width < 1024; }
    bool isDesktop()   const { return m_width >= 1024; }

    void setWindowWidth(int w)
    {
        if (m_width == w) return;
        m_width = w;
        emit windowWidthChanged();
    }

signals:
    void windowWidthChanged();

private:
    int m_width = 800;
};
```

### 4.3 Using Breakpoints in QML

```qml
// AdaptiveGrid.qml
import QtQuick 2.15
import QtQuick.Layouts 1.15
import MyApp 1.0     // registers BreakpointManager via QML_ELEMENT

Window {
    id: root
    visible: true
    width: 900; height: 600

    BreakpointManager {
        id: bp
        windowWidth: root.width   // keeps breakpoints in sync with window
    }

    GridLayout {
        anchors.fill: parent
        anchors.margins: 12

        // Phone:   1 column
        // Tablet:  2 columns
        // Desktop: 3 columns
        columns: bp.isPhone ? 1 : bp.isTablet ? 2 : 3

        rowSpacing:    8
        columnSpacing: 8

        Repeater {
            model: 6
            delegate: Rectangle {
                color: Qt.rgba(0.2 + index * 0.1, 0.5, 0.8, 1)
                radius: 6

                // Each card fills its column equally
                Layout.fillWidth:        true
                Layout.preferredHeight:  120

                Text {
                    anchors.centerIn: parent
                    text:  "Card " + (index + 1)
                    color: "white"
                    font.pixelSize: 14
                }
            }
        }
    }

    // Live breakpoint label
    Text {
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
        anchors.bottomMargin: 6
        text: bp.isPhone ? "● Phone" : bp.isTablet ? "● Tablet" : "● Desktop"
        color: "#555"
        font.pixelSize: 12
    }
}
```

### 4.4 Manual Breakpoints Without a Helper Class

For simpler cases, bind directly to `width` inside QML:

```qml
// InlineBreakpoints.qml
import QtQuick 2.15
import QtQuick.Layouts 1.15

Item {
    id: root

    // Inline breakpoint expressions
    readonly property bool narrow: width < 600
    readonly property bool wide:   width >= 1024

    RowLayout {
        anchors.fill: parent

        // Sidebar: hidden on narrow screens, 200 px on medium, 280 px on wide
        Rectangle {
            id: sidebar
            visible: !root.narrow
            color: "#34495e"

            Layout.preferredWidth:  root.wide ? 280 : 200
            Layout.fillHeight: true

            Text {
                anchors.centerIn: parent
                text: "Sidebar\n" + sidebar.width + " px"
                color: "white"
                horizontalAlignment: Text.AlignHCenter
            }
        }

        // Main content: always visible, fills remaining width
        Rectangle {
            color: "#bdc3c7"
            Layout.fillWidth:  true
            Layout.fillHeight: true

            Text {
                anchors.centerIn: parent
                text: "Content\n" + parent.width + " px"
                horizontalAlignment: Text.AlignHCenter
            }
        }
    }
}
```

### 4.5 ASCII Illustration – Breakpoint Column Changes

```
  root.width < 480  (Phone – 1 column)
  ┌──────────────────────────┐
  │ ┌──────────────────────┐ │
  │ │       Card 1         │ │
  │ └──────────────────────┘ │
  │ ┌──────────────────────┐ │
  │ │       Card 2         │ │
  │ └──────────────────────┘ │
  │ ┌──────────────────────┐ │
  │ │       Card 3         │ │
  │ └──────────────────────┘ │
  └──────────────────────────┘

  root.width 480–1024  (Tablet – 2 columns)
  ┌──────────────────────────────────────┐
  │ ┌─────────────┐  ┌─────────────┐     │
  │ │   Card 1    │  │   Card 2    │     │
  │ └─────────────┘  └─────────────┘     │
  │ ┌─────────────┐  ┌─────────────┐     │
  │ │   Card 3    │  │   Card 4    │     │
  │ └─────────────┘  └─────────────┘     │
  └──────────────────────────────────────┘

  root.width >= 1024  (Desktop – 3 columns)
  ┌─────────────────────────────────────────────────┐
  │ ┌──────────┐  ┌──────────┐  ┌──────────┐        │
  │ │  Card 1  │  │  Card 2  │  │  Card 3  │        │
  │ └──────────┘  └──────────┘  └──────────┘        │
  │ ┌──────────┐  ┌──────────┐  ┌──────────┐        │
  │ │  Card 4  │  │  Card 5  │  │  Card 6  │        │
  │ └──────────┘  └──────────┘  └──────────┘        │
  └─────────────────────────────────────────────────┘
```

---

## 5. Multi-Form-Factor Design Patterns

### 5.1 The Master-Detail Pattern

On narrow screens (phones) master and detail are separate full-screen pages pushed onto a
`StackView`. On wide screens they appear side-by-side.

```cpp
// MasterDetailController.h
#pragma once
#include <QObject>
#include <QQmlEngine>

class MasterDetailController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(int  currentIndex  READ currentIndex  WRITE setCurrentIndex
               NOTIFY currentIndexChanged)
    Q_PROPERTY(bool splitView     READ splitView     NOTIFY splitViewChanged)

public:
    explicit MasterDetailController(QObject *p = nullptr) : QObject(p) {}

    int  currentIndex() const { return m_index; }
    bool splitView()    const { return m_splitView; }

    // Called from QML when window width changes
    Q_INVOKABLE void updateLayout(int windowWidth)
    {
        bool split = windowWidth >= 768;
        if (split != m_splitView) {
            m_splitView = split;
            emit splitViewChanged();
        }
    }

    void setCurrentIndex(int i)
    {
        if (m_index == i) return;
        m_index = i;
        emit currentIndexChanged();
    }

signals:
    void currentIndexChanged();
    void splitViewChanged();

private:
    int  m_index     = -1;
    bool m_splitView = false;
};
```

```qml
// MasterDetailView.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import MyApp 1.0

Window {
    id: root
    visible: true
    width: 900; height: 600

    MasterDetailController {
        id: ctrl
    }

    onWidthChanged: ctrl.updateLayout(root.width)
    Component.onCompleted: ctrl.updateLayout(root.width)

    // ── Split view (tablet / desktop) ───────────────────────────────────────
    RowLayout {
        anchors.fill: parent
        visible: ctrl.splitView
        spacing: 0

        // Master list
        ListView {
            id: masterList
            Layout.preferredWidth: 260
            Layout.fillHeight: true
            model: ["Item Alpha", "Item Beta", "Item Gamma",
                    "Item Delta", "Item Epsilon"]
            delegate: ItemDelegate {
                width:  ListView.view.width
                text:   modelData
                highlighted: ctrl.currentIndex === index
                onClicked: ctrl.currentIndex = index
            }
        }

        Rectangle { width: 1; Layout.fillHeight: true; color: "#ccc" }   // divider

        // Detail pane
        DetailPane {
            Layout.fillWidth:  true
            Layout.fillHeight: true
            selectedIndex: ctrl.currentIndex
        }
    }

    // ── Stack view (phone) ──────────────────────────────────────────────────
    StackView {
        id: stack
        anchors.fill: parent
        visible: !ctrl.splitView

        initialItem: masterPage

        Component {
            id: masterPage
            ListView {
                model: ["Item Alpha", "Item Beta", "Item Gamma",
                        "Item Delta", "Item Epsilon"]
                delegate: ItemDelegate {
                    width: ListView.view.width
                    text:  modelData
                    onClicked: {
                        ctrl.currentIndex = index;
                        stack.push(detailPage);
                    }
                }
            }
        }

        Component {
            id: detailPage
            DetailPane { selectedIndex: ctrl.currentIndex }
        }
    }
}
```

### 5.2 The Responsive Navigation Pattern

```qml
// ResponsiveNav.qml – bottom bar on phone, rail on tablet, full drawer on desktop
import QtQuick 2.15
import QtQuick.Controls 2.15 as QQC2
import QtQuick.Layouts 1.15

Window {
    id: root
    visible: true
    width: 1024; height: 700

    readonly property bool isPhone:   width < 480
    readonly property bool isTablet:  width >= 480  && width < 1024
    readonly property bool isDesktop: width >= 1024

    // ── Desktop: persistent left drawer ────────────────────────────────────
    QQC2.Drawer {
        id: navDrawer
        width: 240
        height: root.height
        modal: false
        interactive: false          // can't be swiped closed on desktop
        position: root.isDesktop ? 1.0 : 0.0   // always open on desktop

        visible: root.isDesktop

        ColumnLayout {
            anchors { fill: parent; margins: 12 }
            spacing: 4

            Repeater {
                model: ["Home", "Search", "Library", "Settings"]
                delegate: QQC2.ItemDelegate {
                    text: modelData
                    Layout.fillWidth: true
                }
            }
        }
    }

    // ── Tablet: left navigation rail (icons only) ───────────────────────────
    Column {
        id: navRail
        visible: root.isTablet
        width: 72
        height: root.height
        anchors.left: parent.left

        Repeater {
            model: ["\u2302", "\u2315", "\u2661", "\u2699"]   // unicode icons
            delegate: Rectangle {
                width: 72; height: 72
                color: "transparent"
                Text {
                    anchors.centerIn: parent
                    text: modelData
                    font.pixelSize: 26
                }
            }
        }
    }

    // ── Phone: bottom tab bar ────────────────────────────────────────────────
    QQC2.TabBar {
        id: bottomBar
        visible: root.isPhone
        anchors { bottom: parent.bottom; left: parent.left; right: parent.right }

        QQC2.TabButton { text: "Home"     }
        QQC2.TabButton { text: "Search"   }
        QQC2.TabButton { text: "Library"  }
        QQC2.TabButton { text: "Settings" }
    }

    // ── Content area ────────────────────────────────────────────────────────
    Rectangle {
        anchors {
            left:   root.isDesktop ? navDrawer.right
                  : root.isTablet  ? navRail.right
                  : parent.left
            right:  parent.right
            top:    parent.top
            bottom: root.isPhone ? bottomBar.top : parent.bottom
        }
        color: "#f5f5f5"
        Text {
            anchors.centerIn: parent
            font.pixelSize: 18
            text: root.isPhone   ? "Phone layout"
                : root.isTablet  ? "Tablet layout"
                : "Desktop layout"
        }
    }
}
```

### 5.3 ASCII Illustration – Three Navigation Patterns

```
 PHONE                   TABLET                    DESKTOP
 (width < 480)           (480 ≤ width < 1024)      (width ≥ 1024)

 ┌─────────────┐        ┌───┬────────────────┐    ┌──────────┬──────────────────┐
 │             │        │ ● │                │    │ Home     │                  │
 │   Content   │        │ ● │    Content     │    │ Search   │    Content       │
 │    Area     │        │ ● │     Area       │    │ Library  │     Area         │
 │             │        │ ● │                │    │ Settings │                  │
 │             │        │   │                │    │          │                  │
 ├──┬──┬──┬────┤        └───┴────────────────┘    └──────────┴──────────────────┘
 │🏠│🔍 │♡│⚙   │
 └──┴──┴──┴────┘
  Bottom TabBar          Icon Rail (left)           Full Nav Drawer (left)
```

### 5.4 The Fluid Typography Pattern (DPR + Breakpoint Combined)

```cpp
// FontScaler.h
#pragma once
#include <QObject>
#include <QQmlEngine>

class FontScaler : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(qreal scale READ scale NOTIFY scaleChanged)

public:
    explicit FontScaler(QObject *parent = nullptr) : QObject(parent) {}

    qreal scale() const { return m_scale; }

    Q_INVOKABLE void update(int windowWidth, qreal dpr)
    {
        // Base scale from DPR
        qreal base = 1.0;
        if      (dpr >= 3.0) base = 1.15;
        else if (dpr >= 2.0) base = 1.05;

        // Modulate by window width breakpoint
        qreal bp = (windowWidth < 480)  ? 0.85 :
                   (windowWidth < 768)  ? 0.95 :
                   (windowWidth < 1024) ? 1.00 : 1.10;

        qreal newScale = base * bp;
        if (!qFuzzyCompare(newScale, m_scale)) {
            m_scale = newScale;
            emit scaleChanged();
        }
    }

signals:
    void scaleChanged();

private:
    qreal m_scale = 1.0;
};
```

```qml
// FluidTypography.qml
import QtQuick 2.15
import MyApp 1.0

Window {
    id: root
    visible: true
    width: 900; height: 600

    FontScaler {
        id: fs
    }

    onWidthChanged:    fs.update(root.width, Qt.application.devicePixelRatio)
    Component.onCompleted: fs.update(root.width, Qt.application.devicePixelRatio)

    Column {
        anchors.centerIn: parent
        spacing: 12

        Text {
            text: "Display Heading"
            font.pixelSize: Math.round(32 * fs.scale)
            font.weight: Font.Bold
        }
        Text {
            text: "Section Title"
            font.pixelSize: Math.round(22 * fs.scale)
        }
        Text {
            text: "Body copy at comfortable reading size."
            font.pixelSize: Math.round(15 * fs.scale)
        }
        Text {
            text: "Caption / metadata"
            font.pixelSize: Math.round(11 * fs.scale)
            color: "#777"
        }
    }
}
```

---

## 6. Putting It All Together – A Complete Adaptive UI

The following example wires every concept into a single self-contained application.

```cpp
// AdaptiveApp.h – the root C++ controller exposed to QML
#pragma once
#include <QObject>
#include <QQmlEngine>
#include <QtGlobal>

class AdaptiveApp : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Device-pixel ratio (set once at startup)
    Q_PROPERTY(qreal dpr         READ dpr         CONSTANT)

    // Live window dimensions
    Q_PROPERTY(int   windowWidth  READ windowWidth  WRITE setWindowWidth
               NOTIFY layoutChanged)
    Q_PROPERTY(int   windowHeight READ windowHeight WRITE setWindowHeight
               NOTIFY layoutChanged)

    // Derived breakpoint booleans
    Q_PROPERTY(bool isPhone    READ isPhone    NOTIFY layoutChanged)
    Q_PROPERTY(bool isTablet   READ isTablet   NOTIFY layoutChanged)
    Q_PROPERTY(bool isDesktop  READ isDesktop  NOTIFY layoutChanged)
    Q_PROPERTY(bool isLandscape READ isLandscape NOTIFY layoutChanged)

    // Derived metrics
    Q_PROPERTY(int  sidebarWidth   READ sidebarWidth   NOTIFY layoutChanged)
    Q_PROPERTY(int  contentColumns READ contentColumns NOTIFY layoutChanged)
    Q_PROPERTY(qreal fontScale     READ fontScale      NOTIFY layoutChanged)

public:
    explicit AdaptiveApp(QObject *parent = nullptr)
        : QObject(parent)
        , m_dpr(qGuiApp->devicePixelRatio())
    {}

    qreal dpr()         const { return m_dpr; }
    int   windowWidth() const { return m_w; }
    int   windowHeight()const { return m_h; }

    bool  isPhone()     const { return m_w < 480; }
    bool  isTablet()    const { return m_w >= 480  && m_w < 1024; }
    bool  isDesktop()   const { return m_w >= 1024; }
    bool  isLandscape() const { return m_w > m_h; }

    int   sidebarWidth() const
    {
        if (isPhone())   return 0;
        if (isTablet())  return 64;
        return 240;
    }

    int   contentColumns() const
    {
        if (isPhone())  return 1;
        if (isTablet()) return 2;
        return 3;
    }

    qreal fontScale() const
    {
        qreal base = (m_dpr >= 2.0) ? 1.05 : 1.0;
        if (isPhone())  return base * 0.9;
        if (isTablet()) return base * 1.0;
        return base * 1.1;
    }

    void setWindowWidth(int w)  { if (m_w!=w){ m_w=w; emit layoutChanged(); } }
    void setWindowHeight(int h) { if (m_h!=h){ m_h=h; emit layoutChanged(); } }

signals:
    void layoutChanged();

private:
    qreal m_dpr = 1.0;
    int   m_w   = 800;
    int   m_h   = 600;
};
```

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15 as QQC2
import QtQuick.Layouts 1.15
import MyApp 1.0

Window {
    id: root
    visible: true
    width:  900
    height: 600
    title:  "Adaptive Layout Demo"

    // Keep AdaptiveApp in sync with actual window dimensions
    onWidthChanged:  AdaptiveApp.windowWidth  = root.width
    onHeightChanged: AdaptiveApp.windowHeight = root.height
    Component.onCompleted: {
        AdaptiveApp.windowWidth  = root.width;
        AdaptiveApp.windowHeight = root.height;
    }

    RowLayout {
        anchors.fill: parent
        spacing: 0

        // ── Navigation sidebar / rail ──────────────────────────────────────
        Rectangle {
            visible: !AdaptiveApp.isPhone
            color: "#2c3e50"
            Layout.preferredWidth:  AdaptiveApp.sidebarWidth
            Layout.fillHeight: true

            Column {
                anchors { top: parent.top; horizontalCenter: parent.horizontalCenter }
                anchors.topMargin: 20
                spacing: 4

                Repeater {
                    model: AdaptiveApp.isDesktop
                           ? ["Home", "Dashboard", "Reports", "Settings"]
                           : ["🏠", "📊", "📋", "⚙"]
                    delegate: QQC2.ItemDelegate {
                        text:  modelData
                        width: AdaptiveApp.sidebarWidth - 8
                        QQC2.ToolTip.visible: AdaptiveApp.isTablet && hovered
                        QQC2.ToolTip.text:   ["Home","Dashboard","Reports","Settings"][index]
                    }
                }
            }
        }

        // ── Main content grid ─────────────────────────────────────────────
        GridLayout {
            Layout.fillWidth:  true
            Layout.fillHeight: true

            columns:      AdaptiveApp.contentColumns
            rowSpacing:   12
            columnSpacing: 12
            Layout.margins: 16

            Repeater {
                model: 6
                delegate: Rectangle {
                    radius: 8
                    color:  Qt.hsla(index / 6.0, 0.55, 0.65, 1)
                    Layout.fillWidth: true
                    Layout.preferredHeight: 100

                    Text {
                        anchors.centerIn: parent
                        text: "Card " + (index + 1)
                        font.pixelSize: Math.round(14 * AdaptiveApp.fontScale)
                        color: "white"
                        font.bold: true
                    }
                }
            }
        }
    }

    // ── Phone bottom navigation ───────────────────────────────────────────
    QQC2.TabBar {
        visible: AdaptiveApp.isPhone
        anchors { bottom: parent.bottom; left: parent.left; right: parent.right }
        QQC2.TabButton { text: "Home"      }
        QQC2.TabButton { text: "Dashboard" }
        QQC2.TabButton { text: "Reports"   }
        QQC2.TabButton { text: "Settings"  }
    }

    // ── Status overlay ────────────────────────────────────────────────────
    Rectangle {
        anchors { bottom: parent.bottom; right: parent.right }
        anchors.margins: 8
        color: "#80000000"; radius: 4
        width: statusText.implicitWidth + 12
        height: 24
        Text {
            id: statusText
            anchors.centerIn: parent
            color: "white"
            font.pixelSize: 11
            text: (AdaptiveApp.isPhone   ? "Phone"
                :  AdaptiveApp.isTablet  ? "Tablet"
                :  "Desktop")
                + "  |  DPR " + AdaptiveApp.dpr.toFixed(1)
                + "  |  " + AdaptiveApp.contentColumns + " col"
                + "  |  " + (AdaptiveApp.isLandscape ? "Landscape" : "Portrait")
        }
    }
}
```

### Complete Flow ASCII Diagram

```
 ┌─────────────────────────────────────────────────────────────────────────┐
 │                        Qt Application Startup                           │
 │                                                                         │
 │  QGuiApplication ──► reads QScreen::devicePixelRatio ──► AdaptiveApp    │
 │                                                                         │
 │  Window resized / rotated                                               │
 │       │                                                                 │
 │       ▼                                                                 │
 │  onWidthChanged / onHeightChanged                                       │
 │       │                                                                 │
 │       ▼                                                                 │
 │  AdaptiveApp.windowWidth = root.width  ──► layoutChanged signal         │
 │                                                 │                       │
 │              ┌──────────────────────────────────┤                       │
 │              │              │                   │                       │
 │              ▼              ▼                   ▼                       │
 │       isPhone/Tablet  sidebarWidth       contentColumns                 │
 │       isLandscape      fontScale                                        │
 │              │              │                   │                       │
 │              ▼              ▼                   ▼                       │
 │     ┌──────────────┐  ┌──────────┐    ┌────────────────┐                │
 │     │  Nav Pattern │  │ Sidebar  │    │  Grid columns  │                │
 │     │  Bottom bar  │  │ width    │    │  1 / 2 / 3     │                │
 │     │  Rail        │  │ 0/64/240 │    └────────────────┘                │
 │     │  Drawer      │  └──────────┘                                      │
 │     └──────────────┘                                                    │
 └─────────────────────────────────────────────────────────────────────────┘
```

---

## 7. Summary

Responsive and adaptive layout in Qt is achieved by combining four complementary mechanisms:

**Screen density (`devicePixelRatio`)** separates logical pixels from physical pixels. Qt's layout
engine works in logical units automatically; you only need to act when loading raster images
(use `@2x`/`@3x` variants) or when painting directly to the framebuffer. In C++, query
`QScreen::devicePixelRatio()` and mark painted images with `QImage::setDevicePixelRatio()`.

**Screen orientation (`Qt.ScreenOrientation`)** lets you detect portrait vs landscape via
`Screen.orientation` or by comparing `width > height` in QML. React to changes in
`onOrientationChanged` or by binding layout properties to the derived boolean. The most
common pattern is switching a `RowLayout`'s item order or a stacked arrangement between
a horizontal side-by-side view and a vertical top-bottom view.

**Layout breakpoints (`Layout.preferredWidth`)** borrow from CSS responsive design. Expose
named boolean properties (`isPhone`, `isTablet`, `isDesktop`) from a C++ singleton or a
QML property group, then bind `columns`, `Layout.preferredWidth`, `visible`, and `Layout.fillWidth`
to those booleans. Grid-based content adapts automatically from 1 → 2 → 3 columns as
space increases.

**Multi-form-factor patterns** structure the entire application around form factor:
the *Master-Detail* pattern replaces a `StackView` push-navigation on phones with a
side-by-side `RowLayout` on wider screens; the *Responsive Navigation* pattern transitions
from a bottom `TabBar` (phone) through an icon rail (tablet) to a full text drawer (desktop);
*Fluid Typography* multiplies base font sizes by a composite scale derived from DPR and
current breakpoint.

The key architectural principle is to centralise all breakpoint logic — ideally in a single
C++ `QML_SINGLETON` — and expose clean boolean / numeric properties that QML binds to
directly. This keeps QML declarative and avoids scattered `if/else` chains in every component.

---

*Document version: Qt 6.x — examples also compatible with Qt 5.15 with minor namespace changes.*