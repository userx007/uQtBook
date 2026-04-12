Now I'll create the markdown document:The document covers the full topic across nine sections:

1. **Introduction** – overview diagram of QTest's four pillars (verification macros, data-driven testing, benchmarking, signal testing) and the QObject-based test class model.
2. **Project Setup** – minimal CMakeLists.txt and a fully annotated skeleton test class with all four lifecycle hooks.
3. **Core Macros** – reference table plus code examples for `QVERIFY`, `QCOMPARE`, `QFAIL`, `QSKIP`, and `QEXPECT_FAIL`.
4. **Data-Driven Tests** – architecture diagram, `QTest::addColumn` / `addRow` / `QFETCH` pattern with integer and floating-point examples, plus the expected console output.
5. **QBENCHMARK** – string-concat benchmark across data rows, annotated output, and a table of measurement back-ends (wall-clock, tickcounter, callgrind, perf).
6. **QSignalSpy** – a `Counter` class under test, then five progressive tests: basic emission, no spurious signals, two simultaneous spies, argument inspection, and async waiting with `spy.wait()`.
7. **Organising a Suite** – recommended directory layout and a timeline diagram of lifecycle hooks relative to data rows.
8. **CMake / CTest integration** – a reusable `add_qt_test()` helper, CTest flags reference, a GitHub Actions workflow, and how to produce JUnit XML for CI.
9. **Summary** – ASCII quick-reference table and five key take-aways.

# 66. Qt Test Framework (QTest)

## Table of Contents

1. [Introduction](#introduction)
2. [Project Setup](#project-setup)
3. [Core Test Macros](#core-test-macros)
4. [Data-Driven Tests with QTest::addColumn / QFETCH](#data-driven-tests)
5. [QBENCHMARK – Performance Testing](#qbenchmark)
6. [Testing Signals with QSignalSpy](#qsignalspy)
7. [Organising a Test Suite](#organising-a-test-suite)
8. [Integrating with CMake and CTest](#cmake-and-ctest)
9. [Summary](#summary)

---

## 1. Introduction <a name="introduction"></a>

Qt ships with its own lightweight unit-testing framework called **QTest** (header `<QTest>`, library
module `Qt::Test`).  It is deliberately minimal – a single test executable per class – which keeps
build times short and makes it trivial to wire into CTest.

Key features at a glance:

```
  ┌─────────────────────────────────────────────────────────────────┐
  │                     Qt Test Framework                           │
  │                                                                 │
  │  ┌──────────────┐  ┌──────────────┐  ┌──────────────────────┐   │
  │  │  Verification│  │  Data-driven │  │  Benchmark           │   │
  │  │  macros      │  │  testing     │  │  (QBENCHMARK)        │   │
  │  │  QVERIFY     │  │  addColumn   │  │                      │   │
  │  │  QCOMPARE    │  │  addRow      │  │  wall-clock /        │   │
  │  │  QFAIL       │  │  QFETCH      │  │  CPU-tick / valgrind │   │
  │  └──────────────┘  └──────────────┘  └──────────────────────┘   │
  │                                                                 │
  │  ┌──────────────────────────┐  ┌──────────────────────────┐     │
  │  │  Signal / slot testing   │  │  CTest / CMake           │     │
  │  │  QSignalSpy              │  │  integration             │     │
  │  └──────────────────────────┘  └──────────────────────────┘     │
  └─────────────────────────────────────────────────────────────────┘
```

Every test class is a `QObject` subclass whose private slots become individual test functions.  The
`QTEST_MAIN` macro (or `QTEST_GUILESS_MAIN` for non-GUI tests) generates `main()`.

---

## 2. Project Setup <a name="project-setup"></a>

### 2.1 CMakeLists.txt (minimal)

```cmake
cmake_minimum_required(VERSION 3.16)
project(MyTests LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)

find_package(Qt6 REQUIRED COMPONENTS Core Test)

enable_testing()

add_executable(tst_calculator tst_calculator.cpp)
target_link_libraries(tst_calculator PRIVATE Qt6::Core Qt6::Test)

add_test(NAME tst_calculator COMMAND tst_calculator)
```

### 2.2 Skeleton test class

```cpp
// tst_calculator.cpp
#include <QTest>

class TestCalculator : public QObject
{
    Q_OBJECT

private slots:
    // ── Lifecycle hooks (optional) ──────────────────────────────────
    void initTestCase();     // runs once before all tests
    void cleanupTestCase();  // runs once after  all tests
    void init();             // runs before each test function
    void cleanup();          // runs after  each test function

    // ── Actual test functions ───────────────────────────────────────
    void testAddition();
    void testDivision();
};

void TestCalculator::initTestCase()
{
    qDebug("Setting up the test suite …");
}

void TestCalculator::cleanupTestCase()
{
    qDebug("Tearing down the test suite …");
}

void TestCalculator::init()    { /* per-test setup    */ }
void TestCalculator::cleanup() { /* per-test teardown */ }

void TestCalculator::testAddition()
{
    QCOMPARE(2 + 2, 4);
}

void TestCalculator::testDivision()
{
    QVERIFY(10 / 2 == 5);
}

QTEST_MAIN(TestCalculator)
#include "tst_calculator.moc"
```

> **Note:** The `#include "*.moc"` line at the bottom is required when the class definition and
> implementation live in the same `.cpp` file (no separate header).

---

## 3. Core Test Macros <a name="core-test-macros"></a>

### 3.1 Macro reference table

```
  ┌────────────────────────┬──────────────────────────────────────────────┐
  │ Macro                  │ Purpose                                      │
  ├────────────────────────┼──────────────────────────────────────────────┤
  │ QVERIFY(expr)          │ Fail if expr is false                        │
  │ QVERIFY2(expr, msg)    │ Fail with a custom message                   │
  │ QCOMPARE(actual, exp)  │ Fail with a diff if actual != expected       │
  │ QFAIL(msg)             │ Unconditionally fail with msg                │
  │ QSKIP(msg)             │ Skip the current test (not a failure)        │
  │ QTRY_VERIFY(expr)      │ Retry expr for up to 5 s (async-friendly)    │
  │ QTRY_COMPARE(a, e)     │ Retry comparison (async-friendly)            │
  │ QEXPECT_FAIL(…)        │ Mark next check as expected to fail          │
  └────────────────────────┴──────────────────────────────────────────────┘
```

### 3.2 QVERIFY

```cpp
void TestCalculator::testAddition()
{
    int result = 3 + 4;
    QVERIFY(result == 7);           // passes silently
    QVERIFY2(result > 0, "Sum must be positive");
}
```

### 3.3 QCOMPARE

`QCOMPARE` produces a human-readable diff on failure, making it preferable to `QVERIFY(a == b)`.

```cpp
#include <QTest>
#include <QString>

void TestStringOps::testUpperCase()
{
    QString input  = "hello";
    QString actual = input.toUpper();
    QCOMPARE(actual, QString("HELLO"));
    //  On failure:
    //  FAIL!  : TestStringOps::testUpperCase()
    //  Compared values are not the same
    //    Actual   (actual): "hello"
    //    Expected        : "HELLO"
}
```

### 3.4 QFAIL and QSKIP

```cpp
void TestFeature::testUnimplemented()
{
    QSKIP("Feature not yet implemented – skipping");
}

void TestFeature::testAlwaysFail()
{
    QFAIL("This test is deliberately broken to prove CI catches it");
}
```

### 3.5 QEXPECT_FAIL

```cpp
void TestBug::testKnownBug()
{
    // First arg: data-row tag (empty = applies to all rows)
    // Second arg: message shown in the report
    // Third arg: Continue = keep running; Abort = stop after this check
    QEXPECT_FAIL("", "Bug #1234: fix pending", Continue);
    QCOMPARE(brokenFunction(), 42);   // allowed to fail without making the test red
}
```

---

## 4. Data-Driven Tests <a name="data-driven-tests"></a>

Data-driven tests eliminate copy-paste: one test body exercises many input/output pairs.

### 4.1 Pattern

```
  Test function: testAdd()          Data function: testAdd_data()
  ┌─────────────────────────┐       ┌───────────────────────────────────┐
  │  QFETCH(int, a);        │ ◄──── │  QTest::addColumn<int>("a");      │
  │  QFETCH(int, b);        │       │  QTest::addColumn<int>("b");      │
  │  QFETCH(int, expected); │       │  QTest::addColumn<int>("expected")│
  │                         │       │                                   │
  │  QCOMPARE(a + b,        │       │  QTest::newRow("pos")             │
  │           expected);    │       │      << 2 << 3 << 5;              │
  └─────────────────────────┘       │  QTest::newRow("neg")             │
                                    │      << -1 << -1 << -2;           │
                                    └───────────────────────────────────┘
```

### 4.2 Full example

```cpp
#include <QTest>

class TestMath : public QObject
{
    Q_OBJECT

private slots:
    // Naming convention: <testName>_data() feeds <testName>()
    void testAdd_data();
    void testAdd();

    void testDivide_data();
    void testDivide();
};

// ── Data provider ────────────────────────────────────────────────────────────
void TestMath::testAdd_data()
{
    QTest::addColumn<int>("a");
    QTest::addColumn<int>("b");
    QTest::addColumn<int>("expected");

    QTest::newRow("positive integers") << 2   <<  3 <<  5;
    QTest::newRow("negative + positive")<< -4  <<  6 <<  2;
    QTest::newRow("both negative")     << -3  << -7 << -10;
    QTest::newRow("zeros")             <<  0  <<  0 <<  0;
}

// ── Test body ────────────────────────────────────────────────────────────────
void TestMath::testAdd()
{
    QFETCH(int, a);
    QFETCH(int, b);
    QFETCH(int, expected);

    QCOMPARE(a + b, expected);
}

// ── More complex: floating-point division ────────────────────────────────────
void TestMath::testDivide_data()
{
    QTest::addColumn<double>("numerator");
    QTest::addColumn<double>("denominator");
    QTest::addColumn<double>("expected");

    QTest::newRow("10 / 2") << 10.0 << 2.0 << 5.0;
    QTest::newRow("1 / 3")  <<  1.0 << 3.0 << (1.0 / 3.0);
}

void TestMath::testDivide()
{
    QFETCH(double, numerator);
    QFETCH(double, denominator);
    QFETCH(double, expected);

    // qFuzzyCompare for floating-point
    QVERIFY(qFuzzyCompare(numerator / denominator, expected));
}

QTEST_MAIN(TestMath)
#include "tst_math.moc"
```

### 4.3 Output with verbose mode

```
  $ ./tst_math -v2

  PASS   : TestMath::testAdd(positive integers)
  PASS   : TestMath::testAdd(negative + positive)
  PASS   : TestMath::testAdd(both negative)
  PASS   : TestMath::testAdd(zeros)
  PASS   : TestMath::testDivide(10 / 2)
  PASS   : TestMath::testDivide(1 / 3)
  Totals: 6 passed, 0 failed, 0 skipped, 0 blacklisted, 1ms
```

---

## 5. QBENCHMARK – Performance Testing <a name="qbenchmark"></a>

`QBENCHMARK` wraps a code block and measures its execution time (or instruction count under
Valgrind).  The framework automatically repeats the body enough times to get a stable measurement.

### 5.1 Simple benchmark

```cpp
#include <QTest>
#include <QString>
#include <QStringList>

class BenchStringOps : public QObject
{
    Q_OBJECT

private slots:
    void benchStringConcat_data();
    void benchStringConcat();
    void benchStringJoin();
};

void BenchStringOps::benchStringConcat_data()
{
    QTest::addColumn<int>("count");
    QTest::newRow("10")   <<   10;
    QTest::newRow("100")  <<  100;
    QTest::newRow("1000") << 1000;
}

void BenchStringOps::benchStringConcat()
{
    QFETCH(int, count);

    QBENCHMARK {
        QString s;
        for (int i = 0; i < count; ++i)
            s += QString::number(i);   // intentionally slow – shows the benchmark working
    }
}

void BenchStringOps::benchStringJoin()
{
    QStringList parts;
    for (int i = 0; i < 1000; ++i)
        parts << QString::number(i);

    QBENCHMARK {
        QString result = parts.join(", ");
        Q_UNUSED(result)
    }
}

QTEST_MAIN(BenchStringOps)
#include "tst_bench_string.moc"
```

### 5.2 Benchmark output

```
  $ ./tst_bench_string -benchmark

  RESULT : BenchStringOps::benchStringConcat(10):
           0.0012 msecs per iteration (total: 75ms, iterations: 65536)
  RESULT : BenchStringOps::benchStringConcat(100):
           0.0094 msecs per iteration (total: 77ms, iterations: 8192)
  RESULT : BenchStringOps::benchStringConcat(1000):
           0.089  msecs per iteration (total: 91ms, iterations: 1024)
  RESULT : BenchStringOps::benchStringJoin():
           0.0041 msecs per iteration (total: 67ms, iterations: 16384)
```

### 5.3 Selecting the measurement back-end

```
  ┌──────────────────────────────┬──────────────────────────────────────────┐
  │ Command-line flag            │ Measurement back-end                     │
  ├──────────────────────────────┼──────────────────────────────────────────┤
  │ (default)                    │ wall-clock time                          │
  │ -tickcounter                 │ CPU tick counter                         │
  │ -eventcounter                │ Qt event loop iterations                 │
  │ -callgrind                   │ Valgrind instruction count               │
  │ -perf                        │ Linux perf_event (cycles)                │
  └──────────────────────────────┴──────────────────────────────────────────┘
```

---

## 6. Testing Signals with QSignalSpy <a name="qsignalspy"></a>

`QSignalSpy` records every emission of a signal together with its arguments.  It is the standard
Qt idiom for verifying that asynchronous or event-driven code fires the right signals.

### 6.1 Architecture

```
  ┌──────────────────────────────────────────────────────────────────────┐
  │                                                                      │
  │  MyObject           QSignalSpy                 Test code             │
  │  ──────────         ──────────                 ─────────             │
  │  emit valueChanged  ──► records arguments ──►  spy.count() == 1      │
  │  (42)                   [[QVariant(42)]]        spy[0][0] == 42      │
  │                                                                      │
  │  Each emission appends a QList<QVariant> to the spy (a               │
  │  QList<QList<QVariant>>).                                            │
  └──────────────────────────────────────────────────────────────────────┘
```

### 6.2 Class under test

```cpp
// counter.h
#pragma once
#include <QObject>

class Counter : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int value READ value WRITE setValue NOTIFY valueChanged)

public:
    explicit Counter(QObject* parent = nullptr) : QObject(parent) {}

    int  value() const     { return m_value; }
    void increment()       { setValue(m_value + 1); }
    void reset()           { setValue(0); }

public slots:
    void setValue(int v)
    {
        if (v != m_value) {
            m_value = v;
            emit valueChanged(m_value);
            if (m_value == 0)
                emit resetOccurred();
        }
    }

signals:
    void valueChanged(int newValue);
    void resetOccurred();

private:
    int m_value = 0;
};
```

### 6.3 Tests using QSignalSpy

```cpp
// tst_counter.cpp
#include <QTest>
#include <QSignalSpy>
#include "counter.h"

class TestCounter : public QObject
{
    Q_OBJECT

private slots:
    void testValueChangedEmitted();
    void testNoSpuriousSignals();
    void testResetSignal();
    void testSignalArguments();
    void testAsyncSignal();
};

// ── Basic: was the signal emitted? ──────────────────────────────────────────
void TestCounter::testValueChangedEmitted()
{
    Counter counter;
    QSignalSpy spy(&counter, &Counter::valueChanged);

    counter.increment();                         // should emit valueChanged(1)

    QCOMPARE(spy.count(), 1);                    // exactly one emission
    QVERIFY(spy.isValid());                      // sanity: signal exists
}

// ── No spurious signals on redundant set ────────────────────────────────────
void TestCounter::testNoSpuriousSignals()
{
    Counter counter;
    QSignalSpy spy(&counter, &Counter::valueChanged);

    counter.setValue(5);
    counter.setValue(5);    // same value → no emission expected
    counter.setValue(5);

    QCOMPARE(spy.count(), 1);   // only the first call should have emitted
}

// ── Two distinct signals ─────────────────────────────────────────────────────
void TestCounter::testResetSignal()
{
    Counter counter;
    QSignalSpy spyChanged(&counter, &Counter::valueChanged);
    QSignalSpy spyReset  (&counter, &Counter::resetOccurred);

    counter.setValue(10);
    counter.reset();

    QCOMPARE(spyChanged.count(), 2);  // 10 and then 0
    QCOMPARE(spyReset.count(),   1);  // reset once
}

// ── Inspecting signal arguments ─────────────────────────────────────────────
void TestCounter::testSignalArguments()
{
    Counter counter;
    QSignalSpy spy(&counter, &Counter::valueChanged);

    counter.setValue(7);
    counter.setValue(3);

    QCOMPARE(spy.count(), 2);

    // spy[emission_index][argument_index]
    QCOMPARE(spy[0][0].toInt(), 7);
    QCOMPARE(spy[1][0].toInt(), 3);
}

// ── Waiting for an async signal (e.g. from a timer) ─────────────────────────
void TestCounter::testAsyncSignal()
{
    Counter counter;
    QSignalSpy spy(&counter, &Counter::valueChanged);

    // Simulate an asynchronous increment via a zero-delay timer
    QTimer::singleShot(0, &counter, &Counter::increment);

    // spy.wait() processes the event loop until the signal fires or timeout
    QVERIFY(spy.wait(500));   // 500 ms timeout
    QCOMPARE(spy.count(), 1);
}

QTEST_MAIN(TestCounter)
#include "tst_counter.moc"
```

---

## 7. Organising a Test Suite <a name="organising-a-test-suite"></a>

### 7.1 One executable per class (recommended)

```
  project/
  ├── src/
  │   ├── calculator.h / .cpp
  │   ├── counter.h / .cpp
  │   └── stringutils.h / .cpp
  │
  └── tests/
      ├── CMakeLists.txt
      ├── tst_calculator/
      │   └── tst_calculator.cpp
      ├── tst_counter/
      │   └── tst_counter.cpp
      └── tst_stringutils/
          └── tst_stringutils.cpp
```

### 7.2 Lifecycle hooks in context

```
  Test run timeline
  ─────────────────────────────────────────────────────────────────────────►
  initTestCase()
      │
      ├─ init()  ──► testAddition()  ──► cleanup()
      ├─ init()  ──► testDivision()  ──► cleanup()
      ├─ init()  ──► testAddition(positive integers)  ──► cleanup()  ← data row
      ├─ init()  ──► testAddition(negative + positive) ─► cleanup()  ← data row
      │   …
  cleanupTestCase()
```

### 7.3 Test output formats

```
  $ ./tst_calculator                 # default: plain text
  $ ./tst_calculator -xml            # JUnit-compatible XML  (for CI systems)
  $ ./tst_calculator -lightxml       # lighter XML
  $ ./tst_calculator -tap            # Test Anything Protocol
  $ ./tst_calculator -v1             # verbose: print each test name
  $ ./tst_calculator -v2             # very verbose: print every PASS/FAIL
  $ ./tst_calculator testAddition    # run a single test function
```

---

## 8. Integrating with CMake and CTest <a name="cmake-and-ctest"></a>

### 8.1 Tests CMakeLists.txt (multi-test project)

```cmake
# tests/CMakeLists.txt

find_package(Qt6 REQUIRED COMPONENTS Core Test)

# ── Helper macro to reduce boilerplate ────────────────────────────────────────
function(add_qt_test TARGET SOURCE)
    add_executable(${TARGET} ${SOURCE})
    target_link_libraries(${TARGET} PRIVATE
        Qt6::Core
        Qt6::Test
        MyProjectLib          # the library under test
    )
    add_test(
        NAME    ${TARGET}
        COMMAND ${TARGET}
    )
    # Optional: produce JUnit XML for CI (GitLab, GitHub Actions, Jenkins …)
    set_tests_properties(${TARGET} PROPERTIES
        ENVIRONMENT "QT_LOGGING_RULES=*.debug=true"
    )
endfunction()

add_qt_test(tst_calculator  tst_calculator/tst_calculator.cpp)
add_qt_test(tst_counter     tst_counter/tst_counter.cpp)
add_qt_test(tst_stringutils tst_stringutils/tst_stringutils.cpp)
```

### 8.2 Top-level CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.21)
project(MyProject LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Test)
enable_testing()          # must come before add_subdirectory

add_subdirectory(src)
add_subdirectory(tests)
```

### 8.3 Running tests via CTest

```
  ┌─────────────────────────────────────────────────────────────────┐
  │  Build and run all tests                                        │
  │                                                                 │
  │  $ cmake -B build -DCMAKE_BUILD_TYPE=Debug                      │
  │  $ cmake --build build                                          │
  │  $ ctest --test-dir build                                       │
  │                                                                 │
  │  Useful CTest flags                                             │
  │  ─────────────────────────────────────────────────────────────  │
  │  -V            verbose: show each test's stdout                 │
  │  -R <regex>    run only tests matching the pattern              │
  │  -E <regex>    exclude tests matching the pattern               │
  │  -j <N>        run N tests in parallel                          │
  │  --output-on-failure  show output of failed tests only          │
  │  --output-junit results.xml   write JUnit XML                   │
  └─────────────────────────────────────────────────────────────────┘
```

### 8.4 GitHub Actions example

```yaml
# .github/workflows/tests.yml
name: Qt Tests

on: [push, pull_request]

jobs:
  build-and-test:
    runs-on: ubuntu-latest
    steps:
      - uses: actions/checkout@v4

      - name: Install Qt
        uses: jurplel/install-qt-action@v3
        with:
          version: '6.6.*'

      - name: Configure
        run: cmake -B build -DCMAKE_BUILD_TYPE=Release

      - name: Build
        run: cmake --build build --parallel

      - name: Test
        run: ctest --test-dir build -V --output-on-failure
```

### 8.5 Generating JUnit XML from each test binary

Pass Qt Test's `-xml` flag to the test binary through CTest:

```cmake
add_test(
    NAME    tst_calculator
    COMMAND tst_calculator -xml -o tst_calculator_results.xml
)
```

---

## 9. Summary <a name="summary"></a>

```
  ┌─────────────────────────────────────────────────────────────────────────┐
  │                    Qt Test Framework – Quick Reference                  │
  ├──────────────────────┬──────────────────────────────────────────────────┤
  │ Topic                │ Key points                                       │
  ├──────────────────────┼──────────────────────────────────────────────────┤
  │ Test class           │ Inherits QObject; test functions are private     │
  │                      │ slots; QTEST_MAIN generates main()               │
  ├──────────────────────┼──────────────────────────────────────────────────┤
  │ Lifecycle hooks      │ initTestCase / cleanupTestCase (suite-level)     │
  │                      │ init / cleanup (per-test)                        │
  ├──────────────────────┼──────────────────────────────────────────────────┤
  │ QVERIFY              │ Boolean check; QVERIFY2 adds a message           │
  ├──────────────────────┼──────────────────────────────────────────────────┤
  │ QCOMPARE             │ Equality check with diff output on failure;      │
  │                      │ prefers toString-able types                      │
  ├──────────────────────┼──────────────────────────────────────────────────┤
  │ Data-driven tests    │ <name>_data() populates columns/rows;            │
  │                      │ QFETCH(type, name) pulls a value in the test     │
  ├──────────────────────┼──────────────────────────────────────────────────┤
  │ QBENCHMARK           │ Wraps a block; framework chooses iteration count │
  │                      │ Back-ends: wall-clock, tick, callgrind, perf     │
  ├──────────────────────┼──────────────────────────────────────────────────┤
  │ QSignalSpy           │ Records signal emissions + arguments;            │
  │                      │ spy.wait() handles async signals                 │
  ├──────────────────────┼──────────────────────────────────────────────────┤
  │ CMake / CTest        │ enable_testing() + add_test(); ctest runs all;   │
  │                      │ -xml flag produces JUnit output for CI           │
  └──────────────────────┴──────────────────────────────────────────────────┘
```

### Key take-aways

**One executable per class** keeps build times fast and failure isolation clear.

**QCOMPARE over QVERIFY(a == b)** whenever possible – the diff output saves debugging time.

**Data-driven tests** are the idiomatic Qt way to avoid copy-pasting similar test bodies; the
`_data()` / `QFETCH` pairing scales cleanly to dozens of cases.

**QSignalSpy** is the standard tool for verifying signal-based contracts; `spy.wait()` avoids
fragile `QTest::qWait()` sleeps in asynchronous tests.

**CTest** is the natural integration point – `enable_testing()` + `add_test()` in CMake is all
that is needed; CI pipelines receive structured output via `--output-junit` or the `-xml` flag.