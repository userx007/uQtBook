# 52. QtConcurrent & Thread Pool

- **Architecture Overview** — ASCII diagram showing how `QtConcurrent`, `QFuture`, `QFutureWatcher`, and `QThreadPool` relate to each other and to the GUI thread.
- **QThreadPool** — configuring thread count, expiry, priority, and submitting raw `QRunnable` tasks.
- **QtConcurrent::run()** — four variants: plain function, lambda, member function, and custom pool.
- **map() / mapped()** — in-place vs. copy transforms with ASCII data-flow diagram showing parallel dispatch.
- **mappedReduced()** — parallel map + sequential reduce, with sum-of-squares and word-frequency examples plus reduce ordering options.
- **QFuture\<T\>** — state machine diagram, full API reference, and Qt 6 `.then()` continuations.
- **QFutureWatcher\<T\>** — signal table and a complete `QWidget`-based example wiring progress bar, label, and button to watcher signals.
- **Progress & Result Notification** — the canonical GUI pattern with ASCII sequence diagram and a `QProgressDialog` example with cancellation support.
- **Advanced Patterns** — pipeline chaining, multi-task barrier, and throttled background pool.
- **Error Handling** — exception propagation across threads, `QException` subclassing.
- **Summary** — ASCII quick-reference table plus six key takeaways.


## Table of Contents

1. [Introduction](#introduction)
2. [Architecture Overview](#architecture-overview)
3. [QThreadPool — The Engine Under the Hood](#qthreadpool)
4. [QtConcurrent::run()](#qtconcurrentrun)
5. [QtConcurrent::map() and mapped()](#qtconcurrentmap-and-mapped)
6. [QtConcurrent::mappedReduced()](#qtconcurrentmappedreduced)
7. [QFuture\<T\>](#qfuturet)
8. [QFutureWatcher\<T\>](#qfuturewatchert)
9. [Progress & Result Notification on the GUI Thread](#progress--result-notification-on-the-gui-thread)
10. [Advanced Patterns](#advanced-patterns)
11. [Error Handling](#error-handling)
12. [Summary](#summary)

---

## Introduction

**QtConcurrent** is a high-level C++ framework built on top of Qt's `QThreadPool` that enables
parallel execution of functions and algorithms without directly managing threads. It is part of the
`QtConcurrent` module and follows a functional-programming style: you describe *what* to compute,
and the framework decides *how* to distribute the work across available CPU cores.

Key design goals:

- **No manual thread management** — no `QThread` subclassing, no `mutex` juggling for simple tasks.
- **Composable** — map/reduce pipelines mirror STL or functional-style patterns.
- **Safe GUI integration** — `QFutureWatcher<T>` bridges background results back to the Qt event
  loop via signals, making UI updates thread-safe.

### Required Setup

```cmake
# CMakeLists.txt
find_package(Qt6 REQUIRED COMPONENTS Core Concurrent Widgets)
target_link_libraries(MyApp PRIVATE Qt6::Core Qt6::Concurrent Qt6::Widgets)
```

```cpp
// In every .cpp file that uses QtConcurrent
#include <QtConcurrent>
#include <QFuture>
#include <QFutureWatcher>
```

---

## Architecture Overview

```
 ┌──────────────────────────────────────────────────────────────────┐
 │                        Your Application                          │
 │                                                                  │
 │   QtConcurrent::run() / map() / mapped() / mappedReduced()       │
 │          │                                                       │
 │          │  returns immediately                                  │
 │          ▼                                                       │
 │   ┌─────────────┐        ┌──────────────────────────────────┐    │
 │   │  QFuture<T> │◄───────│  QFutureWatcher<T>               │    │
 │   │             │        │  .resultReadyAt() signal (GUI)   │    │
 │   │  .result()  │        │  .finished()      signal (GUI)   │    │
 │   │  .results() │        │  .progressValueChanged() (GUI)   │    │
 │   └─────────────┘        └──────────────────────────────────┘    │
 │          │                          ▲                            │
 └──────────┼──────────────────────────┼────────────────────────────┘
            │  submits QRunnable tasks │ notifies via event loop
            ▼                          │
 ┌──────────────────────────────────────────────────────────────────┐
 │                      QThreadPool (global)                        │
 │                                                                  │
 │   ┌──────────┐  ┌──────────┐  ┌──────────┐  ┌──────────┐         │
 │   │ Worker 0 │  │ Worker 1 │  │ Worker 2 │  │ Worker 3 │  ...    │
 │   │(QThread) │  │(QThread) │  │(QThread) │  │(QThread) │         │
 │   └──────────┘  └──────────┘  └──────────┘  └──────────┘         │
 │                                                                  │
 │   maxThreadCount = QThread::idealThreadCount() (e.g. 8)          │
 └──────────────────────────────────────────────────────────────────┘
```

---

## QThreadPool

`QThreadPool` is the underlying worker-thread pool. It maintains a set of reusable `QThread`
instances and accepts `QRunnable` tasks. `QtConcurrent` uses the *global* thread pool
(`QThreadPool::globalInstance()`) by default, but you can supply a custom pool to most
`QtConcurrent` functions.

### Basic QThreadPool usage

```cpp
#include <QThreadPool>
#include <QRunnable>
#include <QDebug>

// 1. Implement a task as a QRunnable
class PrintTask : public QRunnable {
public:
    explicit PrintTask(int id) : m_id(id) {}

    void run() override {
        // This runs in a worker thread
        qDebug() << "Task" << m_id
                 << "running on thread" << QThread::currentThreadId();
    }

private:
    int m_id;
};

// 2. Submit tasks
void submitTasks() {
    QThreadPool* pool = QThreadPool::globalInstance();

    // Default: pool owns and deletes the runnable when finished
    for (int i = 0; i < 8; ++i) {
        auto* task = new PrintTask(i);
        task->setAutoDelete(true);      // default — pool deletes it
        pool->start(task);
    }

    pool->waitForDone();   // block until all tasks complete
    qDebug() << "All tasks finished.";
}
```

### Configuring the pool

```cpp
QThreadPool* pool = QThreadPool::globalInstance();

// Query
int cores = QThread::idealThreadCount();   // logical CPU count
qDebug() << "Ideal threads:" << cores;    // e.g. 8

// Configure
pool->setMaxThreadCount(4);               // cap parallelism
pool->setExpiryTimeout(30000);            // idle threads expire after 30 s

// Per-task priority (higher = scheduled first)
pool->start(task, /*priority=*/10);
```

---

## QtConcurrent::run()

`QtConcurrent::run()` submits a single callable (function, lambda, functor, or member function)
to the thread pool and immediately returns a `QFuture<T>` representing the eventual result.

```
 Calling thread                         Worker thread
 ─────────────                          ─────────────
 run(callable, args...)
      │
      │─── submits to pool ──────────►  callable(args...)
      │                                      │
      ▼  (returns immediately)               │ computes result
 QFuture<T>  <─────────────────────────────── result stored
      │
      ▼
 watcher.setFuture(future)
      │  (event loop delivers signal when result ready)
      ▼
 slot: onResultReady()
```

### Example 1 — Plain function

```cpp
#include <QtConcurrent/QtConcurrentRun>
#include <QFuture>
#include <QFutureWatcher>
#include <QCoreApplication>
#include <QDebug>

// A pure function doing heavy work
QString processText(const QString& input) {
    // Simulate work
    QThread::msleep(500);
    return input.toUpper().trimmed();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    // Launch asynchronously — returns immediately
    QFuture<QString> future = QtConcurrent::run(processText, QString("  hello world  "));

    // Synchronous retrieval (blocks caller until done)
    QString result = future.result();
    qDebug() << "Result:" << result;   // "HELLO WORLD"

    return 0;
}
```

### Example 2 — Lambda

```cpp
auto future = QtConcurrent::run([]() -> int {
    int sum = 0;
    for (int i = 1; i <= 1'000'000; ++i)
        sum += i;
    return sum;
});

qDebug() << "Sum:" << future.result();   // non-blocking until .result()
```

### Example 3 — Member function

```cpp
class ImageProcessor : public QObject {
public:
    QImage blur(const QImage& src, int radius) {
        // expensive operation
        return applyGaussian(src, radius);
    }
};

ImageProcessor processor;
QImage input = QImage("photo.jpg");

QFuture<QImage> future = QtConcurrent::run(
    &processor,
    &ImageProcessor::blur,
    input,
    5          // radius argument
);

QImage blurred = future.result();
```

### Example 4 — Custom thread pool

```cpp
QThreadPool customPool;
customPool.setMaxThreadCount(2);

QFuture<int> f = QtConcurrent::run(&customPool, []() {
    return 42;
});
```

---

## QtConcurrent::map() and mapped()

These functions apply a transformation over a sequence of items in parallel.

| Function                  | Modifies in-place? | Returns                  |
|---------------------------|--------------------|--------------------------|
| `QtConcurrent::map()`     | Yes                | `QFuture<void>`          |
| `QtConcurrent::mapped()`  | No                 | `QFuture<Sequence>`      |

```
 Input sequence:  [ A,  B,  C,  D,  E,  F,  G,  H ]
                    │   │   │   │   │   │   │   │
                    ▼   ▼   ▼   ▼   ▼   ▼   ▼   ▼
 Worker threads: [W0] [W1] [W2] [W3] [W0] [W1] [W2] [W3]
 (scheduled by QThreadPool, order not guaranteed)
                    │   │   │   │   │   │   │   │
                    ▼   ▼   ▼   ▼   ▼   ▼   ▼   ▼
 Output:         [ f(A),f(B),f(C),f(D),f(E),f(F),f(G),f(H) ]
 (order preserved in mapped(); map() modifies elements in-place)
```

### Example — map() in-place transformation

```cpp
#include <QtConcurrent/QtConcurrentMap>
#include <QList>
#include <QDebug>

// Transformation applied to each element in place
void doubleIt(int& value) {
    value *= 2;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    QList<int> numbers = {1, 2, 3, 4, 5, 6, 7, 8};

    // Parallel in-place: modifies 'numbers' directly
    QFuture<void> future = QtConcurrent::map(numbers, doubleIt);
    future.waitForFinished();

    qDebug() << numbers;   // [2, 4, 6, 8, 10, 12, 14, 16]
    return 0;
}
```

### Example — mapped() creating a new sequence

```cpp
#include <QtConcurrent/QtConcurrentMap>

QString toHex(int n) {
    return QString("0x%1").arg(n, 4, 16, QChar('0')).toUpper();
}

QList<int> values = {10, 255, 4096, 65535};

// Parallel transform — original list unchanged
QFuture<QList<QString>> future = QtConcurrent::mapped(values, toHex);
QList<QString> hexStrings = future.results();

// hexStrings == ["0x000A", "0x00FF", "0x1000", "0xFFFF"]
```

### Example — mapped() with lambda

```cpp
QList<QImage> images = loadImages();   // a collection of raw images

auto future = QtConcurrent::mapped(images, [](const QImage& img) -> QImage {
    // Each image processed in a different worker thread
    return img.scaled(800, 600, Qt::KeepAspectRatio, Qt::SmoothTransformation);
});

QList<QImage> thumbnails = future.results();
```

---

## QtConcurrent::mappedReduced()

`mappedReduced()` is a parallel map-reduce: items are transformed in parallel (map step), then
the intermediate results are combined sequentially by a reduce function.

```
 Input:   [ 1,  2,  3,  4,  5,  6,  7,  8 ]
             │   │   │   │   │   │   │   │
 Map:      [W0] [W1] [W2] [W3]  (parallel)
             │   │   │   │   │   │   │   │
             ▼   ▼   ▼   ▼   ▼   ▼   ▼   ▼
           [ 1,  4,  9, 16, 25, 36, 49, 64 ]  (x²)
             │   │   │   │   │   │   │   │
 Reduce:      └───┴───┴───┴───┴───┴───┴───┘
                         │  (sequential accumulation)
                         ▼
                   result = 204   (sum of squares)
```

### Example — Sum of squares

```cpp
#include <QtConcurrent/QtConcurrentMap>

// Map function: square each number
int square(int n) {
    return n * n;
}

// Reduce function: accumulate into a running total
void addToSum(int& accumulator, int mappedValue) {
    accumulator += mappedValue;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    QList<int> numbers;
    for (int i = 1; i <= 8; ++i)
        numbers.append(i);

    // Map: square each element (parallel)
    // Reduce: add results to accumulator (sequential)
    QFuture<int> future = QtConcurrent::mappedReduced(
        numbers,
        square,
        addToSum
    );

    int sumOfSquares = future.result();
    qDebug() << "Sum of squares:" << sumOfSquares;   // 204
    return 0;
}
```

### Example — Word frequency count

```cpp
#include <QMap>
#include <QStringList>

// Map: split a line into word counts
QMap<QString, int> countWords(const QString& line) {
    QMap<QString, int> freq;
    const QStringList words = line.split(' ', Qt::SkipEmptyParts);
    for (const QString& w : words)
        freq[w.toLower()]++;
    return freq;
}

// Reduce: merge two word-count maps
void mergeFrequencies(QMap<QString, int>& result, const QMap<QString, int>& partial) {
    for (auto it = partial.cbegin(); it != partial.cend(); ++it)
        result[it.key()] += it.value();
}

QList<QString> lines = readLines("corpus.txt");

QFuture<QMap<QString, int>> future = QtConcurrent::mappedReduced(
    lines,
    countWords,
    mergeFrequencies
);

QMap<QString, int> wordFreq = future.result();
```

### Reduce Options

```cpp
// Default: ReduceOption::UnorderedReduce (faster, order not preserved)
// Use OrderedReduce when order of reduction matters:
QFuture<int> f = QtConcurrent::mappedReduced(
    numbers,
    mapFn,
    reduceFn,
    QtConcurrent::OrderedReduce    // reduce in input order
);
```

---

## QFuture\<T\>

`QFuture<T>` is a handle to an asynchronous computation. It is lightweight (copyable, reference-
counted) and provides both blocking and non-blocking access to the result.

```
 QFuture<T> state machine:
 ┌─────────────┐    work starts   ┌─────────────┐   work done   ┌──────────────┐
 │  NotStarted │ ──────────────►  │   Running   │ ────────────► │   Finished   │
 └─────────────┘                  └─────────────┘               └──────────────┘
                                        │
                                        │  cancel() called
                                        ▼
                                  ┌─────────────┐
                                  │  Canceled   │
                                  └─────────────┘
```

### Key QFuture API

```cpp
QFuture<int> future = QtConcurrent::run(computeAnswer);

// ── State ──────────────────────────────────────────────────────
future.isStarted();      // true after the task is submitted
future.isRunning();      // true while executing in a worker thread
future.isFinished();     // true after completion or cancellation
future.isCanceled();     // true if cancel() was called
future.isPaused();       // true while suspended (Qt 5 only)

// ── Waiting (blocks calling thread) ───────────────────────────
future.waitForFinished();         // block until done
future.result();                  // block and return T (single result)
QList<int> all = future.results(); // block and return all results (map)

// ── Non-blocking result iteration ─────────────────────────────
// (only meaningful for map/mappedReduced with multiple results)
for (int i = 0; i < future.resultCount(); ++i)
    qDebug() << future.resultAt(i);

// ── Cancellation ───────────────────────────────────────────────
future.cancel();     // request cancellation (cooperative, not forced)
```

### Composing futures with then() (Qt 6)

Qt 6 introduced continuations on `QFuture`:

```cpp
// Chain async operations without blocking
QtConcurrent::run(loadData, "file.csv")
    .then([](QByteArray raw) {
        return parseCSV(raw);              // runs when loadData finishes
    })
    .then(qApp, [](QList<Row> rows) {
        // runs on the main (GUI) thread — safe to touch widgets
        updateTable(rows);
    });
```

---

## QFutureWatcher\<T\>

`QFutureWatcher<T>` wraps a `QFuture<T>` and emits Qt signals when the future's state changes.
Because signals cross thread boundaries safely via the event loop, this is the **recommended**
mechanism for updating the GUI from background work.

### Signals emitted by QFutureWatcher

```
 Background thread          Qt Event Loop          GUI thread (slot)
 ─────────────────          ─────────────          ─────────────────
 task starts                                  ◄── started()
 partial result ready                         ◄── resultReadyAt(int index)
 progress changes                             ◄── progressValueChanged(int)
 progress text changes                        ◄── progressTextChanged(QString)
 task finishes                                ◄── finished()
 task is canceled                             ◄── canceled()
```

### Complete QFutureWatcher example

```cpp
#include <QApplication>
#include <QLabel>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>
#include <QFutureWatcher>
#include <QtConcurrent>

class WorkerWidget : public QWidget {
    Q_OBJECT

public:
    explicit WorkerWidget(QWidget* parent = nullptr) : QWidget(parent) {
        auto* layout   = new QVBoxLayout(this);
        m_label        = new QLabel("Press Start", this);
        m_progressBar  = new QProgressBar(this);
        m_button       = new QPushButton("Start", this);

        layout->addWidget(m_label);
        layout->addWidget(m_progressBar);
        layout->addWidget(m_button);

        // Connect watcher signals to our GUI slots
        connect(&m_watcher, &QFutureWatcher<int>::started,
                this, &WorkerWidget::onStarted);
        connect(&m_watcher, &QFutureWatcher<int>::finished,
                this, &WorkerWidget::onFinished);
        connect(&m_watcher, &QFutureWatcher<int>::progressValueChanged,
                m_progressBar, &QProgressBar::setValue);
        connect(&m_watcher, &QFutureWatcher<int>::progressTextChanged,
                m_label, &QLabel::setText);

        connect(m_button, &QPushButton::clicked,
                this, &WorkerWidget::startWork);
    }

private slots:
    void startWork() {
        m_button->setEnabled(false);
        m_progressBar->setRange(0, 100);

        QList<int> items;
        for (int i = 0; i < 100; ++i) items.append(i);

        // Launch parallel processing
        QFuture<int> future = QtConcurrent::mapped(items, [](int x) -> int {
            QThread::msleep(20);   // simulate work
            return x * x;
        });

        m_watcher.setFuture(future);
    }

    void onStarted() {
        m_label->setText("Working...");
    }

    void onFinished() {
        QList<int> results = m_watcher.future().results();
        int total = std::accumulate(results.begin(), results.end(), 0);
        m_label->setText(QString("Done! Sum = %1").arg(total));
        m_button->setEnabled(true);
    }

private:
    QLabel*                  m_label;
    QProgressBar*            m_progressBar;
    QPushButton*             m_button;
    QFutureWatcher<int>      m_watcher;
};
```

---

## Progress & Result Notification on the GUI Thread

The most important pattern in GUI applications is: **do heavy work off the GUI thread, and deliver
results back to the GUI thread via the event loop.**

```
 GUI Thread                              Worker Threads
 ──────────                              ──────────────
 [Button clicked]
      │
      ▼
 QtConcurrent::mapped(...)
      │ returns QFuture<T>
      ▼
 watcher.setFuture(future)               ┌─► worker A processes chunk
      │                                  │
      │   (GUI thread free — responsive) ├─► worker B processes chunk
      │                                  │
      │                                  └─► worker C processes chunk
      │
      │◄────── resultReadyAt(i) signal ──────── partial result delivered
      ▼
 slot: updateTable(i)   ← safe, on GUI thread
      │
      │◄────── progressValueChanged(n) ─────── progress updated
      ▼
 progressBar->setValue(n)
      │
      │◄────── finished() ──────────────────── all done
      ▼
 displayFinalResults()
```

### Full runnable example with progress

```cpp
#include <QApplication>
#include <QProgressDialog>
#include <QFutureWatcher>
#include <QtConcurrent>
#include <QMessageBox>

// Expensive computation with progress reporting
// QtConcurrent reports progress automatically for map/mappedReduced
QImage processFrame(const QImage& frame) {
    // Heavy image filtering per frame
    QThread::msleep(50);   // simulate real work
    return frame.scaled(1920, 1080, Qt::KeepAspectRatio);
}

class VideoProcessor : public QObject {
    Q_OBJECT

public:
    void processFrames(const QList<QImage>& frames) {
        // Set up progress dialog
        auto* progress = new QProgressDialog("Processing frames...", "Cancel", 0, 100);
        progress->setWindowModality(Qt::WindowModal);

        QFutureWatcher<QImage>* watcher = new QFutureWatcher<QImage>(this);

        // Wire cancellation
        connect(progress, &QProgressDialog::canceled,
                watcher,  &QFutureWatcher<QImage>::cancel);

        // Wire progress
        connect(watcher, &QFutureWatcher<QImage>::progressRangeChanged,
                progress, &QProgressDialog::setRange);
        connect(watcher, &QFutureWatcher<QImage>::progressValueChanged,
                progress, &QProgressDialog::setValue);

        // Wire completion
        connect(watcher, &QFutureWatcher<QImage>::finished,
                this, [=]() {
                    progress->close();
                    progress->deleteLater();

                    if (watcher->isCanceled()) {
                        QMessageBox::information(nullptr, "Canceled",
                                                 "Processing was canceled.");
                    } else {
                        QList<QImage> results = watcher->future().results();
                        emit framesReady(results);
                    }
                    watcher->deleteLater();
                });

        // Launch parallel processing
        QFuture<QImage> future = QtConcurrent::mapped(frames, processFrame);
        watcher->setFuture(future);
        progress->show();
    }

signals:
    void framesReady(const QList<QImage>& frames);
};
```

---

## Advanced Patterns

### Pattern 1 — Pipeline: run() followed by GUI update

```cpp
// Step 1: heavy computation off GUI thread
// Step 2: result delivered to GUI thread via watcher

class Pipeline : public QObject {
    Q_OBJECT
    QFutureWatcher<QByteArray> m_watcher;

public:
    Pipeline() {
        connect(&m_watcher, &QFutureWatcher<QByteArray>::finished,
                this, [this]() {
                    // Executes on GUI thread — safe to update UI
                    QByteArray data = m_watcher.result();
                    applyToUI(data);
                });
    }

    void fetchAndProcess(const QString& url) {
        auto future = QtConcurrent::run([url]() -> QByteArray {
            // runs on worker thread — network + parsing
            return downloadAndParse(url);
        });
        m_watcher.setFuture(future);
    }
};
```

### Pattern 2 — Multiple concurrent tasks with a barrier

```cpp
// Launch N independent tasks, react when ALL finish
class MultiTask : public QObject {
    Q_OBJECT

    int m_remaining = 0;
    QMutex m_mutex;

public:
    void runAll(const QList<QString>& files) {
        m_remaining = files.size();

        for (const QString& file : files) {
            auto* w = new QFutureWatcher<bool>(this);
            connect(w, &QFutureWatcher<bool>::finished, this, [this, w]() {
                w->deleteLater();
                QMutexLocker lock(&m_mutex);
                if (--m_remaining == 0)
                    emit allDone();
            });
            w->setFuture(QtConcurrent::run(processFile, file));
        }
    }

signals:
    void allDone();
};
```

### Pattern 3 — Throttled pool for background indexing

```cpp
// Use a custom pool to limit background impact on system
class BackgroundIndexer : public QObject {
    Q_OBJECT
    QThreadPool m_pool;

public:
    BackgroundIndexer() {
        // Use only half the cores for background work
        m_pool.setMaxThreadCount(
            qMax(1, QThread::idealThreadCount() / 2)
        );
    }

    void index(const QList<QString>& paths) {
        QFuture<void> future = QtConcurrent::map(
            m_pool, paths,
            [](const QString& path) {
                indexFile(path);   // background, low priority
            }
        );
        // fire and forget — or attach a watcher
    }
};
```

---

## Error Handling

QtConcurrent propagates exceptions thrown in worker threads back to the calling thread when you
call `future.result()` or when the watcher's `finished()` signal fires.

```cpp
// Worker that can throw
QString riskyOperation(const QString& input) {
    if (input.isEmpty())
        throw std::invalid_argument("Input must not be empty");
    return input.toUpper();
}

// Catching exceptions from result()
QFuture<QString> future = QtConcurrent::run(riskyOperation, QString(""));

try {
    QString result = future.result();   // re-throws here
} catch (const std::exception& e) {
    qWarning() << "Exception from worker:" << e.what();
}

// Catching exceptions in a watcher
QFutureWatcher<QString>* watcher = new QFutureWatcher<QString>(this);
connect(watcher, &QFutureWatcher<QString>::finished, this, [=]() {
    try {
        QString result = watcher->result();
        updateUI(result);
    } catch (const std::exception& e) {
        showError(e.what());
    }
    watcher->deleteLater();
});
watcher->setFuture(future);
```

> **Note:** Not all exceptions are safe to propagate across threads. Prefer exceptions that
> inherit from `std::exception`. Qt itself uses `QException` and `QUnhandledException` as
> thread-safe exception carriers.

### Using QException

```cpp
#include <QException>

class FileReadException : public QException {
public:
    explicit FileReadException(const QString& msg) : m_msg(msg) {}
    void raise() const override { throw *this; }
    FileReadException* clone() const override { return new FileReadException(*this); }
    QString message() const { return m_msg; }
private:
    QString m_msg;
};

QByteArray readFileSafe(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        throw FileReadException("Cannot open: " + path);
    return f.readAll();
}
```

---

## Summary

```
 ┌──────────────────────────────────────────────────────────────────────┐
 │                  QtConcurrent Quick Reference                        │
 ├──────────────────────┬───────────────────────────────────────────────┤
 │ API                  │ Use case                                      │
 ├──────────────────────┼───────────────────────────────────────────────┤
 │ QtConcurrent::run()  │ Run a single callable asynchronously          │
 │                      │ Returns QFuture<T>                            │
 ├──────────────────────┼───────────────────────────────────────────────┤
 │ QtConcurrent::map()  │ Apply function to each item IN PLACE          │
 │                      │ Returns QFuture<void>                         │
 ├──────────────────────┼───────────────────────────────────────────────┤
 │ QtConcurrent::       │ Apply function, produce NEW sequence          │
 │   mapped()           │ Returns QFuture<Sequence>                     │
 ├──────────────────────┼───────────────────────────────────────────────┤
 │ QtConcurrent::       │ Parallel map + sequential reduce              │
 │   mappedReduced()    │ Returns QFuture<ReducedType>                  │
 ├──────────────────────┼───────────────────────────────────────────────┤
 │ QFuture<T>           │ Handle to async result                        │
 │                      │ .result() blocks; .cancel() stops work        │
 ├──────────────────────┼───────────────────────────────────────────────┤
 │ QFutureWatcher<T>    │ Signals bridge result to GUI thread           │
 │                      │ finished(), resultReadyAt(), progress...      │
 ├──────────────────────┼───────────────────────────────────────────────┤
 │ QThreadPool          │ Underlying worker pool                        │
 │                      │ setMaxThreadCount(), globalInstance()         │
 └──────────────────────┴───────────────────────────────────────────────┘
```

### Key Takeaways

**1. Choose the right API for the job:**
- One-off computation → `QtConcurrent::run()`
- Parallel transform over a collection → `mapped()`
- In-place parallel transform → `map()`
- Parallel aggregation → `mappedReduced()`

**2. Never block the GUI thread.** Use `QFutureWatcher<T>` to receive results via signals;
   never call `future.result()` from the GUI thread unless you are certain work is complete.

**3. The global thread pool is shared.** Long-running or high-priority tasks should use a
   dedicated `QThreadPool` to avoid starving other concurrent tasks.

**4. Cancellation is cooperative.** Calling `future.cancel()` only *requests* cancellation.
   Worker code must periodically check `QThread::currentThread()->isInterruptionRequested()`
   or use `QFuture::isCanceled()` to honor it.

**5. Exception safety matters.** Wrap `future.result()` or `watcher->result()` in `try/catch`,
   and use `QException`-derived types for safe inter-thread exception propagation.

**6. Qt 6 continuations (`.then()`)** offer a cleaner, chain-based alternative to watcher
   boilerplate for sequential async pipelines.

---

*References: Qt 6 Documentation — [QtConcurrent](https://doc.qt.io/qt-6/qtconcurrent-index.html),
[QFuture](https://doc.qt.io/qt-6/qfuture.html),
[QFutureWatcher](https://doc.qt.io/qt-6/qfuturewatcher.html),
[QThreadPool](https://doc.qt.io/qt-6/qthreadpool.html)*