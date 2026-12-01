# 103. Qt6 Concurrency Reference

### A Comprehensive Developer Reference
*Threads · Mutexes · Semaphores · Condition Variables · Concurrent Algorithms · Futures · Atomic Types*

> **Version:** Qt 6.x | C++17/20  
> **Covers:** `QThread` · `QRunnable` · `QThreadPool` · `QMutex` · `QReadWriteLock` · `QSemaphore` · `QWaitCondition` · `QAtomicInt` / `QAtomicPointer` · `QtConcurrent` · `QFuture` · `QPromise`

---

## Table of Contents

1. [Introduction](#1-introduction)
2. [QThread — Managing Threads](#2-qthread--managing-threads)
3. [QRunnable and QThreadPool](#3-qrunnable-and-qthreadpool)
4. [QMutex and QMutexLocker](#4-qmutex-and-qmutexlocker)
5. [QRecursiveMutex](#5-qrecursivemutex)
6. [QReadWriteLock](#6-qreadwritelock)
7. [QSemaphore](#7-qsemaphore)
8. [QWaitCondition](#8-qwaitcondition)
9. [QAtomicInt, QAtomicInteger and QAtomicPointer](#9-qatomicint-qatomicinteger-and-qatomicpointer)
10. [QtConcurrent — High-Level Parallel Algorithms](#10-qtconcurrent--high-level-parallel-algorithms)
11. [QFuture and QFutureWatcher](#11-qfuture-and-qfuturewatcher)
12. [QPromise](#12-qpromise)
13. [Thread-Local Storage — QThreadStorage](#13-thread-local-storage--qthreadstorage)
14. [Inter-Thread Communication Patterns](#14-inter-thread-communication-patterns)
15. [Common Pitfalls and Anti-Patterns](#15-common-pitfalls-and-anti-patterns)
16. [Concurrency Primitive Comparison](#16-concurrency-primitive-comparison)
17. [Quick Reference Card](#17-quick-reference-card)
18. [Further Reading](#18-further-reading)

---

## 1. Introduction

Qt provides a rich, portable concurrency toolkit that spans multiple abstraction levels — from low-level atomic operations and OS mutexes all the way up to high-level parallel algorithms and composable futures. Understanding which layer to use, and when, is the key to writing correct, performant Qt applications.

### 1.1 The Abstraction Layers

```
┌──────────────────────────────────────────────────────────────┐
│  QtConcurrent   QFuture / QPromise   (highest level)         │
├──────────────────────────────────────────────────────────────┤
│  QThreadPool    QRunnable                                    │
├──────────────────────────────────────────────────────────────┤
│  QThread                                                     │
├──────────────────────────────────────────────────────────────┤
│  QMutex  QReadWriteLock  QSemaphore  QWaitCondition          │
├──────────────────────────────────────────────────────────────┤
│  QAtomicInt  QAtomicPointer          (lowest level)          │
└──────────────────────────────────────────────────────────────┘
```

**Rule of thumb:** prefer the highest abstraction level that meets your requirements. `QtConcurrent` and `QFuture` cover the majority of use-cases. Drop down to `QThread` when you need precise lifetime control or event-loop integration. Use mutex primitives only when shared mutable state is unavoidable.

### 1.2 Qt's Threading Rules

- **QObjects have thread affinity.** Every `QObject` lives on one thread (its *owner* thread). Only that thread should call its methods directly.
- **GUI objects must live on the main thread.** `QWidget` and all subclasses are not thread-safe. Always update the UI from the main thread.
- **Signals and slots are thread-safe across threads.** When a connection crosses thread boundaries Qt automatically uses a *queued connection*, posting an event to the receiver's event loop. The call is asynchronous.
- **Data protection is your responsibility.** Qt does not lock your data for you. Protect every piece of shared mutable state with an appropriate primitive.

### 1.3 Vocabulary

| Term | Meaning |
|---|---|
| **Critical section** | A region of code that must not be executed concurrently by multiple threads |
| **Race condition** | A bug where the outcome depends on the relative timing of threads |
| **Deadlock** | Two or more threads waiting on each other indefinitely |
| **Starvation** | A thread is perpetually denied access to a resource |
| **Thread affinity** | The owning thread of a `QObject` |
| **Queued connection** | An inter-thread signal–slot connection using Qt's event queue |
| **Reentrant** | Safe to call from multiple threads if each call uses distinct data |
| **Thread-safe** | Safe to call from multiple threads even on shared data |

---

## 2. QThread — Managing Threads

> **Header:** `#include <QThread>`  
> **Purpose:** Represents and controls an OS thread; hosts a `QEventLoop` that enables queued signal–slot connections.

### 2.1 Two Valid Usage Models

Qt supports two distinct patterns for using `QThread`. Choosing the wrong one is a common source of bugs.

#### Model A — Worker Object (Recommended)

Create a plain `QObject` worker, move it onto a `QThread`, and communicate via signals and slots. The `QThread` itself is owned by the creating thread; the worker object lives on the new thread.

```cpp
// worker.h
class Worker : public QObject {
    Q_OBJECT
public slots:
    void doWork(const QString &param);
signals:
    void resultReady(const QString &result);
    void errorOccurred(const QString &error);
};

// worker.cpp
void Worker::doWork(const QString &param) {
    // This runs on the worker thread — safe to do long operations
    QString result;
    try {
        result = heavyComputation(param);
        emit resultReady(result);
    } catch (const std::exception &e) {
        emit errorOccurred(QString::fromStdString(e.what()));
    }
}

// controller.cpp — sets up the thread/worker pair
class Controller : public QObject {
    Q_OBJECT
public:
    Controller() {
        auto *worker = new Worker;
        worker->moveToThread(&m_thread);

        // Cleanup: worker deleted when thread finishes
        connect(&m_thread, &QThread::finished, worker, &QObject::deleteLater);

        // Wire signals across thread boundary (auto-queued)
        connect(this,   &Controller::operate,     worker, &Worker::doWork);
        connect(worker, &Worker::resultReady,      this,   &Controller::handleResult);
        connect(worker, &Worker::errorOccurred,    this,   &Controller::handleError);

        m_thread.start();
    }
    ~Controller() {
        m_thread.quit();
        m_thread.wait();
    }

signals:
    void operate(const QString &param);

private slots:
    void handleResult(const QString &r) { qDebug() << "Result:" << r; }
    void handleError(const QString &e)  { qDebug() << "Error:"  << e; }

private:
    QThread m_thread;
};
```

#### Model B — Subclassing QThread

Subclass `QThread` and override `run()`. The overridden `run()` executes on the new thread. Only use this when the thread does *not* need an event loop (e.g., a tight processing loop).

```cpp
class CompressionThread : public QThread {
    Q_OBJECT
public:
    explicit CompressionThread(QByteArray data, QObject *parent = nullptr)
        : QThread(parent), m_data(std::move(data)) {}

signals:
    void compressionDone(QByteArray compressed);

protected:
    void run() override {
        // Executes on the new thread — no event loop here
        QByteArray compressed = qCompress(m_data, 9);
        emit compressionDone(compressed);  // queued back to main thread
    }

private:
    QByteArray m_data;
};

// Usage
auto *t = new CompressionThread(rawData, this);
connect(t, &CompressionThread::compressionDone,
        this, &MyClass::onCompressionDone);
connect(t, &QThread::finished, t, &QObject::deleteLater);
t->start();
```

> ⚠️ **Warning:** Do NOT call `QThread::exec()` from `run()` when using Model B unless you explicitly need an event loop inside your subclass — and if you do, Model A is almost certainly cleaner.

### 2.2 QThread API Summary

| Method | Description |
|---|---|
| `start(Priority)` | Start the thread (calls `run()`) |
| `quit()` | Ask the event loop to exit (posts `QEvent::Quit`) |
| `exit(int)` | Exit the event loop with a return code |
| `wait(deadline)` | Block until the thread finishes or deadline expires |
| `terminate()` | **Dangerous** — forcibly kill the thread (avoid) |
| `isRunning()` | True while the thread is executing |
| `isFinished()` | True after `run()` has returned |
| `currentThread()` | Static — returns the calling thread's `QThread*` |
| `msleep(n)` / `usleep(n)` | Sleep (static helpers) |
| `setPriority(p)` | Set OS scheduling priority |
| `moveToThread(thread)` | Move a `QObject` to another thread |

### 2.3 Thread Priorities

```cpp
m_thread.start(QThread::HighPriority);

// Available priorities (lowest to highest):
// QThread::IdlePriority
// QThread::LowestPriority
// QThread::LowPriority
// QThread::NormalPriority     (default)
// QThread::HighPriority
// QThread::HighestPriority
// QThread::TimeCriticalPriority
// QThread::InheritPriority    (inherit from parent)
```

### 2.4 Use-Case: Thread with Event Loop for Long-Running Service

```cpp
class SerialReaderService : public QObject {
    Q_OBJECT
public:
    SerialReaderService() {
        m_worker = new SerialWorker;
        m_worker->moveToThread(&m_thread);

        connect(&m_thread, &QThread::started,   m_worker, &SerialWorker::init);
        connect(&m_thread, &QThread::finished,  m_worker, &QObject::deleteLater);
        connect(m_worker,  &SerialWorker::frame, this,     &SerialReaderService::frameReceived);

        m_thread.setObjectName("SerialThread");  // visible in debuggers
        m_thread.start();
    }
    ~SerialReaderService() {
        QMetaObject::invokeMethod(m_worker, "shutdown", Qt::QueuedConnection);
        m_thread.quit();
        m_thread.wait(5000);
    }

signals:
    void frameReceived(QByteArray frame);

private:
    QThread       m_thread;
    SerialWorker *m_worker = nullptr;
};
```

---

## 3. QRunnable and QThreadPool

> **Header:** `#include <QRunnable>` / `#include <QThreadPool>`  
> **Purpose:** Lightweight task-based concurrency. Submit small units of work to a managed pool of threads without creating `QThread`s manually.

### 3.1 QRunnable

Subclass `QRunnable` and override `run()`. Submit to a `QThreadPool`. `QRunnable` has no signals/slots (it is not a `QObject`) — communicate results back via `QMutex`, `QPromise`, or `std::atomic`.

```cpp
class ThumbnailTask : public QRunnable {
public:
    ThumbnailTask(const QString &path, std::function<void(QImage)> callback)
        : m_path(path), m_callback(std::move(callback))
    {
        setAutoDelete(true);  // pool deletes this after run() returns
    }

    void run() override {
        QImage img(m_path);
        QImage thumb = img.scaled(128, 128, Qt::KeepAspectRatio,
                                  Qt::SmoothTransformation);
        m_callback(thumb);  // call back — ensure callback is thread-safe
    }

private:
    QString                    m_path;
    std::function<void(QImage)> m_callback;
};

// Submit to global pool
QThreadPool::globalInstance()->start(new ThumbnailTask(
    "/home/user/photo.jpg",
    [](QImage thumb) {
        // NOTE: this lambda runs on the pool thread — post to main thread
        QMetaObject::invokeMethod(qApp, [thumb]() {
            // safe UI update here
        });
    }
));
```

### 3.2 QThreadPool API Summary

| Method | Description |
|---|---|
| `globalInstance()` | The process-wide default pool (static) |
| `start(QRunnable*, priority)` | Submit a task |
| `tryStart(QRunnable*)` | Submit only if a thread is immediately free |
| `setMaxThreadCount(n)` | Cap the number of concurrent threads |
| `maxThreadCount()` | Current cap |
| `activeThreadCount()` | Threads currently executing |
| `waitForDone(ms)` | Block until all tasks finish (or timeout) |
| `clear()` | Remove queued (not yet running) tasks |
| `setExpiryTimeout(ms)` | Idle threads are released after this timeout |
| `reserveThread()` | Declare that the calling thread is doing pool work |
| `releaseThread()` | Undo `reserveThread()` |

### 3.3 Use-Case: Batch Image Processing with a Custom Pool

```cpp
class ImageProcessor : public QObject {
    Q_OBJECT
public:
    ImageProcessor() {
        m_pool.setMaxThreadCount(QThread::idealThreadCount());
        m_pool.setObjectName("ImagePool");
    }

    void processAll(const QStringList &paths) {
        m_remaining.store(paths.size());

        for (const QString &path : paths) {
            m_pool.start(QRunnable::create([this, path]() {
                processOne(path);
            }));
        }
    }

    void waitForAll() { m_pool.waitForDone(); }

signals:
    void allDone();

private:
    void processOne(const QString &path) {
        QImage img(path);
        img = applyFilters(img);
        img.save(path + "_out.jpg");

        if (m_remaining.fetch_sub(1) == 1) {
            // Last task — notify main thread
            QMetaObject::invokeMethod(this, &ImageProcessor::allDone,
                                      Qt::QueuedConnection);
        }
    }

    QThreadPool        m_pool;
    std::atomic<int>   m_remaining{0};
};
```

### 3.4 Lambda Tasks (Qt 5.15+)

```cpp
// QRunnable::create wraps any callable — no subclass needed
auto *task = QRunnable::create([]() {
    qDebug() << "Running on thread" << QThread::currentThread();
});
task->setAutoDelete(true);
QThreadPool::globalInstance()->start(task);

// Inline lambda — even simpler
QThreadPool::globalInstance()->start(QRunnable::create([]() {
    heavyWork();
}));
```

---

## 4. QMutex and QMutexLocker

> **Header:** `#include <QMutex>`  
> **Purpose:** Mutual exclusion — ensures only one thread executes a critical section at a time.

### 4.1 QMutex Basics

```cpp
class Counter {
public:
    void increment() {
        m_mutex.lock();
        ++m_value;
        m_mutex.unlock();
    }

    int value() const {
        m_mutex.lock();
        int v = m_value;
        m_mutex.unlock();
        return v;
    }

private:
    mutable QMutex m_mutex;
    int            m_value = 0;
};
```

### 4.2 QMutexLocker — RAII Lock Guard

Always prefer `QMutexLocker` over manual `lock()`/`unlock()`. It releases the mutex when it goes out of scope, even if an exception is thrown.

```cpp
class SafeQueue {
public:
    void enqueue(const QString &item) {
        QMutexLocker locker(&m_mutex);  // locked here
        m_queue.enqueue(item);
    }   // unlocked here automatically

    QString dequeue() {
        QMutexLocker locker(&m_mutex);
        if (m_queue.isEmpty()) return {};
        return m_queue.dequeue();
    }

    int size() const {
        QMutexLocker locker(&m_mutex);
        return m_queue.size();
    }

private:
    mutable QMutex  m_mutex;
    QQueue<QString> m_queue;
};
```

### 4.3 QMutex API Summary

| Method | Description |
|---|---|
| `lock()` | Acquire the mutex (blocks if already locked) |
| `unlock()` | Release the mutex |
| `tryLock(timeout_ms)` | Attempt to acquire; return false on timeout |
| `tryLock()` | Non-blocking attempt |

### 4.4 Use-Case: Protecting a Shared Cache

```cpp
class SessionCache {
public:
    void put(const QString &key, const QByteArray &data) {
        QMutexLocker lock(&m_mutex);
        m_cache[key] = data;

        // Evict oldest if over capacity
        while (m_cache.size() > MAX_ENTRIES)
            m_cache.erase(m_cache.begin());
    }

    std::optional<QByteArray> get(const QString &key) const {
        QMutexLocker lock(&m_mutex);
        auto it = m_cache.find(key);
        if (it == m_cache.end()) return std::nullopt;
        return it.value();
    }

    void remove(const QString &key) {
        QMutexLocker lock(&m_mutex);
        m_cache.remove(key);
    }

private:
    static constexpr int MAX_ENTRIES = 256;
    mutable QMutex               m_mutex;
    QMap<QString, QByteArray>    m_cache;
};
```

### 4.5 Use-Case: Scope-Limited Lock Regions

```cpp
void processData(DataStore &store, const Config &config) {
    QList<Record> snapshot;

    {
        QMutexLocker lock(&store.mutex());
        snapshot = store.records();  // take a snapshot under lock
    }
    // Lock released here — heavy processing does not hold the mutex

    for (const auto &rec : snapshot) {
        heavyTransform(rec, config);  // may take seconds
    }

    {
        QMutexLocker lock(&store.mutex());
        store.commitResults(snapshot);  // brief lock for write-back
    }
}
```

> ⚠️ **Warning:** Never call unknown external code while holding a mutex. If that code also tries to acquire the same mutex you will deadlock.

---

## 5. QRecursiveMutex

> **Header:** `#include <QRecursiveMutex>`  
> **Purpose:** A mutex that allows the **same thread** to lock it multiple times without deadlocking.

### 5.1 When to Use

Use `QRecursiveMutex` only when a function that already holds a lock might call another function that tries to acquire the same lock, and refactoring to avoid this is impractical. Prefer non-recursive mutexes — they make lock ordering errors visible immediately.

```cpp
class RecursiveTree {
public:
    // May call itself recursively — must use recursive mutex
    int countNodes(const Node *node = nullptr) const {
        QMutexLocker lock(&m_mutex);
        if (!node) node = m_root;
        if (!node) return 0;

        int count = 1;
        for (const auto *child : node->children)
            count += countNodes(child);  // re-enters the lock — OK with QRecursiveMutex
        return count;
    }

    void addChild(Node *parent, Node *child) {
        QMutexLocker lock(&m_mutex);
        parent->children.append(child);
    }

private:
    mutable QRecursiveMutex m_mutex;
    Node                   *m_root = nullptr;
};
```

> 💡 **Tip:** If you find yourself reaching for `QRecursiveMutex`, consider whether the recursive calls could instead operate on a snapshot of the data taken before entering the outer lock.

---

## 6. QReadWriteLock

> **Header:** `#include <QReadWriteLock>`  
> **Purpose:** Allows concurrent reads but exclusive writes — significantly higher throughput than a plain mutex for read-heavy workloads.

### 6.1 Semantics

- **Multiple readers** may hold the read lock simultaneously.
- **One writer** holds the write lock exclusively — no readers or other writers allowed.
- Writers block until all active readers finish; readers block when a writer is waiting (to prevent writer starvation).

### 6.2 QReadWriteLock API

| Method | Description |
|---|---|
| `lockForRead()` | Acquire shared read lock (blocks if write-locked) |
| `lockForWrite()` | Acquire exclusive write lock |
| `tryLockForRead(ms)` | Non-blocking read attempt |
| `tryLockForWrite(ms)` | Non-blocking write attempt |
| `unlock()` | Release either kind of lock |

### 6.3 QReadLocker / QWriteLocker — RAII Wrappers

```cpp
class ConfigStore {
public:
    QString value(const QString &key) const {
        QReadLocker lock(&m_rwLock);   // shared — multiple threads can read
        return m_map.value(key);
    }

    QStringList allKeys() const {
        QReadLocker lock(&m_rwLock);
        return m_map.keys();
    }

    void setValue(const QString &key, const QString &val) {
        QWriteLocker lock(&m_rwLock);  // exclusive — no readers during write
        m_map[key] = val;
    }

    void loadFromFile(const QString &path) {
        QWriteLocker lock(&m_rwLock);
        m_map.clear();
        // ... parse file and populate m_map
    }

private:
    mutable QReadWriteLock        m_rwLock;
    QHash<QString, QString>       m_map;
};
```

### 6.4 Use-Case: In-Memory Read-Heavy Index

```cpp
class InvertedIndex {
public:
    // Called frequently by multiple query threads
    QList<int> lookup(const QString &term) const {
        QReadLocker lock(&m_lock);
        return m_index.value(term);
    }

    // Called occasionally by the indexer thread
    void addDocument(int docId, const QStringList &terms) {
        QWriteLocker lock(&m_lock);
        for (const QString &term : terms)
            m_index[term].append(docId);
    }

    void rebuild(const QHash<QString, QList<int>> &newIndex) {
        QWriteLocker lock(&m_lock);
        m_index = newIndex;  // swap in new index atomically
    }

private:
    mutable QReadWriteLock              m_lock;
    QHash<QString, QList<int>>          m_index;
};
```

> ⚠️ **When not to use QReadWriteLock:** If writes are as frequent as reads, or if the critical section is very short (< a few microseconds), a plain `QMutex` is often faster because `QReadWriteLock` has higher bookkeeping overhead.

---

## 7. QSemaphore

> **Header:** `#include <QSemaphore>`  
> **Purpose:** A counting semaphore — controls access to a pool of identical resources.

### 7.1 Concept

A semaphore starts with a count *n*. Each `acquire()` decrements the count; each `release()` increments it. Threads block on `acquire()` when the count is zero.

### 7.2 QSemaphore API

| Method | Description |
|---|---|
| `QSemaphore(n)` | Initialise with *n* available resources |
| `acquire(n = 1)` | Consume *n* resources (blocks if insufficient) |
| `release(n = 1)` | Return *n* resources |
| `tryAcquire(n, ms)` | Non-blocking attempt with optional timeout |
| `available()` | Current resource count |

### 7.3 Use-Case: Bounded Thread-Safe Ring Buffer

A classic producer–consumer setup with two semaphores — one tracking free slots, one tracking filled slots.

```cpp
#include <QSemaphore>

template <typename T, int Capacity>
class BoundedBuffer {
public:
    BoundedBuffer() : m_free(Capacity), m_used(0) {}

    void produce(T item) {
        m_free.acquire();          // wait for a free slot
        {
            QMutexLocker lock(&m_mutex);
            m_buffer[m_head] = std::move(item);
            m_head = (m_head + 1) % Capacity;
        }
        m_used.release();          // signal that a slot is filled
    }

    T consume() {
        m_used.acquire();          // wait for a filled slot
        T item;
        {
            QMutexLocker lock(&m_mutex);
            item = std::move(m_buffer[m_tail]);
            m_tail = (m_tail + 1) % Capacity;
        }
        m_free.release();          // signal that a slot is free
        return item;
    }

private:
    QSemaphore m_free;
    QSemaphore m_used;
    QMutex     m_mutex;
    T          m_buffer[Capacity];
    int        m_head = 0, m_tail = 0;
};
```

### 7.4 Use-Case: Limiting Concurrent Database Connections

```cpp
class DbConnectionPool {
public:
    explicit DbConnectionPool(int maxConnections)
        : m_semaphore(maxConnections)
    {
        for (int i = 0; i < maxConnections; ++i)
            m_connections.append(openConnection());
    }

    // Acquires a connection — blocks if all are in use
    QSqlDatabase acquire() {
        m_semaphore.acquire();
        QMutexLocker lock(&m_mutex);
        return m_connections.takeFirst();
    }

    // Return a connection to the pool
    void release(QSqlDatabase conn) {
        QMutexLocker lock(&m_mutex);
        m_connections.append(conn);
        m_semaphore.release();
    }

private:
    QSemaphore           m_semaphore;
    QMutex               m_mutex;
    QList<QSqlDatabase>  m_connections;

    static QSqlDatabase openConnection() { /* ... */ return {}; }
};
```

### 7.5 Use-Case: Throttling Concurrent Network Requests

```cpp
class HttpThrottle {
public:
    explicit HttpThrottle(int maxConcurrent) : m_sem(maxConcurrent) {}

    QByteArray get(const QUrl &url) {
        m_sem.acquire();
        auto response = doHttpGet(url);
        m_sem.release();
        return response;
    }

private:
    QSemaphore m_sem;
    QByteArray doHttpGet(const QUrl &) { return {}; }
};
```

---

## 8. QWaitCondition

> **Header:** `#include <QWaitCondition>`  
> **Purpose:** Allows threads to sleep until a specific condition becomes true, atomically releasing a held mutex while waiting.

### 8.1 Concept

`QWaitCondition` pairs with a `QMutex` or `QReadWriteLock`. The canonical pattern is:

1. Lock the mutex.
2. Check the condition — if not met, call `wait()` (atomically releases the lock and sleeps).
3. On wake-up, re-check the condition in a loop (to handle spurious wakeups).
4. Proceed with work.
5. Unlock the mutex.

### 8.2 QWaitCondition API

| Method | Description |
|---|---|
| `wait(QMutex*, ms)` | Atomically release mutex and sleep until woken |
| `wait(QReadWriteLock*, mode, ms)` | Variant for `QReadWriteLock` |
| `wakeOne()` | Wake one sleeping thread |
| `wakeAll()` | Wake all sleeping threads |

### 8.3 Use-Case: Work-Queue with Sleeping Workers

```cpp
class WorkQueue {
public:
    void push(const Task &task) {
        QMutexLocker lock(&m_mutex);
        m_queue.enqueue(task);
        m_condition.wakeOne();  // wake one idle worker
    }

    void pushBatch(const QList<Task> &tasks) {
        QMutexLocker lock(&m_mutex);
        for (const Task &t : tasks) m_queue.enqueue(t);
        m_condition.wakeAll();  // wake all idle workers
    }

    // Called by worker threads
    Task pop() {
        QMutexLocker lock(&m_mutex);
        // Loop guards against spurious wakeups
        while (m_queue.isEmpty() && !m_shutdown)
            m_condition.wait(&m_mutex);

        if (m_shutdown && m_queue.isEmpty())
            return Task{};  // sentinel — worker should exit

        return m_queue.dequeue();
    }

    void shutdown() {
        QMutexLocker lock(&m_mutex);
        m_shutdown = true;
        m_condition.wakeAll();  // release all blocked workers
    }

private:
    QMutex        m_mutex;
    QWaitCondition m_condition;
    QQueue<Task>  m_queue;
    bool          m_shutdown = false;
};
```

### 8.4 Use-Case: Synchronised Initialisation

One thread must wait for another to finish initialisation before proceeding.

```cpp
class Service : public QObject {
    Q_OBJECT
public:
    // Called from main thread — blocks until worker is ready
    void waitUntilReady() {
        QMutexLocker lock(&m_mutex);
        while (!m_ready)
            m_condition.wait(&m_mutex);
    }

private slots:
    // Called on worker thread when service is ready
    void onInitialised() {
        QMutexLocker lock(&m_mutex);
        m_ready = true;
        m_condition.wakeAll();
    }

private:
    QMutex         m_mutex;
    QWaitCondition m_condition;
    bool           m_ready = false;
};
```

### 8.5 Use-Case: Pausing and Resuming a Worker

```cpp
class PausableWorker : public QObject {
    Q_OBJECT
public slots:
    void run() {
        while (!m_stopped) {
            {
                QMutexLocker lock(&m_mutex);
                while (m_paused && !m_stopped)
                    m_condition.wait(&m_mutex);
                if (m_stopped) break;
            }
            processNextItem();
        }
    }

    void pause() {
        QMutexLocker lock(&m_mutex);
        m_paused = true;
    }

    void resume() {
        QMutexLocker lock(&m_mutex);
        m_paused = false;
        m_condition.wakeOne();
    }

    void stop() {
        QMutexLocker lock(&m_mutex);
        m_stopped = true;
        m_condition.wakeAll();
    }

private:
    QMutex         m_mutex;
    QWaitCondition m_condition;
    bool           m_paused  = false;
    bool           m_stopped = false;

    void processNextItem() { /* ... */ }
};
```

---

## 9. QAtomicInt, QAtomicInteger and QAtomicPointer

> **Header:** `#include <QAtomicInt>` / `#include <QAtomicPointer>`  
> **Purpose:** Lock-free read–modify–write operations on integers and pointers using CPU atomic instructions.

### 9.1 When to Use Atomics

Use atomics when:
- The shared state is a **single integer or pointer**.
- You need the absolute minimum overhead (no mutex syscall).
- You are implementing lock-free algorithms (advanced).

Do **not** use atomics to protect structures with multiple fields — use a mutex instead.

### 9.2 QAtomicInt / QAtomicInteger\<T\> API

| Method | Description |
|---|---|
| `loadRelaxed()` | Load without ordering guarantees (fastest) |
| `loadAcquire()` | Load with acquire semantics |
| `storeRelaxed(n)` | Store without ordering guarantees |
| `storeRelease(n)` | Store with release semantics |
| `fetchAndAddOrdered(n)` | Atomic add, returns old value |
| `fetchAndSubOrdered(n)` | Atomic subtract, returns old value |
| `fetchAndStoreOrdered(n)` | Atomic exchange, returns old value |
| `testAndSetOrdered(exp, n)` | CAS — store *n* only if current value == *exp* |
| `operator++` / `operator--` | Pre/post increment/decrement (ordered) |

### 9.3 Use-Case: Lock-Free Reference Counter

```cpp
class RefCounted {
public:
    RefCounted() : m_refCount(1) {}

    void addRef() {
        m_refCount.fetchAndAddOrdered(1);
    }

    // Returns true if this was the last reference
    bool release() {
        int prev = m_refCount.fetchAndSubOrdered(1);
        Q_ASSERT(prev > 0);
        return prev == 1;
    }

    int useCount() const {
        return m_refCount.loadAcquire();
    }

private:
    QAtomicInt m_refCount;
};
```

### 9.4 Use-Case: Atomic Progress Counter

```cpp
class BatchJob {
public:
    BatchJob(int total) : m_total(total), m_done(0) {}

    void itemCompleted() {
        int done = ++m_done;  // atomic increment
        int pct  = done * 100 / m_total;
        qDebug() << "Progress:" << pct << "%";
    }

    bool isComplete() const {
        return m_done.loadAcquire() >= m_total;
    }

private:
    int        m_total;
    QAtomicInt m_done;
};
```

### 9.5 Use-Case: Lock-Free Singleton Initialisation

```cpp
class ExpensiveResource {
public:
    static ExpensiveResource *instance() {
        // Double-checked locking — safe with acquire/release semantics
        ExpensiveResource *ptr = s_instance.loadAcquire();
        if (!ptr) {
            static QMutex mutex;
            QMutexLocker lock(&mutex);
            ptr = s_instance.loadRelaxed();
            if (!ptr) {
                ptr = new ExpensiveResource;
                s_instance.storeRelease(ptr);
            }
        }
        return ptr;
    }

private:
    ExpensiveResource() { /* expensive init */ }
    static QAtomicPointer<ExpensiveResource> s_instance;
};

QAtomicPointer<ExpensiveResource> ExpensiveResource::s_instance = nullptr;
```

### 9.6 QAtomicPointer

```cpp
struct Config { QString host; int port; };

class AtomicConfigHolder {
public:
    // Atomically swap in a new config; caller deletes the old one
    Config *swap(Config *newConfig) {
        return m_config.fetchAndStoreOrdered(newConfig);
    }

    // Read the current config pointer safely
    const Config *current() const {
        return m_config.loadAcquire();
    }

private:
    QAtomicPointer<Config> m_config = nullptr;
};
```

> 💡 **Tip:** For most application code, prefer `std::atomic<T>` (C++11) alongside Qt atomics — the standard library types have a more expressive memory-ordering API. Qt's atomics shine in code that must also compile with MSVC on older Qt versions or where Qt's ordering abstractions are preferred for consistency.

---

## 10. QtConcurrent — High-Level Parallel Algorithms

> **Header:** `#include <QtConcurrent>`  
> **Link:** `QT += concurrent`  
> **Purpose:** Run algorithms and function calls in parallel without manual thread management.

### 10.1 Overview

`QtConcurrent` provides four main primitives:

| Function | Description |
|---|---|
| `QtConcurrent::run()` | Run a callable asynchronously in a thread pool |
| `QtConcurrent::map()` | Apply a function to each element of a container in-place |
| `QtConcurrent::mapped()` | Like `map()` but produces a new container |
| `QtConcurrent::mappedReduced()` | `map()` followed by a reduce step |
| `QtConcurrent::filter()` | Remove elements not matching a predicate in-place |
| `QtConcurrent::filtered()` | Like `filter()` but produces a new container |
| `QtConcurrent::filteredReduced()` | `filter()` followed by a reduce step |

All functions return a `QFuture<T>` for result retrieval and cancellation.

### 10.2 QtConcurrent::run

```cpp
#include <QtConcurrent/QtConcurrent>
#include <QFuture>

// Run a free function asynchronously
QFuture<QString> future = QtConcurrent::run([]() -> QString {
    QThread::sleep(2);
    return QStringLiteral("computation complete");
});

// Non-blocking — do other work here
future.waitForFinished();
qDebug() << future.result();


// Run a member function on an object
class Encoder {
public:
    QByteArray encode(const QByteArray &data) const {
        return data.toBase64();
    }
};

Encoder enc;
auto f = QtConcurrent::run(&enc, &Encoder::encode, rawData);
// f.result() blocks until done
```

### 10.3 QtConcurrent::mapped — Transform a Container

```cpp
QList<QImage> images = loadImages(paths);

// Scale all images in parallel — returns QFuture<QList<QImage>>
QFuture<QImage> future = QtConcurrent::mapped(
    images,
    [](const QImage &img) -> QImage {
        return img.scaled(800, 600, Qt::KeepAspectRatio,
                          Qt::SmoothTransformation);
    });

QList<QImage> scaled = future.results();  // blocks until all done
```

### 10.4 QtConcurrent::mappedReduced — MapReduce

```cpp
// Count total pixels across all images
struct Stats { qint64 totalPixels = 0; int count = 0; };

QFuture<Stats> future = QtConcurrent::mappedReduced<Stats>(
    images,
    // Map: compute stats for one image
    [](const QImage &img) -> Stats {
        return { (qint64)img.width() * img.height(), 1 };
    },
    // Reduce: accumulate results (called sequentially — no lock needed)
    [](Stats &acc, const Stats &partial) {
        acc.totalPixels += partial.totalPixels;
        acc.count       += partial.count;
    });

Stats result = future.result();
qDebug() << "Average pixels:" << result.totalPixels / result.count;
```

### 10.5 QtConcurrent::filter and filtered

```cpp
QList<QString> files = getAllFiles("/data");

// Remove files smaller than 1MB — modifies in-place
QFuture<void> f1 = QtConcurrent::filter(files, [](const QString &path) {
    return QFileInfo(path).size() >= 1'000'000;
});
f1.waitForFinished();

// Produce a filtered copy — original untouched
QFuture<QString> f2 = QtConcurrent::filtered(files, [](const QString &path) {
    return path.endsWith(".log");
});
QList<QString> logFiles = f2.results();
```

### 10.6 Specifying a Custom Thread Pool

```cpp
QThreadPool customPool;
customPool.setMaxThreadCount(4);

QFuture<int> f = QtConcurrent::run(&customPool, []() {
    return expensiveComputation();
});
```

### 10.7 Use-Case: Parallel File Hash Computation

```cpp
struct HashResult { QString path; QByteArray sha256; };

QList<QString> files = collectFiles(rootDir);

QFuture<HashResult> future = QtConcurrent::mapped(
    files,
    [](const QString &path) -> HashResult {
        QFile f(path);
        f.open(QIODevice::ReadOnly);
        QCryptographicHash hasher(QCryptographicHash::Sha256);
        hasher.addData(&f);
        return { path, hasher.result() };
    });

// Iterate results as they arrive
QFutureWatcher<HashResult> watcher;
QObject::connect(&watcher, &QFutureWatcher<HashResult>::resultReadyAt,
                 qApp, [&watcher](int index) {
    auto res = watcher.resultAt(index);
    qDebug() << res.path << res.sha256.toHex();
});
watcher.setFuture(future);
```

---

## 11. QFuture and QFutureWatcher

> **Header:** `#include <QFuture>` / `#include <QFutureWatcher>`  
> **Purpose:** Represents the result of an asynchronous computation; `QFutureWatcher` integrates it with Qt's event loop via signals.

### 11.1 QFuture API Summary

| Method | Description |
|---|---|
| `result()` | Block until done, return the single result |
| `results()` | Block until done, return all results (for mapped/filtered) |
| `resultAt(n)` | Return the nth result (may block) |
| `waitForFinished()` | Block until all computation finishes |
| `isRunning()` | True while computation is ongoing |
| `isFinished()` | True when all work is done |
| `isCanceled()` | True if canceled |
| `isPaused()` | True if paused (Qt 6.0–6.1; use isSuspended() in 6.2+) |
| `cancel()` | Request cancellation |
| `pause()` / `resume()` | Pause and resume (for map/filter operations) |
| `progressValue()` | Current progress (0..progressMaximum) |
| `progressMaximum()` | Total work units |
| `then(callable)` | Chain a continuation (Qt 6.1+) |
| `onFailed(handler)` | Attach an exception handler (Qt 6.1+) |

### 11.2 QFutureWatcher — Event-Loop Integration

`QFutureWatcher` emits signals on the owning thread so you can safely update the UI without blocking.

```cpp
class DownloadManager : public QObject {
    Q_OBJECT
public:
    void startDownloads(const QList<QUrl> &urls) {
        auto *watcher = new QFutureWatcher<QByteArray>(this);

        connect(watcher, &QFutureWatcher<QByteArray>::progressValueChanged,
                this, [this](int done) {
            m_progressBar->setValue(done);
        });
        connect(watcher, &QFutureWatcher<QByteArray>::resultReadyAt,
                this, [this, watcher](int i) {
            QByteArray data = watcher->resultAt(i);
            processDownload(data, i);
        });
        connect(watcher, &QFutureWatcher<QByteArray>::finished,
                watcher, &QObject::deleteLater);
        connect(watcher, &QFutureWatcher<QByteArray>::finished,
                this, &DownloadManager::allDownloadsDone);

        QFuture<QByteArray> future = QtConcurrent::mapped(
            urls,
            [](const QUrl &url) -> QByteArray {
                return fetchUrl(url);  // runs on pool threads
            });

        watcher->setFuture(future);
    }

private:
    QProgressBar *m_progressBar = nullptr;
    void processDownload(const QByteArray &, int) {}
    static QByteArray fetchUrl(const QUrl &) { return {}; }

signals:
    void allDownloadsDone();
};
```

### 11.3 QFuture Continuations (Qt 6.1+)

```cpp
// Chain operations without blocking
QtConcurrent::run([]() -> QByteArray {
    return readLargeFile("/data/input.bin");
})
.then([](const QByteArray &raw) -> QJsonDocument {
    return QJsonDocument::fromJson(raw);  // still on pool thread
})
.then(qApp, [](const QJsonDocument &doc) {
    // Context object = qApp → runs on main thread
    updateUI(doc);
})
.onFailed([](const std::exception &e) {
    qWarning() << "Pipeline failed:" << e.what();
});
```

### 11.4 Cancellation

```cpp
QFuture<QImage> future = QtConcurrent::mapped(images, processImage);

// Later — user clicks Cancel
future.cancel();
future.waitForFinished();  // returns quickly for already-cancelled items
```

---

## 12. QPromise

> **Header:** `#include <QPromise>`  
> **Purpose:** The write side of a `QFuture` — allows you to produce a future result from manual thread code rather than a `QtConcurrent` algorithm.  
> **Available:** Qt 6.0+

### 12.1 Concept

`QPromise` and `QFuture` are two ends of the same pipe:

```
[Worker thread]              [Receiving thread]
  QPromise<T>     ─────►    QFuture<T>
  .addResult(v)             .result()  /  QFutureWatcher
  .finish()
```

### 12.2 Basic Usage

```cpp
// Worker produces results via QPromise
void workerFunction(QPromise<int> promise) {
    promise.start();
    for (int i = 0; i < 100; ++i) {
        if (promise.isCanceled()) break;
        int result = compute(i);
        promise.addResult(result);
        promise.setProgressValue(i + 1);
    }
    promise.finish();
}

// Caller gets a QFuture handle
QPromise<int>  promise;
QFuture<int>   future = promise.future();

// Move promise into the thread
QThread::create([p = std::move(promise)]() mutable {
    workerFunction(std::move(p));
})->start();

// Consumer watches the future
QFutureWatcher<int> watcher;
watcher.setFuture(future);
```

### 12.3 Use-Case: Wrapping a Callback-Based API

Many system APIs use callbacks rather than return values. `QPromise` bridges them into Qt's future model.

```cpp
QFuture<QByteArray> downloadAsync(const QUrl &url) {
    auto promise = std::make_shared<QPromise<QByteArray>>();
    QFuture<QByteArray> future = promise->future();
    promise->start();

    auto *reply = g_networkManager->get(QNetworkRequest(url));

    QObject::connect(reply, &QNetworkReply::finished,
                     reply, [reply, promise]() mutable {
        if (reply->error() == QNetworkReply::NoError) {
            promise->addResult(reply->readAll());
        } else {
            promise->setException(
                std::make_exception_ptr(
                    std::runtime_error(reply->errorString().toStdString())));
        }
        promise->finish();
        reply->deleteLater();
    });

    return future;
}

// Usage — non-blocking, chainable
downloadAsync(QUrl("https://example.com/data.json"))
    .then([](const QByteArray &data) {
        return QJsonDocument::fromJson(data);
    })
    .then(qApp, [](const QJsonDocument &doc) {
        renderJson(doc);
    })
    .onFailed([](const std::exception &e) {
        qWarning() << "Download failed:" << e.what();
    });
```

### 12.4 Use-Case: Progress Reporting with QPromise

```cpp
QFuture<void> runWithProgress(const QStringList &files) {
    QPromise<void> promise;
    QFuture<void>  future = promise.future();
    promise.setProgressRange(0, files.size());

    QThread::create([p = std::move(promise), files]() mutable {
        p.start();
        int done = 0;
        for (const QString &f : files) {
            if (p.isCanceled()) break;
            processFile(f);
            p.setProgressValue(++done);
        }
        p.finish();
    })->start();

    return future;
}
```

---

## 13. Thread-Local Storage — QThreadStorage

> **Header:** `#include <QThreadStorage>`  
> **Purpose:** Store per-thread data that is automatically destroyed when the thread exits.

### 13.1 Concept

`QThreadStorage<T>` gives each thread its own instance of `T`. Reading or writing `localData()` from any thread accesses that thread's private copy — no locking required.

### 13.2 Use-Case: Per-Thread Database Connection

```cpp
// Each thread gets its own QSqlDatabase — no connection sharing needed
QThreadStorage<QSqlDatabase*> tls_dbConnection;

QSqlDatabase &getThreadDb() {
    if (!tls_dbConnection.hasLocalData()) {
        auto *db = new QSqlDatabase(
            QSqlDatabase::addDatabase("QSQLITE",
                QStringLiteral("thread-%1")
                    .arg(quintptr(QThread::currentThread()))));
        db->setDatabaseName("/data/app.db");
        db->open();
        tls_dbConnection.setLocalData(db);
    }
    return *tls_dbConnection.localData();
}

// Called freely from any thread — each uses its own connection
void doQuery() {
    QSqlQuery q(getThreadDb());
    q.exec("SELECT * FROM users");
}
```

### 13.3 Use-Case: Per-Thread Random Number Generator

```cpp
QThreadStorage<QRandomGenerator*> tls_rng;

int randomInRange(int min, int max) {
    if (!tls_rng.hasLocalData()) {
        // Seed from global generator — thread-safe
        tls_rng.setLocalData(new QRandomGenerator(
            QRandomGenerator::global()->generate()));
    }
    return tls_rng.localData()->bounded(min, max);
}
```

> 💡 **Tip:** In C++11 and later you can also use `thread_local` keyword for simple types. `QThreadStorage` remains useful when you need Qt-specific destruction semantics tied to `QThread` exit.

---

## 14. Inter-Thread Communication Patterns

### 14.1 Queued Signal–Slot Connections

The default for cross-thread connections. The signal emission packages arguments as an event posted to the receiver's event queue. The slot executes on the receiver's thread when its event loop runs.

```cpp
// Automatic detection — use Qt::AutoConnection (default)
connect(workerThread, &Worker::dataReady,
        mainWindowObject, &MainWindow::updateDisplay);
// Qt detects threads differ → automatically uses Qt::QueuedConnection

// Explicit queued connection
connect(worker, &Worker::dataReady,
        ui, &Ui::refresh,
        Qt::QueuedConnection);

// Blocking queued — caller blocks until slot finishes (use with care)
connect(worker, &Worker::needsAnswer,
        main, &Main::provideAnswer,
        Qt::BlockingQueuedConnection);
```

### 14.2 QMetaObject::invokeMethod

Invoke a slot or any `Q_INVOKABLE` method on another thread's event loop without setting up a permanent connection.

```cpp
// Post a call to the main thread (non-blocking)
QMetaObject::invokeMethod(mainWindowPtr, "showError",
                          Qt::QueuedConnection,
                          Q_ARG(QString, "Disk full"));

// Lambda version (Qt 5.10+) — context ensures correct thread
QMetaObject::invokeMethod(uiObject, [this, msg]() {
    m_label->setText(msg);
}, Qt::QueuedConnection);

// Blocking — synchronous cross-thread call
bool result;
QMetaObject::invokeMethod(service, "isAvailable",
                          Qt::BlockingQueuedConnection,
                          Q_RETURN_ARG(bool, result));
```

### 14.3 Thread-Safe Data Pipeline

A robust pattern combining `QMutex`, `QWaitCondition`, and a background `QThread` to build a producer–consumer pipeline.

```cpp
template <typename T>
class Pipeline {
public:
    void push(T item) {
        QMutexLocker lock(&m_mutex);
        m_queue.enqueue(std::move(item));
        m_cond.wakeOne();
    }

    std::optional<T> pop(int timeoutMs = -1) {
        QMutexLocker lock(&m_mutex);
        if (m_queue.isEmpty()) {
            if (!m_cond.wait(&m_mutex, timeoutMs == -1
                                       ? ULONG_MAX
                                       : (unsigned long)timeoutMs))
                return std::nullopt;
        }
        if (m_queue.isEmpty()) return std::nullopt;
        return m_queue.dequeue();
    }

    void requestStop() {
        QMutexLocker lock(&m_mutex);
        m_stop = true;
        m_cond.wakeAll();
    }

    bool shouldStop() const {
        QMutexLocker lock(&m_mutex);
        return m_stop && m_queue.isEmpty();
    }

private:
    mutable QMutex  m_mutex;
    QWaitCondition  m_cond;
    QQueue<T>       m_queue;
    bool            m_stop = false;
};
```

### 14.4 Snapshot Pattern for UI Updates

Rather than locking UI updates, take a thread-safe snapshot and post it to the main thread.

```cpp
class Telemetry : public QObject {
    Q_OBJECT
public:
    struct Snapshot {
        double cpu, memory, networkIn, networkOut;
        QDateTime timestamp;
    };

    // Called from any thread — takes snapshot under lock
    Snapshot snapshot() const {
        QReadLocker lock(&m_lock);
        return m_latest;
    }

    // Called from sensor thread
    void update(const Snapshot &s) {
        {
            QWriteLocker lock(&m_lock);
            m_latest = s;
        }
        // Post UI update to main thread
        QMetaObject::invokeMethod(this, &Telemetry::snapshotUpdated,
                                  Qt::QueuedConnection);
    }

signals:
    void snapshotUpdated();

private:
    mutable QReadWriteLock m_lock;
    Snapshot               m_latest;
};
```

---

## 15. Common Pitfalls and Anti-Patterns

### 15.1 Deadlock — Lock Ordering Violation

```cpp
// ❌ WRONG — deadlock if Thread A locks m1 then m2
//            while Thread B locks m2 then m1
void threadA() {
    QMutexLocker l1(&m1);
    QMutexLocker l2(&m2);  // may deadlock
}
void threadB() {
    QMutexLocker l2(&m2);
    QMutexLocker l1(&m1);  // may deadlock
}

// ✅ CORRECT — always acquire locks in the same global order
void threadA() { QMutexLocker l1(&m1); QMutexLocker l2(&m2); }
void threadB() { QMutexLocker l1(&m1); QMutexLocker l2(&m2); }
```

### 15.2 Calling QObject Methods from the Wrong Thread

```cpp
// ❌ WRONG — widget lives on main thread; calling from worker crashes
void workerRun() {
    m_label->setText("done");  // undefined behaviour
}

// ✅ CORRECT — post to main thread
void workerRun() {
    QMetaObject::invokeMethod(m_label, [this]() {
        m_label->setText("done");
    }, Qt::QueuedConnection);
}
```

### 15.3 Forgetting to Check for Spurious Wakeups

```cpp
// ❌ WRONG — spurious wakeup may proceed before condition is true
m_cond.wait(&m_mutex);
processQueue();

// ✅ CORRECT — always re-check in a loop
while (m_queue.isEmpty() && !m_shutdown)
    m_cond.wait(&m_mutex);
if (!m_shutdown) processQueue();
```

### 15.4 Locking a Mutex from Two Objects That May Deadlock

```cpp
// ❌ WRONG — Account::transfer locks this, then other
//            if two threads call a.transfer(b) and b.transfer(a) simultaneously
void Account::transfer(Account &other, double amount) {
    QMutexLocker myLock(&m_mutex);
    QMutexLocker otherLock(&other.m_mutex);  // potential deadlock
    m_balance    -= amount;
    other.m_balance += amount;
}

// ✅ CORRECT — use a global lock or lock by address order
void Account::transfer(Account &other, double amount) {
    Account *first  = this  < &other ? this  : &other;
    Account *second = this  < &other ? &other : this;
    QMutexLocker l1(&first->m_mutex);
    QMutexLocker l2(&second->m_mutex);
    m_balance       -= amount;
    other.m_balance += amount;
}
```

### 15.5 Holding a Lock Across a Long Operation

```cpp
// ❌ WRONG — mutex held during slow I/O, starves other threads
void save() {
    QMutexLocker lock(&m_mutex);
    m_data.saveToFile("/slow/network/share/data.bin");  // may take seconds
}

// ✅ CORRECT — copy under lock, save without lock
void save() {
    Data snapshot;
    {
        QMutexLocker lock(&m_mutex);
        snapshot = m_data;  // fast copy
    }
    snapshot.saveToFile("/slow/network/share/data.bin");  // no lock held
}
```

### 15.6 Creating QObjects on Pool Threads Without Moving Them

```cpp
// ❌ WRONG — QObject created on pool thread, used from main thread
QFuture<void> f = QtConcurrent::run([]() {
    auto *timer = new QTimer;  // affinity = pool thread
    // ... emitting signals, etc. — dangerous if used from main thread
});

// ✅ CORRECT — create on main thread, move to worker
auto *timer = new QTimer;
timer->moveToThread(&workerThread);
```

### 15.7 Race on QFuture result() Before Checking isFinished()

```cpp
// ❌ WRONG — result() blocks indefinitely if future was cancelled
auto result = future.result();

// ✅ CORRECT — check or use waitForFinished with a timeout
future.waitForFinished();
if (!future.isCanceled())
    auto result = future.result();
```

---

## 16. Concurrency Primitive Comparison

### 16.1 Choosing the Right Primitive

| Scenario | Recommended Primitive |
|---|---|
| Run a one-off async task | `QtConcurrent::run` |
| Parallel transform of a container | `QtConcurrent::mapped` |
| Map + reduce | `QtConcurrent::mappedReduced` |
| Long-running background service | `QThread` + worker object |
| Pool of reusable tasks | `QThreadPool` + `QRunnable` |
| Protect shared mutable state | `QMutex` + `QMutexLocker` |
| Many readers, few writers | `QReadWriteLock` |
| Limit access to N resources | `QSemaphore` |
| Wait for a condition to change | `QWaitCondition` |
| Single integer counter, flag | `QAtomicInt` / `std::atomic` |
| Produce a future from manual code | `QPromise` |
| React to future completion in UI | `QFutureWatcher` |
| Per-thread data | `QThreadStorage` / `thread_local` |

### 16.2 Performance Characteristics

| Primitive | Relative Cost | Blocking? | Notes |
|---|---|---|---|
| `QAtomicInt` ops | Minimal (1–10 ns) | No | CPU instruction only |
| `QMutex` uncontended | Low (20–50 ns) | No | Spin then syscall |
| `QMutex` contended | High (µs–ms) | Yes | OS thread sleep/wake |
| `QReadWriteLock` read | Low–Medium | No (if no writer) | Slightly more overhead than mutex |
| `QReadWriteLock` write | High | Yes | Waits for all readers |
| `QSemaphore` | Medium | Yes | Similar to mutex |
| `QWaitCondition` | Medium | Yes | Paired with mutex |
| `QtConcurrent::run` | Pool thread startup | No | Task queued |
| `QThread` start | High (OS level) | No | OS thread creation |

---

## 17. Quick Reference Card

### Threading Classes

| Class | Header | Purpose |
|---|---|---|
| `QThread` | `<QThread>` | OS thread wrapper with event loop |
| `QRunnable` | `<QRunnable>` | Lightweight task interface |
| `QThreadPool` | `<QThreadPool>` | Pool of reusable worker threads |
| `QThreadStorage<T>` | `<QThreadStorage>` | Per-thread data |

### Synchronisation Primitives

| Class | Header | Purpose |
|---|---|---|
| `QMutex` | `<QMutex>` | Mutual exclusion |
| `QMutexLocker` | `<QMutex>` | RAII mutex guard |
| `QRecursiveMutex` | `<QRecursiveMutex>` | Re-entrant mutex |
| `QReadWriteLock` | `<QReadWriteLock>` | Shared reads, exclusive writes |
| `QReadLocker` | `<QReadWriteLock>` | RAII read guard |
| `QWriteLocker` | `<QReadWriteLock>` | RAII write guard |
| `QSemaphore` | `<QSemaphore>` | Counting semaphore |
| `QWaitCondition` | `<QWaitCondition>` | Condition variable |

### Atomic Types

| Class | Header | Purpose |
|---|---|---|
| `QAtomicInt` | `<QAtomicInt>` | Alias for `QAtomicInteger<int>` |
| `QAtomicInteger<T>` | `<QAtomicInteger>` | Lock-free integer operations |
| `QAtomicPointer<T>` | `<QAtomicPointer>` | Lock-free pointer operations |

### High-Level Concurrency

| Class / Function | Header | Purpose |
|---|---|---|
| `QtConcurrent::run()` | `<QtConcurrent>` | Async function call |
| `QtConcurrent::mapped()` | `<QtConcurrent>` | Parallel transform |
| `QtConcurrent::mappedReduced()` | `<QtConcurrent>` | MapReduce |
| `QtConcurrent::filtered()` | `<QtConcurrent>` | Parallel filter |
| `QFuture<T>` | `<QFuture>` | Handle to an async result |
| `QFutureWatcher<T>` | `<QFutureWatcher>` | Event-loop integration for futures |
| `QPromise<T>` | `<QPromise>` | Manually produce a future |

---

## 18. Further Reading

- [Qt Documentation — Thread Support in Qt](https://doc.qt.io/qt-6/threads.html)
- [Qt Documentation — QThread](https://doc.qt.io/qt-6/qthread.html)
- [Qt Documentation — QtConcurrent Module](https://doc.qt.io/qt-6/qtconcurrent-index.html)
- [Qt Documentation — QFuture](https://doc.qt.io/qt-6/qfuture.html)
- [Qt Documentation — QPromise](https://doc.qt.io/qt-6/qpromise.html)
- [Qt Documentation — Synchronising Threads](https://doc.qt.io/qt-6/threads-synchronizing.html)
- [Qt Documentation — Reentrancy and Thread Safety](https://doc.qt.io/qt-6/threads-reentrancy.html)
- [Qt Wiki — Threads Events QObjects](https://wiki.qt.io/Threads_Events_QObjects)
- *C++ Concurrency in Action* (Anthony Williams) — authoritative reference on C++ memory model and lock-free programming
- *The Art of Multiprocessor Programming* (Herlihy & Shavit) — deep dive into concurrent data structures

---

*Document generated for Qt 6.x. All examples target C++17. Code snippets are illustrative and may omit includes and error handling for clarity.*
