# 59. Qt Remote Objects (QtRO)

**Architecture & Concepts**
- Full Source/Replica pattern diagram showing property, signal, and slot flow across process boundaries
- Comparison table of QtRO against Qt D-Bus, raw TCP, and shared memory

**`.rep` IDL Format**
- Complete syntax reference with `PROP`, `SIGNAL`, `SLOT`, `ENUM`, and `POD` declarations
- Generated class hierarchy diagram showing what `repc` produces

**Code Examples**
- `TemperatureSensor` — a realistic sensor Source with random-walk simulation, unit conversion, and threshold alerts
- `Counter` — a complete two-executable IPC demo (producer/consumer over `local:` socket) with full ASCII sequence diagram
- TCP network distribution with multi-node registry topology diagram
- Dynamic Replicas (runtime introspection, no `.rep` needed)
- Custom `Q_GADGET` POD types with `QDataStream` operators
- `QAbstractItemModel` sharing across processes
- Robust error and reconnection handling with state transition diagram

**Key gotchas documented:**
- `qRegisterMetaType<T>()` is mandatory for custom types
- Remote slot returns are async — use `QRemoteObjectPendingReply<T>`
- Replicas start in `Uninitialized` state; guard UI against `Default` (disconnected) state
- SSL backend needed for secure network deployments


## Table of Contents

1. [Introduction](#introduction)
2. [Core Architecture: SOURCE / REPLICA Pattern](#core-architecture-source--replica-pattern)
3. [The `.rep` IDL File Format](#the-rep-idl-file-format)
4. [Setting Up a QtRO Project](#setting-up-a-qtro-project)
5. [QRemoteObjectHost — Hosting a Source](#qremoteobjecthost--hosting-a-source)
6. [QRemoteObjectNode — Acquiring a Replica](#qremoteobjectnode--acquiring-a-replica)
7. [Synchronisation Mechanics](#synchronisation-mechanics)
8. [Inter-Process Communication (IPC) Example](#inter-process-communication-ipc-example)
9. [Network Distribution Example](#network-distribution-example)
10. [Dynamic Replicas](#dynamic-replicas)
11. [POD Types and Custom Types](#pod-types-and-custom-types)
12. [Models: QAbstractItemModel over QtRO](#models-qabstractitemmodel-over-qtro)
13. [Error Handling and Reconnection](#error-handling-and-reconnection)
14. [Qt Remote Objects vs. Other IPC Approaches](#qt-remote-objects-vs-other-ipc-approaches)
15. [Summary](#summary)

---

## Introduction

**Qt Remote Objects (QtRO)** is a Qt module that enables transparent sharing of `QObject`-based
objects — their properties, signals, and slots — across process or network boundaries.  A consumer
interacts with a local **Replica** object using the same API as if it were a direct local object;
QtRO transparently marshals all communication with the authoritative **Source** object hosted
elsewhere.

Key features:

- Automatic code generation from a declarative `.rep` IDL file
- Property synchronisation (Source → all Replicas)
- Remote slot invocation (Replica → Source) with optional `QRemoteObjectPendingReply<T>` return
- Signal forwarding (Source signal → all Replica subscribers)
- Transport-agnostic: local socket, TCP, SSL, shared memory, or custom backends
- `QAbstractItemModel` subclasses can be shared across processes with full proxy support

### Where QtRO Fits in the Qt Ecosystem

```
  ┌────────────────────────────────────────────────────────────────────────┐
  │                         Qt IPC Landscape                               │
  ├──────────────┬──────────────────────────────────┬──────────────────────┤
  │  Mechanism   │  Scope                           │  Abstraction level   │
  ├──────────────┼──────────────────────────────────┼──────────────────────┤
  │  Signals/    │  Single process, same thread or  │  Very high           │
  │  Slots       │  across threads (queued)         │                      │
  ├──────────────┼──────────────────────────────────┼──────────────────────┤
  │  Qt D-Bus    │  Linux, same machine, system bus │  Medium              │
  ├──────────────┼──────────────────────────────────┼──────────────────────┤
  │  Qt Remote   │  Same or different processes,    │  Very high           │
  │  Objects     │  same or different machines      │  (QObject API)       │
  ├──────────────┼──────────────────────────────────┼──────────────────────┤
  │  Raw sockets │  Any                             │  Low                 │
  └──────────────┴──────────────────────────────────┴──────────────────────┘
```

---

## Core Architecture: SOURCE / REPLICA Pattern

The central design principle of QtRO is the **Source / Replica** duality:

```
  ╔══════════════════════════════════════════════════════╗
  ║               SOURCE PROCESS / NODE                  ║
  ║                                                      ║
  ║   ┌──────────────────────────────────┐               ║
  ║   │  TemperatureSensorSimpleSource   │  (generated)  ║
  ║   │  (or hand-written QObject)       │               ║
  ║   │                                  │               ║
  ║   │  PROP  float temperature         │               ║
  ║   │  PROP  QString unit              │               ║
  ║   │  SIGNAL temperatureChanged(float)│               ║
  ║   │  SLOT   setUnit(QString)         │               ║
  ║   └────────────────┬─────────────────┘               ║
  ║                    │                                 ║
  ║   ┌────────────────▼─────────────────┐               ║
  ║   │       QRemoteObjectHost          │               ║
  ║   │  host.enableRemoting(&sensor);   │               ║
  ║   └────────────────┬─────────────────┘               ║
  ╚════════════════════│═════════════════════════════════╝
                       │  tcp://0.0.0.0:9999
                       │  or  local:sensorService
                       │  (serialised QDataStream)
       ════════════════╪════════════════════════
                       │
  ╔════════════════════│═════════════════════════════════╗
  ║             REPLICA PROCESS / NODE                   ║
  ║                   │                                  ║
  ║   ┌───────────────▼──────────────────┐               ║
  ║   │       QRemoteObjectNode          │               ║
  ║   │  node.connectToNode(url);        │               ║
  ║   └───────────────┬──────────────────┘               ║
  ║                   │                                  ║
  ║   ┌───────────────▼──────────────────┐               ║
  ║   │  TemperatureSensorReplica        │  (generated)  ║
  ║   │                                  │               ║
  ║   │  float temperature()  ← in sync  │               ║
  ║   │  QString unit()       ← in sync  │               ║
  ║   │  signal temperatureChanged(float)│               ║
  ║   │  slot   setUnit(QString) ──────► │ → Source      ║
  ║   └──────────────────────────────────┘               ║
  ╚══════════════════════════════════════════════════════╝
```

### Rules of the Pattern

| Rule | Detail |
|------|--------|
| **One Source, N Replicas** | Only one object owns authoritative state |
| **Properties flow Source → Replica** | Replicas receive updates; they cannot push properties |
| **Slot calls flow Replica → Source** | Only the Source executes the slot body |
| **Signals are forwarded to all Replicas** | Every connected Replica receives Source signals |
| **Replica is initially invalid** | It becomes `initialized` after first state synchronisation |

---

## The `.rep` IDL File Format

The **repc** tool (Rep Compiler) reads `.rep` files and generates C++ header pairs:
`*SimpleSource`, `*Source`, `*Replica`, and `*SourceAPI` classes.

### `.rep` Syntax Reference

```
// TemperatureSensor.rep

// Include standard types if needed
#include <QDateTime>

// POD type: compiled to a Q_GADGET value type
POD SensorReading(float temperature, QString unit, QDateTime timestamp)

// Main interface declaration
class TemperatureSensor
{
    // PROP [flags] type name [= defaultValue]
    PROP(float temperature = 0.0)
    PROP(QString unit = "Celsius")
    PROP(bool online = false READONLY)  // READONLY: Replica cannot call setter

    // SIGNAL — forwarded from Source to all Replicas
    SIGNAL(alertTriggered(float threshold, float actual))

    // SLOT — Replica invokes, Source executes
    SLOT(void setUnit(QString newUnit))

    // SLOT with return type → QRemoteObjectPendingReply<T> on Replica side
    SLOT(SensorReading latestReading())

    // ENUM — shared between Source and Replica
    ENUM SensorState { Idle, Measuring, Error }
    PROP(SensorState state = Idle READONLY)
}
```

### Generated Class Hierarchy

```
  repc generates:
  ┌─────────────────────────────────────────────────┐
  │  TemperatureSensorReplica                       │
  │  : QRemoteObjectReplica                         │
  │                                                 │
  │  float temperature() const       // read prop   │
  │  QString unit() const                           │
  │  bool online() const                            │
  │  void setUnit(QString)           // async call  │
  │  QRemoteObjectPendingReply<SensorReading>       │
  │      latestReading()             // async+reply │
  │  signal temperatureChanged(float)               │
  │  signal alertTriggered(float, float)            │
  └─────────────────────────────────────────────────┘

  ┌─────────────────────────────────────────────────┐
  │  TemperatureSensorSimpleSource                  │
  │  : TemperatureSensorSourceAPI                   │
  │  : QObject                                      │
  │                                                 │
  │  // Override to implement logic:                │
  │  virtual void setUnit(QString) override;        │
  │  virtual SensorReading latestReading() override;│
  │                                                 │
  │  // Emit helpers (call to propagate):           │
  │  void setTemperature(float);                    │
  │  void setOnline(bool);                          │
  └─────────────────────────────────────────────────┘
```

---

## Setting Up a QtRO Project

### CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.21)
project(QtROExample LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core RemoteObjects)

# --- repc: compile the .rep IDL file ---
qt6_generate_repc(
    SOURCES TemperatureSensor.rep
    CLASS_NAME TemperatureSensor
    # Generates: TemperatureSensor_replica.h  TemperatureSensor_source.h
)

# --- Source (server) executable ---
add_executable(sensor_source
    source_main.cpp
    TemperatureSensorImpl.cpp
    ${REPC_SOURCES}         # CMake variable filled by qt6_generate_repc
)
target_link_libraries(sensor_source PRIVATE Qt6::Core Qt6::RemoteObjects)

# --- Replica (client) executable ---
add_executable(sensor_replica
    replica_main.cpp
    ${REPC_SOURCES}
)
target_link_libraries(sensor_replica PRIVATE Qt6::Core Qt6::RemoteObjects)
```

### qmake alternative (`*.pro`)

```qmake
QT += remoteobjects
REPC_SOURCE += TemperatureSensor.rep      # generates SimpleSource / Source headers
REPC_REPLICA += TemperatureSensor.rep     # generates Replica header
```

---

## QRemoteObjectHost — Hosting a Source

`QRemoteObjectHost` is a specialised `QRemoteObjectNode` that can *host* (publish) Source objects.

### Implementing the Source

```cpp
// TemperatureSensorImpl.h
#pragma once
#include "rep_TemperatureSensor_source.h"   // generated by repc

class TemperatureSensorImpl : public TemperatureSensorSimpleSource
{
    Q_OBJECT
public:
    explicit TemperatureSensorImpl(QObject *parent = nullptr);

    // Override the virtual slots declared by SimpleSource
    void setUnit(const QString &newUnit) override;
    SensorReading latestReading() override;

public slots:
    void simulateMeasurement();   // internal periodic update

private:
    QTimer *m_timer;
    float   m_rawValue{20.0f};
};
```

```cpp
// TemperatureSensorImpl.cpp
#include "TemperatureSensorImpl.h"
#include <QTimer>
#include <QDateTime>
#include <QRandomGenerator>

TemperatureSensorImpl::TemperatureSensorImpl(QObject *parent)
    : TemperatureSensorSimpleSource(parent)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(1000);  // 1 s

    connect(m_timer, &QTimer::timeout,
            this,    &TemperatureSensorImpl::simulateMeasurement);

    m_timer->start();
    setOnline(true);   // inherited setter from SimpleSource — propagates to Replicas
    setState(TemperatureSensorSourceAPI::Measuring);
}

void TemperatureSensorImpl::setUnit(const QString &newUnit)
{
    // Validation on Source side — Replica cannot bypass this
    if (newUnit == "Celsius" || newUnit == "Fahrenheit" || newUnit == "Kelvin") {
        setUnit_helper(newUnit);   // SimpleSource internal: sets prop + notifies
    }
}

SensorReading TemperatureSensorImpl::latestReading()
{
    // Called on Source; return value serialised back to calling Replica
    return SensorReading{ temperature(), unit(), QDateTime::currentDateTime() };
}

void TemperatureSensorImpl::simulateMeasurement()
{
    // Random walk
    m_rawValue += (QRandomGenerator::global()->generateDouble() - 0.5f) * 2.0f;
    m_rawValue  = qBound(-40.0f, m_rawValue, 120.0f);

    float converted = m_rawValue;
    if (unit() == "Fahrenheit")  converted = m_rawValue * 9.0f / 5.0f + 32.0f;
    else if (unit() == "Kelvin") converted = m_rawValue + 273.15f;

    setTemperature(converted);  // SimpleSource setter — auto-propagates

    if (converted > 80.0f)
        emit alertTriggered(80.0f, converted);  // signal forwarded to all Replicas
}
```

### Source `main.cpp`

```cpp
// source_main.cpp
#include <QCoreApplication>
#include <QRemoteObjectHost>
#include "TemperatureSensorImpl.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // ── Create the host node ─────────────────────────────────────────────
    QRemoteObjectHost host;

    // Local socket (same machine, no TCP overhead)
    const QUrl localUrl(QStringLiteral("local:sensorService"));
    if (!host.setHostUrl(localUrl)) {
        qCritical() << "Failed to set host URL:" << host.lastError();
        return 1;
    }

    // ── Create and register the Source ──────────────────────────────────
    TemperatureSensorImpl sensor;

    // enableRemoting() publishes the object under its class name.
    // Replicas call node.acquire<TemperatureSensorReplica>() to obtain it.
    if (!host.enableRemoting(&sensor)) {
        qCritical() << "Failed to enable remoting";
        return 1;
    }

    qDebug() << "Source host listening on" << localUrl.toString();
    return app.exec();
}
```

---

## QRemoteObjectNode — Acquiring a Replica

```cpp
// replica_main.cpp
#include <QCoreApplication>
#include <QRemoteObjectNode>
#include "rep_TemperatureSensor_replica.h"   // generated

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // ── Connect to the host node ─────────────────────────────────────────
    QRemoteObjectNode node;
    node.connectToNode(QUrl(QStringLiteral("local:sensorService")));

    // ── Acquire the Replica ──────────────────────────────────────────────
    // acquire<T>() is non-blocking; returns a QSharedPointer<T>
    QSharedPointer<TemperatureSensorReplica> replica(
        node.acquire<TemperatureSensorReplica>()
    );

    // ── Wait for initialisation ──────────────────────────────────────────
    // Replica starts in QRemoteObjectReplica::Uninitialized state.
    // It transitions to Valid once the first property sync arrives.
    QObject::connect(
        replica.data(), &TemperatureSensorReplica::initialized,
        [&]() {
            qDebug() << "Replica initialised!";
            qDebug() << "  temperature =" << replica->temperature()
                     << replica->unit();
        }
    );

    // ── React to property changes ────────────────────────────────────────
    QObject::connect(
        replica.data(), &TemperatureSensorReplica::temperatureChanged,
        [&](float temp) {
            qDebug() << "[PROP CHANGE] temperature =" << temp << replica->unit();
        }
    );

    // ── React to Source signals ──────────────────────────────────────────
    QObject::connect(
        replica.data(), &TemperatureSensorReplica::alertTriggered,
        [](float threshold, float actual) {
            qWarning() << "[ALERT] threshold=" << threshold << "actual=" << actual;
        }
    );

    // ── Invoke a remote slot (fire-and-forget) ───────────────────────────
    QTimer::singleShot(3000, [&]() {
        qDebug() << "Requesting unit change to Fahrenheit";
        replica->setUnit(QStringLiteral("Fahrenheit"));
    });

    // ── Invoke a remote slot WITH return value ───────────────────────────
    QTimer::singleShot(5000, [&]() {
        // Returns QRemoteObjectPendingReply<SensorReading> (like QFuture)
        auto pendingReply = replica->latestReading();

        // Option A: synchronous wait (blocks up to 2 s)
        pendingReply.waitForFinished(2000);
        if (pendingReply.isFinished()) {
            SensorReading r = pendingReply.returnValue();
            qDebug() << "Snapshot:" << r.temperature() << r.unit()
                     << r.timestamp().toString();
        }
    });

    // ── Async reply via watcher ───────────────────────────────────────────
    QTimer::singleShot(7000, [&]() {
        auto *watcher = new QRemoteObjectPendingCallWatcher(
            replica->latestReading()
        );
        QObject::connect(
            watcher, &QRemoteObjectPendingCallWatcher::finished,
            [watcher]() {
                auto reply = watcher->returnValue<SensorReading>();
                qDebug() << "[Async] snapshot temp =" << reply.temperature();
                watcher->deleteLater();
            }
        );
    });

    return app.exec();
}
```

---

## Synchronisation Mechanics

```
  Source                          Network / IPC            Replica(s)
  ──────                          ─────────────            ─────────

  [1] Startup
  enableRemoting(&obj)
       │
       └─ registers source ──────────────────────────────►  (not yet connected)

  [2] Replica connects
                                                            node.connectToNode()
                                                            node.acquire<T>()
                                                                  │
  ◄──────────────── connection request ─────────────────────────  │
       │
  sends full property snapshot ──────────────────────────────────►│
                                                            state: Initialized
                                                            emit initialized()

  [3] Source property changes
  setTemperature(23.5f)
       │  (QDataStream serialised delta)
       └─ PROP_CHANGE packet ──────────────────────────────────► temperature = 23.5
                                                            emit temperatureChanged(23.5)

  [4] Source emits signal
  emit alertTriggered(80, 95.3)
       │
       └─ SIGNAL packet ────────────────────────────────────────► emit alertTriggered(80, 95.3)
                                                            (all connected replicas)

  [5] Replica calls slot
                                                            replica->setUnit("°F")
                                                                  │
  ◄──────────────── INVOKE_SLOT packet ─────────────────────────  │
  setUnit("°F") executes
  setUnit_helper("°F")
       │
       └─ PROP_CHANGE unit="°F" ─────────────────────────────────► unit = "°F"

  [6] Replica calls slot with return
                                                            auto p = replica->latestReading()
  ◄──────────────── INVOKE_SLOT_RPC ────────────────────────────  │
  latestReading() executes
  returns SensorReading{...}
       │
       └─ INVOKE_REPLY packet ──────────────────────────────────► p.returnValue() ready
```

---

## Inter-Process Communication (IPC) Example

This example demonstrates a complete producer / consumer pair running as two separate executables
communicating over a **local (Unix domain / named pipe) socket**.

### Project Layout

```
qtro_ipc/
├── CMakeLists.txt
├── Counter.rep          ← IDL
├── source/
│   ├── CounterImpl.h
│   ├── CounterImpl.cpp
│   └── main.cpp
└── replica/
    └── main.cpp
```

### Counter.rep

```
class Counter
{
    PROP(int value = 0)
    PROP(bool running = false READONLY)
    SLOT(void start())
    SLOT(void stop())
    SLOT(void reset())
    SIGNAL(countReached(int target))
}
```

### CounterImpl.h

```cpp
#pragma once
#include "rep_Counter_source.h"
#include <QTimer>

class CounterImpl : public CounterSimpleSource
{
    Q_OBJECT
public:
    explicit CounterImpl(int target = 100, QObject *parent = nullptr);

    void start() override;
    void stop()  override;
    void reset() override;

private slots:
    void tick();

private:
    QTimer *m_timer;
    int     m_target;
};
```

### CounterImpl.cpp

```cpp
#include "CounterImpl.h"

CounterImpl::CounterImpl(int target, QObject *parent)
    : CounterSimpleSource(parent), m_target(target)
{
    m_timer = new QTimer(this);
    m_timer->setInterval(200);
    connect(m_timer, &QTimer::timeout, this, &CounterImpl::tick);
}

void CounterImpl::start()
{
    if (!running()) {
        setRunning(true);
        m_timer->start();
    }
}

void CounterImpl::stop()
{
    if (running()) {
        m_timer->stop();
        setRunning(false);
    }
}

void CounterImpl::reset()
{
    stop();
    setValue(0);
}

void CounterImpl::tick()
{
    int next = value() + 1;
    setValue(next);                           // propagates to all Replicas
    if (next >= m_target) {
        emit countReached(m_target);          // forwarded to all Replicas
        stop();
    }
}
```

### Source main.cpp

```cpp
// source/main.cpp
#include <QCoreApplication>
#include <QRemoteObjectHost>
#include "CounterImpl.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QRemoteObjectHost host(QUrl(QStringLiteral("local:counterService")));

    CounterImpl counter(50);  // target = 50
    host.enableRemoting(&counter);

    qInfo() << "Counter source running. Connect replica to local:counterService";
    return app.exec();
}
```

### Replica main.cpp

```cpp
// replica/main.cpp
#include <QCoreApplication>
#include <QRemoteObjectNode>
#include "rep_Counter_replica.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QRemoteObjectNode node;
    node.connectToNode(QUrl(QStringLiteral("local:counterService")));

    QSharedPointer<CounterReplica> counter(node.acquire<CounterReplica>());

    // ── Wait for first sync ──────────────────────────────────────────────
    QObject::connect(counter.data(), &CounterReplica::initialized, [&]() {
        qInfo() << "Connected! value =" << counter->value();
        counter->start();          // invoke remote slot
    });

    // ── Watch value changes ──────────────────────────────────────────────
    QObject::connect(counter.data(), &CounterReplica::valueChanged,
                     [&](int v) {
        qDebug() << "Counter:" << v
                 << (counter->running() ? "[running]" : "[stopped]");
    });

    // ── React to target reached ──────────────────────────────────────────
    QObject::connect(counter.data(), &CounterReplica::countReached,
                     [&](int target) {
        qInfo() << "Target" << target << "reached! Resetting in 2 s…";
        QTimer::singleShot(2000, counter.data(), [&]() {
            counter->reset();
            QTimer::singleShot(500, counter.data(), [&]() {
                counter->start();
            });
        });
    });

    return app.exec();
}
```

### Runtime Communication Diagram

```
  source process                                 replica process
  ══════════════                                 ═══════════════

  CounterImpl (val=0)
  QRemoteObjectHost
   "local:counterService"
        │
        │◄─── connectToNode() ─────────────────── QRemoteObjectNode
        │◄─── acquire<CounterReplica>() request ─ node.acquire()
        │
        ├──── INIT snapshot(val=0, running=false) ────────────────►
        │                                              initialized()
        │                                              counter->start() ──────►
        │◄──────────────────────────────── INVOKE start() ──────────
    tick():
    setValue(1)
        ├──── PROP_CHANGE value=1 ─────────────────────────────────►
        │                                              valueChanged(1)
    ...200ms...
    setValue(50)
        ├──── PROP_CHANGE value=50 ────────────────────────────────►
        │                                              valueChanged(50)
    emit countReached(50)
        ├──── SIGNAL countReached(50) ─────────────────────────────►
        │                                              countReached(50)
        │                                              [2 s delay]
        │◄──────────────────────────────── INVOKE reset() ──────────
    setValue(0)
    setRunning(false)
        ├──── PROP_CHANGE value=0 ─────────────────────────────────►
        ├──── PROP_CHANGE running=false ───────────────────────────►
```

---

## Network Distribution Example

To distribute across machines, switch `local:` to `tcp:`.

```cpp
// ── Source side (server machine, e.g. 192.168.1.10) ─────────────────────
QRemoteObjectHost host(QUrl(QStringLiteral("tcp://0.0.0.0:9999")));
TemperatureSensorImpl sensor;
host.enableRemoting(&sensor);

// ── Replica side (client machine) ────────────────────────────────────────
QRemoteObjectNode node;
node.connectToNode(QUrl(QStringLiteral("tcp://192.168.1.10:9999")));
auto replica = QSharedPointer<TemperatureSensorReplica>(
    node.acquire<TemperatureSensorReplica>()
);
```

### Multi-Node Topology

```
        ┌──────────────────────────────────────────────────────────┐
        │                  Registry Node                           │
        │           QRemoteObjectRegistryHost                      │
        │           tcp://0.0.0.0:11000                            │
        │                                                          │
        │   Registry: { "TemperatureSensor" → tcp://10.0.0.2:9000 }│
        │              { "Counter"          → tcp://10.0.0.3:9001 }│
        └───────────────────────┬──────────────────────────────────┘
                                │
              ┌─────────────────┴─────────────────┐
              │                                   │
  ┌───────────▼────────────┐          ┌───────────▼────────────┐
  │  Source Node A         │          │  Source Node B         │
  │  10.0.0.2:9000         │          │  10.0.0.3:9001         │
  │                        │          │                        │
  │  TemperatureSensorImpl │          │  CounterImpl           │
  └────────────────────────┘          └────────────────────────┘

              ┌─────────────────────────────────┐
              │  Client Node (any machine)      │
              │                                 │
              │  node.setRegistryUrl(           │
              │    "tcp://10.0.0.1:11000")      │
              │                                 │
              │  // Lookup routed automatically │
              │  auto t = node.acquire<         │
              │    TemperatureSensorReplica>(); │
              │  auto c = node.acquire<         │
              │    CounterReplica>();           │
              └─────────────────────────────────┘
```

### Registry Host Setup

```cpp
// registry_main.cpp
#include <QCoreApplication>
#include <QRemoteObjectRegistryHost>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // The registry allows Sources to advertise themselves;
    // Replicas discover the actual host URL automatically.
    QRemoteObjectRegistryHost registry(
        QUrl(QStringLiteral("tcp://0.0.0.0:11000"))
    );

    qInfo() << "Registry running on tcp://0.0.0.0:11000";
    return app.exec();
}

// source_a_main.cpp  (TemperatureSensor source)
#include <QRemoteObjectHost>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QRemoteObjectHost host(
        QUrl(QStringLiteral("tcp://0.0.0.0:9000")),     // own address
        QUrl(QStringLiteral("tcp://10.0.0.1:11000"))    // registry
    );

    TemperatureSensorImpl sensor;
    host.enableRemoting(&sensor);
    return app.exec();
}

// client_main.cpp
int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QRemoteObjectNode node(QUrl(QStringLiteral("tcp://10.0.0.1:11000")));

    // acquire() routes through registry to find the correct host automatically
    auto replica = QSharedPointer<TemperatureSensorReplica>(
        node.acquire<TemperatureSensorReplica>()
    );
    return app.exec();
}
```

---

## Dynamic Replicas

When no `.rep` file is available (e.g. third-party source), a **dynamic replica** can be used.
Properties and signals are accessed by name at runtime via `QVariant`.

```cpp
// dynamic_replica.cpp
#include <QCoreApplication>
#include <QRemoteObjectNode>
#include <QRemoteObjectDynamicReplica>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QRemoteObjectNode node;
    node.connectToNode(QUrl(QStringLiteral("local:sensorService")));

    // acquireDynamic() returns QRemoteObjectDynamicReplica*
    QRemoteObjectDynamicReplica *replica =
        node.acquireDynamic(QStringLiteral("TemperatureSensor"));

    // Wait for initialisation — introspect at runtime
    QObject::connect(
        replica, &QRemoteObjectDynamicReplica::initialized,
        [replica]() {
            qDebug() << "Dynamic replica ready";

            // Read property by name
            QVariant temp = replica->property("temperature");
            qDebug() << "temperature =" << temp.toFloat();

            // Connect to signal by name
            int sigIdx = replica->metaObject()->indexOfSignal(
                "temperatureChanged(float)"
            );
            // Use QMetaObject::connect or a lambda-based adapter
        }
    );

    // Property notification via NOTIFY mechanism
    QObject::connect(
        replica, &QRemoteObjectDynamicReplica::propertyChanged,
        [replica](const QString &name, const QVariant &val) {
            qDebug() << "Property changed:" << name << "=" << val;
        }
    );

    return app.exec();
}
```

---

## POD Types and Custom Types

Custom value types used in `.rep` files must be serialisable via `QDataStream`.

### Declaring a POD in `.rep`

```
// In the .rep file — single-line macro expansion generates a Q_GADGET struct
POD GeoLocation(double latitude, double longitude, float altitude, QString label)

class AssetTracker
{
    PROP(GeoLocation position)
    SIGNAL(geofenceViolation(GeoLocation pos, QString zone))
    SLOT(void updatePosition(GeoLocation pos))
}
```

### Custom Q_GADGET Type

For types too complex for `POD`, define them manually and register them:

```cpp
// GeoLocation.h
#pragma once
#include <QtCore>

class GeoLocation
{
    Q_GADGET
    Q_PROPERTY(double latitude  MEMBER m_lat)
    Q_PROPERTY(double longitude MEMBER m_lon)
    Q_PROPERTY(float  altitude  MEMBER m_alt)
    Q_PROPERTY(QString label    MEMBER m_label)

public:
    GeoLocation() = default;
    GeoLocation(double lat, double lon, float alt, QString lbl)
        : m_lat(lat), m_lon(lon), m_alt(alt), m_label(std::move(lbl)) {}

    double  latitude()  const { return m_lat;   }
    double  longitude() const { return m_lon;   }
    float   altitude()  const { return m_alt;   }
    QString label()     const { return m_label; }

private:
    double  m_lat{0.0};
    double  m_lon{0.0};
    float   m_alt{0.0f};
    QString m_label;
};

// QDataStream operators — REQUIRED for QtRO serialisation
inline QDataStream &operator<<(QDataStream &out, const GeoLocation &g)
{
    return out << g.latitude() << g.longitude() << g.altitude() << g.label();
}
inline QDataStream &operator>>(QDataStream &in, GeoLocation &g)
{
    double lat, lon; float alt; QString lbl;
    in >> lat >> lon >> alt >> lbl;
    g = GeoLocation(lat, lon, alt, lbl);
    return in;
}

// Registration — call once in main() before any QtRO usage
// qRegisterMetaType<GeoLocation>();
```

```cpp
// main.cpp registration
#include "GeoLocation.h"
#include <QRemoteObjectNode>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    qRegisterMetaType<GeoLocation>();   // ← enables QVariant and QDataStream use
    // ... rest of setup
    return app.exec();
}
```

---

## Models: QAbstractItemModel over QtRO

QtRO can share an entire `QAbstractItemModel` (including hierarchy) across processes.

```cpp
// source: share an existing model
QStringListModel *model = new QStringListModel(
    {"Alpha", "Beta", "Gamma", "Delta"}, &host
);
model->setObjectName("sharedList");
host.enableRemoting(model, QStringLiteral("sharedList"));

// replica: obtain a proxy model
QAbstractItemModelReplica *remoteModel =
    node.acquireModel(QStringLiteral("sharedList"));

// Use it directly in a view — no special handling needed
QListView *view = new QListView;
view->setModel(remoteModel);

// The proxy model fires the standard Qt model signals
// (rowsInserted, dataChanged, etc.) as the source changes
QObject::connect(
    remoteModel, &QAbstractItemModelReplica::initialized,
    [remoteModel, view]() {
        qDebug() << "Model rows:" << remoteModel->rowCount();
        view->show();
    }
);
```

---

## Error Handling and Reconnection

```cpp
// ── Monitor Replica state ────────────────────────────────────────────────
QObject::connect(
    replica.data(), &TemperatureSensorReplica::stateChanged,
    [](QRemoteObjectReplica::State newState,
       QRemoteObjectReplica::State oldState)
    {
        switch (newState) {
        case QRemoteObjectReplica::Uninitialized:
            qWarning() << "Replica: waiting for source…";
            break;
        case QRemoteObjectReplica::Default:
            qWarning() << "Replica: connection lost — using default values";
            break;
        case QRemoteObjectReplica::Valid:
            qInfo() << "Replica: fully synchronised";
            break;
        case QRemoteObjectReplica::SignatureMismatch:
            qCritical() << "Replica: API mismatch — incompatible versions!";
            break;
        case QRemoteObjectReplica::SuspendedHeartbeat:
            qWarning() << "Replica: heartbeat suspended";
            break;
        }
    }
);

// ── Node error handling ──────────────────────────────────────────────────
QObject::connect(
    &node, &QRemoteObjectNode::error,
    [](QRemoteObjectNode::ErrorCode code) {
        qCritical() << "Node error:" << code;
    }
);

// ── Automatic reconnection ───────────────────────────────────────────────
// QRemoteObjectNode handles reconnection automatically when the Source
// host comes back online. The Replica transitions:
//
//   Valid  ──(source dies)──►  Default  ──(source returns)──►  Valid
//
// Default state: property getters return last-known (or default) values.
// Applications should guard against Default state in UI:

void MyWidget::updateDisplay()
{
    if (m_replica->state() != QRemoteObjectReplica::Valid) {
        ui->statusLabel->setText("⚠ Disconnected");
        ui->valueLabel->setEnabled(false);
        return;
    }
    ui->valueLabel->setText(
        QString::number(m_replica->temperature(), 'f', 1)
        + " " + m_replica->unit()
    );
}
```

### State Transition Diagram

```
  ┌──────────────┐
  │ Uninitialized│◄─────────────────────────────── acquire() called
  └──────┬───────┘
         │ Source responds with snapshot
         ▼
  ┌──────────────┐    Source dies        ┌──────────────┐
  │    Valid     │──────────────────────►│   Default    │
  │  (in sync)   │◄──────────────────────│ (stale data) │
  └──────────────┘    Source returns     └──────────────┘
         │
         │ API signature mismatch
         ▼
  ┌────────────────────┐
  │  SignatureMismatch  │  (terminal — must re-acquire)
  └────────────────────┘
```

---

## Qt Remote Objects vs. Other IPC Approaches

```
  ┌─────────────────────┬────────┬───────────┬──────────┬───────────┐
  │ Feature             │ QtRO   │ Qt D-Bus  │ Raw TCP  │ Shared Mem│
  ├─────────────────────┼────────┼───────────┼──────────┼───────────┤
  │ Code generation     │  Yes   │  Yes      │  No      │  No       │
  │ Property sync       │  Auto  │  Manual   │  Manual  │  Manual   │
  │ Cross-machine       │  Yes   │  No       │  Yes     │  No       │
  │ QObject API         │  Yes   │  Partial  │  No      │  No       │
  │ Model sharing       │  Yes   │  No       │  No      │  No       │
  │ Auto-reconnect      │  Yes   │  No       │  No      │  N/A      │
  │ Type safety         │  High  │  Medium   │  Low     │  Low      │
  │ Linux only          │  No    │  Yes      │  No      │  No       │
  │ Overhead            │  Low   │  Medium   │  Custom  │  Very low │
  └─────────────────────┴────────┴───────────┴──────────┴───────────┘
```

---

## Summary

Qt Remote Objects provides a **high-level, QObject-native IPC framework** built around the
*Source / Replica* paradigm. The key points to take away:

**Architecture:** A **Source** object lives in one process or machine; any number of **Replica**
objects live in others. Replicas mirror the Source's properties automatically and forward slot
calls back to the Source transparently.

**IDL-first workflow:** The `.rep` file is the contract. The **repc** compiler generates both the
Source base class (`*SimpleSource`) and the `*Replica` class, keeping both sides in sync at
compile time and preventing API drift.

**Transport flexibility:** Switching from local (IPC socket) to TCP (network) requires changing
only the URL string — application code is transport-agnostic. The `QRemoteObjectRegistryHost`
enables dynamic service discovery across multiple nodes.

**Resilience:** Replicas automatically re-synchronise when a Source reconnects. The `Default`
state allows applications to degrade gracefully while disconnected, and the `stateChanged` signal
provides hooks for UI feedback.

**Beyond properties/signals/slots:** Entire `QAbstractItemModel` instances can be shared across
processes, making QtRO suitable for sharing live data models (e.g. log views, sensor tables) with
no additional serialisation code.

**Caveats:**
- Every custom type used in `.rep` must have `QDataStream` operators and be registered with
  `qRegisterMetaType<T>()`.
- Remote slot invocations are **asynchronous** by default; use `QRemoteObjectPendingReply<T>` and
  `QRemoteObjectPendingCallWatcher` for return values.
- There is no built-in authentication or encryption in the default TCP backend; use the SSL
  transport backend (`QSslServer` integration) for secure deployments.
- API changes to a `.rep` file break existing compiled Replicas — version your interfaces
  carefully in production.

```
  QtRO at a glance:
  ┌────────────────────────────────────────────────────────────────┐
  │  .rep file  ──repc──►  *SimpleSource + *Replica headers        │
  │                                                                │
  │  Source process           Replica process(es)                  │
  │  ──────────────           ─────────────────                    │
  │  Implement SimpleSource   acquire<*Replica>()                  │
  │  QRemoteObjectHost        QRemoteObjectNode                    │
  │  enableRemoting(&obj)     connectToNode(url)                   │
  │                                                                │
  │  Transport: local:// · tcp:// · ssl:// · custom                │
  │  Discovery: QRemoteObjectRegistryHost (optional)               │
  └────────────────────────────────────────────────────────────────┘
```