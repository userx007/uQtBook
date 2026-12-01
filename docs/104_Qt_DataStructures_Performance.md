# 104. Qt Data Structures & High-Performance Implementations

## Table of Contents
1. [Message Queues](#1-message-queues)
2. [Heaps](#2-heaps)
3. [Stacks](#3-stacks)
4. [Linked Lists](#4-linked-lists)
5. [Hash Tables & Maps](#5-hash-tables--maps)
6. [Trees](#6-trees)
7. [Performance Patterns & Best Practices](#7-performance-patterns--best-practices)
8. [Benchmarking in Qt](#8-benchmarking-in-qt)

---

## 1. Message Queues

### 1.1 Qt's Built-in Event Queue (`QCoreApplication`)

Qt's event loop is itself a priority-aware message queue. Every `QObject` lives on a thread and receives events through its thread's event queue.

```cpp
// Posting a custom event (non-blocking, thread-safe)
class MyEvent : public QEvent {
public:
    static const QEvent::Type Type = static_cast<QEvent::Type>(QEvent::User + 1);
    explicit MyEvent(int payload) : QEvent(Type), data(payload) {}
    int data;
};

// Post from any thread — ownership is transferred to the queue
QCoreApplication::postEvent(targetObject, new MyEvent(42));

// In the receiving QObject:
bool MyObject::event(QEvent* e) override {
    if (e->type() == MyEvent::Type) {
        auto* me = static_cast<MyEvent*>(e);
        process(me->data);
        return true;
    }
    return QObject::event(e);
}
```

**Performance characteristics:**
| Operation        | Cost      | Notes                                     |
|------------------|-----------|-------------------------------------------|
| `postEvent()`    | O(1)      | Acquires a mutex; lock contention possible |
| `sendEvent()`    | Synchronous | Bypasses queue; calls `event()` directly |
| Event coalescing | O(n)      | `compressEvent()` scans the queue         |

**Fast path — avoid `postEvent` overhead:**
```cpp
// Use QMetaObject::invokeMethod with Qt::QueuedConnection for zero-allocation signal dispatch
QMetaObject::invokeMethod(obj, "processData", Qt::QueuedConnection,
                          Q_ARG(int, value));
```

---

### 1.2 Lock-Free SPSC Queue (Single-Producer, Single-Consumer)

For high-throughput inter-thread pipelines (audio, sensor data, game loops), bypass the Qt event system entirely.

```cpp
#include <QAtomicInt>
#include <array>

template<typename T, std::size_t Capacity>
class SPSCQueue {
    static_assert((Capacity & (Capacity - 1)) == 0, "Capacity must be power of 2");
    static constexpr std::size_t Mask = Capacity - 1;

    alignas(64) std::atomic<std::size_t> head_{0}; // producer writes
    alignas(64) std::atomic<std::size_t> tail_{0}; // consumer reads
    std::array<T, Capacity> buffer_;

public:
    // Called from producer thread only
    bool push(T&& item) noexcept {
        const auto h = head_.load(std::memory_order_relaxed);
        const auto next = (h + 1) & Mask;
        if (next == tail_.load(std::memory_order_acquire))
            return false; // full
        buffer_[h] = std::move(item);
        head_.store(next, std::memory_order_release);
        return true;
    }

    // Called from consumer thread only
    bool pop(T& out) noexcept {
        const auto t = tail_.load(std::memory_order_relaxed);
        if (t == head_.load(std::memory_order_acquire))
            return false; // empty
        out = std::move(buffer_[t]);
        tail_.store((t + 1) & Mask, std::memory_order_release);
        return true;
    }

    std::size_t size() const noexcept {
        return (head_.load(std::memory_order_acquire) -
                tail_.load(std::memory_order_acquire)) & Mask;
    }
};

// Usage: audio thread → GUI thread
SPSCQueue<AudioFrame, 4096> audioQueue;
```

**Key design decisions:**
- `alignas(64)` prevents false sharing between head and tail on separate cache lines.
- Power-of-2 capacity allows bitmask instead of modulo (avoids division).
- `memory_order_acquire/release` provides correct visibility without full barriers.

---

### 1.3 MPSC Queue (Multi-Producer, Single-Consumer) with Qt

```cpp
#include <QMutex>
#include <QWaitCondition>
#include <QQueue>

template<typename T>
class MPSCQueue {
    mutable QMutex mutex_;
    QWaitCondition cv_;
    QQueue<T> queue_;
    std::atomic<bool> shutdown_{false};

public:
    void push(T item) {
        {
            QMutexLocker lock(&mutex_);
            queue_.enqueue(std::move(item));
        }
        cv_.wakeOne();
    }

    // Blocks until item available or shutdown
    bool pop(T& out, int timeoutMs = -1) {
        QMutexLocker lock(&mutex_);
        while (queue_.isEmpty() && !shutdown_) {
            if (!cv_.wait(&mutex_, timeoutMs == -1
                          ? std::numeric_limits<unsigned long>::max()
                          : static_cast<unsigned long>(timeoutMs)))
                return false;
        }
        if (shutdown_ && queue_.isEmpty()) return false;
        out = queue_.dequeue();
        return true;
    }

    void shutdown() {
        shutdown_ = true;
        cv_.wakeAll();
    }
};
```

---

### 1.4 `QTimer`-Driven Deferred Processing

For low-frequency tasks, coalesce multiple queued operations with a zero-timer:

```cpp
class BatchProcessor : public QObject {
    Q_OBJECT
    QList<WorkItem> pending_;
    bool timerPending_ = false;

public:
    void enqueue(WorkItem item) {
        pending_.append(std::move(item));
        if (!timerPending_) {
            timerPending_ = true;
            QTimer::singleShot(0, this, &BatchProcessor::flush); // next event loop turn
        }
    }

private slots:
    void flush() {
        timerPending_ = false;
        auto items = std::exchange(pending_, {});
        for (auto& item : items) process(item);
    }
};
```

---

## 2. Heaps

### 2.1 `std::priority_queue` with Qt Types

Qt doesn't ship a built-in heap, but `std::priority_queue` integrates cleanly:

```cpp
#include <queue>

struct Task {
    int priority;
    QString name;
    // Min-heap: lower priority value = higher urgency
    bool operator>(const Task& o) const { return priority > o.priority; }
};

std::priority_queue<Task, std::vector<Task>, std::greater<Task>> taskHeap;
taskHeap.push({1, "Critical fix"});
taskHeap.push({5, "Nice to have"});
taskHeap.push({2, "Bug report"});

// Always pops lowest priority number first
while (!taskHeap.empty()) {
    auto top = taskHeap.top(); taskHeap.pop();
    qDebug() << top.priority << top.name;
}
```

### 2.2 Indexed / Updatable Priority Queue

Standard heaps don't support `decreaseKey`. For Dijkstra or A* pathfinding in Qt games/maps:

```cpp
template<typename Key, typename Priority>
class IndexedHeap {
    struct Entry { Key key; Priority prio; };
    std::vector<Entry> heap_;
    QHash<Key, int> index_; // key → position in heap_

    void siftUp(int i) {
        while (i > 0) {
            int p = (i - 1) / 2;
            if (heap_[p].prio <= heap_[i].prio) break;
            std::swap(heap_[p], heap_[i]);
            index_[heap_[p].key] = p;
            index_[heap_[i].key] = i;
            i = p;
        }
    }

    void siftDown(int i) {
        int n = heap_.size();
        while (true) {
            int smallest = i, l = 2*i+1, r = 2*i+2;
            if (l < n && heap_[l].prio < heap_[smallest].prio) smallest = l;
            if (r < n && heap_[r].prio < heap_[smallest].prio) smallest = r;
            if (smallest == i) break;
            std::swap(heap_[smallest], heap_[i]);
            index_[heap_[smallest].key] = smallest;
            index_[heap_[i].key] = i;
            i = smallest;
        }
    }

public:
    void push(Key key, Priority prio) {
        heap_.push_back({key, prio});
        int i = heap_.size() - 1;
        index_[key] = i;
        siftUp(i);
    }

    void decreaseKey(Key key, Priority newPrio) {
        int i = index_[key];
        heap_[i].prio = newPrio;
        siftUp(i);
    }

    Entry popMin() {
        Entry top = heap_[0];
        index_.remove(top.key);
        heap_[0] = heap_.back();
        heap_.pop_back();
        if (!heap_.empty()) {
            index_[heap_[0].key] = 0;
            siftDown(0);
        }
        return top;
    }

    bool empty() const { return heap_.empty(); }
};
```

### 2.3 Heap Complexity Reference

| Operation       | Binary Heap | Fibonacci Heap |
|-----------------|-------------|----------------|
| `push`          | O(log n)    | O(1) amortized |
| `popMin`        | O(log n)    | O(log n) amort.|
| `decreaseKey`   | O(log n)    | O(1) amortized |
| `peek`          | O(1)        | O(1)           |
| Memory overhead | Low         | High           |

For Qt applications, the binary heap is almost always the right choice. Fibonacci heaps win only when `decreaseKey` vastly outnumbers `popMin`.

---

## 3. Stacks

### 3.1 `QStack<T>` (Qt Wrapper)

```cpp
#include <QStack>

QStack<QString> undoStack;
undoStack.push("action_1");
undoStack.push("action_2");
undoStack.push("action_3");

qDebug() << undoStack.top();   // "action_3" — O(1)
undoStack.pop();               // removes top — O(1) amortized
qDebug() << undoStack.size();  // 2
```

`QStack<T>` inherits `QList<T>` and is implicitly shared (copy-on-write). For performance-critical code, prefer `std::stack<T, std::vector<T>>` which avoids Qt's bookkeeping.

### 3.2 High-Performance Fixed-Size Stack

```cpp
template<typename T, std::size_t MaxDepth>
class FastStack {
    std::array<T, MaxDepth> data_;
    std::size_t top_ = 0;

public:
    void push(T val) noexcept {
        Q_ASSERT(top_ < MaxDepth);
        data_[top_++] = std::move(val);
    }

    T pop() noexcept {
        Q_ASSERT(top_ > 0);
        return std::move(data_[--top_]);
    }

    T& peek() noexcept { return data_[top_ - 1]; }
    bool empty() const noexcept { return top_ == 0; }
    std::size_t size() const noexcept { return top_; }
};
```

All operations are O(1) with no heap allocation. Ideal for expression parsers, DFS traversal, or undo-redo buffers with known maximum depth.

### 3.3 Undo/Redo Stack Pattern in Qt

```cpp
class UndoStack : public QObject {
    Q_OBJECT
    QStack<QUndoCommand*> undoStack_;
    QStack<QUndoCommand*> redoStack_;
    int limit_;

public:
    explicit UndoStack(int limit = 100, QObject* parent = nullptr)
        : QObject(parent), limit_(limit) {}

    void push(QUndoCommand* cmd) {
        qDeleteAll(redoStack_);
        redoStack_.clear();
        cmd->redo();
        undoStack_.push(cmd);
        if (undoStack_.size() > limit_) {
            delete undoStack_.takeFirst(); // QStack inherits QList
        }
        emit indexChanged(undoStack_.size());
    }

    void undo() {
        if (undoStack_.isEmpty()) return;
        auto* cmd = undoStack_.pop();
        cmd->undo();
        redoStack_.push(cmd);
        emit indexChanged(undoStack_.size());
    }

    void redo() {
        if (redoStack_.isEmpty()) return;
        auto* cmd = redoStack_.pop();
        cmd->redo();
        undoStack_.push(cmd);
        emit indexChanged(undoStack_.size());
    }

signals:
    void indexChanged(int depth);
};
```

> **Note:** Qt ships `QUndoStack` (part of `QtWidgets`) which is production-ready. Implement your own only for non-GUI threads or embedded environments.

---

## 4. Linked Lists

### 4.1 `QLinkedList<T>` vs `std::list<T>`

`QLinkedList` was deprecated in Qt 5.15 and **removed in Qt 6**. Use `std::list<T>` or rethink the data structure.

```cpp
#include <list>

std::list<QNetworkRequest> pendingRequests;

// O(1) insert at any iterator position
auto it = pendingRequests.begin();
std::advance(it, 2);
pendingRequests.insert(it, QNetworkRequest(QUrl("https://example.com")));

// O(1) splice — move nodes between lists without allocation
std::list<QNetworkRequest> highPriority;
highPriority.splice(highPriority.begin(), pendingRequests, it);
```

### 4.2 Intrusive Linked List (Zero Allocation)

For embedded or real-time Qt (Qt for MCUs, QNX), an intrusive list stores the next/prev pointers inside the data itself:

```cpp
struct Node {
    Node* next = nullptr;
    Node* prev = nullptr;
    int value;
};

class IntrusiveList {
    Node* head_ = nullptr;
    Node* tail_ = nullptr;

public:
    void pushBack(Node* n) noexcept {
        n->prev = tail_;
        n->next = nullptr;
        if (tail_) tail_->next = n;
        else head_ = n;
        tail_ = n;
    }

    void remove(Node* n) noexcept {
        if (n->prev) n->prev->next = n->next;
        else head_ = n->next;
        if (n->next) n->next->prev = n->prev;
        else tail_ = n->prev;
        n->next = n->prev = nullptr;
    }

    Node* front() const noexcept { return head_; }
};
```

No heap allocation at all — the caller owns the node memory (e.g. stack-allocated, arena, or pool).

---

## 5. Hash Tables & Maps

### 5.1 `QHash<K,V>` vs `QMap<K,V>`

| Feature              | `QHash`             | `QMap`              |
|----------------------|---------------------|---------------------|
| Ordering             | Unordered           | Key-sorted          |
| Lookup complexity    | O(1) average        | O(log n)            |
| Iteration order      | Arbitrary           | Ascending by key    |
| Memory layout        | Hash buckets        | Red-black tree      |
| Requires             | `qHash()` function  | `operator<`         |
| Best for             | Fast lookup by key  | Sorted iteration    |

```cpp
// QHash — fast lookup
QHash<QString, int> scores;
scores["Alice"] = 95;
scores["Bob"]   = 87;
qDebug() << scores.value("Alice", 0); // 95, default 0 if missing

// Reserve to avoid rehashing
scores.reserve(1000);

// QMap — sorted output
QMap<QString, int> sortedScores;
sortedScores["Charlie"] = 72;
sortedScores["Alice"]   = 95;
for (auto it = sortedScores.cbegin(); it != sortedScores.cend(); ++it)
    qDebug() << it.key() << it.value(); // alphabetical order
```

### 5.2 Custom `qHash` for Domain Types

```cpp
struct Vector2D { float x, y; };

inline std::size_t qHash(const Vector2D& v, std::size_t seed = 0) noexcept {
    seed ^= qHash(v.x, seed) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    seed ^= qHash(v.y, seed) + 0x9e3779b9 + (seed << 6) + (seed >> 2);
    return seed;
}
inline bool operator==(const Vector2D& a, const Vector2D& b) {
    return a.x == b.x && a.y == b.y;
}

QHash<Vector2D, QString> grid;
grid[{0.f, 0.f}] = "origin";
```

### 5.3 `QCache<K,V>` — LRU Cache

```cpp
// Stores up to totalCost worth of objects, evicts LRU
QCache<QString, QPixmap> pixmapCache(50 * 1024 * 1024); // 50 MB limit

QPixmap* pm = new QPixmap("image.png");
pixmapCache.insert("image.png", pm, pm->width() * pm->height() * 4);

if (QPixmap* cached = pixmapCache.object("image.png"))
    painter.drawPixmap(0, 0, *cached);
```

---

## 6. Trees

### 6.1 `QTreeWidget` / `QAbstractItemModel` as a Tree

For UI trees, always prefer `QAbstractItemModel` over `QTreeWidget` for datasets > 1,000 nodes:

```cpp
class FileSystemModel : public QAbstractItemModel {
    // Implement index(), parent(), rowCount(), columnCount(), data()
    // Qt handles lazy expansion — only visible nodes are queried
};
```

### 6.2 Binary Search Tree (BST) — Interval Tree for Range Queries

```cpp
struct Interval { int lo, hi; };

struct ITNode {
    Interval interval;
    int maxHi;      // max hi in subtree — enables O(log n) overlap query
    ITNode* left  = nullptr;
    ITNode* right = nullptr;

    explicit ITNode(Interval i) : interval(i), maxHi(i.hi) {}
};

ITNode* insert(ITNode* root, Interval i) {
    if (!root) return new ITNode(i);
    if (i.lo < root->interval.lo) root->left  = insert(root->left,  i);
    else                          root->right = insert(root->right, i);
    root->maxHi = std::max({root->interval.hi,
                            root->left  ? root->left->maxHi  : INT_MIN,
                            root->right ? root->right->maxHi : INT_MIN});
    return root;
}

// Find any interval overlapping [qlo, qhi]
ITNode* overlap(ITNode* root, int qlo, int qhi) {
    if (!root || root->maxHi < qlo) return nullptr;
    if (root->interval.lo <= qhi && root->interval.hi >= qlo) return root;
    if (root->left && root->left->maxHi >= qlo) return overlap(root->left, qlo, qhi);
    return overlap(root->right, qlo, qhi);
}
```

Useful for collision detection, timeline scheduling, and text editor syntax ranges.

---

## 7. Performance Patterns & Best Practices

### 7.1 Implicit Sharing (Copy-on-Write) Awareness

Qt containers (`QList`, `QVector`, `QHash`, `QString`) use CoW. Understand when detaches happen:

```cpp
QList<int> a = {1, 2, 3};
QList<int> b = a;           // O(1) — shallow copy, shared data

b[0] = 99;                  // DETACH! O(n) copy happens here
qDebug() << a[0];           // still 1

// Prevent accidental detach in read loops:
const QList<int>& ref = someFunction(); // const ref — no detach
for (int v : ref) { /* ... */ }

// Use std::as_const in range-for to prevent detach:
for (int v : std::as_const(myList)) { /* safe */ }
```

### 7.2 `QVarLengthArray<T, Prealloc>` — Stack-First Container

Avoid heap allocation for small collections that occasionally grow large:

```cpp
#include <QVarLengthArray>

// Stores first 16 elements on the stack, spills to heap beyond that
QVarLengthArray<QPointF, 16> touchPoints;
touchPoints.append(QPointF(100, 200));
// No heap allocation until size > 16
```

### 7.3 Memory Pools with `QObjectPool` / Placement New

For high-frequency allocation of small, fixed-size objects:

```cpp
template<typename T, std::size_t PoolSize>
class ObjectPool {
    alignas(T) std::byte storage_[sizeof(T) * PoolSize];
    std::stack<T*> free_;

public:
    ObjectPool() {
        for (std::size_t i = 0; i < PoolSize; ++i)
            free_.push(reinterpret_cast<T*>(&storage_[sizeof(T) * i]));
    }

    template<typename... Args>
    T* acquire(Args&&... args) {
        Q_ASSERT(!free_.empty());
        T* slot = free_.top(); free_.pop();
        return new (slot) T(std::forward<Args>(args)...);
    }

    void release(T* obj) {
        obj->~T();
        free_.push(obj);
    }
};
```

### 7.4 Signal/Slot Performance

| Connection type          | Cost     | Use when                               |
|--------------------------|----------|----------------------------------------|
| `Qt::DirectConnection`   | ~5 ns    | Same thread; synchronous call          |
| `Qt::QueuedConnection`   | ~500 ns  | Cross-thread; posts to event queue     |
| `Qt::BlockingQueued`     | ~2 µs    | Cross-thread; caller blocks            |
| Functor (lambda)         | ~4 ns    | Avoids MOC dispatch overhead           |
| `QMetaObject::invokeMethod` | ~1 µs | Dynamic dispatch by method name string |

```cpp
// Fastest: direct functor connection (compile-time resolved)
connect(src, &Source::dataReady, this, [this](QByteArray data) {
    processData(std::move(data));
}, Qt::DirectConnection);

// Avoid string-based SIGNAL/SLOT macros in hot paths
// SLOW: connect(src, SIGNAL(dataReady(QByteArray)), ...);
// FAST: connect(src, &Source::dataReady, ...);
```

### 7.5 `QThread` Worker Pattern vs `QtConcurrent`

```cpp
// For long-lived background workers: QThread + Worker object
class Worker : public QObject {
    Q_OBJECT
public slots:
    void doWork(const QByteArray& data) {
        // runs in worker thread
        emit resultReady(processHeavy(data));
    }
signals:
    void resultReady(QByteArray result);
};

QThread* thread = new QThread(this);
Worker* worker = new Worker;
worker->moveToThread(thread);
connect(thread, &QThread::finished, worker, &QObject::deleteLater);
connect(this, &MyClass::startWork, worker, &Worker::doWork);
connect(worker, &Worker::resultReady, this, &MyClass::onResult);
thread->start();

// For fire-and-forget parallelism: QtConcurrent
QFuture<QImage> future = QtConcurrent::run([](QString path) {
    return QImage(path).scaled(800, 600, Qt::KeepAspectRatio,
                               Qt::SmoothTransformation);
}, filePath);
QFutureWatcher<QImage>* watcher = new QFutureWatcher<QImage>(this);
connect(watcher, &QFutureWatcher<QImage>::finished, this, [=] {
    displayImage(watcher->result());
});
watcher->setFuture(future);
```

---

## 8. Benchmarking in Qt

### 8.1 `QElapsedTimer`

```cpp
#include <QElapsedTimer>

QElapsedTimer timer;
timer.start();

// ... operation to measure ...

qint64 ns  = timer.nsecsElapsed();
qint64 ms  = timer.elapsed();
qDebug() << "Elapsed:" << ns << "ns /" << ms << "ms";
```

### 8.2 `QBENCHMARK` (Qt Test)

```cpp
#include <QtTest>

class PerfTest : public QObject {
    Q_OBJECT
private slots:
    void queueThroughput() {
        SPSCQueue<int, 1024> q;
        QBENCHMARK {
            for (int i = 0; i < 1000; ++i) q.push(i);
            int v;
            for (int i = 0; i < 1000; ++i) q.pop(v);
        }
    }

    void hashVsMap() {
        QHash<int, int> hash;
        QMap<int, int>  map;
        for (int i = 0; i < 10000; ++i) { hash[i] = i; map[i] = i; }

        QBENCHMARK_ONCE {
            volatile int x = 0;
            for (int i = 0; i < 10000; ++i) x = hash.value(i);
            Q_UNUSED(x);
        }
    }
};
QTEST_MAIN(PerfTest)
```

Run with `-iterations 1000` to get statistically significant results. Qt Test reports median, best, and worst timings automatically.

### 8.3 Complexity Quick Reference

| Container     | push/insert | pop/remove | lookup  | iterate |
|---------------|-------------|------------|---------|---------|
| `QList`       | O(1) amort. | O(n)       | O(n)    | O(n)    |
| `QStack`      | O(1) amort. | O(1)       | —       | O(n)    |
| `QHash`       | O(1) avg    | O(1) avg   | O(1) avg| O(n)    |
| `QMap`        | O(log n)    | O(log n)   | O(log n)| O(n)    |
| `QSet`        | O(1) avg    | O(1) avg   | O(1) avg| O(n)    |
| `std::priority_queue` | O(log n) | O(log n) | O(1) peek | — |
| `SPSCQueue`   | O(1)        | O(1)       | —       | —       |
| `std::list`   | O(1)        | O(1)       | O(n)    | O(n)    |

---

## Summary

| Need                          | Best Choice                                  |
|-------------------------------|----------------------------------------------|
| Cross-thread event dispatch   | `QCoreApplication::postEvent` or queued signal |
| Max throughput, 2 threads     | Lock-free `SPSCQueue`                        |
| Priority scheduling           | `std::priority_queue` or `IndexedHeap`       |
| Undo/redo                     | `QUndoStack` (Qt Widgets) or custom stack    |
| Fast key lookup               | `QHash` with `reserve()`                     |
| Sorted iteration              | `QMap`                                       |
| LRU cache                     | `QCache`                                     |
| Small hot-path collections    | `QVarLengthArray<T, N>`                      |
| High-frequency object alloc   | Object pool + placement new                  |
| Background CPU work           | `QtConcurrent::run` or `QThread` + worker    |
