# 78. Qt Quick Compiler & QML Ahead-of-Time Compilation


**Qt 5 – Qt Quick Compiler** — how the commercial bytecode tool worked, its qmake configuration, and its limitations (interpretation-only, no native code, commercial licence required).

**Qt 6 – qmlcachegen & qmlsc** — the open-source two-stage pipeline: `qmlcachegen` for bytecode caching (startup gains) and `qmlsc` for genuine C++ code generation from typed QML (startup *and* runtime gains).

**Type annotations** — the concrete QML syntax (`property int`, typed function signatures, `required property`) that makes bindings AOT-eligible, with explicit before/after comparisons of what blocks the compiler.

**CMake integration** — a complete `qt_add_qml_module()` setup, C++ type registration via `QML_ELEMENT`/`QML_SINGLETON`, and how to verify generated output in the build directory.

**Benchmarking** — RAII timer helpers, a property-hammering runtime benchmark, and ASCII timeline/bar charts showing typical cold-start and throughput gains on an embedded ARM target.

**Advanced patterns** — typed singletons, model/view delegates with `required property`, and the most common AOT-blocking anti-patterns with corrected alternatives.

---

## Table of Contents

1. [Introduction](#introduction)
2. [Qt 5: Qt Quick Compiler](#qt-5-qt-quick-compiler)
3. [Qt 6: qmlcachegen and qmlsc](#qt-6-qmlcachegen-and-qmlsc)
4. [Type Annotations for AOT Eligibility](#type-annotations-for-aot-eligibility)
5. [Project Setup and CMake Integration](#project-setup-and-cmake-integration)
6. [Measuring Startup and Runtime Gains](#measuring-startup-and-runtime-gains)
7. [Advanced Patterns and Pitfalls](#advanced-patterns-and-pitfalls)
8. [Summary](#summary)

---

## Introduction

QML is a declarative language interpreted at runtime by the QML engine. Without ahead-of-time (AOT)
compilation, every `.qml` file must be parsed, tokenised, and converted to bytecode each time the
application starts. On resource-constrained or embedded targets — the primary audience for much Qt
Quick development — this overhead is measurable and undesirable.

Qt's answer is a pipeline of compile-time tools that progressively move more work from startup time
into the build phase:

```
  .qml  ──►  [qmlcachegen / qmlsc]  ──►  .cpp / .qmlc  ──►  linked binary
                                                │
                                         AOT-compiled
                                         C++ functions
```

The two major eras are:

| Era    | Tool(s)                     | Output            | Gains               |
|--------|-----------------------------|-------------------|---------------------|
| Qt 5   | Qt Quick Compiler (commercial) | Bytecode cache   | Faster startup    |
| Qt 6   | `qmlcachegen` + `qmlsc`     | C++ source + cache | Startup + runtime  |

---

## Qt 5: Qt Quick Compiler

### Overview

The **Qt Quick Compiler** was a commercial add-on for Qt 5 that pre-compiled QML and JavaScript
into platform-specific bytecode. The compiled artefacts were bundled into the application binary or
shipped as `.qmlc` / `.jsc` sidecar files, eliminating the parse + compile step on first launch.

### How it worked

```
  Build time                       Run time
  ─────────────────────────────    ─────────────────────────────
  main.qml  ──►  qmlcompiler  ──►  .qmlc artefact (bytecode)
                                         │
                                   QML engine loads
                                   bytecode directly
                                   (no parsing needed)
```

The engine still *interpreted* the bytecode at runtime; it did not produce native machine code.
Consequently the gains were primarily **startup latency**, not peak throughput.

### Qt 5 project configuration (qmake)

```pro
# .pro file — requires Qt Quick Compiler installed
CONFIG += qtquickcompiler

SOURCES  += main.cpp
RESOURCES += qml.qrc
```

The `qml.qrc` resource file was scanned; every listed `.qml` file was compiled and the `.qmlc`
output embedded in the binary.

### Example C++ host (Qt 5)

```cpp
// main.cpp — Qt 5 with Qt Quick Compiler
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QElapsedTimer>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QElapsedTimer timer;
    timer.start();

    QQmlApplicationEngine engine;

    // With Qt Quick Compiler the QRC path is resolved to pre-compiled bytecode
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));

    qDebug() << "QML loaded in" << timer.elapsed() << "ms";

    if (engine.rootObjects().isEmpty())
        return -1;

    return app.exec();
}
```

### Limitations of Qt 5 approach

- Commercial licence required (not available in open-source builds).
- Only bytecode — the JavaScript VM still interpreted every function call.
- No type inference: dynamic property access remained fully dynamic.
- `.qmlc` artefacts were platform-specific and not portable.

---

## Qt 6: qmlcachegen and qmlsc

Qt 6 replaces the commercial Qt Quick Compiler with two open-source tools that are more powerful:

```
  ┌──────────────────────────────────────────────────────────┐
  │  Qt 6 AOT Pipeline                                       │
  │                                                          │
  │  .qml ──► qmlcachegen ──► .qmlc  (bytecode cache)        │
  │       │                                                  │
  │       └──► qmlsc ──────► .cpp   (native C++ AOT code)    │
  │                               │                          │
  │                               ▼                          │
  │                          compiled & linked into binary   │
  └──────────────────────────────────────────────────────────┘
```

### qmlcachegen

`qmlcachegen` pre-compiles QML into the same bytecode the runtime would otherwise generate on
first load. Even without full type annotations the tool provides:

- Elimination of parse time on startup.
- Smaller memory allocation (no intermediate AST retained).
- Reproducible `.qmlc` artefacts baked into the Qt resource system.

### qmlsc — the QML Script Compiler

`qmlsc` goes further: when sufficient **type information** is available, it generates actual C++
source code implementing the binding and function bodies. That C++ is compiled by the host
compiler (GCC/Clang/MSVC) into native machine code.

```
  Binding in QML                  Generated C++ (qmlsc output)
  ─────────────────────           ────────────────────────────────────────
  width: parent.width / 2   ──►   void QmlItem_width_binding(...) {
                                      return qobject_cast<QQuickItem*>(
                                          parent())->width() / 2.0;
                                  }
```

The generated function is registered as a native binding, bypassing the QML interpreter
entirely for that expression.

---

## Type Annotations for AOT Eligibility

`qmlsc` can only generate native code for expressions whose types it can resolve **statically at
build time**. Untyped or `var`-typed identifiers force fallback to interpreted execution.

### QML type annotations

```qml
// ─── Counter.qml ───────────────────────────────────────────────────
import QtQuick 2.15

Item {
    // ✔  AOT-eligible: explicit type annotation
    property int   count:   0
    property real  scale:   1.0
    property bool  running: false
    property string label:  "count"

    // ✔  AOT-eligible binding — both operands are typed
    width: 100 * scale

    // ✗  NOT AOT-eligible: 'var' disables type inference
    property var  data: ({})

    // ✔  AOT-eligible function — parameter and return types declared
    function increment(step: int) : int {
        count += step
        return count
    }

    // ✗  NOT AOT-eligible — no type information
    function doSomething(x) {
        return x * 2
    }
}
```

### JavaScript function signatures (Qt 6.4+)

Qt 6.4 introduced typed JavaScript function syntax in QML:

```qml
// Typed parameters and return type — fully AOT compilable
function clamp(value: real, lo: real, hi: real) : real {
    return Math.max(lo, Math.min(hi, value))
}

// Typed signal handler parameters
Connections {
    target: someModel
    function onRowsInserted(parent: var, first: int, last: int) : void {
        myList.positionViewAtIndex(first, ListView.Beginning)
    }
}
```

### Required vs. optional properties

Marking a property `required` tells `qmlsc` it will always be set before the component is used,
enabling stricter type reasoning:

```qml
// Delegate.qml
import QtQuick 2.15

Rectangle {
    required property int   index
    required property string name
    required property real   value

    // Both operands known — emits native C++ binding
    width:  value * 80
    height: 40

    Text {
        text: name + ": " + index   // fully typed, AOT eligible
    }
}
```

### Inline components

Inline components are fully analysed by `qmlsc` and benefit from the same type resolution:

```qml
import QtQuick 2.15

Item {
    component Badge : Rectangle {
        required property string text
        required property color  badgeColor

        color:  badgeColor
        width:  label.implicitWidth + 16
        height: label.implicitHeight + 8

        Text {
            id:   label
            text: parent.text   // typed — AOT eligible
        }
    }

    Badge {
        text:       "42"
        badgeColor: "#3498db"
    }
}
```

---

## Project Setup and CMake Integration

Qt 6 exposes AOT compilation through CMake targets. The key function is
`qt_add_qml_module()`.

### Minimal CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.21)
project(AotDemo LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Quick)

qt_standard_project_setup()

qt_add_executable(AotDemo
    main.cpp
)

qt_add_qml_module(AotDemo
    URI          "com.example.AotDemo"
    VERSION      1.0
    QML_FILES
        Main.qml
        Counter.qml
        Delegate.qml
    SOURCES
        backend.cpp
        backend.h
)

target_link_libraries(AotDemo PRIVATE Qt6::Quick)
```

`qt_add_qml_module()` automatically invokes `qmlcachegen` for every listed QML file, and
invokes `qmlsc` for files that pass type-eligibility checks.

### Enabling qmlsc explicitly

```cmake
# Force qmlsc on all QML files (Qt 6.3+)
qt_add_qml_module(AotDemo
    URI       "com.example.AotDemo"
    VERSION   1.0
    QML_FILES Main.qml Counter.qml
    # Enable ahead-of-time compilation
    ENABLE_TYPE_COMPILER   # triggers qmlsc
)
```

### C++ backend registration

For AOT to work, C++ types exposed to QML **must** be registered with their full type
information available at compile time, not just at runtime via `qmlRegisterType`.

```cpp
// backend.h
#pragma once
#include <QObject>
#include <QtQml/qqml.h>

class Backend : public QObject
{
    Q_OBJECT
    QML_ELEMENT                          // registers type for QML AOT analysis

    Q_PROPERTY(int    counter READ counter WRITE setCounter NOTIFY counterChanged)
    Q_PROPERTY(double factor  READ factor  WRITE setFactor  NOTIFY factorChanged)

public:
    explicit Backend(QObject *parent = nullptr);

    int    counter() const;
    double factor()  const;

public slots:
    void setCounter(int value);
    void setFactor(double value);
    void reset();

signals:
    void counterChanged();
    void factorChanged();

private:
    int    m_counter = 0;
    double m_factor  = 1.0;
};
```

```cpp
// backend.cpp
#include "backend.h"

Backend::Backend(QObject *parent) : QObject(parent) {}

int    Backend::counter() const { return m_counter; }
double Backend::factor()  const { return m_factor;  }

void Backend::setCounter(int value) {
    if (m_counter == value) return;
    m_counter = value;
    emit counterChanged();
}

void Backend::setFactor(double value) {
    if (qFuzzyCompare(m_factor, value)) return;
    m_factor = value;
    emit factorChanged();
}

void Backend::reset() {
    setCounter(0);
    setFactor(1.0);
}
```

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QElapsedTimer>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QElapsedTimer startupTimer;
    startupTimer.start();

    QQmlApplicationEngine engine;

    // With QML_ELEMENT the type is discovered automatically;
    // no qmlRegisterType() call needed
    engine.loadFromModule("com.example.AotDemo", "Main");

    const qint64 loadMs = startupTimer.elapsed();
    qDebug() << "[Startup] QML module loaded in" << loadMs << "ms";

    if (engine.rootObjects().isEmpty())
        return -1;

    return app.exec();
}
```

### QML file using the registered C++ type

```qml
// Main.qml
import QtQuick        2.15
import QtQuick.Window 2.15
import com.example.AotDemo 1.0

Window {
    id:      root
    width:   480
    height:  320
    visible: true
    title:   "AOT Demo"

    Backend {
        id:      backend
        counter: 0
        factor:  2.5
    }

    // ✔  All bindings use statically known types — AOT eligible
    Text {
        anchors.centerIn: parent
        text: backend.counter + " × " + backend.factor
              + " = " + (backend.counter * backend.factor)
        font.pixelSize: 24
    }
}
```

---

## Measuring Startup and Runtime Gains

### ASCII timeline: startup with and without AOT

```
Without AOT (interpreted path)
────────────────────────────────────────────────────────────
 0ms        50ms      100ms     150ms     200ms     250ms
  │──Parse──│─Compile─│─Bind─────│─Layout──│─Render──│ READY
             ████████████████
             (repeats on every cold start)

With qmlcachegen only (bytecode cache)
────────────────────────────────────────────────────────────
 0ms        50ms      100ms     150ms     200ms
  │─────────│─Load─────│─Bind────│─Layout──│ READY
             ██████
             (cache read — no parse/compile)

With qmlsc (full AOT + native C++)
────────────────────────────────────────────────────────────
 0ms        50ms      100ms     150ms
  │─────────│─Load─────│─Layout──│ READY
             ████
             (native bindings — no interpreter)
```

### Benchmarking startup time in C++

```cpp
// StartupBench.h — simple RAII timer that logs to qDebug
#pragma once
#include <QElapsedTimer>
#include <QDebug>

class StartupBench
{
public:
    explicit StartupBench(const char* label)
        : m_label(label)
    {
        m_timer.start();
    }

    ~StartupBench()
    {
        qDebug() << "[BENCH]" << m_label
                 << "→" << m_timer.elapsed() << "ms";
    }

private:
    const char*  m_label;
    QElapsedTimer m_timer;
};
```

```cpp
// main.cpp with startup benchmarking
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "StartupBench.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    qint64 engineCreateMs = 0;
    qint64 loadMs         = 0;

    {
        StartupBench bench("QQmlApplicationEngine construction");
        QQmlApplicationEngine engine;
        engineCreateMs = 0; // captured via destructor log above

        {
            StartupBench bench2("loadFromModule");
            engine.loadFromModule("com.example.AotDemo", "Main");
        }

        if (engine.rootObjects().isEmpty())
            return -1;

        return app.exec();
    }
}
```

### Benchmarking binding evaluation at runtime

```cpp
// BindingBench.cpp — measures repeated binding updates
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QElapsedTimer>
#include <QTimer>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Expose iteration counter to QML
    int  iterations   = 0;
    bool benchRunning = true;

    engine.rootContext()->setContextProperty("benchIterations", &iterations);
    engine.loadFromModule("com.example.AotDemo", "BenchMain");

    if (engine.rootObjects().isEmpty())
        return -1;

    QElapsedTimer timer;
    timer.start();

    // Hammer a property change 100 000 times and measure total cost
    constexpr int N = 100'000;
    auto *backend = engine.rootObjects().first()->findChild<QObject*>("backend");

    if (backend) {
        for (int i = 0; i < N; ++i)
            backend->setProperty("counter", i);

        const qint64 elapsed = timer.elapsed();
        qDebug() << "[BENCH] " << N << "property updates in"
                 << elapsed << "ms  ("
                 << static_cast<double>(elapsed) / N * 1000.0
                 << "µs per update)";
    }

    return 0;
}
```

### ASCII chart: typical gains (illustrative, embedded ARM target)

```
Startup time comparison (cold start, ARM Cortex-A53, 600 MHz)
──────────────────────────────────────────────────────────────

  Interpreted    [████████████████████████████████] 320 ms
  qmlcachegen    [████████████████████]             205 ms  (-36%)
  qmlsc (AOT)    [████████████]                     125 ms  (-61%)

Binding update throughput (updates/second, same target)
──────────────────────────────────────────────────────────────

  Interpreted    [████████]                          80 K/s
  qmlcachegen    [████████]                          82 K/s  (+3%)
  qmlsc (AOT)    [████████████████████████]         240 K/s  (+200%)
```

> **Note:** Actual figures depend heavily on device, complexity of QML, and proportion of
> bindings that achieve AOT eligibility. Desktop gains are typically smaller; embedded gains
> can exceed those shown.

---

## Advanced Patterns and Pitfalls

### Pattern 1 — Singleton for shared state

Singletons registered with `QML_SINGLETON` are fully analysed by `qmlsc`:

```cpp
// AppSettings.h
#pragma once
#include <QObject>
#include <QtQml/qqml.h>

class AppSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(int  fontSize  READ fontSize  WRITE setFontSize  NOTIFY fontSizeChanged)
    Q_PROPERTY(bool darkMode  READ darkMode  WRITE setDarkMode  NOTIFY darkModeChanged)

public:
    static AppSettings *create(QQmlEngine *, QJSEngine *)
    {
        static AppSettings instance;
        return &instance;
    }

    int  fontSize() const  { return m_fontSize; }
    bool darkMode() const  { return m_darkMode; }

    void setFontSize(int v)  { if (m_fontSize != v) { m_fontSize = v; emit fontSizeChanged(); } }
    void setDarkMode(bool v) { if (m_darkMode != v) { m_darkMode = v; emit darkModeChanged();  } }

signals:
    void fontSizeChanged();
    void darkModeChanged();

private:
    AppSettings() = default;
    int  m_fontSize = 14;
    bool m_darkMode = false;
};
```

```qml
// Usage in QML — singleton access is fully typed
import com.example.AotDemo 1.0

Text {
    // AppSettings.fontSize is int → AOT eligible
    font.pixelSize: AppSettings.fontSize
    color: AppSettings.darkMode ? "#ffffff" : "#000000"
}
```

### Pattern 2 — Model/View with typed delegates

```cpp
// MessageModel.h
#pragma once
#include <QAbstractListModel>
#include <QtQml/qqml.h>

class MessageModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        TextRole,
        TimestampRole
    };
    Q_ENUM(Roles)

    explicit MessageModel(QObject *parent = nullptr);

    int      rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void addMessage(const QString &text);

private:
    struct Message { int id; QString text; qint64 timestamp; };
    QList<Message> m_messages;
    int m_nextId = 1;
};
```

```qml
// MessageDelegate.qml — typed required properties
import QtQuick 2.15

Rectangle {
    id: root

    required property int    index      // AOT: int
    required property string text       // AOT: string
    required property int    timestamp  // AOT: int (mapped from qint64 for QML)

    width:  ListView.view.width
    height: contentText.implicitHeight + 16

    color: index % 2 === 0 ? "#f8f8f8" : "#ffffff"

    Text {
        id:            contentText
        anchors {
            left:            parent.left
            right:           parent.right
            verticalCenter:  parent.verticalCenter
            margins:         8
        }
        text:      root.text
        wrapMode:  Text.WordWrap
        font.pixelSize: 14
    }
}
```

### Pattern 3 — Avoiding common AOT-blocking patterns

```qml
// ✗  BAD — dynamic property lookup blocks AOT
property var model: someExternalObject
width: model.someProperty * 2        // 'model' is var → not AOT eligible

// ✔  GOOD — explicit type resolves at compile time
property QtObject model: someExternalObject
// Better: use the concrete registered C++ type
property Backend backend: Backend {}
width: backend.factor * 100          // typed → AOT eligible
```

```qml
// ✗  BAD — dynamic 'id' lookup in a delegate
ListView {
    delegate: Item {
        width: myList.width   // 'myList' resolved dynamically
    }
}

// ✔  GOOD — use ListView.view (always statically typed)
ListView {
    id: myList
    delegate: Item {
        width: ListView.view.width   // attached property → AOT eligible
    }
}
```

### Inspecting qmlsc output

During development, the generated C++ can be examined in the build directory:

```
build/
└── AotDemo_autogen/
    └── include/
        └── Main.qml.cpp          ← generated by qmlsc
        └── Counter.qml.cpp
```

Look for functions prefixed `aotBuild_` — their presence confirms AOT eligibility for a
given binding.

### qmlimportscanner and import paths

If `qmlsc` cannot resolve an import, the entire file falls back to interpretation. Ensure
all modules are discoverable:

```cmake
# CMakeLists.txt — add import path for custom modules
target_compile_definitions(AotDemo PRIVATE
    QML_IMPORT_PATH="${CMAKE_SOURCE_DIR}/imports"
)
```

---

## Summary

Qt Quick Compiler and its Qt 6 successors (`qmlcachegen` and `qmlsc`) form a progressive
optimisation pipeline that moves QML work from runtime to build time:

**Qt 5 – Qt Quick Compiler**
A commercial add-on that pre-compiled QML to bytecode, eliminating parse overhead on startup.
It offered no runtime speedup beyond that, and required a commercial Qt licence.

**Qt 6 – qmlcachegen**
Open-source, included with all Qt 6 installations. Compiles QML to bytecode artefacts baked
into the Qt resource system. Gains are primarily in cold-start time; interpreted runtime
behaviour is unchanged.

**Qt 6 – qmlsc (QML Script Compiler)**
The most powerful tool: when properties and functions carry explicit type annotations, `qmlsc`
generates real C++ source code for bindings and functions. The host compiler turns that into
native machine code, bypassing the QML interpreter entirely for eligible expressions.
Runtime throughput improvements on embedded targets routinely exceed 2×.

**Key principles for maximum AOT eligibility:**

1. Annotate all `property` declarations with concrete types (`int`, `real`, `bool`, `string`,
   or a registered C++ type) — never use `var` where a concrete type is known.
2. Add type annotations to JavaScript function parameters and return values.
3. Register C++ types with `QML_ELEMENT` or `QML_SINGLETON` rather than
   `qmlRegisterType()`, so `qmlsc` can resolve them statically.
4. Use `qt_add_qml_module()` in CMake — it wires up both `qmlcachegen` and `qmlsc`
   automatically.
5. Inspect generated C++ in the build directory to verify AOT eligibility, and
   benchmark startup and binding throughput separately to quantify gains.

On desktop platforms the improvement is modest (often 20–40 ms on startup). On embedded ARM
targets with slower storage and CPUs the same techniques can cut startup time in half and
multiply binding throughput by three or more, making AOT compilation essentially mandatory
for production Qt Quick deployments on such hardware.

---

*Document covers Qt 5.15 (Qt Quick Compiler) and Qt 6.2 – 6.7 (qmlcachegen, qmlsc).*