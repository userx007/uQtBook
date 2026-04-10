# 05. Memory Management & Object Ownership in Qt/QML

1. **QObject Parent–Child Model** — how the object tree works, with ASCII hierarchy diagrams and re-parenting examples.
2. **Parent-Owned Heap Objects** — the rules for manual vs. automatic deletion, including a re-parenting scenario showing orphaned objects.
3. **Smart Pointers** — each of the three Qt smart pointers gets its own section with an ASCII lifetime/reference-count diagram, a full C++ example, and guidance on when to choose it. A decision-tree diagram ties them together.
4. **QML Engine Ownership** — `CppOwnership` vs. `JavaScriptOwnership`, `setObjectOwnership()`, the automatic rules for `Q_INVOKABLE` return values, QML-side usage, and the `QSharedPointer` + QML pattern.
5. **Rules Summary Table** — a quick-reference ASCII table covering all scenarios.
6. **Pitfalls & Best Practices** — double-delete via mixed ownership, deleting JS-owned objects from C++, returning stack objects, and a checklist.
7. **Summary** — a prose wrap-up of the key principles.

---

## Table of Contents

1. [Introduction](#introduction)
2. [The QObject Parent–Child Ownership Model](#1-the-qobject-parentchild-ownership-model)
3. [Parent-Owned Heap Objects](#2-parent-owned-heap-objects)
4. [Smart Pointers in Qt](#3-smart-pointers-in-qt)
   - QScopedPointer
   - QSharedPointer
   - QWeakPointer
5. [Transferring Ownership to the QML Engine](#4-transferring-ownership-to-the-qml-engine)
6. [Ownership Rules Summary Table](#5-ownership-rules-summary-table)
7. [Common Pitfalls and Best Practices](#6-common-pitfalls-and-best-practices)
8. [Summary](#summary)

---

## Introduction

Qt provides a rich, layered memory management system that goes well beyond raw C++ `new`/`delete`.
Understanding it is essential for writing leak-free applications, especially when C++ objects are
exposed to the QML engine. Qt's approach combines three complementary strategies:

- **Parent–child object trees** — `QObject` parents automatically delete their children.
- **Smart pointers** — `QScopedPointer`, `QSharedPointer`, and `QWeakPointer` bring RAII semantics
  to heap-allocated Qt objects.
- **QML engine ownership** — objects passed to QML may have their lifetime controlled by the
  JavaScript garbage collector, with explicit rules governing when that transfer occurs.

---

## 1. The QObject Parent–Child Ownership Model

Every `QObject` can have a *parent*. When a parent is destroyed, it walks its list of children and
deletes each one. This creates a tree of objects whose lifetimes are tied to the root.

```
QObject tree (ASCII)
=====================

  QMainWindow  (root, stack or heap)
       |
       +------ QMenuBar
       |
       +------ QWidget (central)
                   |
                   +------ QVBoxLayout
                                |
                                +------ QPushButton  "OK"
                                |
                                +------ QPushButton  "Cancel"

  When QMainWindow is destroyed:
    -> QMenuBar deleted
    -> QWidget (central) deleted
         -> QVBoxLayout deleted
              -> QPushButton "OK"    deleted
              -> QPushButton "Cancel" deleted
```

**Key rule:** only pass a parent pointer in the constructor — do **not** call `delete` on children
manually unless you deliberately want to remove them early.

```cpp
#include <QApplication>
#include <QMainWindow>
#include <QPushButton>
#include <QVBoxLayout>
#include <QWidget>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // QMainWindow on the stack — no 'new', no 'delete' needed for children
    QMainWindow window;
    window.resize(400, 300);

    QWidget *central = new QWidget(&window);   // parent = &window
    window.setCentralWidget(central);

    QVBoxLayout *layout = new QVBoxLayout(central); // parent = central

    QPushButton *ok     = new QPushButton("OK",     central);
    QPushButton *cancel = new QPushButton("Cancel", central);

    layout->addWidget(ok);
    layout->addWidget(cancel);

    window.show();
    return app.exec();
    // window goes out of scope → destructor runs →
    //   central deleted → layout deleted → ok deleted → cancel deleted
}
```

---

## 2. Parent-Owned Heap Objects

The parent-owns-children pattern is the most common Qt idiom. A few rules apply:

| Situation | What to do |
|---|---|
| Object created with a parent | Let the parent delete it; never `delete` manually. |
| Object re-parented (`setParent`) | New parent takes ownership. |
| Object removed from parent (`setParent(nullptr)`) | Caller is now responsible for deletion. |
| Widget added to layout | Layout does **not** take ownership; the parent widget does. |

### Example — re-parenting and manual deletion

```cpp
#include <QObject>
#include <QDebug>

class Sensor : public QObject
{
    Q_OBJECT
public:
    explicit Sensor(const QString &name, QObject *parent = nullptr)
        : QObject(parent), m_name(name)
    {
        qDebug() << "Sensor created:" << m_name;
    }

    ~Sensor() override
    {
        qDebug() << "Sensor destroyed:" << m_name;
    }

private:
    QString m_name;
};

void demonstrateParenting()
{
    QObject controller;                              // stack object, acts as root

    // Both sensors are owned by &controller
    auto *temp    = new Sensor("Temperature", &controller);
    auto *humidity = new Sensor("Humidity",   &controller);

    // Detach 'humidity' — controller no longer owns it
    humidity->setParent(nullptr);

    // controller goes out of scope here:
    //   ~QObject() deletes temp ("Temperature" destroyed)
    //   humidity is NOT deleted — potential leak if we forget below

    delete humidity;   // We must delete it ourselves
}
```

### ASCII diagram — re-parenting

```
Before setParent(nullptr):          After setParent(nullptr):

  controller                          controller
      |                                   |
      +-- temp                            +-- temp
      |
      +-- humidity                    humidity  <-- orphan, caller's responsibility
```

---

## 3. Smart Pointers in Qt

Qt provides three smart pointer templates specifically designed to work with Qt's object model.
They complement (and sometimes replace) the parent–child mechanism for non-`QObject` objects or
for situations where ownership must be expressed precisely in the type system.

---

### 3.1 QScopedPointer

`QScopedPointer<T>` is the Qt equivalent of `std::unique_ptr`. It owns a single heap object and
deletes it when the `QScopedPointer` itself goes out of scope. It is **non-copyable** and
**non-movable** (unlike `std::unique_ptr`).

```
QScopedPointer lifetime
========================

  { // enter scope
    QScopedPointer<Worker> w(new Worker);

    w->doWork();           // normal use via ->

  } // leave scope
    |
    v
  ~QScopedPointer() called
    |
    v
  delete Worker   <-- automatic, even if exception thrown
```

```cpp
#include <QScopedPointer>
#include <QDebug>

class Worker
{
public:
    Worker()  { qDebug() << "Worker created"; }
    ~Worker() { qDebug() << "Worker destroyed"; }

    void doWork() { qDebug() << "Working..."; }
};

void processData()
{
    QScopedPointer<Worker> worker(new Worker);

    worker->doWork();

    if (worker.isNull()) {
        qDebug() << "No worker!";
    }

    // worker.reset(new Worker);  // replaces (deletes old, owns new)
    // worker.take();             // releases ownership — caller must delete

} // Worker automatically deleted here
```

**When to use:** Function-scope ownership of a single non-`QObject`, or as a class member to
express "this class solely owns this resource".

---

### 3.2 QSharedPointer

`QSharedPointer<T>` implements reference-counted shared ownership — the pointed-to object is
deleted when the *last* `QSharedPointer` referring to it is destroyed. It is copyable; each copy
increments the reference count.

```
QSharedPointer reference count
================================

  QSharedPointer<Config> a(new Config);    refcount = 1
        |
        +---copy---> QSharedPointer<Config> b = a;   refcount = 2
                           |
                           +---copy---> QSharedPointer<Config> c = b;  refcount = 3

  a destroyed  -->  refcount = 2
  b destroyed  -->  refcount = 1
  c destroyed  -->  refcount = 0  -->  delete Config
```

```cpp
#include <QSharedPointer>
#include <QDebug>
#include <QList>

class Config : public QObject
{
    Q_OBJECT
public:
    explicit Config(const QString &path, QObject *parent = nullptr)
        : QObject(parent), m_path(path)
    {
        qDebug() << "Config loaded from" << path;
    }

    ~Config() override { qDebug() << "Config destroyed"; }

    QString path() const { return m_path; }

private:
    QString m_path;
};

// Multiple subsystems share the same Config instance
class SubsystemA
{
public:
    explicit SubsystemA(QSharedPointer<Config> cfg) : m_config(cfg) {}
    void printPath() { qDebug() << "A uses:" << m_config->path(); }

private:
    QSharedPointer<Config> m_config;
};

class SubsystemB
{
public:
    explicit SubsystemB(QSharedPointer<Config> cfg) : m_config(cfg) {}
    void printPath() { qDebug() << "B uses:" << m_config->path(); }

private:
    QSharedPointer<Config> m_config;
};

void runApplication()
{
    QSharedPointer<Config> cfg = QSharedPointer<Config>::create("/etc/app.conf");

    {
        SubsystemA a(cfg);   // refcount: 2
        SubsystemB b(cfg);   // refcount: 3

        a.printPath();
        b.printPath();

    } // a and b destroyed, refcount back to 1

    qDebug() << "Config still alive, refcount = 1";

} // cfg destroyed, refcount = 0 → Config deleted
```

**Important:** Never mix `QSharedPointer` with Qt parent ownership on the **same** object. If a
`QObject` has a parent, the parent may delete it while `QSharedPointer` still holds a reference,
causing a double-delete. Pass `nullptr` as parent when using `QSharedPointer`.

---

### 3.3 QWeakPointer

`QWeakPointer<T>` is a non-owning observer of a `QSharedPointer`-managed object. It does not
affect the reference count. To use the object, you must promote it to a `QSharedPointer` via
`lock()` (or `toStrongRef()`), which returns a null pointer if the object has already been deleted.

```
QWeakPointer — observer pattern
=================================

  QSharedPointer<Session> strong(new Session);   refcount = 1
           |
           +----QWeakPointer<Session> weak = strong;   refcount still 1

  // Later, try to use it:
  if (auto locked = weak.lock()) {        // promotes to strong ref
      locked->sendData();                 // safe
  } else {
      // Session was already deleted
  }

  strong.reset();   // refcount = 0 → Session deleted
                    // weak.lock() now returns null
```

```cpp
#include <QSharedPointer>
#include <QWeakPointer>
#include <QDebug>

class Session : public QObject
{
    Q_OBJECT
public:
    Session()  { qDebug() << "Session opened"; }
    ~Session() { qDebug() << "Session closed"; }
    void sendData(const QByteArray &data) { Q_UNUSED(data) qDebug() << "Data sent"; }
};

class NetworkManager
{
public:
    void setSession(QSharedPointer<Session> s) { m_session = s; }

    void transmit(const QByteArray &data)
    {
        // Attempt to promote weak ref to strong ref
        if (QSharedPointer<Session> s = m_session.lock()) {
            s->sendData(data);
        } else {
            qWarning() << "Session expired — data dropped";
        }
    }

private:
    QWeakPointer<Session> m_session;   // does not keep Session alive
};

void networkDemo()
{
    NetworkManager mgr;

    {
        QSharedPointer<Session> session = QSharedPointer<Session>::create();
        mgr.setSession(session);

        mgr.transmit("Hello");          // succeeds: session alive

    } // session destroyed here

    mgr.transmit("World");              // prints "Session expired"
}
```

**Typical use-cases for `QWeakPointer`:**
- Breaking reference cycles between `QSharedPointer` objects.
- Caching: hold a weak reference; upgrade to strong only if the object is still alive.
- Observer relationships where the observer must not prolong the observed object's lifetime.

---

### Smart Pointer Comparison (ASCII)

```
Qt Smart Pointer Decision Tree
================================

  Do you need shared ownership?
         |
        YES --> QSharedPointer<T>
         |       Need a non-owning observer? --> QWeakPointer<T>
         |
        NO
         |
  Is it function-scope or single-owner class member?
         |
        YES --> QScopedPointer<T>   (or std::unique_ptr for non-Qt types)
         |
        NO
         |
  Does the object have a QObject parent?
         |
        YES --> Use Qt parent-child; no smart pointer needed
         |
        NO
         |
         --> Manual new/delete (rare; prefer one of the above)
```

---

## 4. Transferring Ownership to the QML Engine

When C++ objects are exposed to QML, ownership can be on either side:

```
Ownership modes
=================

  C++ Side                          QML/JS Engine Side
  --------                          ------------------

  QQmlEngine::CppOwnership          QQmlEngine::JavaScriptOwnership
  - C++ is responsible for          - QML garbage collector is
    the object's lifetime.            responsible.
  - QML will not delete it.         - Object deleted when no more
  - DEFAULT for objects with          JS references exist.
    a QObject parent.               - DEFAULT for objects returned
                                      from Q_INVOKABLE methods or
                                      context properties without
                                      a parent.
```

### 4.1 setObjectOwnership — explicit control

```cpp
#include <QQmlEngine>
#include <QObject>
#include <QDebug>

class DataModel : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit DataModel(QObject *parent = nullptr)
        : QObject(parent), m_count(0) {}

    int count() const { return m_count; }

signals:
    void countChanged();

public slots:
    void increment() { ++m_count; emit countChanged(); }

private:
    int m_count;
};

// --- Scenario A: C++ retains ownership ---
void exposeToCppOwned(QQmlEngine &engine)
{
    DataModel *model = new DataModel;   // no parent

    // Explicitly tell QML: C++ owns this, do not GC it
    QQmlEngine::setObjectOwnership(model, QQmlEngine::CppOwnership);

    engine.rootContext()->setContextProperty("dataModel", model);
    // model must be deleted by C++ eventually
}

// --- Scenario B: Transfer to QML GC ---
void exposeToQmlOwned(QQmlEngine &engine)
{
    DataModel *model = new DataModel;   // no parent

    // QML GC will delete this when no QML code holds a reference
    QQmlEngine::setObjectOwnership(model, QQmlEngine::JavaScriptOwnership);

    engine.rootContext()->setContextProperty("tempModel", model);
    // Do NOT delete model in C++ — QML engine will do it
}
```

### 4.2 Objects returned from Q_INVOKABLE

When a `Q_INVOKABLE` method returns a raw `QObject*`, Qt applies ownership rules automatically:

```cpp
#include <QObject>
#include <QQmlEngine>

class ObjectFactory : public QObject
{
    Q_OBJECT

public:
    explicit ObjectFactory(QObject *parent = nullptr) : QObject(parent) {}

    // Case 1: Returned object has NO parent.
    // Qt will assign JavaScriptOwnership automatically.
    Q_INVOKABLE QObject *createOrphan()
    {
        QObject *obj = new QObject;
        // QML GC takes ownership — do NOT delete in C++
        return obj;
    }

    // Case 2: Returned object HAS a parent.
    // Qt assigns CppOwnership; parent controls lifetime.
    Q_INVOKABLE QObject *createOwned()
    {
        QObject *obj = new QObject(this);   // parent = factory
        return obj;
        // 'obj' lives as long as 'this' (the factory)
    }

    // Case 3: Explicitly keep C++ ownership of a parentless object.
    Q_INVOKABLE QObject *createPinned()
    {
        QObject *obj = new QObject;
        QQmlEngine::setObjectOwnership(obj, QQmlEngine::CppOwnership);
        m_pinned.append(obj);               // store to manage lifetime
        return obj;
    }

private:
    QList<QObject *> m_pinned;
};
```

### 4.3 QML-side usage pattern

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    id: root
    width: 640; height: 480; visible: true

    // dataModel is a CppOwnership context property set in C++
    Text {
        text: "Count: " + dataModel.count
        anchors.centerIn: parent
    }

    Button {
        text: "Increment"
        onClicked: dataModel.increment()
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
    }

    Component.onCompleted: {
        // Creating via factory — QML GC takes JavaScriptOwnership
        var tempObj = objectFactory.createOrphan();
        console.log("Temporary object:", tempObj);
        // When tempObj goes out of JS scope, GC will delete it
    }
}
```

### 4.4 QSharedPointer and QML

`QSharedPointer<T>` does not integrate directly with `QQmlEngine`'s ownership tracking. The
recommended pattern when sharing objects between C++ and QML is:

```cpp
// Register as a context property using raw pointer;
// keep QSharedPointer alive in C++ to control lifetime.

class AppController : public QObject
{
    Q_OBJECT
public:
    explicit AppController(QQmlEngine *engine, QObject *parent = nullptr)
        : QObject(parent)
    {
        m_model = QSharedPointer<DataModel>::create();

        // Transfer raw pointer to QML; retain shared ownership in C++
        QQmlEngine::setObjectOwnership(m_model.data(), QQmlEngine::CppOwnership);
        engine->rootContext()->setContextProperty("appModel", m_model.data());
    }

private:
    QSharedPointer<DataModel> m_model;   // keeps DataModel alive
};
```

---

## 5. Ownership Rules Summary Table

```
+---------------------------+--------------------+----------------------------------+
| Situation                 | Default Ownership  | Notes                            |
+---------------------------+--------------------+----------------------------------+
| QObject with parent       | CppOwnership       | Parent deletes on destruction    |
| QObject without parent    |                    |                                  |
|  - set as context prop.   | CppOwnership       | Caller must delete               |
|  - returned Q_INVOKABLE   | JavaScriptOwnership| QML GC deletes                   |
+---------------------------+--------------------+----------------------------------+
| QScopedPointer            | Scope-bound C++    | Deleted at end of owning scope   |
| QSharedPointer            | Shared C++         | Deleted when refcount reaches 0  |
| QWeakPointer              | Non-owning         | Must lock() before use           |
+---------------------------+--------------------+----------------------------------+
| setObjectOwnership(Cpp)   | CppOwnership       | QML will never delete            |
| setObjectOwnership(JS)    | JavaScriptOwnership| QML GC may delete anytime        |
+---------------------------+--------------------+----------------------------------+
```

---

## 6. Common Pitfalls and Best Practices

### Pitfall 1 — Double delete via mixed ownership

```
WRONG:                                  RIGHT:
  QSharedPointer<Foo> sp(new Foo);        QSharedPointer<Foo> sp(new Foo);
  sp->setParent(&controller);  ← BAD!    // Leave parent = nullptr
  // controller AND sp both try            sp.reset();  // only safe deletion path
  // to delete Foo → crash
```

```cpp
// WRONG — never give a QSharedPointer-managed object a QObject parent
void wrong()
{
    QObject root;
    QSharedPointer<QObject> sp(new QObject(&root));  // DOUBLE DELETE!
}

// CORRECT — choose one ownership mechanism
void correct()
{
    QObject root;
    QObject *childA = new QObject(&root);              // parent owns it
    QSharedPointer<QObject> sp(new QObject(nullptr));  // shared ptr owns it (no parent)
    Q_UNUSED(childA)
}
```

### Pitfall 2 — Deleting a JavaScriptOwnership object from C++

```cpp
// DANGEROUS — QML GC may have already deleted obj
QObject *obj = engine.rootContext()->contextProperty("tempModel").value<QObject *>();
delete obj;   // potential use-after-free if QML GC ran first
```

### Pitfall 3 — Returning a stack object to QML

```cpp
// WRONG — local variable destroyed immediately after return
Q_INVOKABLE QObject *bad()
{
    QObject obj;       // on the stack!
    return &obj;       // dangling pointer — undefined behaviour
}

// CORRECT — heap allocation
Q_INVOKABLE QObject *good()
{
    return new QObject;   // QML takes JavaScriptOwnership
}
```

### Best Practices

```
Best Practices (ASCII checklist)
==================================

  [x] Prefer parent-child ownership for UI object trees.
  [x] Use QScopedPointer for single-owner, scope-bound resources.
  [x] Use QSharedPointer when multiple subsystems share an object.
  [x] Use QWeakPointer to break cycles or for optional observation.
  [x] Never mix QSharedPointer and QObject parent on the same object.
  [x] Always call setObjectOwnership() explicitly when the default
      is not what you intend.
  [x] When returning raw QObject* from Q_INVOKABLE, document the
      intended ownership in a comment.
  [x] In unit tests, use QSignalSpy + QScopedPointer to ensure
      objects are deleted and signals are emitted correctly.
```

---

## Summary

Qt's memory management philosophy avoids both the tedium of manual `new`/`delete` and the overhead
of pervasive garbage collection. Instead it offers a spectrum of tools:

**Parent–child object trees** are the backbone of Qt's UI layer. Any `QObject` created with a
parent is automatically deleted when that parent is destroyed, making widget hierarchies essentially
self-cleaning. The rule is simple: if you set a parent, let the parent handle deletion.

**QScopedPointer** brings strict single-owner RAII to Qt. It is ideal for short-lived or
tightly-scoped resources and ensures cleanup even in the face of early returns or exceptions.

**QSharedPointer** enables shared ownership with reference counting, making it safe to pass objects
across module boundaries without worrying about which side will delete last. Its companion,
**QWeakPointer**, provides a non-owning handle that gracefully handles the case where the shared
object has been deleted — essential for breaking reference cycles and for observer/cache patterns.

**QML engine ownership** adds a third tier: objects may be controlled by the JavaScript garbage
collector. Qt applies sensible defaults (objects with a parent keep C++ ownership; parentless
objects returned from `Q_INVOKABLE` transfer to JS ownership), but `QQmlEngine::setObjectOwnership`
lets you override these defaults explicitly, which is strongly recommended whenever the situation
is non-trivial.

The golden rule unifying all these mechanisms is: **choose one ownership strategy per object and
never mix them**. Mixing parent-child with `QSharedPointer`, or deleting a
`JavaScriptOwnership` object from C++, leads to double-deletes and use-after-free bugs that are
notoriously difficult to diagnose. Explicit, documented ownership is always preferable to implicit
assumptions.

---

*Document: Qt/QML Series — Chapter 05*
*Topic: Memory Management & Object Ownership*