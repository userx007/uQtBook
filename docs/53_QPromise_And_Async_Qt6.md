# 53. QPromise & Coroutine-style Async (Qt 6)

- **Conceptual overview** — the QPromise (producer) / QFuture (consumer) split with an analogy to JavaScript Promises
- **Basic usage** — `start()` / `addResult()` / `finish()` lifecycle with a working threaded example
- **`.then()` / `.onFailed()` chaining** — type-safe pipelines with context-pinned execution (thread pool or GUI thread)
- **Error propagation** — throwing in continuations, per-type `.onFailed()` handlers, recovery vs. re-throw
- **Combining futures** — `QtFuture::whenAll` and `whenAny` for fan-out / fan-in patterns
- **Progress reporting** — `setProgressRange` / `setProgressValue` wired to `QFutureWatcher` signals
- **Cancellation** — `future.cancel()` on the consumer side, `isCanceled()` polling on the producer side
- **C++20 Coroutines (QCoro)** — `co_await`-ing `QFuture<T>`, `QNetworkReply`, timers; `QCoro::Task<T>` ↔ `QFuture<T>` bridging
- **Real-world example** — a full async HTTP profile-loading pipeline split across Service and GUI layers
- **5 ASCII architecture diagrams** — promise/future lifetime, continuation pipeline, coroutine suspension/resumption, whenAll fan-in, and coroutine call stack
- **Common pitfalls** — dangling captures, missing `start()`, blocking in `.then()`, silent exception swallowing, and cancellation ignorance
- **Summary** — concise reference table of all key APIs


> **QPromise\<T\>** for producer-side future control, continuation chaining with `.then()` / `.onFailed()`,
> and integration with C++20 coroutines via `qt-coroutines`.

---

## Table of Contents

1. [Conceptual Overview](#conceptual-overview)
2. [QFuture\<T\> and QPromise\<T\> — The Basics](#qfuturet-and-qpromisett--the-basics)
3. [Creating and Fulfilling a QPromise](#creating-and-fulfilling-a-qpromise)
4. [Continuation Chaining with `.then()` and `.onFailed()`](#continuation-chaining-with-then-and-onfailed)
5. [Error Propagation and Exception Handling](#error-propagation-and-exception-handling)
6. [Combining Futures](#combining-futures)
7. [Progress Reporting](#progress-reporting)
8. [Cancellation](#cancellation)
9. [C++20 Coroutines with Qt (qt-coroutines / QCoro)](#c20-coroutines-with-qt-qt-coroutines--qcoro)
10. [Real-World Example: Async HTTP Pipeline](#real-world-example-async-http-pipeline)
11. [ASCII Architecture Diagrams](#ascii-architecture-diagrams)
12. [Common Pitfalls](#common-pitfalls)
13. [Summary](#summary)

---

## Conceptual Overview

Qt 6 introduced a **revamped concurrency model** built around two complementary types:

| Type | Role | Analogy |
|------|------|---------|
| `QFuture<T>` | **Consumer** side — observe, chain, await a result | JavaScript `Promise` (thenable) |
| `QPromise<T>` | **Producer** side — deliver a result, report progress, handle cancellation | JavaScript `resolve` / `reject` |

Together they enable a clean split between *who produces a value* and *who consumes it*, without callbacks buried inside callbacks.

Qt 6.0 added the `.then()` / `.onFailed()` continuation API directly on `QFuture<T>`, making it possible to build **non-blocking asynchronous pipelines** entirely in standard C++ without touching threads manually.

Qt 6.5+ / QCoro adds a thin coroutine shim so any `QFuture<T>` can be `co_await`-ed inside a C++20 coroutine, collapsing the entire continuation chain into straight-line code.

---

## QFuture\<T\> and QPromise\<T\> — The Basics

### Headers and CMake setup

```cpp
// CMakeLists.txt (Qt 6)
find_package(Qt6 REQUIRED COMPONENTS Core Concurrent)
target_link_libraries(myApp PRIVATE Qt6::Core Qt6::Concurrent)
```

```cpp
#include <QFuture>
#include <QFutureWatcher>
#include <QPromise>
#include <QtConcurrent/QtConcurrent>
```

### Lifecycle sketch

```
QPromise<int> promise;          // producer owns this
QFuture<int>  future = promise.future();  // hand this to consumers

// Producer (possibly another thread):
promise.start();
promise.addResult(42);
promise.finish();

// Consumer:
future.then([](int v){ qDebug() << v; });   // prints 42
```

---

## Creating and Fulfilling a QPromise

### Basic producer / consumer split

```cpp
#include <QCoreApplication>
#include <QPromise>
#include <QFuture>
#include <QThread>
#include <QDebug>

// ── Producer ──────────────────────────────────────────────
QFuture<QString> asyncGreeting(const QString &name)
{
    QPromise<QString> promise;
    QFuture<QString> future = promise.future();

    // Move work to a detached thread (promise captured by value)
    QThread::create([p = std::move(promise), name]() mutable {
        p.start();
        QThread::msleep(500);                    // simulate latency
        p.addResult("Hello, " + name + "!");
        p.finish();
    })->start();

    return future;
}

// ── Consumer ──────────────────────────────────────────────
int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    asyncGreeting("Qt Developer")
        .then([&app](const QString &msg) {
            qDebug() << msg;     // "Hello, Qt Developer!"
            app.quit();
        });

    return app.exec();
}
```

> **Key rules**
> - Call `promise.start()` before adding results.
> - Call `promise.finish()` (or `promise.setException()`) exactly once.
> - `QPromise` is **move-only**; never copy it.

---

## Continuation Chaining with `.then()` and `.onFailed()`

Qt 6 `.then()` returns a **new** `QFuture<U>`, allowing pipelines:

```cpp
QFuture<int> fetchUserId(const QString &username);  // declared elsewhere
QFuture<QString> fetchProfile(int userId);
QFuture<QByteArray> renderAvatar(const QString &profileJson);

// ── Pipeline ──────────────────────────────────────────────
fetchUserId("alice")
    .then([](int id) {
        return fetchProfile(id);          // returns QFuture<QString>
    })
    .then([](const QString &json) {
        return renderAvatar(json);        // returns QFuture<QByteArray>
    })
    .then([](const QByteArray &png) {
        qDebug() << "Avatar bytes:" << png.size();
    })
    .onFailed([](const std::exception &e) {
        qWarning() << "Pipeline failed:" << e.what();
    });
```

### Specifying execution context

By default continuations run in the thread that resolved the previous future.
Pass a `QThreadPool *` or `QObject *` to pin execution:

```cpp
QFuture<int> future = computeHeavy();

// ① Run continuation on the global thread pool
future.then(QThreadPool::globalInstance(), [](int v) {
    // heavy post-processing
    return v * v;
});

// ② Run continuation on the GUI thread
future.then(qApp, [](int v) {
    label->setText(QString::number(v));   // safe GUI update
});
```

---

## Error Propagation and Exception Handling

### Throwing inside a continuation

Any exception thrown inside `.then()` propagates automatically to the next `.onFailed()`:

```cpp
QFuture<double> safeDivide(double a, double b)
{
    QPromise<double> promise;
    auto f = promise.future();

    QThread::create([p = std::move(promise), a, b]() mutable {
        p.start();
        if (b == 0.0)
            p.setException(std::make_exception_ptr(
                std::invalid_argument("division by zero")));
        else
            p.addResult(a / b);
        p.finish();
    })->start();

    return f;
}

// ── Usage ─────────────────────────────────────────────────
safeDivide(10.0, 0.0)
    .then([](double result) {
        qDebug() << "Result:" << result;           // skipped
    })
    .onFailed([](const std::invalid_argument &e) {
        qWarning() << "Math error:" << e.what();   // caught here
    })
    .onFailed([](const std::exception &e) {
        qWarning() << "Generic error:" << e.what();
    });
```

### Re-throwing / recovery

`.onFailed()` can either handle the error (return a value, turning back into `QFuture<T>`)
or re-throw to keep propagating:

```cpp
future
    .onFailed([](const NetworkError &e) -> int {
        if (e.isRetryable())
            return 0;            // recover with default
        throw;                   // re-throw for outer handler
    })
    .then([](int v) { /* ... */ });
```

---

## Combining Futures

### `QtFuture::whenAll` — wait for all

```cpp
#include <QtFuture>

QFuture<int> f1 = asyncOp1();
QFuture<int> f2 = asyncOp2();
QFuture<int> f3 = asyncOp3();

QtFuture::whenAll(f1, f2, f3)
    .then([](std::tuple<QFuture<int>, QFuture<int>, QFuture<int>> results) {
        auto [r1, r2, r3] = results;
        qDebug() << r1.result() << r2.result() << r3.result();
    });
```

### `QtFuture::whenAny` — first wins

```cpp
QtFuture::whenAny(f1, f2, f3)
    .then([](QtFuture::WhenAnyResult<int> winner) {
        qDebug() << "First result:" << winner.future.result()
                 << "index:" << winner.index;
    });
```

### Fan-out with a vector of futures

```cpp
QList<QFuture<QString>> requests;
for (const auto &url : urls)
    requests.push_back(asyncFetch(url));

QtFuture::whenAll(requests.begin(), requests.end())
    .then([](QList<QFuture<QString>> done) {
        for (auto &f : done)
            qDebug() << f.result();
    });
```

---

## Progress Reporting

`QPromise<T>` has built-in progress support consumed by `QFutureWatcher`:

```cpp
QFuture<QStringList> asyncProcess(const QStringList &files)
{
    QPromise<QStringList> promise;
    auto f = promise.future();

    QThread::create([p = std::move(promise), files]() mutable {
        p.start();
        p.setProgressRange(0, files.size());

        QStringList results;
        int done = 0;
        for (const auto &file : files) {
            results << processFile(file);
            p.setProgressValue(++done);

            if (p.isCanceled()) {       // honour cancellation
                p.future().cancel();
                p.finish();
                return;
            }
        }
        p.addResult(results);
        p.finish();
    })->start();

    return f;
}

// ── Watcher in a QObject ──────────────────────────────────
auto *watcher = new QFutureWatcher<QStringList>(this);
connect(watcher, &QFutureWatcher<QStringList>::progressValueChanged,
        progressBar, &QProgressBar::setValue);
connect(watcher, &QFutureWatcher<QStringList>::finished, this, [watcher] {
    qDebug() << "Done:" << watcher->result();
    watcher->deleteLater();
});
watcher->setFuture(asyncProcess(fileList));
```

---

## Cancellation

```cpp
// ── Producer: poll isCanceled() ───────────────────────────
QFuture<int> longTask()
{
    QPromise<int> promise;
    auto f = promise.future();

    QThread::create([p = std::move(promise)]() mutable {
        p.start();
        for (int i = 0; i < 1000; ++i) {
            if (p.isCanceled()) {
                p.finish();   // clean exit — no result added
                return;
            }
            QThread::msleep(10);
            p.setProgressValue(i);
        }
        p.addResult(42);
        p.finish();
    })->start();

    return f;
}

// ── Consumer: cancel at any time ─────────────────────────
QFuture<int> task = longTask();

// ... later ...
task.cancel();          // sets isCanceled() flag on the promise side
```

---

## C++20 Coroutines with Qt (qt-coroutines / QCoro)

### What is QCoro?

[QCoro](https://qcoro.dvratil.cz/) is the de-facto standard library that makes Qt's
async types (`QFuture`, `QNetworkReply`, `QDBusPendingCall`, timers, …) directly
`co_await`-able inside C++20 coroutines.

### CMake setup

```cmake
find_package(QCoro6 REQUIRED COMPONENTS Core Network)
target_link_libraries(myApp PRIVATE QCoro6::Core QCoro6::Network)
target_compile_features(myApp PRIVATE cxx_std_20)
```

### Coroutine basics

A coroutine is any function whose body contains `co_await`, `co_return`, or `co_yield`.
Return type must be `QCoro::Task<T>`:

```cpp
#include <QCoro/QCoro>
#include <QNetworkAccessManager>
#include <QNetworkReply>

// ── Simple coroutine ──────────────────────────────────────
QCoro::Task<QString> fetchPage(const QUrl &url)
{
    QNetworkAccessManager nam;
    QNetworkReply *reply = co_await nam.get(QNetworkRequest(url));

    // Execution resumes here when the reply is finished — no callbacks!
    if (reply->error() != QNetworkReply::NoError)
        throw std::runtime_error(reply->errorString().toStdString());

    co_return QString::fromUtf8(reply->readAll());
}

// ── Calling a coroutine ───────────────────────────────────
QCoro::Task<> run()
{
    try {
        QString html = co_await fetchPage(QUrl("https://example.com"));
        qDebug() << "Received" << html.size() << "bytes";
    } catch (const std::exception &e) {
        qWarning() << "Error:" << e.what();
    }
}
```

### Awaiting a QFuture inside a coroutine

```cpp
#include <QCoro/QCoroFuture>

QCoro::Task<> processWithFuture()
{
    // co_await turns QFuture<T> into T directly
    int userId   = co_await fetchUserId("alice");
    QString json = co_await fetchProfile(userId);
    QByteArray png = co_await renderAvatar(json);

    qDebug() << "Avatar bytes:" << png.size();
    // Straight-line code — no .then() chains needed
}
```

### Coroutine + QTimer

```cpp
#include <QCoro/QCoroTimer>

QCoro::Task<> blinkLoop(QLabel *label)
{
    QTimer timer;
    for (int i = 0; i < 5; ++i) {
        label->setVisible(i % 2 == 0);
        co_await qCoro(timer).waitForTimeout(std::chrono::milliseconds(500));
    }
    label->setVisible(true);
}
```

### Starting a coroutine from a slot

Use `QCoro::connect` as a drop-in for `QObject::connect` when the slot is a coroutine:

```cpp
QCoro::connect(button, &QPushButton::clicked, this, [this]() -> QCoro::Task<> {
    setEnabled(false);
    QString result = co_await fetchData();
    label->setText(result);
    setEnabled(true);
});
```

### Wrapping a QPromise inside a coroutine

You can bridge the two worlds: expose a `QFuture<T>` to non-coroutine callers while
implementing the body as a coroutine:

```cpp
QFuture<int> computeAsync(int input)
{
    // QCoro::Task converts to QFuture automatically
    return [input]() -> QCoro::Task<int> {
        co_await someAsyncSetup();
        int partial = co_await heavyCalculation(input);
        co_return partial * 2;
    }();
}
```

---

## Real-World Example: Async HTTP Pipeline

```cpp
// ── data_service.h ───────────────────────────────────────
#pragma once
#include <QCoro/QCoro>
#include <QNetworkAccessManager>
#include <QJsonDocument>
#include <QJsonObject>

struct UserProfile { QString name; int age; };

class DataService : public QObject
{
    Q_OBJECT
public:
    explicit DataService(QObject *parent = nullptr);

    // Public async API — returns QFuture so callers don't need QCoro
    QFuture<UserProfile> loadProfile(const QString &username);

private:
    QCoro::Task<int>          fetchUserId(const QString &username);
    QCoro::Task<UserProfile>  fetchUserData(int userId);

    QNetworkAccessManager m_nam;
};
```

```cpp
// ── data_service.cpp ──────────────────────────────────────
#include "data_service.h"
#include <QCoro/QCoroFuture>
#include <QCoro/QCoroNetwork>
#include <stdexcept>

DataService::DataService(QObject *parent) : QObject(parent) {}

QCoro::Task<int> DataService::fetchUserId(const QString &username)
{
    const QUrl url("https://api.example.com/users/lookup?name=" + username);
    QNetworkReply *reply = co_await m_nam.get(QNetworkRequest(url));

    if (reply->error() != QNetworkReply::NoError)
        throw std::runtime_error("Network error: " +
                                 reply->errorString().toStdString());

    auto doc = QJsonDocument::fromJson(reply->readAll());
    co_return doc.object()["id"].toInt();
}

QCoro::Task<UserProfile> DataService::fetchUserData(int userId)
{
    const QUrl url(QString("https://api.example.com/users/%1").arg(userId));
    QNetworkReply *reply = co_await m_nam.get(QNetworkRequest(url));

    if (reply->error() != QNetworkReply::NoError)
        throw std::runtime_error("Profile fetch error");

    auto obj = QJsonDocument::fromJson(reply->readAll()).object();
    co_return UserProfile{ obj["name"].toString(), obj["age"].toInt() };
}

QFuture<UserProfile> DataService::loadProfile(const QString &username)
{
    return [this, username]() -> QCoro::Task<UserProfile> {
        int id = co_await fetchUserId(username);
        co_return co_await fetchUserData(id);
    }();
}
```

```cpp
// ── main_window.cpp (GUI thread) ─────────────────────────
#include "main_window.h"
#include "data_service.h"
#include <QCoro/QCoro>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    m_service = new DataService(this);

    connect(m_searchBtn, &QPushButton::clicked, this, [this] {
        QFuture<UserProfile> f = m_service->loadProfile(m_lineEdit->text());

        // Use .then() on the GUI thread — no QCoro needed in the View
        f.then(this, [this](const UserProfile &p) {
            m_label->setText(QString("%1 (age %2)").arg(p.name).arg(p.age));
        })
        .onFailed(this, [this](const std::exception &e) {
            QMessageBox::critical(this, "Error", e.what());
        });
    });
}
```

---

## ASCII Architecture Diagrams

### Diagram 1 — QPromise / QFuture lifetime

```
PRODUCER THREAD                         CONSUMER (any thread)
───────────────────────────────         ─────────────────────────────
QPromise<T> promise;
QFuture<T> f = promise.future(); ─────► f.then([](T v){ ... })
                                         f.onFailed([](auto e){ ... })
promise.start();
  │
  ├─ promise.setProgressValue(25)  ───► QFutureWatcher::progressValueChanged
  ├─ promise.setProgressValue(50)  ───► QFutureWatcher::progressValueChanged
  ├─ promise.setProgressValue(75)  ───► QFutureWatcher::progressValueChanged
  │
  ├─ promise.addResult(value)      ───► future.result() available
  │
  └─ promise.finish()              ───► .then() continuation fires
                                         QFutureWatcher::finished emitted
```

### Diagram 2 — `.then()` / `.onFailed()` pipeline

```
  QFuture<A>                     QFuture<B>                    QFuture<C>
  ┌──────────┐   .then(f)        ┌──────────┐   .then(g)       ┌──────────┐
  │  result  │ ────────────────► │  result  │ ───────────────► │  result  │
  │    A     │                  │    B     │                   │    C     │
  └──────────┘                  └──────────┘                   └──────────┘
       │                             │                               │
       │ (exception)                 │ (exception)                   │
       └──────────────────────────── ▼ ──────────────────────────────┘
                                .onFailed(h)
                                ┌──────────────────────────────────┐
                                │ catches any exception from A,B,C │
                                └──────────────────────────────────┘
```

### Diagram 3 — C++20 coroutine suspension / resumption

```
GUI Thread                          Worker / Event Loop
──────────────────────────────      ──────────────────────────────
QCoro::Task<> run() {
  ...
  co_await asyncOp();   ─────────► [asyncOp starts, returns QFuture]
  │  (SUSPENDED)                      │
  │  event loop free                  ├── does work ...
  │  to handle other events           ├── QPromise::addResult()
  │                                   └── QPromise::finish()
  │                       ◄─────────  [QFuture resolved — schedule resume]
  │  (RESUMED)
  // next line executes
  process(result);
  ...
}
```

### Diagram 4 — `QtFuture::whenAll` fan-out / fan-in

```
                    ┌─────────────────────────────────────────┐
                    │           QtFuture::whenAll             │
                    └───────┬──────────────┬──────────────────┘
                            │              │              │
                     QFuture<A>      QFuture<B>    QFuture<C>
                      ┌─────┐         ┌─────┐       ┌─────┐
                      │ op1 │         │ op2 │       │ op3 │
                      └──┬──┘         └──┬──┘       └──┬──┘
                         │  (parallel)   │              │
                         └──────────────┴──────────────┘
                                         │
                                  all finished
                                         │
                                         ▼
                              .then( tuple<A,B,C> )
```

### Diagram 5 — Coroutine call stack (simplified)

```
main()
  └─► QCoro::connect(btn, clicked, [](){ co_await ... })
          │
          ▼
     QCoro::Task<> handler()          ← coroutine frame on heap
          │
          ├─ co_await fetchUserId()   ← suspends, returns to event loop
          │       resumes when QFuture<int> resolves
          │
          ├─ co_await fetchProfile()  ← suspends again
          │       resumes when QFuture<QString> resolves
          │
          └─ co_return result         ← coroutine completes
```

---

## Common Pitfalls

### 1. Forgetting `promise.start()`

```cpp
// WRONG — addResult() before start() is undefined behaviour
promise.addResult(42);
promise.finish();

// CORRECT
promise.start();
promise.addResult(42);
promise.finish();
```

### 2. Dangling captures in continuations

```cpp
// DANGEROUS — 'this' may be destroyed before continuation runs
future.then([this](int v) { label->setText(...); });

// SAFE — pin to QObject context; continuation is discarded if 'this' dies
future.then(this, [this](int v) { label->setText(...); });
```

### 3. Blocking inside `.then()`

```cpp
// BAD — blocks the thread pool thread
future.then([](int v) {
    QThread::sleep(5);  // stalls a thread pool thread
    return v;
});

// BETTER — return a new future / use a coroutine
future.then([](int v) -> QFuture<int> {
    return anotherAsyncOp(v);
});
```

### 4. Not chaining `.onFailed()`

Unhandled exceptions in a `.then()` chain are silently swallowed unless
`.onFailed()` is attached somewhere.

```cpp
// Silent failure
future.then(doWork);

// Explicit handling
future.then(doWork).onFailed([](const std::exception &e) {
    qCritical() << "Unhandled:" << e.what();
});
```

### 5. Moving from an already-moved `QPromise`

```cpp
QPromise<int> p1;
QPromise<int> p2 = std::move(p1);
p1.addResult(1);   // UB — p1 is in moved-from state
```

### 6. Ignoring cancellation in the producer

```cpp
// BAD — runs to completion even if consumer cancelled
for (int i = 0; i < 1'000'000; ++i)
    p.addResult(heavyOp(i));

// GOOD
for (int i = 0; i < 1'000'000; ++i) {
    if (p.isCanceled()) { p.finish(); return; }
    p.addResult(heavyOp(i));
}
```

---

## Summary

Qt 6's **QPromise\<T\> / QFuture\<T\>** pair provides a clean, composable concurrency model:

**QPromise\<T\>** — producer control
- `start()` / `finish()` mark the lifetime of a async operation
- `addResult()` delivers values; `setException()` signals failure
- `setProgressRange()` / `setProgressValue()` power UI progress bars
- `isCanceled()` lets producers respect consumer-side cancellation

**QFuture\<T\>** — consumer API
- `.then(context, fn)` chains transformations in a type-safe pipeline
- `.onFailed(context, fn)` handles exceptions propagated through the chain
- Returning a `QFuture<U>` from `.then()` automatically flattens the chain
- `QtFuture::whenAll` / `whenAny` compose multiple independent futures

**C++20 Coroutines via QCoro**
- Any `QFuture<T>` becomes directly `co_await`-able
- Eliminates nesting: sequential async logic reads like synchronous code
- `QCoro::Task<T>` implicitly converts to `QFuture<T>` for non-coroutine callers
- `QCoro::connect()` wraps coroutine lambdas as ordinary Qt slots

Together these tools let Qt 6 applications achieve **fine-grained concurrency without raw thread management**, **structured error propagation**, and **readable async logic** — all within the existing Qt event-loop model.

---

*Qt version: Qt 6.5+ | QCoro version: 0.9+ | C++ standard: C++20*