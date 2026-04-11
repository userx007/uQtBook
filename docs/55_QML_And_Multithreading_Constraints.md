Now I'll create the detailed markdown document:The document covers the full topic across these sections:

**1. The GUI Thread Rule** — explains *why* QML objects are engine-owned and non-thread-safe, with an ASCII diagram showing the separation between the GUI thread (where the QQmlEngine lives) and worker threads, plus a code example of the forbidden pattern.

**2. WorkerScript: Background JavaScript** — covers the `WorkerScript {}` element in depth, including a basic compute example (Sieve of Eratosthenes), and the `ListModel` integration pattern with `model.sync()`.

**3. The Messaging API** — shows the structured-clone flow with an ASCII data-flow diagram, allowed/forbidden message types, and a progress-reporting pattern using multiple messages during a long operation.

**4. C++ Integration** — demonstrates two C++ patterns: `QtConcurrent::run` with `QMetaObject::invokeMethod(Qt::QueuedConnection)` for ad-hoc workers, and the `moveToThread` pattern for long-lived workers. Includes full `.h` / `.cpp` / `.qml` triads.

**5. Advanced Patterns** — a comprehensive thread-affinity ASCII diagram, and a `QMutex`-based shared buffer with a QML `Timer` for safe polling.

**6. Common Pitfalls** — four concrete pitfalls with ASCII cause/solution diagrams and corrected code.

**7. Summary** — a quick-reference ASCII table of safe approaches vs. forbidden patterns.

# 55. QML & Multithreading Constraints

---

## Table of Contents

1. [Introduction](#introduction)
2. [The GUI Thread Rule](#the-gui-thread-rule)
3. [WorkerScript: Background JavaScript](#workerscript-background-javascript)
4. [The Messaging API](#the-messaging-api)
5. [C++ Integration: QThread with QML](#c-integration-qthread-with-qml)
6. [Advanced Patterns](#advanced-patterns)
7. [Common Pitfalls & Solutions](#common-pitfalls--solutions)
8. [Summary](#summary)

---

## Introduction

Qt Quick (QML) provides a declarative UI framework that runs primarily on the **GUI thread** (also called the main thread). Understanding the threading constraints in QML is critical for building responsive, crash-free applications. Unlike traditional Qt Widgets, where worker threads can more easily interact with the model layer, QML imposes strict rules about which thread may touch QML objects.

This document covers:

- Why QML objects must only be accessed from the GUI thread
- How to use `WorkerScript {}` for background JavaScript execution
- The messaging API between `WorkerScript` and the main QML thread
- C++ integration patterns using `QThread`, `QObject`, and signals/slots

---

## The GUI Thread Rule

### Why QML Objects Are GUI-Thread-Only

QML objects are managed by the **QML engine** (`QQmlEngine`), which is not thread-safe. Every QML object — including all `Item`, `Rectangle`, `ListView`, model objects, and JavaScript closures — lives on the thread that owns the engine. Touching these objects from any other thread leads to:

- Race conditions on internal reference counts
- Heap corruption
- Silent data corruption
- Application crashes (often non-deterministic)

```
  ┌─────────────────────────────────────────────────────────────┐
  │                       PROCESS MEMORY                        │
  │                                                             │
  │  ┌──────────────────────────────────┐                       │
  │  │          GUI THREAD              │  <- QML Engine lives  │
  │  │                                  │     here ONLY         │
  │  │  QQmlEngine                      │                       │
  │  │    └─ QQmlContext                │                       │
  │  │         └─ QML Objects           │                       │
  │  │              ├─ Rectangle {}     │                       │
  │  │              ├─ ListView {}      │                       │
  │  │              ├─ TextInput {}     │                       │
  │  │              └─ JS closures      │                       │
  │  │                                  │                       │
  │  │  ✅ Safe to access here          │                       │
  │  └──────────────────────────────────┘                       │
  │                                                             │
  │  ┌──────────────────────────────────┐                       │
  │  │       WORKER THREAD(S)           │                       │
  │  │                                  │                       │
  │  │  QThread / std::thread           │                       │
  │  │    └─ C++ objects (own only)     │                       │
  │  │                                  │                       │
  │  │  ❌ Must NOT touch QML objects   │                       │
  │  │  ❌ Must NOT call QML methods    │                       │
  │  │  ✅ May emit Qt signals          │                       │
  │  └──────────────────────────────────┘                       │
  │                                                             │
  └─────────────────────────────────────────────────────────────┘
```

### The Event Loop Connection

QML's property binding system and signal/slot connections are driven by the **Qt event loop** on the GUI thread. If a binding is evaluated from a foreign thread, it may read partially updated state, causing visual glitches or crashes.

```cpp
// main.cpp — The QML engine must be created on the GUI thread
#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // QQmlApplicationEngine is created here — on the main (GUI) thread.
    // All QML objects instantiated by this engine share this thread affinity.
    QQmlApplicationEngine engine;

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    if (engine.rootObjects().isEmpty())
        return -1;

    return app.exec(); // Runs the GUI event loop
}
```

### Demonstrating the Violation (What NOT to Do)

```cpp
// ❌ WRONG — Never access QML properties from a worker thread
#include <QThread>
#include <QQmlProperty>
#include <QObject>

class BadWorker : public QThread
{
    Q_OBJECT
public:
    explicit BadWorker(QObject *qmlItem, QObject *parent = nullptr)
        : QThread(parent), m_item(qmlItem) {}

protected:
    void run() override
    {
        // CRASH RISK: QQmlProperty::write is NOT thread-safe.
        // This touches the QML engine's internals from a foreign thread.
        QQmlProperty::write(m_item, "text", QString("Updated from thread")); // ❌ WRONG
    }

private:
    QObject *m_item; // Pointer to a QML object — forbidden to use off-thread
};
```

---

## WorkerScript: Background JavaScript

### Overview

`WorkerScript` is Qt Quick's built-in mechanism for running JavaScript in a **dedicated worker thread** without blocking the GUI. It provides a sandboxed JS environment that cannot directly access QML objects, enforcing the GUI-thread safety rule at the language level.

```
  ┌───────────────────────────────────────────────────────────┐
  │                     QML APPLICATION                       │
  │                                                           │
  │  ┌────────────────────────┐   sendMessage()               │
  │  │      GUI THREAD        │ ─────────────────────────┐    │
  │  │                        │                          ▼    │
  │  │  Rectangle {           │              ┌───────────────┐│
  │  │    WorkerScript {      │              │ WORKER THREAD ││
  │  │      id: worker        │              │               ││
  │  │      source: "bg.js"   │              │  bg.js        ││
  │  │                        │              │  onMessage()  ││
  │  │      onMessage:        │ ◄────────────│  sendMessage()││
  │  │        handleResult()  │ sendMessage()│               ││
  │  │    }                   │              └───────────────┘│
  │  │  }                     │                               │
  │  └────────────────────────┘                               │
  │                                                           │
  └───────────────────────────────────────────────────────────┘
```

### Basic WorkerScript Setup

**QML side (`main.qml`):**

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true
    width: 480
    height: 320
    title: "WorkerScript Demo"

    Column {
        anchors.centerIn: parent
        spacing: 16

        Text {
            id: resultLabel
            text: "Result will appear here"
            font.pixelSize: 18
        }

        Button {
            text: "Start Heavy Computation"
            onClicked: {
                busyIndicator.running = true
                resultLabel.text = "Computing..."

                // Send a message to the worker thread
                // The message must be a plain JS value or object (no QML objects!)
                worker.sendMessage({
                    task: "computePrimes",
                    limit: 500000
                })
            }
        }

        BusyIndicator {
            id: busyIndicator
            running: false
        }

        // WorkerScript element — declares the background script
        WorkerScript {
            id: worker
            source: "worker.js"   // Path to the JS file running in the worker thread

            // This handler is called on the GUI thread when the worker sends back a result
            onMessage: function(messageObject) {
                busyIndicator.running = false
                resultLabel.text = "Found " + messageObject.count +
                                   " primes in " + messageObject.elapsed + " ms"
            }
        }
    }
}
```

**Worker script (`worker.js`):**

```javascript
// worker.js — runs in the WorkerScript thread
// This file has NO access to QML objects, the DOM, or Qt Quick items.
// It communicates only through sendMessage().

WorkerScript.onMessage = function(message) {
    if (message.task === "computePrimes") {
        var start = Date.now();
        var count = sievePrimes(message.limit);
        var elapsed = Date.now() - start;

        // Send result back to the GUI thread
        // Again, only plain JS values — no QML objects
        WorkerScript.sendMessage({
            count: count,
            elapsed: elapsed
        });
    }
};

function sievePrimes(limit) {
    // Sieve of Eratosthenes — CPU-intensive, safe to run off the GUI thread
    var sieve = new Array(limit + 1).fill(true);
    sieve[0] = sieve[1] = false;

    for (var i = 2; i * i <= limit; i++) {
        if (sieve[i]) {
            for (var j = i * i; j <= limit; j += i) {
                sieve[j] = false;
            }
        }
    }

    var count = 0;
    for (var k = 2; k <= limit; k++) {
        if (sieve[k]) count++;
    }
    return count;
}
```

### WorkerScript with ListModel

The most common real-world use of `WorkerScript` is populating a `ListModel` from a worker thread. Qt explicitly supports this via the `WorkerScript` / `ListModel` integration.

```qml
// DataLoader.qml
import QtQuick 2.15

Item {
    id: root

    ListModel {
        id: dataModel
    }

    ListView {
        width: parent.width
        height: parent.height
        model: dataModel

        delegate: Rectangle {
            width: ListView.view.width
            height: 48
            color: index % 2 === 0 ? "#f0f4ff" : "#ffffff"

            Text {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 12
                text: model.name + " — Score: " + model.score
            }
        }
    }

    WorkerScript {
        id: loader
        source: "dataLoader.js"

        onMessage: function(msg) {
            if (msg.action === "done") {
                console.log("Loaded", msg.count, "records")
            }
        }
    }

    Component.onCompleted: {
        // Pass the ListModel by reference — this is the ONE exception
        // WorkerScript can receive and mutate a ListModel safely
        loader.sendMessage({ action: "load", model: dataModel })
    }
}
```

```javascript
// dataLoader.js
WorkerScript.onMessage = function(msg) {
    if (msg.action === "load") {
        var model = msg.model; // ListModel reference — safe to use here

        // Simulate loading 1000 records from a data source
        var records = generateRecords(1000);

        // Batch append to minimize GUI thread wakeups
        model.sync(); // Required before modifying
        for (var i = 0; i < records.length; i++) {
            model.append(records[i]);
        }
        model.sync(); // Commit changes back to the GUI thread's ListModel

        WorkerScript.sendMessage({ action: "done", count: records.length });
    }
};

function generateRecords(n) {
    var result = [];
    for (var i = 0; i < n; i++) {
        result.push({
            name: "Item " + (i + 1),
            score: Math.floor(Math.random() * 100)
        });
    }
    return result;
}
```

---

## The Messaging API

### Message Passing Rules

Communication between the GUI thread and a `WorkerScript` follows a strict **structured clone** model — similar to the Web Workers API in browsers.

```
  GUI THREAD                              WORKER THREAD
  ─────────────────────────────────────────────────────

  worker.sendMessage(value)
         │
         │  [structured clone — deep copy]
         │
         └──────────────────────────────► WorkerScript.onMessage(copy)
                                                  │
                                    WorkerScript.sendMessage(result)
                                                  │
                                    [structured clone — deep copy]
                                                  │
  WorkerScript.onMessage: ◄───────────────────────┘
    function(resultCopy) { ... }

  ─────────────────────────────────────────────────────
  Allowed types in messages:
    ✅ Number, String, Boolean, null, undefined
    ✅ Plain objects  {}
    ✅ Arrays         []
    ✅ ListModel reference (special Qt extension)
    ❌ QML Item, Rectangle, etc.
    ❌ Functions
    ❌ Qt C++ QObject pointers
```

### Progress Reporting Pattern

Workers can send **multiple messages** back to the GUI thread during a long operation, enabling progress bars:

```qml
// ProgressDemo.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true; width: 480; height: 240

    Column {
        anchors.centerIn: parent
        spacing: 12
        width: parent.width * 0.8

        ProgressBar {
            id: progressBar
            width: parent.width
            from: 0; to: 100; value: 0
        }

        Label {
            id: statusLabel
            text: "Ready"
        }

        Button {
            text: "Process 10 000 items"
            onClicked: {
                progressBar.value = 0
                worker.sendMessage({ action: "process", total: 10000 })
            }
        }

        WorkerScript {
            id: worker
            source: "progressWorker.js"

            onMessage: function(msg) {
                if (msg.type === "progress") {
                    progressBar.value = msg.percent
                    statusLabel.text = "Processing... " + msg.percent.toFixed(1) + "%"
                } else if (msg.type === "done") {
                    statusLabel.text = "Done! Result: " + msg.result
                }
            }
        }
    }
}
```

```javascript
// progressWorker.js
WorkerScript.onMessage = function(msg) {
    if (msg.action !== "process") return;

    var total = msg.total;
    var sum = 0;
    var reportInterval = Math.floor(total / 100); // Report every 1%

    for (var i = 1; i <= total; i++) {
        sum += Math.sqrt(i); // Simulate work

        if (i % reportInterval === 0) {
            WorkerScript.sendMessage({
                type: "progress",
                percent: (i / total) * 100
            });
        }
    }

    WorkerScript.sendMessage({
        type: "done",
        result: sum.toFixed(2)
    });
};
```

---

## C++ Integration: QThread with QML

While `WorkerScript` handles JS-based work, real applications often need C++ worker threads exposed to QML via `QObject`-based types registered with the engine.

### Signal-Based Bridge Pattern

The correct pattern is: **worker emits signals → queued connections deliver to GUI thread → QML slots update UI**.

```cpp
// DataProcessor.h — C++ worker object
#pragma once
#include <QObject>
#include <QString>
#include <QVector>

class DataProcessor : public QObject
{
    Q_OBJECT

    // Q_PROPERTY exposes state to QML — must only be read/written on GUI thread
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(int  progress READ progress NOTIFY progressChanged)

public:
    explicit DataProcessor(QObject *parent = nullptr);

    bool busy()     const { return m_busy; }
    int  progress() const { return m_progress; }

    // Q_INVOKABLE — callable from QML (always on GUI thread)
    Q_INVOKABLE void startProcessing(const QStringList &items);

signals:
    void busyChanged();
    void progressChanged();
    void resultReady(const QString &summary);
    void errorOccurred(const QString &message);

private slots:
    // These run on the worker thread
    void doProcessing(const QStringList &items);

private:
    void setBusy(bool busy);
    void setProgress(int progress);

    bool m_busy     = false;
    int  m_progress = 0;
};
```

```cpp
// DataProcessor.cpp
#include "DataProcessor.h"
#include <QThread>
#include <QMetaObject>
#include <QtConcurrent/QtConcurrent>

DataProcessor::DataProcessor(QObject *parent)
    : QObject(parent)
{}

void DataProcessor::startProcessing(const QStringList &items)
{
    // Called from QML (GUI thread). Spin up work in a thread pool.
    if (m_busy) return;

    setBusy(true);
    setProgress(0);

    // QtConcurrent::run executes on a QThreadPool thread.
    // We capture 'this' and 'items' by value for thread safety.
    QtConcurrent::run([this, items]() {
        doProcessing(items);
    });
}

void DataProcessor::doProcessing(const QStringList &items)
{
    // ⚠️  We are now on a worker thread.
    // NEVER touch QML objects or call setProperty on QML items here.
    // Use Qt signals — they are delivered via queued connection to GUI thread.

    int total = items.size();
    QString summary;

    for (int i = 0; i < total; i++) {
        // Simulate per-item work
        QThread::msleep(5);
        summary += items[i].toUpper() + "\n";

        int pct = static_cast<int>((i + 1) * 100.0 / total);

        // Emit signal — Qt's event system delivers this to the GUI thread
        // via a queued connection because DataProcessor lives on the GUI thread.
        emit progressChanged();
        // We need to update m_progress safely; use invokeMethod for property mutations:
        QMetaObject::invokeMethod(this, [this, pct]() {
            // This lambda runs on the GUI thread
            if (m_progress != pct) {
                m_progress = pct;
                emit progressChanged();
            }
        }, Qt::QueuedConnection);
    }

    // Deliver final result to GUI thread
    QMetaObject::invokeMethod(this, [this, summary]() {
        emit resultReady(summary.trimmed());
        setBusy(false);
    }, Qt::QueuedConnection);
}

void DataProcessor::setBusy(bool busy)
{
    // Must be called on GUI thread
    if (m_busy != busy) {
        m_busy = busy;
        emit busyChanged();
    }
}

void DataProcessor::setProgress(int progress)
{
    if (m_progress != progress) {
        m_progress = progress;
        emit progressChanged();
    }
}
```

```cpp
// main.cpp — Register C++ type with QML engine
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "DataProcessor.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Register as a singleton available to all QML files
    DataProcessor processor;
    engine.rootContext()->setContextProperty("dataProcessor", &processor);

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

```qml
// main.qml — Consuming the C++ worker from QML
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true; width: 480; height: 320

    Column {
        anchors.centerIn: parent
        spacing: 12
        width: parent.width * 0.8

        Label {
            text: dataProcessor.busy ? "Working..." : "Idle"
            font.bold: true
        }

        ProgressBar {
            width: parent.width
            value: dataProcessor.progress / 100.0   // binding — updated via signal
        }

        Button {
            text: "Process"
            enabled: !dataProcessor.busy
            onClicked: {
                dataProcessor.startProcessing(["alpha", "beta", "gamma", "delta"])
            }
        }

        Connections {
            target: dataProcessor
            function onResultReady(summary) {
                resultText.text = summary
            }
        }

        TextArea {
            id: resultText
            width: parent.width
            readOnly: true
            placeholderText: "Results appear here..."
        }
    }
}
```

### QThread with moveToThread Pattern

For long-lived workers, use `QObject::moveToThread()`:

```cpp
// LongRunningWorker.h
#pragma once
#include <QObject>

class LongRunningWorker : public QObject
{
    Q_OBJECT
public:
    explicit LongRunningWorker(QObject *parent = nullptr);

public slots:
    void start();   // Connected from GUI thread; runs on worker thread after move
    void stop();

signals:
    void progress(int percent);
    void finished(const QString &result);

private:
    bool m_stop = false;
};
```

```cpp
// ThreadManager.cpp — Sets up the worker on a dedicated thread
#include <QThread>
#include <QObject>
#include "LongRunningWorker.h"

class ThreadManager : public QObject
{
    Q_OBJECT
public:
    explicit ThreadManager(QObject *parent = nullptr) : QObject(parent)
    {
        auto *worker = new LongRunningWorker;
        auto *thread = new QThread(this);

        // Move the worker object to the new thread.
        // After this, all slot calls on 'worker' execute on 'thread'.
        worker->moveToThread(thread);

        //
        //  Connection topology:
        //
        //  GUI Thread                     Worker Thread
        //  ──────────────────             ──────────────────────────
        //  this (ThreadManager)           worker (LongRunningWorker)
        //       │                                  │
        //       │ [QueuedConnection]               │
        //       ├──startRequested ──────────────► start()
        //       │                                  │
        //       │ [QueuedConnection]               │
        //       ◄── progress(int) ─────────────────┤
        //       ◄── finished(str) ─────────────────┘
        //

        connect(this, &ThreadManager::startRequested,
                worker, &LongRunningWorker::start,
                Qt::QueuedConnection);

        connect(worker, &LongRunningWorker::progress,
                this,   &ThreadManager::onProgress,
                Qt::QueuedConnection);

        connect(worker,  &LongRunningWorker::finished,
                thread,  &QThread::quit);

        connect(thread,  &QThread::finished,
                worker,  &QObject::deleteLater);

        thread->start();
    }

signals:
    void startRequested();

private slots:
    void onProgress(int percent) {
        // Safely running on GUI thread — can update QML properties
        qDebug() << "Progress:" << percent;
    }
};
```

---

## Advanced Patterns

### Thread-Affinity Diagram

```
  ┌──────────────────────────────────────────────────────────────────┐
  │                   THREAD AFFINITY OVERVIEW                       │
  │                                                                  │
  │  ┌──────────────────────────────────────────────────────────┐    │
  │  │  GUI / Main Thread                                       │    │
  │  │                                                          │    │
  │  │   QQmlEngine ──► QML objects (Items, Models, JS)         │    │
  │  │   QEventLoop  ──► Processes signals, timers, input       │    │
  │  │   QML Property bindings ──► Evaluated here only          │    │
  │  │   WorkerScript (onMessage handler) ──► Runs here         │    │
  │  │   C++ Q_INVOKABLE methods ──► Called here                │    │
  │  └─────────────────┬────────────────────────────────────────┘    │
  │                    │  Qt::QueuedConnection (thread-safe signals) │
  │          ┌─────────┴──────────┬──────────────────────┐           │
  │          ▼                    ▼                      ▼           │
  │  ┌──────────────┐  ┌──────────────────┐  ┌──────────────────┐    │
  │  │ WorkerScript │  │   QThread #1     │  │   QThreadPool    │    │
  │  │   Thread     │  │  (moveToThread)  │  │  (QtConcurrent)  │    │
  │  │              │  │                  │  │                  │    │
  │  │ bg.js runs   │  │ Worker QObject   │  │ Lambda / Functor │    │
  │  │ here         │  │ slots run here   │  │ runs here        │    │
  │  │              │  │                  │  │                  │    │
  │  │ No QML       │  │ No QML access    │  │ No QML access    │    │
  │  │ access       │  │ Use signals only │  │ Use invokeMethod │    │
  │  └──────────────┘  └──────────────────┘  └──────────────────┘    │
  └──────────────────────────────────────────────────────────────────┘
```

### Using QMutex for Shared C++ State

When C++ objects (not QML objects) are shared between threads:

```cpp
// SharedBuffer.h — Thread-safe C++ buffer for passing data to QML
#pragma once
#include <QObject>
#include <QMutex>
#include <QWaitCondition>
#include <QVector>

class SharedBuffer : public QObject
{
    Q_OBJECT
public:
    explicit SharedBuffer(QObject *parent = nullptr) : QObject(parent) {}

    // Called from worker thread — appends data safely
    void append(double value)
    {
        QMutexLocker locker(&m_mutex);
        m_data.append(value);
        m_condition.wakeOne();
    }

    // Called from GUI thread to drain buffer for display
    QVector<double> drain()
    {
        QMutexLocker locker(&m_mutex);
        QVector<double> copy = m_data;
        m_data.clear();
        return copy;
    }

    // Called from worker — blocks until buffer is consumed
    void waitForDrain(int maxSize)
    {
        QMutexLocker locker(&m_mutex);
        while (m_data.size() >= maxSize) {
            m_condition.wait(&m_mutex);
        }
    }

private:
    QMutex         m_mutex;
    QWaitCondition m_condition;
    QVector<double> m_data;
};
```

```qml
// RealTimeChart.qml — Drain shared buffer via a Timer
import QtQuick 2.15

Item {
    property var dataPoints: []

    Timer {
        interval: 50    // Poll every 50 ms on GUI thread — safe
        running: true
        repeat: true
        onTriggered: {
            // C++ drain() is thread-safe; returns a plain JS-compatible value
            var newData = sharedBuffer.drain()
            if (newData.length > 0) {
                dataPoints = dataPoints.concat(newData).slice(-200)
                canvas.requestPaint()
            }
        }
    }

    Canvas {
        id: canvas
        anchors.fill: parent
        onPaint: {
            // Draw dataPoints as a simple line chart
            var ctx = getContext("2d")
            ctx.clearRect(0, 0, width, height)
            ctx.strokeStyle = "#2196F3"
            ctx.lineWidth = 2
            ctx.beginPath()
            for (var i = 0; i < dataPoints.length; i++) {
                var x = (i / dataPoints.length) * width
                var y = height - (dataPoints[i] / 100) * height
                if (i === 0) ctx.moveTo(x, y)
                else ctx.lineTo(x, y)
            }
            ctx.stroke()
        }
    }
}
```

---

## Common Pitfalls & Solutions

### Pitfall 1 — Accessing QML Objects from C++ Worker Threads

```
  ❌ PROBLEM:
  ────────────────────────────────────────────────────────
  Worker Thread                  GUI Thread
       │                              │
       │  QQmlProperty::write(item)   │  QML engine updating
       ├─────────────────────────────►│  bindings...
       │   ^── Race condition!        │
       │   ^── Possible crash         │
  ────────────────────────────────────────────────────────

  ✅ SOLUTION: Use QMetaObject::invokeMethod with Qt::QueuedConnection
  ────────────────────────────────────────────────────────
  Worker Thread                  GUI Thread
       │                              │
       │  invokeMethod(Qt::Queued)    │
       ├──── posts event ────────────►│
       │                              │  Event loop picks up
       │                              │  → lambda runs here
       │                              │  → QML property set safely
  ────────────────────────────────────────────────────────
```

```cpp
// ✅ Correct pattern for updating QML from a worker thread
void WorkerObject::doWork(QObject *qmlItem)
{
    // ... perform computation ...
    QString result = heavyComputation();

    // Post to GUI thread's event queue — safe
    QMetaObject::invokeMethod(qmlItem, [qmlItem, result]() {
        qmlItem->setProperty("text", result); // Now runs on GUI thread
    }, Qt::QueuedConnection);
}
```

### Pitfall 2 — Blocking the GUI Thread

```
  ❌ PROBLEM: Heavy work on GUI thread
  ────────────────────────────────────────────────
  GUI Thread:  [QML bindings] [HEAVY LOOP...........] [UI frozen]
                                ^^^^^^^^^^^^^^^^^^^^^^^^
                                User sees no response, animation stops

  ✅ SOLUTION: Use WorkerScript or QtConcurrent
  ────────────────────────────────────────────────
  GUI Thread:  [QML bindings] [send msg] [update UI] [update UI]
  Worker Thread:              [HEAVY LOOP..........] [send result]
```

### Pitfall 3 — Sending Non-Cloneable Objects in WorkerScript

```javascript
// ❌ Wrong — sending a QML object reference
worker.sendMessage({ item: someQmlRectangle }) // Error or undefined behavior

// ❌ Wrong — sending a function
worker.sendMessage({ callback: function() {} }) // Functions are not cloneable

// ✅ Correct — plain data only
worker.sendMessage({
    id: someQmlRectangle.objectName,  // Extract plain string
    width: someQmlRectangle.width,    // Extract plain number
    color: someQmlRectangle.color.toString()
})
```

### Pitfall 4 — Forgetting model.sync() in WorkerScript

```javascript
// ❌ Wrong — modifying ListModel without sync
WorkerScript.onMessage = function(msg) {
    var model = msg.model
    model.append({ name: "Item" }) // May not be reflected on GUI thread
};

// ✅ Correct — bracket modifications with sync()
WorkerScript.onMessage = function(msg) {
    var model = msg.model
    model.sync()                    // Prepare for modification
    for (var i = 0; i < 100; i++) {
        model.append({ name: "Item " + i })
    }
    model.sync()                    // Commit to GUI thread's model
};
```

---

## Summary

QML's threading model is built around a single, inviolable rule: **all QML objects belong to the GUI thread** and must only be accessed there. This section covered the three pillars of safe multithreading in Qt Quick:

**1. The GUI Thread Rule**
The `QQmlEngine` and every object it manages are not thread-safe. Accessing them from a background thread causes data races, crashes, and subtle corruption. Qt enforces this at runtime in debug builds and relies on developer discipline in release builds.

**2. WorkerScript for Background JavaScript**
`WorkerScript {}` provides a safe, sandboxed way to run CPU-intensive JavaScript off the GUI thread. Its API mirrors the Web Workers standard: communication is strictly via `sendMessage()` / `onMessage`, and only structured-cloneable plain JS values (numbers, strings, arrays, objects) may be exchanged. The one Qt-specific extension is that a `ListModel` reference may be passed through the message and modified in the worker using `model.sync()`.

**3. The Messaging API**
Both `WorkerScript.sendMessage()` and the QML-side `sendMessage()` produce deep copies (structured clone). This means there is no shared mutable state between the threads — updates are always communicated as discrete messages. Multiple progress messages can be sent during a long operation, enabling smooth progress reporting without polling.

**4. C++ Integration**
When C++ worker threads need to report back to QML, the correct mechanism is **Qt signals with queued connections** or `QMetaObject::invokeMethod(..., Qt::QueuedConnection)`. The signal is posted as an event to the GUI thread's event loop, which safely delivers it on the correct thread. Direct property writes or method calls from a C++ worker thread on a QML-owned object are always forbidden.

```
  ┌──────────────────────────────────────────────────────────────┐
  │              QUICK REFERENCE: SAFE THREADING IN QML          │
  │                                                              │
  │  Task                          Safe Approach                 │
  │  ──────────────────────────    ────────────────────────────  │
  │  Background JS computation     WorkerScript {}               │
  │  Populate ListModel off-thread WorkerScript + model.sync()   │
  │  C++ worker → QML update       emit signal (queued conn.)    │
  │  C++ worker → QML property     invokeMethod(Qt::Queued)      │
  │  Shared C++ data               QMutex / QReadWriteLock       │
  │  Periodic polling of C++ data  QML Timer + drain()           │
  │  Long C++ task                 QtConcurrent::run or QThread  │
  │                                                              │
  │  NEVER                                                       │
  │  ──────────────────────────────────────────────────────────  │
  │  ❌ Access QML Item from worker thread                        │
  │  ❌ Call QQmlProperty::write from worker thread               │
  │  ❌ Send QML objects through WorkerScript.sendMessage         │
  │  ❌ Block the GUI thread with CPU-heavy loops                 │
  └──────────────────────────────────────────────────────────────┘
```

By following these patterns — using `WorkerScript` for JavaScript, signals/queued connections for C++ workers, and never directly touching QML objects off the GUI thread — you ensure your Qt Quick applications remain responsive, thread-safe, and maintainable.

---

*Qt documentation references: [QML WorkerScript](https://doc.qt.io/qt-6/qml-workerscript.html) · [Thread Safety in Qt](https://doc.qt.io/qt-6/threads.html) · [QThread](https://doc.qt.io/qt-6/qthread.html) · [QtConcurrent](https://doc.qt.io/qt-6/qtconcurrent-index.html)*