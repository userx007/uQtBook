# 22. Q_INVOKABLE Methods & QML Calls

- **The `Q_INVOKABLE` macro** — how moc processes it and what it generates in the `QMetaObject` table
- **Type registration** — context properties vs. `QML_ELEMENT`, with ASCII diagrams showing the ownership model
- **Return type constraints** — a full table of native QML-compatible types, custom type registration with `Q_DECLARE_METATYPE`, and `QJSValue` for raw JS objects
- **QML/JS calling patterns** — direct calls, JS functions, Timer usage, and Connections
- **`QMetaObject::invokeMethod()`** — all four connection types with thread-safety diagrams showing event-queue flow and the `BlockingQueuedConnection` deadlock scenario
- **Complex type passing** — `QVariantList`/`QVariantMap` round-trips between C++ and JS, including nested structures
- **Design comparison** — `Q_INVOKABLE` vs. slots vs. `Q_PROPERTY` in a single side-by-side table and example
- **Advanced patterns** — async operations with signal callbacks, factory methods returning `QObject*`, and delayed invocation
- **Common pitfalls** — missing `Q_OBJECT`, unsupported return types, direct cross-thread calls, and the `BlockingQueuedConnection` deadlock — all with wrong/right examples


> **Topic:** Marking C++ methods callable from QML/JS, return type constraints,
> and `invokeMethod()` for cross-thread calls.

---

## Table of Contents

1. [Introduction](#introduction)
2. [The Q_INVOKABLE Macro](#the-q_invokable-macro)
3. [Registering C++ Types with QML](#registering-c-types-with-qml)
4. [Return Type Constraints](#return-type-constraints)
5. [Calling Q_INVOKABLE Methods from QML/JS](#calling-q_invokable-methods-from-qmljs)
6. [QMetaObject::invokeMethod() for Cross-Thread Calls](#qmetaobjectinvokemethod-for-cross-thread-calls)
7. [Connection Types and Thread Safety](#connection-types-and-thread-safety)
8. [Passing Complex Types](#passing-complex-types)
9. [Q_INVOKABLE vs Slots vs Q_PROPERTY](#q_invokable-vs-slots-vs-q_property)
10. [Advanced Patterns](#advanced-patterns)
11. [Common Pitfalls](#common-pitfalls)
12. [Summary](#summary)

---

## Introduction

Qt's meta-object system (moc) enables runtime introspection and dynamic method
invocation. The `Q_INVOKABLE` macro is the primary mechanism to expose C++
methods to the QML engine and JavaScript runtime, as well as to the generic
`QMetaObject::invokeMethod()` API.

```
  ┌──────────────────────────────────────────────────────────┐
  │                     Qt Application                        │
  │                                                            │
  │   ┌─────────────────┐        ┌──────────────────────┐    │
  │   │   QML / JS      │        │   C++ Backend        │    │
  │   │                 │        │                      │    │
  │   │  myObj.doWork() │◄──────►│  Q_INVOKABLE         │    │
  │   │  myObj.getData()│        │  void doWork()       │    │
  │   │                 │        │  QString getData()   │    │
  │   └─────────────────┘        └──────────────────────┘    │
  │                                                            │
  │         QML Engine bridges calls via QMetaObject          │
  └──────────────────────────────────────────────────────────┘
```

Without `Q_INVOKABLE`, ordinary C++ methods are invisible to QML; they cannot
be called from JavaScript or discovered at runtime via `QMetaObject`.

---

## The Q_INVOKABLE Macro

### Basic Declaration

Place `Q_INVOKABLE` between the return type specifier and the method name
**in the class declaration** (header file). The macro must appear inside a
`QObject`-derived class that is processed by `moc`.

```cpp
// backend.h
#pragma once
#include <QObject>
#include <QString>

class Backend : public QObject
{
    Q_OBJECT                        // Required: activates moc processing

public:
    explicit Backend(QObject *parent = nullptr);

    // ── Ordinary method: NOT visible to QML ──────────────────────────────
    int privateCalc(int x) { return x * 2; }

    // ── Q_INVOKABLE: visible to QML and invokeMethod() ────────────────────
    Q_INVOKABLE void        doWork();
    Q_INVOKABLE int         compute(int a, int b);
    Q_INVOKABLE QString     userName() const;
    Q_INVOKABLE QVariantMap config() const;

    // ── Const-correctness is preserved ───────────────────────────────────
    Q_INVOKABLE double      pi() const { return 3.14159265; }
};
```

```cpp
// backend.cpp
#include "backend.h"
#include <QDebug>

Backend::Backend(QObject *parent) : QObject(parent) {}

void Backend::doWork()
{
    qDebug() << "doWork() called from QML or C++";
}

int Backend::compute(int a, int b)
{
    return a + b;
}

QString Backend::userName() const
{
    return QStringLiteral("Alice");
}

QVariantMap Backend::config() const
{
    return { {"theme", "dark"}, {"fontSize", 14} };
}
```

### What moc Generates

When `moc` processes the header, it generates metadata that maps the method
signatures to indices in the `QMetaObject` table:

```
  ┌──────────────────── QMetaObject Table ─────────────────────┐
  │  Index │ Name          │ Signature              │ Type      │
  │────────┼───────────────┼────────────────────────┼───────────│
  │   0    │ doWork        │ doWork()               │ Method    │
  │   1    │ compute       │ compute(int,int)        │ Method    │
  │   2    │ userName      │ userName()             │ Method    │
  │   3    │ config        │ config()               │ Method    │
  │   4    │ pi            │ pi()                   │ Method    │
  └────────────────────────────────────────────────────────────┘
         ▲ These entries are what invokeMethod() and QML use
```

---

## Registering C++ Types with QML

A class must be made known to the QML engine before QML can instantiate or use
it. There are two main approaches: **context property** (quick/simple) and
**type registration** (proper QML component).

### Method 1: Context Property (C++17 / Qt 5 & 6)

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "backend.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    Backend backend;                         // C++ object instance

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(
        "backend",                           // Name used in QML
        &backend                             // Pointer to the object
    );

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

```
  ┌────────────────────────────────────────────────┐
  │  QQmlContext                                    │
  │                                                  │
  │  "backend"  ──────────────►  Backend instance   │
  │                              (lives in C++ heap) │
  └────────────────────────────────────────────────┘
        │
        ▼ QML can now call: backend.doWork()
```

### Method 2: Type Registration (Qt 5.15+ / Qt 6)

```cpp
// backend.h  – add the registration macro
#pragma once
#include <QObject>
#include <QtQml/qqml.h>          // QML_ELEMENT

class Backend : public QObject
{
    Q_OBJECT
    QML_ELEMENT                  // Registers as "Backend" QML component
    QML_SINGLETON                // Optional: one shared instance

public:
    explicit Backend(QObject *parent = nullptr);

    Q_INVOKABLE void doWork();
    Q_INVOKABLE int  compute(int a, int b);
};
```

```cpp
// main.cpp  (Qt 6 style)
#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // No manual registration needed when using QML_ELEMENT
    engine.loadFromModule("MyApp", "Main");
    return app.exec();
}
```

---

## Return Type Constraints

Not every C++ type can be returned to QML. The QML engine can only handle types
that are registered with the Qt meta-type system.

### Supported Return Types (natively)

```
  ┌───────────────────────────────────────────────────────────┐
  │  Native QML-compatible return types                        │
  │                                                             │
  │  Primitive:   bool, int, double, float                     │
  │  Qt core:     QString, QUrl, QByteArray                    │
  │  Containers:  QVariantList, QVariantMap, QStringList       │
  │  Date/time:   QDateTime, QDate, QTime                      │
  │  Geometric:   QPoint, QPointF, QSize, QSizeF, QRect        │
  │  QML value:   QColor (via Qt.rgba / "#RRGGBB")             │
  │  Objects:     QObject* (exposed as JS object reference)    │
  │  Generic:     QVariant (can wrap almost anything)          │
  └───────────────────────────────────────────────────────────┘
```

### Code: Return Type Examples

```cpp
// returntypes.h
#pragma once
#include <QObject>
#include <QVariant>
#include <QVariantList>
#include <QVariantMap>
#include <QString>
#include <QColor>
#include <QPoint>

class ReturnTypes : public QObject
{
    Q_OBJECT
public:
    explicit ReturnTypes(QObject *parent = nullptr);

    // ── Primitives ────────────────────────────────────────────────────────
    Q_INVOKABLE bool    isReady()    const { return true; }
    Q_INVOKABLE int     count()      const { return 42; }
    Q_INVOKABLE double  ratio()      const { return 0.75; }

    // ── Strings ───────────────────────────────────────────────────────────
    Q_INVOKABLE QString greet(const QString &name) const
    {
        return QStringLiteral("Hello, ") + name + "!";
    }

    // ── Collections (JS array / object) ───────────────────────────────────
    Q_INVOKABLE QVariantList recentFiles() const
    {
        return { "report.pdf", "notes.txt", "photo.png" };
    }

    Q_INVOKABLE QVariantMap userInfo() const
    {
        return {
            { "name",  "Alice"    },
            { "age",   30         },
            { "admin", true       }
        };
    }

    // ── QObject pointer (QML treats it as a JS object) ────────────────────
    Q_INVOKABLE QObject *createHelper(QObject *parent = nullptr);

    // ── QVariant wraps custom data ─────────────────────────────────────────
    Q_INVOKABLE QVariant flexible(int mode) const
    {
        if (mode == 0) return QVariant(42);
        if (mode == 1) return QVariant(QString("text"));
        return QVariant();            // null/undefined in JS
    }
};
```

### Registering Custom Types

If you must return a custom struct or class, register it:

```cpp
// Point3D.h
#pragma once
#include <QMetaType>

struct Point3D {
    double x = 0, y = 0, z = 0;
};
Q_DECLARE_METATYPE(Point3D)   // Required for QVariant wrapping


// In main.cpp or a .cpp file:
// qRegisterMetaType<Point3D>();   // Runtime registration (Qt 5)
// (Qt 6: QMetaType::fromType<Point3D>() handles it automatically
//  if Q_DECLARE_METATYPE is in scope)
```

```cpp
// Usage in an invokable:
Q_INVOKABLE QVariant getOrigin() const
{
    Point3D p { 1.0, 2.0, 3.0 };
    return QVariant::fromValue(p);   // Returns opaque handle to QML
}
```

---

## Calling Q_INVOKABLE Methods from QML/JS

### Simple Calls

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    id:      root
    width:   480
    height:  320
    visible: true
    title:   "Q_INVOKABLE Demo"

    Column {
        anchors.centerIn: parent
        spacing: 12

        Button {
            text: "Do Work"
            onClicked: backend.doWork()          // void return
        }

        Button {
            text: "Compute 3 + 7"
            onClicked: {
                var result = backend.compute(3, 7)
                resultLabel.text = "Result: " + result
            }
        }

        Button {
            text: "Get User Name"
            onClicked: resultLabel.text = backend.userName()
        }

        Button {
            text: "Get Config"
            onClicked: {
                var cfg = backend.config()       // QVariantMap → JS object
                resultLabel.text = "Theme: " + cfg.theme
            }
        }

        Text {
            id:   resultLabel
            text: "(output here)"
            font.pixelSize: 16
        }
    }
}
```

### Calling from JS Functions

```qml
// Advanced QML/JS usage
Item {
    function processFiles() {
        var files = backend.recentFiles()        // QVariantList → JS Array
        files.forEach(function(f) {
            console.log("File:", f)
        })
    }

    function buildGreeting() {
        var info = backend.userInfo()            // QVariantMap → JS Object
        var msg  = backend.greet(info.name)      // Pass QString argument
        return msg
    }

    Component.onCompleted: {
        processFiles()
        console.log(buildGreeting())
    }
}
```

### Calling via Timer / Connections

```qml
Timer {
    interval:  2000
    repeat:    true
    running:   true
    onTriggered: {
        var ready = backend.isReady()            // bool return
        if (ready) {
            backend.doWork()
        }
    }
}
```

---

## QMetaObject::invokeMethod() for Cross-Thread Calls

`QMetaObject::invokeMethod()` is the C++ API for calling `Q_INVOKABLE` (and
slot) methods dynamically. It is especially important for **cross-thread**
invocation where direct calls would be unsafe.

### Synchronous Call (same thread)

```cpp
#include <QMetaObject>
#include "backend.h"

void callDirectly(Backend *backend)
{
    // Direct C++ call (same thread, blocking)
    QMetaObject::invokeMethod(
        backend,            // Target QObject
        "doWork",           // Method name (string)
        Qt::DirectConnection
    );

    // With return value capture
    int result = 0;
    QMetaObject::invokeMethod(
        backend,
        "compute",
        Qt::DirectConnection,
        Q_RETURN_ARG(int, result),      // Capture return value
        Q_ARG(int, 10),                 // First argument
        Q_ARG(int, 20)                  // Second argument
    );
    qDebug() << "Result:" << result;    // prints 30
}
```

### Asynchronous Cross-Thread Call (Qt::QueuedConnection)

```cpp
// workerthread.cpp
#include <QThread>
#include <QMetaObject>
#include "backend.h"

class WorkerThread : public QThread
{
    Q_OBJECT
public:
    WorkerThread(Backend *backend, QObject *parent = nullptr)
        : QThread(parent), m_backend(backend) {}

protected:
    void run() override
    {
        qDebug() << "Worker thread:" << QThread::currentThreadId();

        // ── Safe cross-thread call via event queue ────────────────────────
        // Qt::QueuedConnection ensures the slot runs in the RECEIVER'S thread.
        // This returns immediately; the call is posted to m_backend's event loop.
        QMetaObject::invokeMethod(
            m_backend,
            "doWork",
            Qt::QueuedConnection       // <── key: thread-safe, non-blocking
        );

        // ── With arguments ────────────────────────────────────────────────
        QMetaObject::invokeMethod(
            m_backend,
            "compute",
            Qt::QueuedConnection,
            Q_ARG(int, 5),
            Q_ARG(int, 15)
            // NOTE: cannot capture return value with QueuedConnection
        );

        // ── Auto connection (resolves at call time) ───────────────────────
        // Qt::AutoConnection uses DirectConnection if same thread,
        // QueuedConnection if different thread.
        QMetaObject::invokeMethod(
            m_backend,
            "doWork",
            Qt::AutoConnection         // Qt decides which to use
        );
    }

private:
    Backend *m_backend;
};
```

### Thread Safety Diagram

```
  Main Thread                        Worker Thread
  ─────────────────────────────────  ──────────────────────────────────
  Backend lives here                 WorkerThread::run() executes here
       │                                      │
       │                                      │  invokeMethod(...,
       │                                      │    Qt::QueuedConnection)
       │                                      │        │
       │     ◄────── Event posted ────────────┘        │
       │             to main thread queue              │
       │                                               │  (returns immediately,
       │  Event loop picks up event                    │   thread continues)
       │  backend->doWork() executes                   │
       │  in main thread (safe!)                       │
       ▼                                               ▼
```

### Qt 5.10+ Functor / Lambda Overload

Qt 5.10 introduced a more type-safe overload using function pointers and lambdas:

```cpp
// Qt 5.10+ – type-safe pointer-to-member overload
QMetaObject::invokeMethod(
    backend,
    &Backend::doWork,              // Pointer to member (compile-time checked)
    Qt::QueuedConnection
);

// Lambda overload (called in the receiver's thread context)
QMetaObject::invokeMethod(backend, [backend]() {
    // This lambda runs in backend->thread()
    backend->doWork();
    qDebug() << "Executed in:" << QThread::currentThread();
}, Qt::QueuedConnection);
```

### BlockingQueuedConnection (synchronous cross-thread)

```cpp
// WARNING: Can deadlock if called from the target's own thread!
// Use only when you need a return value across threads.

int result = 0;
QMetaObject::invokeMethod(
    backend,
    "compute",
    Qt::BlockingQueuedConnection,   // Caller BLOCKS until target finishes
    Q_RETURN_ARG(int, result),
    Q_ARG(int, 100),
    Q_ARG(int, 200)
);
qDebug() << "Cross-thread result:" << result;  // 300
```

```
  Thread A (caller)                  Thread B (backend's thread)
  ──────────────────────────         ──────────────────────────
  invokeMethod(                      Event loop running...
    BlockingQueuedConnection)
        │                                     │
        │──── post event ──────────────────►  │
        │                                     │  backend->compute(100,200)
        │◄─── WAIT (blocked) ─────────────────│      returns 300
        │                                     │  wakes caller
        │  result = 300                        │
        ▼  continues...                        ▼
```

---

## Connection Types and Thread Safety

```
  ┌─────────────────────────────────────────────────────────────────┐
  │  Qt::ConnectionType Summary                                      │
  │                                                                   │
  │  DirectConnection                                                 │
  │    Caller thread ──► method runs immediately in CALLER'S thread  │
  │    Fast, but UNSAFE if target lives in another thread            │
  │                                                                   │
  │  QueuedConnection                                                 │
  │    Caller thread ──► event posted ──► runs in TARGET'S thread    │
  │    Asynchronous, thread-safe, cannot return values               │
  │                                                                   │
  │  BlockingQueuedConnection                                         │
  │    Caller thread ──► event posted ──► runs in TARGET'S thread    │
  │    Caller BLOCKS until complete; can return values               │
  │    DEADLOCK RISK if caller == target thread                      │
  │                                                                   │
  │  AutoConnection (default)                                         │
  │    Same thread?  ──►  DirectConnection                           │
  │    Diff thread?  ──►  QueuedConnection                           │
  └─────────────────────────────────────────────────────────────────┘
```

---

## Passing Complex Types

### QVariantList and QVariantMap

```cpp
// complextypes.h
#pragma once
#include <QObject>
#include <QVariantList>
#include <QVariantMap>

class ComplexTypes : public QObject
{
    Q_OBJECT
public:
    explicit ComplexTypes(QObject *parent = nullptr);

    // Accept a JS array: backend.processItems([1, "hello", true])
    Q_INVOKABLE void processItems(const QVariantList &items)
    {
        for (const QVariant &item : items) {
            qDebug() << "Item:" << item;
        }
    }

    // Accept a JS object: backend.applySettings({color:"red", size:12})
    Q_INVOKABLE void applySettings(const QVariantMap &settings)
    {
        QString color = settings.value("color").toString();
        int     size  = settings.value("size").toInt();
        qDebug() << "Color:" << color << "Size:" << size;
    }

    // Return nested structure
    Q_INVOKABLE QVariantList tableData() const
    {
        QVariantMap row1 { {"id", 1}, {"name", "Alice"}, {"score", 95.5} };
        QVariantMap row2 { {"id", 2}, {"name", "Bob"},   {"score", 87.0} };
        return { row1, row2 };
    }
};
```

```qml
// Using complex types in QML
Button {
    text: "Process"
    onClicked: {
        // Pass JS array to QVariantList parameter
        backend.processItems([42, "hello", true, 3.14])

        // Pass JS object to QVariantMap parameter
        backend.applySettings({ color: "blue", size: 18 })

        // Receive nested structure
        var rows = backend.tableData()
        rows.forEach(function(row) {
            console.log(row.id, row.name, row.score)
        })
    }
}
```

### Using QJSValue for Raw JS Objects

```cpp
#include <QJSValue>
#include <QJSEngine>

class JsTypeHandler : public QObject
{
    Q_OBJECT
public:
    // Accept any JS value (array, object, primitive, function)
    Q_INVOKABLE void handleAny(const QJSValue &value)
    {
        if (value.isArray()) {
            int len = value.property("length").toInt();
            for (int i = 0; i < len; ++i) {
                qDebug() << "[" << i << "]" << value.property(i).toString();
            }
        } else if (value.isObject()) {
            qDebug() << "Object received";
        } else {
            qDebug() << "Primitive:" << value.toString();
        }
    }

    // Return a JS value built in C++
    Q_INVOKABLE QJSValue makePoint(double x, double y)
    {
        // Requires access to the engine — get it from the QML engine
        // In Qt 6, use qjsEngine(this) if registered with QML_ELEMENT
        Q_UNUSED(x); Q_UNUSED(y);
        return QJSValue();    // Simplified; real usage needs engine reference
    }
};
```

---

## Q_INVOKABLE vs Slots vs Q_PROPERTY

All three can expose C++ data to QML, but they serve different purposes:

```
  ┌───────────────┬───────────────────────────────────┬─────────────────────────┐
  │  Mechanism    │  Best For                          │  QML Access             │
  ├───────────────┼───────────────────────────────────┼─────────────────────────┤
  │ Q_INVOKABLE   │  Functions, computations,          │  backend.methodName()   │
  │               │  one-shot actions                  │  (explicit JS call)     │
  ├───────────────┼───────────────────────────────────┼─────────────────────────┤
  │ Slot          │  Signal-slot connections,          │  onSignal: handler      │
  │               │  responding to events              │  Connections { }        │
  ├───────────────┼───────────────────────────────────┼─────────────────────────┤
  │ Q_PROPERTY    │  Data binding, reactive UI,        │  backend.propName       │
  │               │  properties that notify on change  │  (read + binding)       │
  └───────────────┴───────────────────────────────────┴─────────────────────────┘
```

### Comparison Example

```cpp
class Compare : public QObject
{
    Q_OBJECT

    // ── Q_PROPERTY: reactive, binds in QML ────────────────────────────────
    Q_PROPERTY(int count READ count WRITE setCount NOTIFY countChanged)

public:
    // ── Q_INVOKABLE: called explicitly from QML ────────────────────────────
    Q_INVOKABLE void increment()  { setCount(m_count + 1); }
    Q_INVOKABLE int  doubled()    const { return m_count * 2; }

    int  count()        const   { return m_count; }
    void setCount(int v)        { if (v != m_count) { m_count = v; emit countChanged(); } }

signals:
    void countChanged();        // Required for NOTIFY in Q_PROPERTY

public slots:
    // ── Slot: used for signal connections ─────────────────────────────────
    void onExternalTrigger()    { increment(); }

private:
    int m_count = 0;
};
```

```qml
// QML usage demonstrating all three mechanisms
Column {
    // Q_PROPERTY binding: Text auto-updates when count changes
    Text { text: "Count: " + obj.count }

    // Q_INVOKABLE call: explicit function call
    Button {
        text: "Increment"
        onClicked: obj.increment()
    }

    // Q_INVOKABLE with return:
    Text { text: "Doubled: " + obj.doubled() }

    // Slot used via Connections:
    Connections {
        target: externalSource
        function onTriggered() { obj.onExternalTrigger() }
    }
}
```

---

## Advanced Patterns

### Pattern 1: Async Operation with Callback via Signal

```cpp
// asyncbackend.h
#pragma once
#include <QObject>
#include <QString>
#include <QFuture>
#include <QtConcurrent>

class AsyncBackend : public QObject
{
    Q_OBJECT
public:
    explicit AsyncBackend(QObject *parent = nullptr);

    // QML calls this; result arrives via signal
    Q_INVOKABLE void fetchDataAsync(const QString &url)
    {
        // Run on thread pool, post result back via signal
        QtConcurrent::run([this, url]() {
            // Simulate network fetch
            QString data = "Result from " + url;
            QThread::msleep(500);

            // Safe: invokeMethod posts signal emission to this object's thread
            QMetaObject::invokeMethod(this, [this, data]() {
                emit dataReady(data);
            }, Qt::QueuedConnection);
        });
    }

signals:
    void dataReady(const QString &data);
    void fetchError(const QString &message);
};
```

```qml
// QML: call async, respond to signal
Button {
    text: "Fetch Data"
    onClicked: backend.fetchDataAsync("https://example.com/api")
}

Connections {
    target: backend
    function onDataReady(data) {
        resultText.text = data
    }
    function onFetchError(msg) {
        errorText.text = "Error: " + msg
    }
}
```

### Pattern 2: Factory Method Returning QObject*

```cpp
// factory.h
#pragma once
#include <QObject>

class Item : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString label READ label CONSTANT)
public:
    explicit Item(const QString &label, QObject *parent = nullptr)
        : QObject(parent), m_label(label) {}
    QString label() const { return m_label; }
private:
    QString m_label;
};


class Factory : public QObject
{
    Q_OBJECT
public:
    // Returns a new Item; QML takes ownership via JS GC
    // Pass 'this' as parent to keep it alive, or nullptr for QML ownership
    Q_INVOKABLE QObject *createItem(const QString &label)
    {
        // Passing parent=nullptr lets QML's garbage collector manage it
        auto *item = new Item(label, nullptr);
        QQmlEngine::setObjectOwnership(item, QQmlEngine::JavaScriptOwnership);
        return item;
    }
};
```

```qml
Button {
    text: "Create Item"
    onClicked: {
        var item = factory.createItem("My Label")
        console.log("Created:", item.label)
        // item will be GC'd by QML engine when no longer referenced
    }
}
```

### Pattern 3: invokeMethod with Delayed Execution

```cpp
// Post a method call to be executed after the current event loop iteration
QMetaObject::invokeMethod(backend, "doWork", Qt::QueuedConnection);

// Equivalent single-shot timer approach (more explicit delay control)
QTimer::singleShot(0, backend, &Backend::doWork);

// With a specific delay
QTimer::singleShot(200, backend, [backend]() {
    QMetaObject::invokeMethod(backend, "doWork", Qt::DirectConnection);
});
```

---

## Common Pitfalls

### Pitfall 1: Missing Q_OBJECT Macro

```cpp
// ❌ WRONG: Q_INVOKABLE has no effect without Q_OBJECT
class Broken : public QObject {
    // Q_OBJECT  <── omitted!
public:
    Q_INVOKABLE void doWork();   // Will NOT be visible to QML
};

// ✅ CORRECT
class Fixed : public QObject {
    Q_OBJECT                     // Must be present
public:
    Q_INVOKABLE void doWork();   // Now visible to QML
};
```

### Pitfall 2: Unsupported Return Type

```cpp
// ❌ WRONG: std::vector is not registered with QMetaType
Q_INVOKABLE std::vector<int> getData();   // QML cannot use this

// ✅ CORRECT: use Qt container
Q_INVOKABLE QVariantList getData();
// or
Q_INVOKABLE QList<int> getData();         // QList<int> is registered
```

### Pitfall 3: Direct Call Across Threads

```cpp
// ❌ DANGEROUS: calling a method on an object in another thread directly
backend->doWork();   // If backend lives in thread B, this is a race condition

// ✅ SAFE: use invokeMethod with QueuedConnection
QMetaObject::invokeMethod(backend, "doWork", Qt::QueuedConnection);
```

### Pitfall 4: BlockingQueuedConnection Deadlock

```cpp
// ❌ DEADLOCK: target is in the same thread as caller
QMetaObject::invokeMethod(
    this,                              // target == caller's thread
    "someMethod",
    Qt::BlockingQueuedConnection       // Waits for event loop that is BLOCKED
);

// ✅ SAFE: only use BlockingQueuedConnection across truly different threads
if (QThread::currentThread() != backend->thread()) {
    QMetaObject::invokeMethod(backend, "someMethod",
                              Qt::BlockingQueuedConnection);
} else {
    backend->someMethod();   // Same thread: call directly
}
```

### Pitfall 5: Calling Q_INVOKABLE from Non-QML C++ Without Method String

```cpp
// ❌ FRAGILE: method name is a plain string — typos compile silently
QMetaObject::invokeMethod(obj, "doWrok", Qt::DirectConnection);  // typo!

// ✅ BETTER (Qt 5.10+): use pointer-to-member for compile-time check
QMetaObject::invokeMethod(obj, &Backend::doWork, Qt::DirectConnection);
```

---

## Summary

`Q_INVOKABLE` is the bridge between C++ logic and the QML/JS world in Qt.
Understanding when and how to use it — alongside `QMetaObject::invokeMethod()` —
is essential for building responsive, multi-threaded Qt applications.

```
  ┌──────────────────────────────────────────────────────────────────┐
  │  Key Takeaways                                                    │
  │                                                                    │
  │  1. Q_INVOKABLE                                                   │
  │     • Placed in QObject-derived class with Q_OBJECT macro         │
  │     • Exposes methods to QML/JS and the meta-object system        │
  │     • Method signature must use QMetaType-registered types        │
  │                                                                    │
  │  2. Return Types                                                   │
  │     • Use QVariant, QVariantList, QVariantMap for flexibility     │
  │     • Custom types need Q_DECLARE_METATYPE + qRegisterMetaType    │
  │     • QObject* can be returned; set ownership explicitly          │
  │                                                                    │
  │  3. QMetaObject::invokeMethod()                                   │
  │     • String-based: flexible but prone to typos                   │
  │     • Pointer-to-member (Qt 5.10+): compile-time safe             │
  │     • Qt::QueuedConnection: async, thread-safe, no return value   │
  │     • Qt::BlockingQueuedConnection: sync, cross-thread return     │
  │                                                                    │
  │  4. Thread Safety Rules                                            │
  │     • Never call Q_INVOKABLE methods directly across threads      │
  │     • Always use QueuedConnection or AutoConnection across threads │
  │     • BlockingQueuedConnection risks deadlock on same thread      │
  │                                                                    │
  │  5. Choosing the Right Mechanism                                   │
  │     • Q_INVOKABLE  → one-shot functions, computations             │
  │     • Q_PROPERTY   → data binding, reactive UI updates            │
  │     • Signals/Slots → event-driven communication                  │
  └──────────────────────────────────────────────────────────────────┘
```

The most common production pattern combines all three: a `Q_INVOKABLE` method
triggers an async operation, a `Q_PROPERTY` exposes the current state, and a
signal notifies QML when new data is ready — all thread-safely coordinated
through `QMetaObject::invokeMethod()` with `Qt::QueuedConnection`.