# 70. Sanitisers & Static Analysis with Qt

**Runtime Sanitisers (ASan / UBSan / TSan)** each get their own section with CMake build options, concrete C++ examples showing the bug being detected, annotated tool output, and Qt-specific usage notes (e.g. suppression files for Qt internals, why TSan and ASan are mutually exclusive builds).

**clang-tidy** covers generating `compile_commands.json`, a ready-to-use `.clang-tidy` config, and C++ examples of warnings it catches — including Qt-relevant ones like `bugprone-use-after-move` and the `Clazy` plugin for deeper Qt checks (`reserve-candidates`, `connect-3arg-lambda`, `qstring-arg`).

**qmllint** shows CMake integration, a `.qmllint.ini` config, an annotated QML file with common issues, and how to read the diagnostic output.

**qmlformat** covers in-place formatting, a CI check-only script, and a pre-commit hook that auto-formats and re-stages QML files.

**The CI section** provides a full GitHub Actions `quality.yml` with three parallel jobs and an ASCII pipeline diagram showing the pass/block-PR flow.

The document closes with a **summary table** comparing all five tool layers by type, what each catches, runtime overhead, and key constraints.


> Building with ASan/UBSan/TSan, integrating clang-tidy Qt checks,
> qmllint for QML type errors, and qmlformat enforcement in CI.

---

## Table of Contents

1. [Introduction](#introduction)
2. [Address Sanitiser (ASan)](#address-sanitiser-asan)
3. [Undefined Behaviour Sanitiser (UBSan)](#undefined-behaviour-sanitiser-ubsan)
4. [Thread Sanitiser (TSan)](#thread-sanitiser-tsan)
5. [clang-tidy with Qt Checks](#clang-tidy-with-qt-checks)
6. [qmllint — QML Type Error Detection](#qmllint--qml-type-error-detection)
7. [qmlformat — QML Style Enforcement in CI](#qmlformat--qml-style-enforcement-in-ci)
8. [Putting It All Together: CI Pipeline](#putting-it-all-together-ci-pipeline)
9. [Summary](#summary)

---

## Introduction

Modern Qt applications benefit enormously from a layered quality-assurance
strategy that combines *runtime* error detectors (sanitisers) with *static*
analysis tools. Together they catch:

- Memory corruption and leaks (ASan)
- Undefined behaviour — integer overflow, null dereference, type violations (UBSan)
- Data races and lock-order inversions in multi-threaded Qt code (TSan)
- Qt-specific anti-patterns and API misuse (clang-tidy Qt checks)
- QML type errors and missing property bindings (qmllint)
- Inconsistent QML formatting in the source tree (qmlformat)

The diagram below shows how these tools fit into the development and CI workflow:

```
 Developer Workstation                  CI Server
 ========================               ==========================
  +------------------+                  +----------------------+
  |  Write C++/QML   |                  |  cmake --build       |
  |  source code     |                  |  (with -fsanitize=)  |
  +--------+---------+                  +----------+-----------+
           |                                       |
           v                                       v
  +------------------+     push/PR      +----------------------+
  |  Local build     +----------------->|  clang-tidy scan     |
  |  + run tests     |                  |  qmllint scan        |
  |  (ASan/UBSan)    |                  |  qmlformat --check   |
  +------------------+                  +----------+-----------+
                                                   |
                                         pass / fail report
                                                   |
                                         +--------------------+
                                         |  Merge or Block PR |
                                         +--------------------+
```

All tools are available in Qt's standard toolchain or via LLVM/Clang and
require no third-party libraries.

---

## Address Sanitiser (ASan)

### What It Detects

ASan instruments the binary at compile time to detect:

- Heap buffer overflows and underflows
- Stack buffer overflows
- Use-after-free (dangling pointer reads/writes)
- Use-after-return and use-after-scope
- Double-free and invalid-free

### Enabling ASan in a Qt CMake Project

```cmake
# CMakeLists.txt

cmake_minimum_required(VERSION 3.21)
project(MyQtApp LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets)

add_executable(myapp
    main.cpp
    mainwindow.cpp
)

target_link_libraries(myapp PRIVATE Qt6::Core Qt6::Widgets)

# ── ASan / UBSan build option ──────────────────────────────────────────────
option(ENABLE_SANITIZERS "Build with ASan + UBSan" OFF)

if(ENABLE_SANITIZERS)
    if(NOT MSVC)
        target_compile_options(myapp PRIVATE
            -fsanitize=address,undefined
            -fno-omit-frame-pointer   # readable stack traces
            -g                        # debug symbols
            -O1                       # minimal optimisation for symbol accuracy
        )
        target_link_options(myapp PRIVATE
            -fsanitize=address,undefined
        )
    endif()
endif()
```

Build and run:

```bash
cmake -B build -DENABLE_SANITIZERS=ON
cmake --build build
./build/myapp
```

### Example: Triggering and Fixing an ASan Error

```cpp
// bad_memory.cpp  — intentional heap-use-after-free
#include <QDebug>
#include <QObject>

void demonstrateUseAfterFree()
{
    // Allocate a QObject on the heap
    QObject *obj = new QObject();
    obj->setObjectName("Temporary");

    // Delete the object
    delete obj;

    // BUG: access after deletion — ASan will catch this
    // qDebug() << obj->objectName();   // <-- uncommenting triggers ASan

    // CORRECT: set pointer to nullptr after deletion
    obj = nullptr;
}

// ──────────────────────────────────────────────────────────────────────────
// safe_memory.cpp  — RAII via Qt parent-child ownership
#include <QObject>
#include <QScopedPointer>

void safeOwnership()
{
    // Option A: parent-child tree — child deleted with parent
    QObject parent;
    QObject *child = new QObject(&parent);  // parent owns child
    child->setObjectName("ManagedChild");
    // 'child' is deleted automatically when 'parent' goes out of scope

    // Option B: QScopedPointer for single ownership without parent
    QScopedPointer<QObject> scoped(new QObject());
    scoped->setObjectName("ScopedObject");
    // deleted automatically at end of scope
}
```

### ASan Output (Annotated)

```
==12345==ERROR: AddressSanitizer: heap-use-after-free on address 0x602000000050
READ of size 8 at 0x602000000050 thread T0
    #0 0x... in demonstrateUseAfterFree bad_memory.cpp:13
    #1 0x... in main main.cpp:7
0x602000000050 is located 0 bytes inside of 32-byte region [0x602000000050,0x602000000070)
freed by thread T0 here:
    #0 0x... in operator delete(void*)
    #1 0x... in demonstrateUseAfterFree bad_memory.cpp:10
```

### Qt-Specific ASan Notes

Qt's internal allocator can produce false positives for the global
`QCoreApplication` object. Suppress them with a suppression file:

```bash
# asan_suppressions.txt
leak:QCoreApplicationPrivate
leak:QFontDatabase

# Run with:
ASAN_OPTIONS=suppressions=asan_suppressions.txt ./myapp
```

---

## Undefined Behaviour Sanitiser (UBSan)

### What It Detects

UBSan catches C++ constructs whose behaviour is undefined by the standard:

- Signed integer overflow
- Null pointer dereference
- Misaligned memory access
- Invalid downcasts (`static_cast` to wrong derived type)
- Shift operations beyond bit-width
- Returning from a non-void function without a value

### Enabling UBSan Standalone

```cmake
# Add to CMakeLists.txt target options
target_compile_options(myapp PRIVATE -fsanitize=undefined -fno-omit-frame-pointer)
target_link_options(myapp PRIVATE    -fsanitize=undefined)
```

### Example: Integer Overflow and Invalid Cast

```cpp
// ubsan_examples.cpp
#include <QObject>
#include <QDebug>
#include <limits>

// ── 1. Signed integer overflow ─────────────────────────────────────────────
void integerOverflowDemo()
{
    int maxVal = std::numeric_limits<int>::max();

    // BUG: signed overflow is undefined behaviour
    // int overflow = maxVal + 1;  // UBSan: signed integer overflow

    // CORRECT: use explicit wider type or check before arithmetic
    long long safe = static_cast<long long>(maxVal) + 1;
    qDebug() << "Safe result:" << safe;
}

// ── 2. Invalid downcast ────────────────────────────────────────────────────
class Base : public QObject {
    Q_OBJECT
public:
    explicit Base(QObject *parent = nullptr) : QObject(parent) {}
    virtual ~Base() = default;
};

class Derived : public Base {
    Q_OBJECT
public:
    explicit Derived(QObject *parent = nullptr) : Base(parent) {}
    void derivedMethod() { qDebug() << "Derived method called"; }
};

void invalidCastDemo()
{
    Base *base = new Base();  // actual type is Base, not Derived

    // BUG: static_cast to wrong derived type — UBSan catches this
    // Derived *d = static_cast<Derived *>(base);
    // d->derivedMethod();  // undefined behaviour

    // CORRECT: use qobject_cast, which returns nullptr on failure
    Derived *d = qobject_cast<Derived *>(base);
    if (d) {
        d->derivedMethod();
    } else {
        qDebug() << "Cast failed safely — object is not a Derived";
    }

    delete base;
}
```

### Controlling UBSan Verbosity

```bash
# Print a stack trace on every UBSan report
UBSAN_OPTIONS=print_stacktrace=1 ./myapp

# Halt immediately on the first error (useful in CI)
UBSAN_OPTIONS=halt_on_error=1 ./myapp

# Combine with ASan
ASAN_OPTIONS=halt_on_error=1 UBSAN_OPTIONS=halt_on_error=1 ./myapp
```

---

## Thread Sanitiser (TSan)

### What It Detects

TSan instruments the binary to intercept all memory accesses and
synchronisation primitives, reporting:

- Data races (concurrent read/write or write/write without a lock)
- Lock-order inversions (deadlock potential)
- Use of unlocked mutexes
- Thread leaks (threads not joined or detached)

> **Important:** TSan cannot be combined with ASan in the same binary.
> Use separate build configurations.

### Enabling TSan

```cmake
# CMakeLists.txt — TSan configuration
option(ENABLE_TSAN "Build with ThreadSanitiser" OFF)

if(ENABLE_TSAN)
    if(NOT MSVC)
        target_compile_options(myapp PRIVATE -fsanitize=thread -fno-omit-frame-pointer -g)
        target_link_options(myapp PRIVATE    -fsanitize=thread)
    endif()
endif()
```

### Example: Data Race in a Qt Worker Thread

```cpp
// worker.h
#pragma once
#include <QObject>
#include <QThread>
#include <QMutex>

class SharedCounter : public QObject
{
    Q_OBJECT
public:
    // ── UNSAFE version (data race) ─────────────────────────────────────────
    void incrementUnsafe()
    {
        ++m_count;  // TSan: data race if called from multiple threads
    }

    // ── SAFE version using QMutex ─────────────────────────────────────────
    void incrementSafe()
    {
        QMutexLocker locker(&m_mutex);
        ++m_count;
    }

    // ── SAFE version using Qt atomic ──────────────────────────────────────
    void incrementAtomic()
    {
        m_atomicCount.fetchAndAddRelaxed(1);
    }

    int count() const
    {
        QMutexLocker locker(&m_mutex);
        return m_count;
    }

private:
    int           m_count      = 0;
    mutable QMutex m_mutex;
    QAtomicInt    m_atomicCount{0};
};

// ──────────────────────────────────────────────────────────────────────────
// usage.cpp — spawning Qt threads and accessing shared state
#include <QCoreApplication>
#include <QThread>
#include <QDebug>
#include "worker.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    SharedCounter counter;

    // Launch two threads both incrementing the same counter
    QThread *t1 = QThread::create([&counter]() {
        for (int i = 0; i < 10000; ++i)
            counter.incrementSafe();  // swap to incrementUnsafe() to see TSan report
    });

    QThread *t2 = QThread::create([&counter]() {
        for (int i = 0; i < 10000; ++i)
            counter.incrementSafe();
    });

    t1->start();
    t2->start();
    t1->wait();
    t2->wait();

    qDebug() << "Final count:" << counter.count();  // should be 20000

    delete t1;
    delete t2;
    return 0;
}
```

### TSan with Qt Signals & Slots Across Threads

```cpp
// cross_thread_signal.cpp
#include <QObject>
#include <QThread>

class Producer : public QObject
{
    Q_OBJECT
signals:
    void dataReady(int value);

public slots:
    void produce()
    {
        for (int i = 0; i < 5; ++i)
            emit dataReady(i);  // Qt auto-detects cross-thread; uses QueuedConnection
    }
};

class Consumer : public QObject
{
    Q_OBJECT
public slots:
    void consume(int value)
    {
        // This slot runs in Consumer's thread — no race condition
        qDebug() << "Consumed:" << value << "in thread" << QThread::currentThread();
    }
};

// main.cpp excerpt
Producer producer;
Consumer consumer;
QThread  workerThread;

consumer.moveToThread(&workerThread);
workerThread.start();

// Qt::QueuedConnection is chosen automatically because receiver is in another thread
QObject::connect(&producer, &Producer::dataReady,
                 &consumer,  &Consumer::consume);

producer.produce();
```

### TSan Suppression File

```bash
# tsan_suppressions.txt — suppress known Qt internal races
race:QObjectPrivate::*
race:QCoreApplication::*

# Run with:
TSAN_OPTIONS=suppressions=tsan_suppressions.txt ./myapp
```

---

## clang-tidy with Qt Checks

### Overview

`clang-tidy` is a clang-based linter that enforces C++ best practices and
Qt-specific idioms. It reads a `compile_commands.json` database generated
by CMake and analyses each translation unit.

```
 Source files (.cpp / .h)
        |
        v
  compile_commands.json  <──  cmake -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
        |
        v
    clang-tidy
        |
   +----+----+----+----+----+
   |    |    |    |    |    |
 bugprone  cppcoreguidelines
        modernize   performance
              readability
                   Qt checks (via qt-*)
```

### CMake Setup for compile_commands.json

```cmake
# CMakeLists.txt
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)  # generates compile_commands.json in build dir

# Optional: run clang-tidy as part of the build
find_program(CLANG_TIDY_EXE NAMES clang-tidy clang-tidy-17 clang-tidy-18)
if(CLANG_TIDY_EXE)
    set(CMAKE_CXX_CLANG_TIDY
        ${CLANG_TIDY_EXE}
        --config-file=${CMAKE_SOURCE_DIR}/.clang-tidy
        --warnings-as-errors=*
    )
endif()
```

### .clang-tidy Configuration File

```yaml
# .clang-tidy  (place at repository root)
---
Checks: >
  bugprone-*,
  cppcoreguidelines-*,
  modernize-*,
  performance-*,
  readability-*,
  -modernize-use-trailing-return-type,
  -cppcoreguidelines-avoid-magic-numbers,
  clang-analyzer-*

# Qt-specific checks (available via qt-creatorplugin or qt clazy checks)
# See 'clazy' section below for deeper Qt analysis

WarningsAsErrors: ''
HeaderFilterRegex: '.*'
FormatStyle: file

CheckOptions:
  - key: readability-identifier-naming.ClassCase
    value: CamelCase
  - key: readability-identifier-naming.MemberPrefix
    value: 'm_'
  - key: readability-identifier-naming.ParameterCase
    value: camelCase
```

### Example: Qt-Relevant clang-tidy Warnings

```cpp
// clang_tidy_examples.cpp
#include <QObject>
#include <QString>
#include <QVector>
#include <QDebug>
#include <memory>

// ── 1. modernize-use-nullptr ───────────────────────────────────────────────
void nullptrExample()
{
    // clang-tidy: modernize-use-nullptr
    // QObject *obj = 0;       // WARN: use nullptr
    // QObject *obj = NULL;    // WARN: use nullptr
    QObject *obj = nullptr;    // CORRECT
    Q_UNUSED(obj)
}

// ── 2. performance-unnecessary-copy-initialization ────────────────────────
void avoidCopies(const QVector<int> &data)
{
    // clang-tidy: performance-unnecessary-copy-initialization
    // QVector<int> copy = data;   // WARN if 'copy' is never modified
    const QVector<int> &ref = data; // CORRECT: const reference
    qDebug() << ref.size();
}

// ── 3. bugprone-use-after-move ─────────────────────────────────────────────
void moveExample()
{
    QString source = "Hello, Qt";
    QString dest   = std::move(source);

    // clang-tidy: bugprone-use-after-move
    // qDebug() << source;  // WARN: 'source' used after move
    qDebug() << dest;       // CORRECT
}

// ── 4. cppcoreguidelines-owning-memory ────────────────────────────────────
class MyWidget : public QObject
{
    Q_OBJECT
public:
    explicit MyWidget(QObject *parent = nullptr) : QObject(parent)
    {
        // CORRECT: Qt parent takes ownership — clang-tidy understands Qt's
        // ownership model when using gsl::owner annotations or parent args
        m_child = new QObject(this);
    }
private:
    QObject *m_child = nullptr;  // owned by Qt parent-child mechanism
};
```

### Clazy: Deep Qt-Specific Static Analysis

[Clazy](https://github.com/KDE/clazy) is a clang plugin providing over
50 Qt-specific checks beyond what standard clang-tidy offers.

```bash
# Install clazy (Ubuntu / Debian)
sudo apt install clazy

# Run clazy with level-2 checks
clazy-standalone -checks=level2 \
    -p build/compile_commands.json \
    src/mainwindow.cpp
```

```cpp
// clazy_examples.cpp — patterns Clazy warns about

// ── connect-3arg-lambda (level1): passing sender as context is safer ───────
// BAD:
// connect(button, &QPushButton::clicked, []() { doSomething(); });
//
// GOOD: supply 'this' as context so lambda is disconnected on destruction
// connect(button, &QPushButton::clicked, this, []() { doSomething(); });

// ── qstring-arg (level1): chained .arg() is faster than % operator ─────────
// BAD:
// QString s = "Hello " + name + ", you are " + age;
//
// GOOD:
// QString s = QString("Hello %1, you are %2").arg(name).arg(age);

// ── reserve-candidates (level2): pre-reserve containers ───────────────────
#include <QList>
void buildList(int n)
{
    QList<int> list;
    list.reserve(n);        // Clazy reminds you if this is missing
    for (int i = 0; i < n; ++i)
        list.append(i);
}
```

---

## qmllint — QML Type Error Detection

### What It Does

`qmllint` is Qt's official QML linter shipped with Qt 6. It parses QML
files and reports:

- Missing or mistyped property names
- Invalid signal connections
- Unresolved type imports
- Deprecated API usage
- Binding loops (static analysis)

### Running qmllint

```bash
# Lint a single file
qmllint src/ui/MainView.qml

# Lint all QML files in the project (CMake integration)
cmake --build build --target all_qmllint

# Produce JSON output for CI tools
qmllint --json report.json src/ui/MainView.qml
```

### CMake Integration

```cmake
# CMakeLists.txt — enable qmllint for a QML module

qt_add_qml_module(myapp
    URI          com.example.MyApp
    VERSION      1.0
    QML_FILES
        src/ui/MainView.qml
        src/ui/SettingsPage.qml
        src/ui/components/Button.qml
)

# Qt 6.3+ automatically creates a '<target>_qmllint' target.
# For CI, add a custom command to enforce it:
add_custom_target(qmllint_check
    COMMAND ${QT_QMLLINT_EXECUTABLE} ${QML_FILES}
    WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
    COMMENT "Running qmllint..."
    VERBATIM
)
```

### qmllint Configuration File

```json
// .qmllint.ini  (or qmllint.ini at project root)
{
    "Warning": {
        "MultilineStrings":   "warning",
        "MissingType":        "error",
        "UnqualifiedAccess":  "warning",
        "UnusedImports":      "warning",
        "Deprecated":         "warning"
    }
}
```

### Example: QML File with Common Issues

```qml
// MainView.qml  — before qmllint fixes
import QtQuick
import QtQuick.Controls

Rectangle {
    id: root
    width: 400
    height: 300

    // qmllint WARNING: UnqualifiedAccess — 'buttonText' is not a property of Rectangle
    // Text { text: buttonText }

    // qmllint ERROR: MissingType — 'MyCustomType' not imported
    // MyCustomType { id: custom }

    // qmllint WARNING: Deprecated — use 'palette.window' instead of 'SystemPalette'
    // SystemPalette { id: sysPalette }

    property string title: "Hello Qt"

    Text {
        anchors.centerIn: parent
        text:             root.title   // CORRECT: qualified access
        font.pixelSize:   20
    }

    Button {
        anchors.bottom:           parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin:     16
        text: "Click Me"
        onClicked: root.title = "Clicked!"  // CORRECT: signal handler
    }
}
```

```qml
// Component.qml — showing type annotation (Qt 6.4+)
// Type annotations allow qmllint to fully verify property types

import QtQuick

Item {
    id: root

    // Annotated property — qmllint can now verify assignments
    required property string userName
    required property int    userAge
    property list<Item>      children_: []   // typed list

    Text {
        text: root.userName   // qmllint verifies this is a string binding
    }
}
```

### Reading qmllint Output

```
  src/ui/MainView.qml:12:9: Warning: "buttonText" is not a property
  of the root object [unqualified-access]
      text: buttonText
            ^~~~~~~~~~
  Hint: Did you mean 'root.title'?
```

---

## qmlformat — QML Style Enforcement in CI

### What It Does

`qmlformat` auto-formats QML files to a canonical style:

- Consistent indentation (4 spaces by default)
- Sorted imports
- Normalised signal/property spacing
- Removal of redundant semicolons

It is analogous to `clang-format` for C++.

### Using qmlformat

```bash
# Format a file in-place
qmlformat -i src/ui/MainView.qml

# Format all QML files recursively
find src -name "*.qml" -exec qmlformat -i {} \;

# Check-only mode (exit 1 if any file would change) — for CI
qmlformat --dry-run src/ui/MainView.qml
echo "Exit code: $?"   # 0 = already formatted, 1 = needs formatting
```

### qmlformat Configuration

```ini
# .qmlformat  (place at repository root)
[General]
IndentWidth=4
NormalizeOrder=true
```

### CI Check Script

```bash
#!/usr/bin/env bash
# scripts/check_qmlformat.sh — fails if any QML file is not formatted

set -euo pipefail

CHANGED=0
while IFS= read -r -d '' file; do
    if ! qmlformat --dry-run "$file" > /dev/null 2>&1; then
        echo "NOT FORMATTED: $file"
        CHANGED=1
    fi
done < <(find src -name "*.qml" -print0)

if [ "$CHANGED" -ne 0 ]; then
    echo ""
    echo "Run: find src -name '*.qml' -exec qmlformat -i {} \\;"
    echo "Then commit the result."
    exit 1
fi

echo "All QML files are correctly formatted."
```

### Pre-commit Hook

```bash
#!/usr/bin/env bash
# .git/hooks/pre-commit  — auto-format QML on every commit

STAGED_QML=$(git diff --cached --name-only --diff-filter=ACM | grep '\.qml$' || true)

if [ -n "$STAGED_QML" ]; then
    echo "$STAGED_QML" | xargs qmlformat -i
    echo "$STAGED_QML" | xargs git add
    echo "qmlformat applied and staged."
fi
```

---

## Putting It All Together: CI Pipeline

### GitHub Actions Example

```yaml
# .github/workflows/quality.yml

name: Code Quality

on: [push, pull_request]

jobs:
  # ── Job 1: Sanitiser Build ──────────────────────────────────────────────
  sanitisers:
    name: ASan + UBSan
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4

      - name: Install Qt
        uses: jurplel/install-qt-action@v3
        with:
          version: '6.7.*'
          modules: 'qtdeclarative'

      - name: Configure (sanitisers enabled)
        run: >
          cmake -B build -G Ninja
          -DCMAKE_BUILD_TYPE=RelWithDebInfo
          -DENABLE_SANITIZERS=ON
          -DCMAKE_CXX_COMPILER=clang++

      - name: Build
        run: cmake --build build --parallel

      - name: Run tests under ASan/UBSan
        env:
          ASAN_OPTIONS: halt_on_error=1:suppressions=${{ github.workspace }}/asan_suppressions.txt
          UBSAN_OPTIONS: halt_on_error=1:print_stacktrace=1
        run: ctest --test-dir build --output-on-failure

  # ── Job 2: clang-tidy ────────────────────────────────────────────────────
  clang-tidy:
    name: clang-tidy Static Analysis
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4

      - name: Install dependencies
        run: sudo apt-get install -y clang-tidy-18 ninja-build

      - name: Install Qt
        uses: jurplel/install-qt-action@v3
        with:
          version: '6.7.*'

      - name: Configure (export compile commands)
        run: >
          cmake -B build -G Ninja
          -DCMAKE_BUILD_TYPE=Debug
          -DCMAKE_CXX_COMPILER=clang++
          -DCMAKE_EXPORT_COMPILE_COMMANDS=ON

      - name: Run clang-tidy
        run: |
          run-clang-tidy-18 -p build \
            -config-file .clang-tidy \
            -warnings-as-errors '*' \
            $(find src -name '*.cpp')

  # ── Job 3: QML Checks ───────────────────────────────────────────────────
  qml-checks:
    name: qmllint + qmlformat
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4

      - name: Install Qt
        uses: jurplel/install-qt-action@v3
        with:
          version: '6.7.*'
          modules: 'qtdeclarative'

      - name: Configure (build needed to resolve QML module types)
        run: cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug

      - name: Build (generate QML type databases)
        run: cmake --build build --parallel

      - name: Run qmllint
        run: cmake --build build --target all_qmllint

      - name: Check qmlformat
        run: bash scripts/check_qmlformat.sh
```

### Pipeline Visualised

```
 GitHub Actions Workflow
 ========================================

  push / PR
      |
      +----------+----------+
      |          |          |
      v          v          v
  [ASan/    [clang-    [qmllint +
   UBSan]    tidy]      qmlformat]
      |          |          |
   ctest     run-       cmake
   tests   clang-tidy  --target
      |    warnings     all_qmllint
      |    as errors       +
      |          |    check_qmlformat.sh
      |          |          |
      +----------+----------+
                 |
         All jobs must pass
                 |
          +------+------+
          |             |
        PASS           FAIL
          |             |
       Merge PR      Block PR
                    + annotate
                    failing lines
```

---

## Complete CMakeLists.txt Reference

```cmake
# CMakeLists.txt — complete quality setup

cmake_minimum_required(VERSION 3.21)
project(MyQtApp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets Qml Quick)

# ── Sources ────────────────────────────────────────────────────────────────
qt_add_executable(myapp
    src/main.cpp
    src/mainwindow.cpp
    src/worker.cpp
)

qt_add_qml_module(myapp
    URI          com.example.MyApp
    VERSION      1.0
    QML_FILES
        src/ui/MainView.qml
        src/ui/SettingsPage.qml
)

target_link_libraries(myapp PRIVATE Qt6::Core Qt6::Widgets Qt6::Qml Qt6::Quick)

# ── ASan / UBSan ──────────────────────────────────────────────────────────
option(ENABLE_SANITIZERS "ASan + UBSan" OFF)
if(ENABLE_SANITIZERS AND NOT MSVC)
    target_compile_options(myapp PRIVATE
        -fsanitize=address,undefined -fno-omit-frame-pointer -g -O1)
    target_link_options(myapp PRIVATE
        -fsanitize=address,undefined)
endif()

# ── TSan (mutually exclusive with ASan) ───────────────────────────────────
option(ENABLE_TSAN "ThreadSanitiser" OFF)
if(ENABLE_TSAN AND NOT MSVC)
    if(ENABLE_SANITIZERS)
        message(FATAL_ERROR "ENABLE_SANITIZERS and ENABLE_TSAN are mutually exclusive.")
    endif()
    target_compile_options(myapp PRIVATE
        -fsanitize=thread -fno-omit-frame-pointer -g)
    target_link_options(myapp PRIVATE
        -fsanitize=thread)
endif()

# ── clang-tidy ────────────────────────────────────────────────────────────
option(ENABLE_CLANG_TIDY "Run clang-tidy during build" OFF)
if(ENABLE_CLANG_TIDY)
    find_program(CLANG_TIDY_EXE NAMES clang-tidy clang-tidy-18)
    if(CLANG_TIDY_EXE)
        set(CMAKE_CXX_CLANG_TIDY ${CLANG_TIDY_EXE} --config-file=${CMAKE_SOURCE_DIR}/.clang-tidy)
    endif()
endif()

# ── qmllint custom check target ───────────────────────────────────────────
find_program(QMLLINT_EXE NAMES qmllint)
if(QMLLINT_EXE)
    add_custom_target(qmllint_all
        COMMAND ${QMLLINT_EXE}
                --config-file ${CMAKE_SOURCE_DIR}/.qmllint.ini
                ${QML_FILES}
        WORKING_DIRECTORY ${CMAKE_SOURCE_DIR}
        COMMENT "Running qmllint on all QML files"
        VERBATIM
    )
endif()
```

---

## Summary

Sanitisers and static analysis form a complementary, defence-in-depth strategy for Qt applications. Here is a concise recap of each tool and when to reach for it:

| Tool | Type | Catches | Overhead | Notes |
|------|------|---------|----------|-------|
| **ASan** | Runtime | Memory errors, leaks, heap corruption | ~2–3× slower | Cannot combine with TSan |
| **UBSan** | Runtime | UB: overflow, bad cast, null deref | ~1.5× slower | Combine freely with ASan |
| **TSan** | Runtime | Data races, lock inversions | ~5–10× slower | Use in separate CI job |
| **clang-tidy** | Static | C++ style, Qt API misuse, code smells | Build-time only | Driven by `.clang-tidy` |
| **Clazy** | Static | Qt-specific: wrong QString usage, signal safety | Build-time only | Clang plugin, level 0–3 |
| **qmllint** | Static | QML type errors, unresolved imports | Build-time only | Qt 6 built-in |
| **qmlformat** | Formatting | QML style consistency | Instant | Use as a pre-commit hook |

**Recommended workflow:**

1. Develop locally with ASan + UBSan enabled in a debug build.
2. Run `clang-tidy` and `clazy` integrated into the IDE or as a save hook.
3. Use a `pre-commit` hook to auto-run `qmlformat` on staged QML files.
4. In CI, run three parallel jobs: sanitiser tests, static analysis, and QML checks.
5. Treat all tool warnings as errors in CI to prevent regression.

Adopting all five layers catches the vast majority of Qt-specific bugs before they reach production, with each tool covering a class of defects the others cannot detect.

---

*End of Chapter 70 — Sanitisers & Static Analysis with Qt*