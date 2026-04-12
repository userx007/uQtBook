# 97. Qt Quick PathView & Custom Delegates

**Core topics documented:**

- **Path primitives** — `PathLine`, `PathCubic`, `PathQuad`, `PathArc` with ASCII diagrams showing their geometric shape and control point behavior
- **PathAttribute** — the interpolation mechanism that drives per-item `scale`, `opacity`, `z`, and `rotation` as items move along the path
- **PathPercent** — non-uniform item distribution across path segments
- **Custom Delegates** — how to read `PathView.isCurrentItem` and injected `PathView.<attributeName>` values inside delegates

**Complete C++ examples include:**
- A full `QAbstractListModel` subclass (`TrackModel`) with typed roles
- `main.cpp` registration via `setContextProperty` and `qmlRegisterType`
- A `PathViewController` class for manipulating PathView from C++ at runtime

**QML examples cover:**
- A full **horizontal carousel** with `PathCubic` arc + scale/opacity/z gradients
- A **CoverFlow** UI with `transform: Rotation { axis.y: 1 }` for 3D perspective
- A **circular dial** using two `PathArc` segments
- An **animated path** where control points are driven by `NumberAnimation`

**Summary table** and a pitfall list round out the document for quick reference.

---

## Table of Contents

1. [Introduction](#introduction)
2. [Core Concepts](#core-concepts)
3. [The PathView Element](#the-pathview-element)
4. [Path and Path Elements](#path-and-path-elements)
   - [PathLine](#pathline)
   - [PathCurve and PathCubic](#pathcurve-and-pathcubic)
   - [PathQuad](#pathquad)
   - [PathArc](#patharc)
   - [PathAttribute](#pathattribute)
   - [PathPercent](#pathpercent)
5. [Custom Delegates](#custom-delegates)
6. [Building a Carousel UI](#building-a-carousel-ui)
7. [CoverFlow-Style UI](#coverflow-style-ui)
8. [PathView in C++ (QML from C++)](#pathview-in-c)
9. [Advanced: Dynamic Paths and Animation](#advanced-dynamic-paths-and-animation)
10. [Performance Considerations](#performance-considerations)
11. [Summary](#summary)

---

## Introduction

`PathView` is one of Qt Quick's most powerful and visually expressive layout elements. Unlike `ListView` or `GridView`, which arrange items in straight lines or grids, `PathView` places its delegate items along an arbitrary geometric **path** — a curve, circle, spiral, or any custom shape you define. This makes it the go-to tool for:

- **Carousels** — horizontally scrolling content with a focal item
- **CoverFlow UIs** — Mac-style album art flipping with perspective
- **Circular menus** — items arranged around a dial or ring
- **Timeline views** — items spaced along a custom curve

The key players are:

| Element | Role |
|---|---|
| `PathView` | The view container — manages the model, delegates, and interaction |
| `Path` | Defines the geometric route items travel along |
| `PathLine`, `PathCurve`, `PathCubic`, `PathArc`, `PathQuad` | Shape primitives that make up the path |
| `PathAttribute` | Injects per-item property values (scale, opacity, z-order) that vary along the path |
| `PathPercent` | Controls how items are distributed along path segments |
| Delegate | A QML component (your card/tile/image) instantiated for each model item |

---

## Core Concepts

### How PathView Works

```
  Model (ListModel / C++ QAbstractListModel)
        |
        v
  PathView  ───── Path ──── PathLine / PathCubic / PathArc
        |               └── PathAttribute  (scale, opacity, …)
        |
        v
  Delegate (one instance per visible item)
        |
        v
  Items positioned + transformed along the path
```

PathView instantiates only as many delegate items as needed to fill the visible portion of the path (`pathItemCount`). Items are repositioned as the user drags, and the `currentIndex` tracks which item sits at the `preferredHighlightBegin`/`preferredHighlightEnd` zone.

### The Path Coordinate System

```
  (0,0) ──────────────────────── (width, 0)
    |                                |
    |   startX, startY               |
    |      *                         |
    |       \   PathLine/Curve       |
    |        \                       |
    |         *──────────────*       |
    |                    endX, endY  |
    |                                |
  (0, height) ──────────── (width, height)
```

Path coordinates live in the PathView's own coordinate space. The path does **not** need to start and end at the same point, but for looping carousels it often should.

---

## The PathView Element

### Minimal PathView in QML

```qml
// MinimalPathView.qml
import QtQuick 2.15

PathView {
    id: view
    width: 600
    height: 200
    model: 8

    path: Path {
        startX: 0; startY: 100
        PathLine { x: 600; y: 100 }   // Simple horizontal line
    }

    delegate: Rectangle {
        width: 60; height: 60
        color: Qt.hsla(index / view.count, 0.8, 0.5, 1.0)
        radius: 8

        Text {
            anchors.centerIn: parent
            text: index
            color: "white"
            font.bold: true
        }
    }
}
```

### Key PathView Properties

| Property | Type | Description |
|---|---|---|
| `model` | var | The data model (int, ListModel, C++ model) |
| `delegate` | Component | Template for each item |
| `path` | Path | The geometric path |
| `currentIndex` | int | Index of the item at the highlight position |
| `pathItemCount` | int | How many delegates are alive simultaneously |
| `offset` | real | Fractional offset — drag this to animate |
| `preferredHighlightBegin` | real | Path fraction [0..1] where "current" begins |
| `preferredHighlightEnd` | real | Path fraction [0..1] where "current" ends |
| `highlightMoveDuration` | int | Milliseconds to animate to next item |
| `snapMode` | enum | `PathView.NoSnap`, `SnapToItem`, `SnapOneItem` |
| `interactive` | bool | Whether user can drag |
| `dragMargin` | real | Extra drag-sensitive area around path |

---

## Path and Path Elements

### PathLine

The simplest segment — a straight line between two points.

```qml
Path {
    startX: 50;  startY: 150

    PathLine { x: 200; y: 150 }   // Horizontal segment
    PathLine { x: 350; y: 50  }   // Diagonal upward
    PathLine { x: 550; y: 150 }   // Diagonal downward
}
```

ASCII representation:

```
y=50                          *
                             / \
                            /   \
y=150   *──────────────────*     *
       50       200       350   550
```

### PathCurve and PathCubic

`PathCubic` is a cubic Bézier curve defined by two control points:

```qml
Path {
    startX: 50; startY: 150

    //        control1       control2       end
    PathCubic { control1X: 100; control1Y: 20
                control2X: 400; control2Y: 20
                x: 550; y: 150 }
}
```

ASCII representation of the resulting arc:

```
y=20              .──────────.
                 /            \
                /              \
y=150   *──── /                \ ──── *
       50    100               400   550

  (control points shown as . above the curve)
```

### PathQuad

A quadratic Bézier with a single control point:

```qml
Path {
    startX: 50; startY: 150

    PathQuad { controlX: 300; controlY: 20; x: 550; y: 150 }
}
```

ASCII:

```
y=20                .
                   / \
                  /   \
y=150   *────────*     *────────*
       50              ctrl    550
```

### PathArc

An arc segment of an ellipse:

```qml
Path {
    startX: 100; startY: 200

    PathArc {
        x: 500; y: 200
        radiusX: 200; radiusY: 80
        direction: PathArc.Clockwise
    }
}
```

ASCII — the arc goes over the top:

```
                 .──────────.
                /            \
y=200   *──────               ──────*
       100                         500
              radiusX=200, radiusY=80
```

### PathAttribute

`PathAttribute` is the secret weapon of PathView. It injects a **named property** into each delegate, with its value linearly interpolated based on where on the path the item sits. Multiple `PathAttribute` elements at different path positions create smooth per-item property gradients.

```qml
Path {
    startX: 0;   startY: 100

    // At the left edge: items are small and transparent
    PathAttribute { name: "itemScale";   value: 0.5  }
    PathAttribute { name: "itemOpacity"; value: 0.3  }

    PathCubic {
        control1X: 150; control1Y: 20
        control2X: 450; control2Y: 20
        x: 600; y: 100
    }

    // At the right edge: same as left (for a looping carousel)
    PathAttribute { name: "itemScale";   value: 0.5  }
    PathAttribute { name: "itemOpacity"; value: 0.3  }
}
```

> **Note:** PathAttributes placed *between* path segments (e.g., after a PathLine but before a PathCubic) define values at that junction point. Qt interpolates the attribute values between defined points.

To use a PathAttribute value in the delegate, access it via `PathView.attributeName`:

```qml
delegate: Item {
    scale:   PathView.itemScale    // Reads the interpolated value
    opacity: PathView.itemOpacity
    z:       PathView.itemZ
}
```

### PathPercent

`PathPercent` overrides the default uniform item distribution. By default, items are spaced evenly by path length. `PathPercent` lets you say "only 10% of the items should occupy this segment":

```qml
Path {
    startX: 0; startY: 100

    PathLine { x: 100; y: 100 }
    PathPercent { value: 0.1 }   // First 10% of items go in this segment

    PathLine { x: 500; y: 100 }
    PathPercent { value: 0.9 }   // Next 80% go in this long segment

    PathLine { x: 600; y: 100 }
    // Remaining 10% in the final segment
}
```

---

## Custom Delegates

A delegate is any QML component. It becomes powerful when it reads `PathView.*` attached properties to react to its position on the path.

### Basic Card Delegate

```qml
// CardDelegate.qml
import QtQuick 2.15

Item {
    id: card
    width: 120
    height: 160

    // Read PathView-injected attributes
    scale:   PathView.isCurrentItem ? 1.2 : PathView.itemScale
    opacity: PathView.itemOpacity
    z:       PathView.itemZ

    // Smooth all transitions
    Behavior on scale   { NumberAnimation { duration: 200 } }
    Behavior on opacity { NumberAnimation { duration: 200 } }

    Rectangle {
        anchors.fill: parent
        radius: 12
        color: model.color
        border.color: PathView.isCurrentItem ? "white" : "transparent"
        border.width: 3

        // Drop shadow simulation with a darker underlayer
        Rectangle {
            anchors { fill: parent; margins: -4 }
            radius: parent.radius + 4
            color: "#33000000"
            z: -1
        }

        Column {
            anchors.centerIn: parent
            spacing: 8

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: model.title
                color: "white"
                font.pixelSize: 16
                font.bold: true
            }

            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: model.subtitle
                color: "#ddffffff"
                font.pixelSize: 11
            }
        }
    }
}
```

---

## Building a Carousel UI

A classic horizontal carousel: items curve slightly, the center item is largest, flanking items shrink and fade.

```
ASCII — Carousel Layout:

  offset→  [sm]  [med]  [LARGE]  [med]  [sm]
           0.3    0.7    1.0      0.7    0.3   ← scale values
           0.4    0.7    1.0      0.7    0.4   ← opacity values

  Path shape (slight arc for depth illusion):

  y=120              *──────────────────*
                    /                    \
  y=140   *────────                      ────────*
         left                                  right
```

### Full Carousel Implementation

```qml
// Carousel.qml
import QtQuick 2.15

Item {
    width: 800
    height: 300

    ListModel {
        id: cardModel
        ListElement { title: "Alpha";   subtitle: "Item 1"; bgColor: "#E74C3C" }
        ListElement { title: "Beta";    subtitle: "Item 2"; bgColor: "#3498DB" }
        ListElement { title: "Gamma";   subtitle: "Item 3"; bgColor: "#2ECC71" }
        ListElement { title: "Delta";   subtitle: "Item 4"; bgColor: "#9B59B6" }
        ListElement { title: "Epsilon"; subtitle: "Item 5"; bgColor: "#F39C12" }
        ListElement { title: "Zeta";    subtitle: "Item 6"; bgColor: "#1ABC9C" }
    }

    PathView {
        id: carousel
        anchors.fill: parent
        model: cardModel

        // Show 5 items at once (2 on each side + center)
        pathItemCount: 5

        // Center item is "current"
        preferredHighlightBegin: 0.5
        preferredHighlightEnd:   0.5
        highlightMoveDuration:   400
        snapMode: PathView.SnapOneItem

        // ── Path Definition ─────────────────────────────
        path: Path {
            startX: 50;  startY: 155   // Left edge, slightly lower

            // Left-side items — slightly below center
            PathAttribute { name: "itemScale";   value: 0.5  }
            PathAttribute { name: "itemOpacity"; value: 0.4  }
            PathAttribute { name: "itemZ";       value: 1    }

            // Curve upward toward center
            PathCubic {
                control1X: 200; control1Y: 155
                control2X: 300; control2Y: 130
                x: 400;         y: 120          // Center peak
            }

            // At center — biggest, fully opaque, highest z
            PathAttribute { name: "itemScale";   value: 1.0  }
            PathAttribute { name: "itemOpacity"; value: 1.0  }
            PathAttribute { name: "itemZ";       value: 10   }

            // Curve back down to the right
            PathCubic {
                control1X: 500; control1Y: 130
                control2X: 600; control2Y: 155
                x: 750;         y: 155
            }

            // Right edge — mirror of left
            PathAttribute { name: "itemScale";   value: 0.5  }
            PathAttribute { name: "itemOpacity"; value: 0.4  }
            PathAttribute { name: "itemZ";       value: 1    }
        }

        // ── Delegate ────────────────────────────────────
        delegate: Item {
            id: cardItem
            width: 160; height: 200

            scale:   PathView.itemScale
            opacity: PathView.itemOpacity
            z:       PathView.itemZ

            Behavior on scale { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }

            Rectangle {
                anchors.fill: parent
                radius: 16
                color: model.bgColor

                // Highlight ring on current item
                border.color: cardItem.PathView.isCurrentItem
                              ? "white" : "transparent"
                border.width: 4

                Column {
                    anchors.centerIn: parent
                    spacing: 10
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: model.title
                        color: "white"
                        font.pixelSize: 22
                        font.bold: true
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: model.subtitle
                        color: "#ddffffff"
                        font.pixelSize: 13
                    }
                }
            }

            // Tap to navigate
            MouseArea {
                anchors.fill: parent
                onClicked: carousel.currentIndex = index
            }
        }
    }

    // ── Navigation Buttons ───────────────────────────
    Row {
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
        anchors.bottomMargin: 10
        spacing: 20

        Rectangle {
            width: 40; height: 40; radius: 20; color: "#44ffffff"
            Text { anchors.centerIn: parent; text: "◀"; color: "white"; font.pixelSize: 18 }
            MouseArea {
                anchors.fill: parent
                onClicked: carousel.decrementCurrentIndex()
            }
        }

        Rectangle {
            width: 40; height: 40; radius: 20; color: "#44ffffff"
            Text { anchors.centerIn: parent; text: "▶"; color: "white"; font.pixelSize: 18 }
            MouseArea {
                anchors.fill: parent
                onClicked: carousel.incrementCurrentIndex()
            }
        }
    }
}
```

---

## CoverFlow-Style UI

CoverFlow adds a 3D perspective rotation to flanking items. Qt Quick's `transform` with `Rotation` (and its `axis`) achieves this. Because QML's built-in 3D is flat-projection, we simulate depth with `scale` and `x`-axis rotation.

```
ASCII — CoverFlow perspective view (top-down):

         [item rotated left]   [FRONT item]   [item rotated right]
                \                   |                   /
                 \                  |                  /
                  *─────────────────*─────────────────*

  Scale:          0.65             1.0               0.65
  Rotation Y:    -55°               0°               +55°
  Opacity:        0.6              1.0                0.6
```

### CoverFlow Implementation

```qml
// CoverFlow.qml
import QtQuick 2.15

Item {
    width: 800
    height: 400

    ListModel {
        id: albumModel
        ListElement { title: "Dark Side";  artist: "Pink Floyd";  color: "#1a1a2e" }
        ListElement { title: "Abbey Road"; artist: "The Beatles"; color: "#16213e" }
        ListElement { title: "Rumours";    artist: "Fleetwood";   color: "#0f3460" }
        ListElement { title: "Thriller";   artist: "M. Jackson";  color: "#533483" }
        ListElement { title: "Led Zeppelin IV"; artist: "Led Zep"; color: "#2d132c" }
    }

    PathView {
        id: coverflow
        anchors.fill: parent
        model: albumModel
        pathItemCount: 5
        preferredHighlightBegin: 0.5
        preferredHighlightEnd:   0.5
        highlightMoveDuration:   350
        snapMode: PathView.SnapOneItem

        path: Path {
            startX: 50;  startY: 180

            // Left flanking items
            PathAttribute { name: "cvScale";    value: 0.65  }
            PathAttribute { name: "cvOpacity";  value: 0.5   }
            PathAttribute { name: "cvRotation"; value: -55.0 }
            PathAttribute { name: "cvZ";        value: 1     }

            PathLine { x: 300; y: 180 }

            // Approaching center — begin straightening
            PathAttribute { name: "cvScale";    value: 0.8   }
            PathAttribute { name: "cvOpacity";  value: 0.75  }
            PathAttribute { name: "cvRotation"; value: -20.0 }
            PathAttribute { name: "cvZ";        value: 5     }

            PathLine { x: 400; y: 180 }  // Center point

            // AT center — fully frontal
            PathAttribute { name: "cvScale";    value: 1.0   }
            PathAttribute { name: "cvOpacity";  value: 1.0   }
            PathAttribute { name: "cvRotation"; value: 0.0   }
            PathAttribute { name: "cvZ";        value: 10    }

            PathLine { x: 500; y: 180 }

            PathAttribute { name: "cvScale";    value: 0.8   }
            PathAttribute { name: "cvOpacity";  value: 0.75  }
            PathAttribute { name: "cvRotation"; value: 20.0  }
            PathAttribute { name: "cvZ";        value: 5     }

            PathLine { x: 750; y: 180 }

            // Right flanking items
            PathAttribute { name: "cvScale";    value: 0.65  }
            PathAttribute { name: "cvOpacity";  value: 0.5   }
            PathAttribute { name: "cvRotation"; value: 55.0  }
            PathAttribute { name: "cvZ";        value: 1     }
        }

        delegate: Item {
            id: cover
            width:  200
            height: 200

            opacity: PathView.cvOpacity
            scale:   PathView.cvScale
            z:       PathView.cvZ

            Behavior on opacity { NumberAnimation { duration: 300 } }
            Behavior on scale   { NumberAnimation { duration: 300 } }

            transform: Rotation {
                origin.x: cover.width  / 2
                origin.y: cover.height / 2
                axis { x: 0; y: 1; z: 0 }   // Rotate around Y axis (left-right tilt)
                angle: PathView.cvRotation
            }

            // Album art rectangle
            Rectangle {
                anchors.fill: parent
                radius: 8
                color: model.color
                border.color: cover.PathView.isCurrentItem ? "white" : "#44ffffff"
                border.width: cover.PathView.isCurrentItem ? 3 : 1

                Column {
                    anchors.centerIn: parent
                    spacing: 8

                    // Simulated album art with ASCII-style art
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 120; height: 120
                        color: Qt.lighter(model.color, 1.4)
                        radius: 4

                        Text {
                            anchors.centerIn: parent
                            text: "♪"
                            font.pixelSize: 60
                            color: "#88ffffff"
                        }
                    }

                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: model.title
                        color: "white"
                        font.pixelSize: 13
                        font.bold: true
                    }
                    Text {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: model.artist
                        color: "#aaffffff"
                        font.pixelSize: 10
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                onClicked: coverflow.currentIndex = index
            }
        }
    }

    // Track dots
    Row {
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
        anchors.bottomMargin: 16
        spacing: 8

        Repeater {
            model: albumModel.count
            Rectangle {
                width: 8; height: 8; radius: 4
                color: coverflow.currentIndex === index ? "white" : "#66ffffff"
                Behavior on color { ColorAnimation { duration: 200 } }
            }
        }
    }
}
```

---

## PathView in C++

### Registering a C++ Model for PathView

PathView consumes any `QAbstractListModel`. Here is a complete example.

```cpp
// trackmodel.h
#pragma once
#include <QAbstractListModel>
#include <QColor>

struct Track {
    QString title;
    QString artist;
    QColor  color;
};

class TrackModel : public QAbstractListModel {
    Q_OBJECT
public:
    enum Roles {
        TitleRole = Qt::UserRole + 1,
        ArtistRole,
        ColorRole
    };

    explicit TrackModel(QObject* parent = nullptr);

    int      rowCount(const QModelIndex& parent = {}) const override;
    QVariant data(const QModelIndex& index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void addTrack(const QString& title,
                              const QString& artist,
                              const QString& color);

private:
    QList<Track> m_tracks;
};
```

```cpp
// trackmodel.cpp
#include "trackmodel.h"

TrackModel::TrackModel(QObject* parent) : QAbstractListModel(parent) {
    m_tracks = {
        { "Bohemian Rhapsody", "Queen",        QColor("#8E24AA") },
        { "Hotel California",  "Eagles",       QColor("#1565C0") },
        { "Stairway to Heaven","Led Zeppelin", QColor("#2E7D32") },
        { "Imagine",           "John Lennon",  QColor("#E65100") },
        { "Purple Haze",       "Jimi Hendrix", QColor("#6A1B9A") },
    };
}

int TrackModel::rowCount(const QModelIndex&) const {
    return m_tracks.size();
}

QVariant TrackModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= m_tracks.size())
        return {};

    const Track& t = m_tracks.at(index.row());
    switch (role) {
        case TitleRole:  return t.title;
        case ArtistRole: return t.artist;
        case ColorRole:  return t.color.name();  // Returns "#rrggbb" string
        default:         return {};
    }
}

QHash<int, QByteArray> TrackModel::roleNames() const {
    return {
        { TitleRole,  "title"  },
        { ArtistRole, "artist" },
        { ColorRole,  "bgColor"},
    };
}

void TrackModel::addTrack(const QString& title,
                          const QString& artist,
                          const QString& color) {
    beginInsertRows({}, m_tracks.size(), m_tracks.size());
    m_tracks.append({ title, artist, QColor(color) });
    endInsertRows();
}
```

### Registering and Using in main.cpp

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "trackmodel.h"

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);

    TrackModel trackModel;

    QQmlApplicationEngine engine;

    // Expose model to QML as a context property
    engine.rootContext()->setContextProperty("trackModel", &trackModel);

    // Or register as a QML type (preferred in Qt 6):
    // qmlRegisterType<TrackModel>("com.myapp", 1, 0, "TrackModel");

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

### Using the C++ Model in PathView QML

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Window 2.15

Window {
    width: 800; height: 400
    visible: true
    title: "PathView with C++ Model"
    color: "#121212"

    PathView {
        anchors.fill: parent
        model: trackModel          // ← C++ model injected via context property

        pathItemCount: 5
        preferredHighlightBegin: 0.5
        preferredHighlightEnd:   0.5
        snapMode: PathView.SnapOneItem

        path: Path {
            startX: 0;   startY: 180
            PathAttribute { name: "iScale"; value: 0.6 }
            PathAttribute { name: "iAlpha"; value: 0.4 }
            PathLine { x: 400; y: 180 }
            PathAttribute { name: "iScale"; value: 1.0 }
            PathAttribute { name: "iAlpha"; value: 1.0 }
            PathLine { x: 800; y: 180 }
            PathAttribute { name: "iScale"; value: 0.6 }
            PathAttribute { name: "iAlpha"; value: 0.4 }
        }

        delegate: Rectangle {
            width: 160; height: 200; radius: 12
            color: model.bgColor     // ← role name from C++ roleNames()
            scale:   PathView.iScale
            opacity: PathView.iAlpha
            z:       PathView.isCurrentItem ? 10 : 1

            Column {
                anchors.centerIn: parent
                spacing: 8
                Text { text: model.title;  color: "white"; font.pixelSize: 16; font.bold: true
                       anchors.horizontalCenter: parent.horizontalCenter }
                Text { text: model.artist; color: "#bbffffff"; font.pixelSize: 12
                       anchors.horizontalCenter: parent.horizontalCenter }
            }
        }
    }
}
```

### Controlling PathView from C++

```cpp
// Controller class — manipulates PathView programmatically
#include <QObject>
#include <QQuickItem>
#include <QQmlProperty>

class PathViewController : public QObject {
    Q_OBJECT
public:
    explicit PathViewController(QObject* parent = nullptr)
        : QObject(parent) {}

    // Navigate to a specific index
    Q_INVOKABLE void goToIndex(QQuickItem* pathView, int index) {
        if (!pathView) return;
        pathView->setProperty("currentIndex", index);
    }

    // Read current index
    Q_INVOKABLE int currentIndex(QQuickItem* pathView) const {
        if (!pathView) return -1;
        return pathView->property("currentIndex").toInt();
    }

    // Animate offset directly (for custom scroll effects)
    Q_INVOKABLE void setOffset(QQuickItem* pathView, double offset) {
        if (!pathView) return;
        pathView->setProperty("offset", offset);
    }

    // Enable/disable interaction at runtime
    Q_INVOKABLE void setInteractive(QQuickItem* pathView, bool on) {
        if (!pathView) return;
        pathView->setProperty("interactive", on);
    }
};
```

---

## Advanced: Dynamic Paths and Animation

### Animating Path Shape

Path geometry can be driven by `NumberAnimation` or `SequentialAnimation` to morph the shape. Bind path control points to animatable properties:

```qml
// AnimatedPath.qml
Item {
    width: 800; height: 400

    property real arcHeight: 180   // ← animate this

    NumberAnimation on arcHeight {
        from: 180; to: 60
        duration: 2000
        loops: Animation.Infinite
        easing.type: Easing.InOutSine
    }

    PathView {
        anchors.fill: parent
        model: 8
        pathItemCount: 8

        path: Path {
            startX: 0; startY: 200

            PathAttribute { name: "iScale";   value: 0.6 }
            PathAttribute { name: "iOpacity"; value: 0.5 }

            PathCubic {
                control1X: 200; control1Y: arcHeight  // ← bound to animated value
                control2X: 600; control2Y: arcHeight
                x: 800; y: 200
            }

            PathAttribute { name: "iScale";   value: 0.6 }
            PathAttribute { name: "iOpacity"; value: 0.5 }
        }

        delegate: Rectangle {
            width: 60; height: 80; radius: 8
            color: Qt.hsla(index / 8, 0.75, 0.55, 1)
            scale:   PathView.iScale
            opacity: PathView.iOpacity

            Text {
                anchors.centerIn: parent
                text: index + 1
                color: "white"; font.bold: true
            }
        }
    }
}
```

ASCII animation frames — arc breathing between flat and tall:

```
Frame 1 (arcHeight=180, almost flat):
y=180   .────────────────────────.
y=200  *                          *

Frame 2 (arcHeight=120, medium arc):
y=120          .──────────.
              /            \
y=200  *────                ────*

Frame 3 (arcHeight=60, tall arc):
y=60               .──.
                  /    \
                 /      \
y=200  *────────          ────────*
```

### Circular PathView (Dial/Ring)

```qml
// CircularPathView.qml
Item {
    width: 400; height: 400

    PathView {
        anchors.fill: parent
        model: 12
        pathItemCount: 12

        path: Path {
            // Full circle: startX/Y = center + radius (right side)
            startX: 340; startY: 200   // center(200,200) + radius(140) at 0°

            PathArc {
                x: 60;  y: 200          // Opposite side of circle
                radiusX: 140; radiusY: 140
                direction: PathArc.Clockwise
            }

            PathArc {
                x: 340; y: 200          // Back to start
                radiusX: 140; radiusY: 140
                direction: PathArc.Clockwise
            }
        }

        delegate: Item {
            width: 40; height: 40

            Rectangle {
                anchors.centerIn: parent
                width: 36; height: 36; radius: 18
                color: PathView.isCurrentItem ? "#4CAF50" : "#37474F"
                border.color: "white"; border.width: 1

                Text {
                    anchors.centerIn: parent
                    text: index + 1
                    color: "white"; font.pixelSize: 13; font.bold: true
                }
            }

            MouseArea {
                anchors.fill: parent
                // Access parent PathView from delegate
                onClicked: {
                    // Navigate by setting currentIndex directly
                }
            }
        }
    }
}
```

ASCII — the circular dial layout:

```
               [12]
          [11]      [1]
       [10]            [2]
      [9]      ( )      [3]
       [8]            [4]
          [7]      [5]
               [6]
```

---

## Performance Considerations

### pathItemCount

`pathItemCount` controls how many delegate instances exist simultaneously. Setting it too high wastes memory and GPU; too low causes pop-in as items appear/disappear. A good formula:

```
pathItemCount = visible_items + 2   // 2 items buffer (one each side)
```

```qml
PathView {
    pathItemCount: 7   // Show 5, buffer 2
}
```

### Asynchronous Image Loading

When delegates contain images, use `asynchronous: true` to prevent frame drops:

```qml
delegate: Item {
    Image {
        source: model.imageUrl
        asynchronous: true          // Load off the main thread
        fillMode: Image.PreserveAspectCrop

        // Show placeholder while loading
        Rectangle {
            anchors.fill: parent
            color: "#333333"
            visible: parent.status !== Image.Ready
        }
    }
}
```

### Clip and cacheBuffer

```qml
PathView {
    clip: true             // Clip items outside the PathView bounds
    cacheBuffer: 200       // Keep items within 200px outside visible area cached
}
```

### Z-ordering

Ensure delegates have proper z values via `PathAttribute`. Without z-ordering, Qt renders items in model order, causing incorrect overlap:

```qml
// In path:
PathAttribute { name: "iZ"; value: 1   }  // edges
PathAttribute { name: "iZ"; value: 10  }  // center

// In delegate:
z: PathView.iZ
```

---

## Summary

`PathView` is Qt Quick's most expressive layout primitive, enabling smooth, animated, path-following UIs that are impossible with standard list or grid views. The following table summarizes the key elements and their roles:

| Element | Purpose |
|---|---|
| `PathView` | Container — manages model, delegates, interaction, snapping |
| `Path` | Defines the geometric route with `startX`/`startY` |
| `PathLine` | Straight-line path segment |
| `PathCubic` | Cubic Bézier segment with two control points |
| `PathQuad` | Quadratic Bézier segment with one control point |
| `PathArc` | Elliptical arc segment |
| `PathAttribute` | Injects interpolated per-item property values (scale, opacity, z, rotation) |
| `PathPercent` | Controls non-uniform item distribution along segments |
| `PathView.isCurrentItem` | Attached property — true for the focused delegate |
| `PathView.<attributeName>` | Reads `PathAttribute` values inside the delegate |
| `snapMode` | `NoSnap`, `SnapToItem`, `SnapOneItem` — governs drag-release behavior |
| `preferredHighlightBegin/End` | Fractional [0..1] zone on path where the current item lives |
| `pathItemCount` | Number of live delegate instances — tune for performance |

### Design Patterns

- **Carousel**: `PathCubic` arc + `PathAttribute` for scale/opacity + `snapMode: SnapOneItem`
- **CoverFlow**: Straight `PathLine` + `PathAttribute` for Y-axis rotation + `transform: Rotation { axis.y: 1 }`
- **Circular menu**: Two `PathArc` segments completing a full circle, uniform `PathAttribute` distribution
- **Animated path**: Bind `PathCubic` control points to `NumberAnimation`-driven properties for morphing paths

### Key Pitfalls to Avoid

1. **Forgetting `z` PathAttribute** — items overlap incorrectly without explicit z ordering
2. **pathItemCount too small** — causes visible pop-in during fast swipes
3. **Accessing `PathView.*` directly in nested Items** — always use `PathView.isCurrentItem` on the top-level delegate Item, not nested children
4. **Using `clip: false` on a non-rectangular path** — items bleed outside the intended bounds
5. **Not setting `highlightMoveDuration`** — defaults can feel sluggish or too fast for your target hardware

PathView, combined with well-crafted `PathAttribute` gradients and custom delegates, makes it possible to build polished, app-store-quality carousel and coverflow UIs entirely in declarative QML, with C++ models providing the data layer cleanly and efficiently.

---

*Document covers Qt 5.15 / Qt 6.x PathView API — all examples compatible with both versions.*