# 01. Qt Object Model & QObject

- **Qt Object Model** — the table of what moc, `QMetaObject`, signals/slots, and dynamic properties each solve, with an ASCII architecture diagram
- **QObject internals** — annotated minimal subclass showing all the moving parts (`Q_OBJECT`, `Q_PROPERTY`, `explicit` constructor pattern, `parent` forwarding)
- **Parent-child ownership** — destruction order diagrams, re-parenting with `setParent()`, and a fully annotated code example with expected output
- **Object trees** — ASCII tree of a typical dialog, plus the do/don't rules for heap vs stack allocation and the `unique_ptr` double-delete trap
- **Meta-Object System** — the `moc` pipeline diagram, plus a runtime introspection example enumerating all methods, signals, and properties of any `QObject`
- **Introspection** — `findChild`, `qobject_cast` vs `dynamic_cast` vs `inherits()`, and dynamic properties
- **Restrictions** — no copy semantics, `Q_OBJECT` in every subclass, thread affinity, and destructor ordering edge cases
- **Practical examples** — full app object tree with `printTree()`, a `TemperatureMonitor` with signals/timer ownership, and a generic `dumpObject()` introspector
- **Visual lifecycle reference** — stack vs heap tree diagrams and a parent-child rules table
- **Summary table** — all 10 key concepts condensed with their essential takeaways

> **Topic:** Understanding QObject internals — parent-child ownership, object trees,
> memory management, and why virtually every Qt class inherits from QObject.

---

## Table of Contents

1. [Introduction](#introduction)
2. [The Qt Object Model](#the-qt-object-model)
3. [QObject: The Root of Everything](#qobject-the-root-of-everything)
4. [Parent-Child Ownership](#parent-child-ownership)
5. [Object Trees and Memory Management](#object-trees-and-memory-management)
6. [The Meta-Object System](#the-meta-object-system)
7. [Object Identity and Introspection](#object-identity-and-introspection)
8. [QObject Restrictions and Rules](#qobject-restrictions-and-rules)
9. [Practical Code Examples](#practical-code-examples)
10. [Summary](#summary)

---

## Introduction

Qt is not just a GUI toolkit — it is a complete application framework built on a powerful,
custom **object model** that extends standard C++ with features that the language itself does
not natively provide: runtime type introspection, a dynamic property system, a signal/slot
communication mechanism, and automatic memory management through ownership trees.

The foundation of this entire ecosystem is a single class: **`QObject`**.

Almost every non-trivial Qt class — widgets, timers, network sockets, threads, database
drivers — inherits from `QObject`. Understanding why and how `QObject` works unlocks a deep
understanding of Qt as a whole.

---

## The Qt Object Model

Standard C++ provides a strong static type system. What it lacks is:

- Runtime type information beyond basic `typeid` / `dynamic_cast`
- A first-class event/callback mechanism without boilerplate
- Dynamic properties attachable to any object at runtime
- Hierarchical ownership and automatic cleanup semantics

Qt solves all of these by augmenting C++ with its own **object model**, implemented via:

| Mechanism | Purpose |
|---|---|
| `QObject` base class | Root of the Qt class hierarchy |
| `Q_OBJECT` macro | Triggers meta-object code generation |
| `moc` (Meta-Object Compiler) | Generates `QMetaObject` data at build time |
| Parent-child trees | Hierarchical memory ownership |
| Signals & Slots | Type-safe, loosely coupled communication |
| Dynamic properties | Runtime key-value pairs on any `QObject` |

```
  ┌──────────────────────────────────────────────────────────────┐
  │                     Qt Object Model                          │
  │                                                              │
  │   C++ Object           +  Meta-Object System                 │
  │  ┌──────────────┐         ┌──────────────────────────┐       │
  │  │  Data Members│         │  QMetaObject             │       │
  │  │  Methods     │   MOC   │  ├── className()         │       │
  │  │  Q_OBJECT ───┼────────►│  ├── signals / slots     │       │
  │  │  signals:    │         │  ├── properties          │       │
  │  │  slots:      │         │  └── enumerators         │       │
  │  └──────────────┘         └──────────────────────────┘       │
  └──────────────────────────────────────────────────────────────┘
```

---

## QObject: The Root of Everything

`QObject` is declared in `<QObject>` and is the base class from which all Qt objects
are derived. It provides:

- **Identity** — every `QObject` has an `objectName` string property
- **Parentage** — a pointer to an optional parent `QObject`
- **Children** — a list of child `QObject` pointers
- **Meta-object** — access to runtime type and reflection data
- **Event handling** — `event()` virtual method
- **Signal/slot plumbing** — `connect()`, `disconnect()`, `emit`
- **Dynamic properties** — `setProperty()`, `property()`
- **Thread affinity** — `thread()`, `moveToThread()`

### Minimal QObject subclass

```cpp
#include <QObject>
#include <QDebug>

// Every class that wants Qt features must:
//  1. Inherit (directly or indirectly) from QObject
//  2. Place Q_OBJECT macro in the private section
//  3. Be processed by moc (done automatically by qmake/CMake)

class Sensor : public QObject
{
    Q_OBJECT                          // Enables moc code generation

    // Declare a Qt property (readable, writable, notifiable)
    Q_PROPERTY(double value READ value WRITE setValue NOTIFY valueChanged)

public:
    // Constructor always takes an optional QObject* parent
    explicit Sensor(QObject *parent = nullptr)
        : QObject(parent)             // MUST forward parent to QObject
        , m_value(0.0)
    {
        setObjectName("Sensor");      // Human-readable name for debugging
    }

    double value() const { return m_value; }

public slots:
    void setValue(double v) {
        if (qFuzzyCompare(m_value, v)) return;
        m_value = v;
        emit valueChanged(m_value);   // emit is just a no-op macro (expands to nothing)
    }

signals:
    void valueChanged(double newValue);

private:
    double m_value;
};
```

> **Rule of thumb:** If a class needs signals, slots, properties, or participates
> in the parent-child ownership model, it must inherit `QObject` and include `Q_OBJECT`.

---

## Parent-Child Ownership

The most immediately practical aspect of `QObject` is its **ownership model**.

When a `QObject` is created with a parent:

1. It is added to the parent's **children list**.
2. When the **parent is destroyed**, it automatically deletes all its children.
3. When a **child is destroyed first**, it removes itself from the parent's children list —
   no dangling pointer is left behind.

This gives Qt a deterministic, tree-based memory model that is both safe and predictable.

```
  Parent Destroyed First          Child Destroyed First
  ─────────────────────           ─────────────────────
  ~Parent()                       ~Child()
    │                               │
    ├─ delete child1  ◄── auto      └─ removes self from
    ├─ delete child2                   parent->d->children
    └─ delete child3                   (no dangling ptr)
```

### Code example: ownership in action

```cpp
#include <QObject>
#include <QDebug>

class Node : public QObject
{
    Q_OBJECT
public:
    explicit Node(const QString &name, QObject *parent = nullptr)
        : QObject(parent)
    {
        setObjectName(name);
        qDebug() << "Created:" << objectName();
    }

    ~Node() override {
        qDebug() << "Destroyed:" << objectName();
    }
};

void demonstrateOwnership()
{
    // root lives on the stack — all children will be auto-deleted when
    // root goes out of scope (RAII-like, without smart pointers)
    Node root("root");

    Node *childA = new Node("childA", &root);   // parent = &root
    Node *childB = new Node("childB", &root);

    // grandchildren of root, direct children of childA
    Node *gc1 = new Node("grandchild1", childA);
    Node *gc2 = new Node("grandchild2", childA);

    // We can also re-parent a child at runtime:
    gc2->setParent(childB);   // gc2 moves from childA to childB

    // Inspect the tree
    qDebug() << "\nChildren of root:";
    for (QObject *ch : root.children())
        qDebug() << " " << ch->objectName();

    // --- root goes out of scope here ---
    // Destruction order: root → childA → gc1 → childB → gc2
    // (~Node runs first for root; then ~QObject deletes children in the order they
    //  appear in the parent's children list, i.e. creation/parenting order, depth-first)
}

/* Output (qDebug() actually wraps QString values in double quotes and pads
   with spaces; shown here unquoted for readability):
   Created: root
   Created: childA
   Created: childB
   Created: grandchild1
   Created: grandchild2

   Children of root:
     childA
     childB

   Destroyed: root
   Destroyed: childA
   Destroyed: grandchild1
   Destroyed: childB
   Destroyed: grandchild2
*/
```

---

## Object Trees and Memory Management

Qt's parent-child system forms a **tree structure** in memory. This is the primary memory
management strategy for heap-allocated `QObject` instances in Qt applications.

```
  Object Tree Example — A Simple Dialog
  ══════════════════════════════════════

  QDialog  "mainDialog"
  │
  ├── QVBoxLayout  "mainLayout"
  │     │
  │     ├── QLabel       "titleLabel"
  │     ├── QLineEdit    "inputField"
  │     └── QHBoxLayout  "buttonLayout"
  │           │
  │           ├── QPushButton  "okButton"
  │           └── QPushButton  "cancelButton"
  │
  └── QStatusBar  "statusBar"

  When mainDialog.close() + destroy:
  └── All descendants auto-deleted (depth-first, children in list order)
```

> **Note:** The diagram shows the *logical* layout structure. In terms of QObject
> parentage, widgets added to a layout become children of the widget that owns the
> layout (here `mainDialog`), not of the layout object itself.

### Building the tree in code

```cpp
#include <QDialog>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

QDialog* buildDialog(QWidget *parent = nullptr)
{
    // QDialog is the root; passing parent makes *it* a child of something else
    auto *dialog = new QDialog(parent);
    dialog->setObjectName("mainDialog");

    // Layouts and widgets: all parented → all freed when dialog is freed
    auto *mainLayout = new QVBoxLayout(dialog);   // parent = dialog

    auto *label    = new QLabel("Enter name:", dialog);
    auto *input    = new QLineEdit(dialog);
    input->setObjectName("inputField");

    auto *btnLayout = new QHBoxLayout;            // no parent yet
    auto *okBtn     = new QPushButton("OK",     dialog);
    auto *cancelBtn = new QPushButton("Cancel", dialog);

    btnLayout->addWidget(okBtn);
    btnLayout->addWidget(cancelBtn);

    mainLayout->addWidget(label);
    mainLayout->addWidget(input);
    mainLayout->addLayout(btnLayout);

    // When dialog is deleted (e.g. it closes and has Qt::WA_DeleteOnClose),
    // label, input, okBtn, cancelBtn are all deleted automatically.

    return dialog;
}
```

### Heap vs Stack allocation rules

```cpp
// ✅ CORRECT — parent takes ownership, safe to heap-allocate
QPushButton *btn = new QPushButton("Click", parentWidget);

// ✅ CORRECT — stack-allocated root; all children freed when root goes out of scope
QObject root;
QObject *child = new QObject(&root);   // freed with root

// ⚠️  CAREFUL — no parent, must be manually deleted or placed in smart pointer
QObject *orphan = new QObject();       // YOU are responsible for delete orphan

// ❌ WRONG — two owners: if the parent is destroyed first it deletes the child, then the
//    unique_ptr deletes it again (double delete)
auto child2 = std::make_unique<QObject>(&root);  // Do NOT do this with a parent

// ✅ CORRECT way to use smart pointers with QObject (only for root/parentless objects)
auto topLevel = std::make_unique<QWidget>();      // No parent → smart pointer is fine
```

---

## The Meta-Object System

The `Q_OBJECT` macro triggers `moc` to generate a **`QMetaObject`** for the class.
This static object contains complete type metadata used at runtime.

```
  moc processing pipeline
  ════════════════════════

  myclass.h                         myclass.cpp
  ┌──────────────────┐              ┌──────────────────┐
  │ class MyClass    │    moc       │ #include         │
  │ {                │──────────►   │ moc_myclass.cpp  │
  │   Q_OBJECT       │  generates   │                  │
  │   signals: ...   │              │ QMetaObject data │
  │   slots: ...     │              │ qt_static_       │
  │ };               │              │ metacall()       │
  └──────────────────┘              └──────────────────┘
           │                                 │
           └──────── compiled together ──────┘
                     into your binary
```

### Accessing meta-object data at runtime

```cpp
#include <QObject>
#include <QMetaObject>
#include <QMetaMethod>
#include <QDebug>

class Engine : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int rpm READ rpm WRITE setRpm NOTIFY rpmChanged)
    Q_CLASSINFO("version", "2.1")

public:
    explicit Engine(QObject *parent = nullptr) : QObject(parent), m_rpm(0) {}

    int rpm() const { return m_rpm; }

public slots:
    void setRpm(int r) {
        if (m_rpm != r) { m_rpm = r; emit rpmChanged(m_rpm); }
    }
    void start()  { qDebug() << "Engine started"; }
    void stop()   { qDebug() << "Engine stopped"; }

signals:
    void rpmChanged(int newRpm);

private:
    int m_rpm;
};

void inspectMetaObject(QObject *obj)
{
    const QMetaObject *meta = obj->metaObject();

    qDebug() << "Class name  :" << meta->className();
    qDebug() << "Super class :" << meta->superClass()->className();

    // Class info
    for (int i = 0; i < meta->classInfoCount(); ++i) {
        QMetaClassInfo ci = meta->classInfo(i);
        qDebug() << "ClassInfo   :" << ci.name() << "=" << ci.value();
    }

    // Enumerate all methods (signals + slots + invokables)
    qDebug() << "\nMethods:";
    for (int i = meta->methodOffset(); i < meta->methodCount(); ++i) {
        QMetaMethod m = meta->method(i);
        const char *type = (m.methodType() == QMetaMethod::Signal) ? "SIGNAL" :
                           (m.methodType() == QMetaMethod::Slot)   ? "SLOT"   : "METHOD";
        qDebug() << " " << type << m.methodSignature();
    }

    // Enumerate properties
    qDebug() << "\nProperties:";
    for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i) {
        QMetaProperty p = meta->property(i);
        qDebug() << " " << p.name() << ":" << p.typeName()
                 << "readable=" << p.isReadable()
                 << "writable=" << p.isWritable();
    }
}

/* Example output for Engine:
   Class name  : Engine
   Super class : QObject
   ClassInfo   : version = 2.1

   Methods:
     SIGNAL "rpmChanged(int)"
     SLOT "setRpm(int)"
     SLOT "start()"
     SLOT "stop()"

   Properties:
     rpm : int  readable=true  writable=true
*/
```

---

## Object Identity and Introspection

`QObject` provides several mechanisms to identify and query objects at runtime.

### objectName and findChild

```cpp
#include <QObject>
#include <QDebug>

void findObjects()
{
    QObject root;
    root.setObjectName("root");

    auto *sensorA = new QObject(&root);
    sensorA->setObjectName("temperatureSensor");

    auto *sensorB = new QObject(&root);
    sensorB->setObjectName("pressureSensor");

    auto *nested = new QObject(sensorA);
    nested->setObjectName("temperatureSensor");   // same name, different depth

    // Find first child with name (searches entire subtree by default)
    QObject *found = root.findChild<QObject*>("temperatureSensor");
    qDebug() << "Found:" << found->objectName()
             << "parent:" << found->parent()->objectName();

    // Find all children matching name
    QList<QObject*> all = root.findChildren<QObject*>("temperatureSensor");
    qDebug() << "All with that name:" << all.size();  // → 2

    // Find all children of a specific type (empty name = all of that type)
    QList<QObject*> everyone = root.findChildren<QObject*>();
    qDebug() << "Total descendants:" << everyone.size();   // → 3
}
```

### Dynamic runtime type checking

```cpp
#include <QObject>
#include <QPushButton>
#include <QLabel>

void typeCheck(QObject *obj)
{
    // Qt-style: qobject_cast (preferred — uses Qt meta-object, no RTTI needed)
    if (auto *btn = qobject_cast<QPushButton*>(obj)) {
        qDebug() << "It's a QPushButton:" << btn->text();
    }

    // C++-style: dynamic_cast (works but requires RTTI; Qt builds can disable it)
    if (auto *lbl = dynamic_cast<QLabel*>(obj)) {
        qDebug() << "It's a QLabel:" << lbl->text();
    }

    // Meta-object check: inherits()
    if (obj->inherits("QAbstractButton")) {
        qDebug() << "Inherits QAbstractButton";
    }

    // className at runtime
    qDebug() << "Actual class:" << obj->metaObject()->className();
}
```

### Dynamic properties (runtime key-value store)

```cpp
#include <QObject>
#include <QVariant>
#include <QDebug>

void dynamicProperties()
{
    QObject obj;

    // Set any property dynamically — no class change or recompile needed
    obj.setProperty("serialNumber", "SN-20240101-42");
    obj.setProperty("calibrated",   true);
    obj.setProperty("maxVoltage",   3.3);

    // Read back
    qDebug() << obj.property("serialNumber").toString();  // "SN-20240101-42"
    qDebug() << obj.property("calibrated").toBool();      // true

    // List all dynamic property names
    for (const QByteArray &name : obj.dynamicPropertyNames())
        qDebug() << name << "=" << obj.property(name);

    // Undefined property returns invalid QVariant
    QVariant v = obj.property("nonexistent");
    qDebug() << v.isValid();   // false
}
```

---

## QObject Restrictions and Rules

`QObject` imposes several important constraints that every Qt developer must know.

### 1. No copy constructor or copy assignment

```cpp
// QObject disables copy semantics intentionally:
//   Q_DISABLE_COPY(QObject) is called in QObject's declaration

QObject a;
// QObject b = a;   ❌ Compile error — copying QObject is forbidden
// QObject c(a);    ❌ Compile error

// Rationale: copying a QObject would require duplicating:
//   - Its identity (objectName, pointer)
//   - Its signal/slot connections
//   - Its parent/child tree position
// None of these have meaningful copy semantics.

// Solution: use pointers or references
QObject *ptr = &a;   // ✅ Fine — pointer, not a copy
```

### 2. Q_OBJECT must be in every leaf class that uses Qt features

```cpp
class Base : public QObject
{
    Q_OBJECT      // ✅ Required even in base
public:
    explicit Base(QObject *p = nullptr) : QObject(p) {}
signals:
    void baseSignal();
};

class Derived : public Base
{
    Q_OBJECT      // ✅ Required again in derived — each class needs its own meta-object
public:
    explicit Derived(QObject *p = nullptr) : Base(p) {}
signals:
    void derivedSignal();
};

// If you omit Q_OBJECT in Derived:
//   - Derived's own signals won't work
//   - qobject_cast<Derived*> will fail
//   - metaObject() will return Base's meta-object
```

### 3. Thread affinity: a QObject belongs to the thread it was created in

```cpp
// A QObject lives in the thread that created it. It is not thread-safe to use it
// (timers, signals/slots, events) from another thread unless you move it first.
// Thread affinity can be changed with moveToThread() (only from the object's current thread,
// and only for objects without a parent).

// ❌ WRONG — object created in the main thread, then used directly from a worker thread
QTimer *timer = new QTimer();               // lives in the main thread
std::thread t([timer](){ timer->start(100); });   // starting a timer from another thread: undefined/warns

// ✅ CORRECT
QTimer *timer2 = new QTimer();              // created in main thread
timer2->moveToThread(&workerThread);        // then moved explicitly
// (a parent and its children must always live in the same thread)
```

### 4. Destructor ordering with parent-child

```cpp
void orderingPitfall()
{
    QObject parent;
    QObject child(&parent);

    // child goes out of scope FIRST:
    //   child destructor calls ~QObject() which un-registers from parent.
    //   Then parent destructor runs — tries to delete child again?  NO.
    //   QObject's destructor removes 'this' from parent's children list first.
    //   So by the time parent tries to delete its children, the list is already empty.
    //   ✅ Safe — no double deletion.
}

void heapPitfall()
{
    QObject *parent = new QObject();
    QObject *child  = new QObject(parent);

    delete child;    // ✅ Safe: child removes itself from parent first
    delete parent;   // ✅ Safe: parent's children list is now empty
}
```

---

## Practical Code Examples

### Example 1: Application object tree

```cpp
// main.cpp — demonstrating the full object tree of a small app

#include <QApplication>
#include <QMainWindow>
#include <QWidget>
#include <QVBoxLayout>
#include <QPushButton>
#include <QLabel>
#include <QTimer>
#include <QDebug>

// Utility: print the QObject tree rooted at 'obj'
void printTree(QObject *obj, int depth = 0)
{
    QString indent(depth * 2, ' ');
    qDebug().noquote()
        << indent
        << obj->metaObject()->className()
        << (obj->objectName().isEmpty() ? "" : ("  [" + obj->objectName() + "]"));

    for (QObject *child : obj->children())
        printTree(child, depth + 1);
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // Build an object tree
    QMainWindow window;
    window.setObjectName("mainWindow");

    auto *central = new QWidget(&window);
    central->setObjectName("centralWidget");
    window.setCentralWidget(central);

    auto *layout = new QVBoxLayout(central);

    auto *label  = new QLabel("Hello Qt", central);
    label->setObjectName("greeting");

    auto *button = new QPushButton("Quit", central);
    button->setObjectName("quitButton");

    layout->addWidget(label);
    layout->addWidget(button);

    // Timer is a child of window → freed when window is freed
    auto *timer = new QTimer(&window);
    timer->setObjectName("refreshTimer");
    timer->setInterval(1000);

    QObject::connect(button, &QPushButton::clicked, &app, &QApplication::quit);

    window.show();

    qDebug() << "\n=== Object Tree ===";
    printTree(&window);

    return app.exec();

    // When main() returns:
    //   window (stack) destructs → deletes central, timer
    //   central destructs       → deletes label, button, layout
    //   All memory freed. No leaks.
}

/*
  === Object Tree ===
  QMainWindow  [mainWindow]
    QWidget  [centralWidget]
      QVBoxLayout
        QLabel  [greeting]
        QPushButton  [quitButton]
    QTimer  [refreshTimer]
    ...  (Qt internal children)
*/
```

### Example 2: Signals & slots with ownership

```cpp
// temperature_monitor.h
#pragma once
#include <QObject>
#include <QTimer>

class TemperatureMonitor : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double temperature READ temperature NOTIFY temperatureChanged)

public:
    explicit TemperatureMonitor(QObject *parent = nullptr);
    double temperature() const { return m_temp; }

public slots:
    void startMonitoring(int intervalMs = 1000);
    void stopMonitoring();

signals:
    void temperatureChanged(double newTemp);
    void overTemperature(double temp);

private slots:
    void onTimerTick();

private:
    double  m_temp   = 20.0;
    QTimer *m_timer;           // child of this; freed automatically
};

// temperature_monitor.cpp
#include "temperature_monitor.h"
#include <QRandomGenerator>
#include <QDebug>

TemperatureMonitor::TemperatureMonitor(QObject *parent)
    : QObject(parent)
    // QTimer is created as a child → freed when TemperatureMonitor is freed
    , m_timer(new QTimer(this))
{
    connect(m_timer, &QTimer::timeout,
            this,    &TemperatureMonitor::onTimerTick);
}

void TemperatureMonitor::startMonitoring(int intervalMs)
{
    m_timer->start(intervalMs);
    qDebug() << "Monitoring started at interval" << intervalMs << "ms";
}

void TemperatureMonitor::stopMonitoring()
{
    m_timer->stop();
    qDebug() << "Monitoring stopped";
}

void TemperatureMonitor::onTimerTick()
{
    // Simulate temperature reading
    m_temp += QRandomGenerator::global()->generateDouble() * 4.0 - 2.0;   // -2.0 .. +2.0
    emit temperatureChanged(m_temp);

    if (m_temp > 80.0)
        emit overTemperature(m_temp);
}
```

### Example 3: QObject without Q_OBJECT — when it is acceptable

```cpp
// Sometimes you just need ownership/parenting without signals/slots.
// You can inherit QObject and omit Q_OBJECT if you don't need the meta-object features.
// But it is generally considered better practice to always include Q_OBJECT.

#include <QHash>
#include <QObject>

class ConfigHolder : public QObject
{
    // No Q_OBJECT — this class only needs parent-child ownership.
    // Trade-off: no signals/slots, no qobject_cast, no declared Q_PROPERTYs (metaObject() reports QObject).
public:
    explicit ConfigHolder(QObject *parent = nullptr)
        : QObject(parent) {}

    void load(const QString &path) { /* ... */ }
    QString value(const QString &key) const { return m_data.value(key); }
    void setValue(const QString &k, const QString &v) { m_data[k] = v; }

private:
    QHash<QString, QString> m_data;
};
```

### Example 4: Introspecting an unknown QObject

```cpp
#include <QObject>
#include <QMetaObject>
#include <QMetaProperty>
#include <QMetaMethod>
#include <QDebug>

// Generic function usable on ANY QObject subclass
void dumpObject(const QObject *obj)
{
    if (!obj) { qWarning() << "null object"; return; }

    const QMetaObject *m = obj->metaObject();

    qDebug() << "━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━━";
    qDebug() << "Class   :" << m->className();
    qDebug() << "Name    :" << obj->objectName();
    qDebug() << "Thread  :" << obj->thread();
    qDebug() << "Parent  :" << (obj->parent() ? obj->parent()->objectName() : "(none)");
    qDebug() << "Children:" << obj->children().size();

    qDebug() << "\n-- Properties --";
    for (int i = 0; i < m->propertyCount(); ++i) {
        QMetaProperty p = m->property(i);
        qDebug() << QString(" %1 [%2] = %3")
                        .arg(p.name())
                        .arg(p.typeName())
                        .arg(p.read(obj).toString());
    }

    qDebug() << "\n-- Slots --";
    for (int i = m->methodOffset(); i < m->methodCount(); ++i) {
        QMetaMethod mm = m->method(i);
        if (mm.methodType() == QMetaMethod::Slot)
            qDebug() << " " << mm.methodSignature();
    }

    qDebug() << "\n-- Signals --";
    for (int i = m->methodOffset(); i < m->methodCount(); ++i) {
        QMetaMethod mm = m->method(i);
        if (mm.methodType() == QMetaMethod::Signal)
            qDebug() << " " << mm.methodSignature();
    }

    // Dynamic properties (set via setProperty(), not declared in class)
    const QList<QByteArray> dynProps = obj->dynamicPropertyNames();
    if (!dynProps.isEmpty()) {
        qDebug() << "\n-- Dynamic Properties --";
        for (const QByteArray &name : dynProps)
            qDebug() << " " << name << "=" << obj->property(name);
    }
}
```

---

## Visual Reference: Memory Lifecycle

```
  QObject Lifecycle
  ══════════════════════════════════════════════════════════════

  Stack-rooted tree                 Heap-rooted tree
  ─────────────────                 ────────────────
  {                                 QObject *root = new QObject;
    QObject root;    ← root          │
    new QObject(&root);  ← C1        ├── new QObject(root);  ← C1
    new QObject(&root);  ← C2        └── new QObject(root);  ← C2
    new QObject(C1);     ← GC1
  }  ← root out of scope            delete root;  ← manual delete required
     → ~root() → delete C1
               → delete GC1          → ~root() → delete C1 → delete GC1 → delete C2
               → delete C2

  QObject Destruction Detail
  ──────────────────────────
  ~QObject()
    1. Emit destroyed(QObject*) signal
    2. Disconnect all signal/slot connections
    3. Delete all children (in list order, i.e. insertion/parenting order)
    4. Remove self from parent's children list
    5. Free internal d-pointer data
```

```
  Parent-Child Rules at a Glance
  ══════════════════════════════

  new Child(parent)          ─► parent owns child; child deleted with parent
  child->setParent(nullptr)  ─► child becomes orphan (you own it now)
  child->setParent(other)    ─► transfers ownership to 'other'
  delete child               ─► fine at any time; auto-unregisters from parent
  delete parent              ─► deletes all remaining children automatically

  ┌──────────────┬────────────────────────────────────────────────┐
  │ Scenario     │ Result                                         │
  ├──────────────┼────────────────────────────────────────────────┤
  │ Stack child, │ Child dtor removes self from parent.           │
  │ heap parent  │ Parent dtor skips already-gone child. ✅       │
  ├──────────────┼────────────────────────────────────────────────┤
  │ Heap child,  │ Parent dtor deletes child. ✅                  │
  │ heap parent  │                                                │
  ├──────────────┼────────────────────────────────────────────────┤
  │ unique_ptr + │ Two owners; if the parent dies first both try  │
  │ parent set   │ to delete. ❌ DOUBLE DELETE — never do this!   │
  └──────────────┴────────────────────────────────────────────────┘
```

---

## Summary

| Concept | Key Points |
|---|---|
| **QObject** | Root of the Qt object hierarchy. Provides identity, parentage, meta-object access, signals/slots, and dynamic properties. |
| **Q_OBJECT macro** | Required in every class that directly uses Qt meta-object features. Triggers `moc` code generation. |
| **moc** | Separate compile step that reads header files and produces C++ source with `QMetaObject` data. Runs automatically with qmake/CMake. |
| **Parent-child ownership** | Passing a parent pointer to a `QObject` constructor transfers ownership. Parent destruction triggers cascading deletion of all children. |
| **Object trees** | Qt applications are structured as trees of `QObject` instances. This is the primary memory management strategy; `delete` is mostly called only on root nodes. |
| **No copy semantics** | `QObject` cannot be copied or assigned. Always work with pointers or references. |
| **Q_OBJECT in every subclass** | Each class in the hierarchy that introduces its own signals/slots or properties must redeclare `Q_OBJECT`. |
| **Dynamic properties** | Any `QObject` can carry arbitrary key-value data set at runtime via `setProperty()` without changing the class definition. |
| **Thread affinity** | A `QObject` is bound to the thread it was created in. Use `moveToThread()` to migrate it. Never create a `QObject` in one thread and use it (signals/events) from another without moving it. |
| **`qobject_cast`** | The Qt-preferred RTTI mechanism, safer than `dynamic_cast` as it works even without compiler RTTI enabled. Returns `nullptr` on failure. |

### The Core Insight

> **`QObject` is not just a base class — it is the glue that binds Qt's runtime
> type system, memory model, communication framework, and threading model together
> into a coherent whole. Every capability Qt adds on top of standard C++ flows
> through `QObject`.**

Understanding `QObject` is the single most important prerequisite for mastering
any other part of the Qt framework.

---

*Next topic → [02. Signals & Slots](02_Signals_And_Slots_Mechanism.md)*