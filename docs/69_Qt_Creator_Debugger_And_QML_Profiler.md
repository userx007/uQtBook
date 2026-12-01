# 69. Qt Creator Debugger & QML Profiler

- **GDB/LLDB Pretty-Printers** — how Qt Creator's Python printer scripts work, a table of all common Qt types (before/after), and a custom `qdump__Person` dumper example with ASCII views of the IDE's Locals pane
- **Debugger Setup** — a `CMakeLists.txt` for debug builds, a full `DataModel` class with `QList<Person>`, `QMap`, and `QVariant` fields, and an ASCII mockup of the Locals & Expressions pane showing expanded Qt containers
- **QML Profiler Timeline** — an ASCII timeline showing JavaScript, Bindings, Signal Handlers, Rendering, and Compiling lanes across three frames, plus an event-category reference table
- **Binding Evaluations** — a "bad bindings" QML example with three redundant `progress`-dependent bindings, refactored to a `QtObject`-derived approach, plus a C++ `BindingMonitor` helper and a profiler binding report table
- **Signal Handlers** — a C++ `Sensor` class emitting at ~60 fps, QML handlers showing the fast (property update) vs. slow (sync I/O) pattern, with `WorkerScript` delegation, and profiler output
- **Paint Times** — a custom `QSGGeometryNode`/`QQuickItem` scene graph implementation, diagram of the sync/render/GPU pipeline, and an annotated ASCII frame table highlighting a texture-upload spike
- **Frame Analysis** — a full `FrameAnalyzer` class wired to `QQuickWindow` signals, exposed to QML as a context property, with a live HUD overlay component
- **Practical Workflows** — four step-by-step ASCII walkthroughs for crash debugging, jank frame identification, GDB command-line tips, and useful environment variables

---

## Table of Contents

1. [Introduction](#introduction)
2. [GDB/LLDB Pretty-Printers for Qt Types](#gdblldb-pretty-printers-for-qt-types)
3. [Setting Up the Debugger in Qt Creator](#setting-up-the-debugger-in-qt-creator)
4. [Custom Pretty-Printers](#custom-pretty-printers)
5. [QML Profiler: Timeline and Event Categories](#qml-profiler-timeline-and-event-categories)
6. [Binding Evaluations](#binding-evaluations)
7. [Signal Handlers](#signal-handlers)
8. [Paint Times](#paint-times)
9. [CPU and GPU Frame Analysis](#cpu-and-gpu-frame-analysis)
10. [Practical Debugging Workflows](#practical-debugging-workflows)
11. [Summary](#summary)

---

## Introduction

Qt Creator integrates two powerful diagnostics subsystems: a debugger front-end that
layers GDB (Linux/Windows) or LLDB (macOS/iOS) with Qt-aware pretty-printers, and a
QML Profiler that captures fine-grained timeline data about JavaScript, bindings,
signal delivery, and rendering. Together they let you inspect Qt containers with
human-readable values in the debugger and identify millisecond-level performance
regressions in QML applications.

```
+--------------------------------------------------+
|              Qt Creator IDE                      |
|  +------------------+  +---------------------+   |
|  |   Debugger View  |  |   QML Profiler View |   |
|  |  (GDB / LLDB)    |  |  (Timeline + Stats) |   |
|  +--------+---------+  +---------+-----------+   |
|           |                      |               |
|    Pretty-Printers           QML Engine          |
|    for Qt Types              Instrumentation     |
|  (QString, QList …)        (bindings, signals,   |
|                               paint, JS)         |
+--------------------------------------------------+
```

---

## GDB/LLDB Pretty-Printers for Qt Types

Qt Creator ships a set of Python-based pretty-printer scripts (located in
`$QTCREATOR_DIR/share/qtcreator/debugger/`) that teach GDB and LLDB how to display
Qt internals in a readable form. Without them, a `QString` looks like a pointer to
a `QStringPrivate` struct full of raw offsets. With them it renders as `"Hello, Qt!"`.

### How Pretty-Printers Work

```
Debugger (GDB/LLDB)
       |
       |  reads memory of Qt object
       v
Python pretty-printer script
       |
       |  parses Qt internal layout (d-pointer, COW ref count, …)
       v
Human-readable value shown in IDE Locals/Expressions pane
```

Qt Creator auto-loads the scripts via `.gdbinit` injection or LLDB's
`command script import` mechanism. You can inspect or extend these scripts from:

```
$HOME/.config/QtProject/qtcreator/debugger/   (user overrides)
```

### Commonly Formatted Qt Types

| Qt Type           | Raw View (without printer)          | Pretty View (with printer)           |
|-------------------|-------------------------------------|--------------------------------------|
| `QString`         | `{d = 0x55a3f1c02090}`              | `"Hello, Qt!"`                       |
| `QStringList`     | `{d = 0x...}`                       | `["alpha", "beta", "gamma"]`         |
| `QList<int>`      | `{d = 0x...}`                       | `[1, 2, 3, 4]`                       |
| `QMap<K,V>`       | `{d = 0x...}`                       | `{"key1": 10, "key2": 20}`           |
| `QHash<K,V>`      | `{d = 0x...}`                       | `{42: "hello", 7: "world"}`          |
| `QVariant`        | `{d = {type=10, ...}}`              | `QVariant(int, 42)`                  |
| `QRect`           | `{x1=10, y1=20, x2=109, y2=119}`    | `100x100+10+20`                      |
| `QDateTime`       | `{d = 0x...}`                       | `2024-06-15 14:30:00`                |
| `QUrl`            | `{d = 0x...}`                       | `"https://qt.io"`                    |

---

## Setting Up the Debugger in Qt Creator

### Basic Debug Build Configuration (CMakeLists.txt)

```cmake
cmake_minimum_required(VERSION 3.16)
project(MyQtApp VERSION 1.0)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Quick Qml)

# Debug build flags — ensure symbols and no optimization
set(CMAKE_BUILD_TYPE Debug)
set(CMAKE_CXX_FLAGS_DEBUG "-g3 -O0 -fno-omit-frame-pointer")

qt_add_executable(MyQtApp
    main.cpp
    mainwindow.cpp
    datamodel.cpp
)

target_link_libraries(MyQtApp PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::Quick
    Qt6::Qml
)
```

### A Debuggable Qt Application

```cpp
// datamodel.h
#pragma once
#include <QObject>
#include <QString>
#include <QList>
#include <QMap>
#include <QVariant>

struct Person {
    QString name;
    int     age;
    QString email;
};

class DataModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)

public:
    explicit DataModel(QObject *parent = nullptr);

    QString title() const { return m_title; }
    void setTitle(const QString &t);

    void loadData();
    Person findPerson(const QString &name) const;
    QList<Person> personsAboveAge(int minAge) const;

signals:
    void titleChanged(const QString &title);
    void dataLoaded(int count);

private:
    QString          m_title;
    QList<Person>    m_persons;
    QMap<QString, QVariant> m_metadata;
};
```

```cpp
// datamodel.cpp
#include "datamodel.h"
#include <QDateTime>
#include <QDebug>

DataModel::DataModel(QObject *parent)
    : QObject(parent)
    , m_title("Untitled")
{
}

void DataModel::setTitle(const QString &t)
{
    if (m_title == t)
        return;
    m_title = t;
    emit titleChanged(m_title);  // <-- set breakpoint here to inspect m_title
}

void DataModel::loadData()
{
    // Populate data — inspect m_persons in the debugger after this runs
    m_persons = {
        {"Alice",   34, "alice@example.com"},
        {"Bob",     27, "bob@example.com"},
        {"Charlie", 41, "charlie@example.com"},
        {"Diana",   29, "diana@example.com"}
    };

    m_metadata["version"]   = QVariant(2);
    m_metadata["source"]    = QVariant(QString("database"));
    m_metadata["timestamp"] = QVariant(QDateTime::currentDateTime());

    emit dataLoaded(m_persons.size());
}

Person DataModel::findPerson(const QString &name) const
{
    // Breakpoint here: hover over 'name' to see QString value via pretty-printer
    for (const auto &p : m_persons) {
        if (p.name == name)
            return p;
    }
    return {};
}

QList<Person> DataModel::personsAboveAge(int minAge) const
{
    QList<Person> result;
    for (const auto &p : m_persons) {
        if (p.age > minAge)
            result.append(p);
    }
    // Breakpoint here: 'result' shown as [{"Alice",34,...}, {"Charlie",41,...}]
    return result;
}
```

### Inspecting Qt Types at a Breakpoint

```
Locals and Expressions pane (Qt Creator debugger) — ASCII mockup:

 Name            Value                          Type
 ─────────────────────────────────────────────────────────────────
 ▶ this          DataModel (0x55a3f1c04b20)     DataModel *
 ▼ m_persons     <4 items>                      QList<Person>
     [0]         {name="Alice", age=34, ...}    Person
     [1]         {name="Bob",   age=27, ...}    Person
     [2]         {name="Charlie",age=41,...}    Person
     [3]         {name="Diana", age=29, ...}    Person
 ▼ m_metadata    <3 items>                      QMap<QString,QVariant>
     "source"    QVariant(QString,"database")   QVariant
     "timestamp" QVariant(QDateTime,2024-06-15) QVariant
     "version"   QVariant(int,2)                QVariant
 ▼ m_title       "Untitled"                     QString
```

---

## Custom Pretty-Printers

For your own types that contain Qt members, Qt Creator lets you add Python printer
scripts or use the built-in `dumper` framework. The simplest path is writing a
`.py` file in `~/.config/QtProject/qtcreator/debugger/`.

### Writing a Custom Dumper (Python)

```python
# ~/.config/QtProject/qtcreator/debugger/my_dumpers.py
#
# Qt Creator custom dumper for the 'Person' struct.
# Extend the built-in qdump__ convention used by Qt Creator's dumper engine.

def qdump__Person(d, value):
    """Pretty-printer for the Person struct."""
    name  = d.formattedValue(value["name"])   # uses QString printer internally
    age   = value["age"].integer()
    email = d.formattedValue(value["email"])

    # Display a compact summary in the Value column
    d.putValue(f"{name}, age {age}")

    # Expand sub-fields when the user clicks the arrow
    d.putExpandable()
    if d.isExpanded():
        with Children(d):
            d.putSubItem("name",  value["name"])
            d.putSubItem("age",   value["age"])
            d.putSubItem("email", value["email"])
```

### Registering the Dumper File

In Qt Creator go to:  
**Edit → Preferences → Debugger → Locals & Expressions → Extra Debugging Helpers**  
(on macOS: **Qt Creator → Preferences**)  
and add the path to `my_dumpers.py`.

Result in the IDE:

```
 Name        Value                   Type
 ──────────────────────────────────────────
 ▶ p         Alice, age 34           Person
```

Click the arrow:

```
 Name        Value                   Type
 ──────────────────────────────────────────
 ▼ p         Alice, age 34           Person
     name    "Alice"                 QString
     age     34                      int
     email   "alice@example.com"     QString
```

---

## QML Profiler: Timeline and Event Categories

The QML Profiler captures events from the Qt Quick runtime and groups them into
categories on a microsecond-resolution timeline. Enable it by running your app via
**Analyze → QML Profiler** and clicking the **Start QML Profiler** button (Analyze mode).

### Timeline Overview

```
Time (ms)  0        16        32        48        64        80
           |         |         |         |         |         |
JavaScript |==|   |=====|                    |==|
           |
Bindings   |  |=| |=| |=|  |=|  |=|  |=|  |=|  |=|  |=|
           |
Signal H.  |        |==|              |====|
           |
Rendering  |                |========|         |=========|
           |
Compiling  |=====|
           |
           ^frame1          ^frame2            ^frame3
           16.2ms            18.7ms             22.1ms
```

Each horizontal bar represents one invocation of a category. Thin bars are fast;
wide bars indicate work that may push frame times past the 16.67 ms (60 fps) budget.

### Event Categories

| Category              | What it measures                                    |
|-----------------------|-----------------------------------------------------|
| **JavaScript**        | QML/JS function execution time                      |
| **Bindings**          | Property binding re-evaluation                      |
| **Signal Handlers**   | `onXxx:` handler execution                          |
| **Creating**          | QML component instantiation                         |
| **Compiling**         | QML file compilation to bytecode                    |
| **Rendering**         | Scene graph sync + render (shown as *Painting* / *Scene Graph* in Qt Creator) |
| **Pixmap cache**      | Image load/decode/cache activity                    |
| **Memory**            | Heap allocation samples                             |

---

## Binding Evaluations

Property bindings are the core reactive mechanism in QML. Every time a dependency
changes, the binding re-runs. Excessive bindings or bindings that trigger further
bindings (binding chains) are a common performance problem.

### QML With Potential Binding Issues

```qml
// BadBindings.qml
import QtQuick
import QtQuick.Controls

Rectangle {
    id: root
    width: 800
    height: 600

    property real progress: 0.0  // animated 0..1

    // ❌ Problem: Three separate bindings each read 'progress'
    //    and each triggers a downstream repaint
    Rectangle {
        id: bar
        width: root.width * root.progress          // binding 1
        height: 30
        color: Qt.rgba(root.progress, 0, 0, 1)    // binding 2 — recalculates on every frame
        opacity: root.progress > 0.5 ? 1.0 : 0.5  // binding 3
        anchors.top: parent.top
    }

    Text {
        // ❌ String concatenation inside a binding is expensive
        text: "Progress: " + Math.round(root.progress * 100) + "% — " +
              (root.progress > 0.5 ? "over half" : "under half")
        anchors.centerIn: parent
    }

    NumberAnimation on progress {
        from: 0; to: 1; duration: 2000; loops: Animation.Infinite
    }
}
```

```qml
// GoodBindings.qml — optimised version
import QtQuick

Rectangle {
    id: root
    width: 800
    height: 600

    property real progress: 0.0

    // ✅ Derived values computed once in JS, referenced multiple times
    QtObject {
        id: derived
        readonly property real barWidth:    root.width * root.progress
        readonly property color barColor:   Qt.rgba(root.progress, 0, 0, 1)
        readonly property real barOpacity:  root.progress > 0.5 ? 1.0 : 0.5
        readonly property string labelText: "Progress: %1%".arg(Math.round(root.progress * 100))
    }

    Rectangle {
        id: bar
        width:   derived.barWidth    // single dependency
        height:  30
        color:   derived.barColor
        opacity: derived.barOpacity
        anchors.top: parent.top
    }

    Text {
        text: derived.labelText
        anchors.centerIn: parent
    }

    NumberAnimation on progress {
        from: 0; to: 1; duration: 2000; loops: Animation.Infinite
    }
}
```

### Exposing Binding Diagnostics from C++

```cpp
// bindingmonitor.h
#pragma once
#include <QObject>
#include <QElapsedTimer>
#include <QDebug>
#include <functional>

// Attach to a QML engine to log slow binding evaluations
class BindingMonitor : public QObject
{
    Q_OBJECT
public:
    explicit BindingMonitor(QObject *parent = nullptr) : QObject(parent) {}

    // Call from C++ to time a specific QML property re-evaluation
    static void measureBinding(const QString &bindingDesc,
                               std::function<void()> eval)
    {
        QElapsedTimer t;
        t.start();
        eval();
        qint64 us = t.nsecsElapsed() / 1000;
        if (us > 500) {  // warn if binding takes > 0.5 ms
            qWarning() << "[BindingMonitor] SLOW binding" << bindingDesc
                       << us << "µs";
        }
    }
};
```

### Reading Binding Data in the Profiler

```
QML Profiler — Bindings timeline section (ASCII representation):

 Binding ID   Location                  Duration    Depth   Calls
 ──────────────────────────────────────────────────────────────────
 #0042        BadBindings.qml:12        0.8 ms      1        240
 #0043        BadBindings.qml:13        0.6 ms      1        240
 #0044        BadBindings.qml:17        1.4 ms      2        240   ← slow
 #0045        GoodBindings.qml:14       0.05 ms     1        240
```

Depth > 1 indicates a binding that triggered another binding (chain). These multiply
CPU work per frame.

---

## Signal Handlers

`onXxx:` handlers appear as **Signal Handler** events in the profiler. Long handlers
stall the main (GUI) thread and delay the next frame.

### C++ Side — Emitting Signals

```cpp
// sensor.h
#pragma once
#include <QObject>
#include <QString>
#include <QTimer>

class Sensor : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double value READ value NOTIFY valueChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)

public:
    explicit Sensor(QObject *parent = nullptr);
    double  value()  const { return m_value;  }
    QString status() const { return m_status; }

public slots:
    void start();
    void stop();

signals:
    void valueChanged(double newValue);
    void statusChanged(const QString &newStatus);
    void alertTriggered(double threshold, double actual);

private slots:
    void onTimer();

private:
    QTimer  *m_timer  = nullptr;
    double   m_value  = 0.0;
    QString  m_status = "idle";
};
```

```cpp
// sensor.cpp
#include "sensor.h"
#include <QRandomGenerator>
#include <algorithm>
#include <cmath>

Sensor::Sensor(QObject *parent) : QObject(parent)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(16);  // ~60 fps
    connect(m_timer, &QTimer::timeout, this, &Sensor::onTimer);
}

void Sensor::start()
{
    m_status = "running";
    emit statusChanged(m_status);
    m_timer->start();
}

void Sensor::stop()
{
    m_timer->stop();
    m_status = "stopped";
    emit statusChanged(m_status);
}

void Sensor::onTimer()
{
    // Simulate a sensor reading
    m_value += QRandomGenerator::global()->generateDouble() * 0.1 - 0.05;
    m_value  = std::clamp(m_value, 0.0, 1.0);
    emit valueChanged(m_value);

    if (m_value > 0.9)
        emit alertTriggered(0.9, m_value);
}
```

### QML Handler — Fast vs Slow Pattern

```qml
// SensorDisplay.qml
import QtQuick
import QtQuick.Controls
import com.example

Item {
    width: 400; height: 300

    Sensor {
        id: sensor
        Component.onCompleted: sensor.start()

        // ✅ Fast handler — only updates a property; no heavy work
        onValueChanged: {
            gauge.level = newValue
        }

        // ❌ Slow handler — synchronous file I/O on the main thread
        // onAlertTriggered: {
        //     var file = Qt.createQmlObject(
        //         'import Qt.labs.platform 1.0; FileDialog{}', parent)
        //     logWriter.writeSync("alert: " + actual)   // blocks main thread!
        // }

        // ✅ Slow work delegated to a WorkerScript
        onAlertTriggered: {
            alertLogger.sendMessage({ threshold: threshold, actual: actual })
        }
    }

    WorkerScript {
        id: alertLogger
        source: "alertlogger.mjs"   // runs off the main thread
    }

    Rectangle {
        id: gauge
        property real level: 0.0
        width: 200; height: 30
        anchors.centerIn: parent
        color: "lightgray"

        Rectangle {
            width: parent.width * parent.level
            height: parent.height
            color: parent.level > 0.9 ? "red" : "steelblue"
            Behavior on width { NumberAnimation { duration: 50 } }
        }
    }
}
```

### Profiler View for Signal Handlers

```
Signal Handler events — QML Profiler timeline detail panel:

 Event                  File              Line   Duration   Count
 ──────────────────────────────────────────────────────────────────
 onValueChanged         SensorDisplay.qml  14    0.02 ms    3600
 onAlertTriggered       SensorDisplay.qml  26    0.08 ms       5
 onStatusChanged        SensorDisplay.qml  ---   0.01 ms       2

 Total signal handler time:  74 ms / 60 s = 0.12% of wall time  ✓
```

---

## Paint Times

Rendering events in the QML Profiler capture two distinct phases of the Qt Quick
scene graph rendering pipeline.

```
Per-frame rendering pipeline:
                                               ┌─ GPU ──────────────┐
 QML thread          Render thread             │                    │
 ──────────          ─────────────             │  Vertex shader     │
 JS / Bindings       Sync (lock)        ──────►│  Fragment shader   │
 ──────────────      ──────────────            │  Rasterise         │
 Scene graph         Scene graph               │  Output to screen  │
 item update         traversal                 │                    │
                     Upload textures    ──────►└────────────────────┘
                     Issue draw calls
```

In the profiler:
- **Rendering (sync)** = main thread waiting for render thread to sync the scene graph
- **Rendering (render)** = render thread traversing and issuing draw calls (CPU part)
- **GPU time** = not reported by the QML Profiler's CPU-side events; use QRhi GPU timing (Qt 6.6+) or an external GPU profiler

### C++ Custom Scene Graph Node (Measuring Paint)

```cpp
// customnode.h
#pragma once
#include <QSGGeometryNode>
#include <QSGFlatColorMaterial>
#include <QElapsedTimer>

// A custom scene graph node that reports its own paint time
class CustomNode : public QSGGeometryNode
{
public:
    CustomNode();
    void update(const QRectF &bounds, const QColor &color);

private:
    QSGGeometry          m_geometry;
    QSGFlatColorMaterial m_material;
};
```

```cpp
// customnode.cpp
#include "customnode.h"
#include <QDebug>

CustomNode::CustomNode()
    : m_geometry(QSGGeometry::defaultAttributes_Point2D(), 4)
{
    m_geometry.setDrawingMode(QSGGeometry::DrawTriangleStrip);
    setGeometry(&m_geometry);
    setMaterial(&m_material);
    setFlag(OwnsMaterial, false);
    setFlag(OwnsGeometry, false);
}

void CustomNode::update(const QRectF &bounds, const QColor &color)
{
    auto *vd = m_geometry.vertexDataAsPoint2D();
    vd[0].set(bounds.left(),  bounds.bottom());
    vd[1].set(bounds.left(),  bounds.top());
    vd[2].set(bounds.right(), bounds.bottom());
    vd[3].set(bounds.right(), bounds.top());
    markDirty(DirtyGeometry);

    m_material.setColor(color);
    markDirty(DirtyMaterial);
}
```

```cpp
// customitem.h — QQuickItem wrapping CustomNode
#pragma once
#include <QQuickItem>
#include <QColor>

class CustomItem : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QColor color READ color WRITE setColor NOTIFY colorChanged)

public:
    explicit CustomItem(QQuickItem *parent = nullptr);

    QColor color() const { return m_color; }
    void setColor(const QColor &c);

signals:
    void colorChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *old, UpdatePaintNodeData *) override;

private:
    QColor m_color = Qt::blue;
};
```

```cpp
// customitem.cpp
#include "customitem.h"
#include "customnode.h"

CustomItem::CustomItem(QQuickItem *parent) : QQuickItem(parent)
{
    setFlag(ItemHasContents);
}

void CustomItem::setColor(const QColor &c)
{
    if (m_color == c) return;
    m_color = c;
    emit colorChanged();
    update();  // schedules updatePaintNode on the render thread
}

QSGNode *CustomItem::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    auto *node = static_cast<CustomNode *>(old);
    if (!node)
        node = new CustomNode;

    // This runs on the render thread — keep it fast
    node->update(boundingRect(), m_color);
    return node;
}
```

### Profiler Paint Time View

```
Rendering timeline — annotated (ASCII):

 Frame  Sync    Render   GPU est.  Total    Budget
 ─────────────────────────────────────────────────
   1    0.3ms   3.1ms    4.2ms     7.6ms    ✓ 16.7ms
   2    0.3ms   3.2ms    4.1ms     7.6ms    ✓
   3    0.3ms  11.4ms   10.2ms    21.9ms    ✗ OVER  ← shader recompile?
   4    0.3ms   3.0ms    4.0ms     7.3ms    ✓
   5    0.4ms   3.1ms    4.1ms     7.6ms    ✓

  Frame 3 detail (QML Profiler expanded):
  ┌─────────────────────────────────────────────────┐
  │  Sync     ██                                    │
  │  Render   ██████████████████████████████        │← 11.4 ms
  │           ^texture upload spike (new image)     │
  └─────────────────────────────────────────────────┘
```

---

## CPU and GPU Frame Analysis

Qt provides `QQuickWindow` frame signals and the `QSG_RENDER_TIMING` / `QSG_INFO`
environment variables to measure CPU-side costs per frame; GPU-side costs need
platform tools (see Summary).

### Enabling Frame Statistics via C++

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QDebug>
#include <QLoggingCategory>

int main(int argc, char *argv[])
{
    // Enable Qt Quick's built-in frame timing output
    qputenv("QSG_RENDER_TIMING", "1");

    // For RHI backend details (Vulkan/Metal/D3D11/OpenGL)
    qputenv("QSG_INFO", "1");

    QGuiApplication app(argc, argv);

    // ── Optional: force a specific RHI backend ──────────────
    // QQuickWindow::setGraphicsApi(QSGRendererInterface::Vulkan);
    // QQuickWindow::setGraphicsApi(QSGRendererInterface::Metal);
    // QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);

    QQmlApplicationEngine engine;
    engine.loadFromModule("MyApp", "Main");

    // Connect to frame swap signal for custom timing
    const auto windows = engine.rootObjects();
    for (auto *obj : windows) {
        if (auto *win = qobject_cast<QQuickWindow *>(obj)) {

            QObject::connect(win, &QQuickWindow::afterFrameEnd,
                             &app, [win]() {
                const QQuickWindow::GraphicsStateInfo &info =
                    win->graphicsStateInfo();
                Q_UNUSED(info)
                // info.currentFrameSlot can be used to track ring-buffer index
            });
        }
    }

    return app.exec();
}
```

### Frame Analysis Helper Class

```cpp
// frameanalyzer.h
#pragma once
#include <QObject>
#include <QElapsedTimer>
#include <QVector>
#include <QQuickWindow>

struct FrameRecord {
    qint64 frameNumber   = 0;
    qint64 cpuTimeUs     = 0;   // time from afterSynchronizing to afterRendering
    qint64 totalTimeUs   = 0;   // time from beforeRendering to afterFrameEnd
    bool   overBudget    = false;
};

class FrameAnalyzer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double averageFps   READ averageFps   NOTIFY statsUpdated)
    Q_PROPERTY(double worstFrameMs READ worstFrameMs NOTIFY statsUpdated)
    Q_PROPERTY(int    droppedCount READ droppedCount NOTIFY statsUpdated)

public:
    explicit FrameAnalyzer(QQuickWindow *window, QObject *parent = nullptr);

    double averageFps()   const;
    double worstFrameMs() const;
    int    droppedCount() const;

    Q_INVOKABLE void reset();
    Q_INVOKABLE QString report() const;

signals:
    void statsUpdated();

private:
    void onBeforeRendering();
    void onAfterFrameEnd();

    QQuickWindow       *m_window      = nullptr;
    QElapsedTimer       m_frameTimer;
    qint64              m_frameStart  = 0;
    qint64              m_frameCount  = 0;
    QVector<FrameRecord> m_records;
    static constexpr qint64 kBudgetUs = 16667;  // 16.667 ms = 60 fps
};
```

```cpp
// frameanalyzer.cpp
#include "frameanalyzer.h"
#include <QDebug>
#include <algorithm>
#include <numeric>

FrameAnalyzer::FrameAnalyzer(QQuickWindow *window, QObject *parent)
    : QObject(parent)
    , m_window(window)
{
    m_frameTimer.start();

    connect(window, &QQuickWindow::beforeRendering,
            this,   &FrameAnalyzer::onBeforeRendering,
            Qt::DirectConnection);  // must be DirectConnection for render thread

    connect(window, &QQuickWindow::afterFrameEnd,
            this,   &FrameAnalyzer::onAfterFrameEnd,
            Qt::DirectConnection);
}

void FrameAnalyzer::onBeforeRendering()
{
    m_frameStart = m_frameTimer.nsecsElapsed() / 1000;
}

void FrameAnalyzer::onAfterFrameEnd()
{
    const qint64 now   = m_frameTimer.nsecsElapsed() / 1000;
    const qint64 total = now - m_frameStart;

    FrameRecord rec;
    rec.frameNumber = m_frameCount++;
    rec.totalTimeUs = total;
    rec.overBudget  = (total > kBudgetUs);
    m_records.append(rec);

    // Keep only last 300 frames (~5 s at 60 fps)
    if (m_records.size() > 300)
        m_records.removeFirst();

    // NOTE: with the threaded render loop this runs on the render thread, while
    // m_records is read from the GUI thread; in production guard m_records with a
    // QMutex and emit statsUpdated() via Qt::QueuedConnection / QMetaObject::invokeMethod.
    emit statsUpdated();
}

double FrameAnalyzer::averageFps() const
{
    if (m_records.size() < 2) return 0.0;
    const double totalUs = std::accumulate(
        m_records.begin(), m_records.end(), 0LL,
        [](qint64 acc, const FrameRecord &r){ return acc + r.totalTimeUs; });
    const double avgFrameUs = totalUs / m_records.size();
    return avgFrameUs > 0 ? 1'000'000.0 / avgFrameUs : 0.0;
}

double FrameAnalyzer::worstFrameMs() const
{
    if (m_records.isEmpty()) return 0.0;
    const auto it = std::max_element(
        m_records.begin(), m_records.end(),
        [](const FrameRecord &a, const FrameRecord &b){
            return a.totalTimeUs < b.totalTimeUs;
        });
    return it->totalTimeUs / 1000.0;
}

int FrameAnalyzer::droppedCount() const
{
    return std::count_if(m_records.begin(), m_records.end(),
                         [](const FrameRecord &r){ return r.overBudget; });
}

void FrameAnalyzer::reset()
{
    m_records.clear();
    m_frameCount = 0;
    emit statsUpdated();
}

QString FrameAnalyzer::report() const
{
    return QString(
        "Frames analysed : %1\n"
        "Average FPS     : %2\n"
        "Worst frame     : %3 ms\n"
        "Dropped frames  : %4 (%5%)"
    ).arg(m_records.size())
     .arg(averageFps(), 0, 'f', 1)
     .arg(worstFrameMs(), 0, 'f', 2)
     .arg(droppedCount())
     .arg(100.0 * droppedCount() / std::max<qsizetype>(1, m_records.size()), 0, 'f', 1);
}
```

### Exposing FrameAnalyzer to QML

```cpp
// main.cpp (extended)
#include "frameanalyzer.h"
#include <QQmlContext>

// After engine.loadFromModule(...):
if (auto *win = qobject_cast<QQuickWindow *>(engine.rootObjects().first())) {
    auto *analyzer = new FrameAnalyzer(win, &app);
    engine.rootContext()->setContextProperty("frameAnalyzer", analyzer);
}
```

```qml
// FrameOverlay.qml — HUD showing live frame stats
import QtQuick
import QtQuick.Controls

Rectangle {
    width: 200; height: 80
    color: Qt.rgba(0, 0, 0, 0.6)
    radius: 6

    Column {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 4

        Text {
            color: "white"; font.pixelSize: 13
            text: "FPS: " + frameAnalyzer.averageFps.toFixed(1)
        }
        Text {
            color: frameAnalyzer.worstFrameMs > 16.67 ? "red" : "lightgreen"
            font.pixelSize: 13
            text: "Worst: " + frameAnalyzer.worstFrameMs.toFixed(2) + " ms"
        }
        Text {
            color: "orange"; font.pixelSize: 13
            text: "Dropped: " + frameAnalyzer.droppedCount
        }
    }
}
```

---

## Practical Debugging Workflows

### Workflow 1: Debugging a Crash with Qt Type Inspection

```
1. Build in Debug mode (no -O2, with -g3)
2. Run under debugger: Debug → Start Debugging (F5)
3. Application crashes → debugger stops at the fault site

 Call Stack:
 ─────────────────────────────────────────────────
 #0  QList<Person>::at (i=5) — out of bounds
 #1  DataModel::findPerson (name="Eve")
 #2  MainWindow::onSearchClicked
 #3  [Qt signal machinery]

 Locals at frame #1:
 ┌─────────────────────────────────────────────────┐
 │ name        "Eve"              QString          │
 │ m_persons   <4 items>          QList<Person>    │
 │   [0]  {Alice, 34, ...}                         │
 │   [1]  {Bob, 27, ...}                           │
 │   [2]  {Charlie, 41, ...}                       │
 │   [3]  {Diana, 29, ...}                         │
 └─────────────────────────────────────────────────┘
 → "Eve" not found, caller passed index 5 to at() → fix bounds check
```

### Workflow 2: QML Profiler — Identifying a Jank Frame

```
Steps:
  1. Analyze → QML Profiler
  2. Click Record, exercise the feature that feels slow
  3. Click Record again to stop
  4. Zoom into the timeline around the slow frame

 Timeline zoom at t=1240ms (frame taking 34ms):

 JS          |=========================|  28 ms  ← sortItems() called in onClicked
 Bindings    |===|===|===|             |   3 ms
 Rendering   |                 |=====| |   5 ms
             ├─────────────────────────┤
                        34 ms total     ✗ over 16.7 ms budget

 Fix: move sortItems() to a WorkerScript; update model after sort completes.
```

### Workflow 3: GDB Command-Line Tips for Qt

```bash
# Load Qt pretty-printers manually in GDB (if not auto-loaded)
(gdb) python import sys; sys.path.insert(0, '/path/to/qtcreator/share/qtcreator/debugger')
(gdb) python from gdbbridge import *

# Print a QString
(gdb) p myQString

# Print a QList
(gdb) p myList

# Watch a property change
(gdb) watch m_title      # breaks whenever m_title is written

# Conditional breakpoint: break only when m_value > 0.9
(gdb) break sensor.cpp:48 if m_value > 0.9
```

### Workflow 4: Environment Variables for Profiling

```bash
# Show scene graph render timing (CPU side)
QSG_RENDER_TIMING=1 ./MyQtApp

# Show detailed RHI backend info
QSG_INFO=1 ./MyQtApp

# Force software renderer (useful to isolate GPU vs CPU cost)
QT_QUICK_BACKEND=software ./MyQtApp

# Enable QML debug/profile port (Qt Creator connects to this)
./MyQtApp -qmljsdebugger=port:3768,block
```

---

## Summary

Qt Creator provides a layered approach to diagnostics for Qt applications:

**GDB/LLDB Pretty-Printers** transform raw memory addresses and d-pointer structs
into readable values for `QString`, `QList`, `QMap`, `QVariant`, `QRect`,
`QDateTime`, and many more. The printer scripts live in Qt Creator's `debugger/`
directory and are auto-loaded. You can add custom Python `qdump__` functions for
your own types, registered through *Edit → Preferences → Debugger → Locals &
Expressions*. This eliminates the need to read hex dumps and makes root-cause analysis
of crashes dramatically faster.

**QML Profiler** records a microsecond-resolution timeline of all runtime activity
in the QML engine: JavaScript execution, property binding re-evaluations, signal
handler dispatches, component creation, compilation, and scene graph rendering. The
key performance constraint is the 16.67 ms per-frame budget for 60 fps. Binding
chains (depth > 1), heavy `onXxx:` handlers running on the main thread, and large
texture uploads are the most frequent causes of dropped frames. Moving expensive work
to `WorkerScript`, consolidating bindings into `QtObject` derived properties, and
using the C++ scene graph API (`QQuickItem::updatePaintNode`) for custom rendering
keep the main thread free.

**Frame Analysis** combines Qt's `QQuickWindow` signals (`beforeRendering`,
`afterFrameEnd`) with a custom `FrameAnalyzer` helper to measure average FPS, worst
frame time, and dropped frame count at runtime, exposing the data to a live QML HUD
or a post-run report. For GPU-side profiling, platform tools (RenderDoc, Xcode
Instruments Metal, NVIDIA NSight) complement Qt Creator by capturing the actual
draw call timings that Qt's CPU-side measurements cannot see.

Together, these tools form a complete observability pipeline: inspect data structures
with the debugger, profile QML reactive overhead with the profiler, and measure
rendering throughput with frame analysis.

---

*Document covers Qt 5.15 / Qt 6.x · Qt Creator 12+*