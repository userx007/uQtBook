# 13. QML Property Bindings & Dependency Tracking

**Core Mechanics**
- How the binding engine captures dependencies by intercepting property *reads* at evaluation time, building a live dependency graph automatically
- Lazy/coalesced re-evaluation — dirty marking defers work until a bound value is actually needed, collapsing multiple source changes into one re-evaluation

**Binding Lifecycle**
- ASCII diagrams showing the evaluation stack, dependency graph, and binding lifetime timeline
- Binding loops — how Qt detects cycles on the evaluation stack, issues warnings, and breaks them; how to restructure code to eliminate them
- Breaking bindings via JS assignment (`=`) and how to restore them with `Qt.binding()` or the `Binding { when: }` element

**Qt 6 Specifics**
- **Compiled bindings** (`qmlsc` / `qmltc`) — the build pipeline, CMake setup, typing requirements, and a relative performance comparison chart in ASCII
- **`QProperty<T>` / `QObjectBindableProperty`** — the C++-native reactive binding system with a full `Sensor` class example showing auto-tracked bindings across `rawValue → calibrated → label`
- `Qt::beginPropertyUpdateGroup()` for batching C++ property changes

**Practical Guidance**
- Side-effect-free bindings, avoiding complex logic, preferring typed QML, and a comparison table of `QProperty` vs. signal-slot

---

## Table of Contents

1. [Introduction](#introduction)
2. [What Is a Property Binding?](#what-is-a-property-binding)
3. [The Binding Engine: How Dependency Tracking Works](#the-binding-engine-how-dependency-tracking-works)
4. [Binding Evaluation & Lazy Re-evaluation](#binding-evaluation--lazy-re-evaluation)
5. [Binding Loops](#binding-loops)
6. [Breaking Bindings by Assignment](#breaking-bindings-by-assignment)
7. [Restoring Bindings Programmatically](#restoring-bindings-programmatically)
8. [Qt 6 Compiled Bindings (qmlsc / QML Type Compiler)](#qt-6-compiled-bindings-qmlsc--qml-type-compiler)
9. [Property Bindings from C++](#property-bindings-from-c)
10. [Qt 6 Bindable Properties (`QProperty<T>`)](#qt-6-bindable-properties-qpropertyt)
11. [Best Practices](#best-practices)
12. [Summary](#summary)

---

## Introduction

Property bindings are one of the most powerful and distinctive features of QML. They let you
express *relationships* between values declaratively: instead of imperatively updating property B
every time property A changes, you simply write `B: A * 2` and the runtime keeps that relationship
alive automatically.

Under the hood a sophisticated **binding engine** records which properties a binding expression
reads, constructs a dependency graph, and re-evaluates only the expressions that are actually
affected when something changes. Qt 6 took this further by introducing *compiled bindings* and a
new **`QProperty<T>`** / **`QBindable<T>`** C++ API that brings the same reactive machinery into
pure C++ code.

---

## What Is a Property Binding?

In QML, any property value that is expressed as a **JavaScript expression** — rather than a plain
literal — becomes a binding:

```qml
// Rectangle.qml
Rectangle {
    id: root
    width:  400
    height: width * 0.5625   // <-- binding: height tracks width
    color:  "steelblue"

    Text {
        anchors.centerIn: parent
        text: "w=" + root.width + "  h=" + root.height   // <-- binding
    }
}
```

Whenever `root.width` changes, both `height` and `text` are automatically recalculated. No signal
connections or slot implementations are needed.

### Property Binding vs. Property Assignment

| Syntax              | Result                                  |
|---------------------|-----------------------------------------|
| `height: width * 2` | **Binding** — updated on every change  |
| `height = width * 2`| **One-shot assignment** — binding gone |

The colon (`:`) syntax in QML object literals creates a binding.  
The equals (`=`) sign inside JavaScript code performs an assignment that **destroys** the binding.

---

## The Binding Engine: How Dependency Tracking Works

The binding engine uses a technique called **automatic dependency tracking** (sometimes called
*reactive evaluation* or *push-pull evaluation*).

### Dependency Capture at Evaluation Time

```
 ┌─────────────────────────────────────────────────────────┐
 │              Binding Engine State Machine               │
 │                                                         │
 │   evaluate(binding B)                                   │
 │       │                                                 │
 │       ▼                                                 │
 │   Push B onto "current binding" stack                   │
 │       │                                                 │
 │       ▼                                                 │
 │   Run JS expression ──► reads property P                │
 │                              │                          │
 │                              ▼                          │
 │                    QQmlPropertyData::read()             │
 │                         notifies engine:               │
 │                         "P was accessed"               │
 │                              │                          │
 │                              ▼                          │
 │                    Engine records:  B depends on P      │
 │                    (adds B to P's subscriber list)      │
 │       │                                                 │
 │       ▼                                                 │
 │   Pop B from stack                                      │
 │   Store result as new value of B's target property      │
 └─────────────────────────────────────────────────────────┘
```

Every time a property is **read** while a binding is being evaluated, the engine registers a
**dependency edge** from that property to the binding.  This is entirely automatic — the developer
does not need to declare dependencies.

### Invalidation & Notification

When a source property P changes:

```
 P.setValue(newVal)
 │
 ├─► emit P.notify signal   (for QML/signal-slot consumers)
 │
 └─► for each subscriber binding B:
         mark B as DIRTY
         if B's target property has observers:
             schedule B for re-evaluation
```

```
  Dependency Graph Example
  ========================

  [sliderValue]──────┬──► binding: rect.width  = sliderValue * 3
                     │
                     └──► binding: label.text  = "val: " + sliderValue

  [rect.width]───────────► binding: rect.height = rect.width * 0.5

  [rect.width]
  [rect.height]──────────► binding: area.text   = rect.width * rect.height
```

The graph is **dynamic**: if a binding contains a conditional branch, different dependencies may
be captured on different evaluations.

```qml
// Dynamic dependency: depends on 'useMetric' at runtime
text: useMetric ? (distance / 1000) + " km"
                : (distance * 0.621) + " mi"
```

When `useMetric` flips, the binding is re-evaluated and the dependency set is rebuilt from scratch.

---

## Binding Evaluation & Lazy Re-evaluation

Qt's engine does **not** re-evaluate bindings immediately when a dependency changes.  Instead it
marks them *dirty* and re-evaluates lazily — either:

* when the bound property is **read** by someone else, or
* when the property is **observed** (has a change handler or is used in another binding) and the
  engine decides to flush the pending queue.

This means chains of dependent bindings are coalesced — if three source properties change in one
event loop tick, the downstream binding is re-evaluated only **once**.

```
 Timeline (one event loop tick)
 ═══════════════════════════════════════════════════════
  t0: sliderA changes  ──► mark bindingX dirty
  t1: sliderB changes  ──► mark bindingX dirty (already dirty, no-op)
  t2: sliderC changes  ──► mark bindingY dirty
                         ...
  t_flush:  evaluate bindingX  (once)
            evaluate bindingY  (once)
 ═══════════════════════════════════════════════════════
```

---

## Binding Loops

A **binding loop** occurs when property A depends on property B which (directly or transitively)
depends on property A.

```qml
// BINDING LOOP — will produce a runtime warning and use the last stable value
Rectangle {
    id: a
    width: b.width + 10   // A depends on B
}
Rectangle {
    id: b
    width: a.width + 10   // B depends on A  ← LOOP!
}
```

```
  Loop Detection
  ==============

  Evaluation stack during re-evaluation of [a.width]:

   ┌──────────────────┐
   │  eval: a.width   │  ← currently evaluating
   │  eval: b.width   │  ← triggered by a.width's binding
   │  eval: a.width   │  ← AGAIN! → LOOP DETECTED
   └──────────────────┘

  Qt prints:
  QML Rectangle: Binding loop detected for property "width"
```

Qt breaks the loop by **not** applying the result of the final recursive evaluation.  The property
retains its last stable value.  Binding loops are a **logic error** and must be resolved by
restructuring the code.

### Identifying and Fixing Loops

```qml
// FIX: Use an intermediate, non-bound property or compute from a shared source
Rectangle {
    id: container
    property real baseSize: 100

    Rectangle { id: a; width: container.baseSize + 10 }
    Rectangle { id: b; width: container.baseSize + 20 }
}
```

---

## Breaking Bindings by Assignment

Assigning to a property from **JavaScript** replaces the binding with a static value:

```qml
Rectangle {
    id: box
    width: parent.width / 2   // [1] binding active

    MouseArea {
        anchors.fill: parent
        onClicked: {
            box.width = 150   // [2] binding DESTROYED, width is now static 150
        }
    }
}
```

After the click, `box.width` will no longer respond to `parent.width` changes.

### Visualising Binding Lifetime

```
  Binding on box.width
  ════════════════════════════════════════════════════════
  Time ──►

  [created]──────────────────[click]──────────────────────
      │ binding alive             │ assignment → binding gone
      │ width tracks parent       │ width = static 150
      ▼                           ▼
  parent.width=200 → width=100   parent.width=400 → width=150 (no change)
```

This is a common source of bugs: animations, `NumberAnimation on width`, and similar constructs
all implicitly perform assignments and will kill existing bindings.

---

## Restoring Bindings Programmatically

### Using `Qt.binding()` in JavaScript

```qml
Rectangle {
    id: box
    width: parent.width / 2

    function resetBinding() {
        // Restore the binding after it was broken by assignment
        box.width = Qt.binding(function() {
            return parent.width / 2;
        });
    }

    MouseArea {
        anchors.fill: parent
        onClicked: box.width = 150          // breaks binding
        onDoubleClicked: box.resetBinding() // restores it
    }
}
```

### Using `Binding` Element

The `Binding` QML element provides a way to conditionally apply a binding:

```qml
Rectangle {
    id: box
    width: 100

    // This binding is only active while condition is true.
    // When it deactivates, the previous value is retained (restoreMode).
    Binding on width {
        value:   parent.width / 2
        when:    someCondition
        restoreMode: Binding.RestoreBindingOrValue
    }
}
```

```
  Binding Element State Machine
  ══════════════════════════════════════════════
   when=false: binding inactive, width = 100
       │
       │  someCondition becomes true
       ▼
   when=true:  binding active, width tracks parent.width/2
       │
       │  someCondition becomes false
       ▼
   when=false: restoreMode decides what happens:
               RestoreNone          → keeps last bound value
               RestoreBinding       → restores prior binding (if any)
               RestoreBindingOrValue→ restores prior binding OR value
```

---

## Qt 6 Compiled Bindings (qmlsc / QML Type Compiler)

Qt 6 introduced the **QML Script Compiler (`qmlsc`)** and the **QML Type Compiler (`qmltc`)** which
can compile QML bindings into C++ at build time, eliminating the JavaScript engine overhead for
those bindings entirely.

### How It Works

```
  Qt 5 / uncompiled Qt 6
  ───────────────────────
  QML file ──► QML parser ──► AST ──► JS byte-code ──► V4 JS Engine
                                                            │
                                                     evaluates binding
                                                     at runtime

  Qt 6 Compiled Bindings (qmlsc)
  ───────────────────────────────
  QML file ──► qmlsc ──► C++ source ──► compiler ──► native machine code
                                                            │
                                                    evaluates binding
                                                    directly (no JS VM)
```

Performance gains are significant for binding-heavy UIs:

```
  Binding Evaluation Cost (relative, approximate)
  ════════════════════════════════════════════════
  Interpreted JS binding  : ████████████████████  ~100 %
  qmlsc compiled binding  : ████                  ~20-30 %
  QProperty<T> C++ binding: ██                    ~10-15 %
```

### Enabling Compiled Bindings in CMake

```cmake
qt_add_qml_module(myapp
    URI  com.example.MyApp
    VERSION 1.0
    QML_FILES
        Main.qml
        MyComponent.qml
    # Enable QML type compilation (requires fully typed QML)
    ENABLE_TYPE_COMPILER   # available from Qt 6.4+
)
```

### Requirements for Compilation

For `qmlsc` to compile a binding it needs:

* All types to be **annotated** (no `var`, use `int`, `real`, `string`, `bool`, custom types)
* Properties to be resolvable at compile time
* No dynamic object creation that defeats static analysis

```qml
// NOT compilable — type is 'var', dynamic lookup
property var myValue: someObject.dynamicProp * 2

// Compilable — fully typed
property real myValue: someObject.knownRealProp * 2.0
```

---

## Property Bindings from C++

C++ code can create and manipulate bindings on QML objects via `QQmlProperty`.

### Reading and Writing QML Properties from C++

```cpp
#include <QQmlProperty>
#include <QQmlApplicationEngine>
#include <QGuiApplication>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    engine.load(QUrl("qrc:/Main.qml"));

    QObject *root = engine.rootObjects().first();

    // --- Read a property ---
    QVariant w = QQmlProperty::read(root, "width");
    qDebug() << "width =" << w.toInt();

    // --- Write a plain value (breaks any existing binding) ---
    QQmlProperty::write(root, "width", 300);

    // --- Install a binding from C++ using QQmlProperty ---
    // (QQmlExpression evaluates JS in the QML context)
    QQmlContext *ctx = QQmlEngine::contextForObject(root);
    QQmlExpression *expr = new QQmlExpression(ctx, root,
                                              "parent.width / 2");
    QQmlProperty prop(root, "width");
    prop.write(QVariant::fromValue(expr)); // installs as binding

    return app.exec();
}
```

### Exposing a C++ Model Property That Drives Bindings

```cpp
// counter.h
#pragma once
#include <QObject>
#include <QProperty>   // Qt 6

class Counter : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int count READ count WRITE setCount NOTIFY countChanged BINDABLE bindableCount)

public:
    explicit Counter(QObject *parent = nullptr) : QObject(parent) {}

    int  count() const  { return m_count.value(); }
    void setCount(int v)
    {
        if (m_count == v) return;
        m_count = v;
        emit countChanged();
    }

    QBindable<int> bindableCount() { return &m_count; }

signals:
    void countChanged();

private:
    QProperty<int> m_count{0};
};
```

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "counter.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    Counter counter;
    QQmlApplicationEngine engine;

    // Expose C++ object to QML
    engine.rootContext()->setContextProperty("counter", &counter);
    engine.load(QUrl("qrc:/Main.qml"));

    // Mutate from C++ — QML bindings on counter.count update automatically
    QTimer::singleShot(2000, &counter, [&counter]() {
        counter.setCount(42);
    });

    return app.exec();
}
```

```qml
// Main.qml
Window {
    visible: true
    Text {
        // This binding tracks counter.count via NOTIFY countChanged
        text: "Count: " + counter.count
    }
    Rectangle {
        width: counter.count * 5   // binding driven by C++ QProperty<int>
        height: 40
        color: "coral"
    }
}
```

---

## Qt 6 Bindable Properties (`QProperty<T>`)

Qt 6 introduced a **C++-native binding system** through `QProperty<T>` and `QBindable<T>`.  This
allows the same reactive dependency-tracking that QML uses to be applied to **pure C++ objects**
with no QML involved.

### Core API

```
  QProperty<T>       — stores a value + participates in the binding graph
  QObjectBindableProperty<Owner,T> — QProperty variant for QObject members
  QBindable<T>       — lightweight handle for external access (read/write/bind)
  Qt::makePropertyBinding(fn) — create a binding from a callable
```

### Self-Contained C++ Binding Example

```cpp
#include <QProperty>
#include <QDebug>

int main()
{
    QProperty<int>  width{200};
    QProperty<int>  height;
    QProperty<long> area;

    // Establish bindings — C++ lambdas, dependencies tracked automatically
    height.setBinding([&]() -> int {
        return width * 9 / 16;   // 16:9 aspect ratio
    });

    area.setBinding([&]() -> long {
        return (long)width * height;
    });

    qDebug() << "width=" << width
             << " height=" << height
             << " area=" << area;
    // width= 200  height= 112  area= 22400

    width = 400;   // triggers automatic re-evaluation of height and area

    qDebug() << "width=" << width
             << " height=" << height
             << " area=" << area;
    // width= 400  height= 225  area= 90000

    return 0;
}
```

### QObjectBindableProperty in a QObject Subclass

```cpp
// sensor.h
#pragma once
#include <QObject>
#include <QObjectBindableProperty>
#include <QString>

class Sensor : public QObject
{
    Q_OBJECT
    // Declare all three as standard Q_PROPERTY with BINDABLE
    Q_PROPERTY(float rawValue    READ rawValue    WRITE setRawValue
               NOTIFY rawValueChanged    BINDABLE bindableRawValue)
    Q_PROPERTY(float calibrated  READ calibrated
               NOTIFY calibratedChanged  BINDABLE bindableCalibrated)
    Q_PROPERTY(QString label     READ label
               NOTIFY labelChanged       BINDABLE bindableLabel)

public:
    explicit Sensor(float offset = 0.0f, QObject *parent = nullptr)
        : QObject(parent), m_offset(offset)
    {
        // Binding: calibrated = rawValue + offset
        m_calibrated.setBinding([this]() -> float {
            return m_rawValue + m_offset;
        });

        // Binding: label reflects calibrated value
        m_label.setBinding([this]() -> QString {
            return QString("Temp: %1 °C").arg(m_calibrated.value(), 0, 'f', 1);
        });
    }

    float   rawValue()   const { return m_rawValue;   }
    float   calibrated() const { return m_calibrated; }
    QString label()      const { return m_label;      }

    void setRawValue(float v)  { m_rawValue = v; }

    QBindable<float>   bindableRawValue()  { return &m_rawValue;   }
    QBindable<float>   bindableCalibrated(){ return &m_calibrated; }
    QBindable<QString> bindableLabel()     { return &m_label;      }

signals:
    void rawValueChanged();
    void calibratedChanged();
    void labelChanged();

private:
    float m_offset;
    Q_OBJECT_BINDABLE_PROPERTY(Sensor, float,   m_rawValue,   &Sensor::rawValueChanged)
    Q_OBJECT_BINDABLE_PROPERTY(Sensor, float,   m_calibrated, &Sensor::calibratedChanged)
    Q_OBJECT_BINDABLE_PROPERTY(Sensor, QString, m_label,      &Sensor::labelChanged)
};
```

```cpp
// main.cpp
#include <QCoreApplication>
#include <QDebug>
#include "sensor.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    Sensor s(2.5f);               // offset = +2.5 °C
    s.setRawValue(20.0f);

    qDebug() << s.label();        // "Temp: 22.5 °C"

    s.setRawValue(37.0f);
    qDebug() << s.label();        // "Temp: 39.5 °C"

    // Connect two C++ objects: bind sensor B's rawValue to sensor A's calibrated
    Sensor sB(0.0f);
    sB.bindableRawValue().setBinding(s.bindableCalibrated().makeBinding());

    s.setRawValue(30.0f);
    qDebug() << "B calibrated:" << sB.calibrated();  // 32.5 (30 + 2.5 + 0)

    return 0;
}
```

### Dependency Graph for the Sensor Example

```
  QProperty Dependency Graph — Sensor
  ════════════════════════════════════════════════════════

  [m_rawValue]  ──────────────────────────────┐
       │                                       │
       │  binding: m_calibrated = raw + offset │
       ▼                                       │
  [m_calibrated] ─────────────────────────────┤
       │                                       │
       │  binding: m_label = "Temp: " + cal    │
       ▼                                       │
  [m_label]                                   │
                                               │
  [m_offset] ─────────────────────────────────┘
  (plain float, not a QProperty, captured by lambda)
```

### Comparing `QProperty` and Signal-Slot

```
  ┌───────────────────┬────────────────────────┬──────────────────────────┐
  │ Feature           │ Signal-Slot            │ QProperty<T>             │
  ├───────────────────┼────────────────────────┼──────────────────────────┤
  │ Dependency decl.  │ Manual connections     │ Automatic (captured)     │
  │ Glue code         │ Required               │ None                     │
  │ Intermediate vars │ Need extra signals     │ Just more QProperty      │
  │ Overhead per notif│ Virtual dispatch       │ Inline / very low        │
  │ Cycle detection   │ None (infinite loop)   │ Built-in                 │
  │ QML integration   │ Via NOTIFY             │ Via BINDABLE + NOTIFY    │
  │ Tooling / debug   │ Mature                 │ Newer, improving         │
  └───────────────────┴────────────────────────┴──────────────────────────┘
```

---

## Best Practices

### 1. Keep Bindings Pure and Side-Effect Free

```qml
// BAD: side-effects inside a binding expression
width: { console.log("changed!"); return parent.width / 2; }

// GOOD: side effects belong in onWidthChanged
width: parent.width / 2
onWidthChanged: console.log("changed!")
```

### 2. Avoid Complex Logic in Bindings

```qml
// BAD: hard to read, triggers many intermediate evaluations
opacity: (step > 3 && !disabled && model.count > 0) ?
             ((step - 3) / maxSteps) * (1.0 - minOpacity) + minOpacity : 0

// GOOD: move logic to a JS function or a C++ Q_INVOKABLE
opacity: root.computeOpacity(step, disabled, model.count)
```

### 3. Prefer Typed QML for Compiled Bindings

```qml
// Enables qmlsc to compile the binding
property real ratio: someItem.width / parent.width
```

### 4. Use `Binding { when: }` for Conditional Bindings

Avoids manually breaking and reinstalling bindings in JS.

### 5. Avoid Binding Thrashing

If multiple properties change in response to one event, batch them:

```cpp
// C++: use QProperty's update groups to suppress intermediate notifications
Qt::beginPropertyUpdateGroup();
propA = newA;
propB = newB;
propC = newC;
Qt::endPropertyUpdateGroup();   // dependents notified once
```

---

## Summary

```
  QML Property Bindings & Dependency Tracking — Quick Reference
  ══════════════════════════════════════════════════════════════

  CONCEPT                 WHAT HAPPENS
  ──────────────────────  ──────────────────────────────────────────────────
  Binding creation        Any QML property value expressed as a JS/QML
  (colon syntax)          expression becomes a live binding.

  Dependency tracking     Engine records every property READ during binding
                          evaluation.  Dependency set rebuilt on each eval.

  Dirty marking           When a source property changes, all subscriber
                          bindings are marked dirty (not immediately run).

  Lazy evaluation         Bindings re-evaluate only when their result is
                          needed or observers are present; multiple source
                          changes coalesce into one evaluation.

  Binding loop            Circular dependency detected at runtime; Qt breaks
                          the loop and warns; must be fixed by restructuring.

  Breaking by assignment  JS assignment (=) replaces binding with a static
                          value.  Use Qt.binding() or Binding{} to restore.

  Qt 6 compiled bindings  qmlsc / qmltc compile fully-typed QML bindings to
                          C++, removing JS VM overhead (up to ~5× faster).

  QProperty<T> (C++)      C++-native bindable property; same dependency
                          tracking available in pure C++ code; integrates
                          with QML via BINDABLE keyword in Q_PROPERTY.

  Qt::beginPropertyUpdateGroup()
                          Batch multiple QProperty changes to suppress
                          intermediate binding re-evaluations.
```

### Key Takeaways

* **Bindings are declarative relationships**, not event handlers — express *what* something is,
  not *when* to update it.
* The binding engine tracks dependencies **automatically** by intercepting property reads.
* **Binding loops** are logic errors that produce runtime warnings and must be eliminated.
* **Assignments in JS always break bindings**; use `Qt.binding()` or the `Binding` element to
  reinstate them.
* **Qt 6 compiled bindings** (`qmlsc`) dramatically reduce binding overhead for fully-typed QML.
* **`QProperty<T>`** brings the same reactive graph into C++, eliminating much of the boilerplate
  associated with manual signal-slot dependency wiring.

---

*Qt version reference: Qt 6.4+ (compiled bindings GA), Qt 6.0+ (QProperty API)*