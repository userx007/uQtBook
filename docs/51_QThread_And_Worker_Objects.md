# 51. QThread & Worker Objects

- **Thread fundamentals** — event loops, thread affinity, and how `QObject` ownership interacts with threads, illustrated with ASCII diagrams.
- **QThread subclassing** — the `run()` override approach with a full `FileProcessorThread` example including cooperative cancellation via `QMutex`.
- **Worker Object Pattern** (`moveToThread`) — the recommended Qt approach, with a complete `DataWorker` + `Controller` pair showing the full setup/teardown lifecycle and ASCII architecture diagrams.
- **Signal/slot thread affinity** — `Qt::AutoConnection` selection logic, cross-thread queuing diagrams, and the critical lambda context rule.
- **Safe deletion patterns** — three patterns: `QThread::finished → deleteLater`, worker-initiated shutdown chains, and a RAII `ThreadGuard` wrapper.
- **Advanced patterns** — initialisation slots, multiple workers on one thread, and hybrid subclass+`exec()` usage.
- **Common pitfalls** — missing event loops, GUI access from worker threads, direct deletion across thread boundaries, and the QThread anti-pattern.
- **Comparison table** — side-by-side of both approaches across 8 axes.


## Table of Contents
1. [Introduction](#introduction)
2. [Thread Fundamentals in Qt](#thread-fundamentals-in-qt)
3. [Approach 1: Subclassing QThread](#approach-1-subclassing-qthread)
4. [Approach 2: Worker Object Pattern (moveToThread)](#approach-2-worker-object-pattern-movetothread)
5. [Thread Affinity and Signal/Slot Connections](#thread-affinity-and-signalslot-connections)
6. [Safe Deletion of Threaded Objects](#safe-deletion-of-threaded-objects)
7. [Advanced Patterns](#advanced-patterns)
8. [Common Pitfalls](#common-pitfalls)
9. [Summary](#summary)

---

## Introduction

Qt provides `QThread` as its primary mechanism for multi-threaded programming. Unlike raw POSIX threads or `std::thread`, `QThread` integrates deeply with Qt's event loop and signal/slot system, enabling powerful inter-thread communication without manual locking in many scenarios.

There are two dominant patterns for using `QThread`:

- **Subclassing QThread** — override `run()` to execute code on a new thread.
- **Worker Object Pattern** — create a `QObject`-based worker, move it to a `QThread`, and use signals/slots for communication.

Qt's own documentation recommends the **Worker Object Pattern** for most use cases due to its cleaner separation of concerns and better compatibility with Qt's event system.

---

## Thread Fundamentals in Qt

### The Event Loop

Each `QThread` can run its own event loop. The main (GUI) thread always runs an event loop (started by `QApplication::exec()`). Worker threads only have an event loop if `QThread::exec()` is called inside `run()`.

```
Main Thread                    Worker Thread
┌─────────────────────────┐    ┌─────────────────────────┐
│  QApplication::exec()   │    │  QThread::exec()        │
│  ┌───────────────────┐  │    │  ┌───────────────────┐  │
│  │   Event Loop      │  │    │  │   Event Loop      │  │
│  │  ┌─────────────┐  │  │    │  │  ┌─────────────┐  │  │
│  │  │ GUI Events  │  │  │    │  │  │ Queued      │  │  │
│  │  │ Signals     │  │  │◄──►│  │  │ Signals     │  │  │
│  │  │ Timers      │  │  │    │  │  │ Timers      │  │  │
│  │  └─────────────┘  │  │    │  └────────────────┘  │  │
│  └───────────────────┘  │    └─────────────────────────┘
└─────────────────────────┘
```

### Thread Ownership (Affinity)

Every `QObject` has a **thread affinity** — the thread it "lives in". This determines:
- Which thread executes slots connected via `Qt::AutoConnection`
- Where timers fire
- Where child objects are created

```cpp
QObject obj;
qDebug() << obj.thread(); // Returns the thread that created it
```

---

## Approach 1: Subclassing QThread

The simplest but often **not recommended** approach. You override `run()` and put your work there. No event loop exists unless you call `exec()`.

### Basic Subclass Example

```cpp
// fileprocessorthread.h
#pragma once
#include <QThread>
#include <QString>

class FileProcessorThread : public QThread
{
    Q_OBJECT

public:
    explicit FileProcessorThread(const QString& filePath, QObject* parent = nullptr);
    void stop();          // Request graceful shutdown

signals:
    void progressChanged(int percent);
    void processingFinished(bool success);
    void errorOccurred(const QString& message);

protected:
    void run() override;  // This executes on the new thread

private:
    QString   m_filePath;
    bool      m_stopRequested = false;
    QMutex    m_mutex;    // Protects m_stopRequested
};
```

```cpp
// fileprocessorthread.cpp
#include "fileprocessorthread.h"
#include <QFile>
#include <QMutexLocker>

FileProcessorThread::FileProcessorThread(const QString& filePath, QObject* parent)
    : QThread(parent), m_filePath(filePath)
{}

void FileProcessorThread::stop()
{
    QMutexLocker locker(&m_mutex);
    m_stopRequested = true;
}

void FileProcessorThread::run()
{
    // Everything here runs on the NEW thread
    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        emit errorOccurred(QStringLiteral("Cannot open: ") + m_filePath);
        return;
    }

    const qint64 totalSize = file.size();
    qint64 bytesRead = 0;
    QByteArray buffer;
    buffer.reserve(4096);

    while (!file.atEnd()) {
        {
            QMutexLocker locker(&m_mutex);
            if (m_stopRequested) {
                emit processingFinished(false);
                return;
            }
        }

        buffer = file.read(4096);
        bytesRead += buffer.size();

        // Process buffer...
        QThread::msleep(5); // Simulate work

        int progress = static_cast<int>((bytesRead * 100) / totalSize);
        emit progressChanged(progress);
    }

    emit processingFinished(true);
}
```

### Usage of the Subclass

```cpp
// In a QWidget or QMainWindow
FileProcessorThread* thread = new FileProcessorThread("/data/large_file.dat", this);

connect(thread, &FileProcessorThread::progressChanged,
        progressBar, &QProgressBar::setValue);

connect(thread, &FileProcessorThread::processingFinished,
        this, [thread](bool success) {
            qDebug() << "Done:" << success;
            thread->deleteLater(); // Safe cleanup
        });

connect(thread, &FileProcessorThread::finished,
        thread, &QObject::deleteLater); // Also handle abnormal exit

thread->start(); // Launches run() on a new OS thread
```

### Anatomy: What Lives Where

```
  Main Thread (GUI)              Worker Thread (run())
  ┌────────────────────┐         ┌────────────────────┐
  │                    │         │                    │
  │  FileProcessor-    │         │  run() body        │
  │  Thread object     │         │  executes here     │
  │  lives HERE        │         │                    │
  │  (created in GUI)  │         │  ┌──────────────┐  │
  │                    │  start()│  │ File I/O     │  │
  │  Slots connected   ├────────►│  │ Processing   │  │
  │  via AutoConn.     │         │  │ emit signals │  │
  │  execute HERE ◄────┤─signals─┤  └──────────────┘  │
  │                    │         │                    │
  └────────────────────┘         └────────────────────┘
```

> **Caution:** The `QThread` object itself lives in the creating thread. Only the code inside `run()` executes on the new thread.

---

## Approach 2: Worker Object Pattern (moveToThread)

This is Qt's recommended approach. A plain `QObject` subclass ("worker") is moved to a dedicated `QThread`. The worker's slots execute on the worker thread; signals from the worker are delivered to the main thread via Qt's queued connection mechanism.

### Worker Class

```cpp
// dataworker.h
#pragma once
#include <QObject>
#include <QVector>

class DataWorker : public QObject
{
    Q_OBJECT

public:
    explicit DataWorker(QObject* parent = nullptr);

public slots:
    // Called FROM the main thread via queued connection — runs ON worker thread
    void startProcessing(const QVector<int>& data);
    void cancelProcessing();

signals:
    // Emitted from worker thread — delivered to main thread via AutoConnection
    void progressUpdated(int current, int total);
    void resultReady(double result);
    void errorOccurred(const QString& error);
    void finished();

private:
    bool m_cancelled = false;
};
```

```cpp
// dataworker.cpp
#include "dataworker.h"
#include <QThread>
#include <numeric>

DataWorker::DataWorker(QObject* parent)
    : QObject(parent)
{}

void DataWorker::cancelProcessing()
{
    // This slot runs on the WORKER thread (same thread affinity as the worker)
    m_cancelled = true;
}

void DataWorker::startProcessing(const QVector<int>& data)
{
    // This runs on the WORKER thread — safe to do heavy work here
    m_cancelled = false;
    const int total = data.size();
    double sum = 0.0;

    for (int i = 0; i < total; ++i) {
        if (m_cancelled) {
            emit errorOccurred(QStringLiteral("Processing cancelled"));
            emit finished();
            return;
        }

        // Simulate expensive computation per element
        sum += std::sqrt(static_cast<double>(data[i]) * 3.14159);
        QThread::usleep(1000); // Simulate work

        if (i % 50 == 0) {
            emit progressUpdated(i, total);
        }
    }

    emit resultReady(sum / total);
    emit finished();
}
```

### Controller: Setting Up the Worker + Thread

```cpp
// controller.h
#pragma once
#include <QObject>
#include <QThread>
#include "dataworker.h"

class Controller : public QObject
{
    Q_OBJECT

public:
    explicit Controller(QObject* parent = nullptr);
    ~Controller();

    void runComputation(const QVector<int>& data);
    void cancelComputation();

signals:
    // These signals are connected to the worker's slots (queued across thread boundary)
    void operationRequested(const QVector<int>& data);
    void cancellationRequested();

private slots:
    void handleResult(double result);
    void handleProgress(int current, int total);
    void handleError(const QString& error);

private:
    QThread*    m_thread = nullptr;
    DataWorker* m_worker = nullptr;
};
```

```cpp
// controller.cpp
#include "controller.h"
#include <QDebug>

Controller::Controller(QObject* parent)
    : QObject(parent)
{
    // 1. Create the thread (parent = this so it's cleaned up with Controller)
    m_thread = new QThread(this);

    // 2. Create the worker WITHOUT a parent — it must have no parent to be moved
    m_worker = new DataWorker(); // No parent!

    // 3. Move the worker to the thread
    //    After this call, m_worker's thread affinity = m_thread
    m_worker->moveToThread(m_thread);

    // 4. Connect signals/slots BEFORE starting the thread
    //    These use Qt::QueuedConnection automatically across thread boundaries

    // Main → Worker (sends work requests across thread boundary)
    connect(this,     &Controller::operationRequested,
            m_worker, &DataWorker::startProcessing);

    connect(this,     &Controller::cancellationRequested,
            m_worker, &DataWorker::cancelProcessing);

    // Worker → Main (results delivered back to GUI thread)
    connect(m_worker, &DataWorker::resultReady,
            this,     &Controller::handleResult);

    connect(m_worker, &DataWorker::progressUpdated,
            this,     &Controller::handleProgress);

    connect(m_worker, &DataWorker::errorOccurred,
            this,     &Controller::handleError);

    // 5. Cleanup: when thread finishes, delete the worker
    connect(m_thread, &QThread::finished,
            m_worker, &QObject::deleteLater);

    // 6. Start the thread's event loop
    m_thread->start();
}

Controller::~Controller()
{
    // Signal worker to stop, then wait for thread
    emit cancellationRequested();
    m_thread->quit();
    m_thread->wait();
    // m_worker will be deleted by the QThread::finished → deleteLater connection
}

void Controller::runComputation(const QVector<int>& data)
{
    emit operationRequested(data); // Queued: delivered to worker's event loop
}

void Controller::cancelComputation()
{
    emit cancellationRequested();
}

void Controller::handleResult(double result)
{
    // Runs on MAIN thread — safe to update UI here
    qDebug() << "Result:" << result;
}

void Controller::handleProgress(int current, int total)
{
    qDebug() << "Progress:" << current << "/" << total;
}

void Controller::handleError(const QString& error)
{
    qDebug() << "Error:" << error;
}
```

### moveToThread Architecture Diagram

```
  ┌─────────────────────────────────────────────────────────────┐
  │                        MAIN THREAD                          │
  │                                                             │
  │   Controller object                                         │
  │   ┌─────────────────────────┐                               │
  │   │ emit operationReq.(data)├───────────────────────────┐   │
  │   │  emit cancellationReq() ├────────────────────────┐  │   │
  │   │                         │                        │  │   │
  │   │  handleResult(r) ◄──────┼──────────────────────┐ │  │   │
  │   │  handleProgress(i,n)◄───┼────────────────────┐ │ │  │   │
  │   └─────────────────────────┘                    │ │ │  │   │
  │                                                  │ │ │  │   │
  │   QThread object (m_thread)                      │ │ │  │   │
  │   ┌─────────────────────────┐                    │ │ │  │   │
  │   │  .start()               │                    │ │ │  │   │
  │   │  .quit()                │                    │ │ │  │   │
  │   └─────────────────────────┘                    │ │ │  │   │
  └──────────────────────────────────────────────────┼─┼─┼──┼───┘
              Qt::QueuedConnection (thread boundary) │ │ │  │
  ┌──────────────────────────────────────────────────┼─┼─┼──┼───┐
  │                        WORKER THREAD             │ │ │  │   │
  │                                                  │ │ │  │   │
  │ DataWorker object (lives here after moveToThread)│ │ │  │   │
  │   ┌─────────────────────────┐                    │ │ │  │   │
  │   │  startProcessing(data)◄─┼────────────────────┼─┼─┼──┘   │
  │   │  cancelProcessing() ◄───┼────────────────────┼─┼─┘      │
  │   │                         │                    │ │        │
  │   │  emit resultReady(r)────┼────────────────────┘ │        │
  │   │  emit progressUpdated() ┼──────────────────────┘        │
  │   └─────────────────────────┘                               │
  │                                                             │
  │  Event Loop (QThread::exec() — started by m_thread->start())│
  └─────────────────────────────────────────────────────────────┘
```

---

## Thread Affinity and Signal/Slot Connections

### Connection Types

Qt selects a connection type automatically based on whether sender and receiver live in the same thread.

```
Qt::AutoConnection (default)
─────────────────────────────
Same thread?     → Qt::DirectConnection  (synchronous call)
Different thread?→ Qt::QueuedConnection  (posted to receiver's event loop)
```

```cpp
// Explicit connection types — usually AutoConnection is correct
connect(sender, &Sender::signal, receiver, &Receiver::slot);
// equivalent to:
connect(sender, &Sender::signal, receiver, &Receiver::slot, Qt::AutoConnection);

// Force queued even if same thread (rare):
connect(sender, &Sender::signal, receiver, &Receiver::slot, Qt::QueuedConnection);

// Force direct even across threads (DANGEROUS — not thread-safe unless you know what you're doing):
connect(sender, &Sender::signal, receiver, &Receiver::slot, Qt::DirectConnection);
```

### Visualizing AutoConnection Behavior

```
  Scenario A: Same-thread AutoConnection
  ════════════════════════════════════════
  Thread 1
  ┌──────────────────────────────────────┐
  │  Sender::signal() emitted            │
  │         │                            │
  │         ▼ (direct call, synchronous) │
  │  Receiver::slot() executed           │
  │         │                            │
  │         ▼ (returns to caller)        │
  │  emit returns                        │
  └──────────────────────────────────────┘

  Scenario B: Cross-thread AutoConnection (QueuedConnection)
  ════════════════════════════════════════════════════════════
  Thread 1 (sender)          Thread 2 (receiver — event loop)
  ┌──────────────────┐       ┌──────────────────────────────┐
  │ emit signal(42)  │       │  Event Loop                  │
  │ ┌─────────────┐  │       │  ┌────────────────────────┐  │
  │ │ Posts event │──┼──────►│  │  QMetaCallEvent posted │  │
  │ │ to Thread 2 │  │       │  └───────────┬────────────┘  │
  │ └─────────────┘  │       │              │               │
  │  emit returns    │       │              ▼               │
  │  immediately     │       │  Receiver::slot(42) called   │
  └──────────────────┘       └──────────────────────────────┘
```

### Thread Affinity Rules

```cpp
// Rule 1: A QObject's slots execute in its thread affinity
QObject* obj = new QObject();
// obj->thread() == QThread::currentThread() == Main Thread

obj->moveToThread(workerThread);
// NOW obj->thread() == workerThread
// Slots on obj execute on workerThread's event loop

// Rule 2: QObjects with parents CANNOT be moved
QObject* parent = new QObject();
QObject* child  = new QObject(parent);
child->moveToThread(workerThread); // WARNING: This will fail/warn!
// Solution: move the parent instead, or create child without parent

// Rule 3: You cannot move a QObject to a thread it doesn't own the mutex for
// (Only move from thread affinity you currently own)
```

### Lambda Slots and Thread Context

```cpp
// CRITICAL: Lambdas need an explicit context object!
QThread* workerThread = new QThread(this);
DataWorker* worker = new DataWorker();
worker->moveToThread(workerThread);

// BAD: No context — lambda runs on SENDER's thread (worker thread)
connect(worker, &DataWorker::resultReady, [this](double r) {
    label->setText(QString::number(r)); // CRASH: GUI updated from wrong thread!
});

// GOOD: Provide 'this' as context — lambda runs on THIS object's thread (main)
connect(worker, &DataWorker::resultReady, this, [this](double r) {
    label->setText(QString::number(r)); // Safe: runs on main thread
});
```

---

## Safe Deletion of Threaded Objects

Deleting threaded objects incorrectly is a leading cause of crashes in Qt applications. Qt provides well-established patterns for safe cleanup.

### Pattern 1: deleteLater with QThread::finished

```cpp
// The canonical safe teardown pattern
class ThreadedController : public QObject
{
    Q_OBJECT
public:
    ThreadedController()
    {
        m_thread = new QThread(this);
        m_worker = new DataWorker(); // No parent!
        m_worker->moveToThread(m_thread);

        // When thread finishes → schedule worker deletion on its own thread
        connect(m_thread, &QThread::finished,
                m_worker, &QObject::deleteLater);

        m_thread->start();
    }

    ~ThreadedController()
    {
        // Tell the event loop in m_thread to stop
        m_thread->quit();

        // Wait for thread to fully finish (join)
        // m_thread itself is a child of 'this' — deleted automatically
        m_thread->wait();

        // m_worker is already scheduled for deletion via the connection above
        // Do NOT delete m_worker manually here!
    }

private:
    QThread*    m_thread = nullptr;
    DataWorker* m_worker = nullptr;
};
```

### Pattern 2: Worker-Initiated Shutdown

```cpp
// Worker signals when it's done, triggering cleanup chain
DataWorker* worker = new DataWorker();
QThread* thread = new QThread();
worker->moveToThread(thread);

//  Chain: worker done → quit thread → thread finished → delete worker
connect(worker, &DataWorker::finished,
        thread, &QThread::quit);

connect(thread, &QThread::finished,
        worker, &QObject::deleteLater);

connect(thread, &QThread::finished,
        thread, &QObject::deleteLater);

thread->start();
emit startWork(); // Worker eventually emits finished()
```

### Shutdown Sequence Diagram

```
  Main Thread                      Worker Thread
  ┌───────────────────────┐        ┌──────────────────────┐
  │                       │        │                      │
  │  ~Controller()        │        │  event loop running  │
  │     │                 │        │                      │
  │     ▼                 │        │                      │
  │  m_thread->quit() ────┼───────►│  posts Quit event    │
  │     │                 │        │  event loop exits    │
  │     │                 │        │  QThread::finished() │
  │     ▼                 │◄───────┤  signal emitted      │
  │  m_thread->wait() ────┤        │  thread OS-level done│
  │  (blocks here)        │        └──────────────────────┘
  │     │                 │
  │  wait() returns       │
  │     │                 │
  │     ▼                 │  (deleteLater connection fires in main event loop)
  │  m_worker->deleteLater│  ← scheduled by QThread::finished → deleteLater
  │  (deferred deletion)  │
  └───────────────────────┘
```

### Pattern 3: RAII Wrapper for Thread Lifetime

```cpp
// A reusable RAII helper that ensures safe teardown
class ThreadGuard
{
public:
    explicit ThreadGuard(QThread* thread) : m_thread(thread) {}

    ~ThreadGuard()
    {
        if (m_thread && m_thread->isRunning()) {
            m_thread->quit();
            if (!m_thread->wait(5000)) { // 5 second timeout
                qWarning() << "Thread did not finish in time, terminating";
                m_thread->terminate();
                m_thread->wait();
            }
        }
    }

    // Non-copyable
    ThreadGuard(const ThreadGuard&) = delete;
    ThreadGuard& operator=(const ThreadGuard&) = delete;

private:
    QThread* m_thread;
};

// Usage:
class MyService : public QObject
{
public:
    MyService()
    {
        m_thread = new QThread(this);
        m_worker = new HeavyWorker();
        m_worker->moveToThread(m_thread);
        connect(m_thread, &QThread::finished, m_worker, &QObject::deleteLater);
        m_guard = std::make_unique<ThreadGuard>(m_thread);
        m_thread->start();
    }
    // Destructor: m_guard goes out of scope → ThreadGuard::~ThreadGuard() → safe quit/wait

private:
    QThread*                    m_thread = nullptr;
    HeavyWorker*                m_worker = nullptr;
    std::unique_ptr<ThreadGuard> m_guard;
};
```

---

## Advanced Patterns

### Multiple Workers on One Thread (Thread Pool Style)

```cpp
// One thread can host multiple workers
QThread* sharedThread = new QThread(this);

WorkerA* workerA = new WorkerA(); workerA->moveToThread(sharedThread);
WorkerB* workerB = new WorkerB(); workerB->moveToThread(sharedThread);

connect(sharedThread, &QThread::finished, workerA, &QObject::deleteLater);
connect(sharedThread, &QThread::finished, workerB, &QObject::deleteLater);

sharedThread->start();
// Both workers' slots execute sequentially on the same thread
```

### Initialisation Slot Pattern

Sometimes a worker needs to initialise resources that must be created on the worker thread (e.g., a `QTimer` that must fire on the worker's event loop).

```cpp
class NetworkWorker : public QObject
{
    Q_OBJECT
public slots:
    void initialize() {
        // This slot runs on the worker thread after start
        m_timer = new QTimer(this); // Created on worker thread → owned by it
        connect(m_timer, &QTimer::timeout, this, &NetworkWorker::poll);
        m_timer->start(100);
    }

    void poll() { /* fetch data */ }

private:
    QTimer* m_timer = nullptr;
};

// Setup:
NetworkWorker* worker = new NetworkWorker();
QThread* thread = new QThread();
worker->moveToThread(thread);

// Connect thread started → worker init (runs on worker thread)
connect(thread, &QThread::started, worker, &NetworkWorker::initialize);
connect(thread, &QThread::finished, worker, &QObject::deleteLater);
thread->start(); // → QThread::started → NetworkWorker::initialize on worker thread
```

### QThread Subclass With Event Loop

```cpp
// Occasionally you need both run() and an event loop
class HybridThread : public QThread
{
    Q_OBJECT

protected:
    void run() override
    {
        // Do one-time setup on this thread
        setupHardware();

        // Enter the event loop (enables queued slots, timers, etc.)
        exec(); // Blocks until quit() is called

        // Teardown after event loop exits
        cleanupHardware();
    }

private:
    void setupHardware()   { /* ... */ }
    void cleanupHardware() { /* ... */ }
};
```

---

## Common Pitfalls

### Pitfall 1: Creating QObjects in run() Without Event Loop

```cpp
// WRONG
void MyThread::run()
{
    QTimer* timer = new QTimer(this); // Timer has affinity to THIS thread
    timer->start(100); // Fires on this thread — but is there an event loop?
    // Without exec(), timers and queued connections never fire!
}

// CORRECT — Option A: Call exec() to enable event loop
void MyThread::run()
{
    QTimer* timer = new QTimer();
    connect(timer, &QTimer::timeout, this, &MyThread::onTimeout);
    timer->start(100);
    exec(); // Now the event loop processes timer events
    delete timer; // cleanup after exec() returns
}

// CORRECT — Option B: Use Worker Object Pattern (preferred)
```

### Pitfall 2: Accessing GUI from Worker Thread

```cpp
// WRONG: Never touch QWidget/GUI objects from a non-GUI thread
void DataWorker::startProcessing()
{
    // m_label is a QLabel owned by the main thread
    m_label->setText("Processing..."); // CRASH or undefined behaviour!
}

// CORRECT: Emit a signal and let the main thread update the GUI
void DataWorker::startProcessing()
{
    emit statusChanged("Processing..."); // Delivered to main thread via AutoConnection
}
// In main thread:
connect(worker, &DataWorker::statusChanged, label, &QLabel::setText);
```

### Pitfall 3: Deleting Worker While Running

```cpp
// WRONG
DataWorker* worker = new DataWorker();
worker->moveToThread(thread);
thread->start();

delete worker; // CRASH: Deleting object from wrong thread while it may be in a slot!

// CORRECT
worker->deleteLater(); // Posts a deferred deletion event to the worker's own thread
// OR connect QThread::finished to deleteLater as shown above
```

### Pitfall 4: Using QThread as a Worker (The Anti-Pattern)

```cpp
// WRONG: Storing data/logic in QThread subclass
class BadThread : public QThread
{
    Q_OBJECT
    QNetworkAccessManager m_network; // WRONG — lives in QThread object = main thread
    // But run() executes on new thread, creating thread-affinity mismatch
    void run() override {
        m_network.get(...); // CRASH: using object from wrong thread
    }
};

// CORRECT: QThread is just a thread handle; put logic in a QObject worker
```

---

## Comparison: Subclassing vs. Worker Object

```
  ┌────────────────────┬──────────────────────────┬──────────────────────────┐
  │ Aspect             │ QThread Subclass         │ Worker Object Pattern    │
  ├────────────────────┼──────────────────────────┼──────────────────────────┤
  │ Code structure     │ All-in-one               │ Separated concerns       │
  │ Event loop         │ Only with exec()         │ Always available         │
  │ Signal/slot work   │ Manual thread checks     │ Automatic via affinity   │
  │ Multiple workers   │ One thread = one purpose │ Many workers, one thread │
  │ Testability        │ Hard (tied to thread)    │ Easy (test worker alone) │
  │ Qt recommendation  │ Not preferred            │ Preferred                │
  │ Best for           │ Simple, run-and-done jobs│ Event-driven work        │
  └────────────────────┴──────────────────────────┴──────────────────────────┘
```

---

## Summary

Qt's threading model, built around `QThread` and `QObject`, provides a safe and expressive way to write multi-threaded applications without manual mutex locking in the common case.

**Key takeaways:**

- **Use the Worker Object Pattern** (`moveToThread`) as the default approach. Create a `QObject`-based worker with slots for work and signals for results, then move it to a dedicated `QThread`.
- **Thread affinity** determines which thread executes a slot. After `moveToThread()`, the worker's slots run on the worker thread. GUI slots always run on the main thread.
- **`Qt::AutoConnection`** (the default) automatically selects direct or queued connections based on whether the sender and receiver share a thread. Cross-thread signals become asynchronous queued messages.
- **Always provide a context object** when connecting to lambda slots, or the lambda will run on the sender's thread rather than the intended receiver's thread.
- **Never touch GUI objects from a worker thread.** Emit signals and let the main thread handle UI updates.
- **For safe teardown**, connect `QThread::finished` to the worker's `deleteLater()`. Call `quit()` then `wait()` in the owning object's destructor. Never `delete` a worker object directly from a different thread.
- **`deleteLater()`** is the thread-safe way to schedule destruction of a `QObject` — it posts an event to the object's own event loop.
- Subclassing `QThread` is acceptable for simple fire-and-forget tasks but lacks the flexibility and testability of the Worker Object Pattern.

By following these patterns, Qt applications can reliably exploit multi-core processors while keeping UI responsiveness and avoiding the classic pitfalls of multi-threaded programming.