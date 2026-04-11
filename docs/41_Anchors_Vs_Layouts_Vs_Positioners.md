# 41. Anchors vs. Layouts vs. Positioners

- **ASCII diagrams** throughout — anchor line map, positioner layouts (Row/Column/Grid/Flow), decision flowchart, combining rules box, and performance guidance panel
- **Three complete system comparisons** with a side-by-side feature table (implicit size support, resize handling, stretching, import requirements, C++ analogue)
- **QML code examples** for all major types: basic anchors, all four positioners with transitions, RowLayout/ColumnLayout/GridLayout/StackLayout in realistic scenarios
- **C++ integration** showing how to expose `implicitWidth`/`implicitHeight` from custom `QQuickItem` subclasses, query `Layout.*` attached properties via `QQmlProperty`, and build layouts programmatically
- **Decision flowchart** to pick the right system
- **Performance section** with the cascade chain anti-pattern and rough item-count thresholds
- **Combining rules** with correct and broken examples, including the runtime warning text Qt actually emits
- **Common mistakes** section covering all five major pitfalls with before/after fixes
- **Summary** tying all three systems together with clear guidance on composition


> **Qt / QML Positioning Systems — When to Use What, How They Work, and How to Combine Them Safely**

---

## Table of Contents

1. [Overview](#overview)
2. [The Three Positioning Systems](#the-three-positioning-systems)
3. [Anchors](#anchors)
4. [Positioners](#positioners)
5. [Layouts](#layouts)
6. [Decision Guide: Which System to Use?](#decision-guide-which-system-to-use)
7. [Performance Considerations](#performance-considerations)
8. [Combining Systems Without Conflicts](#combining-systems-without-conflicts)
9. [C++ Integration](#cpp-integration)
10. [Common Mistakes & Anti-Patterns](#common-mistakes--anti-patterns)
11. [Summary](#summary)

---

## Overview

Qt QML provides **three distinct positioning systems** for arranging visual items on screen. Each has different semantics, performance characteristics, and ideal use cases. Choosing the right one — or combining them correctly — is essential for writing maintainable, responsive, and performant Qt applications.

```
  ┌─────────────────────────────────────────────────────────────────────┐
  │              QML POSITIONING SYSTEMS AT A GLANCE                    │
  │                                                                     │
  │   ┌──────────────┐   ┌──────────────────┐   ┌──────────────────┐    │
  │   │   ANCHORS    │   │   POSITIONERS    │   │    LAYOUTS       │    │
  │   │              │   │                  │   │                  │    │
  │   │ Fine-grained │   │  Simple linear   │   │ Flexible, size-  │    │
  │   │ relative     │   │  arrangements    │   │ aware grid/row/  │    │
  │   │ positioning  │   │  (Row, Column,   │   │ column with      │    │
  │   │              │   │   Grid, Flow)    │   │ attached props   │    │
  │   │ Item-to-item │   │                  │   │                  │    │
  │   │ or to parent │   │  Fixed size      │   │ Fills, minimums, │    │
  │   │              │   │  items only      │   │ preferred sizes  │    │
  │   └──────────────┘   └──────────────────┘   └──────────────────┘    │
  │                                                                     │
  │   Best for:          Best for:               Best for:              │
  │   Custom alignment   Homogeneous lists       Responsive UIs         │
  │   Overlay UIs        Static content          Form layouts           │
  │   Pinning edges      Simple toolbars         Scalable panels        │
  └─────────────────────────────────────────────────────────────────────┘
```

---

## The Three Positioning Systems

### Quick Comparison Table

| Feature                    | Anchors           | Positioners            | Layouts                     |
|----------------------------|-------------------|------------------------|-----------------------------|
| Respects `implicitSize`    | No                | No                     | **Yes**                     |
| Handles resize             | Partially         | No (manual)            | **Yes (automatic)**         |
| Items stretch/fill         | Manual            | No                     | **Yes (via attached props)**|
| Works across siblings      | Yes               | Children only          | Children only               |
| Nesting complexity         | Low–High          | Low                    | Medium                      |
| Performance overhead       | Low               | Low                    | Medium                      |
| Import required            | None              | None                   | `QtQuick.Layouts 1.x`       |
| C++ `QLayout` analogue     | No direct equiv.  | No direct equiv.       | **Yes**                     |

---

## Anchors

### What Are Anchors?

Anchors are a **declarative constraint system** built into every `Item` in QML. They let you position an item relative to another item's edges, center, or baseline — either its parent or a sibling. Anchors are resolved at runtime and automatically update when the referenced item changes size or position.

### Anchor Lines

Every `Item` exposes these anchor lines:

```
  ┌──────────────────────────────────────────────────────┐
  │                      top                             │
  │  ┌────────────────────────────────────────────────┐  │
  │  │                  Item                          │  │
  │  │                                                │  │
  │  │                   verticalCenter               │  │
  left                ●                           right  │
  │  │                                                │  │
  │  │               horizontalCenter                 │  │
  │  │                      ●                         │  │
  │  └────────────────────────────────────────────────┘  │
  │                     bottom                           │
  │                                                      │
  │   (baseline: text baseline — only for Text items)    │
  └──────────────────────────────────────────────────────┘
```

### Basic Anchor Usage (QML)

```qml
// main.qml — Basic Anchor Demonstrations
import QtQuick 2.15
import QtQuick.Window 2.15

Window {
    width: 500; height: 400
    visible: true
    title: "Anchor Examples"

    // ── 1. Fill parent ────────────────────────────────────────────────
    Rectangle {
        id: background
        anchors.fill: parent          // top/left/right/bottom = parent edges
        color: "#1e1e2e"
    }

    // ── 2. Center in parent ───────────────────────────────────────────
    Rectangle {
        id: centeredBox
        width: 120; height: 60
        color: "#89b4fa"
        anchors.centerIn: parent      // horizontalCenter + verticalCenter
        radius: 6
    }

    // ── 3. Pin to corner with margins ─────────────────────────────────
    Rectangle {
        id: topLeft
        width: 80; height: 40
        color: "#a6e3a1"
        anchors {
            top: parent.top
            left: parent.left
            topMargin: 12
            leftMargin: 12
        }
    }

    // ── 4. Sibling-relative anchoring ─────────────────────────────────
    Rectangle {
        id: bottomOfTopLeft
        width: 80; height: 40
        color: "#f38ba8"
        anchors {
            top: topLeft.bottom       // attach to sibling's bottom edge
            left: topLeft.left        // align left edges
            topMargin: 8
        }
    }

    // ── 5. Horizontally centered, pinned to bottom ────────────────────
    Rectangle {
        id: bottomBar
        height: 50
        color: "#313244"
        anchors {
            left: parent.left
            right: parent.right       // stretch full width
            bottom: parent.bottom
        }
    }
}
```

### Anchor Margins and Offsets

```qml
Rectangle {
    anchors {
        left:          parent.left
        leftMargin:    20          // push 20px inward from left edge
        right:         parent.right
        rightMargin:   20          // push 20px inward from right edge
        top:           parent.top
        topMargin:     10
    }
}
```

> **Margin** applies to `top`, `bottom`, `left`, `right`.  
> **Offset** (`horizontalCenterOffset`, `verticalCenterOffset`) nudges center-anchored items.

### Anchors in C++ (QQuickItem)

```cpp
// anchors_cpp.h — Accessing anchor properties from C++
#pragma once
#include <QQuickItem>
#include <QQmlProperty>

class AnchorHelper : public QObject
{
    Q_OBJECT
public:
    explicit AnchorHelper(QObject *parent = nullptr) : QObject(parent) {}

    // Read the current anchor margins of an item
    Q_INVOKABLE void printAnchorInfo(QQuickItem *item) {
        if (!item) return;

        // Anchors are accessible as attached properties via QQmlProperty
        QQmlProperty topMargin(item, "anchors.topMargin");
        QQmlProperty leftMargin(item, "anchors.leftMargin");

        qDebug() << "Top margin:"  << topMargin.read().toDouble();
        qDebug() << "Left margin:" << leftMargin.read().toDouble();
    }

    // Programmatically set an anchor margin
    Q_INVOKABLE void setTopMargin(QQuickItem *item, double margin) {
        if (!item) return;
        QQmlProperty prop(item, "anchors.topMargin");
        prop.write(margin);
    }
};
```

```cpp
// main.cpp — Register helper and expose to QML
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "anchors_cpp.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    AnchorHelper helper;
    engine.rootContext()->setContextProperty("anchorHelper", &helper);

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

### When to Use Anchors ✅

- Pinning UI elements to the edges or corners of their parent
- Creating overlays (e.g., a badge on top of an icon)
- Aligning one item to the edge of a specific sibling
- Simple fill-parent patterns
- When you need pixel-perfect control over a small number of items

### When NOT to Use Anchors ❌

- Managing lists or repeating items (use Layouts or Repeater)
- Building form-style grids with alignment across rows
- When items need to respond to `implicitWidth`/`implicitHeight`
- Creating many sibling relationships (performance degrades)

---

## Positioners

### What Are Positioners?

Positioners are **layout containers** (`Row`, `Column`, `Grid`, `Flow`) that arrange their **direct children** sequentially. They are simpler than Layouts and do **not** resize their children — they pack items at their declared `width`/`height`.

### Positioner Types

```
  Row:                    Column:               Grid:
  ┌──────────────────┐   ┌───────────────┐     ┌───────────────────┐
  │ [A][B][C][D][E]  │   │ [A]           │     │ [A] [B] [C]       │
  │                  │   │ [B]           │     │ [D] [E] [F]       │
  │  →  spacing →    │   │ [C]           │     │ [G] [H] [I]       │
  └──────────────────┘   │ ↓ spacing ↓   │     └───────────────────┘
                         └───────────────┘
  Flow:
  ┌──────────────────────────────┐
  │ [A][B][C][D]                 │
  │ [E][F][G]  ← wraps on width  │
  │ [H][I]                       │
  └──────────────────────────────┘
```

### Positioner Examples (QML)

```qml
// positioners.qml — Row, Column, Grid, Flow
import QtQuick 2.15
import QtQuick.Window 2.15

Window {
    width: 500; height: 500
    visible: true

    // ── Row Positioner ────────────────────────────────────────────────
    Row {
        id: toolbar
        anchors { top: parent.top; left: parent.left; margins: 10 }
        spacing: 6

        Repeater {
            model: ["File", "Edit", "View", "Help"]
            Rectangle {
                width: 60; height: 28
                color: "#313244"; radius: 4
                Text {
                    text: modelData
                    anchors.centerIn: parent
                    color: "#cdd6f4"; font.pixelSize: 12
                }
            }
        }
    }

    // ── Column Positioner ──────────────────────────────────────────────
    Column {
        id: sidebar
        anchors { top: toolbar.bottom; left: parent.left; margins: 10 }
        spacing: 4

        Repeater {
            model: ["Dashboard", "Messages", "Settings", "Logout"]
            Rectangle {
                width: 120; height: 36
                color: "#1e1e2e"; radius: 4
                border.color: "#45475a"
                Text {
                    text: modelData
                    anchors { verticalCenter: parent.verticalCenter; left: parent.left; leftMargin: 10 }
                    color: "#cdd6f4"; font.pixelSize: 13
                }
            }
        }
    }

    // ── Grid Positioner ────────────────────────────────────────────────
    Grid {
        id: iconGrid
        anchors { top: toolbar.bottom; left: sidebar.right; margins: 20 }
        columns: 3
        spacing: 8

        Repeater {
            model: 9
            Rectangle {
                width: 60; height: 60
                color: Qt.hsla(index / 9.0, 0.6, 0.5, 1.0)
                radius: 8
                Text {
                    text: index + 1
                    anchors.centerIn: parent
                    color: "white"; font.bold: true
                }
            }
        }
    }

    // ── Flow Positioner ────────────────────────────────────────────────
    Flow {
        id: tagCloud
        anchors { bottom: parent.bottom; left: parent.left; right: parent.right; margins: 10 }
        spacing: 6

        Repeater {
            model: ["Qt", "QML", "C++", "Widgets", "Quick", "Android", "iOS", "Linux"]
            Rectangle {
                width: label.implicitWidth + 16
                height: 24; radius: 12
                color: "#313244"
                Text {
                    id: label
                    text: modelData
                    anchors.centerIn: parent
                    color: "#89b4fa"; font.pixelSize: 11
                }
            }
        }
    }
}
```

### Positioner `add` and `move` Transitions

```qml
Column {
    spacing: 8

    add: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 200 }
        NumberAnimation { property: "y"; from: -20; to: 0;  duration: 200 }
    }

    move: Transition {
        NumberAnimation { properties: "x,y"; duration: 150; easing.type: Easing.OutQuad }
    }

    Repeater {
        model: listModel
        delegate: ItemDelegate { width: 200; text: model.name }
    }
}
```

### When to Use Positioners ✅

- Simple horizontal or vertical toolbars
- Icon grids with uniform cell sizes
- Tag clouds or badge rows (Flow)
- Static lists where item sizes are known and fixed
- Prototype / quick-layout scenarios

### When NOT to Use Positioners ❌

- Items with dynamic `implicitWidth`/`implicitHeight` that should influence the container
- When items need to stretch/fill available space
- Complex form layouts with alignment across columns

---

## Layouts

### What Are Layouts?

Layouts (`RowLayout`, `ColumnLayout`, `GridLayout`, `StackLayout`) are the most powerful positioning system. They are **size-aware** — they respect `implicitWidth`, `implicitHeight`, and attached properties like `Layout.fillWidth`, `Layout.minimumWidth`, and `Layout.preferredHeight`. They are the QML equivalent of Qt Widgets' `QHBoxLayout`, `QVBoxLayout`, and `QGridLayout`.

**Import required:**
```qml
import QtQuick.Layouts 1.15
```

### Layout Attached Properties

```
  ┌──────────────────────────────────────────────────────────────┐
  │              Layout Attached Properties                       │
  │                                                              │
  │  Layout.fillWidth       true/false  → stretch horizontally   │
  │  Layout.fillHeight      true/false  → stretch vertically     │
  │  Layout.minimumWidth    px          → never shrink below     │
  │  Layout.maximumWidth    px          → never grow beyond      │
  │  Layout.preferredWidth  px          → hint, not enforced     │
  │  Layout.alignment       flags       → align within cell      │
  │  Layout.columnSpan      int         → span N columns (Grid)  │
  │  Layout.rowSpan         int         → span N rows (Grid)     │
  │  Layout.margins         px          → external cell margins  │
  └──────────────────────────────────────────────────────────────┘
```

### RowLayout Example

```qml
// rowlayout.qml — Responsive toolbar with RowLayout
import QtQuick 2.15
import QtQuick.Layouts 1.15
import QtQuick.Controls 2.15
import QtQuick.Window 2.15

Window {
    width: 600; height: 80
    visible: true
    title: "RowLayout Demo"

    RowLayout {
        anchors { fill: parent; margins: 8 }
        spacing: 6

        // Fixed-size logo area
        Rectangle {
            Layout.preferredWidth:  120
            Layout.preferredHeight: 40
            color: "#89b4fa"; radius: 4
            Text { text: "MyApp"; anchors.centerIn: parent; font.bold: true }
        }

        // Search bar fills remaining space
        TextField {
            Layout.fillWidth: true       // ← expands to fill all leftover space
            Layout.preferredHeight: 40
            placeholderText: "Search…"
        }

        // Action buttons — fixed widths
        Button {
            text: "Save"
            Layout.preferredWidth: 70
            Layout.preferredHeight: 40
        }
        Button {
            text: "Cancel"
            Layout.preferredWidth: 70
            Layout.preferredHeight: 40
        }
    }
}
```

### ColumnLayout Example

```qml
// columnlayout.qml — Settings form using ColumnLayout
import QtQuick 2.15
import QtQuick.Layouts 1.15
import QtQuick.Controls 2.15

ApplicationWindow {
    width: 400; height: 350
    visible: true
    title: "Settings"

    ColumnLayout {
        anchors { fill: parent; margins: 20 }
        spacing: 12

        Label { text: "Application Settings"; font.pixelSize: 18; font.bold: true }

        // Nested RowLayout for label+field pairs
        RowLayout {
            Layout.fillWidth: true
            Label { text: "Username:"; Layout.preferredWidth: 90 }
            TextField { Layout.fillWidth: true; placeholderText: "Enter username" }
        }

        RowLayout {
            Layout.fillWidth: true
            Label { text: "Email:"; Layout.preferredWidth: 90 }
            TextField { Layout.fillWidth: true; placeholderText: "Enter email" }
        }

        RowLayout {
            Layout.fillWidth: true
            Label { text: "Theme:"; Layout.preferredWidth: 90 }
            ComboBox {
                Layout.fillWidth: true
                model: ["Light", "Dark", "System"]
            }
        }

        // Spacer — pushes buttons to the bottom
        Item { Layout.fillHeight: true }

        RowLayout {
            Layout.fillWidth: true
            Item { Layout.fillWidth: true }   // spacer
            Button { text: "Cancel" }
            Button { text: "Apply";  highlighted: true }
        }
    }
}
```

### GridLayout Example

```qml
// gridlayout.qml — Dashboard card grid with spanning
import QtQuick 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    width: 700; height: 500
    visible: true
    title: "Dashboard"

    GridLayout {
        anchors { fill: parent; margins: 12 }
        columns: 3
        rowSpacing: 10
        columnSpacing: 10

        // Wide header card spanning all 3 columns
        Rectangle {
            Layout.columnSpan: 3
            Layout.fillWidth: true
            Layout.preferredHeight: 80
            color: "#313244"; radius: 8
            Text {
                text: "Dashboard Overview"
                anchors.centerIn: parent
                color: "#cdd6f4"; font.pixelSize: 18; font.bold: true
            }
        }

        // Three equal stat cards
        Repeater {
            model: [
                { label: "Users",    value: "1,234", color: "#89b4fa" },
                { label: "Revenue",  value: "$9,876", color: "#a6e3a1" },
                { label: "Errors",   value: "42",     color: "#f38ba8" }
            ]
            delegate: Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 100
                color: modelData.color; radius: 8
                Column {
                    anchors.centerIn: parent; spacing: 4
                    Text { text: modelData.value; font.pixelSize: 24; font.bold: true; color: "white" }
                    Text { text: modelData.label; font.pixelSize: 13; color: "#ffffffcc" }
                }
            }
        }

        // Large main card (2 cols) + narrow side card (1 col)
        Rectangle {
            Layout.columnSpan: 2
            Layout.fillWidth: true
            Layout.preferredHeight: 220
            color: "#1e1e2e"; radius: 8
            border.color: "#45475a"
            Text { text: "Main Chart Area"; anchors.centerIn: parent; color: "#cdd6f4" }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 220
            color: "#1e1e2e"; radius: 8
            border.color: "#45475a"
            Text { text: "Side Panel"; anchors.centerIn: parent; color: "#cdd6f4" }
        }
    }
}
```

### StackLayout Example

```qml
// stacklayout.qml — Tab-like view switching
import QtQuick 2.15
import QtQuick.Layouts 1.15
import QtQuick.Controls 2.15

ApplicationWindow {
    width: 500; height: 350; visible: true

    ColumnLayout {
        anchors.fill: parent; spacing: 0

        // Tab bar
        RowLayout {
            Layout.fillWidth: true
            spacing: 0
            Repeater {
                model: ["Home", "Profile", "Settings"]
                Button {
                    text: modelData
                    Layout.fillWidth: true
                    flat: true
                    highlighted: stack.currentIndex === index
                    onClicked: stack.currentIndex = index
                }
            }
        }

        // Stack of pages — only the current one is visible
        StackLayout {
            id: stack
            Layout.fillWidth: true
            Layout.fillHeight: true

            Rectangle { color: "#1e1e2e"
                Text { text: "Home Page"; anchors.centerIn: parent; color: "white" } }
            Rectangle { color: "#313244"
                Text { text: "Profile Page"; anchors.centerIn: parent; color: "white" } }
            Rectangle { color: "#45475a"
                Text { text: "Settings Page"; anchors.centerIn: parent; color: "white" } }
        }
    }
}
```

### When to Use Layouts ✅

- Responsive UIs that must adapt to window resize
- Form layouts where labels align across rows
- Toolbars/panels where some items expand and others are fixed
- Dashboard grids with spanning cells
- Any UI where `implicitWidth`/`implicitHeight` of children must influence the container

### When NOT to Use Layouts ❌

- Very large lists of repeated items (use `ListView` with delegates)
- Simple single-item centering (`anchors.centerIn: parent` is cleaner)
- Items that need to overlap (Layouts don't support Z-order overlapping)

---

## Decision Guide: Which System to Use?

```
  START: I need to position items in QML
         │
         ▼
  Are items overlapping or do I need Z-order stacking?
  ├── YES → Use Anchors (+ Item for overlay containers)
  │
  └── NO
       │
       ▼
  Do items need to stretch/fill available space
  OR respect implicitWidth/implicitHeight?
  ├── YES → Use LAYOUTS (RowLayout / ColumnLayout / GridLayout)
  │
  └── NO
       │
       ▼
  Are all items fixed-size and arranged in a simple
  row, column, grid, or wrapping flow?
  ├── YES → Use POSITIONERS (Row / Column / Grid / Flow)
  │
  └── NO (e.g., mixed, custom relative positioning)
       │
       ▼
       Use ANCHORS for individual item placement
```

---

## Performance Considerations

### Anchors — Performance Profile

```
  ┌───────────────────────────────────────────────────────┐
  │  ANCHOR BINDING CHAINS                                │
  │                                                       │
  │  ItemA.right → ItemB.left → ItemC.right → ...         │
  │                                                       │
  │  Each anchor adds a QML binding. Deep chains          │
  │  cause cascading recalculations on every resize.      │
  │                                                       │
  │  ✓ Good: 1–2 anchors per item                         │
  │  ✗ Bad:  Long sibling chains (A→B→C→D→E→...)          │
  └───────────────────────────────────────────────────────┘
```

```qml
// ❌ BAD — Long sibling anchor chain
Rectangle { id: a; width: 50; x: 0 }
Rectangle { id: b; anchors.left: a.right }    // depends on a
Rectangle { id: c; anchors.left: b.right }    // depends on b → a
Rectangle { id: d; anchors.left: c.right }    // depends on c → b → a
// N items = O(N) cascading updates on window resize

// ✅ GOOD — Anchor to parent, not siblings
Row {
    Repeater { model: 4; Rectangle { width: 50; height: 50 } }
}
// Positioner handles positions in a single layout pass
```

### Positioners — Performance Profile

- Positioners perform a **single layout pass** over children
- Very efficient for static, fixed-size content
- Adding/removing children triggers a full re-layout of the positioner
- `spacing` changes also trigger re-layout
- Use `Loader` for expensive delegate items to defer creation

### Layouts — Performance Profile

- Layouts perform **two passes** (measure implicit sizes + assign final sizes)
- More expensive than Positioners per item, but scales well
- The double-pass is only triggered when a size hint changes
- `Layout.fillWidth: true` on multiple items uses a **proportional split algorithm**
- For very large grids, consider `TableView` (C++ model) instead

### Benchmark Rules of Thumb

```
  Item count guidance (approximate, varies with hardware):

  Anchors:     < 50 anchored items per screen   → fine
               > 200 deep-chained items          → profile carefully

  Positioners: < 500 fixed-size children         → fine
               Dynamic add/remove of many items  → consider ListView

  Layouts:     < 200 items in a Layout           → fine
               > 500 items                       → use TableView / ListView
```

---

## Combining Systems Without Conflicts

### The Golden Rules

```
  ┌─────────────────────────────────────────────────────────────────┐
  │  COMBINING RULES                                                │
  │                                                                 │
  │  1. NEVER mix Anchors with Layouts on the SAME item.            │
  │     (x/y/width/height anchors conflict with Layout properties)  │
  │                                                                 │
  │  2. Anchors on the CONTAINER are fine.                          │
  │     A Layout/Positioner may be anchored to its parent.          │
  │                                                                 │
  │  3. Inside a Layout, use Layout.* attached props on children.   │
  │     Do NOT also set anchors on those children.                  │
  │                                                                 │
  │  4. Inside a Positioner, do NOT set x/y on children.            │
  │     The Positioner manages x/y automatically.                   │
  │                                                                 │
  │  5. You MAY nest a Layout inside an anchored Rectangle, etc.    │
  └─────────────────────────────────────────────────────────────────┘
```

### Correct: Anchor the Container, Layout Manages Children

```qml
// ✅ CORRECT pattern — anchor the container, Layout manages children
import QtQuick 2.15
import QtQuick.Layouts 1.15

Rectangle {
    id: panel
    // Anchor the CONTAINER to the window
    anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
    width: 220
    color: "#1e1e2e"

    // Layout manages CHILDREN inside the container
    ColumnLayout {
        anchors.fill: parent     // OK: anchoring the Layout itself to its parent
        anchors.margins: 10
        spacing: 8

        Text { text: "Sidebar"; color: "#89b4fa"; font.bold: true; font.pixelSize: 16 }

        Repeater {
            model: ["Home", "Inbox", "Archive"]
            Rectangle {
                Layout.fillWidth:   true    // ✅ Use Layout.* inside a Layout
                Layout.preferredHeight: 38
                // anchors.fill: parent     // ❌ Would conflict!
                color: "#313244"; radius: 4
                Text { text: modelData; anchors.centerIn: parent; color: "#cdd6f4" }
            }
        }

        Item { Layout.fillHeight: true }   // Spacer
    }
}
```

### Correct: Nested Layout Inside Anchored Item

```qml
// ✅ Full window layout: anchors at top level, Layouts for content regions
ApplicationWindow {
    width: 800; height: 600; visible: true

    // Header — anchored to top
    Rectangle {
        id: header
        anchors { top: parent.top; left: parent.left; right: parent.right }
        height: 60; color: "#181825"

        RowLayout {
            anchors.fill: parent; anchors.margins: 10; spacing: 8

            Image { source: "logo.png"; Layout.preferredWidth: 40; Layout.preferredHeight: 40 }
            Label { text: "My Application"; font.pixelSize: 18; color: "white"; Layout.fillWidth: true }
            Button { text: "Login"; Layout.preferredWidth: 80 }
        }
    }

    // Sidebar — anchored to left, below header
    Rectangle {
        id: sidebar
        anchors { top: header.bottom; left: parent.left; bottom: footer.top }
        width: 200; color: "#1e1e2e"

        Column {                          // Positioner inside the anchored sidebar
            anchors { top: parent.top; left: parent.left; right: parent.right; margins: 8 }
            spacing: 4

            Repeater {
                model: ["Dashboard", "Reports", "Users", "Settings"]
                delegate: ItemDelegate {
                    width: parent.width; text: modelData
                    contentItem: Text { text: modelData; color: "#cdd6f4" }
                }
            }
        }
    }

    // Main content — anchored to fill remaining space
    Rectangle {
        anchors {
            top: header.bottom; left: sidebar.right
            right: parent.right; bottom: footer.top
        }
        color: "#313244"

        GridLayout {                      // Layout inside anchored content area
            anchors.fill: parent; anchors.margins: 16
            columns: 2; rowSpacing: 12; columnSpacing: 12

            Repeater {
                model: 4
                Rectangle {
                    Layout.fillWidth: true; Layout.fillHeight: true
                    color: "#45475a"; radius: 8
                    Text { text: "Card " + (index+1); anchors.centerIn: parent; color: "white" }
                }
            }
        }
    }

    // Footer — anchored to bottom
    Rectangle {
        id: footer
        anchors { bottom: parent.bottom; left: parent.left; right: parent.right }
        height: 36; color: "#181825"
        Text {
            text: "© 2025 MyApp — Qt " + qtVersion
            anchors.centerIn: parent; color: "#585b70"; font.pixelSize: 11
        }
    }
}
```

### Conflict Example and Fix

```qml
// ❌ BAD — Anchor + Layout conflict on the SAME item
RowLayout {
    anchors.fill: parent

    Rectangle {
        anchors.left: parent.left    // ❌ CONFLICT! Layout manages x/y/width
        Layout.fillWidth: true       //    and anchors are trying to as well.
        height: 40                   //    Qt will print a warning at runtime.
        color: "red"
    }
}

// ✅ FIXED — Remove anchors from Layout children
RowLayout {
    anchors.fill: parent             // OK: anchoring the Layout itself

    Rectangle {
        Layout.fillWidth: true       // ✅ Let the Layout manage positioning
        Layout.preferredHeight: 40
        color: "red"
    }
}
```

---

## C++ Integration

### Creating Layout-Aware Items in C++

```cpp
// responsiveitem.h — Custom QQuickItem that exposes an implicitSize
#pragma once
#include <QQuickItem>

class ResponsiveItem : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString label READ label WRITE setLabel NOTIFY labelChanged)

public:
    explicit ResponsiveItem(QQuickItem *parent = nullptr);

    QString label() const { return m_label; }
    void setLabel(const QString &label) {
        if (m_label == label) return;
        m_label = label;
        emit labelChanged();
        // Update implicitWidth so Layouts can respond
        setImplicitWidth(label.length() * 8 + 24);
        setImplicitHeight(32);
    }

signals:
    void labelChanged();

private:
    QString m_label;
};
```

```cpp
// responsiveitem.cpp
#include "responsiveitem.h"

ResponsiveItem::ResponsiveItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setImplicitWidth(100);
    setImplicitHeight(32);
}
```

```qml
// Using ResponsiveItem inside a RowLayout — it respects implicitWidth
import QtQuick 2.15
import QtQuick.Layouts 1.15
import com.example 1.0

RowLayout {
    anchors.fill: parent

    ResponsiveItem {
        label: "Short"
        Layout.fillWidth: false   // Uses implicitWidth = 64
    }
    ResponsiveItem {
        label: "A Much Longer Label Here"
        Layout.fillWidth: false   // Uses implicitWidth = 216
    }
    Item { Layout.fillWidth: true }   // absorbs remaining space
}
```

### Querying Layout Information from C++

```cpp
// layoutinspector.cpp — Read layout properties of QML items
#include <QQmlProperty>
#include <QQuickItem>
#include <QDebug>

void inspectLayoutProperties(QQuickItem *item)
{
    if (!item) return;

    // Attached Layout properties are accessed with "Layout.<prop>"
    auto readProp = [&](const char *name) {
        return QQmlProperty(item, name).read();
    };

    qDebug() << "Layout.fillWidth     :" << readProp("Layout.fillWidth").toBool();
    qDebug() << "Layout.minimumWidth  :" << readProp("Layout.minimumWidth").toDouble();
    qDebug() << "Layout.preferredWidth:" << readProp("Layout.preferredWidth").toDouble();
    qDebug() << "Layout.maximumWidth  :" << readProp("Layout.maximumWidth").toDouble();
    qDebug() << "implicitWidth        :" << item->implicitWidth();
    qDebug() << "width (actual)       :" << item->width();
}
```

### Programmatic Layout Creation from C++

```cpp
// dynamiclayout.cpp — Create a ColumnLayout and children from C++
#include <QQmlComponent>
#include <QQmlEngine>
#include <QQmlProperty>
#include <QQuickItem>
#include <QString>

QQuickItem* buildDynamicLayout(QQmlEngine *engine, QQuickItem *parent,
                               const QStringList &labels)
{
    // Instantiate a ColumnLayout from C++
    QQmlComponent layoutComp(engine,
        QUrl(QStringLiteral("qrc:/DynamicLayout.qml")));

    QObject *layoutObj = layoutComp.create();
    QQuickItem *layout = qobject_cast<QQuickItem *>(layoutObj);
    if (!layout) return nullptr;

    layout->setParentItem(parent);

    // Anchor the layout to its parent
    QQmlProperty(layout, "anchors.fill").write(QVariant::fromValue(parent));

    // Add child Rectangles dynamically
    QQmlComponent itemComp(engine);
    itemComp.setData(R"(
        import QtQuick 2.15
        import QtQuick.Layouts 1.15
        Rectangle {
            property string labelText: ""
            Layout.fillWidth: true
            Layout.preferredHeight: 40
            color: "#313244"; radius: 4
            Text { text: parent.labelText; anchors.centerIn: parent; color: "white" }
        }
    )", QUrl());

    for (const QString &label : labels) {
        QObject *child = itemComp.create();
        QQuickItem *childItem = qobject_cast<QQuickItem *>(child);
        if (childItem) {
            childItem->setProperty("labelText", label);
            childItem->setParentItem(layout);
        }
    }

    return layout;
}
```

---

## Common Mistakes & Anti-Patterns

### 1. Anchoring children inside a Layout

```qml
// ❌ Warning: "Cannot specify left, right, horizontalCenter, fill or
//             centerIn anchors for items inside RowLayout."
RowLayout {
    Rectangle {
        anchors.verticalCenter: parent.verticalCenter  // ❌
        Layout.fillWidth: true
    }
}
```

### 2. Setting x/y inside a Positioner

```qml
// ❌ Bad — Positioner overrides manual x/y
Row {
    Rectangle { width: 50; height: 50; x: 100 }  // ❌ Row will override x
}

// ✅ Good — let the Positioner handle position; use margins for offset
Row {
    leftPadding: 100
    Rectangle { width: 50; height: 50 }
}
```

### 3. Forgetting `Layout.fillHeight: true` on the spacer

```qml
// ❌ Items crammed together; no spacing absorbed
ColumnLayout {
    Button { text: "OK" }
    Button { text: "Cancel" }
}

// ✅ Spacer absorbs remaining vertical space
ColumnLayout {
    anchors.fill: parent
    Button { text: "OK" }
    Item { Layout.fillHeight: true }   // ← spacer
    Button { text: "Cancel" }
}
```

### 4. Using implicitWidth but forgetting to set it in C++ items

```cpp
// ❌ Implicit size never set → Layout cannot size it properly
MyItem::MyItem(QQuickItem *parent) : QQuickItem(parent) {}

// ✅ Always call setImplicitWidth/Height so Layouts work correctly
MyItem::MyItem(QQuickItem *parent) : QQuickItem(parent) {
    setImplicitWidth(120);
    setImplicitHeight(40);
}
```

### 5. Deep anchor chains degrading performance

```qml
// ❌ Each item depends on the previous — O(N) cascade
Item { id: i0; width: 50 }
Item { id: i1; anchors.left: i0.right; width: 50 }
Item { id: i2; anchors.left: i1.right; width: 50 }
// ... 50 more items

// ✅ Use a Row Positioner instead
Row {
    spacing: 0
    Repeater { model: 52; Item { width: 50; height: 50 } }
}
```

---

## Summary

Qt QML offers three complementary positioning systems, each suited to different needs:

**Anchors** are the most flexible and fine-grained approach. They let you express relationships between any two items on screen — edges, centers, baselines — and are ideal for overlays, pinning elements to parent edges, and custom relative placement. Their cost is per binding, so avoid long sibling chains. Anchors can and should be used to position **containers** that hold Layouts or Positioners inside.

**Positioners** (`Row`, `Column`, `Grid`, `Flow`) are simple, fast, and declarative. They arrange fixed-size children in a single layout pass with uniform spacing. They lack size-awareness — children keep their declared sizes — making them perfect for static toolbars, icon grids, and badge rows where items don't need to stretch.

**Layouts** (`RowLayout`, `ColumnLayout`, `GridLayout`, `StackLayout`) are the most powerful option. They perform a two-pass measurement, respect `implicitWidth`/`implicitHeight`, and expose attached properties (`Layout.fillWidth`, `Layout.minimumWidth`, `Layout.alignment`, etc.) that allow children to participate in responsive resizing. They are the right choice for forms, dashboards, and any UI that must adapt to varying window sizes.

The systems compose cleanly as long as one rule is followed: **never apply both anchor geometry properties and Layout attached properties to the same item simultaneously.** A Layout container may be anchored to its parent; children inside a Layout must use `Layout.*` properties, not anchors. Positioner children must not have their `x`/`y` manually set.

For performance, prefer Positioners over long anchor chains for many sibling items, and reach for `ListView`/`TableView` with C++ models when item counts grow into the thousands.

---

*Qt documentation references: [Qt Quick Layouts Overview](https://doc.qt.io/qt-6/qtquicklayouts-overview.html) · [Anchor-based Layout in QML](https://doc.qt.io/qt-6/qtquick-positioning-anchors.html) · [Item Positioners](https://doc.qt.io/qt-6/qtquick-positioning-layouts.html)*