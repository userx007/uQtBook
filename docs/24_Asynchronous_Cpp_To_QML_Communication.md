# 24. Asynchronous C++ → QML Communication

**Structure & Content:**
- The Qt/QML threading model with an ASCII architecture diagram showing GUI thread vs. worker threads and the event queue bridge
- Why direct cross-thread QML access crashes or corrupts data
- A visual walkthrough of how `Qt::QueuedConnection` queues signal delivery across threads

**5 Practical Methods, each with full C++ code:**
1. **Signal/slot with `moveToThread`** — the canonical Qt pattern with a `Worker` + `Controller` pair
2. **`QMetaObject::invokeMethod`** — string-based, pointer-to-member, and lambda overloads
3. **`Q_PROPERTY` + `NOTIFY`** — property-driven QML binding with thread-safe updates
4. **`QThread` subclass** — direct thread subclassing with `QAtomicInt` cancellation
5. **`QtConcurrent` + `QFutureWatcher`** — thread-pool dispatch with GUI-thread completion callback

**Complete Real-World Example:** A full background file scanner with ASCII architecture diagram, `FileScanner` worker, `ScannerModel` GUI-thread backend, and `ScannerView.qml`.

**Common Mistakes section** covers 5 anti-patterns with wrong/correct comparisons, and the summary table gives a quick-reference guide to all mechanisms.


> **Topic:** Emitting signals from worker threads safely, `QMetaObject::invokeMethod` with
> `Qt::QueuedConnection`, and avoiding direct QML manipulation from non-GUI threads.

---

## Table of Contents

1. [Introduction](#introduction)
2. [The Threading Model in Qt/QML](#the-threading-model-in-qtqml)
3. [Why Direct Cross-Thread QML Access is Dangerous](#why-direct-cross-thread-qml-access-is-dangerous)
4. [The Qt Event Loop and Signal/Slot Queuing](#the-qt-event-loop-and-signalslot-queuing)
5. [Method 1 — Signals from Worker Threads](#method-1--signals-from-worker-threads)
6. [Method 2 — QMetaObject::invokeMethod with Qt::QueuedConnection](#method-2--qmetaobjectinvokemethod-with-qtqueuedconnection)
7. [Method 3 — QML-Exposed Properties with NOTIFY Signals](#method-3--qml-exposed-properties-with-notify-signals)
8. [Method 4 — Using QThread Directly](#method-4--using-qthread-directly)
9. [Method 5 — QtConcurrent with GUI Updates](#method-5--qtconcurrent-with-gui-updates)
10. [Common Mistakes and Anti-Patterns](#common-mistakes-and-anti-patterns)
11. [Complete Real-World Example — Background File Scanner](#complete-real-world-example--background-file-scanner)
12. [Summary](#summary)

---

## Introduction

Modern applications routinely perform long-running work — network I/O, file parsing, heavy
computation — in background threads to keep their user interfaces responsive. In Qt/QML
applications this creates a critical challenge: **QML and its underlying scene graph live
exclusively on the GUI thread**, yet results must flow back from worker threads to update the UI.

Qt's solution is a well-defined, thread-safe messaging pathway built on top of its event loop.
This chapter explores every mechanism available, when to use each one, and the pitfalls that
lead to crashes, race conditions, or subtle data corruption.

---

## The Threading Model in Qt/QML

```
 ┌──────────────────────────────────────────────────────────────────────┐
 │                         APPLICATION PROCESS                          │
 │                                                                      │
 │   ┌─────────────────────────────────────────────────────────┐        │
 │   │                     GUI THREAD (main)                   │        │
 │   │                                                         │        │
 │   │   ┌──────────────┐    ┌──────────────┐                  │        │
 │   │   │  QML Engine  │    │  Qt EventLoop│◄──┐              │        │
 │   │   │  Scene Graph │    │  (exec())    │   │ events       │        │
 │   │   └──────────────┘    └──────┬───────┘   │              │        │
 │   │         ▲                    │           │              │        │
 │   │         │ renders            │ dispatches│              │        │
 │   │         │                    ▼           │              │        │
 │   │   ┌──────────────────────────────────┐   │              │        │
 │   │   │       Slot Handlers / C++ Backend│───┘              │        │
 │   │   └──────────────────────────────────┘                  │        │
 │   └────────────────────────┬────────────────────────────────┘        │
 │                            │  QueuedConnection / invokeMethod        │
 │                            │  (thread-safe message passing)          │
 │   ┌────────────────────────┼────────────────────────────────┐        │
 │   │   WORKER THREADS       │                                │        │
 │   │                        ▼                                │        │
 │   │   ┌──────────┐   ┌──────────┐   ┌──────────┐            │        │
 │   │   │ Thread A │   │ Thread B │   │ Thread C │            │        │
 │   │   │ (QThread)│   │(QtConc.) │   │(std::thr)│            │        │
 │   │   └──────────┘   └──────────┘   └──────────┘            │        │
 │   └─────────────────────────────────────────────────────────┘        │
 └──────────────────────────────────────────────────────────────────────┘
```

**Key rules:**

- The **GUI thread** owns all QML objects, QQuickItem instances, and the scene graph.
- Worker threads **must never** call methods on QML objects directly.
- Communication goes through Qt's **event queue** — always asynchronous and always thread-safe.

---

## Why Direct Cross-Thread QML Access is Dangerous

Attempting to manipulate a QML property or call a QML function from a worker thread bypasses
Qt's internal locking and can cause:

- **Segmentation faults** — the scene graph may be mid-render when the thread modifies state.
- **Silent data corruption** — two threads writing the same QObject property without
  synchronisation produce unpredictable values.
- **Assert/abort in debug builds** — Qt's object-thread affinity checks will abort the process.

```cpp
// ============================================================
// WRONG — never do this from a worker thread
// ============================================================
void WorkerThread::run() {
    QString result = doHeavyWork();

    // CRASH or undefined behaviour: 'label' lives on GUI thread
    // but this code runs on WorkerThread
    m_qmlLabel->setProperty("text", result);      // ❌ WRONG
    QMetaObject::invokeMethod(m_qmlLabel,
        "setText",
        Qt::DirectConnection,                     // ❌ WRONG connection type
        Q_ARG(QString, result));
}
```

---

## The Qt Event Loop and Signal/Slot Queuing

Qt's event loop is the foundation for safe cross-thread communication. When a signal is
emitted from thread A and connected to a slot in thread B using
**`Qt::QueuedConnection`**, Qt:

1. Serialises the signal arguments into a `QMetaCallEvent`.
2. Posts that event to thread B's event queue.
3. Thread B's event loop dequeues the event and invokes the slot on its own thread.

```
Thread A (worker)                    Thread B (GUI / event loop)
─────────────────                    ───────────────────────────
emit dataReady(value)
      │
      │   Qt serialises args
      │   posts QMetaCallEvent ──────►  Event Queue
                                              │
                                              │  loop iteration
                                              ▼
                                       slot( value )   ← safe, on GUI thread
                                       update QML...
```

Connection type selection (auto-resolved by Qt when threads differ):

| Connection Type         | When threads match | When threads differ |
|-------------------------|--------------------|---------------------|
| `Qt::AutoConnection`    | Direct call        | Queued              |
| `Qt::DirectConnection`  | Direct call        | Direct call ← UNSAFE|
| `Qt::QueuedConnection`  | Queued             | Queued ← SAFE       |
| `Qt::BlockingQueued`    | Deadlock risk      | Blocks caller       |

---

## Method 1 — Signals from Worker Threads

The cleanest and most idiomatic Qt approach: define a **C++ backend object** that lives on the
GUI thread. The worker thread emits a signal on a helper object; Qt automatically queues the
delivery when the connection crosses thread boundaries.

### Header — WorkerObject.h

```cpp
#pragma once
#include <QObject>
#include <QThread>
#include <QString>

// ---------------------------------------------------------------
// Worker: runs on a background thread, emits results safely
// ---------------------------------------------------------------
class Worker : public QObject {
    Q_OBJECT
public:
    explicit Worker(QObject *parent = nullptr);

public slots:
    void startProcessing(const QString &inputPath);

signals:
    // Safe to emit from any thread — Qt queues delivery to GUI thread
    void progressChanged(int percent);
    void resultReady(const QString &result);
    void errorOccurred(const QString &errorMsg);
};

// ---------------------------------------------------------------
// Controller: lives on GUI thread, exposed to QML
// ---------------------------------------------------------------
class Controller : public QObject {
    Q_OBJECT
    Q_PROPERTY(int     progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString result   READ result   NOTIFY resultChanged)

public:
    explicit Controller(QObject *parent = nullptr);
    ~Controller();

    int     progress() const { return m_progress; }
    QString result()   const { return m_result; }

public slots:
    Q_INVOKABLE void startWork(const QString &path);

signals:
    void progressChanged();
    void resultChanged();
    // Internal: route user request to worker (crosses to worker thread)
    void requestProcessing(const QString &path);

private slots:
    // Called on GUI thread via QueuedConnection
    void onProgressChanged(int percent);
    void onResultReady(const QString &result);
    void onErrorOccurred(const QString &msg);

private:
    QThread  m_thread;
    Worker  *m_worker = nullptr;
    int      m_progress = 0;
    QString  m_result;
};
```

### Implementation — WorkerObject.cpp

```cpp
#include "WorkerObject.h"
#include <QThread>
#include <QDebug>

// ---------------------------------------------------------------
// Worker implementation
// ---------------------------------------------------------------
Worker::Worker(QObject *parent) : QObject(parent) {}

void Worker::startProcessing(const QString &inputPath) {
    // This slot runs on the worker thread
    qDebug() << "Worker running on thread:" << QThread::currentThread();

    for (int i = 0; i <= 100; i += 10) {
        // Simulate incremental work
        QThread::msleep(200);

        // Emit signal — Qt detects thread boundary and queues to GUI thread
        emit progressChanged(i);
    }

    QString output = "Processed: " + inputPath + " [done]";
    emit resultReady(output);        // Safely queued to GUI thread
}

// ---------------------------------------------------------------
// Controller implementation
// ---------------------------------------------------------------
Controller::Controller(QObject *parent) : QObject(parent) {
    m_worker = new Worker;                  // No parent — will be moved to thread
    m_worker->moveToThread(&m_thread);      // Worker now lives on m_thread

    // Worker → Controller connections (auto-resolved to QueuedConnection)
    connect(m_worker, &Worker::progressChanged,
            this,     &Controller::onProgressChanged);
    connect(m_worker, &Worker::resultReady,
            this,     &Controller::onResultReady);
    connect(m_worker, &Worker::errorOccurred,
            this,     &Controller::onErrorOccurred);

    // Controller → Worker connection (crosses to worker thread)
    connect(this,     &Controller::requestProcessing,
            m_worker, &Worker::startProcessing);

    // Clean up worker when thread finishes
    connect(&m_thread, &QThread::finished,
            m_worker,  &QObject::deleteLater);

    m_thread.start();
}

Controller::~Controller() {
    m_thread.quit();
    m_thread.wait();
}

void Controller::startWork(const QString &path) {
    m_progress = 0;
    m_result.clear();
    emit progressChanged();
    emit resultChanged();
    emit requestProcessing(path);   // Posts event to worker thread
}

void Controller::onProgressChanged(int percent) {
    // NOW on GUI thread — safe to update properties and notify QML
    m_progress = percent;
    emit progressChanged();
}

void Controller::onResultReady(const QString &result) {
    m_result = result;
    emit resultChanged();
}

void Controller::onErrorOccurred(const QString &msg) {
    qWarning() << "Worker error:" << msg;
}
```

### QML Usage

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true
    width: 480; height: 200
    title: "Async Worker Demo"

    Column {
        anchors.centerIn: parent
        spacing: 12

        ProgressBar {
            width: 360
            value: controller.progress / 100.0   // bound to C++ property
        }

        Text {
            text: controller.result.length > 0
                  ? controller.result
                  : "Idle"
        }

        Button {
            text: "Start Processing"
            onClicked: controller.startWork("/data/input.bin")
        }
    }
}
```

### main.cpp Registration

```cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "WorkerObject.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);

    Controller controller;

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("controller", &controller);
    engine.load(QUrl("qrc:/main.qml"));

    return app.exec();
}
```

---

## Method 2 — QMetaObject::invokeMethod with Qt::QueuedConnection

When you need to call a specific method (C++ slot or a `Q_INVOKABLE`) on a GUI-thread object
from a worker thread without setting up a dedicated signal, use `QMetaObject::invokeMethod`.

```cpp
// ---------------------------------------------------------------
// Calling a C++ slot on the GUI thread from a worker thread
// ---------------------------------------------------------------
void SomeWorker::run() {
    QString data = fetchDataFromNetwork();

    // ✅ Safe: posts a call to updateDisplay() to the GUI thread's event queue
    QMetaObject::invokeMethod(
        m_guiObject,                     // target QObject (lives on GUI thread)
        "updateDisplay",                 // method name as string
        Qt::QueuedConnection,            // explicit queue — never use DirectConnection here
        Q_ARG(QString, data)             // argument (copied, not referenced)
    );
}
```

### Calling a QML function from C++

```cpp
// ---------------------------------------------------------------
// Calling a QML-defined JavaScript function safely
// ---------------------------------------------------------------
void SomeWorker::notifyQml(QQuickItem *rootItem, const QVariant &payload) {
    // rootItem lives on GUI thread — use QueuedConnection
    QMetaObject::invokeMethod(
        rootItem,
        "onDataReceived",                // JS function defined in QML
        Qt::QueuedConnection,
        Q_ARG(QVariant, payload)
    );
}
```

```qml
// The QML side defines the function
Item {
    id: root

    function onDataReceived(payload) {
        console.log("Received from worker:", payload)
        statusLabel.text = payload
    }

    Text { id: statusLabel }
}
```

### Modern C++11 Lambda Variant (Qt 5.10+)

```cpp
// ---------------------------------------------------------------
// Qt 5.10+ functional overload — cleaner, compile-time checked
// ---------------------------------------------------------------
void SomeWorker::doWork() {
    int resultValue = computeResult();

    // Post a lambda to run on the GUI thread
    QMetaObject::invokeMethod(
        m_guiObject,
        [this, resultValue]() {
            // This lambda body executes on m_guiObject's thread (GUI thread)
            m_guiObject->setProperty("value", resultValue);
            emit m_guiObject->valueChanged();
        },
        Qt::QueuedConnection
    );
}
```

### Overload Summary

```cpp
// Overload 1: string-based method name (runtime lookup)
QMetaObject::invokeMethod(obj, "methodName", Qt::QueuedConnection,
                          Q_ARG(Type, value));

// Overload 2: pointer-to-member (compile-time checked, Qt 5.10+)
QMetaObject::invokeMethod(obj, &MyClass::mySlot, Qt::QueuedConnection, arg);

// Overload 3: lambda (Qt 5.10+)
QMetaObject::invokeMethod(obj, []{ /* runs on obj's thread */ }, Qt::QueuedConnection);

// With return value (only works with DirectConnection or same-thread calls)
QString result;
QMetaObject::invokeMethod(obj, "getValue", Qt::DirectConnection,
                          Q_RETURN_ARG(QString, result));
```

---

## Method 3 — QML-Exposed Properties with NOTIFY Signals

The most QML-native pattern: expose data as `Q_PROPERTY` with a `NOTIFY` signal. Workers update
C++ data; the NOTIFY signal triggers QML bindings automatically on the GUI thread.

```cpp
// ---------------------------------------------------------------
// DataModel.h — property-driven model for QML
// ---------------------------------------------------------------
#pragma once
#include <QObject>
#include <QVariantList>

class DataModel : public QObject {
    Q_OBJECT

    // QML binds to these properties; NOTIFY wires QML engine auto-update
    Q_PROPERTY(QVariantList items    READ items    NOTIFY itemsChanged)
    Q_PROPERTY(bool         loading  READ loading  NOTIFY loadingChanged)
    Q_PROPERTY(QString      status   READ status   NOTIFY statusChanged)

public:
    explicit DataModel(QObject *parent = nullptr);

    QVariantList items()   const { return m_items; }
    bool         loading() const { return m_loading; }
    QString      status()  const { return m_status; }

    // Thread-safe update method — schedules GUI-thread property update
    void updateFromWorker(const QVariantList &newItems);

signals:
    void itemsChanged();
    void loadingChanged();
    void statusChanged();

private slots:
    void applyUpdate(const QVariantList &newItems);  // always called on GUI thread

private:
    QVariantList m_items;
    bool         m_loading = false;
    QString      m_status  = "Ready";
};
```

```cpp
// ---------------------------------------------------------------
// DataModel.cpp
// ---------------------------------------------------------------
#include "DataModel.h"

DataModel::DataModel(QObject *parent) : QObject(parent) {}

void DataModel::updateFromWorker(const QVariantList &newItems) {
    // This may be called from any thread — safely dispatch to GUI thread
    QMetaObject::invokeMethod(
        this,
        "applyUpdate",
        Qt::QueuedConnection,
        Q_ARG(QVariantList, newItems)   // QVariantList is implicitly shared (copy-on-write)
    );
}

void DataModel::applyUpdate(const QVariantList &newItems) {
    // Guaranteed to run on GUI thread
    m_items   = newItems;
    m_loading = false;
    m_status  = QString("Loaded %1 items").arg(newItems.size());

    emit itemsChanged();    // QML bindings re-evaluate
    emit loadingChanged();
    emit statusChanged();
}
```

---

## Method 4 — Using QThread Directly

For long-lived background tasks with full thread lifetime control:

```cpp
// ---------------------------------------------------------------
// LongRunningTask.h
// ---------------------------------------------------------------
#pragma once
#include <QThread>
#include <QAtomicInt>

class LongRunningTask : public QThread {
    Q_OBJECT
public:
    explicit LongRunningTask(QObject *parent = nullptr);
    void requestStop();

signals:
    void chunkProcessed(int chunkIndex, const QByteArray &data);
    void taskFinished(bool success);

protected:
    void run() override;   // executes on the new thread

private:
    QAtomicInt m_stopRequested{0};
};
```

```cpp
// ---------------------------------------------------------------
// LongRunningTask.cpp
// ---------------------------------------------------------------
#include "LongRunningTask.h"
#include <QThread>

LongRunningTask::LongRunningTask(QObject *parent) : QThread(parent) {}

void LongRunningTask::requestStop() {
    m_stopRequested.storeRelaxed(1);
}

void LongRunningTask::run() {
    // run() executes on the new thread
    const int totalChunks = 50;

    for (int i = 0; i < totalChunks; ++i) {
        if (m_stopRequested.loadRelaxed()) break;

        QByteArray chunk = processChunk(i);

        // Signal crosses thread boundary → Qt queues it for GUI thread delivery
        emit chunkProcessed(i, chunk);

        QThread::msleep(50);
    }

    emit taskFinished(!m_stopRequested.loadRelaxed());
}

QByteArray LongRunningTask::processChunk(int index) {
    // Simulate work
    return QByteArray(64, char('A' + (index % 26)));
}
```

### Thread Lifetime Diagram

```
  Main Thread                     LongRunningTask Thread
  ──────────────                  ──────────────────────
  task->start()
        │
        └──────────────────────►  run() begins
                                       │
                                  processChunk(0)
                                  emit chunkProcessed(0, data)
                                       │
        ◄──────────────────────────────┘  (QueuedConnection)
  slot onChunk(0, data)
  update QML...
        │
        └── (event loop continues)
                                  processChunk(1) ...
                                  ...
                                  emit taskFinished(true)
        ◄────────────────────────────────────────────────
  slot onFinished(true)
  task->deleteLater()
```

---

## Method 5 — QtConcurrent with GUI Updates

`QtConcurrent::run` provides the simplest thread dispatch. Use `QFutureWatcher` to receive
completion notifications on the GUI thread:

```cpp
// ---------------------------------------------------------------
// ConcurrentProcessor.h
// ---------------------------------------------------------------
#pragma once
#include <QObject>
#include <QFutureWatcher>

struct ProcessResult {
    bool    success;
    QString summary;
    int     recordCount;
};

class ConcurrentProcessor : public QObject {
    Q_OBJECT
    Q_PROPERTY(QString summary     READ summary     NOTIFY summaryChanged)
    Q_PROPERTY(bool    isRunning   READ isRunning   NOTIFY isRunningChanged)

public:
    explicit ConcurrentProcessor(QObject *parent = nullptr);

    QString summary()   const { return m_summary; }
    bool    isRunning() const { return m_running;  }

    Q_INVOKABLE void process(const QStringList &files);

signals:
    void summaryChanged();
    void isRunningChanged();

private slots:
    void onFinished();     // Called by QFutureWatcher on GUI thread

private:
    static ProcessResult heavyWork(const QStringList &files);   // runs in thread pool

    QFutureWatcher<ProcessResult> m_watcher;
    QString m_summary;
    bool    m_running = false;
};
```

```cpp
// ---------------------------------------------------------------
// ConcurrentProcessor.cpp
// ---------------------------------------------------------------
#include "ConcurrentProcessor.h"
#include <QtConcurrent>

ConcurrentProcessor::ConcurrentProcessor(QObject *parent) : QObject(parent) {
    // QFutureWatcher::finished is emitted on the GUI thread automatically
    connect(&m_watcher, &QFutureWatcher<ProcessResult>::finished,
            this,       &ConcurrentProcessor::onFinished);
}

void ConcurrentProcessor::process(const QStringList &files) {
    if (m_running) return;
    m_running = true;
    emit isRunningChanged();

    // Run heavyWork in Qt's global thread pool
    QFuture<ProcessResult> future = QtConcurrent::run(&ConcurrentProcessor::heavyWork, files);
    m_watcher.setFuture(future);
}

// Static — no QObject access; runs in thread pool
ProcessResult ConcurrentProcessor::heavyWork(const QStringList &files) {
    int count = 0;
    for (const QString &f : files) {
        QThread::msleep(100);  // simulate per-file processing
        ++count;
    }
    return { true, QString("Processed %1 files").arg(count), count };
}

void ConcurrentProcessor::onFinished() {
    // Runs on GUI thread — safe to update QML-bound properties
    ProcessResult r = m_watcher.result();
    m_summary = r.summary;
    m_running = false;
    emit summaryChanged();
    emit isRunningChanged();
}
```

---

## Common Mistakes and Anti-Patterns

### Anti-Pattern 1 — Accessing QML Object Pointers Across Threads

```cpp
// ❌ WRONG: QQuickItem pointer used directly from worker thread
void BadWorker::run() {
    QString result = compute();
    m_textItem->setProperty("text", result);  // crash / UB
}

// ✅ CORRECT: signal crosses thread, GUI thread updates QML
void GoodWorker::run() {
    QString result = compute();
    emit resultReady(result);   // slot on GUI thread updates QML
}
```

### Anti-Pattern 2 — Qt::DirectConnection Across Thread Boundaries

```cpp
// ❌ WRONG: DirectConnection forces slot to execute on worker thread
connect(worker, &Worker::done,
        qmlObject, &MyBackend::handleDone,
        Qt::DirectConnection);   // handleDone runs on worker thread — unsafe

// ✅ CORRECT: QueuedConnection ensures delivery on GUI thread
connect(worker, &Worker::done,
        qmlObject, &MyBackend::handleDone,
        Qt::QueuedConnection);
```

### Anti-Pattern 3 — Storing Raw Pointers to QML Objects in Workers

```cpp
// ❌ WRONG: QML may delete the object; raw pointer becomes dangling
class Worker : public QThread {
    QQuickItem *m_label;   // dangerous — QML owns and may destroy this
};

// ✅ CORRECT: pass data through signals; keep objects in GUI thread
class Worker : public QThread {
signals:
    void labelTextReady(const QString &text);   // GUI thread slot updates the label
};
```

### Anti-Pattern 4 — Blocking the GUI Thread with Qt::BlockingQueuedConnection

```cpp
// ❌ RISKY: blocks worker thread until GUI thread processes the call
// If GUI thread is also waiting on worker → deadlock
QMetaObject::invokeMethod(guiObject, "getConfig",
    Qt::BlockingQueuedConnection,      // ← deadlock risk
    Q_RETURN_ARG(QVariant, config));

// ✅ CORRECT: request asynchronously; receive result via a separate signal
emit requestConfig();   // worker sends request
// GUI thread emits configReady(config) later; worker receives it asynchronously
```

### Anti-Pattern 5 — Not Copying Signal Arguments

```cpp
// ❌ WRONG: passing reference to local variable — destroyed before delivery
void Worker::run() {
    QString local = computeResult();
    emit resultReady(local);   // OK here because Qt copies QString for QueuedConnection
    // local goes out of scope — but Qt already copied it ✓

    // However, for raw pointers to stack objects:
    QVector<int> vec = {1, 2, 3};
    emit rawPointerSignal(&vec);   // ❌ vec destroyed after emit, pointer dangs
}

// ✅ CORRECT: pass by value; Qt copies through the queue
emit resultReady(computeResult());           // QString copied ✓
emit vectorReady(QVector<int>{1, 2, 3});    // value-copied by Qt ✓
```

---

## Complete Real-World Example — Background File Scanner

This example ties together all concepts: worker thread, signals, property notifications, and
correct QML binding — modelling a directory scanner with live progress reporting.

### Architecture Diagram

```
 ┌───────────────────────────────────────────────────────────┐
 │                        GUI THREAD                         │
 │                                                           │
 │  QML                     ScannerModel (QObject)           │
 │  ┌──────────────┐        ┌──────────────────────────┐     │
 │  │ ProgressBar  │◄───────│ progress: int            │     │
 │  │ ListView     │◄───────│ files: QStringList       │     │
 │  │ StatusText   │◄───────│ status: QString          │     │
 │  │ StartButton  │───────►│ Q_INVOKABLE startScan()  │     │
 │  └──────────────┘        └────────────┬─────────────┘     │
 │                                       │ requestScan()     │
 └───────────────────────────────────────┼───────────────────┘
                          QueuedConnection│
 ┌───────────────────────────────────────┼───────────────────┐
 │                     WORKER THREAD     │                   │
 │                                       ▼                   │
 │                    ┌─────────────────────────────────┐    │
 │                    │ FileScanner (QObject)           │    │
 │                    │ slot: performScan(path)         │    │
 │                    │ signal: fileFound(QString)      │    │
 │                    │ signal: scanProgress(int)       │    │
 │                    │ signal: scanComplete(int total) │    │
 │                    └─────────────────────────────────┘    │
 └───────────────────────────────────────────────────────────┘
```

### FileScanner.h

```cpp
#pragma once
#include <QObject>
#include <QString>
#include <QStringList>
#include <QThread>
#include <QAtomicInt>

// ---------------------------------------------------------------
// FileScanner — lives and runs on the worker thread
// ---------------------------------------------------------------
class FileScanner : public QObject {
    Q_OBJECT
public:
    explicit FileScanner(QObject *parent = nullptr);
    void requestCancel();

public slots:
    void performScan(const QString &rootPath);

signals:
    void fileFound(const QString &filePath);
    void scanProgress(int filesScanned);
    void scanComplete(int totalFiles);
    void scanError(const QString &message);

private:
    void scanDirectory(const QString &path, int &count);
    QAtomicInt m_cancelRequested{0};
};

// ---------------------------------------------------------------
// ScannerModel — lives on GUI thread, exposed to QML
// ---------------------------------------------------------------
class ScannerModel : public QObject {
    Q_OBJECT

    Q_PROPERTY(int         progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QStringList files    READ files    NOTIFY filesChanged)
    Q_PROPERTY(QString     status   READ status   NOTIFY statusChanged)
    Q_PROPERTY(bool        scanning READ scanning NOTIFY scanningChanged)

public:
    explicit ScannerModel(QObject *parent = nullptr);
    ~ScannerModel();

    int         progress() const { return m_progress; }
    QStringList files()    const { return m_files; }
    QString     status()   const { return m_status; }
    bool        scanning() const { return m_scanning; }

    Q_INVOKABLE void startScan(const QString &path);
    Q_INVOKABLE void cancelScan();

signals:
    void progressChanged();
    void filesChanged();
    void statusChanged();
    void scanningChanged();

    void requestScan(const QString &path);   // crosses to worker thread

private slots:
    void onFileFound(const QString &path);
    void onScanProgress(int count);
    void onScanComplete(int total);
    void onScanError(const QString &msg);

private:
    QThread      m_thread;
    FileScanner *m_scanner = nullptr;

    int         m_progress = 0;
    QStringList m_files;
    QString     m_status  = "Ready";
    bool        m_scanning = false;
};
```

### FileScanner.cpp

```cpp
#include "FileScanner.h"
#include <QDir>
#include <QDirIterator>
#include <QThread>

// ---------------------------------------------------------------
// FileScanner — worker thread implementation
// ---------------------------------------------------------------
FileScanner::FileScanner(QObject *parent) : QObject(parent) {}

void FileScanner::requestCancel() {
    m_cancelRequested.storeRelaxed(1);
}

void FileScanner::performScan(const QString &rootPath) {
    m_cancelRequested.storeRelaxed(0);
    int count = 0;

    QDirIterator it(rootPath,
                    QDir::Files | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);

    while (it.hasNext() && !m_cancelRequested.loadRelaxed()) {
        QString filePath = it.next();
        emit fileFound(filePath);           // queued → GUI thread
        ++count;

        if (count % 10 == 0) {
            emit scanProgress(count);       // queued → GUI thread
            QThread::msleep(1);             // yield to prevent starvation
        }
    }

    emit scanComplete(count);               // queued → GUI thread
}

// ---------------------------------------------------------------
// ScannerModel — GUI thread implementation
// ---------------------------------------------------------------
ScannerModel::ScannerModel(QObject *parent) : QObject(parent) {
    m_scanner = new FileScanner;
    m_scanner->moveToThread(&m_thread);

    // Worker → Model (auto → QueuedConnection across threads)
    connect(m_scanner, &FileScanner::fileFound,
            this,      &ScannerModel::onFileFound);
    connect(m_scanner, &FileScanner::scanProgress,
            this,      &ScannerModel::onScanProgress);
    connect(m_scanner, &FileScanner::scanComplete,
            this,      &ScannerModel::onScanComplete);
    connect(m_scanner, &FileScanner::scanError,
            this,      &ScannerModel::onScanError);

    // Model → Worker (crosses to worker thread)
    connect(this,      &ScannerModel::requestScan,
            m_scanner, &FileScanner::performScan);

    connect(&m_thread, &QThread::finished,
            m_scanner,  &QObject::deleteLater);

    m_thread.start();
}

ScannerModel::~ScannerModel() {
    m_thread.quit();
    m_thread.wait();
}

void ScannerModel::startScan(const QString &path) {
    m_files.clear();
    m_progress = 0;
    m_scanning = true;
    m_status   = "Scanning " + path + "...";
    emit filesChanged();
    emit progressChanged();
    emit scanningChanged();
    emit statusChanged();
    emit requestScan(path);   // dispatch to worker thread
}

void ScannerModel::cancelScan() {
    m_scanner->requestCancel();
}

void ScannerModel::onFileFound(const QString &path) {
    // GUI thread — safe to update QML-bound data
    m_files.append(path);
    if (m_files.size() % 5 == 0)   // batch QML updates for performance
        emit filesChanged();
}

void ScannerModel::onScanProgress(int count) {
    m_progress = qMin(count, 100);
    m_status   = QString("Found %1 files...").arg(count);
    emit progressChanged();
    emit statusChanged();
}

void ScannerModel::onScanComplete(int total) {
    m_scanning = false;
    m_status   = QString("Scan complete: %1 files found").arg(total);
    emit filesChanged();    // final flush
    emit scanningChanged();
    emit statusChanged();
}

void ScannerModel::onScanError(const QString &msg) {
    m_scanning = false;
    m_status   = "Error: " + msg;
    emit scanningChanged();
    emit statusChanged();
}
```

### ScannerView.qml

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    visible: true
    width: 600; height: 500
    title: "Background File Scanner"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 16
        spacing: 12

        // Status bar
        Rectangle {
            Layout.fillWidth: true
            height: 40
            color: scanner.scanning ? "#fff3cd" : "#d4edda"
            radius: 4

            Text {
                anchors.centerIn: parent
                text: scanner.status
                color: "#333"
            }
        }

        // Progress indicator
        ProgressBar {
            Layout.fillWidth: true
            visible: scanner.scanning
            indeterminate: true   // indeterminate since total is unknown
        }

        // Results list
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: scanner.files   // bound to QStringList property
            clip: true

            delegate: Text {
                padding: 4
                text: modelData
                font.pixelSize: 12
                color: "#444"
            }

            ScrollBar.vertical: ScrollBar {}
        }

        // Controls
        RowLayout {
            Layout.fillWidth: true

            TextField {
                id: pathField
                Layout.fillWidth: true
                placeholderText: "/path/to/scan"
                text: "/home"
            }

            Button {
                text: scanner.scanning ? "Cancel" : "Scan"
                onClicked: {
                    if (scanner.scanning)
                        scanner.cancelScan()
                    else
                        scanner.startScan(pathField.text)
                }
            }
        }
    }
}
```

---

## Summary

Asynchronous C++→QML communication is built on one foundational rule: **only the GUI thread
may touch QML objects and the scene graph**. Qt enforces this through its object threading
model, and provides well-defined mechanisms for bridging the gap safely.

### Core Mechanisms at a Glance

| Mechanism | Best Used When | Thread-Safety |
|---|---|---|
| Signal/slot with `Qt::QueuedConnection` | Worker emits results; GUI receives | ✅ Safe |
| `QMetaObject::invokeMethod` (Queued) | Call a specific method on GUI object | ✅ Safe |
| `Q_PROPERTY` + `NOTIFY` signal | QML needs live-binding to C++ data | ✅ Safe |
| `QFutureWatcher` + `QtConcurrent::run` | One-shot background computation | ✅ Safe |
| `Qt::DirectConnection` across threads | (anti-pattern) | ❌ Unsafe |
| Direct property set from worker thread | (anti-pattern) | ❌ Unsafe |

### Golden Rules

1. **Never manipulate QML/QQuickItem from a non-GUI thread** — not even with a mutex.
2. **Prefer `Qt::AutoConnection`** (the default) — Qt resolves it to Queued when threads differ.
3. **Use `Qt::QueuedConnection` explicitly** when calling `QMetaObject::invokeMethod` from a
   worker thread to make intent clear and prevent accidental `DirectConnection` misuse.
4. **Pass data by value through signals** — Qt copies queued arguments; raw pointers to
   stack data dangle by the time the slot runs.
5. **Keep workers QObject-based and `moveToThread`** — this gives the worker its own event
   loop and allows it to receive queued signals safely.
6. **Batch QML notifications** for high-frequency data (e.g., emit `dataChanged` every N items)
   to avoid flooding the GUI event queue.
7. **Avoid `Qt::BlockingQueuedConnection`** in any code path where the GUI thread might also
   be waiting on the worker — it is a deadlock waiting to happen.

Following these patterns produces responsive, crash-free Qt/QML applications where background
work never blocks the UI and data always flows safely across thread boundaries.

---

*End of Chapter 24 — Asynchronous C++ → QML Communication*