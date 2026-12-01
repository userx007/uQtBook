# 79. Memory Profiling Qt Apps (Heaptrack, Valgrind)

- **Introduction & Qt-specific challenges** — implicit sharing (COW), QObject parent trees, internal pool allocators, MOC metadata overhead
- **Heaptrack** — build setup (`RelWithDebInfo`), running it, a worked `DataCache` leak example, and ASCII flamegraph interpretation
- **Valgrind Massif** — command-line invocation with Qt-appropriate flags, a streaming-vs-batch `ImageProcessor` example, and an ASCII heap timeline chart
- **Valgrind Memcheck** — suppression file for Qt statics, three archetypal Qt leak patterns (orphan widget, dangling `QTimer` lambda, unparented QNAM), and annotated output interpretation
- **Qt's internal allocators** — `QObjectPrivate` slab, `QString` SSO (strings ≤ 7 UTF-16 units bypass `malloc`), `QEvent` pool, and `QVector` geometric growth staircase — each with a C++ example
- **Practical examples** — a fully annotated `QAbstractListModel`, a Linux `/proc/self/status` RAII `AllocationTracker` for use in `QTest` suites, and a suppression-generator helper binary
- **Interpreting results** — ASCII decision tree and a quick-reference patterns/fixes table
- **Summary** — when to use each tool, workflow order, and the key Qt-specific rules


> **Topic:** Using Heaptrack for heap allocation flamegraphs, Massif for peak memory,
> Valgrind/Memcheck for leaks in Qt apps, and interpreting Qt's internal pool allocators.

---

## Table of Contents

1. [Introduction](#1-introduction)
2. [Why Qt Apps Need Special Attention](#2-why-qt-apps-need-special-attention)
3. [Tool Overview](#3-tool-overview)
4. [Heaptrack — Heap Allocation Flamegraphs](#4-heaptrack--heap-allocation-flamegraphs)
5. [Valgrind Massif — Peak Memory Profiling](#5-valgrind-massif--peak-memory-profiling)
6. [Valgrind Memcheck — Leak Detection](#6-valgrind-memcheck--leak-detection)
7. [Qt's Internal Pool Allocators](#7-qts-internal-pool-allocators)
8. [Practical C++ Examples](#8-practical-c-examples)
9. [Interpreting Results](#9-interpreting-results)
10. [Summary](#10-summary)

---

## 1. Introduction

Memory profiling is the systematic analysis of how a running application allocates, uses,
and releases heap memory over time. In Qt applications, this is more nuanced than in plain
C++ programs because Qt layers several internal memory management strategies on top of the
raw C++ allocator: small-object pools, copy-on-write (implicit sharing), arena allocators
for containers, and the `QObject` parent–child ownership hierarchy.

Three tools dominate Qt memory profiling on Linux:

- **Heaptrack** — low-overhead tracer that records every `malloc`/`free` call and can
  produce flamegraphs showing *where* heap memory is allocated.
- **Valgrind Massif** — snapshots heap usage at intervals to chart peak consumption and
  identify which call stacks are responsible.
- **Valgrind Memcheck** — detects invalid memory accesses, use-after-free, and memory
  leaks by running the program in a synthetic CPU.

---

## 2. Why Qt Apps Need Special Attention

Qt applications present several profiling challenges that do not exist in bare-metal C++:

### 2.1 Implicit Sharing (Copy-on-Write)

Qt containers (`QString`, `QByteArray`, `QVector`, `QList`, etc.) use implicit sharing.
Two variables can silently share one heap block until one of them is written to. A naive
byte-count shows low usage, yet the program holds many logically distinct copies.

### 2.2 QObject Parent–Child Trees

`QObject` children are deleted by their parent. This means memory is *not* freed at the
`delete` site visible in source code — it is freed inside `QObject::~QObject()`. Leak
checkers that do not understand this pattern report false positives.

### 2.3 Qt's Internal Allocators

Qt uses several internal pools:

| Pool | Purpose |
|------|---------|
| `QObjectPrivate` slab | Small fixed-size allocation for every `QObject`'s d-pointer |
| `QCoreApplication` event pool | Re-uses `QEvent` objects rather than reallocating |
| `QThreadStorage` | Per-thread storage backed by a thread-local slab |
| `QStringPrivate` small-string | Inline 16-byte storage avoids heap for short strings |

These pools absorb allocations that would otherwise appear in `malloc` traces, so
flamegraphs may undercount actual logical memory consumption.

### 2.4 MOC-Generated Metadata

Every class with `Q_OBJECT` stores a static `QMetaObject` and string table in BSS/data
segments. While not heap memory, they contribute to RSS and can surprise profilers that
report total process memory.

---

## 3. Tool Overview

```
  ┌─────────────────────────────────────────────────────────────┐
  │                 Memory Profiling Toolchain                  │
  │                                                             │
  │  Source Code (.cpp)                                         │
  │       │                                                     │
  │       ▼  cmake -DCMAKE_BUILD_TYPE=RelWithDebInfo            │
  │  Binary (with DWARF debug info)                             │
  │       │                                                     │
  │       ├──────────────────────────────────────────────┐      │
  │       │                                              │      │
  │       ▼                                              ▼      │
  │  heaptrack ./myapp          valgrind --tool=massif   │      │
  │       │                    valgrind --tool=memcheck  │      │
  │       │                              │               │      │
  │       ▼                              ▼               │      │
  │  heaptrack.myapp.gz         massif.out.PID           │      │
  │       │                    valgrind-out.xml          │      │
  │       │                              │               │      │
  │       ▼                              ▼               │      │
  │  heaptrack_gui /            ms_print massif.out.PID  │      │
  │  heaptrack_print            (ASCII chart)            │      │
  │       │                              │               │      │
  │       └──────────────┬───────────────┘               │      │
  │                      ▼                               │      │
  │               Analysis Report                        │      │
  └─────────────────────────────────────────────────────────────┘
```

---

## 4. Heaptrack — Heap Allocation Flamegraphs

Heaptrack injects itself via `LD_PRELOAD` (or `heaptrack ./binary`) and intercepts every
`malloc`, `calloc`, `realloc`, and `free`. It records the full call stack at each point
using DWARF unwinding, then compresses the trace into a `.gz` file for offline analysis.

### 4.1 Building for Heaptrack

```cmake
# CMakeLists.txt
cmake_minimum_required(VERSION 3.20)
project(MyQtApp)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets)

add_executable(myapp
    main.cpp
    mainwindow.cpp
    datamodel.cpp
)

target_link_libraries(myapp PRIVATE Qt6::Core Qt6::Widgets)

# RelWithDebInfo keeps optimisations but embeds DWARF line tables
# Heaptrack needs symbols to produce readable flamegraphs
set_target_properties(myapp PROPERTIES
    BUILD_TYPE RelWithDebInfo
)
```

```bash
# Build
cmake -B build -DCMAKE_BUILD_TYPE=RelWithDebInfo
cmake --build build

# Run under heaptrack
heaptrack ./build/myapp

# Or attach to a running process (Linux only)
heaptrack --pid $(pidof myapp)
```

### 4.2 C++ Example — Tracking a Qt Container Leak

```cpp
// datamodel.cpp
#include <QVector>
#include <QString>
#include <QDebug>

// BAD: Appending to a vector that is never cleared.
// Heaptrack will show a monotonically growing allocation from this site.
class DataCache {
public:
    void addRecord(const QString& key, const QByteArray& value) {
        // Each call allocates a heap block for the QByteArray data.
        // If addRecord() is called in a tight loop without ever calling clear(),
        // heaptrack flamegraph shows this line as the hottest allocation site.
        records_.append({key, value});
    }

    void clear() {
        records_.clear();   // Releases all QByteArray heap blocks
    }

private:
    struct Record {
        QString     key;
        QByteArray  value;
    };
    QVector<Record> records_;
};
```

### 4.3 Reading Heaptrack Output (ASCII Approximation)

`heaptrack_print` produces a text summary. The most important section is the allocation
backtrace ranked by total bytes consumed:

```
  PEAK HEAP ALLOCATIONS  (heaptrack_print -p heaptrack.myapp.gz)
  ================================================================

  Total peak heap usage: 42.3 MiB

  Top allocation sites by consumed bytes:
  ─────────────────────────────────────────────────────────────
   #1   18.1 MiB  (42.8%)
        DataCache::addRecord(QString const&, QByteArray const&)
        datamodel.cpp:14
          └─ QByteArray::QByteArray(char const*, int)
          └─ operator new(unsigned long)           [libc malloc]

   #2    9.4 MiB  (22.2%)
        QImage::QImage(int, int, QImage::Format)
        mainwindow.cpp:77
          └─ QImageData::create(QSize, QImage::Format)
          └─ operator new(unsigned long)

   #3    6.0 MiB  (14.2%)
        QString::fromUtf8(char const*, int)
        datamodel.cpp:31
          └─ QStringPrivate::allocate(int)
          └─ operator new(unsigned long)
  ─────────────────────────────────────────────────────────────
```

A flamegraph (rendered in the GUI) looks like:

```
  FLAMEGRAPH — width ∝ bytes allocated
  ════════════════════════════════════════════════════════════════════
  main()
  ████████████████████████████████████████████████████████████████████
    QApplication::exec()
    ████████████████████████████████████████████████████████████████
      MainWindow::onLoadClicked()
      ██████████████████████████████████
        DataCache::addRecord()               ← 42.8 % of heap
        ██████████████████████████
          QByteArray::QByteArray()
          █████████████████████
            malloc()
            █████████████████████

      QImage::QImage()                       ← 22.2 % of heap
      ████████████
        QImageData::create()
        ████████████
          malloc()
          ████████████
  ════════════════════════════════════════════════════════════════════
```

---

## 5. Valgrind Massif — Peak Memory Profiling

Massif snapshots the heap (and optionally the stack) at configurable intervals and writes
a tree of call stacks with byte counts. It is slower than Heaptrack (~10–30× slowdown)
but does not require re-instrumentation: it works on any binary with debug symbols.

### 5.1 Running Massif on a Qt App

```bash
# Suppress Qt's own internal allocations that are not leaks
# so the output focuses on application code
valgrind \
    --tool=massif \
    --pages-as-heap=no \
    --heap=yes \
    --detailed-freq=10 \
    --max-snapshots=200 \
    --time-unit=ms \
    --massif-out-file=massif.out.%p \
    ./build/myapp

# Convert to human-readable ASCII chart
ms_print massif.out.$(pidof myapp) | less
# Or, if the process has exited:
ms_print massif.out.12345
```

### 5.2 C++ Example — Massif-Visible Allocation Pattern

```cpp
// imageprocessor.cpp
#include <QImage>
#include <QVector>
#include <QString>

// Massif will show the peak caused by holding all images simultaneously.
class ImageProcessor {
public:
    // PROBLEM: loads all images into memory before processing
    void processAll(const QStringList& paths) {
        QVector<QImage> images;
        images.reserve(paths.size());

        for (const QString& path : paths) {
            // Each QImage allocation is visible in Massif snapshots.
            // Peak occurs just before the loop ends.
            images.append(QImage(path));
        }

        for (QImage& img : images) {
            applyFilter(img);   // Process in-place
        }
        // images destroyed here — heap drops back to baseline
    }

    // BETTER: process one image at a time — flat heap profile
    void processStreaming(const QStringList& paths) {
        for (const QString& path : paths) {
            QImage img(path);       // Allocate
            applyFilter(img);       // Process
        }                           // Free — peak stays constant
    }

private:
    void applyFilter(QImage& img) {
        // ... image manipulation ...
        Q_UNUSED(img)
    }
};
```

### 5.3 Reading Massif ASCII Output

`ms_print` renders a timeline of heap usage:

```
  Massif heap timeline (ms_print massif.out.12345)
  ══════════════════════════════════════════════════════════════════

       MB
  38.50^                                         #
       │                                        ##
       │                                       ###
       │                                      ####
  25.67│                          @          #####
       │                         @@@        ######
       │                  :     @@@@@      #######
       │                  ::   @@@@@@@@   ########
  12.83│          ,       ::  @@@@@@@@@@ #########
       │          ,,    , :: @@@@@@@@@@@ #########
       │       , ,,,,,,,::::@@@@@@@@@@@@##########
       │      ,,,,,,,,,,,:::@@@@@@@@@@@@##########
   0.00└──────────────────────────────────────────── time (ms)
        0     200    400    600    800   1000   1200

  Legend:  # = heap (total)
           @ = heap (useful)
           , = heap (extra — allocator overhead)
           : = stack

  Detailed snapshot #47 (peak at t=812 ms, 38.50 MB)
  ─────────────────────────────────────────────────
  100.0%  38.50 MB  (root)
   ├ 58.4%  22.48 MB  ImageProcessor::processAll()
   │   └ imageprocessor.cpp:14  QVector::append()
   │       └ QImage::QImage(QString const&)
   │           └ QImageData::create() → malloc
   └ 41.6%  16.02 MB  Qt internals (fonts, styles)
```

---

## 6. Valgrind Memcheck — Leak Detection

Memcheck instruments every memory access at the byte level. It maintains a shadow memory
map that tracks the *validity* and *addressability* of each byte. When the program exits,
it reports blocks that were allocated but never freed, grouped into:

| Category | Meaning |
|----------|---------|
| **Definitely lost** | No pointer to block exists — genuine leak |
| **Indirectly lost** | Reachable only through another lost block |
| **Possibly lost** | Pointer exists but points into the middle of a block |
| **Still reachable** | Pointer exists at exit — often static/global storage |

### 6.1 Suppression File for Qt

Qt itself performs allocations at startup that are intentionally never freed (static
globals, font caches, plugin registries). Without suppressions, Memcheck output is
drowned in Qt-internal noise. Always use a suppression file:

```
# qt_suppressions.supp
# Suppress Qt's intentional static allocations

{
   qt_internal_font_db
   Memcheck:Leak
   match-leak-kinds: reachable
   fun:malloc
   ...
   fun:QFontDatabase*
}

{
   qt_meta_string_table
   Memcheck:Leak
   match-leak-kinds: reachable
   fun:operator new*
   fun:*QMetaObject*
}

{
   qt_qobject_private_pool
   Memcheck:Leak
   match-leak-kinds: reachable
   fun:malloc
   fun:*QObjectPrivate*
}
```

```bash
valgrind \
    --tool=memcheck \
    --leak-check=full \
    --show-leak-kinds=definite,indirect \
    --track-origins=yes \
    --suppressions=qt_suppressions.supp \
    --xml=yes \
    --xml-file=memcheck_out.xml \
    ./build/myapp

# Parse human-readable output
valgrind \
    --tool=memcheck \
    --leak-check=full \
    --suppressions=qt_suppressions.supp \
    ./build/myapp 2>&1 | tee memcheck.txt
```

### 6.2 C++ Example — Common Qt Leak Patterns

```cpp
// leaky_widget.cpp
#include <QWidget>
#include <QLabel>
#include <QTimer>
#include <QNetworkAccessManager>
#include <memory>

// ─── PATTERN 1: Missing QObject parent ───────────────────────────────────────
// Memcheck reports: "definitely lost 56 bytes in 1 block"
void createOrphanWidget() {
    // No parent → not managed by Qt's ownership tree → must be deleted manually
    QLabel* label = new QLabel("Orphan");
    label->show();
    // label is never deleted — genuine leak
}

// FIX: either pass a parent or use std::unique_ptr with a custom deleter
void createParentedWidget(QWidget* parent) {
    QLabel* label = new QLabel("Safe", parent);   // parent deletes it
    label->show();
    // OR:
    auto owned = std::unique_ptr<QLabel>(new QLabel("Also safe"));
    owned->show();
    // owned is freed when it leaves scope (calls deleteLater equivalent)
}

// ─── PATTERN 2: QTimer single-shot with dangling context ─────────────────────
// Memcheck: "possibly lost" if the receiver is destroyed before timer fires
class Controller : public QObject {
    Q_OBJECT
public:
    explicit Controller(QObject* parent = nullptr) : QObject(parent) {}

    void scheduleUpdate() {
        // BAD: lambda captures `this` but Controller may be deleted before
        // the 5-second timer fires
        QTimer::singleShot(5000, [this]() {
            doUpdate();   // Use-after-free if *this is gone
        });
    }

    // FIX: pass `this` as context so Qt cancels the timer on destruction
    void scheduleUpdateSafe() {
        QTimer::singleShot(5000, this, [this]() {
            doUpdate();   // Only called if `this` is still alive
        });
    }

private slots:
    void doUpdate() { /* ... */ }
};

// ─── PATTERN 3: QNetworkAccessManager not deleted ────────────────────────────
// Each QNAM holds a thread pool and SSL context — expensive leak
class ApiClient : public QObject {
    Q_OBJECT
public:
    // BAD: manager_ created with no parent, destroyed only if ApiClient
    // is explicitly deleted (which callers often forget for singletons)
    ApiClient() {
        manager_ = new QNetworkAccessManager();   // No parent
    }

    // FIX 1: Pass `this` as parent so it is freed with ApiClient
    ApiClient_v2() {
        manager_ = new QNetworkAccessManager(this);
    }

    // FIX 2: Use a value member — automatic RAII destruction
private:
    QNetworkAccessManager* manager_;
    // Better:
    // QNetworkAccessManager  manager_{this};  // member with parent
};
```

### 6.3 Interpreting Memcheck Output

```
  Valgrind Memcheck Output (annotated)
  ══════════════════════════════════════════════════════════════════

  ==12345== HEAP SUMMARY:
  ==12345==   in use at exit: 1,832 bytes in 7 blocks
  ==12345==   total heap usage: 48,291 allocs, 48,284 frees, 9.42 MB
  ==12345==
  ==12345== LEAK SUMMARY:
  ==12345==    definitely lost: 56 bytes in 1 blocks        ← REAL LEAK
  ==12345==    indirectly lost: 112 bytes in 3 blocks       ← owned by leak above
  ==12345==      possibly lost: 0 bytes in 0 blocks
  ==12345==    still reachable: 1,664 bytes in 3 blocks     ← Qt statics, OK
  ==12345==         suppressed: 0 bytes in 0 blocks
  ==12345==
  ==12345== 56 bytes in 1 blocks are DEFINITELY LOST in loss record 1 of 4
  ==12345==    at 0x4C2FB0F: operator new(unsigned long) (vg_replace_malloc.c:344)
  ==12345==    by 0x10D4C3: createOrphanWidget()            ← leaky_widget.cpp:9
  ==12345==    by 0x10E1A0: main                            ← main.cpp:45
  ==12345==
  ══════════════════════════════════════════════════════════════════

  Interpretation:
  ┌────────────────────────────────────────────────────────────┐
  │  "definitely lost 56 bytes" at createOrphanWidget():9      │
  │                                                            │
  │  → QLabel (sizeof ≈ 56) allocated with `new QLabel()`      │
  │  → No parent assigned, never explicitly deleted            │
  │  → Fix: QLabel* label = new QLabel("text", parentPtr);     │
  └────────────────────────────────────────────────────────────┘
```

---

## 7. Qt's Internal Pool Allocators

Understanding Qt's internal allocators prevents misinterpreting profiler output.

### 7.1 QObjectPrivate Slab

Every `QObject` subclass stores its private data (`d_ptr`) in a `QObjectPrivate` struct
allocated via `new`. Qt does **not** pool these by default — each allocation is a normal
`malloc`. Heaptrack will therefore show many small allocations originating from
`QObject::QObject()` constructors.

```cpp
// Demonstrating QObjectPrivate allocation visibility in profilers
#include <QObject>
#include <QDebug>
#include <vector>

class HeavyWidget : public QObject {
    Q_OBJECT
public:
    explicit HeavyWidget(QObject* parent = nullptr)
        : QObject(parent)
        , payload_(4096, 0x00)   // 4 KiB payload per object
    {}

private:
    QByteArray payload_;
};

// In main() or a benchmark:
void demonstrateAllocationPattern() {
    // Heaptrack will show:
    //   N × (sizeof(HeavyWidget) + sizeof(QObjectPrivate) + 4096)
    // all attributed to this loop's call stack.
    std::vector<HeavyWidget*> widgets;
    for (int i = 0; i < 1000; ++i) {
        widgets.push_back(new HeavyWidget());
    }

    // All freed here — Heaptrack shows no "still allocated" after this scope
    for (auto* w : widgets) delete w;
}
```

### 7.2 QString Small-String Optimisation

`QString` uses an inline 15-character (UTF-16) buffer for short strings. Strings up to
7 characters do **not** appear in `malloc` traces. This can make profilers appear to
undercount string memory:

```cpp
// small_string_demo.cpp
#include <QString>
#include <QDebug>

void stringSSODemo() {
    // These strings fit in QString's inline buffer → ZERO heap allocations
    // They will NOT appear in heaptrack or massif output
    QString s1 = "Hello";       // 5 chars — inline
    QString s2 = "Qt Rocks!";   // 9 chars — inline (threshold ≈ 7 UTF-16 units)

    // This exceeds the inline threshold → heap allocation
    // WILL appear in heaptrack output
    QString s3 = "This is a longer string that exceeds the SSO buffer limit";

    qDebug() << "s1 capacity:" << s1.capacity()   // Reports inline capacity
             << "s3 capacity:" << s3.capacity();   // Reports heap capacity
}
```

### 7.3 QEvent Pool

Qt's event loop recycles `QEvent` subclasses through an internal free list to avoid
hammering `malloc` during high-frequency painting or input events. Memcheck's `--freelist`
reports may show events as "freed but not returned to OS" — this is normal and expected.

```cpp
// event_pool_demo.cpp — observing Qt's event recycling
#include <QCoreApplication>
#include <QEvent>
#include <QObject>

class EventSink : public QObject {
    Q_OBJECT
protected:
    bool event(QEvent* e) override {
        // QEvent* e points into Qt's internal pool.
        // Do NOT store e beyond this call — the pool reclaims it.
        // Storing it is a use-after-free that Memcheck will flag.

        // BAD:
        // lastEvent_ = e;  // Dangling pointer after event() returns

        // GOOD: copy the data you need
        if (e->type() == QEvent::MouseMove) {
            lastType_ = e->type();
        }
        return QObject::event(e);
    }

private:
    QEvent::Type lastType_ = QEvent::None;
    // QEvent* lastEvent_;  // Never do this
};
```

### 7.4 QVector / QList Growth Strategy

Qt containers grow geometrically (capacity doubles on overflow). Massif charts may show
staircase growth patterns rather than linear ones:

```cpp
// container_growth_demo.cpp
#include <QVector>
#include <QDebug>

void demonstrateGeometricGrowth() {
    QVector<int> v;

    // Massif will show a staircase: allocations at size 1, 2, 4, 8, 16, ...
    // Each step is a realloc (old block freed, new larger block allocated)
    for (int i = 0; i < 1024; ++i) {
        v.append(i);
        // Uncomment to see capacity jumps:
        // qDebug() << "size:" << v.size() << "capacity:" << v.capacity();
    }

    // FIX: reserve upfront eliminates reallocs visible in profiler
    QVector<int> v2;
    v2.reserve(1024);
    for (int i = 0; i < 1024; ++i) {
        v2.append(i);   // No realloc — Massif shows single flat allocation
    }
}
```

---

## 8. Practical C++ Examples

### 8.1 Full Worked Example — Model/View with Profiling Annotations

```cpp
// profiled_model.cpp
// A QAbstractListModel that is instrumented to be friendly to
// Heaptrack / Massif / Memcheck analysis.

#include <QAbstractListModel>
#include <QVector>
#include <QString>
#include <QVariant>

struct Record {
    QString name;       // SSO for short names (no heap), heap for long
    QByteArray blob;    // Always heap if non-empty
};

class ProfiledModel : public QAbstractListModel {
    Q_OBJECT
public:
    explicit ProfiledModel(QObject* parent = nullptr)
        : QAbstractListModel(parent)
    {
        // Reserve upfront → single allocation visible in profilers,
        // not a growing staircase
        data_.reserve(10000);
    }

    // Heaptrack will attribute QByteArray heap allocations here
    void loadData(const QVector<QPair<QString, QByteArray>>& src) {
        beginResetModel();
        data_.clear();
        for (const auto& [name, blob] : src) {
            // Implicit sharing: if caller holds a reference to `blob`,
            // no additional heap allocation occurs here (ref-count bump only)
            data_.append({name, blob});
        }
        endResetModel();
    }

    int rowCount(const QModelIndex& parent = {}) const override {
        return parent.isValid() ? 0 : data_.size();
    }

    QVariant data(const QModelIndex& index, int role) const override {
        if (!index.isValid() || index.row() >= data_.size())
            return {};

        if (role == Qt::DisplayRole)
            // QString::arg() may allocate — visible in heaptrack if called
            // in a tight paint loop
            return data_[index.row()].name;

        if (role == Qt::UserRole)
            // Returns a QByteArray by value → implicit share (no heap copy)
            return QVariant::fromValue(data_[index.row()].blob);

        return {};
    }

private:
    QVector<Record> data_;
};
```

### 8.2 RAII Wrapper to Track Allocations at Test Time

```cpp
// allocation_tracker.h
// Wraps a section of code to count heap bytes via /proc/self/status
// (Linux only). Use in unit tests to assert memory behaviour.
#pragma once
#include <cstdint>
#include <fstream>
#include <string>

struct AllocationSnapshot {
    std::int64_t vmRSS  = 0;   // Resident Set Size in kB
    std::int64_t vmVMS  = 0;   // Virtual Memory Size in kB
};

inline AllocationSnapshot readProcMemory() {
    AllocationSnapshot snap;
    std::ifstream f("/proc/self/status");
    std::string line;
    while (std::getline(f, line)) {
        if (line.rfind("VmRSS:", 0) == 0)
            snap.vmRSS = std::stoll(line.substr(6));
        else if (line.rfind("VmSize:", 0) == 0)
            snap.vmVMS = std::stoll(line.substr(7));
    }
    return snap;
}

class AllocationTracker {
public:
    AllocationTracker() : before_(readProcMemory()) {}

    std::int64_t deltaRSS() const {
        return readProcMemory().vmRSS - before_.vmRSS;
    }

private:
    AllocationSnapshot before_;
};

// Usage in a Qt test:
//
//   void MyTest::testModelLoad() {
//       AllocationTracker tracker;
//       model.loadData(largeDataset);
//       auto deltaKiB = tracker.deltaRSS();
//       QVERIFY2(deltaKiB < 50000,   // Must not exceed 50 MiB growth
//           qPrintable(QString("RSS grew by %1 KiB").arg(deltaKiB)));
//   }
```

### 8.3 Suppression Generator Helper

```cpp
// gen_suppressions.cpp
// Run under Valgrind with --gen-suppressions=all to auto-generate
// suppression entries for Qt's known static allocations.

#include <QApplication>
#include <QLabel>
#include <QFontDatabase>
#include <QNetworkAccessManager>

int main(int argc, char* argv[]) {
    QApplication app(argc, argv);

    // Force Qt to initialise all subsystems whose static allocations
    // we want to suppress. Run once under:
    //   valgrind --leak-check=full --gen-suppressions=all ./gen_suppressions
    // Then collect the printed suppression blocks into qt_suppressions.supp

    QFontDatabase::families();              // Font cache
    QLabel label("Suppression trigger");    // Widget subsystem
    QNetworkAccessManager mgr;              // SSL / curl context

    return 0;   // At exit, Valgrind prints suppressions for all leaks found
}
```

---

## 9. Interpreting Results

### 9.1 Decision Tree

```
  START: Profiler found a memory issue
  ════════════════════════════════════════════════════════════
          │
          ▼
  Is it "definitely lost" in Memcheck?
  ├── YES → Genuine leak. Find the new/malloc with no matching delete.
  │         Common Qt causes:
  │           • new QObject() with no parent, never deleted
  │           • QPixmap* stored in a plain pointer, no owner
  │           • Circular QObject parent chains (rare but possible)
  │
  └── NO
          │
          ▼
  Is it "still reachable" with Qt frames in the stack?
  ├── YES → Likely Qt static storage. Add to suppressions file.
  │         Verify by running with --show-leak-kinds=reachable
  │         and checking if the stack shows QFont*, QMeta*, QPlugin*
  │
  └── NO
          │
          ▼
  Is it a growing heap profile in Massif/Heaptrack?
  ├── YES → Accumulation pattern. Look for:
  │           • Caches with no eviction policy
  │           • QVector/QList appended in a loop, never cleared
  │           • QObject children accumulating under a long-lived parent
  │
  └── NO
          │
          ▼
  High peak but not growing?
  └── YES → Simultaneous allocation spike. Look for:
              • Loading all data before processing (batch vs stream)
              • QImage or QPixmap copies held in scope too long
              • Detached implicit-sharing copies (modifying shared strings)
  ════════════════════════════════════════════════════════════
```

### 9.2 Common Patterns and Fixes

```
  ┌──────────────────────────────────────────────────────────────┐
  │  PATTERN            PROFILER SIGNAL         FIX              │
  ├──────────────────────────────────────────────────────────────┤
  │  Orphan QObject     Memcheck: definitely    Pass parent or   │
  │  (no parent,        lost N bytes at         use unique_ptr   │
  │   no delete)        new QWidget()                            │
  ├──────────────────────────────────────────────────────────────┤
  │  Growing cache      Heaptrack: monotonic    Add LRU eviction │
  │  no eviction        increase at insert()    or max-size cap  │
  ├──────────────────────────────────────────────────────────────┤
  │  QVector realloc    Massif: staircase        reserve()       │
  │  in loop            pattern                  before loop     │
  ├──────────────────────────────────────────────────────────────┤
  │  Detached COW       Heaptrack: unexpected    Pass const ref  │
  │  string copies      allocations at           instead of      │
  │                     QString copy ctor        value copy      │
  ├──────────────────────────────────────────────────────────────┤
  │  Batch image load   Massif: sharp peak       Process one     │
  │  (all in memory     then drop                image at a time │
  │   simultaneously)                            (streaming)     │
  ├──────────────────────────────────────────────────────────────┤
  │  QTimer lambda      Memcheck: possibly       Pass context    │
  │  use-after-free     lost / invalid read      object to       │
  │                     in timer callback        singleShot()    │
  └──────────────────────────────────────────────────────────────┘
```

---

## 10. Summary

Memory profiling a Qt application requires combining multiple tools because no single
tool covers all failure modes. Heaptrack is the best starting point: it is low-overhead,
produces flamegraphs that immediately reveal the hottest allocation call stacks, and works
on Release builds without special compilation flags (though `RelWithDebInfo` produces far
more readable output). Use it to find growing caches, missing `reserve()` calls, and
unintentional implicit-sharing detachments.

Valgrind Massif complements Heaptrack by providing a timeline view of heap consumption.
Its snapshots make it easy to identify the moment of peak usage and pinpoint the code path
responsible. The staircase pattern of container growth and the sharp peak-and-drop of
batch processing are both immediately visible in `ms_print` output. The major downside is
its 10–30× execution slowdown, which makes it impractical for long-running GUI sessions —
restrict it to targeted reproducible scenarios.

Valgrind Memcheck is the authoritative tool for correctness: it finds leaked blocks,
use-after-free bugs, and uninitialized reads. In Qt applications, always pair it with a
suppression file that silences Qt's intentional static allocations (font databases, plugin
registries, MOC metadata). Without suppressions, the signal-to-noise ratio makes Memcheck
output nearly unusable. Focus on `definitely lost` and `indirectly lost` categories and
treat `still reachable` as informational unless it grows between runs.

Understanding Qt's internal allocators — QObjectPrivate d-pointer allocations, QString's
small-string optimisation, the QEvent recycling pool, and the geometric growth of Qt
containers — prevents misinterpreting profiler output as leaks when the memory is either
already reachable or is intentionally pooled. The most productive workflow is to run
Heaptrack first to locate hot allocation sites, use the RAII `AllocationTracker` pattern
in unit tests to assert that individual operations stay within memory budgets, and reserve
Valgrind for finding correctness bugs rather than performance issues.

The key Qt-specific rules to keep in mind are: always assign a parent to heap-allocated
`QObject` subclasses or manage them with `std::unique_ptr`; pass `this` as the context
argument to `QTimer::singleShot` lambda overloads to prevent use-after-free; call
`reserve()` before appending to Qt containers in loops; and avoid storing raw
`QEvent*` pointers beyond the `event()` virtual function, as Qt pools those objects
internally and reclaims them the moment your override returns.

---

*Document generated for Qt 6.x on Linux. Tool versions: Heaptrack 1.4+, Valgrind 3.20+.*