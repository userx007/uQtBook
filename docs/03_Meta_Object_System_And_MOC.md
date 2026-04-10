Now let me create the detailed markdown document:The document covers the full topic across 10 sections with ASCII diagrams throughout:

- **MOC build pipeline** — how `moc_*.cpp` is generated and wired into CMake/qmake
- **Q_OBJECT expansion** — what the macro actually injects into the class (vtable entries, copy protection)
- **Generated moc_*.cpp anatomy** — six annotated sections: string table, integer data array, `staticMetaObject`, virtual method bodies, signal implementations, and the `qt_metacall` dispatcher
- **QMetaObject introspection API** — iterating methods, properties, class info at runtime
- **Signals & slots internals** — connection records, `QMetaObject::activate()` flow, direct vs. queued dispatch, old-style vs. new-style connections, lambda connections
- **Q_PROPERTY and QML bindings** — how NOTIFY signals drive the QML declarative binding engine
- **Dynamic invocation** — `invokeMethod()`, generic serialise/deserialise using pure introspection
- **Advanced features** — `Q_GADGET`, `Q_ENUM`/`Q_FLAG`, `Q_CLASSINFO`, template workarounds, and MOC limitations with solutions
- **Summary table and ASCII overview diagram**

# 03. Qt Meta-Object System & MOC

## Table of Contents

1. [Introduction](#introduction)
2. [The Meta-Object Compiler (MOC)](#the-meta-object-compiler-moc)
3. [The Q_OBJECT Macro](#the-q_object-macro)
4. [What MOC Generates](#what-moc-generates)
5. [QMetaObject — The Heart of Introspection](#qmetaobject--the-heart-of-introspection)
6. [Signals & Slots Internals](#signals--slots-internals)
7. [Properties and QML Bindings](#properties-and-qml-bindings)
8. [Dynamic Invocation and Reflection](#dynamic-invocation-and-reflection)
9. [Advanced MOC Features](#advanced-moc-features)
10. [Summary](#summary)

---

## Introduction

Qt's **Meta-Object System** is one of the most distinctive and powerful features of the Qt framework.
It extends C++ with runtime type information, introspection, dynamic property access, and the
celebrated signals/slots communication mechanism — all without requiring compiler-level language
extensions. This is achieved through a separate compile-time tool: the **Meta-Object Compiler (MOC)**.

The system rests on three pillars:

- **Q_OBJECT** macro — marks a class as participating in the meta-object system
- **MOC** — a code generator that reads annotated headers and emits extra C++ source
- **QMetaObject** — a runtime descriptor table embedded in every Q_OBJECT class

```
                  ┌─────────────────────────────────────────────────┐
                  │             Qt Meta-Object System               │
                  │                                                 │
                  │   ┌──────────┐   generates   ┌──────────────┐  │
                  │   │  Header  │ ─────────────► │ moc_*.cpp   │  │
                  │   │  (.h)    │               │  (C++ code)  │  │
                  │   └──────────┘               └──────┬───────┘  │
                  │        │                            │           │
                  │        │ Q_OBJECT                   │ compiled  │
                  │        ▼                            ▼           │
                  │   ┌──────────┐   linked     ┌──────────────┐  │
                  │   │  .cpp    │ ────────────► │  Executable  │  │
                  │   └──────────┘               │ + QMetaObject│  │
                  │                              └──────────────┘  │
                  └─────────────────────────────────────────────────┘
```

---

## The Meta-Object Compiler (MOC)

### What MOC Is

MOC is a **pre-processor / code generator** that scans C++ header files for Qt-specific annotations
and emits a corresponding `moc_<classname>.cpp` file containing the metadata tables and signal
implementations that the Qt runtime requires.

MOC is **not** a full C++ parser — it uses a simplified parser that recognises Qt annotations,
class structures, and macro invocations. It deliberately ignores most template and preprocessor
complexity, which is why Q_OBJECT classes must not be defined inside function bodies or unnamed
namespaces.

### The Build Pipeline

```
  mywidget.h
      │
      │  qmake / CMake automoc
      ▼
  ┌────────┐        moc_mywidget.cpp
  │  MOC   │ ──────────────────────────────┐
  └────────┘                               │
                                           ▼
  mywidget.cpp ──────────────────► ┌──────────────┐
                                   │  C++ Compiler │
  moc_mywidget.cpp ───────────────►│  (g++/clang)  │
                                   └──────┬────────┘
                                          │
                                          ▼
                                   mywidget.o
                                   moc_mywidget.o
                                          │
                                          ▼
                                   ┌─────────────┐
                                   │   Linker    │ ──► my_app
                                   └─────────────┘
```

### CMake and qmake Integration

**CMake (recommended — Qt 6)**
```cmake
cmake_minimum_required(VERSION 3.16)
project(MyApp)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets)

# AUTOMOC tells CMake to run MOC automatically on any file
# that contains Q_OBJECT or Q_GADGET
set(CMAKE_AUTOMOC ON)

add_executable(my_app
    main.cpp
    mywidget.cpp
    mywidget.h
)

target_link_libraries(my_app Qt6::Core Qt6::Widgets)
```

**Running MOC Manually (for understanding)**
```bash
# Qt provides moc as a standalone executable
moc mywidget.h -o moc_mywidget.cpp

# Inspect what moc sees without generating output
moc --no-notes mywidget.h
```

---

## The Q_OBJECT Macro

### What Q_OBJECT Does

Placing `Q_OBJECT` in the **private section** of a class declaration triggers MOC to process that
class and generates several key declarations inside the class body itself.

**Your header (before MOC):**
```cpp
// mywidget.h
#ifndef MYWIDGET_H
#define MYWIDGET_H

#include <QWidget>

class MyWidget : public QWidget
{
    Q_OBJECT               // <-- The magic trigger

public:
    explicit MyWidget(QWidget *parent = nullptr);

    // Qt property with getter, setter, and change notification
    Q_PROPERTY(int value READ value WRITE setValue NOTIFY valueChanged)

    int value() const { return m_value; }

public slots:
    void setValue(int v);

signals:
    void valueChanged(int newValue);

private:
    int m_value = 0;
};

#endif // MYWIDGET_H
```

### What Q_OBJECT Expands To

The macro itself (defined in `qobjectdefs.h`) injects several declarations:

```cpp
// Conceptual expansion of Q_OBJECT
// (actual implementation is more complex and version-dependent)
#define Q_OBJECT \
public: \
    /* Static method returning the class's QMetaObject */ \
    static const QMetaObject staticMetaObject; \
    \
    /* Virtual method returning the actual (dynamic) QMetaObject */ \
    virtual const QMetaObject *metaObject() const override; \
    \
    /* Dynamic cast support, similar to dynamic_cast but Qt-based */ \
    virtual void *qt_metacast(const char *classname); \
    \
    /* Dispatcher: MOC routes signal/slot calls through here */ \
    virtual int qt_metacall(QMetaObject::Call, int, void **); \
    \
private: \
    /* Prevents accidental copying of QObject subclasses */ \
    Q_DISABLE_COPY(ThisClass)
```

The important point: Q_OBJECT injects **virtual methods**. Without it, those vtable entries are
missing, and the runtime cannot dispatch signals or perform introspection.

---

## What MOC Generates

### Anatomy of a Generated moc_*.cpp File

Let's trace through a concrete example to see exactly what MOC emits.

**Input header:**
```cpp
// counter.h
#include <QObject>

class Counter : public QObject
{
    Q_OBJECT

    Q_PROPERTY(int count READ count WRITE setCount NOTIFY countChanged)

public:
    explicit Counter(QObject *parent = nullptr);
    int count() const;

public slots:
    void setCount(int value);
    void increment();

signals:
    void countChanged(int newCount);
    void resetRequested();
};
```

**MOC emits (moc_counter.cpp) — annotated:**
```cpp
// ============================================================
// SECTION 1: String table
// All names (class, methods, parameters) stored as offsets
// into a single char array. This avoids scattered allocations.
// ============================================================
static const char qt_meta_stringdata_Counter[] = {
    "Counter\0"          // index 0  — class name
    "countChanged\0"     // index 8  — signal name
    "newCount\0"         // index 21 — parameter name
    "resetRequested\0"   // index 30 — signal name
    "setCount\0"         // index 45 — slot name
    "value\0"            // index 54 — parameter name
    "increment\0"        // index 60 — slot name
    "count\0"            // index 70 — property name
    // ...
};

// ============================================================
// SECTION 2: Meta-data integer array
// Encodes method signatures, types, flags, property descriptors
// as a compact array of uint32 values (offsets + flags).
// ============================================================
static const uint qt_meta_data_Counter[] = {
 // content:
       9,       // revision (MOC format version)
       0,       // classname offset in string table
       0,    0, // classinfo count, offset
       4,   14, // method count (signals+slots), methods offset
       1,   54, // property count, properties offset
       0,    0, // enum/set count, offset
       0,    0, // constructor count, offset
       0,       // flags
       2,       // signal count (countChanged, resetRequested)

 // signals: name, argc, parameters, tag, flags
      16,    1,  22,   27, 0x06 /* Signal */,   // countChanged(int)
      30,    0,  25,   27, 0x06 /* Signal */,   // resetRequested()

 // slots: name, argc, parameters, tag, flags
      45,    1,  26,   27, 0x0a /* Slot */,     // setCount(int)
      60,    0,  25,   27, 0x0a /* Slot */,     // increment()

 // parameter data: return types, parameter types, name offsets
    // ... (QMetaType IDs and name offsets for each method argument)
    0x80000000 | QMetaType::Void,  // return type
    0x80000000 | QMetaType::Int,   // first param type
    21,                            // param name offset ("newCount")
    // ...

 // properties: name, type, flags
      70, 0x80000000 | QMetaType::Int, 0x00495103,  // count, int, READ|WRITE|NOTIFY
    0        // end of data
};

// ============================================================
// SECTION 3: QMetaObject instance
// The actual static object that lives in the binary.
// ============================================================
const QMetaObject Counter::staticMetaObject = {
    { &QObject::staticMetaObject,           // superdata (parent class)
      qt_meta_stringdata_Counter,           // string table pointer
      qt_meta_data_Counter,                 // integer data pointer
      qt_static_metacall,                   // static dispatcher
      nullptr,                              // related meta objects
      nullptr }                             // extra data
};

// ============================================================
// SECTION 4: Virtual method implementations
// These are the methods Q_OBJECT declared but did not define.
// ============================================================
const QMetaObject *Counter::metaObject() const
{
    // d_ptr->metaObject handles dynamic meta-objects (used in QML)
    return QObject::d_ptr->metaObject
         ? QObject::d_ptr->dynamicMetaObject()
         : &staticMetaObject;
}

void *Counter::qt_metacast(const char *_clname)
{
    if (!_clname) return nullptr;
    if (!strcmp(_clname, qt_meta_stringdata_Counter))
        return static_cast<void*>(const_cast<Counter*>(this));
    return QObject::qt_metacast(_clname);
}

// ============================================================
// SECTION 5: Signal implementations
// Signals are just regular C++ methods — MOC writes their bodies.
// You must never write a signal body yourself.
// ============================================================
void Counter::countChanged(int _t1)
{
    void *_a[] = { nullptr,
                   const_cast<void*>(reinterpret_cast<const void*>(&_t1)) };
    QMetaObject::activate(this, &staticMetaObject, 0, _a);
    //                                              ^  signal index
}

void Counter::resetRequested()
{
    void *_a[] = { nullptr };
    QMetaObject::activate(this, &staticMetaObject, 1, _a);
}

// ============================================================
// SECTION 6: Metacall dispatcher
// Routes Qt's internal calls (invoke, set property, etc.)
// to the correct method/property by numeric index.
// ============================================================
int Counter::qt_metacall(QMetaObject::Call _c, int _id, void **_a)
{
    _id = QObject::qt_metacall(_c, _id, _a);
    if (_id < 0)
        return _id;

    if (_c == QMetaObject::InvokeMetaMethod) {
        if (_id < 4)
            qt_static_metacall(this, _c, _id, _a);
        _id -= 4;
    }
    else if (_c == QMetaObject::ReadProperty) {
        // property getter dispatch
        void *_v = _a[0];
        switch (_id) {
        case 0: *reinterpret_cast<int*>(_v) = count(); break; // "count"
        }
        _id -= 1;
    }
    else if (_c == QMetaObject::WriteProperty) {
        // property setter dispatch
        void *_v = _a[0];
        switch (_id) {
        case 0: setCount(*reinterpret_cast<int*>(_v)); break;
        }
        _id -= 1;
    }
    return _id;
}
```

---

## QMetaObject — The Heart of Introspection

`QMetaObject` is the runtime descriptor that gives Qt classes their reflective capabilities.
Every class with `Q_OBJECT` has one static `QMetaObject` instance.

### Hierarchy Traversal

```
  QMetaObject chain (linked at compile time):
  ─────────────────────────────────────────────

  Counter::staticMetaObject
       │ superdata
       ▼
  QObject::staticMetaObject
       │ superdata
       ▼
  nullptr  (top of hierarchy)
```

### Introspection API

```cpp
#include <QObject>
#include <QMetaObject>
#include <QMetaMethod>
#include <QMetaProperty>
#include <QDebug>

void inspectObject(QObject *obj)
{
    const QMetaObject *meta = obj->metaObject();

    // ── Class identity ───────────────────────────────────────────
    qDebug() << "Class name  :" << meta->className();
    qDebug() << "Super class :" << meta->superClass()->className();

    // ── Methods (signals + slots + invokables) ───────────────────
    qDebug() << "\n=== Methods ===";
    // methodOffset() skips inherited methods (start from own)
    for (int i = meta->methodOffset(); i < meta->methodCount(); ++i)
    {
        QMetaMethod m = meta->method(i);

        const char *typeName = "Unknown";
        switch (m.methodType()) {
            case QMetaMethod::Signal:    typeName = "Signal";    break;
            case QMetaMethod::Slot:      typeName = "Slot";      break;
            case QMetaMethod::Method:    typeName = "Method";    break;
            case QMetaMethod::Constructor: typeName = "Ctor";    break;
        }

        qDebug() << " [" << typeName << "]"
                 << m.returnType() << m.methodSignature()
                 << "  access:"
                 << (m.access() == QMetaMethod::Public    ? "public"    :
                     m.access() == QMetaMethod::Protected ? "protected" : "private");
    }

    // ── Properties ───────────────────────────────────────────────
    qDebug() << "\n=== Properties ===";
    for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i)
    {
        QMetaProperty p = meta->property(i);
        qDebug() << " " << p.typeName() << p.name()
                 << " readable:"   << p.isReadable()
                 << " writable:"   << p.isWritable()
                 << " notifiable:" << p.hasNotifySignal();
        if (p.hasNotifySignal())
            qDebug() << "    notify signal:" << p.notifySignal().methodSignature();

        // Read current value dynamically
        QVariant val = p.read(obj);
        qDebug() << "    current value:" << val;
    }

    // ── Class info (key/value pairs from Q_CLASSINFO) ────────────
    qDebug() << "\n=== Class Info ===";
    for (int i = 0; i < meta->classInfoCount(); ++i)
    {
        QMetaClassInfo ci = meta->classInfo(i);
        qDebug() << " " << ci.name() << ":" << ci.value();
    }
}

// Usage
int main()
{
    Counter c;
    inspectObject(&c);
    return 0;
}
```

### Expected Output

```
Class name  : Counter
Super class : QObject

=== Methods ===
 [ Signal ] void countChanged(int)   access: public
 [ Signal ] void resetRequested()    access: public
 [ Slot   ] void setCount(int)       access: public
 [ Slot   ] void increment()         access: public

=== Properties ===
  int count  readable: true  writable: true  notifiable: true
    notify signal: countChanged(int)
    current value: QVariant(int, 0)

=== Class Info ===
  (empty unless Q_CLASSINFO was used)
```

---

## Signals & Slots Internals

### Connection Mechanics

When you call `QObject::connect()`, Qt stores a **connection record** in the sender object's
internal connection list. No virtual dispatch table is modified — it is a runtime data structure.

```
  connect(sender, &Sender::dataReady, receiver, &Receiver::process)

  Sender's internal state (QObjectPrivate::ConnectionData):
  ──────────────────────────────────────────────────────────

  signalIndex=0 (dataReady)
       │
       ▼
  ┌─────────────────────────────────────┐
  │  Connection Record                  │
  │  ─────────────────                  │
  │  receiver ptr   : &receiver         │
  │  method index   : 2 (process)       │
  │  connection type: AutoConnection    │
  │  next ──────────────────────────┐  │
  └─────────────────────────────────┼──┘
                                    ▼
                              nullptr (end of list)
```

### Signal Emission Flow

```
  emit sender->dataReady(42);
        │
        ▼
  Counter::dataReady(42)           ← MOC-generated signal body
        │
        ▼
  QMetaObject::activate(this, &staticMetaObject, signalIndex, args[])
        │
        │  Iterates connection list for signalIndex
        ▼
  For each connection:
  ┌─────────────────────────────────────────────────────────┐
  │                                                         │
  │  Same thread?          Cross-thread?                    │
  │       │                      │                          │
  │       ▼                      ▼                          │
  │  Direct call           Post QMetaCallEvent              │
  │  qt_metacall()         to receiver's event loop         │
  │       │                      │                          │
  │       ▼                      ▼                          │
  │  Receiver::process(42)  (deferred)                      │
  └─────────────────────────────────────────────────────────┘
```

### Complete Signals & Slots Example

```cpp
// ── ticker.h ─────────────────────────────────────────────────────
#pragma once
#include <QObject>
#include <QTimer>

class Ticker : public QObject
{
    Q_OBJECT
public:
    explicit Ticker(int intervalMs, QObject *parent = nullptr);

    // Q_INVOKABLE: callable via QMetaObject::invokeMethod()
    // even though it is not declared as a slot
    Q_INVOKABLE void start();
    Q_INVOKABLE void stop();

signals:
    void ticked(int count);        // emitted each interval
    void stopped(int totalCount);  // emitted when stopped

private slots:
    void onTimeout();

private:
    QTimer *m_timer;
    int     m_count = 0;
};

// ── ticker.cpp ───────────────────────────────────────────────────
#include "ticker.h"

Ticker::Ticker(int intervalMs, QObject *parent)
    : QObject(parent)
    , m_timer(new QTimer(this))
{
    m_timer->setInterval(intervalMs);
    connect(m_timer, &QTimer::timeout, this, &Ticker::onTimeout);
}

void Ticker::start()
{
    m_count = 0;
    m_timer->start();
}

void Ticker::stop()
{
    m_timer->stop();
    emit stopped(m_count);   // <-- emit keyword is just an annotation
}                             //     (expands to nothing); the signal
                              //     body was written by MOC.

void Ticker::onTimeout()
{
    ++m_count;
    emit ticked(m_count);
}

// ── display.h ────────────────────────────────────────────────────
#pragma once
#include <QObject>

class Display : public QObject
{
    Q_OBJECT
public:
    using QObject::QObject;

public slots:
    void onTick(int n)
    {
        qDebug("Tick #%d", n);
    }

    void onStopped(int total)
    {
        qDebug("Stopped after %d ticks.", total);
    }
};

// ── main.cpp ─────────────────────────────────────────────────────
#include <QCoreApplication>
#include <QTimer>
#include "ticker.h"
#include "display.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    Ticker  ticker(200);   // tick every 200 ms
    Display display;

    // New-style (type-safe, pointer-to-member) connection
    QObject::connect(&ticker, &Ticker::ticked,
                     &display, &Display::onTick);

    QObject::connect(&ticker, &Ticker::stopped,
                     &display, &Display::onStopped);

    // Lambda connection — no slot needed in the receiver class
    QObject::connect(&ticker, &Ticker::stopped,
                     [](int total) {
                         qDebug("Lambda: total=%d, exiting.", total);
                         QCoreApplication::quit();
                     });

    ticker.start();

    // Stop after 1 second
    QTimer::singleShot(1000, &ticker, &Ticker::stop);

    return app.exec();
}
```

### Old-Style vs New-Style Connections

```cpp
// ── Old style (string-based, resolved at runtime) ──────────────
connect(src, SIGNAL(valueChanged(int)), dst, SLOT(updateDisplay(int)));
//           ^^^^^ becomes "2valueChanged(int)"  ^^^^^ becomes "1updateDisplay(int)"
//           Typo? Runtime warning. No compile-time check.

// ── New style (pointer-to-member, resolved at compile time) ────
connect(src, &Source::valueChanged, dst, &Display::updateDisplay);
//           Typo? Compile error. Types must match.

// ── Lambda (no receiver object required) ───────────────────────
connect(src, &Source::valueChanged, [](int v) { qDebug() << v; });

// ── Functor with context (disconnects when context is destroyed) ─
connect(src, &Source::valueChanged, contextObj,
        [](int v) { /* runs in contextObj's thread */ });
```

---

## Properties and QML Bindings

### Q_PROPERTY in Depth

`Q_PROPERTY` declares a property that is visible to the meta-object system, QML, and tools like
Qt Designer. Each property can have a getter, setter, reset function, change notification signal,
and several flags.

```cpp
// person.h
#pragma once
#include <QObject>
#include <QString>

class Person : public QObject
{
    Q_OBJECT

    // Syntax:
    // Q_PROPERTY(Type name
    //            READ getter
    //            [WRITE setter]
    //            [RESET resetter]
    //            [NOTIFY notifySignal]
    //            [REVISION n]
    //            [DESIGNABLE bool]
    //            [SCRIPTABLE bool]
    //            [STORED bool]
    //            [CONSTANT]        // no WRITE, no NOTIFY
    //            [FINAL])          // no override in subclass

    Q_PROPERTY(QString name
               READ    name
               WRITE   setName
               NOTIFY  nameChanged
               FINAL)

    Q_PROPERTY(int age
               READ    age
               WRITE   setAge
               NOTIFY  ageChanged)

    // A computed, read-only, constant property
    Q_PROPERTY(QString displayName
               READ    displayName
               STORED  false)       // not serialised

    // Class-level metadata — accessible via QMetaObject::classInfo()
    Q_CLASSINFO("Author",  "Qt Team")
    Q_CLASSINFO("Version", "2.0")

public:
    explicit Person(const QString &name, int age, QObject *parent = nullptr);

    QString name() const       { return m_name; }
    int     age()  const       { return m_age;  }
    QString displayName() const { return m_name + " (age " + QString::number(m_age) + ")"; }

public slots:
    void setName(const QString &name)
    {
        if (m_name == name) return;      // guard against unnecessary notify
        m_name = name;
        emit nameChanged(m_name);
    }

    void setAge(int age)
    {
        if (m_age == age) return;
        m_age = age;
        emit ageChanged(m_age);
    }

signals:
    void nameChanged(const QString &name);
    void ageChanged(int age);

private:
    QString m_name;
    int     m_age;
};
```

### Dynamic Property Access

```cpp
// runtime_props.cpp
#include <QObject>
#include <QVariant>
#include <QMetaProperty>
#include <QDebug>

void demonstrateDynamicProperties()
{
    Person p("Alice", 30);

    // ── Read via QObject::property() ─────────────────────────────
    QVariant name = p.property("name");
    QVariant age  = p.property("age");
    qDebug() << name.toString() << age.toInt();  // Alice  30

    // ── Write via QObject::setProperty() ─────────────────────────
    p.setProperty("name", "Bob");
    p.setProperty("age",  25);

    // ── Dynamic (non-declared) properties ────────────────────────
    // setProperty() on an undeclared name creates a runtime property
    // stored in a QHash inside QObjectPrivate. Useful but untyped.
    p.setProperty("email", "bob@example.com");
    qDebug() << p.property("email").toString();   // bob@example.com

    // ── List all static properties ────────────────────────────────
    const QMetaObject *meta = p.metaObject();
    for (int i = 0; i < meta->propertyCount(); ++i) {
        QMetaProperty mp = meta->property(i);
        qDebug() << mp.name() << "=" << mp.read(&p);
    }

    // ── List dynamic properties ───────────────────────────────────
    for (const QByteArray &dynProp : p.dynamicPropertyNames())
        qDebug() << "[dynamic]" << dynProp << "=" << p.property(dynProp);
}
```

### Property System and QML

In QML, every Q_PROPERTY is automatically accessible as a binding target. The NOTIFY signal drives
QML's declarative binding engine — when the signal fires, all QML expressions that reference
the property are automatically re-evaluated.

```
  QML Binding Engine
  ──────────────────────────────────────────────────────────

  QML file:
    Text { text: person.displayName }   ← binding expression

                 ┌────────────────────────────────┐
                 │   QML binding engine            │
                 │                                 │
                 │  Evaluates: person.displayName  │
                 │       │                         │
                 │       ▼                         │
                 │  Reads QMetaProperty "name"     │
                 │  Reads QMetaProperty "age"      │
                 │       │                         │
                 │       │ subscribes to NOTIFY    │
                 │       ▼                         │
                 │  person::nameChanged ───────────┼──► re-evaluate binding
                 │  person::ageChanged  ───────────┼──► re-evaluate binding
                 └────────────────────────────────┘
```

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true
    width: 400; height: 200

    // 'person' is a C++ QObject registered via:
    //   engine.rootContext()->setContextProperty("person", &myPerson);

    Column {
        spacing: 10; padding: 20

        // This text automatically updates whenever name or age changes
        Text {
            text: person.displayName   // bound to Q_PROPERTY
            font.pixelSize: 18
        }

        // Two-way binding via TextField
        TextField {
            text: person.name          // reads via READ getter
            onTextChanged: person.name = text   // writes via WRITE setter,
                                                // which emits nameChanged,
                                                // which updates all other bindings
        }

        Slider {
            from: 0; to: 120
            value: person.age          // initial value from READ
            onValueChanged: person.age = value  // triggers WRITE + NOTIFY
        }
    }
}
```

---

## Dynamic Invocation and Reflection

### QMetaObject::invokeMethod

Calls a method by name at runtime — bypasses normal C++ dispatch. Essential for cross-thread
calls and plugin systems.

```cpp
#include <QMetaObject>
#include <QVariant>

// ── Synchronous (blocking) invocation ────────────────────────────
Counter counter;
int result = 0;

// Invoke "increment" slot with no arguments
QMetaObject::invokeMethod(&counter, "increment");

// Invoke "setCount" with an int argument
QMetaObject::invokeMethod(&counter, "setCount",
                          Q_ARG(int, 42));

// Invoke a method and capture the return value
QMetaObject::invokeMethod(&counter, "count",
                          Q_RETURN_ARG(int, result));
qDebug() << "count =" << result;

// ── Queued (cross-thread safe) ────────────────────────────────────
// Schedules the call to run in the target object's thread
QMetaObject::invokeMethod(&counter, "increment",
                          Qt::QueuedConnection);

// ── Blocking queued ───────────────────────────────────────────────
// Caller blocks until the call completes in the target thread
QMetaObject::invokeMethod(&counter, "count",
                          Qt::BlockingQueuedConnection,
                          Q_RETURN_ARG(int, result));
```

### Building a Generic Property Editor

This example demonstrates how QMetaObject enables fully generic UI generation — the kind of
thing Qt Designer, QML property editors, and serialisation frameworks do.

```cpp
// property_editor.cpp
#include <QObject>
#include <QMetaObject>
#include <QMetaProperty>
#include <QString>
#include <QVariantMap>

// Serialise any QObject to a map using introspection
QVariantMap serialize(const QObject *obj)
{
    QVariantMap result;
    const QMetaObject *meta = obj->metaObject();

    result["_class"] = meta->className();

    for (int i = 0; i < meta->propertyCount(); ++i) {
        QMetaProperty prop = meta->property(i);
        if (!prop.isReadable()) continue;
        if (!prop.isStored())   continue;   // skip STORED false

        result[prop.name()] = prop.read(obj);
    }
    return result;
}

// Deserialise a map back into a QObject
bool deserialize(QObject *obj, const QVariantMap &data)
{
    const QMetaObject *meta = obj->metaObject();

    for (auto it = data.cbegin(); it != data.cend(); ++it) {
        if (it.key().startsWith('_')) continue;   // skip _class etc.

        int idx = meta->indexOfProperty(it.key().toUtf8());
        if (idx < 0) continue;

        QMetaProperty prop = meta->property(idx);
        if (!prop.isWritable()) continue;

        if (!prop.write(obj, it.value())) {
            qWarning("Failed to write property '%s'", prop.name());
            return false;
        }
    }
    return true;
}

// Usage
void exampleUsage()
{
    Person alice("Alice", 30);

    QVariantMap data = serialize(&alice);
    // data == { "_class": "Person", "name": "Alice", "age": 30 }

    Person bob("", 0);
    deserialize(&bob, data);
    // bob.name() == "Alice", bob.age() == 30
}
```

### Class Hierarchy Inspection

```cpp
void printClassHierarchy(const QMetaObject *meta, int depth = 0)
{
    if (!meta) return;

    // Print from base class downward (recurse first, print after)
    printClassHierarchy(meta->superClass(), depth + 1);

    QString indent(depth * 4, ' ');
    qDebug().noquote() << indent + QString(meta->className());
}

// Example output for a QComboBox:
//
// QObject
//     QWidget
//         QFrame
//             QAbstractScrollArea    (not in this path)
//         QAbstractItemView         (not in this path)
//         QComboBox
```

---

## Advanced MOC Features

### Q_GADGET — Meta-Object Without QObject

For lightweight value types that need introspection (enums, properties) but do not need
signals/slots or QObject ownership semantics, use `Q_GADGET`.

```cpp
// color_info.h
#pragma once
#include <QMetaType>

class ColorInfo
{
    Q_GADGET  // <-- no QObject base required

    Q_PROPERTY(int red   READ red   CONSTANT)
    Q_PROPERTY(int green READ green CONSTANT)
    Q_PROPERTY(int blue  READ blue  CONSTANT)

public:
    // Q_ENUM registers the enum with the meta-type system
    enum class Channel { Red, Green, Blue, Alpha };
    Q_ENUM(Channel)

    ColorInfo() = default;
    ColorInfo(int r, int g, int b) : m_r(r), m_g(g), m_b(b) {}

    int red()   const { return m_r; }
    int green() const { return m_g; }
    int blue()  const { return m_b; }

    // Q_INVOKABLE works on gadgets too
    Q_INVOKABLE QString toHex() const
    {
        return QString("#%1%2%3")
            .arg(m_r, 2, 16, QChar('0'))
            .arg(m_g, 2, 16, QChar('0'))
            .arg(m_b, 2, 16, QChar('0'))
            .toUpper();
    }

private:
    int m_r = 0, m_g = 0, m_b = 0;
};

// Register so it can be stored in QVariant
Q_DECLARE_METATYPE(ColorInfo)
```

```cpp
// Using Q_GADGET introspection
void gadgetDemo()
{
    ColorInfo ci(255, 128, 0);

    const QMetaObject &meta = ColorInfo::staticMetaObject;

    // Enum introspection
    int enumIdx = meta.indexOfEnumerator("Channel");
    QMetaEnum me = meta.enumerator(enumIdx);
    qDebug() << me.valueToKey(static_cast<int>(ColorInfo::Channel::Red));
    // Output: "Red"
    qDebug() << me.keyToValue("Green");
    // Output: 1

    // Method invocation on a gadget (use pointer, not QObject::invokeMethod)
    int methodIdx = meta.indexOfMethod("toHex()");
    QMetaMethod mm = meta.method(methodIdx);
    QString result;
    mm.invokeOnGadget(&ci, Q_RETURN_ARG(QString, result));
    qDebug() << result;  // "#FF8000"
}
```

### Q_ENUM and Q_FLAG

```cpp
class Network : public QObject
{
    Q_OBJECT
public:
    // Q_ENUM: integer ↔ string conversion, QML-accessible
    enum Protocol { HTTP, HTTPS, FTP, WebSocket };
    Q_ENUM(Protocol)

    // Q_FLAG: bitfield enum (use Q_DECLARE_FLAGS + Q_FLAG)
    enum Permission { Read = 0x01, Write = 0x02, Execute = 0x04 };
    Q_DECLARE_FLAGS(Permissions, Permission)
    Q_FLAG(Permissions)
};
Q_DECLARE_OPERATORS_FOR_FLAGS(Network::Permissions)

void enumDemo()
{
    // String ↔ integer conversion without hand-written switch statements
    QMetaEnum me = QMetaEnum::fromType<Network::Protocol>();
    qDebug() << me.valueToKey(Network::HTTPS);   // "HTTPS"
    qDebug() << me.keyToValue("FTP");            // 2

    // Store enum in QVariant — works because of Q_ENUM registration
    QVariant v = QVariant::fromValue(Network::WebSocket);
    qDebug() << v.value<Network::Protocol>();    // Network::WebSocket
}
```

### Q_CLASSINFO — Key/Value Metadata

```cpp
class ApiEndpoint : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("url",     "https://api.example.com/v2")
    Q_CLASSINFO("version", "2.1.0")
    Q_CLASSINFO("author",  "Platform Team")

    // ...
};

void classInfoDemo()
{
    ApiEndpoint ep;
    const QMetaObject *meta = ep.metaObject();

    for (int i = 0; i < meta->classInfoCount(); ++i) {
        QMetaClassInfo ci = meta->classInfo(i);
        qDebug() << ci.name() << ":" << ci.value();
    }
    // url     : https://api.example.com/v2
    // version : 2.1.0
    // author  : Platform Team
}
```

### MOC Limitations and Workarounds

```
  ┌──────────────────────────────────────────────────────────────┐
  │              Common MOC Limitations                          │
  │                                                              │
  │  ✗  Q_OBJECT inside function bodies → linker errors         │
  │     Workaround: Move class to header or separate .cpp        │
  │                                                              │
  │  ✗  Templates with Q_OBJECT                                  │
  │     Workaround: Use Q_GADGET (no signals/slots needed)       │
  │              or explicitly instantiate & use Q_OBJECT macro  │
  │              via a non-template wrapper                       │
  │                                                              │
  │  ✗  Multiple inheritance with two QObject bases              │
  │     (Qt prohibits diamond QObject inheritance)               │
  │     Workaround: Use interfaces (pure virtual non-QObject)    │
  │                                                              │
  │  ✗  Q_OBJECT in anonymous namespaces                         │
  │     Workaround: Use named namespace                          │
  │                                                              │
  │  ✗  Preprocessor conditionals around signal/slot declarations│
  │     (MOC doesn't fully evaluate #if blocks)                  │
  │     Workaround: Keep signal/slot decls unconditional         │
  └──────────────────────────────────────────────────────────────┘
```

```cpp
// Correct template + Q_OBJECT pattern
// (non-template base holds Q_OBJECT; template derives from it)

class DataSourceBase : public QObject
{
    Q_OBJECT
signals:
    void dataAvailable(const QByteArray &data);
};

template<typename T>
class DataSource : public DataSourceBase
{
    // No Q_OBJECT here — signals/slots live in the non-template base
public:
    void provide(const T &item) {
        QByteArray ba;
        QDataStream ds(&ba, QIODevice::WriteOnly);
        ds << item;
        emit dataAvailable(ba);
    }
};
```

---

## Summary

```
  ┌────────────────────────────────────────────────────────────────┐
  │           Qt Meta-Object System — At a Glance                 │
  │                                                                │
  │  COMPILE TIME                     RUNTIME                     │
  │  ─────────────────────────────    ──────────────────────────  │
  │                                                                │
  │  Your .h with Q_OBJECT            QMetaObject (static data)   │
  │         │                                │                     │
  │         ▼                                ▼                     │
  │  MOC reads annotations     ┌─── introspection ─────────────┐  │
  │         │                  │    className()                 │  │
  │         ▼                  │    method(i), property(i)      │  │
  │  moc_*.cpp generated       │    enumerator(i)               │  │
  │    • string table          └───────────────────────────────┘  │
  │    • integer data array                                        │
  │    • staticMetaObject      ┌─── signals/slots ─────────────┐  │
  │    • signal bodies         │    connect() stores records    │  │
  │    • qt_metacall()         │    emit calls activate()       │  │
  │    • qt_metacast()         │    direct or queued dispatch   │  │
  │         │                  └───────────────────────────────┘  │
  │         ▼                                                      │
  │  Compiled + linked         ┌─── properties ────────────────┐  │
  │  into your binary          │    Q_PROPERTY → read/write     │  │
  │                            │    QML binding via NOTIFY      │  │
  │                            │    dynamic setProperty()       │  │
  │                            └───────────────────────────────┘  │
  │                                                                │
  │                            ┌─── reflection ────────────────┐  │
  │                            │    invokeMethod() by name      │  │
  │                            │    serialize/deserialize       │  │
  │                            │    plugin/scripting systems    │  │
  │                            └───────────────────────────────┘  │
  └────────────────────────────────────────────────────────────────┘
```

### Key Takeaways

**MOC is a code generator, not a preprocessor.** It reads your annotated headers and writes plain
C++ (`moc_*.cpp`) that the normal compiler then compiles. Nothing unusual happens at link time —
the generated object file is linked like any other.

**Q_OBJECT injects declarations; MOC provides their definitions.** The macro declares virtual
methods (`metaObject()`, `qt_metacall()`, `qt_metacast()`) and MOC writes their bodies. Forgetting
Q_OBJECT leaves those virtual slots missing from the vtable, causing linker errors such as
*"undefined reference to vtable for ClassName"*.

**QMetaObject is a static, immutable descriptor.** It lives in the binary's data segment and
contains offsets into a string table plus integer arrays encoding method signatures, property
descriptors, and enum values. It is efficient to traverse at runtime.

**Signals are regular C++ methods written by MOC.** The `emit` keyword is defined as nothing
(`#define emit`). Emitting a signal is simply calling a method whose body calls
`QMetaObject::activate()`, which iterates the connection list and dispatches to each connected slot.

**Properties link C++ logic to QML declarative bindings.** The `NOTIFY` signal is the key —
the QML engine subscribes to it, and any binding that reads the property is automatically
re-evaluated when the signal fires.

**Introspection enables generic programming.** Serialisation, UI generation, scripting bridges, and
plugin systems can all iterate `QMetaObject` without knowing the concrete type at compile time.

| Feature | Macro / API | Generated / Runtime |
|---------|-------------|---------------------|
| Enable meta-object system | `Q_OBJECT` | `staticMetaObject`, vtable entries |
| Declare property | `Q_PROPERTY` | `qt_metacall` read/write cases |
| Register enum | `Q_ENUM` / `Q_FLAG` | Enumerator tables in `QMetaObject` |
| Lightweight gadget | `Q_GADGET` | Same as Q_OBJECT but no QObject base |
| Annotate class | `Q_CLASSINFO` | ClassInfo table |
| Runtime call by name | `QMetaObject::invokeMethod` | Dispatches via `qt_metacall` |
| Cross-thread call | `Qt::QueuedConnection` | Posts `QMetaCallEvent` to event loop |
| QML binding | `Q_PROPERTY` + `NOTIFY` | QML engine subscribes to NOTIFY signal |