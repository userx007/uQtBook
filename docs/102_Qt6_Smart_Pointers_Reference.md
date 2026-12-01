# 102. Qt6 Smart Pointers

**A Comprehensive Developer Reference**  
*Ownership · Lifetimes · Thread Safety · Patterns*

> **Version:** Qt 6.x | C++17/20  
> **See also:** [Qt Smart Pointers (quick guide)](101_Qt_Smart_Pointers.md)  
> **Covers:** `QPointer` · `QSharedPointer` · `QWeakPointer` · `QScopedPointer` · `QSharedDataPointer`

---

## Table of Contents

1. [Introduction](#1-introduction)
2. [QPointer\<T\>](#2-qpointert)
3. [QSharedPointer\<T\>](#3-qsharedpointert)
4. [QWeakPointer\<T\>](#4-qweakpointert)
5. [QScopedPointer\<T\>](#5-qscopedpointert)
6. [QScopedArrayPointer\<T\>](#6-qscopedarraypointert)
7. [QSharedDataPointer\<T\> and Implicit Sharing](#7-qshareddatapointert-and-implicit-sharing)
8. [Qt vs Standard Library Smart Pointers](#8-qt-vs-standard-library-smart-pointers)
9. [Patterns and Anti-Patterns](#9-patterns-and-anti-patterns)
10. [Thread Safety Reference](#10-thread-safety-reference)
11. [Quick Reference Card](#11-quick-reference-card)
12. [Further Reading](#12-further-reading)

---

## 1. Introduction

C++ smart pointers were standardised in C++11, giving developers `std::unique_ptr`, `std::shared_ptr`, and `std::weak_ptr`. Qt has its own family of smart pointer types, some predating the C++ standard and others filling roles that the standard library does not address — most notably safe observation of `QObject` lifetimes and efficient copy-on-write value semantics.

This document covers every smart pointer type shipped with Qt 6, explains the ownership model each implements, lists the real-world scenarios where each one belongs, and provides annotated code examples drawn from typical Qt application and library code.

### 1.1 Why Qt Has Its Own Smart Pointers

Qt's object model has several properties that C++ standard smart pointers do not account for:

- **Parent–child ownership trees.** Any `QObject` may own child objects. When a parent is deleted, all children are recursively destroyed. Standard smart pointers cannot model this pattern cleanly because the parent, not a pointer, is the owner.
- **QObject is non-copyable.** `QObject` is neither copyable nor movable, so it can only ever be handled by pointer. `QSharedPointer` (like `std::shared_ptr`) manages its lifetime without copying the object itself.
- **Observer safety.** GUI code frequently holds references to widgets or other `QObject`s that can be destroyed externally (e.g., a dialog that the user closes). `QPointer` solves this by auto-nullifying on destruction.
- **Implicit sharing (copy-on-write).** Qt value types such as `QString` and `QList` share their internal data until a write occurs. `QSharedDataPointer` is the mechanism that drives this pattern.

### 1.2 Ownership Vocabulary

Throughout this document the following terms are used precisely:

| Term | Meaning |
|---|---|
| **Owner** | The entity responsible for calling `delete` (or triggering destruction) |
| **Exclusive owner** | Exactly one owner; the object is destroyed when that owner goes away |
| **Shared owner** | Reference-counted; the object is destroyed when the last owner goes away |
| **Observer / non-owner** | Holds a reference purely to access the object, without any lifetime responsibility |
| **Weak reference** | A non-owning reference that detects when the object has been destroyed |

---

## 2. QPointer\<T\>

> **Header:** `#include <QPointer>` | **Ownership:** none (observer) | **QObject only**

### 2.1 Purpose and Mechanism

`QPointer` is a guarded, non-owning pointer to a `QObject` subclass. Qt's object destruction infrastructure tracks every live `QObject` and sets all `QPointer`s pointing to it to `nullptr` the moment `delete` is called on the object. This makes dangling-pointer bugs on `QObject`s virtually impossible when `QPointer` is used correctly.

In Qt 6, `QPointer` is built on the same weak-reference machinery as `QWeakPointer` (a reference-counted data block attached to the `QObject`). The overhead is small but not zero — avoid `QPointer` in tight loops where raw pointers suffice.

> ⚠️ **Warning:** `QPointer` does **not** own the object. You must ensure someone else (e.g., a parent `QObject`, a `QSharedPointer`, or manual `delete`) manages the lifetime.

### 2.2 API Summary

| Method / Operator | Description |
|---|---|
| `QPointer<T>(T*)` | Construct from raw pointer (or `nullptr`) |
| `isNull()` / `operator bool()` | Check whether the tracked object is still alive |
| `data()` / `get()` | Return the raw pointer (`nullptr` if destroyed) |
| `operator->()` / `operator*()` | Dereference (undefined behaviour if null) |
| `clear()` | Detach without destroying the object |
| `operator==(QPointer, T*)` | Compare with raw pointer or another `QPointer` |

### 2.3 Use-Case: Storing a Widget Reference Across Async Operations

A very common pattern in GUI code: a background task holds a `QPointer` to the widget that triggered it. If the user closes the widget before the task finishes, the callback simply skips the UI update instead of crashing.

```cpp
// Widget that launches a network request
class SearchWidget : public QWidget {
    Q_OBJECT
public:
    void startSearch(const QString &query) {
        QPointer<SearchWidget> self(this);  // safe observer

        auto *reply = m_networkManager->get(
            QNetworkRequest(buildUrl(query)));

        connect(reply, &QNetworkReply::finished, this, [self, reply]() {
            reply->deleteLater();

            // Widget may have been closed while we were waiting
            if (self.isNull()) return;

            self->m_results->setText(reply->readAll());
        });
    }
private:
    QNetworkAccessManager *m_networkManager = new QNetworkAccessManager(this);
    QLabel               *m_results         = new QLabel(this);
};
```

### 2.4 Use-Case: Optional UI Element Reference

A controller class optionally interacts with a status bar widget that may or may not exist at any given time, depending on which view is active.

```cpp
class AppController : public QObject {
    Q_OBJECT
public:
    void setStatusBar(QStatusBar *bar) {
        m_statusBar = bar;  // QPointer — safe to assign nullptr
    }

    void reportProgress(int percent) {
        if (!m_statusBar) return;  // either nullptr or was destroyed
        m_statusBar->showMessage(
            QStringLiteral("Progress: %1%").arg(percent));
    }

private:
    QPointer<QStatusBar> m_statusBar;
};
```

### 2.5 Use-Case: Breaking Retain Cycles in Signal–Slot Connections

When two objects refer to each other, neither should own the other. Holding the other side through a `QPointer` (member or lambda capture) avoids both ownership cycles and dangling pointers, because the reference never claims ownership and becomes null when the target is destroyed.

```cpp
// Two objects that know about each other — avoid mutual ownership
class Editor;
class Preview : public QWidget {
    Q_OBJECT
public:
    void setEditor(Editor *editor) {
        m_editor = editor;

        // Lambda captures QPointer — does not prolong Editor's life
        connect(editor, &Editor::contentChanged,
                this, [this, editorRef = QPointer<Editor>(editor)]() {
            if (!editorRef) return;
            render(editorRef->content());
        });
    }
private:
    QPointer<Editor> m_editor;
    void render(const QByteArray &data) { /* ... */ }
};
```

### 2.6 Common Mistakes

> ⚠️ **Mistake 1 — Using QPointer as if it owns:**  
> `QPointer<T> p(new T);` — the object has no owner and leaks.

> ⚠️ **Mistake 2 — Dereferencing without checking:**  
> Always call `if (!p)` or `if (p.isNull())` before `p->method()`.

> ⚠️ **Mistake 3 — Assuming QPointer extends the lifetime:**  
> A `QPointer` never keeps the object alive. It works for stack-allocated `QObject`s too (it becomes null when the object goes out of scope), but it does not protect code that is in the middle of using the object when it is deleted.

---

## 3. QSharedPointer\<T\>

> **Header:** `#include <QSharedPointer>` | **Ownership:** shared (ref-counted) | **Any type**

### 3.1 Purpose and Mechanism

`QSharedPointer` provides reference-counted shared ownership of a heap-allocated object. The reference count is atomically incremented on copy and decremented on destruction. When the count reaches zero, the managed object is deleted.

The reference count is stored in a separate control block (similar to `std::shared_ptr`). Use `QSharedPointer<T>::create(args...)` to allocate object and control block in a single allocation — equivalent to `std::make_shared`.

> 💡 **Thread safety:** The reference count modifications are thread-safe (atomic). The **pointed-to data** is NOT protected — you must still synchronise access to the object itself.

### 3.2 API Summary

| Method / Function | Description |
|---|---|
| `QSharedPointer<T>::create(args)` | Preferred construction — single allocation |
| `QSharedPointer<T>(new T(args))` | Construct from raw pointer (two allocations) |
| `data()` / `get()` | Return raw pointer |
| `isNull()` | True if managing no object |
| `reset()` | Release ownership (decrement ref count) |
| `qSharedPointerCast<D>(sp)` | Static downcast (like `std::static_pointer_cast`) |
| `qSharedPointerDynamicCast<D>(sp)` | Dynamic downcast (returns null on failure) |
| `qSharedPointerConstCast<D>(sp)` | Const cast |
| `qSharedPointerObjectCast<D>(sp)` | Qt `qobject_cast` — safe for `QObject` hierarchies |
| `toWeakRef()` | Create a `QWeakPointer` to the same object |

### 3.3 Use-Case: Shared Document Model

Multiple views display the same document. The document lives as long as at least one view is open.

```cpp
// Document model — no QObject parent, shared ownership needed
class Document {
public:
    explicit Document(const QString &path) : m_path(path) {
        load();
    }
    void save() { /* ... */ }
    QString title() const { return m_title; }
private:
    QString m_path, m_title;
    void load() { /* parse file */ }
};

// Factory that caches open documents
class DocumentManager {
public:
    QSharedPointer<Document> open(const QString &path) {
        if (auto it = m_cache.find(path); it != m_cache.end()) {
            if (auto doc = it->toStrongRef()) return doc;
        }
        auto doc = QSharedPointer<Document>::create(path);
        m_cache[path] = doc;  // stored as QWeakPointer — cache doesn't own
        return doc;
    }
private:
    QHash<QString, QWeakPointer<Document>> m_cache;
};

// Two views share the same document
auto &mgr = DocumentManager::instance();
auto doc  = mgr.open("/home/user/report.txt");

auto *view1 = new EditorView(doc, parent);
auto *view2 = new EditorView(doc, parent);
// doc reference count = 3 (mgr cache doesn't count; it's weak)
```

### 3.4 Use-Case: Plugin / Service Lifetime Management

A plugin host loads services that may be consumed by multiple subsystems. The service is kept alive as long as any subsystem holds a reference.

```cpp
class AudioService {
public:
    AudioService()  { qDebug() << "AudioService started"; }
   ~AudioService()  { qDebug() << "AudioService stopped"; }
    void play(const QString &file) { /* ... */ }
};

class PluginHost {
public:
    QSharedPointer<AudioService> acquireAudio() {
        if (!m_audio)
            m_audio = QSharedPointer<AudioService>::create();
        return m_audio;
    }
    void releaseAll() { m_audio.reset(); }
private:
    QSharedPointer<AudioService> m_audio;
};

// Subsystem A and B each get a shared reference
auto audioA = host.acquireAudio();  // ref = 2
auto audioB = audioA;               // ref = 3
audioA.reset();                     // ref = 2
// Service destroyed only after audioB goes out of scope AND the host's own
// reference is dropped (host.releaseAll() or host destruction)
```

### 3.5 Use-Case: Passing to Worker Threads

A `QSharedPointer` can safely be passed to thread-pool tasks, for example via `QtConcurrent::run` or `QtConcurrent::mapped`. The object lives until all threads are finished.

```cpp
#include <QtConcurrent/QtConcurrent>
#include <QImage>
#include <QList>
#include <QSharedPointer>
#include <QString>

struct ImageData {
    QImage  image;
    QString outputPath;
};

void processImages(const QList<QSharedPointer<ImageData>> &items) {
    auto futures = QtConcurrent::mapped(items,
        [](const QSharedPointer<ImageData> &item) -> bool {
            // Each thread owns a shared ref — no race on lifetime
            QImage scaled = item->image.scaled(800, 600, Qt::KeepAspectRatio);
            return scaled.save(item->outputPath);
        });
    futures.waitForFinished();
    // All ImageData objects safely destroyed here
}
```

### 3.6 Casting QSharedPointer

```cpp
class Shape  { public: virtual ~Shape() = default; virtual void draw() = 0; };
class Circle : public Shape { public: void draw() override { /* ... */ } };

QSharedPointer<Shape> shape = QSharedPointer<Circle>::create();

// Static downcast (no runtime check — only when type is certain)
auto circle = qSharedPointerCast<Circle>(shape);

// Dynamic downcast (returns null QSharedPointer on type mismatch)
auto maybeCircle = qSharedPointerDynamicCast<Circle>(shape);
if (maybeCircle) {
    maybeCircle->draw();
}

// For QObject hierarchies, prefer the qobject_cast wrapper:
QSharedPointer<QWidget> widget = ...;
auto button = qSharedPointerObjectCast<QPushButton>(widget);
```

> ⚠️ **Never mix raw and shared ownership.** Do not hold a raw `T*` from a `QSharedPointer` and then create a second `QSharedPointer` from that raw pointer — this creates two independent ref counts and leads to double-free.

---

## 4. QWeakPointer\<T\>

> **Header:** `#include <QSharedPointer>` | **Ownership:** none (observer of QSharedPointer) | **Any type**

### 4.1 Purpose and Mechanism

`QWeakPointer` is the non-owning counterpart to `QSharedPointer`. It holds a reference to the shared control block without incrementing the strong reference count. You must promote it to a `QSharedPointer` via `toStrongRef()` (or `lock()`) before accessing the object — this atomically verifies the object is still alive and increments the ref count for the duration of access.

> 💡 **QWeakPointer vs QPointer:** `QWeakPointer` works with **any type** managed by `QSharedPointer`; `QPointer` works only with `QObject`s and does not require shared ownership at all.

### 4.2 API Summary

| Method | Description |
|---|---|
| `QWeakPointer<T>(sharedPtr)` | Construct from a `QSharedPointer` |
| `toStrongRef()` / `lock()` | Promote to `QSharedPointer` (null if object gone) |
| `isNull()` | True if the tracked object no longer exists |
| `clear()` | Detach from the shared object |

### 4.3 Use-Case: Cache with Automatic Eviction

A cache stores weak references. If no one else holds a strong reference the entry is naturally evicted with zero bookkeeping.

```cpp
class TextureCache {
public:
    QSharedPointer<Texture> get(const QString &name) {
        auto it = m_cache.find(name);
        if (it != m_cache.end()) {
            auto tex = it->toStrongRef();
            if (tex) return tex;     // still alive — cache hit
            m_cache.erase(it);       // stale — evict
        }
        auto tex = QSharedPointer<Texture>::create(name);
        m_cache.insert(name, tex.toWeakRef());
        return tex;
    }
    int cachedCount() const { return m_cache.size(); }

private:
    QHash<QString, QWeakPointer<Texture>> m_cache;
};
```

### 4.4 Use-Case: Observer Pattern Without Ownership

An event aggregator collects listeners. Listeners unregister automatically when destroyed because the aggregator uses `QWeakPointer` and skips null entries on dispatch.

```cpp
class EventAggregator {
public:
    void subscribe(const QSharedPointer<IEventListener> &listener) {
        m_listeners.append(listener.toWeakRef());
    }

    void publish(const AppEvent &event) {
        m_listeners.removeIf([](const QWeakPointer<IEventListener> &w) {
            return w.isNull();  // prune dead listeners
        });
        for (auto &weak : m_listeners) {
            if (auto listener = weak.toStrongRef())
                listener->onEvent(event);
        }
    }

private:
    QList<QWeakPointer<IEventListener>> m_listeners;
};
```

---

## 5. QScopedPointer\<T\>

> **Header:** `#include <QScopedPointer>` | **Ownership:** exclusive, non-transferable | **Any type**

### 5.1 Purpose and Mechanism

`QScopedPointer` provides scope-bound exclusive ownership of a heap-allocated object. The object is deleted at the end of the scope (RAII). Unlike `std::unique_ptr`, `QScopedPointer` is **neither copyable nor movable** — ownership can never be transferred.

A second template parameter `Cleanup` controls deletion policy. The default is `QScopedPointerDeleter` (calls `delete`). Other built-ins:

| Cleanup Policy | Calls |
|---|---|
| `QScopedPointerDeleter` (default) | `delete` |
| `QScopedPointerArrayDeleter` | `delete[]` |
| `QScopedPointerPodDeleter` | `free()` |
| `QScopedPointerDeleteLater` | `deleteLater()` — for `QObject`s on an event loop |

> ⚠️ **Prefer `std::unique_ptr` for new code.** `QScopedPointer` cannot be moved, which makes it unsuitable as a class member that needs to be returned from a factory or transferred to another container. `std::unique_ptr` is strictly more expressive.

### 5.2 API Summary

| Method | Description |
|---|---|
| `QScopedPointer<T>(T*)` | Construct from raw pointer |
| `data()` / `get()` | Access raw pointer without releasing ownership |
| `take()` | Release ownership (caller must `delete`) |
| `reset(T*)` | Replace managed object |
| `isNull()` | True if managing `nullptr` |
| `operator->()` / `operator*()` | Dereference |
| `swap(other)` | Swap with another `QScopedPointer` |

### 5.3 Use-Case: Exception-Safe Resource Acquisition

Acquire an expensive resource on the heap; ensure it is released even if the function throws.

```cpp
bool parseConfiguration(const QString &path) {
    QScopedPointer<QFile> file(new QFile(path));
    if (!file->open(QIODevice::ReadOnly)) {
        qWarning() << "Cannot open" << path;
        return false;
    }

    QScopedPointer<XmlParser> parser(new XmlParser(file.data()));
    // Both file and parser are destroyed in reverse order at scope exit,
    // even if an exception propagates out of processNode().
    while (parser->hasNext()) {
        processNode(parser->next());  // may throw
    }
    return true;
}
```

### 5.4 Use-Case: Pimpl Idiom

The pointer-to-implementation (Pimpl) idiom hides private members in a separate class, reducing compilation dependencies and stabilising the ABI. `QScopedPointer` is the classic Qt way to manage the private object.

```cpp
// serialport.h  — public header
class SerialPortPrivate;
class SerialPort : public QObject {
    Q_OBJECT
public:
    explicit SerialPort(QObject *parent = nullptr);
    ~SerialPort() override;  // must be defined in .cpp where Private is complete

    bool       open(const QString &device, int baud);
    QByteArray readAll();

private:
    // Not named d_ptr: QObject already has its own protected d_ptr (Qt's own classes
    // derive their private class from QObjectPrivate), so Q_DECLARE_PRIVATE is not used here.
    QScopedPointer<SerialPortPrivate> d;
};

// serialport.cpp  — implementation
class SerialPortPrivate {
public:
    QString device;
    int     fd = -1;
    // ... all private data
};

SerialPort::SerialPort(QObject *parent)
    : QObject(parent)
    , d(new SerialPortPrivate)
{}

// Destructor defined here so QScopedPointer sees complete SerialPortPrivate
SerialPort::~SerialPort() = default;
```

### 5.5 Custom Deleters

```cpp
// Custom deleter for a C API handle
struct SslContextDeleter {
    static void cleanup(SSL_CTX *ctx) {
        if (ctx) SSL_CTX_free(ctx);
    }
};

QScopedPointer<SSL_CTX, SslContextDeleter> ctx(SSL_CTX_new(TLS_method()));
// SSL_CTX_free() called automatically at end of scope

// Built-in: deleteLater for QObjects on a QEventLoop
QScopedPointer<QDialog, QScopedPointerDeleteLater> dlg(new QDialog);
dlg->exec();
// dlg->deleteLater() is called here — safe for event-loop cleanup
```

---

## 6. QScopedArrayPointer\<T\>

> **Header:** `#include <QScopedPointer>` | **Ownership:** exclusive, non-transferable | **Array types**

### 6.1 Purpose

`QScopedArrayPointer<T>` is a subclass of `QScopedPointer` (with the array deleter) for heap-allocated arrays. It calls `delete[]` on destruction and provides `operator[]` for indexed access. In practice, prefer `std::vector` or `QList` for most use-cases; `QScopedArrayPointer` is most useful when interfacing with C APIs that return `new[]`-allocated buffers.

### 6.2 Use-Case: Interoperating with C-Style Buffers

```cpp
// Read a fixed-size binary record from a device
bool readRecord(QIODevice *device, Record *out) {
    const int RECORD_SIZE = 4096;
    QScopedArrayPointer<char> buf(new char[RECORD_SIZE]);

    qint64 n = device->read(buf.data(), RECORD_SIZE);
    if (n != RECORD_SIZE) return false;

    return Record::deserialise(buf.data(), n, out);
    // buf deleted via delete[] here
}
```

---

## 7. QSharedDataPointer\<T\> and Implicit Sharing

> **Header:** `#include <QSharedData>` | **Ownership:** copy-on-write shared | **QSharedData subclasses only**

### 7.1 Purpose and Mechanism

Implicit sharing (also called copy-on-write, or CoW) is a Qt-wide idiom applied to virtually all of Qt's value types: `QString`, `QByteArray`, `QList`, `QImage`, and many others. Copies of these types are cheap — they share the same data until one copy is written to, at which point that copy silently detaches and makes its own version of the data.

`QSharedDataPointer<T>` is the mechanism that implements this. `T` must inherit `QSharedData`, which provides the atomic reference count. `QSharedDataPointer` automatically calls `detach()` when a non-const member of `T` is accessed through `operator->`, making the write-path transparent.

> 💡 **Use `QExplicitlySharedDataPointer` when:** you want to control detachment manually (e.g., the data structure has both mutating and non-mutating APIs that are hard to express through const correctness alone). Call `detach()` explicitly before any write.

### 7.2 Implementing an Implicitly Shared Value Type

```cpp
#include <QColor>
#include <QList>
#include <QSharedData>
#include <QSharedDataPointer>
#include <QString>

// Step 1: The private data class — inherits QSharedData
class PaletteData : public QSharedData {
public:
    QString       name;
    QList<QColor> colours;
    int           version = 1;
};

// Step 2: The public value class
class Palette {
public:
    Palette()                          : d(new PaletteData) {}
    Palette(const Palette &)            = default;  // shallow copy — shared data
    Palette &operator=(const Palette &) = default;
    ~Palette()                          = default;

    // Const accessors — do NOT detach
    QString name()       const { return d->name; }
    int     version()    const { return d->version; }
    int     colourCount() const { return d->colours.size(); }
    QColor  colour(int i) const { return d->colours.at(i); }

    // Mutating accessors — QSharedDataPointer auto-detaches on operator->
    void setName(const QString &n)  { d->name = n; }
    void addColour(const QColor &c) { d->colours.append(c); }
    void setVersion(int v)          { d->version = v; }

    bool operator==(const Palette &o) const {
        return d->name == o.d->name && d->colours == o.d->colours;
    }

private:
    QSharedDataPointer<PaletteData> d;
};
```

### 7.3 Observing Copy-On-Write in Practice

```cpp
Palette a;
a.setName("Solarized");
a.addColour(Qt::yellow);

Palette b = a;   // Shallow copy — both share the same PaletteData
                 // ref count = 2, no heap allocation

b.setName("Solarized Dark");
//   ^^^^ First write to b — detach() is called automatically:
//        PaletteData is deep-copied, ref counts become (a:1, b:1)

qDebug() << a.name();  // "Solarized"       — a untouched
qDebug() << b.name();  // "Solarized Dark"  — b has own copy

// Passing by value to a function that only reads: ZERO allocation
auto printPalette = [](Palette p) {    // p shares data with a
    qDebug() << p.name() << p.colourCount();
};  // p destroyed — ref count drops, no copy ever made
printPalette(a);
```

### 7.4 Use-Case: Value Type for Inter-Thread Data

Because implicit sharing means copies are cheap and isolated after detachment, it is a natural fit for passing data snapshots between threads without locking.

```cpp
// Sensor reading — passed by value across thread boundary
class SensorSnapshot {
public:
    SensorSnapshot() : d(new Data) {}

    double    temperature() const { return d->temp; }
    double    humidity()    const { return d->humidity; }
    QDateTime timestamp()   const { return d->ts; }

    void setTemperature(double v)         { d->temp = v; }
    void setHumidity(double v)            { d->humidity = v; }
    void setTimestamp(const QDateTime &dt) { d->ts = dt; }

private:
    struct Data : QSharedData {
        double    temp = 0.0, humidity = 0.0;
        QDateTime ts;
    };
    QSharedDataPointer<Data> d;
};

// Producer thread creates a snapshot and emits it
void sensorThread() {
    SensorSnapshot snap;
    snap.setTemperature(23.4);
    snap.setHumidity(55.0);
    snap.setTimestamp(QDateTime::currentDateTimeUtc());
    emit newReading(snap);  // passed by value — CoW ensures safety
}

// Consumer receives a copy that shares the data (it detaches only if it writes) — no mutex needed
void onNewReading(SensorSnapshot snap) {
    ui->tempLabel->setText(QString::number(snap.temperature()));
}
```

### 7.5 QExplicitlySharedDataPointer

```cpp
#include <QSharedData>

class MutableBufferData : public QSharedData {
public:
    QByteArray bytes;
};

class MutableBuffer {
public:
    MutableBuffer() : d(new MutableBufferData) {}

    // Caller controls when to detach
    char *rawData() {
        d.detach();  // Explicit — we decide when to copy
        return d->bytes.data();
    }

    const char *constData() const { return d->bytes.constData(); }
    int         size()       const { return d->bytes.size(); }

private:
    QExplicitlySharedDataPointer<MutableBufferData> d;
};
```

---

## 8. Qt vs Standard Library Smart Pointers

### 8.1 Feature Comparison

| Feature | `QPointer` | `QSharedPointer` | `QWeakPointer` | `QScopedPointer` | `unique_ptr` | `shared_ptr` | `weak_ptr` |
|---|---|---|---|---|---|---|---|
| Ownership model | None | Shared | None | Exclusive | Exclusive | Shared | None |
| Auto-nullify on destroy | ✓ (QObject) | n/a | ✓ | n/a | n/a | n/a | via `lock()` |
| Movable | ✓ | ✓ | ✓ | ✗ | ✓ | ✓ | ✓ |
| Custom deleter | ✗ | ✓ | ✗ | ✓ | ✓ | ✓ | ✗ |
| QObject required | ✓ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |
| Copy-on-write | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ | ✗ |
| Thread-safe refcount | n/a | ✓ | ✓ | n/a | n/a | ✓ | ✓ |
| Interop with std | Limited | Limited | Limited | No | Yes | Yes | Yes |

### 8.2 Decision Guide: Which Pointer to Use?

**Use `QPointer<T>` when:**
- You hold a non-owning reference to a `QObject` managed by a parent or another mechanism.
- You need to detect if the object was externally destroyed (async callbacks, optional UI refs).
- You do NOT want to prevent destruction.

**Use `QSharedPointer<T>` when:**
- Multiple independent owners must share a non-`QObject` heap resource.
- Lifetime cannot be determined at compile time.
- You pass the object across thread boundaries and need the last owner to destroy it.

**Use `QWeakPointer<T>` when:**
- You need a non-owning observer of a `QSharedPointer`-managed object.
- Implementing caches or observer lists that should not prevent destruction.

**Use `QScopedPointer<T>` when:**
- Implementing Pimpl in legacy Qt code.
- You need a scope-bound owner and ownership must never be transferred.
- Prefer `std::unique_ptr` for all new code.

**Use `QSharedDataPointer<T>` when:**
- Implementing Qt-style value types with implicit sharing (CoW).
- You want cheap copies with isolation on write.
- Passing data snapshots between threads without mutexes.

---

## 9. Patterns and Anti-Patterns

### 9.1 Pattern: The Shared Pointer Factory

Hide the constructor and provide a named factory function that always returns a `QSharedPointer`. This ensures the object is always managed correctly.

```cpp
class Session {
public:
    // Named constructor — only way to create a Session
    static QSharedPointer<Session> create(const QString &token) {
        return QSharedPointer<Session>(new Session(token));
    }

    QString token() const { return m_token; }

private:
    explicit Session(const QString &t) : m_token(t) {}
    QString m_token;
};

// Usage — cannot accidentally create a raw Session
auto session = Session::create("abc123");
```

### 9.2 Pattern: enable_shared_from_this Equivalent

Sometimes an object needs to pass a `QSharedPointer` to itself (e.g., when registering as a listener). The safe way is to inherit from `QEnableSharedFromThis` (available since Qt 4.6).

```cpp
#include <QEnableSharedFromThis>

class MessageBroker;  // assumed to provide addSource(QSharedPointer<DataSource>)

class DataSource : public QEnableSharedFromThis<DataSource> {
public:
    void registerWithBroker(MessageBroker *broker) {
        // sharedFromThis() returns a QSharedPointer<DataSource> to *this
        broker->addSource(sharedFromThis());
    }
};

// IMPORTANT: the object must already be managed by a QSharedPointer
auto src = QSharedPointer<DataSource>::create();
src->registerWithBroker(broker);  // safe
```

### 9.3 Pattern: Pimpl with std::unique_ptr (Modern Qt)

Modern Qt 6 code increasingly uses `std::unique_ptr` instead of `QScopedPointer` for Pimpl, since `unique_ptr` supports move semantics and integrates with standard library utilities.

```cpp
#include <QObject>
#include <QString>
#include <memory>

class NetworkManagerPrivate;
class NetworkManager : public QObject {
    Q_OBJECT
public:
    explicit NetworkManager(QObject *parent = nullptr);
    ~NetworkManager() override;  // still need out-of-line dtor

    void connectToHost(const QString &host, quint16 port);

private:
    std::unique_ptr<NetworkManagerPrivate> d;
};
```

### 9.4 Anti-Pattern: Mixed Ownership

```cpp
// ❌ WRONG — double free:
QSharedPointer<Foo> sp(new Foo);
Foo *raw = sp.data();
QSharedPointer<Foo> sp2(raw);  // two independent ref counts!

// ✅ CORRECT:
auto sp2 = sp;  // shared ref count, ref = 2
```

### 9.5 Anti-Pattern: QObject Parent + QSharedPointer

> ⚠️ **Do not put a `QSharedPointer`-managed `QObject` under a `QObject` parent.**  
> If the parent destroys the child, and then the last `QSharedPointer` goes out of scope, `delete` is called a second time → undefined behaviour.  
> **Rule:** Use EITHER Qt parent-child ownership OR `QSharedPointer` — never both for the same object.

### 9.6 Anti-Pattern: Unnecessary Shared Ownership

If only one owner ever exists, use `std::unique_ptr` (or `QScopedPointer`). `QSharedPointer` has non-trivial overhead: an extra heap allocation for the control block (unless created with `QSharedPointer<T>::create()`), and atomic ref count operations on every copy/destroy.

---

## 10. Thread Safety Reference

| Pointer Type | Ref Count Thread-Safe? | Object Access Thread-Safe? | Notes |
|---|---|---|---|
| `QPointer` | n/a | No | `QObject` must be accessed on its own thread |
| `QSharedPointer` | Yes (atomic) | No | Protect object data separately with `QMutex` |
| `QWeakPointer` | Yes (atomic) | No | `toStrongRef()` is atomic and safe |
| `QScopedPointer` | n/a | No | Single-owner; sharing across threads is UB |
| `QSharedDataPointer` | Yes (atomic) | Yes (reads) | Write detaches; concurrent reads are safe |

```cpp
// Thread-safe access pattern using QSharedPointer + QMutex
#include <QHash>
#include <QMutex>
#include <QMutexLocker>
#include <QSharedPointer>
#include <QString>

class ThreadSafeConfig {
    struct Data { QHash<QString, QString> map; };
public:
    ThreadSafeConfig() : d(QSharedPointer<Data>::create()) {}

    QString value(const QString &key) const {
        QMutexLocker lock(&m_mutex);
        return d->map.value(key);
    }
    void setValue(const QString &key, const QString &val) {
        QMutexLocker lock(&m_mutex);
        // Copy-on-write by hand: never mutate a Data object that a snapshot()
        // may already have handed out to another thread.
        auto fresh = QSharedPointer<Data>::create(*d);
        fresh->map[key] = val;
        d = fresh;
    }

    // Snapshot for read-only consumption by another thread
    QSharedPointer<const Data> snapshot() const {
        QMutexLocker lock(&m_mutex);
        return d;  // cheap — just increments ref count; the object is never mutated afterwards
    }

private:
    QSharedPointer<Data> d;
    mutable QMutex m_mutex;
};
```

---

## 11. Quick Reference Card

| Pointer | Include | Owns? | QObject only? | Std Equivalent | Movable? |
|---|---|---|---|---|---|
| `QPointer<T>` | `<QPointer>` | No | Yes | `weak_ptr` (roughly) | Yes |
| `QSharedPointer<T>` | `<QSharedPointer>` | Shared | No | `shared_ptr` | Yes |
| `QWeakPointer<T>` | `<QSharedPointer>` | No | No | `weak_ptr` | Yes |
| `QScopedPointer<T>` | `<QScopedPointer>` | Exclusive | No | `unique_ptr` (no move) | No |
| `QScopedArrayPointer<T>` | `<QScopedPointer>` | Exclusive | No | `unique_ptr<T[]>` | No |
| `QSharedDataPointer<T>` | `<QSharedData>` | CoW shared | No | — | Yes |
| `QExplicitlySharedDataPointer<T>` | `<QSharedData>` | CoW shared | No | — | Yes |

---

## 12. Further Reading

- [Qt Documentation — QPointer](https://doc.qt.io/qt-6/qpointer.html)
- [Qt Documentation — QSharedPointer](https://doc.qt.io/qt-6/qsharedpointer.html)
- [Qt Documentation — QScopedPointer](https://doc.qt.io/qt-6/qscopedpointer.html)
- [Qt Documentation — Implicit Sharing](https://doc.qt.io/qt-6/implicit-sharing.html)
- [Qt Documentation — Thread Support in Qt](https://doc.qt.io/qt-6/threads.html)
- [Qt Wiki — API Design Principles: Object Ownership](https://wiki.qt.io/API_Design_Principles#Object_Ownership)
- *Effective Modern C++* (Scott Meyers) — Items 18–22 on `std::unique_ptr` and `std::shared_ptr`

---

*Document generated for Qt 6.x. All examples target C++17. Code snippets are illustrative and may omit includes and error handling for clarity.*
