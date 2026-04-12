# 77. Delegate Recycling & ListView Optimisation

- **Problem framing** — ASCII diagram showing the naive vs. pooled delegate model
- **`cacheBuffer`** — pixel-buffer mechanics with an ASCII viewport diagram, QML configuration, and the complete `BigModel` C++/QML registration code
- **`displayMarginBeginning/End`** — ASCII before/after diagram, QML fade effect example
- **`reuseItems` (Qt 5.15+ TableView)** — pool timeline ASCII diagram, full QML delegate with `onPooled`/`onReused`, and a `TabModel` C++ stub
- **Delegate lifecycle hooks** — a complete ASCII lifecycle flowchart comparing ListView (implicit pool) vs. TableView (explicit pool), with a fully annotated delegate using all four hooks
- **`StreamModel`** — a live-updating C++ model that emits fine-grained `dataChanged()` with explicit roles — the essential companion to recycling
- **Performance comparison** — ASCII bar-chart of frame times and memory across strategies
- **Best practices checklist** — ASCII tick-box format
- **Summary** — prose explanation tying all four tools together


## Table of Contents

1. [Introduction](#introduction)
2. [The Problem: Naive List Rendering](#the-problem-naive-list-rendering)
3. [cacheBuffer](#cachebuffer)
4. [displayMarginBeginning and displayMarginEnd](#displaymarginbeginning-and-displaymarginend)
5. [reuseItems (Qt 5.15+ TableView)](#reuseitems-qt-515-tableview)
6. [Delegate Lifecycle Hooks](#delegate-lifecycle-hooks)
7. [Complete C++ Model Example](#complete-c-model-example)
8. [Performance Comparison](#performance-comparison)
9. [Best Practices Checklist](#best-practices-checklist)
10. [Summary](#summary)

---

## Introduction

Qt Quick's `ListView`, `GridView`, and (since Qt 5.15) `TableView` use a **delegate recycling** mechanism to avoid instantiating a QML component for every item in a potentially huge model. Instead of creating N delegates for N items, the engine maintains a small pool of delegate instances and reuses them as the user scrolls. Understanding and correctly configuring this mechanism is critical to building smooth, memory-efficient list UIs.

This document covers four interlocking tools:

| Tool | Component | Purpose |
|---|---|---|
| `cacheBuffer` | ListView / GridView | Eagerly create delegates outside the viewport |
| `displayMarginBeginning/End` | ListView / GridView | Extend the visible region without scrolling semantics |
| `reuseItems` | TableView (Qt 5.15+) | Opt-in to aggressive delegate pool reuse |
| `Component.onDestruction` / `ListView.onPooled` | Delegates | React to being recycled or destroyed |

---

## The Problem: Naive List Rendering

Without any optimisation, a list with 10,000 rows would need 10,000 live delegate instances even though only ~20 are visible at a time.

```
  Screen viewport (600 px tall, row height 40 px => ~15 visible)
  ┌─────────────────────────────────┐
  │  Item  0  ████████████████████  │ ← instantiated
  │  Item  1  ████████████████████  │ ← instantiated
  │  Item  2  ████████████████████  │ ← instantiated
  │   ...                           │
  │  Item 14  ████████████████████  │ ← instantiated
  └─────────────────────────────────┘
  Item  15  (offscreen)              ← also instantiated? NO → recycled
  Item  16  (offscreen)              ← also instantiated? NO → recycled
  ...
  Item 9999  (far offscreen)         ← NOT instantiated at all
```

The Qt Quick engine solves this with a **delegate pool**: destroyed delegates (when they scroll far enough away) are moved to a pool and re-bound to a new model index when needed.

---

## cacheBuffer

### What It Does

`cacheBuffer` specifies how many **pixels** beyond the visible area to keep live (pre-instantiated) delegates. The buffer extends equally in both the before-start and after-end directions.

```
  cacheBuffer: 200  (px above and below the viewport)

  ┌──────────────────────────────────┐  ─┐
  │  Item -5  (cache, not visible)   │   │ cacheBuffer = 200 px
  │  Item -4  (cache, not visible)   │   │
  └──────────────────────────────────┘  ─┤
  ┌──────────────────────────────────┐   │
  │  Item  0  ████ visible ████████  │   │
  │  Item  1  ████ visible ████████  │   │ Viewport
  │   ...                            │   │
  │  Item 14  ████ visible ████████  │   │
  └──────────────────────────────────┘  ─┤
  ┌──────────────────────────────────┐   │ cacheBuffer = 200 px
  │  Item 15  (cache, not visible)   │   │
  │  Item 16  (cache, not visible)   │  ─┘
  └──────────────────────────────────┘
  Item 17 ... 9999  → pool or not yet created
```

### QML Example

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ListView {
    id: listView
    width: 400
    height: 600
    model: myModel          // C++ QAbstractListModel

    // Keep 400 pixels worth of delegates pre-built above and below viewport.
    // Tune this: too low => jank on fast fling; too high => wasted RAM.
    cacheBuffer: 400

    delegate: ItemDelegate {
        width: listView.width
        height: 60
        text: model.display
    }
}
```

### C++ Model (for all examples)

```cpp
// bigmodel.h
#pragma once
#include <QAbstractListModel>
#include <QVector>
#include <QString>

struct DataItem {
    int     id;
    QString title;
    QString subtitle;
    bool    favourite;
};

class BigModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum Roles {
        IdRole       = Qt::UserRole + 1,
        TitleRole,
        SubtitleRole,
        FavouriteRole
    };

    explicit BigModel(QObject *parent = nullptr);

    // ---------- QAbstractListModel interface ----------
    int      rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    bool     setData(const QModelIndex &index, const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void populate(int count);

private:
    QVector<DataItem> m_items;
};
```

```cpp
// bigmodel.cpp
#include "bigmodel.h"

BigModel::BigModel(QObject *parent) : QAbstractListModel(parent) {}

int BigModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_items.size();
}

QVariant BigModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_items.size())
        return {};

    const DataItem &item = m_items.at(index.row());
    switch (role) {
    case IdRole:        return item.id;
    case TitleRole:     return item.title;
    case SubtitleRole:  return item.subtitle;
    case FavouriteRole: return item.favourite;
    case Qt::DisplayRole: return item.title;
    default:            return {};
    }
}

bool BigModel::setData(const QModelIndex &index, const QVariant &value, int role)
{
    if (!index.isValid() || index.row() >= m_items.size())
        return false;

    DataItem &item = m_items[index.row()];
    if (role == FavouriteRole) {
        item.favourite = value.toBool();
        emit dataChanged(index, index, {FavouriteRole});
        return true;
    }
    return false;
}

Qt::ItemFlags BigModel::flags(const QModelIndex &index) const
{
    if (!index.isValid()) return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable;
}

QHash<int, QByteArray> BigModel::roleNames() const
{
    return {
        { IdRole,        "itemId"    },
        { TitleRole,     "title"     },
        { SubtitleRole,  "subtitle"  },
        { FavouriteRole, "favourite" },
        { Qt::DisplayRole, "display" },
    };
}

void BigModel::populate(int count)
{
    beginResetModel();
    m_items.clear();
    m_items.reserve(count);
    for (int i = 0; i < count; ++i) {
        m_items.append({ i,
                         QStringLiteral("Item %1").arg(i),
                         QStringLiteral("Subtitle %1").arg(i),
                         (i % 7 == 0) });
    }
    endResetModel();
}
```

### Registering With QML

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "bigmodel.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    BigModel model;
    model.populate(10000);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("myModel", &model);
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));

    return app.exec();
}
```

### Tuning cacheBuffer

```cpp
// Utility: estimate a reasonable cacheBuffer from item height
// Rule of thumb: cacheBuffer = 3 * itemHeight * visibleItemCount
// But start with a concrete pixel value like 240–600.

// In QML you can also bind it dynamically:
//   cacheBuffer: listView.height * 2
```

```qml
ListView {
    id: listView
    cacheBuffer: height * 2   // keep 2x viewport worth pre-built
    // ...
}
```

---

## displayMarginBeginning and displayMarginEnd

### What It Does

`displayMarginBeginning` and `displayMarginEnd` extend the **display region** without affecting scrolling geometry. Items in the margin are rendered but are still considered "outside" the content area for positioning purposes.

This is useful for:
- Sticky headers that overlap the list edge
- Shadow / fade-out overlays that peek into the list from outside its clip rect
- Parallax effects where list items must be visible slightly behind another element

```
  Without margins:
  ┌────────────────────────────────┐
  │  Item 0  ██████ (top edge)     │
  │  Item 1  ██████                │
  │  ...                           │
  │  Item N  ██████ (bottom edge)  │
  └────────────────────────────────┘

  displayMarginBeginning: 40, displayMarginEnd: 40:
  ┌────────────────────────────────┐  ← clip rect / ListView boundary
  │  Item -1  (40 px, partially    │  ← displayMarginBeginning
  │            visible above top)  │
  ├────────────────────────────────┤  ← content start
  │  Item 0   ████ normal ████████ │
  │  ...                           │
  │  Item N   ████ normal ████████ │
  ├────────────────────────────────┤  ← content end
  │  Item N+1 (40 px below bottom) │  ← displayMarginEnd
  └────────────────────────────────┘
```

### QML Example

```qml
ListView {
    id: listView
    width: 400
    height: 600
    clip: true
    model: myModel

    // Render 80 px of delegates ABOVE the first visible item.
    // Useful when a translucent toolbar overlaps the list top.
    displayMarginBeginning: 80

    // Render 80 px of delegates BELOW the last visible item.
    // Useful for a "load more" spinner peeking in from the bottom.
    displayMarginEnd: 80

    cacheBuffer: 300

    delegate: ItemDelegate {
        width: listView.width
        height: 60
        text: model.title
        opacity: {
            // Fade items in the margin region
            var top    = listView.contentY - listView.displayMarginBeginning
            var bottom = listView.contentY + listView.height + listView.displayMarginEnd
            var itemY  = y
            if (itemY < listView.contentY) {
                return Math.max(0, (itemY - top) /
                                   listView.displayMarginBeginning)
            }
            return 1.0
        }
    }
}
```

---

## reuseItems (Qt 5.15+ TableView)

### What It Does

`TableView` (Qt 5.15+) introduced an explicit **`reuseItems`** property (default `true`). When enabled, the engine puts delegates into an item-pool instead of destroying them when they scroll out of view. Re-entering the viewport reuses a pooled delegate rather than constructing a fresh one.

```
  Scroll direction →→→

  Pool:  [ DelegateInstance_A ]  [ DelegateInstance_B ]
                 │                        │
                 └──── rebound ───────────┘
                       to new model index
                       via TableView.onReused

  Timeline of a single delegate instance:

  Created ──► In View ──► Pooled ──► In View (rebound) ──► Pooled ──► ...
              (bound       (Component.onDestruction     (onReused
              to row 3)     NOT called)                  called)
```

### QML Example with reuseItems

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15

TableView {
    id: tableView
    width: 800
    height: 600
    model: myTableModel       // QAbstractTableModel subclass

    // Enable (default true) the item pool. Set false only for debugging.
    reuseItems: true

    columnWidthProvider: function(col)  { return 200 }
    rowHeightProvider:   function(row)  { return 50  }

    delegate: Rectangle {
        id: cell
        color: row % 2 === 0 ? "#f0f4ff" : "#ffffff"
        border.color: "#dde"

        // --- Pooled lifecycle ---

        // Called when this instance is taken FROM the pool and rebound
        // to a new (row, column). Reset all state here.
        TableView.onReused: {
            progressBar.value = 0
            highlightAnimation.stop()
            cell.color = row % 2 === 0 ? "#f0f4ff" : "#ffffff"
        }

        // Called when this instance is placed INTO the pool.
        // Good place to cancel animations or timers.
        TableView.onPooled: {
            highlightAnimation.stop()
        }

        // NOTE: Component.onCompleted is called ONLY on first creation,
        // NOT when the delegate is reused from the pool!

        Text {
            anchors.centerIn: parent
            text: model.display
        }

        ProgressBar {
            id: progressBar
            anchors.bottom: parent.bottom
            width: parent.width
            height: 4
            value: model.progress     // role from C++ model
        }

        SequentialAnimation on color {
            id: highlightAnimation
            running: model.isNew      // role: bool
            loops: 3
            ColorAnimation { to: "#fffbe6"; duration: 300 }
            ColorAnimation { to: cell.color; duration: 300 }
        }
    }
}
```

### C++ TableModel Stub

```cpp
// tabmodel.h
#pragma once
#include <QAbstractTableModel>

class TabModel : public QAbstractTableModel
{
    Q_OBJECT
public:
    enum Roles {
        ProgressRole = Qt::UserRole + 1,
        IsNewRole
    };

    explicit TabModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void populate(int rows, int cols);

private:
    int m_rows = 0;
    int m_cols = 0;
};
```

```cpp
// tabmodel.cpp
#include "tabmodel.h"
#include <cmath>

TabModel::TabModel(QObject *parent) : QAbstractTableModel(parent) {}

int TabModel::rowCount(const QModelIndex &parent) const
{ return parent.isValid() ? 0 : m_rows; }

int TabModel::columnCount(const QModelIndex &parent) const
{ return parent.isValid() ? 0 : m_cols; }

QVariant TabModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid()) return {};
    int r = index.row(), c = index.column();

    switch (role) {
    case Qt::DisplayRole:
        return QStringLiteral("R%1 C%2").arg(r).arg(c);
    case ProgressRole:
        // Fake deterministic progress value
        return std::fmod((r * 13 + c * 7) / 100.0, 1.0);
    case IsNewRole:
        return (r + c) % 20 == 0;
    default:
        return {};
    }
}

QHash<int, QByteArray> TabModel::roleNames() const
{
    return {
        { Qt::DisplayRole, "display"  },
        { ProgressRole,    "progress" },
        { IsNewRole,       "isNew"    },
    };
}

void TabModel::populate(int rows, int cols)
{
    beginResetModel();
    m_rows = rows;
    m_cols = cols;
    endResetModel();
}
```

---

## Delegate Lifecycle Hooks

### Complete Lifecycle Diagram

```
  ┌─────────────────────────────────────────────────────────────────┐
  │                    DELEGATE LIFECYCLE                           │
  └─────────────────────────────────────────────────────────────────┘

  ListView / GridView  (reuseItems not available, pool is implicit)
  ─────────────────────────────────────────────────────────────────

   [Model populated]
         │
         ▼
   Component.onCompleted ◄─────────────────────────────┐
   (first creation only)                               │
         │                                             │ (if outside
         ▼                                             │  cacheBuffer
   [Item enters viewport]                              │  range AND
         │                                             │  list is
         ▼                                             │  created fresh)
   [Item leaves viewport]
         │
         ├─── within cacheBuffer ──► stays alive, bound
         │
         └─── beyond cacheBuffer ──► Component.onDestruction
                                     then item is DESTROYED
                                     (or returned to internal pool
                                      for next delegate of same type)


  TableView (Qt 5.15+, reuseItems: true)
  ─────────────────────────────────────

   [Model populated]
         │
         ▼
   Component.onCompleted   (first creation only, once per instance)
         │
         ▼
   [Item enters viewport]
   TableView.onReused?  ──── NO (first time)
         │
         ▼
   [Item leaves viewport]
   TableView.onPooled      ← fired when entering pool
         │
         ▼
   [Pool holds instance]   ← Component.onDestruction NOT fired
         │
         ▼
   [Item needed again]
   TableView.onReused      ← fired; rebind your state here!
         │
         ▼
   [Item enters viewport again] ...
```

### ListView.onPooled / ListView.onReused (Qt 5.15+)

ListView also gained `ListView.onPooled` and `ListView.onReused` in Qt 5.15 when delegate recycling is active.

```qml
// ListView delegate with full lifecycle awareness
delegate: Item {
    id: root
    width: listView.width
    height: 72

    // ── First creation ──────────────────────────────────────────
    Component.onCompleted: {
        console.log("Created delegate for index", index)
        // Expensive one-time setup (e.g. load a shader, open a socket)
        heavyLoader.active = true
    }

    // ── About to enter pool (scroll away) ───────────────────────
    ListView.onPooled: {
        console.log("Pooled, was index", index)
        // Pause expensive operations
        videoPlayer.pause()
        ticker.running = false
    }

    // ── Reused from pool (scroll back) ──────────────────────────
    ListView.onReused: {
        console.log("Reused, now index", index)
        // MUST reset all state that depends on model data
        videoPlayer.source = model.videoUrl
        ticker.running = model.live
        avatar.source   = model.avatarUrl
    }

    // ── Destroyed (beyond cacheBuffer or view destroyed) ────────
    Component.onDestruction: {
        console.log("Destroyed delegate")
        // Release any native resources: file handles, network sockets...
        heavyLoader.active = false
    }

    // ── Content ─────────────────────────────────────────────────
    Image {
        id: avatar
        anchors { left: parent.left; verticalCenter: parent.verticalCenter }
        anchors.margins: 12
        width: 48; height: 48
        source: model.avatarUrl
        fillMode: Image.PreserveAspectCrop
    }

    Column {
        anchors { left: avatar.right; right: parent.right
                  verticalCenter: parent.verticalCenter
                  margins: 12 }
        Text { text: model.title;    font.bold: true  }
        Text { text: model.subtitle; color: "#666"    }
    }

    Loader {
        id: heavyLoader
        active: false
        sourceComponent: ShaderEffect { /* ... */ }
    }

    NumberAnimation {
        id: ticker
        running: false
        target: root; property: "opacity"
        from: 1; to: 0.5; duration: 800
        loops: Animation.Infinite; alwaysRunToEnd: true
    }
}
```

---

## Complete C++ Model Example

A model that emits fine-grained change signals — critical so delegate recycling only rebinds what changed, not the whole item.

```cpp
// streammodel.h  — a model that live-updates rows
#pragma once
#include <QAbstractListModel>
#include <QTimer>
#include <QVector>
#include <QRandomGenerator>

struct StreamRow {
    int     id;
    QString label;
    double  value;
    bool    alert;
};

class StreamModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int rowCount READ rowCount NOTIFY rowCountChanged)

public:
    enum Roles {
        LabelRole = Qt::UserRole + 1,
        ValueRole,
        AlertRole
    };

    explicit StreamModel(QObject *parent = nullptr);

    int      rowCount(const QModelIndex &p = {}) const override;
    QVariant data(const QModelIndex &idx, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void start(int rowCount, int intervalMs = 200);
    Q_INVOKABLE void stop();

signals:
    void rowCountChanged();

private slots:
    void tick();

private:
    QVector<StreamRow> m_rows;
    QTimer             m_timer;
};
```

```cpp
// streammodel.cpp
#include "streammodel.h"

StreamModel::StreamModel(QObject *parent) : QAbstractListModel(parent)
{
    connect(&m_timer, &QTimer::timeout, this, &StreamModel::tick);
}

int StreamModel::rowCount(const QModelIndex &p) const
{ return p.isValid() ? 0 : m_rows.size(); }

QVariant StreamModel::data(const QModelIndex &idx, int role) const
{
    if (!idx.isValid() || idx.row() >= m_rows.size()) return {};
    const auto &r = m_rows.at(idx.row());
    switch (role) {
    case Qt::DisplayRole:
    case LabelRole: return r.label;
    case ValueRole: return r.value;
    case AlertRole: return r.alert;
    default: return {};
    }
}

QHash<int, QByteArray> StreamModel::roleNames() const
{
    return { {LabelRole, "label"}, {ValueRole, "value"}, {AlertRole, "alert"} };
}

void StreamModel::start(int rowCount, int intervalMs)
{
    beginResetModel();
    m_rows.resize(rowCount);
    for (int i = 0; i < rowCount; ++i)
        m_rows[i] = { i, QStringLiteral("Sensor %1").arg(i), 0.0, false };
    endResetModel();
    emit this->rowCountChanged();
    m_timer.start(intervalMs);
}

void StreamModel::stop() { m_timer.stop(); }

void StreamModel::tick()
{
    // Update a random subset of rows — emit fine-grained dataChanged
    auto *rng = QRandomGenerator::global();
    int   n   = qMax(1, m_rows.size() / 10);

    for (int k = 0; k < n; ++k) {
        int i = rng->bounded(m_rows.size());
        m_rows[i].value = rng->generateDouble() * 100.0;
        m_rows[i].alert = m_rows[i].value > 85.0;

        // Emit ONLY the changed roles — avoids full delegate rebind
        QModelIndex idx = index(i);
        emit dataChanged(idx, idx, { ValueRole, AlertRole });
    }
}
```

### QML Consumer with Full Optimisation

```qml
// optimised_list.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Page {
    id: root

    ListView {
        id: lv
        anchors.fill: parent
        model: streamModel        // registered in main.cpp

        cacheBuffer: lv.height    // 1× viewport ahead+behind
        displayMarginBeginning: 0
        displayMarginEnd: 48      // room for FAB / bottom navigation

        // Prevent unnecessary layout passes
        reuseItems: true          // ListView gained this in Qt 5.15 too

        spacing: 1
        clip: true

        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        delegate: SensorRow {
            // ← custom component defined below
            width: lv.width

            // Bind roles explicitly (not model object) to get role-level
            // change notifications, not whole-item redraws.
            rowLabel: model.label
            rowValue: model.value
            rowAlert: model.alert

            ListView.onReused: {
                // Reset animations; bindings will re-apply automatically
                pulseAnim.stop()
                pulseAnim.running = rowAlert
            }
        }
    }

    Component.onCompleted: streamModel.start(5000, 150)
}
```

```qml
// SensorRow.qml  — reuse-safe delegate component
import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    id: sensorRow
    height: 56

    property string rowLabel: ""
    property real   rowValue: 0.0
    property bool   rowAlert: false

    Rectangle {
        anchors.fill: parent
        color: sensorRow.rowAlert ? "#fff0f0" : "white"

        Behavior on color { ColorAnimation { duration: 200 } }

        Text {
            id: labelText
            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
            anchors.leftMargin: 16
            text: sensorRow.rowLabel
            font.pixelSize: 14
        }

        Text {
            id: valueText
            anchors { right: parent.right; verticalCenter: parent.verticalCenter }
            anchors.rightMargin: 16
            text: sensorRow.rowValue.toFixed(1)
            font.pixelSize: 14
            font.bold: sensorRow.rowAlert
            color: sensorRow.rowAlert ? "#c00" : "#333"
        }

        Rectangle {
            id: alertDot
            anchors { right: valueText.left; verticalCenter: parent.verticalCenter }
            anchors.rightMargin: 8
            width: 8; height: 8; radius: 4
            color: "#e00"
            visible: sensorRow.rowAlert

            SequentialAnimation on scale {
                id: pulseAnim
                running: sensorRow.rowAlert
                loops: Animation.Infinite
                NumberAnimation { to: 1.4; duration: 400; easing.type: Easing.InOutSine }
                NumberAnimation { to: 1.0; duration: 400; easing.type: Easing.InOutSine }
            }
        }
    }
}
```

---

## Performance Comparison

```
  Memory usage vs. list size (10,000 items, delegate height 60 px, viewport 600 px)

  Strategy               Alive delegates   Peak RAM (approx)
  ─────────────────────────────────────────────────────────
  No recycling (naive)       10,000            ~200 MB
  Default ListView               15            ~  1 MB
  cacheBuffer 600 px             35            ~  2 MB
  cacheBuffer 600 + reuseItems   35            ~  2 MB  (faster scroll)

  Frame time at 60 fps target (fast fling, 100 px/frame):

  No cacheBuffer         ██████████████░░  ~14 ms  (jank!)
  cacheBuffer: 300       ████████░░░░░░░░  ~ 8 ms
  cacheBuffer: 600       ██████░░░░░░░░░░  ~ 6 ms
  cacheBuffer + reuse    █████░░░░░░░░░░░  ~ 5 ms  (pool hit)

  ░ = frame budget remaining    █ = time spent
```

---

## Best Practices Checklist

```
  Delegate Optimisation Checklist
  ════════════════════════════════════════════════════════

  [✓]  Set cacheBuffer to at least 1× the viewport height
  [✓]  Bind individual roles, NOT the whole model object
       GOOD: text: model.title
       BAD:  property var item: model   // causes full rebind on any role change

  [✓]  Use displayMarginBeginning/End only when a UI element
       visually overlaps the list boundary

  [✓]  For TableView (Qt 5.15+): keep reuseItems: true (default)
       and handle TableView.onReused to reset delegate state

  [✓]  For ListView (Qt 5.15+): implement ListView.onPooled to
       pause animations/timers, and ListView.onReused to reset them

  [✓]  Never do expensive work in Component.onCompleted that
       depends on model data — do it in onReused too (or instead)

  [✓]  Emit dataChanged() with explicit roles list from C++
       to avoid full-delegate redraws

  [✓]  Avoid implicit QML bindings on the whole `model` role-bag;
       prefer explicit role properties (property string title: model.title)

  [✓]  Profile with Qt Quick Profiler / QML Profiler before
       increasing cacheBuffer — more is not always better
```

---

## Summary

Qt Quick's delegate recycling is a cornerstone of scalable list performance. The key takeaways are:

**`cacheBuffer`** keeps a pixel-measured band of delegates alive beyond the viewport edges. This smooths scrolling at the cost of extra memory and is the first knob to reach for when experiencing jank during fast flings. Set it to approximately one to two viewport heights and profile to confirm the trade-off.

**`displayMarginBeginning` / `displayMarginEnd`** extend the *rendered* region without affecting scroll geometry. They are niche tools suited for UI situations where another element visually overlaps the list boundary and items must be visible underneath it.

**`reuseItems`** (TableView, Qt 5.15+) opts into an explicit item pool. Delegates are parked rather than destroyed when they scroll away, saving the cost of QML component instantiation on every reuse. The mandatory companion is handling `TableView.onReused` (and its ListView equivalent) to reset any state that was valid for the previous model index but is stale after rebinding.

**`Component.onDestruction`** fires when a delegate is genuinely destroyed — either because it scrolled past the `cacheBuffer` limit or because the view itself is being torn down. Use it to release native resources. With `reuseItems` active, destruction is rare; most "leave-viewport" events produce `onPooled`, not `onDestruction`.

Together these four mechanisms allow a `ListView` or `TableView` to scroll through hundreds of thousands of model items using only a few dozen live QML objects, maintaining smooth 60 fps animation even on constrained embedded hardware.