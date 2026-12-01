# 02. Signals & Slots Mechanism

- **Sections 1–2** — Conceptual overview with ASCII publish-subscribe diagram and an internal moc pipeline diagram showing how `moc` transforms source headers into generated C++ glue code.
- **Section 3** — Full `Counter` class with proper `signals:`/`slots:` declaration and implementation showing `emit`, guard conditions, and chained emissions.
- **Section 4** — Both syntaxes side by side: old `SIGNAL()`/`SLOT()` macros (Qt 4) vs. new pointer-to-member (Qt 5+) vs. lambda connections, plus a comparison table and a pitfall example showing the old syntax's runtime-only type checking.
- **Section 5** — All five connection types with ASCII thread-timeline diagrams for `DirectConnection`, `QueuedConnection`, and `BlockingQueuedConnection`, plus the runtime decision logic for `AutoConnection`.
- **Section 6** — Thread affinity deep-dive with `moveToThread()` worker pattern and the full ASCII cross-thread flow.
- **Sections 7–9** — Disconnection strategies, overload disambiguation with `qOverload<>()`, signal-to-signal chaining, and `QMetaObject::Connection` lifetime management.
- **Section 10** — Pitfall table covering 8 common mistakes with symptoms and fixes.
- **Section 11** — Compact ASCII summary of all core concepts and a quick decision guide for choosing connection types.

> **Qt's publish-subscribe system** — the backbone of all inter-object communication in Qt.  
> Covers: `connect()` syntaxes, connection types, thread affinity, and advanced patterns.

---

## Table of Contents

1. [Conceptual Overview](#1-conceptual-overview)
2. [How It Works Internally](#2-how-it-works-internally)
3. [Declaring Signals and Slots](#3-declaring-signals-and-slots)
4. [The connect() Function — Two Syntaxes](#4-the-connect-function--two-syntaxes)
   - 4.1 [Old String-Based Syntax (Qt 4 style)](#41-old-string-based-syntax-qt-4-style)
   - 4.2 [New Pointer-to-Member Syntax (Qt 5+)](#42-new-pointer-to-member-syntax-qt-5)
   - 4.3 [Lambda / Functor Connections](#43-lambda--functor-connections)
   - 4.4 [Syntax Comparison Table](#44-syntax-comparison-table)
5. [Connection Types](#5-connection-types)
   - 5.1 [Qt::DirectConnection](#51-qtdirectconnection)
   - 5.2 [Qt::QueuedConnection](#52-qtqueuedconnection)
   - 5.3 [Qt::BlockingQueuedConnection](#53-qtblockingqueuedconnection)
   - 5.4 [Qt::AutoConnection (default)](#54-qtautoconnection-default)
   - 5.5 [Qt::UniqueConnection](#55-qtuniqueconnection)
6. [Thread Affinity](#6-thread-affinity)
7. [Disconnecting Signals and Slots](#7-disconnecting-signals-and-slots)
8. [Signal Overloads and Disambiguation](#8-signal-overloads-and-disambiguation)
9. [Advanced Patterns](#9-advanced-patterns)
   - 9.1 [Signals Connected to Signals](#91-signals-connected-to-signals)
   - 9.2 [One Signal, Multiple Slots](#92-one-signal-multiple-slots)
   - 9.3 [Custom Signal Arguments](#93-custom-signal-arguments)
   - 9.4 [QMetaObject::Connection and Managing Lifetime](#94-qmetaobjectconnection-and-managing-lifetime)
10. [Common Pitfalls](#10-common-pitfalls)
11. [Summary](#11-summary)

---

## 1. Conceptual Overview

Qt's **Signals & Slots** mechanism is a type-safe, language-level implementation of the
*Observer* (publish-subscribe) pattern. It replaces raw callbacks and enables loosely coupled
communication between `QObject`-derived objects.

```
    PUBLISHER (emitter)          SUBSCRIBER (receiver)
   +--------------------+       +--------------------+
   |  QObject subclass  |       |  QObject subclass  |
   |                    |       |                    |
   |  signals:          |       |  public slots:     |
   |    void changed(); |------>|    void update();  |
   |                    |       |                    |
   +--------------------+       +--------------------+
            ^                            ^
            |                            |
            +--------connect()----------+
```

Key properties:

- **Type-safe** (new syntax): argument types are checked at compile time.
- **Many-to-many**: one signal can connect to many slots; one slot can receive from many signals.
- **Cross-thread**: the connection type controls whether invocation is direct or queued.
- **Automatic disconnection**: connections are severed automatically when either endpoint is destroyed.

---

## 2. How It Works Internally

The Qt Meta-Object Compiler (**moc**) pre-processes any class that contains `Q_OBJECT` and
generates extra C++ code that implements the signal emission machinery, introspection tables,
and dynamic invocation support.

```
  Source file (counter.h)
  +-------------------------------+
  | class Counter : public QObject|
  | { Q_OBJECT                    |
  |   signals:                    |
  |     void valueChanged(int v); |
  | };                            |
  +-------------------------------+
            |
            v  moc pre-processor
  +-------------------------------+
  | moc_counter.cpp               |  <-- generated
  |  - signal body (emit glue)    |
  |  - QMetaObject static data    |
  |  - qt_metacall() dispatcher   |
  +-------------------------------+
            |
            v  C++ compiler + linker
  +-------------------------------+
  |  counter.o + moc_counter.o    |
  +-------------------------------+
```

The internal connection list is stored in a per-`QObject` structure. When a signal fires,
Qt walks this list and — depending on the connection type — invokes slots directly or posts
an event to the target's thread event loop.

---

## 3. Declaring Signals and Slots

```cpp
// counter.h
#include <QObject>

class Counter : public QObject
{
    Q_OBJECT                          // ← mandatory macro; enables moc processing

public:
    explicit Counter(int start = 0, QObject *parent = nullptr);

    int value() const { return m_value; }

public slots:                         // ← slot section (also callable as normal methods)
    void setValue(int value);
    void increment();
    void reset();

signals:                              // ← signal section (bodies are generated by moc)
    void valueChanged(int newValue);  // moc generates the emission code
    void thresholdReached();

private:
    int m_value;
    int m_threshold = 100;
};
```

```cpp
// counter.cpp
#include "counter.h"

Counter::Counter(int start, QObject *parent)
    : QObject(parent), m_value(start) {}

void Counter::setValue(int value)
{
    if (value == m_value)
        return;                         // avoid redundant emissions
    m_value = value;
    emit valueChanged(m_value);         // emit keyword (expands to nothing, for readability)
    if (m_value >= m_threshold)
        emit thresholdReached();
}

void Counter::increment()
{
    setValue(m_value + 1);
}

void Counter::reset()
{
    setValue(0);
}
```

> **Rules for signals:**
> - Declared in the `signals:` section.
> - Return type is always `void`.
> - Never provide a definition — moc generates it.
> - Can have parameters of any type that is copyable (or registered with `Q_DECLARE_METATYPE`
>   for queued connections).

> **Rules for slots:**
> - Any `public`, `protected`, or `private` method can be a slot.
> - The slot's signature must be *compatible* with the signal (slots may have fewer parameters).
> - Ordinary C++ functions and lambdas can also act as slots in the new syntax.

---

## 4. The connect() Function — Two Syntaxes

### 4.1 Old String-Based Syntax (Qt 4 style)

```cpp
// SIGNAL() and SLOT() macros stringify the method names.
// Type checking happens only at runtime (qWarning if mismatch).

Counter *a = new Counter(0);
Counter *b = new Counter(0);

// Basic connection
QObject::connect(a, SIGNAL(valueChanged(int)),
                 b, SLOT(setValue(int)));

// Self-connection: counter resets when threshold is reached
QObject::connect(a, SIGNAL(thresholdReached()),
                 a, SLOT(reset()));
```

**Pitfall example — silent failure at runtime:**

```cpp
// Typo in argument type: "int" vs "Int" — no compile error!
QObject::connect(a, SIGNAL(valueChanged(Int)),   // ← runtime warning, no connection made
                 b, SLOT(setValue(int)));
```

### 4.2 New Pointer-to-Member Syntax (Qt 5+)

```cpp
// Fully type-checked at compile time.
// No SIGNAL()/SLOT() macros needed.

Counter *a = new Counter(0);
Counter *b = new Counter(0);

// Same as before, but compile-time safe
QObject::connect(a, &Counter::valueChanged,
                 b, &Counter::setValue);

QObject::connect(a, &Counter::thresholdReached,
                 a, &Counter::reset);
```

**The compiler catches mistakes immediately:**

```cpp
// This does NOT compile — the slot needs more arguments than the signal provides
// (assume a hypothetical slot  void Counter::setRange(int lo, int hi))
QObject::connect(a, &Counter::valueChanged,   // signal: (int)
                 b, &Counter::setRange);      // slot:   (int, int)  ← static_assert error

// Note: connecting to a slot with FEWER parameters (e.g. &Counter::reset, void())
// is fine — extra signal arguments are simply dropped.
```

### 4.3 Lambda / Functor Connections

```cpp
Counter *c = new Counter(0);

// Inline lambda as slot (no receiver object needed)
QObject::connect(c, &Counter::valueChanged, [](int val) {
    qDebug() << "Value is now:" << val;
});

// Lambda with captured context object
QLabel *label = new QLabel;
QObject::connect(c, &Counter::valueChanged, label, [label](int val) {
    // Passing 'label' as context ensures the lambda is disconnected
    // automatically when 'label' is destroyed.
    label->setText(QString("Count: %1").arg(val));
});
```

> **Always pass a context object** when the lambda captures a pointer that could become
> dangling. Qt will automatically remove the connection when the context object is destroyed.

### 4.4 Syntax Comparison Table

```
+-------------------+--------------------+---------------------+
|    Feature        |  Old (SIGNAL/SLOT) |  New (ptr-to-member)|
+-------------------+--------------------+---------------------+
| Type checking     | Runtime only       | Compile time        |
| Overload support  | Automatic          | Needs qOverload<>() |
| Lambda support    | No                 | Yes                 |
| Readability       | Explicit, verbose  | Concise             |
| Introspection     | Full (QMetaObject) | Full                |
| Min Qt version    | Qt 4               | Qt 5                |
+-------------------+--------------------+---------------------+
```

---

## 5. Connection Types

The fifth argument to `connect()` specifies *how* the slot is invoked relative to the
signal emission. This is most significant when sender and receiver live in different threads.

```
Qt::ConnectionType  (enum values)
+---------------------------+
| AutoConnection      = 0   |  ← default
| DirectConnection    = 1   |
| QueuedConnection    = 2   |
| BlockingQueuedConn. = 3   |
| UniqueConnection    = 0x80|  ← flag, OR'd with any of the above
+---------------------------+
```

### 5.1 Qt::DirectConnection

The slot is invoked **immediately** in the **emitter's** thread, like a normal function call.

```
  Thread A (emitter)
  +--------------------------------+
  |  emit signal()                 |
  |    --> slot() called HERE      |  ← runs synchronously in Thread A
  |  continue after slot returns   |
  +--------------------------------+
```

```cpp
QObject::connect(sender, &Sender::dataReady,
                 receiver, &Receiver::processData,
                 Qt::DirectConnection);
```

Use when: sender and receiver are in the **same thread**, or you explicitly need synchronous
in-thread invocation (be aware of re-entrancy risks).

### 5.2 Qt::QueuedConnection

The slot invocation is **posted as an event** to the receiver's thread event loop.
Control returns to the emitter immediately.

```
  Thread A (emitter)         Thread B (receiver)
  +-------------------+      +-------------------+
  |  emit signal()    |      |  event loop       |
  |  post event ------|----->| +---------------+ |
  |  continue...      |      | | slot() called | |
  |                   |      | +---------------+ |
  +-------------------+      +-------------------+
         (async — decoupled)
```

```cpp
QObject::connect(workerThread, &Worker::resultReady,
                 mainWidget,   &MainWidget::displayResult,
                 Qt::QueuedConnection);
```

Use when: sender and receiver are in **different threads** and you do not need to wait for
the result.

> **Requirement:** Signal arguments are copied and stored in an event, so their types must be
> known to the meta-type system. In Qt 6 this happens automatically for the pointer-to-member
> `connect()` syntax (the type just has to be a complete, copyable type). Explicit
> `qRegisterMetaType<T>()` is still needed for the string-based `SIGNAL()`/`SLOT()` syntax and
> for `QMetaObject::invokeMethod()` calls that refer to the type by name.

```cpp
// Register a custom type for use with string-based queued connections
qRegisterMetaType<MyStruct>("MyStruct");
```

### 5.3 Qt::BlockingQueuedConnection

Like `QueuedConnection`, but the **emitting thread blocks** until the slot finishes.

```
  Thread A (emitter)         Thread B (receiver)
  +-------------------+      +-------------------+
  |  emit signal()    |      |  event loop       |
  |  post + BLOCK ----|----->| +---------------+ |
  |  (waiting)        |      | | slot() called | |
  |                   |      | +---------------+ |
  |  unblocked <------|------| slot returns      |
  |  continue...      |      +-------------------+
  +-------------------+
```

```cpp
QObject::connect(controller, &Controller::configureHardware,
                 ioThread,   &IOThread::applyConfig,
                 Qt::BlockingQueuedConnection);
```

> ⚠️ **Never** use `BlockingQueuedConnection` when sender and receiver are in the **same thread**
> — it will deadlock immediately.

### 5.4 Qt::AutoConnection (default)

Qt selects the type automatically at runtime:

```
  At time of signal emission:
  +--------------------------------------------+
  |  sender->thread() == receiver->thread() ?  |
  |    YES  -->  DirectConnection              |
  |    NO   -->  QueuedConnection              |
  +--------------------------------------------+
```

This is the correct default for most cases.

### 5.5 Qt::UniqueConnection

A flag that prevents **duplicate connections**. OR it with any other type:

```cpp
// Second connect() call is a no-op if the exact same connection exists
QObject::connect(a, &Counter::valueChanged,
                 b, &Counter::setValue,
                 Qt::UniqueConnection);

QObject::connect(a, &Counter::valueChanged,
                 b, &Counter::setValue,
                 Qt::UniqueConnection);  // ← silently ignored
```

Without `UniqueConnection`, the slot would be invoked **twice** per emission.

---

## 6. Thread Affinity

Every `QObject` has a **thread affinity** — the thread that "owns" it and processes events
for it. This is set at creation time and can be changed with `moveToThread()`.

```
  Main Thread                     Worker Thread
  +------------------+            +------------------+
  |  QApplication    |            |  QThread         |
  |  MainWindow obj  |            |  Worker obj      |
  |   affinity=Main  |            |   affinity=Worker|
  +------------------+            +------------------+
           |                               |
           |   connect(worker, signal,     |
           |           mainwin, slot)      |
           |                               |
           |   emit from Worker thread     |
           |      AutoConnection           |
           |      --> QueuedConnection     |
           |      --> event posted to      |
           |          Main Thread loop     |
           |<------------------------------|
           |   slot runs in Main Thread    |
           +------------------+
```

```cpp
// worker.h
class Worker : public QObject
{
    Q_OBJECT
public slots:
    void doWork(const QString &parameter);
signals:
    void resultReady(const QString &result);
};

// main.cpp
QThread *workerThread = new QThread;
Worker  *worker       = new Worker;

worker->moveToThread(workerThread);   // ← set affinity to workerThread

// Wire up lifecycle
QObject::connect(workerThread, &QThread::finished,
                 worker,       &QObject::deleteLater);

// Cross-thread connection: Auto → Queued
QObject::connect(controller, &Controller::startWork,
                 worker,      &Worker::doWork);

QObject::connect(worker,     &Worker::resultReady,
                 controller,  &Controller::handleResult);

workerThread->start();
emit controller->startWork("input data");
```

> **Key rules for thread affinity:**
> 1. A `QObject` must not be accessed from a thread other than its own without synchronisation.
> 2. UI objects (`QWidget` and subclasses) must always live in the **main thread**.
> 3. `moveToThread()` can only be called from the object's current thread.
> 4. `QObject` children inherit the thread affinity of their parent.

---

## 7. Disconnecting Signals and Slots

```cpp
Counter *a = new Counter;
Counter *b = new Counter;

// Store the connection handle
QMetaObject::Connection conn =
    QObject::connect(a, &Counter::valueChanged,
                     b, &Counter::setValue);

// --- Disconnect options ---

// 1. Disconnect by handle (most precise)
QObject::disconnect(conn);

// 2. Disconnect all slots of a specific signal
QObject::disconnect(a, &Counter::valueChanged, nullptr, nullptr);

// 3. Disconnect a specific signal-slot pair
QObject::disconnect(a, &Counter::valueChanged,
                    b, &Counter::setValue);

// 4. Disconnect all connections from 'a'
QObject::disconnect(a, nullptr, nullptr, nullptr);

// 5. Connections are also removed automatically when either
//    sender or receiver is destroyed (no manual cleanup needed).
```

---

## 8. Signal Overloads and Disambiguation

When a class has **overloaded signals**, the pointer-to-member syntax needs help selecting
the right overload using `qOverload<>()`:

```cpp
class Sensor : public QObject
{
    Q_OBJECT
signals:
    void reading(int raw);             // overload 1
    void reading(double calibrated);   // overload 2
};

Sensor *sensor = new Sensor;

// Old syntax — works via string matching (fragile)
connect(sensor, SIGNAL(reading(int)),    display, SLOT(showRaw(int)));
connect(sensor, SIGNAL(reading(double)), logger,  SLOT(logValue(double)));

// New syntax — use qOverload to pick the right one
connect(sensor, qOverload<int>   (&Sensor::reading), display, &Display::showRaw);
connect(sensor, qOverload<double>(&Sensor::reading), logger,  &Logger::logValue);
```

---

## 9. Advanced Patterns

### 9.1 Signals Connected to Signals

A signal can be directly connected to another signal, chaining emissions:

```cpp
// QPushButton::clicked --> MyDialog::accepted
// No intermediate slot needed.
QPushButton *okBtn  = new QPushButton("OK");
MyDialog    *dialog = new MyDialog;

QObject::connect(okBtn,  &QPushButton::clicked,
                 dialog, &MyDialog::accepted);   // signal-to-signal
```

```
  User clicks button
       |
  QPushButton::clicked  emitted
       |
  MyDialog::accepted    emitted  (as if dialog emitted it directly)
       |
  ... any slot connected to MyDialog::accepted
```

### 9.2 One Signal, Multiple Slots

```cpp
Counter *c = new Counter;
Logger  *l = new Logger;
Display *d = new Display;
Alarm   *a = new Alarm;

QObject::connect(c, &Counter::valueChanged, l, &Logger::logValue);
QObject::connect(c, &Counter::valueChanged, d, &Display::refresh);
QObject::connect(c, &Counter::valueChanged, a, &Alarm::checkThreshold);

// All three slots are invoked in connection order when valueChanged emits.
// Order is insertion order (within same thread).
```

### 9.3 Custom Signal Arguments

For passing complex types across connections (especially queued), register them:

```cpp
// sensor_data.h
struct SensorData {
    double temperature;
    double pressure;
    QDateTime timestamp;
};
Q_DECLARE_METATYPE(SensorData)   // ← optional in Qt 6 (needed only for incomplete/forward-declared types)

// Only needed for string-based connections (SIGNAL/SLOT) across threads:
qRegisterMetaType<SensorData>("SensorData");

// Signal declaration
signals:
    void newReading(SensorData data);

// Usage
SensorData reading{22.5, 1013.2, QDateTime::currentDateTime()};
emit newReading(reading);
```

### 9.4 QMetaObject::Connection and Managing Lifetime

```cpp
class Tracker : public QObject
{
    Q_OBJECT
public:
    explicit Tracker(Counter *c, QObject *parent = nullptr) : QObject(parent)
    {
        // Store connection handles for controlled teardown
        m_conn1 = connect(c, &Counter::valueChanged,
                          this, &Tracker::onValueChanged);
        m_conn2 = connect(c, &Counter::thresholdReached,
                          this, &Tracker::onThreshold);
    }

    ~Tracker() override
    {
        disconnect(m_conn1);   // explicit — though destructor does this automatically
        disconnect(m_conn2);
    }

private slots:
    void onValueChanged(int v) { qDebug() << "Tracked:" << v; }
    void onThreshold()         { qDebug() << "Threshold!"; }

private:
    QMetaObject::Connection m_conn1;
    QMetaObject::Connection m_conn2;
};
```

---

## 10. Common Pitfalls

```
+------------------------------------------------------------------+
|  PITFALL                  |  SYMPTOM            |  FIX           |
+------------------------------------------------------------------+
| Missing Q_OBJECT          | moc not generated,  | Add Q_OBJECT   |
|                           | signal/slot fails   | macro          |
+------------------------------------------------------------------+
| Unregistered metatype     | String-based queued | qRegisterMeta  |
| (custom type, queued)     | connect() fails/warn| Type<T>()      |
+------------------------------------------------------------------+
| BlockingQueued, same      | Deadlock            | Use Direct or  |
| thread                    |                     | Auto instead   |
+------------------------------------------------------------------+
| Lambda captures dangling  | Crash after object  | Pass context   |
| pointer, no context       | is deleted          | to connect()   |
+------------------------------------------------------------------+
| Duplicate connect()       | Slot called N times | Use Unique     |
| without UniqueConnection  | per emission        | Connection     |
+------------------------------------------------------------------+
| Old syntax typo           | Silent runtime fail | Switch to new  |
|  SIGNAL(valueChanged(Int))| with qWarning       | pointer syntax |
+------------------------------------------------------------------+
| UI access from non-main   | Crash / corruption  | Use Queued     |
| thread                    |                     | Connection     |
+------------------------------------------------------------------+
| Emitting from destructor  | Crash — connections | Disconnect     |
|                           | may point to freed  | first or avoid |
|                           | receivers           | in dtor        |
+------------------------------------------------------------------+
```

---

## 11. Summary

Qt's Signals & Slots mechanism provides a powerful, type-safe publish-subscribe system built
directly into the C++ language via the Meta-Object Compiler.

```
  CORE CONCEPTS AT A GLANCE
  ==========================================================

  DECLARATION
  +-----------+      signals:          slots:
  | Q_OBJECT  |  ->  void fired();  /  void handle();
  +-----------+      (moc generates body)

  CONNECTION SYNTAXES
  +---------------------+---------------------+
  |  Qt 4 (string)      |  Qt 5+ (pointer)    |
  |  SIGNAL(fired())    |  &Class::fired      |
  |  SLOT(handle())     |  &Class::handle     |
  |  runtime checked    |  compile-time safe  |
  +---------------------+---------------------+
  |  Lambdas: connect(obj, &Class::sig, [](args){ ... })    |
  +----------------------------------------------------------+

  CONNECTION TYPES (5th argument to connect())
  +--------------------+------------------------------------+
  | AutoConnection     | Direct if same thread, else Queued |
  | DirectConnection   | Synchronous, emitter's thread      |
  | QueuedConnection   | Async, receiver's event loop       |
  | BlockingQueued     | Sync across threads (emitter waits)|
  | UniqueConnection   | Flag: prevents duplicate connects  |
  +--------------------+------------------------------------+

  THREAD AFFINITY
  +--------------------------------------+
  |  QObject lives in one thread         |
  |  moveToThread() reassigns it         |
  |  AutoConnection detects at runtime   |
  |  QWidget must stay in main thread    |
  +--------------------------------------+

  AUTO-DISCONNECT
  +--------------------------------------+
  |  Connection severed automatically    |
  |  when sender OR receiver is deleted  |
  +--------------------------------------+

  ==========================================================
```

**Quick decision guide for connection type:**

```
  Same thread?
    YES --> AutoConnection (or DirectConnection if you need explicit control)
    NO  --> Do you need the result immediately?
              YES --> BlockingQueuedConnection  (⚠ never between same-thread objects)
              NO  --> QueuedConnection (or AutoConnection, it will choose Queued)
```

**Prefer the new pointer-to-member syntax** for all new code: it catches errors at compile
time, supports lambdas, and scales cleanly with overloaded methods via `qOverload<>()`.

---

*References: [Qt Documentation — Signals & Slots](https://doc.qt.io/qt-6/signalsandslots.html) |
[Qt Documentation — Threads and QObjects](https://doc.qt.io/qt-6/threads-qobject.html)*