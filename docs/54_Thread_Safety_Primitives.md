# 54. Thread Safety: QMutex, QReadWriteLock, QAtomicInt

- **QMutex** — basic locking, recursive mode, and `tryLock` with timeouts
- **RAII Guards** — `QMutexLocker`, `QReadLocker`, `QWriteLocker` with examples showing why they're essential for exception and early-return safety
- **QReadWriteLock** — reader/writer separation, the read-upgrade deadlock trap, and when to prefer it over a plain mutex
- **QAtomicInt / QAtomicPointer** — lock-free patterns, memory ordering semantics (relaxed vs acquire/release), and practical use cases like reference counting and stats
- **Decision flowchart** — choosing the right primitive with performance characteristics table
- **Deadlock avoidance** — the signal-under-mutex pattern explained with a thread-timeline diagram, three safe alternatives, and a prevention checklist
- **Advanced patterns** — thread-safe singleton, producer/consumer with `QWaitCondition`, and a fast-path atomic + mutex hybrid cache
- **Summary table** — ASCII quick-reference covering all primitives and key rules


> **Qt Topic Deep-Dive** | C++ Programming Guide with Examples

---

## Table of Contents

1. [Introduction](#introduction)
2. [The Threading Landscape in Qt](#the-threading-landscape-in-qt)
3. [QMutex — Exclusive Locking](#qmutex)
4. [RAII Guards: QMutexLocker and Friends](#raii-guards)
5. [QReadWriteLock — Reader/Writer Separation](#qreadwritelock)
6. [QAtomicInt and QAtomicPointer — Lock-Free Patterns](#atomics)
7. [Choosing the Right Primitive](#choosing)
8. [Deadlock Avoidance in Qt Signal Chains](#deadlocks)
9. [Advanced Patterns](#advanced)
10. [Summary](#summary)

---

## 1. Introduction <a name="introduction"></a>

Multi-threaded Qt applications must protect shared mutable state from concurrent access. Qt provides a rich set of synchronization primitives that map to well-understood concurrency concepts while integrating cleanly into Qt's object and signal/slot model.

This document covers the **three core primitive families**:

```
┌─────────────────────────────────────────────────────────────────┐
│                  Qt Synchronization Primitives                  │
├──────────────────┬──────────────────┬───────────────────────────┤
│    QMutex        │  QReadWriteLock  │  QAtomicInt / QAtomicPtr  │
│  (exclusive)     │  (shared reads)  │  (lock-free)              │
│                  │                  │                           │
│  One writer      │  Many readers    │  Single integer/pointer   │
│  One reader      │  OR one writer   │  operations only          │
│  at a time       │  at a time       │  No blocking              │
└──────────────────┴──────────────────┴───────────────────────────┘
```

---

## 2. The Threading Landscape in Qt <a name="the-threading-landscape-in-qt"></a>

### Thread Ownership and Object Affinity

Every `QObject` has a **thread affinity** — the thread in which it "lives". Signals emitted from one thread to slots in another thread are automatically queued (unless the connection is `Qt::DirectConnection`).

```
  Thread A                          Thread B
  ─────────                         ─────────
  QObject A  ──[signal]──►  [Qt Event Queue]  ──►  QObject B
                              (queued conn.)
```

**Key rule:** Never access a `QObject`'s data from a thread other than its owner thread without synchronization.

### When Do You Need Primitives?

```
┌──────────────────────────────────────────────────────────────┐
│  Need synchronization?                                       │
│                                                              │
│  Shared non-QObject data?  ──YES──►  Use mutex / atomic      │
│  Read-heavy, rare writes?  ──YES──►  Use QReadWriteLock      │
│  Simple counter/flag?      ──YES──►  Use QAtomicInt          │
│  QObject across threads?   ──YES──►  Use queued connections  │
│  Pure value copy per thread? ─NO──►  No primitive needed     │
└──────────────────────────────────────────────────────────────┘
```

---

## 3. QMutex — Exclusive Locking <a name="qmutex"></a>

`QMutex` is the fundamental mutual-exclusion lock. Only one thread may hold the lock at any time. All other threads block on `lock()` until the holder calls `unlock()`.

### Basic API

```cpp
#include <QMutex>
#include <QThread>
#include <QDebug>

// Shared resource
int g_counter = 0;
QMutex g_mutex;

// Thread-safe increment
void incrementCounter(int times)
{
    for (int i = 0; i < times; ++i) {
        g_mutex.lock();
        ++g_counter;           // critical section
        g_mutex.unlock();
    }
}
```

### QMutex Recursive Mode

By default, `QMutex` is **non-recursive**: calling `lock()` twice from the same thread deadlocks. Use `QRecursiveMutex` (Qt 5.14+) or `QMutex(QMutex::Recursive)` for reentrant code:

```cpp
#include <QRecursiveMutex>

QRecursiveMutex g_recMutex;

void outerFunction()
{
    g_recMutex.lock();
    innerFunction();   // also calls lock() — safe with recursive mutex
    g_recMutex.unlock();
}

void innerFunction()
{
    g_recMutex.lock();
    // ... do work ...
    g_recMutex.unlock();
}
```

> **Warning:** Recursive mutexes are slower and can mask design problems. Prefer refactoring over recursive locking when possible.

### tryLock — Non-Blocking Attempt

```cpp
// Attempt lock with a timeout (milliseconds)
if (g_mutex.tryLock(100)) {
    // Got the lock within 100ms
    doWork();
    g_mutex.unlock();
} else {
    // Could not acquire — do something else
    qDebug() << "Mutex busy, skipping this cycle";
}
```

---

## 4. RAII Guards: QMutexLocker and Friends <a name="raii-guards"></a>

Manual `lock()`/`unlock()` pairs are error-prone — a thrown exception or early `return` can leave the mutex locked forever. Qt's RAII guard classes solve this.

### QMutexLocker

`QMutexLocker` locks the mutex on construction and **automatically unlocks on destruction**, regardless of how the scope exits.

```cpp
#include <QMutexLocker>

class SafeCounter
{
public:
    void increment()
    {
        QMutexLocker locker(&m_mutex);  // locks here
        ++m_value;
        // unlocks automatically when locker goes out of scope
    }

    int value() const
    {
        QMutexLocker locker(&m_mutex);
        return m_value;                 // safe read
    }

    // Early return is safe — locker destructs correctly
    bool incrementIfBelowLimit(int limit)
    {
        QMutexLocker locker(&m_mutex);
        if (m_value >= limit)
            return false;              // mutex released here
        ++m_value;
        return true;                   // mutex released here
    }

private:
    mutable QMutex m_mutex;
    int m_value = 0;
};
```

### Explicit relock/unlock via QMutexLocker

You can temporarily release and re-acquire the lock:

```cpp
void doExpensiveWork()
{
    QMutexLocker locker(&g_mutex);

    // Read shared data under lock
    int snapshot = g_counter;

    locker.unlock();               // release while doing slow I/O
    expensiveOperation(snapshot);  // no lock held here

    locker.relock();               // re-acquire
    g_counter = snapshot + 1;     // update under lock
}   // destructor unlocks
```

### QReadLocker and QWriteLocker

Parallel RAII guards for `QReadWriteLock` (covered in next section):

```cpp
QReadWriteLock g_rwLock;

// Read path
{
    QReadLocker  rlocker(&g_rwLock);   // shared read lock
    readData();
}   // read lock released

// Write path
{
    QWriteLocker wlocker(&g_rwLock);   // exclusive write lock
    writeData();
}   // write lock released
```

### RAII Guard Comparison

```
┌───────────────────┬──────────────────────┬───────────────────┐
│  Guard Class      │  Underlying Lock      │  Lock Mode        │
├───────────────────┼──────────────────────┼───────────────────┤
│  QMutexLocker     │  QMutex              │  Exclusive        │
│  QReadLocker      │  QReadWriteLock      │  Shared read      │
│  QWriteLocker     │  QReadWriteLock      │  Exclusive write  │
│  std::lock_guard  │  std::mutex          │  Exclusive        │
│  std::unique_lock │  std::mutex          │  Exclusive/defer  │
└───────────────────┴──────────────────────┴───────────────────┘
```

---

## 5. QReadWriteLock — Reader/Writer Separation <a name="qreadwritelock"></a>

A plain `QMutex` forces all readers to serialize even though concurrent reads are safe. `QReadWriteLock` distinguishes between **read access** (multiple threads simultaneously allowed) and **write access** (exclusive).

### State Diagram

```
          ┌─────────────────────────────────────┐
          │           QReadWriteLock             │
          │                                     │
          │   Unlocked                          │
          │      │                              │
          │   ┌──┴──────────┐                  │
          │   │             │                  │
          │  lockForRead  lockForWrite          │
          │   │             │                  │
          │   ▼             ▼                  │
          │ ReadLocked   WriteLocked            │
          │ (N threads)  (1 thread only)        │
          │   │             │                  │
          │  unlock       unlock               │
          │   └──────┬──────┘                  │
          │          ▼                          │
          │       Unlocked                      │
          └─────────────────────────────────────┘
```

### Cache / Registry Example

```cpp
#include <QReadWriteLock>
#include <QHash>
#include <QString>

class ConfigRegistry
{
public:
    // Many threads can read concurrently
    QString get(const QString &key) const
    {
        QReadLocker locker(&m_lock);
        return m_data.value(key);
    }

    // Only one thread writes; all readers blocked during write
    void set(const QString &key, const QString &value)
    {
        QWriteLocker locker(&m_lock);
        m_data.insert(key, value);
    }

    bool contains(const QString &key) const
    {
        QReadLocker locker(&m_lock);
        return m_data.contains(key);
    }

private:
    mutable QReadWriteLock m_lock;
    QHash<QString, QString> m_data;
};
```

### Read-Upgrade Problem

`QReadWriteLock` does **not** support upgrading a read lock to a write lock atomically. Attempting to do so deadlocks. You must release the read lock first:

```cpp
// WRONG — DEADLOCK:
QReadLocker rlocker(&m_lock);
if (needsUpdate()) {
    QWriteLocker wlocker(&m_lock);  // blocks waiting for read lock to release!
    update();
}

// CORRECT — release read first:
{
    QReadLocker rlocker(&m_lock);
    if (!needsUpdate()) return;     // early out while still holding read lock
}   // read lock released here

{
    QWriteLocker wlocker(&m_lock);  // now safe to write-lock
    update();
}
```

### When to Prefer QReadWriteLock

```
Threads: R R R R W   ← mostly reads, rare writes  → use QReadWriteLock ✓
Threads: R W R W R   ← frequent writes interleaved → use QMutex        ✓
Threads: W W W W W   ← write-heavy                 → use QMutex        ✓
```

Rule of thumb: if reads outnumber writes by 5:1 or more, `QReadWriteLock` typically wins on throughput.

---

## 6. QAtomicInt and QAtomicPointer — Lock-Free Patterns <a name="atomics"></a>

For simple counters, flags, and pointer swaps, acquiring a mutex is overkill. Qt provides **lock-free atomic types** backed by CPU-level atomic instructions.

### QAtomicInt

```cpp
#include <QAtomicInt>

class ReferenceCounter
{
public:
    void addRef()
    {
        m_refCount.ref();           // atomic increment, returns false if becomes 0
    }

    bool release()
    {
        return m_refCount.deref();  // atomic decrement; returns false when hits 0
    }

    int count() const
    {
        return m_refCount.loadRelaxed();
    }

private:
    QAtomicInt m_refCount{1};
};
```

### QAtomicInt Operations Reference

```cpp
QAtomicInt a(0);

a.ref();                        // ++a (atomic), returns false if result is 0
a.deref();                      // --a (atomic), returns false if result is 0
a.fetchAndAddOrdered(5);        // a += 5, returns old value
a.fetchAndStoreOrdered(42);     // a = 42, returns old value
a.testAndSetOrdered(0, 1);      // CAS: if a==0, set a=1; returns true on success

int val = a.loadAcquire();      // read with acquire semantics
a.storeRelease(99);             // write with release semantics
int relaxed = a.loadRelaxed();  // read, no ordering guarantee (fastest)
```

### Memory Order Semantics (Simplified)

```
 loadRelaxed / storeRelaxed  ──  No ordering: fastest, use for pure stats
 loadAcquire                 ──  Prevents loads/stores after being reordered before
 storeRelease                ──  Prevents loads/stores before being reordered after
 Ordered variants            ──  Full sequential consistency (slowest, safest)

 Producer:                         Consumer:
   data = prepareData();            if (flag.loadAcquire()) {
   flag.storeRelease(1);      →         use(data);  // safe: data visible
                                    }
```

### QAtomicPointer — Lock-Free Pointer Swap

`QAtomicPointer<T>` is the pointer equivalent, useful for publishing new data structures without a lock:

```cpp
#include <QAtomicPointer>
#include <QScopedPointer>

struct Config {
    QString host;
    int port;
};

// Global config, updated rarely, read constantly
QAtomicPointer<Config> g_config;

// Writer thread: build new config, atomically publish
void updateConfig(const QString &host, int port)
{
    Config *newCfg = new Config{host, port};
    Config *oldCfg = g_config.fetchAndStoreOrdered(newCfg);
    delete oldCfg;  // safe: no reader holds oldCfg after the swap
    // (assumes readers do not hold pointers across yields — use QSharedPointer for true safety)
}

// Reader thread: load pointer, use briefly
void useConfig()
{
    const Config *cfg = g_config.loadAcquire();
    if (cfg) {
        qDebug() << "Connecting to" << cfg->host << ":" << cfg->port;
    }
}
```

> **Note:** Bare-pointer atomic swap as above is safe only if readers never hold the pointer beyond a tight scope. For longer-lived access, combine with `QSharedPointer` or use a mutex.

### Thread-Safe Statistics Counter

A practical lock-free pattern for accumulating stats across many threads:

```cpp
class ThreadSafeStats
{
public:
    void recordRequest(qint64 durationMs)
    {
        m_totalRequests.ref();
        m_totalDurationMs.fetchAndAddOrdered(static_cast<int>(durationMs));
    }

    void print() const
    {
        int reqs = m_totalRequests.loadRelaxed();
        int total = m_totalDurationMs.loadRelaxed();
        double avg = reqs ? (double)total / reqs : 0.0;
        qDebug() << "Requests:" << reqs << " Avg ms:" << avg;
    }

private:
    QAtomicInt m_totalRequests{0};
    QAtomicInt m_totalDurationMs{0};
};
```

---

## 7. Choosing the Right Primitive <a name="choosing"></a>

### Decision Flowchart

```
  Start: I need to protect shared data
         │
         ▼
  Is it a single integer or boolean flag?
         │
    YES ─┤──► QAtomicInt / std::atomic<bool>    (lock-free, fastest)
         │
    NO   ▼
  Is it a single pointer that needs atomic swap?
         │
    YES ─┤──► QAtomicPointer<T>                 (lock-free pointer)
         │
    NO   ▼
  Is access read-heavy (reads >> writes)?
         │
    YES ─┤──► QReadWriteLock + QReadLocker/QWriteLocker
         │
    NO   ▼
  Do you need reentrant locking from same thread?
         │
    YES ─┤──► QRecursiveMutex
         │
    NO   ▼
         └──► QMutex + QMutexLocker             (general purpose)
```

### Performance Characteristics

```
┌──────────────────────┬──────────────┬──────────────┬──────────────┐
│  Primitive           │  Contended   │  Uncontended │  Overhead    │
│                      │  Throughput  │  Cost        │  (approx.)   │
├──────────────────────┼──────────────┼──────────────┼──────────────┤
│  QAtomicInt          │  Very High   │  ~1-3 ns     │  Minimal     │
│  QMutex              │  Medium      │  ~20-50 ns   │  Low         │
│  QReadWriteLock (R)  │  High        │  ~30-60 ns   │  Low-medium  │
│  QReadWriteLock (W)  │  Low         │  ~40-80 ns   │  Medium      │
│  QRecursiveMutex     │  Low-Medium  │  ~50-100 ns  │  Medium-high │
└──────────────────────┴──────────────┴──────────────┴──────────────┘
  (Values illustrative; actual cost depends on platform and contention)
```

---

## 8. Deadlock Avoidance in Qt Signal Chains <a name="deadlocks"></a>

Qt's signal/slot machinery introduces subtle deadlock risks that are unique to GUI frameworks.

### The Classic Signal-Under-Mutex Deadlock

```
  Thread A                          Thread B
  ─────────                         ─────────
  lock(mutexA)                      lock(mutexB)
  emit signal ──────────────►       slot runs
      slot tries lock(mutexB)       emit signal ──────────────►
      BLOCKS (B holds it)               slot tries lock(mutexA)
                                        BLOCKS (A holds it)
                  ▼
         ★  DEADLOCK  ★
```

**Code that causes this:**

```cpp
// Thread A object
void ClassA::doWork()
{
    QMutexLocker locker(&m_mutex);
    emit dataReady(m_value);  // DANGER: if slot in another thread
                               // tries to lock its own mutex that
                               // another thread holds while calling us
}

// Thread B object (slot)
void ClassB::onDataReady(int value)
{
    QMutexLocker locker(&m_mutex);  // may deadlock if B is also
    processValue(value);             // waiting on A's mutex elsewhere
}
```

### Safe Pattern 1: Never Emit While Holding a Lock

```cpp
// Collect what to emit, release lock, then emit
void ClassA::doWork()
{
    int valueToEmit;
    {
        QMutexLocker locker(&m_mutex);
        valueToEmit = m_value;
    }                              // lock released HERE
    emit dataReady(valueToEmit);   // safe: no lock held
}
```

### Safe Pattern 2: Use Queued Connections

Queued connections never call the slot directly — they post an event to the receiver's thread event loop. This breaks synchronous lock chains:

```cpp
// In constructor or setup code:
connect(this, &ClassA::dataReady,
        otherObject, &ClassB::onDataReady,
        Qt::QueuedConnection);     // async: slot runs in receiver's thread
                                   // caller never blocked waiting for slot
```

### Safe Pattern 3: Lock Ordering

When you must hold multiple locks, **always acquire them in the same global order** across all threads:

```cpp
// Convention: always lock mutexA before mutexB
// CORRECT in both threads:
QMutexLocker la(&mutexA);
QMutexLocker lb(&mutexB);
// work...

// WRONG in Thread B (reversed order):
// QMutexLocker lb(&mutexB);   ← never do this if Thread A locks A then B
// QMutexLocker la(&mutexA);
```

### Detecting Deadlocks: QDeadLockDetector (Qt 6.6+)

```cpp
// Qt 6.6+ only: enable deadlock detection in debug builds
#ifdef QT_DEBUG
#include <QDeadlockDetector>
// Qt's internal mutex infrastructure will assert/abort on deadlock cycles
#endif
```

For earlier Qt versions, use thread sanitizer (TSan) in your build:

```bash
# CMakeLists.txt:
# target_compile_options(MyApp PRIVATE -fsanitize=thread)
# target_link_options(MyApp PRIVATE -fsanitize=thread)
```

### Signal Chain Deadlock Checklist

```
┌─────────────────────────────────────────────────────────────────┐
│  Deadlock Prevention Checklist                                  │
├─────────────────────────────────────────────────────────────────┤
│  [ ] Never emit signals while holding a mutex                   │
│  [ ] Use Qt::QueuedConnection for cross-thread signals          │
│  [ ] Establish a global lock ordering if multi-mutex needed     │
│  [ ] Minimize critical section size (lock late, unlock early)   │
│  [ ] Never call external/virtual functions under a lock         │
│  [ ] Use tryLock with timeout as a deadlock diagnostic          │
│  [ ] Run ThreadSanitizer in CI                                  │
└─────────────────────────────────────────────────────────────────┘
```

---

## 9. Advanced Patterns <a name="advanced"></a>

### Thread-Safe Singleton with QMutex

```cpp
class AppDatabase
{
public:
    static AppDatabase *instance()
    {
        static QBasicMutex s_mutex;          // lightweight, no dynamic init
        QMutexLocker locker(&s_mutex);
        static AppDatabase *s_inst = nullptr;
        if (!s_inst)
            s_inst = new AppDatabase();
        return s_inst;
    }

private:
    AppDatabase() = default;
};

// Even simpler: Qt guarantees static local init is thread-safe (C++11):
AppDatabase &AppDatabase::instance()
{
    static AppDatabase inst;   // zero-overhead thread-safe init in C++11
    return inst;
}
```

### Producer/Consumer with QWaitCondition

Condition variables let one thread wait for a signal from another without spinning:

```cpp
#include <QWaitCondition>
#include <QMutex>
#include <QQueue>

class BoundedQueue
{
public:
    BoundedQueue(int maxSize) : m_max(maxSize) {}

    void push(int item)
    {
        QMutexLocker locker(&m_mutex);
        while (m_queue.size() >= m_max)
            m_notFull.wait(&m_mutex);       // releases mutex while waiting
        m_queue.enqueue(item);
        m_notEmpty.wakeOne();
    }

    int pop()
    {
        QMutexLocker locker(&m_mutex);
        while (m_queue.isEmpty())
            m_notEmpty.wait(&m_mutex);      // releases mutex while waiting
        int item = m_queue.dequeue();
        m_notFull.wakeOne();
        return item;
    }

private:
    QMutex         m_mutex;
    QWaitCondition m_notFull;
    QWaitCondition m_notEmpty;
    QQueue<int>    m_queue;
    const int      m_max;
};
```

### Combining QAtomicInt with QMutex (Fast-Path Optimization)

Use an atomic check to avoid the mutex entirely in the common (uncontended) case:

```cpp
class FastCache
{
public:
    int get(int key)
    {
        // Fast path: check atomic generation counter first
        int gen = m_generation.loadAcquire();
        if (gen == m_lastKnownGen && m_lastKey == key)
            return m_lastValue;         // hot path: no mutex!

        // Slow path: go to real cache under lock
        QReadLocker locker(&m_lock);
        int val = m_data.value(key, -1);

        // Update fast-path cache (single-writer, so relaxed store is fine)
        m_lastKnownGen = gen;
        m_lastKey      = key;
        m_lastValue    = val;
        return val;
    }

    void update(int key, int value)
    {
        QWriteLocker locker(&m_lock);
        m_data.insert(key, value);
        m_generation.ref();             // invalidate fast-path cache
    }

private:
    QReadWriteLock      m_lock;
    QHash<int, int>     m_data;
    QAtomicInt          m_generation{0};

    // Per-thread cache (thread_local avoids contention entirely)
    thread_local static int m_lastKnownGen;
    thread_local static int m_lastKey;
    thread_local static int m_lastValue;
};
```

---

## 10. Summary <a name="summary"></a>

```
╔═════════════════════════════════════════════════════════════════╗
║            Qt Thread Safety Primitives — Quick Reference       ║
╠══════════════════╦══════════════════════════════════════════════╣
║  QMutex          ║  General-purpose exclusive lock.            ║
║                  ║  Use QMutexLocker for automatic unlock.     ║
║                  ║  Default: non-recursive (fast).             ║
╠══════════════════╬══════════════════════════════════════════════╣
║  QRecursiveMutex ║  Same thread can lock multiple times.       ║
║                  ║  Slower; use only when truly needed.        ║
╠══════════════════╬══════════════════════════════════════════════╣
║  QReadWriteLock  ║  Many concurrent readers, one writer.       ║
║                  ║  Use QReadLocker / QWriteLocker for RAII.   ║
║                  ║  Best when reads >> writes (5:1+).          ║
╠══════════════════╬══════════════════════════════════════════════╣
║  QAtomicInt      ║  Lock-free integer ops (inc, dec, CAS).     ║
║                  ║  Perfect for ref-counts, stats, flags.      ║
║                  ║  Choose memory order deliberately.          ║
╠══════════════════╬══════════════════════════════════════════════╣
║  QAtomicPointer  ║  Lock-free pointer swap/load.               ║
║                  ║  Pair with QSharedPointer for safe lifetime.║
╠══════════════════╬══════════════════════════════════════════════╣
║  QMutexLocker    ║  RAII guard: always prefer over manual      ║
║  QReadLocker     ║  lock/unlock pairs. Handles exceptions and  ║
║  QWriteLocker    ║  early returns automatically.               ║
╠══════════════════╬══════════════════════════════════════════════╣
║  Deadlocks       ║  Never emit signals under a mutex.          ║
║                  ║  Prefer Qt::QueuedConnection cross-thread.  ║
║                  ║  Always acquire multiple locks in the same  ║
║                  ║  global order. Run ThreadSanitizer in CI.   ║
╚══════════════════╩══════════════════════════════════════════════╝
```

### Key Takeaways

- **Default to `QMutex` + `QMutexLocker`** for shared mutable state. It is correct, portable, and fast enough for most workloads.
- **Upgrade to `QReadWriteLock`** only when profiling shows read contention is a bottleneck and your read/write ratio justifies the additional complexity.
- **Use `QAtomicInt`** for single integers (reference counts, statistics, flags). It eliminates the mutex entirely at the cost of more careful reasoning about memory ordering.
- **RAII guards are non-negotiable** in production code. The cost of a forgotten `unlock()` — deadlock, data corruption — far exceeds the trivial overhead of a guard object.
- **Qt signal chains require special caution.** The queued connection mechanism is your friend for cross-thread signals; use it to decouple locking domains.
- **TSan and QDeadlockDetector** should be part of your CI pipeline. Lock bugs are notoriously hard to reproduce in production; catch them at build time.

---

*Qt Documentation references: [QMutex](https://doc.qt.io/qt-6/qmutex.html) · [QReadWriteLock](https://doc.qt.io/qt-6/qreadwritelock.html) · [QAtomicInt](https://doc.qt.io/qt-6/qatomicint.html) · [QAtomicPointer](https://doc.qt.io/qt-6/qatomicpointer.html) · [QMutexLocker](https://doc.qt.io/qt-6/qmutexlocker.html)*