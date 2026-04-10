# 07. Qt Containers vs. STL Containers

**Key topics covered:**

1. **Implicit Sharing (CoW)** — how the ref-count works, the shared-data diagram, and the critical pitfall of triggering an unintended detach via a non-const iterator in a loop
2. **QList** (Qt 6 unified with QVector) — construction, append/prepend, safe iteration patterns, stack/queue usage
3. **QMap** — red-black tree diagram, ordered iteration, `QMultiMap` for duplicate keys, safe lookup with `value()`
4. **QHash** — bucket diagram, custom key types with `qHash()`, capacity tuning, and the QHash vs. QMap decision table
5. **QSet** — deduplication trick, set algebra (`|`, `&`, `-`), sorted output via conversion
6. **Iterator Invalidation** — a complete rules table per container, plus four safe iteration patterns (Java-style, erase-remove, collect-then-remove, and hash erase-with-return)
7. **Qt vs. STL Decision Guide** — equivalence table, flowchart, and practical code for mixing both worlds
8. **Performance** — complexity table with CoW overhead analysis and a benchmarking example


## Table of Contents
1. [Introduction](#introduction)
2. [Qt Container Overview](#qt-container-overview)
3. [Implicit Sharing (Copy-on-Write)](#implicit-sharing-copy-on-write)
4. [QList](#qlist)
5. [QVector (Qt 5) / QList (Qt 6)](#qvector-qt-5--qlist-qt-6)
6. [QMap](#qmap)
7. [QHash](#qhash)
8. [QSet](#qset)
9. [Iterator Invalidation Rules](#iterator-invalidation-rules)
10. [Qt Containers vs. STL Containers — When to Prefer Which](#qt-containers-vs-stl-containers--when-to-prefer-which)
11. [Performance Comparison](#performance-comparison)
12. [Summary](#summary)

---

## Introduction

Qt provides its own family of generic container classes that in many ways mirror the C++ Standard Library (STL) containers. However, Qt containers carry additional features — most notably **implicit sharing** (also called copy-on-write, or CoW) — that make them behave differently from their STL counterparts. Understanding these differences is critical for writing correct, efficient Qt applications, especially when mixing Qt and STL idioms.

In **Qt 6**, the container landscape shifted significantly: `QVector<T>` was merged into `QList<T>`, making `QVector` a type alias. This document covers both the classic Qt 5 behavior and the Qt 6 reality.

---

## Qt Container Overview

```
+------------------------------------------------------------------+
|                    Qt Container Hierarchy                        |
|                                                                  |
|  Sequential                   Associative                        |
|  ──────────                   ───────────                        |
|  QList<T>  ◄─── (Qt 6: also QVector<T>)                          |
|  QStack<T> ◄─── built on QList                                   |
|  QQueue<T> ◄─── built on QList                                   |
|  QLinkedList<T>  (removed Qt 6)                                  |
|                                                                  |
|  QMap<K,V>      ─── ordered, red-black tree                      |
|  QMultiMap<K,V> ─── ordered, allows duplicate keys               |
|  QHash<K,V>     ─── unordered, hash table                        |
|  QMultiHash<K,V>─── unordered, allows duplicate keys             |
|                                                                  |
|  QSet<T>        ─── unordered unique values (hash-based)         |
+------------------------------------------------------------------+
```

All Qt containers are **value types**: they can be copied, assigned, and returned from functions cheaply thanks to implicit sharing.

---

## Implicit Sharing (Copy-on-Write)

Implicit sharing is the cornerstone of Qt's container design. Every Qt container internally holds a pointer to a reference-counted data block. Copying a container does **not** copy the underlying data — instead, both objects share the same data block and the reference count is incremented.

A real (deep) copy is only triggered when one of the shared copies is **modified** — this is the "write" part of copy-on-write.

```
  Initial state (after assignment: b = a)
  ─────────────────────────────────────────────────────
  QList<int> a = {1, 2, 3};
  QList<int> b = a;          // Cheap: no data copied!

       a                 b
       │                 │
       ▼                 ▼
  ┌────────────────────────────┐
  │  Data Block (refcount = 2) │
  │  [1] [2] [3]               │
  └────────────────────────────┘

  After modification: b.append(4)   // CoW triggers!
  ─────────────────────────────────────────────────────

       a                 b
       │                 │
       ▼                 ▼
  ┌───────────────┐  ┌─────────────────────────────────┐
  │ Data (rc = 1) │  │  New Data Block (refcount = 1)  │
  │ [1] [2] [3]   │  │  [1] [2] [3] [4]                │
  └───────────────┘  └─────────────────────────────────┘
```

### Code Example: Observing CoW

```cpp
#include <QList>
#include <QDebug>

void demonstrateCopyOnWrite()
{
    QList<int> original = {10, 20, 30};
    QList<int> copy = original;  // No deep copy yet

    // Both share the same internal data
    qDebug() << "Before modification:";
    qDebug() << "original:" << original;  // [10, 20, 30]
    qDebug() << "copy:"     << copy;      // [10, 20, 30]

    // Modifying 'copy' triggers a deep copy of the data block
    copy.append(40);

    qDebug() << "\nAfter copy.append(40):";
    qDebug() << "original:" << original;  // [10, 20, 30]  — unchanged
    qDebug() << "copy:"     << copy;      // [10, 20, 30, 40]
}
```

### CoW Pitfall: Detach in Loops

Calling a **non-const** method in a loop on a shared container forces a detach on the first iteration, then proceeds normally. However, using a **non-const iterator** on a shared container causes a detach immediately:

```cpp
// WARNING: This forces a detach even if you never modify the data
QList<int> sharedList = getSomeList();
QList<int> anotherRef = sharedList;  // shared

// Using begin() (non-const) causes immediate detach of sharedList
for (QList<int>::iterator it = sharedList.begin();
     it != sharedList.end(); ++it)
{
    qDebug() << *it;  // Just reading — but detach already happened!
}

// CORRECT: Use cbegin() / cend() or const_iterator to avoid detach
for (QList<int>::const_iterator it = sharedList.cbegin();
     it != sharedList.cend(); ++it)
{
    qDebug() << *it;  // No detach — truly read-only
}

// Or use range-for with a const reference
for (const int &value : std::as_const(sharedList)) {
    qDebug() << value;  // Safe, no detach
}
```

---

## QList

`QList<T>` is Qt's primary sequential container. In **Qt 5**, `QList` was a hybrid structure: for small types it stored objects directly in an array of pointers, and for larger types it stored pointers to heap-allocated objects. This made it memory-layout unpredictable.

In **Qt 6**, `QList<T>` was completely reimplemented as a contiguous array (like `std::vector`), and `QVector<T>` became a type alias for `QList<T>`.

```
  QList<int> in Qt 6 — Contiguous Memory Layout
  ┌────────────────────────────────────────────────────────────┐
  │  Header (d-pointer, size, capacity)                        │
  │                                                            │
  │  Data buffer:                                              │
  │  ┌────┬────┬────┬────┬────┬────┬────┐                      │
  │  │ 10 │ 20 │ 30 │ 40 │ ?? │ ?? │ ?? │                      │
  │  └────┴────┴────┴────┴────┴────┴────┘                      │
  │   [0]  [1]  [2]  [3]  ← used →  ← reserved capacity →      │
  └────────────────────────────────────────────────────────────┘
```

### Basic QList Usage

```cpp
#include <QList>
#include <QDebug>
#include <algorithm>

void qlistExamples()
{
    // Construction
    QList<QString> fruits = {"Apple", "Banana", "Cherry"};

    // Appending — O(1) amortized
    fruits.append("Date");
    fruits << "Elderberry";   // operator<< is an alias for append()

    // Prepending — O(n) in Qt 6 (was O(1) in Qt 5 for small types)
    fruits.prepend("Avocado");

    // Insertion at index
    fruits.insert(2, "Blueberry");

    // Access
    qDebug() << fruits.at(0);     // bounds-checked, read-only
    qDebug() << fruits[1];        // non-const operator[], triggers detach!

    // Searching
    int idx = fruits.indexOf("Cherry");
    bool has = fruits.contains("Date");

    // Iteration — always prefer range-for or const iterators for read-only
    for (const QString &f : std::as_const(fruits)) {
        qDebug() << f;
    }

    // Sorting (in-place, uses std::sort internally)
    std::sort(fruits.begin(), fruits.end());

    // Filtering with STL algorithms
    QList<QString> longNames;
    std::copy_if(fruits.cbegin(), fruits.cend(),
                 std::back_inserter(longNames),
                 [](const QString &s){ return s.length() > 5; });

    // Removal
    fruits.removeAt(0);
    fruits.removeOne("Banana");
    fruits.removeIf([](const QString &s){ return s.startsWith('C'); }); // Qt 6

    qDebug() << "Count:" << fruits.size();  // size() preferred over count()
}
```

### QList as a Stack or Queue

```cpp
#include <QList>

void stackAndQueuePatterns()
{
    QList<int> stack;

    // Stack (LIFO)
    stack.append(1);   // push
    stack.append(2);
    stack.append(3);
    int top = stack.last();   // peek
    stack.removeLast();       // pop

    // Queue (FIFO)
    QList<int> queue;
    queue.append(10);   // enqueue
    queue.append(20);
    int front = queue.first();   // peek front
    queue.removeFirst();         // dequeue

    // Qt also provides QStack<T> and QQueue<T> as convenience wrappers
}
```

---

## QVector (Qt 5) / QList (Qt 6)

In Qt 5, `QVector<T>` was a separate class — a true contiguous array, equivalent to `std::vector<T>`. It was the preferred container for performance-sensitive code where cache locality mattered.

In **Qt 6**, `QVector<T>` is simply a type alias:

```cpp
// In Qt 6 qvector.h:
template<typename T>
using QVector = QList<T>;
```

This means all code using `QVector` in Qt 5 compiles transparently in Qt 6, and both names refer to the same contiguous-array container.

```
  Qt 5 Container Topology          Qt 6 Container Topology
  ─────────────────────────        ─────────────────────────
  QList<T>                         QList<T>  ◄──── unified
     ↕ different internals            (contiguous array)
  QVector<T>                       QVector<T> = QList<T>
     (contiguous array)
```

### Qt 5 → Qt 6 Migration Note

```cpp
// Qt 5: QVector was preferred for raw performance
QVector<double> data(1000, 0.0);

// Qt 6: QList and QVector are identical — use either
QList<double> data6(1000, 0.0);   // same as QVector<double>

// toVector() / toList() conversion methods are no-ops in Qt 6
// (they return a copy of the same type)
```

---

## QMap

`QMap<Key, T>` is an ordered associative container implemented as a **red-black tree**, just like `std::map`. Keys are kept in ascending order, and all operations (insert, remove, lookup) are O(log n).

```
  QMap<QString, int> — Red-Black Tree (logical view)
  ──────────────────────────────────────────────────
                   "grape"(4)
                  /           \
          "cherry"(12)    "mango"(7)
           /      \
      "apple"(5)  "date"(3)

  Keys are ALWAYS sorted (in-order traversal gives sorted output)
```

### Basic QMap Usage

```cpp
#include <QMap>
#include <QDebug>

void qmapExamples()
{
    QMap<QString, int> inventory;

    // Insertion — O(log n)
    inventory.insert("apple",  50);
    inventory.insert("banana", 30);
    inventory["cherry"] = 20;    // operator[] inserts default if key absent!

    // Safe lookup
    if (inventory.contains("apple")) {
        int count = inventory.value("apple");   // returns 0 if key absent
        qDebug() << "Apples:" << count;
    }

    // value() with a default
    int grapes = inventory.value("grape", -1);  // -1 if not found
    qDebug() << "Grapes:" << grapes;            // -1

    // Iteration — always in key-sorted order
    for (auto it = inventory.cbegin(); it != inventory.cend(); ++it) {
        qDebug() << it.key() << ":" << it.value();
    }

    // C++17 structured bindings with Qt containers
    for (const auto &[key, val] : inventory.asKeyValueRange()) {  // Qt 6
        qDebug() << key << "->" << val;
    }

    // Keys and values as lists
    QList<QString> keys   = inventory.keys();    // sorted
    QList<int>     values = inventory.values();  // in key-sorted order

    // Remove
    inventory.remove("banana");
    int taken = inventory.take("cherry");  // remove + return value

    qDebug() << "Size:" << inventory.size();
}
```

### QMultiMap — Multiple Values per Key

```cpp
#include <QMultiMap>

void multiMapExample()
{
    QMultiMap<QString, QString> authorBooks;
    authorBooks.insert("Tolkien", "The Hobbit");
    authorBooks.insert("Tolkien", "The Lord of the Rings");
    authorBooks.insert("Tolkien", "The Silmarillion");
    authorBooks.insert("Herbert", "Dune");

    // All values for a key
    QList<QString> tolkienBooks = authorBooks.values("Tolkien");
    qDebug() << tolkienBooks;
    // ["The Silmarillion", "The Lord of the Rings", "The Hobbit"]
    // Note: values are in reverse insertion order in QMultiMap

    qDebug() << "Tolkien book count:" << authorBooks.count("Tolkien"); // 3
}
```

---

## QHash

`QHash<Key, T>` is an unordered associative container implemented as a **hash table**, comparable to `std::unordered_map`. Average O(1) for insert, remove, and lookup — but with no guaranteed key ordering.

```
  QHash<QString, int> — Hash Table (conceptual)
  ──────────────────────────────────────────────────────────
  Bucket 0: ──── empty
  Bucket 1: ──── ["banana" -> 30]
  Bucket 2: ──── ["apple" -> 50] ──── ["grape" -> 8]  (collision chain)
  Bucket 3: ──── empty
  Bucket 4: ──── ["cherry" -> 20]
  Bucket 5: ──── empty
  ...
  ──────────────────────────────────────────────────────────
  Lookup order is NOT sorted — it depends on hash values.
```

To use a custom type as a `QHash` key, you must provide a `qHash()` overload and `operator==`:

```cpp
#include <QHash>
#include <QDebug>

// Custom type as hash key
struct Point {
    int x, y;
    bool operator==(const Point &other) const {
        return x == other.x && y == other.y;
    }
};

// Required: qHash overload in same namespace
size_t qHash(const Point &p, size_t seed = 0) noexcept {
    return qHashMulti(seed, p.x, p.y);  // Qt 6 helper
}

void qhashExamples()
{
    QHash<QString, int> scores;

    // Insertion — O(1) average
    scores.insert("Alice", 95);
    scores.insert("Bob",   87);
    scores["Carol"] = 92;   // operator[] — inserts 0 if missing, then assigns

    // Lookup — O(1) average
    if (scores.contains("Alice")) {
        qDebug() << "Alice:" << scores["Alice"];
    }

    // Safer: value() never inserts
    int dave = scores.value("Dave", 0);

    // Iteration — order is UNPREDICTABLE
    for (auto it = scores.cbegin(); it != scores.cend(); ++it) {
        qDebug() << it.key() << ":" << it.value();
    }

    // Custom key type
    QHash<Point, QString> labels;
    labels[{0, 0}] = "Origin";
    labels[{1, 0}] = "Right";
    qDebug() << labels.value({0, 0});   // "Origin"

    // Capacity control (performance tuning)
    QHash<QString, int> bigHash;
    bigHash.reserve(10000);         // pre-allocate buckets
    bigHash.squeeze();              // release unused buckets
}
```

### QHash vs. QMap — Quick Decision

```
  ┌────────────────────────┬──────────────────┬──────────────────┐
  │ Criterion              │ QHash            │ QMap             │
  ├────────────────────────┼──────────────────┼──────────────────┤
  │ Lookup speed           │ O(1) average     │ O(log n)         │
  │ Insertion speed        │ O(1) average     │ O(log n)         │
  │ Sorted iteration       │ NO               │ YES              │
  │ Key type requirement   │ qHash() + ==     │ operator< only   │
  │ Memory overhead        │ Higher (buckets) │ Lower (tree)     │
  │ Worst-case lookup      │ O(n) hash collis.│ O(log n)         │
  └────────────────────────┴──────────────────┴──────────────────┘
  Rule of thumb: Use QHash unless you NEED sorted key iteration.
```

---

## QSet

`QSet<T>` stores unique values with no defined order, implemented as a hash set. It corresponds to `std::unordered_set`. Average O(1) for insert, remove, and membership test.

```
  QSet<int> contents after: insert(3), insert(7), insert(1), insert(3)
  ─────────────────────────────────────────────────────────────────────
  Internal buckets (order is unspecified):
  [ 7 ] [ 1 ] [ 3 ]    ← duplicate 3 was silently ignored

  Iterating a QSet gives values in no particular order.
```

### Basic QSet Usage

```cpp
#include <QSet>
#include <QDebug>

void qsetExamples()
{
    QSet<int> primes = {2, 3, 5, 7, 11, 13};

    // Insertion — O(1) average; duplicates are silently ignored
    primes.insert(17);
    primes.insert(7);   // no-op, 7 already present

    // Membership test — O(1) average
    bool has11 = primes.contains(11);  // true

    // Set operations
    QSet<int> odds = {1, 3, 5, 7, 9, 11};

    QSet<int> unionSet        = primes | odds;   // union
    QSet<int> intersectSet    = primes & odds;   // intersection
    QSet<int> differenceSet   = primes - odds;   // set difference

    qDebug() << "Primes ∩ Odds:" << intersectSet;

    // Iteration — order not guaranteed
    for (int p : std::as_const(primes)) {
        qDebug() << p;
    }

    // Convert to/from QList (useful for sorted display)
    QList<int> primeList = QList<int>(primes.cbegin(), primes.cend());
    std::sort(primeList.begin(), primeList.end());
    qDebug() << "Sorted primes:" << primeList;

    // Convert QList to QSet (deduplication trick)
    QList<int> withDupes = {1, 2, 2, 3, 3, 3, 4};
    QSet<int> unique(withDupes.cbegin(), withDupes.cend());
    qDebug() << "Unique:" << unique;  // {1, 2, 3, 4} in some order
}
```

---

## Iterator Invalidation Rules

This is one of the most critical areas where Qt containers differ from STL and from each other. Getting this wrong causes hard-to-reproduce crashes.

```
  Iterator Invalidation Summary
  ────────────────────────────────────────────────────────────────────
  Container   │ Operation         │ Invalidates Iterators?
  ────────────┼───────────────────┼───────────────────────────────────
  QList       │ append / push_back│ YES if realloc; NO if capacity ok
              │ prepend           │ YES (always shifts elements)
              │ insert(i, v)      │ YES for all iterators
              │ removeAt / erase  │ YES for iterators at/after point
              │ COW detach        │ YES — always invalidates!
  ────────────┼───────────────────┼───────────────────────────────────
  QMap/QHash  │ insert            │ NO (stable iterators in Qt)
              │ remove            │ YES for erased element only
              │ COW detach        │ YES — always invalidates!
  ────────────┼───────────────────┼───────────────────────────────────
  QSet        │ insert            │ YES (potential rehash)
              │ remove            │ YES for removed element
              │ COW detach        │ YES — always invalidates!
  ────────────────────────────────────────────────────────────────────
  CRITICAL: Modifying a Qt container while iterating with a Qt
  iterator (not STL-style) causes undefined behavior.
```

### Safe Iteration Patterns

```cpp
#include <QList>
#include <QHash>
#include <QMutableListIterator>

// Pattern 1: Java-style iterators (safe for removal during iteration)
void javaStyleIteration()
{
    QList<int> numbers = {1, 2, 3, 4, 5, 6, 7, 8, 9, 10};

    QMutableListIterator<int> it(numbers);
    while (it.hasNext()) {
        int val = it.next();
        if (val % 2 == 0) {
            it.remove();   // Safe: QMutableListIterator handles this
        }
    }
    qDebug() << numbers;  // [1, 3, 5, 7, 9]
}

// Pattern 2: STL erase-remove idiom (safe, preferred in Qt 6)
void eraseRemoveIdiom()
{
    QList<int> numbers = {1, 2, 3, 4, 5, 6};

    // removeIf (Qt 6.1+) — clearest approach
    numbers.removeIf([](int n){ return n % 2 == 0; });

    // Or classic erase-remove:
    numbers.erase(
        std::remove_if(numbers.begin(), numbers.end(),
                       [](int n){ return n % 2 == 0; }),
        numbers.end()
    );
}

// Pattern 3: Collect indices, then remove (always safe)
void collectThenRemove()
{
    QList<QString> words = {"hello", "world", "foo", "bar", "qt"};

    QList<qsizetype> toRemove;
    for (qsizetype i = 0; i < words.size(); ++i) {
        if (words[i].length() <= 3) {
            toRemove.prepend(i);  // prepend to remove back-to-front
        }
    }
    for (qsizetype idx : std::as_const(toRemove)) {
        words.removeAt(idx);  // safe: removing from back keeps earlier indices valid
    }
    qDebug() << words;  // ["hello", "world"]
}

// Pattern 4: QHash/QMap iteration with erase
void hashIterationWithErase()
{
    QHash<QString, int> scores = {{"Alice", 50}, {"Bob", 90}, {"Carol", 30}};

    // Correct: use the return value of erase()
    auto it = scores.begin();
    while (it != scores.end()) {
        if (it.value() < 60) {
            it = scores.erase(it);  // erase() returns next valid iterator
        } else {
            ++it;
        }
    }
    qDebug() << scores;  // {"Bob": 90}
}
```

### The CoW Iterator Trap

```cpp
void cowIteratorTrap()
{
    QList<int> a = {1, 2, 3, 4, 5};
    QList<int> b = a;  // shared, no copy

    // Getting a non-const iterator on 'a' causes detach.
    // After detach, any iterator obtained BEFORE the detach is invalid.
    auto it = a.begin();    // detach happens here!

    // 'b' is now independent. 'it' is valid for 'a' only.
    b.append(6);            // 'b' detaches from 'a' (or vice versa)

    // Safe to continue with 'it' on 'a' since b and a are now separate
    *it = 100;
    qDebug() << a;  // [100, 2, 3, 4, 5]
    qDebug() << b;  // [1, 2, 3, 4, 5, 6]
}
```

---

## Qt Containers vs. STL Containers — When to Prefer Which

### Direct Equivalents

```
  Qt Container        STL Equivalent         Notes
  ──────────────────────────────────────────────────────────────────
  QList<T>            std::vector<T>         Qt 6: identical layout
  QMap<K,V>           std::map<K,V>          Both: red-black tree
  QMultiMap<K,V>      std::multimap<K,V>     Both: sorted, duplicates
  QHash<K,V>          std::unordered_map<K,V>Both: hash table
  QMultiHash<K,V>     std::unordered_multimap Both: hash, duplicates
  QSet<T>             std::unordered_set<T>  Both: hash set
  QStack<T>           std::stack<T>          Qt: built on QList
  QQueue<T>           std::queue<T>          Qt: built on QList
  ──────────────────────────────────────────────────────────────────
  No Qt equivalent    std::deque<T>          Efficient front/back insert
  No Qt equivalent    std::list<T>           Doubly-linked list
  No Qt equivalent    std::set<T>            Ordered unique set (tree)
  No Qt equivalent    std::array<T,N>        Fixed-size stack array
```

### When to Prefer Qt Containers

```
  ✔ USE Qt containers when:
  ─────────────────────────────────────────────────────────────────
  • Working with Qt APIs that return Qt containers (QStringList,
    QList<QObject*>, etc.) — avoids conversions
  • Passing containers through Qt's signal/slot system — Qt types
    are registered as QMetaType out of the box
  • Needing implicit sharing semantics (e.g. returning large
    containers from functions cheaply by value)
  • Using Qt's foreach (legacy) or range-for on Qt containers
  • Serializing with QDataStream — Qt containers have built-in
    operator<< / operator>>
  • Building UI models (QAbstractItemModel) — Qt APIs expect Qt types
```

### When to Prefer STL Containers

```
  ✔ USE STL containers when:
  ─────────────────────────────────────────────────────────────────
  • Writing platform-independent / non-Qt libraries
  • Interfacing with STL-only third-party libraries
  • Needing std::deque, std::list, std::set, std::array (no Qt equiv)
  • Requiring strict iterator stability guarantees
    (std::map/unordered_map iterators are stable on insert;
     Qt's CoW complicates this)
  • Using STL algorithms heavily — Qt containers support STL
    algorithms but std:: containers are the native target
  • Compiling with -DQT_NO_KEYWORDS or in pure C++ contexts
  • Performance-critical code where CoW overhead must be eliminated
    (CoW has a ref-count check on every write operation)
```

### Practical Code Comparison

```cpp
#include <QList>
#include <QHash>
#include <vector>
#include <unordered_map>
#include <algorithm>
#include <QDataStream>
#include <QFile>

// ── Qt style: pass to Qt API, serialize to disk ──────────────────
void qtStyle()
{
    QList<int> data = {5, 3, 1, 4, 2};
    std::sort(data.begin(), data.end());  // STL algorithms work fine

    // Direct use with QDataStream
    QFile file("data.bin");
    file.open(QIODevice::WriteOnly);
    QDataStream out(&file);
    out << data;   // Built-in serialization — not available for std::vector

    // Return by value is cheap (CoW — no copy until modification)
    // Compatible with Qt model/view, signals, QSettings, etc.
}

// ── STL style: library code, no Qt dependency ────────────────────
void stlStyle()
{
    std::vector<int> data = {5, 3, 1, 4, 2};
    std::sort(data.begin(), data.end());

    // Use with std algorithms, ranges (C++20), third-party libs
    // No implicit sharing — copies are always deep
    // Iterators are stable for most operations on std::map/unordered_map
}

// ── Mixing: convert when needed ──────────────────────────────────
void mixing()
{
    std::vector<int> stdVec = {1, 2, 3, 4, 5};

    // Convert std::vector to QList (Qt 6) — copies data
    QList<int> qtList(stdVec.begin(), stdVec.end());

    // Or use QList::fromStdVector (Qt 5 compat)
    // QList<int> qtList = QList<int>::fromStdVector(stdVec);  // Qt 5

    // Convert QList to std::vector
    std::vector<int> backToStd(qtList.begin(), qtList.end());
    // Or: qtList.toStdVector() — available in Qt 6
}
```

### QStringList — The Special Case

```cpp
#include <QStringList>

void qstringlistExample()
{
    // QStringList is typedef for QList<QString>
    // It has extra convenience methods not found on std::vector<std::string>
    QStringList names = {"Alice", "Bob", "Carol", "Dave"};

    // Join / split — very convenient for Qt text processing
    QString joined   = names.join(", ");       // "Alice, Bob, Carol, Dave"
    QStringList split = joined.split(", ");    // back to list

    // Filter using a regular expression
    QStringList filtered = names.filter("a", Qt::CaseInsensitive);
    // ["Alice", "Carol", "Dave"] — those containing 'a' or 'A'

    // Replace using regex
    names.replaceInStrings("Carol", "Caroline");

    qDebug() << names;
}
```

---

## Performance Comparison

```
  Operation Complexity Comparison
  ─────────────────────────────────────────────────────────────────────
  Container  │ Access  │ Insert(end)│ Insert(mid)│ Remove │ Search
  ───────────┼─────────┼────────────┼────────────┼────────┼────────────
  QList      │  O(1)   │ O(1) amort │   O(n)     │  O(n)  │  O(n)
  std::vector│  O(1)   │ O(1) amort │   O(n)     │  O(n)  │  O(n)
  ───────────┼─────────┼────────────┼────────────┼────────┼────────────
  QMap       │ O(log n)│  O(log n)  │  O(log n)  │O(log n)│ O(log n)
  std::map   │ O(log n)│  O(log n)  │  O(log n)  │O(log n)│ O(log n)
  ───────────┼─────────┼────────────┼────────────┼────────┼────────────
  QHash      │  O(1)*  │   O(1)*    │   O(1)*    │ O(1)*  │  O(1)*
  unord_map  │  O(1)*  │   O(1)*    │   O(1)*    │ O(1)*  │  O(1)*
  ───────────┼─────────┼────────────┼────────────┼────────┼────────────
  QSet       │   N/A   │   O(1)*    │   N/A      │ O(1)*  │  O(1)*
  unord_set  │   N/A   │   O(1)*    │   N/A      │ O(1)*  │  O(1)*
  ─────────────────────────────────────────────────────────────────────
  * = amortized average; worst case O(n) for hash containers

  Additional Qt overhead vs STL:
  ─────────────────────────────────────────────────────────────────────
  ┌──────────────────────────────────────┬───────────────────────────┐
  │ Qt overhead                          │ Cost                      │
  ├──────────────────────────────────────┼───────────────────────────┤
  │ CoW refcount check on every write    │ ~1 branch + atomic op     │
  │ CoW detach (when sharing, on write)  │ Deep copy of entire data  │
  │ Non-const operator[] on shared list  │ Implicit detach!          │
  │ Non-const begin() on shared list     │ Implicit detach!          │
  └──────────────────────────────────────┴───────────────────────────┘
```

### Benchmarking CoW Overhead

```cpp
#include <QList>
#include <vector>
#include <QElapsedTimer>

void cowOverheadDemo()
{
    const int N = 1'000'000;

    // Scenario: function returns large container
    // ─ Qt: no copy (shared), detach only if modified
    auto getQtData = []() -> QList<int> {
        QList<int> v(N, 42);
        return v;   // RVO or move — no copy
    };

    QElapsedTimer t;
    t.start();
    for (int i = 0; i < 100; ++i) {
        QList<int> copy = getQtData();  // Very fast: CoW shares data
        // If we now do copy[0] = 1;    // This WOULD trigger a deep copy
        Q_UNUSED(copy)
    }
    qDebug() << "Qt CoW (read-only):" << t.elapsed() << "ms";

    // ─ STL: move semantics — also fast, but no further sharing
    auto getStdData = []() -> std::vector<int> {
        std::vector<int> v(N, 42);
        return v;   // NRVO / move — no copy
    };

    t.restart();
    for (int i = 0; i < 100; ++i) {
        std::vector<int> copy = getStdData();
        Q_UNUSED(copy)
    }
    qDebug() << "STL move (read-only):" << t.elapsed() << "ms";
}
```

---

## Summary

Qt containers and STL containers are not rivals — they are complementary tools, each with a distinct role in a Qt application.

**Implicit sharing (copy-on-write)** is the defining feature of Qt containers. It makes passing containers by value efficient — as long as the receiver does not modify them. The cost is a ref-count check on every write and a potential full deep-copy (detach) on the first modification of a shared instance. The most common pitfall is accidentally triggering a detach by using a non-const method or non-const iterator on a shared container inside a loop.

**In Qt 6**, `QVector<T>` was unified with `QList<T>` as a contiguous array. This makes `QList` the go-to sequential container, matching the memory layout and performance profile of `std::vector`.

**Iterator invalidation** follows predictable but strict rules: any structural modification (insert, remove, reallocation, or CoW detach) can invalidate existing iterators. Use `const_iterator` / `cbegin()` for read-only traversal, and Qt's Java-style mutable iterators or the STL erase-remove idiom for safe removal during iteration.

**Choose Qt containers** when working inside the Qt ecosystem — signals, slots, `QDataStream`, Qt model/view, and most Qt APIs return and expect Qt types. Choose STL containers when writing reusable, framework-agnostic libraries, when you need containers with no Qt equivalent (`std::deque`, `std::list`, `std::set`, `std::array`), or when you need the stronger iterator stability guarantees of `std::map` and `std::unordered_map`.

In practice, a well-structured Qt application uses Qt containers at the Qt API boundary and STL containers (or Qt containers) internally, converting between them with range constructors when necessary.

```
  Decision Flowchart
  ───────────────────────────────────────────────────────────────────
  Does the container cross a Qt API boundary (signals, Qt model,
  QDataStream, QSettings)?
       │
       ├─ YES ──► Use Qt container (QList, QHash, QMap, QSet)
       │
       └─ NO
           │
           Is sorted key order required?
           ├─ YES ──► QMap  or  std::map
           └─ NO
               │
               Is it a key-value lookup?
               ├─ YES ──► QHash  or  std::unordered_map
               └─ NO
                   │
                   Is it a unique-value set?
                   ├─ YES ──► QSet  or  std::unordered_set
                   └─ NO ──► QList  or  std::vector
  ───────────────────────────────────────────────────────────────────
```

---

*Document covers Qt 6.x. Qt 5 differences are noted inline where behavior diverges.*