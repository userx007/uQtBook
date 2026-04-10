# 20. QML Scoping & Context

**What's included:**

- **Lexical vs. Dynamic Scope** — side-by-side comparison table, ASCII tree showing how the lexical look-up chain walks up through parent objects
- **`id` Look-Up** — resolution priority ladder (numbered 1–6), cross-file boundary rules with code examples
- **QQmlContext & Context Properties** — C++ API overview, simple injection example with `setContextProperty`
- **rootContext Injection** — a full working `UserService` C++ class (header + implementation + main.cpp + QML consumer), plus an ASCII architecture diagram showing the C++↔QML boundary
- **Context Chain Inheritance** — child context creation, shadowing behaviour illustrated with an ASCII chain diagram
- **Pitfalls** — all five major dangers (typo names, hidden coupling, testing pain, shadowing, lifetime mismatch) each with code examples and a summary table
- **Best Practices** — `QML_ELEMENT`/`QML_SINGLETON` pattern (Qt 5 and Qt 6 style), `Q_PROPERTY` `NOTIFY` correctness, a head-to-head comparison table
- **Summary** — decision guide in ASCII box form

> **Qt / QML Series — Chapter 20**
> Lexical vs. dynamic scope, id look-up, QQmlContext properties,
> rootContext injection, and the pitfalls of context-property-based architecture.

---

## Table of Contents

1. [Introduction](#1-introduction)
2. [Lexical Scope in QML](#2-lexical-scope-in-qml)
3. [Dynamic Scope in QML](#3-dynamic-scope-in-qml)
4. [The `id` Look-Up Mechanism](#4-the-id-look-up-mechanism)
5. [QQmlContext and Context Properties](#5-qqmlcontext-and-context-properties)
6. [rootContext Injection from C++](#6-rootcontext-injection-from-c)
7. [Context Inheritance and the Context Chain](#7-context-inheritance-and-the-context-chain)
8. [Pitfalls of Context-Property-Based Architecture](#8-pitfalls-of-context-property-based-architecture)
9. [Best Practices and Alternatives](#9-best-practices-and-alternatives)
10. [Summary](#10-summary)

---

## 1. Introduction

QML is a declarative language built on top of JavaScript. Its scoping rules
are a hybrid: *lexical* rules govern most property look-ups, while QML adds
a second, *dynamic* layer through the **QQmlContext** mechanism. Understanding
both layers is essential for writing maintainable Qt applications.

```
  ┌─────────────────────────────────────────────────────────┐
  │                   QML Engine                            │
  │                                                         │
  │   ┌─────────────────┐      ┌──────────────────────┐     │
  │   │  QML File Tree  │      │  Context Chain       │     │
  │   │  (Lexical Scope)│      │  (Dynamic Properties)│     │
  │   │                 │◄────►│                      │     │
  │   │  Component.qml  │      │  rootContext         │     │
  │   │   └─ Item       │      │   └─ child context   │     │
  │   │       └─ Text   │      │       └─ leaf context│     │
  │   └─────────────────┘      └──────────────────────┘     │
  └─────────────────────────────────────────────────────────┘
```

---

## 2. Lexical Scope in QML

**Lexical scope** means that name resolution is determined at *compile time*
based on where the code is written — not where it is called from. This is
the same rule used by C++ and ES6 `let`/`const`.

In QML every object creates a new scope. Inner objects can see outer
objects' properties; outer objects cannot see inner objects' properties.

### 2.1 Example — Basic Lexical Scope

```qml
// LexicalDemo.qml
import QtQuick 2.15

Rectangle {
    id: root
    width: 400
    height: 200

    property string greeting: "Hello from root"

    // Inner Item CAN see root.greeting (outer scope)
    Item {
        id: inner

        Text {
            // Resolves lexically: walks up to Rectangle -> finds 'greeting'
            text: greeting          // ✓  "Hello from root"
            color: "steelblue"
        }
    }

    // root CANNOT access 'inner' properties directly by name —
    // it must use the id "inner" explicitly.
    Text {
        anchors.bottom: parent.bottom
        text: "Width: " + root.width   // ✓  explicit id reference
    }
}
```

### 2.2 ASCII Diagram — Lexical Scope Tree

```
  Rectangle (root)
  ├── property greeting = "Hello from root"
  ├── width, height, color, ...
  │
  └── Item (inner)
      └── Text
          └── text: greeting
                      │
                      │  Lexical look-up chain:
                      │  1. Text scope        → not found
                      │  2. Item scope        → not found
                      └──3. Rectangle scope  → FOUND ✓
```

---

## 3. Dynamic Scope in QML

QML also supports **dynamic scope** through the `QQmlContext` object tree.
Context properties are injected by the C++ side (or by the engine itself)
and become visible inside QML files without any import or explicit
parameter passing.

Think of context properties as a set of *global-ish* names that are
visible inside a particular context (and its children).

### 3.1 Comparison Table

```
  ┌──────────────────┬───────────────────────┬───────────────────────┐
  │ Feature          │ Lexical Scope         │ Dynamic (Context)     │
  ├──────────────────┼───────────────────────┼───────────────────────┤
  │ Resolved at      │ Compile / parse time  │ Run time              │
  │ Defined in       │ QML file itself       │ C++ via QQmlContext   │
  │ Visibility       │ Enclosing QML object  │ Entire context subtree│
  │ Type-safe        │ Yes (Q_PROPERTY)      │ QVariant (weakly typed│
  │ Tooling support  │ Full QtCreator hints  │ Limited               │
  │ Refactor-safe    │ Yes                   │ Fragile (string names)│
  └──────────────────┴───────────────────────┴───────────────────────┘
```

---

## 4. The `id` Look-Up Mechanism

Every QML object may be assigned an `id`. IDs are **lexically scoped to the
component document** — they are not visible outside the file in which they
are declared.

### 4.1 id Resolution Rules

```
  Rule 1:  id must be unique within a component document.
  Rule 2:  id is visible anywhere inside that component document.
  Rule 3:  id is NOT visible in parent documents or sibling files.
  Rule 4:  id look-up has higher priority than context properties.
```

### 4.2 Code Example — id Scope Boundaries

```qml
// ParentView.qml
import QtQuick 2.15

Rectangle {
    id: parentRect    // visible inside ParentView.qml only

    ChildComponent {
        // 'parentRect' is NOT directly accessible here
        // unless passed through a property
        externalColor: parentRect.color   // ✓ same document → OK
    }
}
```

```qml
// ChildComponent.qml
import QtQuick 2.15

Rectangle {
    id: childRoot                     // scoped to this file
    property color externalColor: "white"

    Text {
        // parentRect is NOT in scope here — different document
        // childRoot IS in scope — same document
        color: childRoot.externalColor  // ✓
    }
}
```

### 4.3 id Priority Diagram

```
  Name look-up order for a binding expression:
  ┌────────────────────────────────────────────────────────┐
  │  1. Local object's own properties                      │
  │  2. Enclosing QML object properties (lexical chain)    │
  │  3. id of any object in the same component document    │
  │  4. Context properties (QQmlContext)                   │
  │  5. Attached properties                                │
  │  6. Global JS (Math, Date, etc.)                       │
  └────────────────────────────────────────────────────────┘
         Higher priority  ────────────────►  Lower priority
```

---

## 5. QQmlContext and Context Properties

`QQmlContext` is the C++ class that represents one node in the **context
chain**. It stores a map of name → QVariant pairs. Any QML expression
evaluated inside that context (or a child context) can reference those
names directly.

### 5.1 C++ API Overview

```cpp
// Qt header
#include <QQmlContext>

// Key methods
void    setContextProperty(const QString &name, QObject *value);
void    setContextProperty(const QString &name, const QVariant &value);
QVariant contextProperty(const QString &name) const;
QQmlContext* parentContext() const;
QQmlEngine* engine() const;
```

### 5.2 Simple Context Property Example

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QString>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Inject a plain string into the root context
    engine.rootContext()->setContextProperty("appVersion", QString("2.5.1"));

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true
    width: 400; height: 200
    title: "Context Demo"

    Text {
        anchors.centerIn: parent
        // 'appVersion' comes from the C++ context injection
        text: "Version: " + appVersion    // "Version: 2.5.1"
        font.pixelSize: 20
    }
}
```

---

## 6. rootContext Injection from C++

The most common pattern is to expose C++ objects (models, controllers,
services) to the entire QML layer via `engine.rootContext()`.

### 6.1 Exposing a QObject Subclass

```cpp
// userservice.h
#pragma once
#include <QObject>
#include <QString>

class UserService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString userName READ userName
               WRITE setUserName NOTIFY userNameChanged)
    Q_PROPERTY(bool    loggedIn  READ loggedIn
               NOTIFY loggedInChanged)

public:
    explicit UserService(QObject *parent = nullptr);

    QString userName() const { return m_userName; }
    bool    loggedIn()  const { return m_loggedIn;  }

    Q_INVOKABLE void login(const QString &name, const QString &password);
    Q_INVOKABLE void logout();

signals:
    void userNameChanged();
    void loggedInChanged();

private:
    QString m_userName;
    bool    m_loggedIn = false;

    void setUserName(const QString &name);
};
```

```cpp
// userservice.cpp
#include "userservice.h"
#include <QDebug>

UserService::UserService(QObject *parent) : QObject(parent) {}

void UserService::login(const QString &name, const QString &password)
{
    Q_UNUSED(password)      // simplified — no real auth here
    m_userName  = name;
    m_loggedIn  = true;
    emit userNameChanged();
    emit loggedInChanged();
    qDebug() << "Logged in as" << name;
}

void UserService::logout()
{
    m_userName  = {};
    m_loggedIn  = false;
    emit userNameChanged();
    emit loggedInChanged();
}

void UserService::setUserName(const QString &name)
{
    if (m_userName == name) return;
    m_userName = name;
    emit userNameChanged();
}
```

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "userservice.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Create service and inject into root context
    UserService userService;
    engine.rootContext()->setContextProperty("userService", &userService);

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true; width: 480; height: 300
    title: "Root Context Injection"

    Column {
        anchors.centerIn: parent
        spacing: 16

        Text {
            // Binds to userService.userName — auto-updates on change
            text: userService.loggedIn
                  ? "Welcome, " + userService.userName + "!"
                  : "Not logged in"
            font.pixelSize: 18
        }

        Button {
            text: "Login as Alice"
            onClicked: userService.login("Alice", "secret")
        }

        Button {
            text: "Logout"
            onClicked: userService.logout()
        }
    }
}
```

### 6.2 rootContext Injection — Architecture Diagram

```
  C++ Side                          QML Side
  ─────────────────────────────────────────────────────────
  main()
    │
    ├─ QQmlApplicationEngine
    │   └─ rootContext()
    │       ├── "userService"  ──────────────► userService.userName
    │       ├── "settingsModel"─────────────► settingsModel.theme
    │       └── "appVersion"  ──────────────► appVersion
    │
    └─ engine.load("main.qml")
                                  main.qml
                                    └─ ApplicationWindow
                                        ├─ Text { text: userService.userName }
                                        └─ Button { onClicked: userService.login() }
```

---

## 7. Context Inheritance and the Context Chain

Contexts form a parent-child tree that mirrors the engine/component
hierarchy. A child context inherits all properties from its parent.

### 7.1 Creating Child Contexts

```cpp
// contextchain.cpp  — illustrating manual child contexts
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlComponent>
#include <QQmlContext>
#include <QQuickItem>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Root context — visible application-wide
    QQmlContext *rootCtx = engine.rootContext();
    rootCtx->setContextProperty("globalTitle", QString("My App"));

    // Child context for a specific component instance
    // Useful when the same component is instantiated multiple times
    // with different context data (e.g., list delegates)
    QQmlContext *childCtx = new QQmlContext(rootCtx, &engine);
    childCtx->setContextProperty("instanceName", QString("Instance A"));
    childCtx->setContextProperty("globalTitle",  QString("Overridden!"));
    // Note: 'globalTitle' in childCtx shadows the root value

    QQmlComponent comp(&engine, QUrl(QStringLiteral("qrc:/Widget.qml")));
    QObject *obj = comp.create(childCtx);   // uses childCtx
    Q_UNUSED(obj)

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

### 7.2 Context Chain Look-Up

```
  QQmlContext Chain (look-up goes upward):

  ┌─────────────────────────────────────────────┐
  │ rootContext                                 │
  │   globalTitle = "My App"                    │
  │   userService = <UserService*>              │
  └──────────────────┬──────────────────────────┘
                     │ parent
  ┌──────────────────▼──────────────────────────┐
  │ childContext                                │
  │   instanceName = "Instance A"               │
  │   globalTitle  = "Overridden!"   ← shadows  │
  └──────────────────┬──────────────────────────┘
                     │ parent
  ┌──────────────────▼──────────────────────────┐
  │ QML expression: text: globalTitle           │
  │   Step 1: check childContext  → FOUND       │
  │   Result: "Overridden!"                     │
  └─────────────────────────────────────────────┘

  If not found in childContext, engine walks up to rootContext.
```

---

## 8. Pitfalls of Context-Property-Based Architecture

Context properties are convenient but carry significant risks in larger
applications.

### 8.1 Pitfall 1 — Stringly-Typed Names

Context property names are plain strings. The engine cannot verify them
at compile time. A typo silently produces `undefined`.

```cpp
// C++ — sets "userServiice" (typo)
engine.rootContext()->setContextProperty("userServiice", &svc);
```

```qml
// QML — references "userService" (correct spelling)
// Result: undefined — no error, no warning by default!
text: userService.userName   // silent failure
```

**Detection approach:**

```cpp
// Add to main.cpp for early detection during development
QObject::connect(&engine,
    &QQmlApplicationEngine::warnings,
    [](const QList<QQmlError> &warnings) {
        for (const auto &w : warnings)
            qCritical() << "QML Warning:" << w.toString();
    });
```

### 8.2 Pitfall 2 — Hidden Coupling

Any QML file can access any context property without an explicit import.
This creates invisible dependencies that are impossible to see from the
QML file alone.

```
  ┌──────────────────────────────────────────────┐
  │  What the QML file LOOKS like:               │
  │                                              │
  │  Rectangle {                                 │
  │      Text { text: magicValue }               │  ← Where does
  │  }                                           │    magicValue come from?
  │                                              │    Nobody knows without
  │  No import. No parameter. Pure mystery.      │    reading main.cpp.
  └──────────────────────────────────────────────┘
```

### 8.3 Pitfall 3 — Testing Difficulty

Unit-testing a QML component that depends on context properties requires
re-creating the full C++ context, even if only a tiny part of the
application logic is under test.

```cpp
// test_widget.cpp  — painful setup required for context-dependent QML
void TestWidget::testDisplay()
{
    QQmlEngine engine;
    // Must inject ALL context properties the component might touch
    engine.rootContext()->setContextProperty("userService",    &m_userSvc);
    engine.rootContext()->setContextProperty("settingsModel",  &m_settings);
    engine.rootContext()->setContextProperty("navigationCtrl", &m_nav);
    engine.rootContext()->setContextProperty("themeManager",   &m_theme);
    // ... and so on for every transitive dependency

    QQmlComponent c(&engine, QUrl("qrc:/Widget.qml"));
    // Only NOW can we create the component
    auto *item = qobject_cast<QQuickItem*>(c.create());
    QVERIFY(item != nullptr);
}
```

### 8.4 Pitfall 4 — Name Shadowing

A child context silently shadows a parent context property of the same
name. This is especially dangerous inside dynamically created delegates.

```cpp
// Inside a delegate factory — accidentally shadows a root property
QQmlContext *delegateCtx = new QQmlContext(engine.rootContext());
delegateCtx->setContextProperty("index", 42);   // OK
delegateCtx->setContextProperty("model", data); // "model" may shadow
                                                 // an existing root prop!
```

### 8.5 Pitfall 5 — Lifetime Management

A `QQmlContext` that outlives the objects it references causes dangling
pointer access from QML.

```cpp
// DANGEROUS — context outlives the object it references
{
    UserService localService;   // stack object
    engine.rootContext()->setContextProperty("userService", &localService);
    engine.load(url);
    // localService destroyed here — QML still holds a pointer!
}
// Any QML binding that reads userService.userName → crash or garbage
```

**Safe pattern:**

```cpp
// Always allocate on the heap with appropriate parent/lifetime
auto *service = new UserService(&app);  // owned by app
engine.rootContext()->setContextProperty("userService", service);
```

### 8.6 Summary of Pitfalls

```
  ┌─────────────────────┬──────────────────────────────────────────┐
  │ Pitfall             │ Consequence                              │
  ├─────────────────────┼──────────────────────────────────────────┤
  │ Typo in name        │ Silent undefined, hard to debug          │
  │ Hidden coupling     │ QML files are not self-documenting       │
  │ Testing difficulty  │ Full C++ setup needed for unit tests     │
  │ Name shadowing      │ Wrong data used silently in child ctx    │
  │ Lifetime mismatch   │ Dangling pointer → crash                 │
  │ Global pollution    │ Everything visible everywhere            │
  └─────────────────────┴──────────────────────────────────────────┘
```

---

## 9. Best Practices and Alternatives

### 9.1 Prefer Registered Types over Context Properties

Instead of injecting objects via context, register C++ types with the
QML engine. The QML file then imports them explicitly — making
dependencies visible and enabling tooling support.

```cpp
// main.cpp  — type registration (Qt 5 style)
#include <QQmlEngine>
#include "userservice.h"

// Register as a singleton — one instance, available via import
qmlRegisterSingletonType<UserService>(
    "com.example.services", 1, 0, "UserService",
    [](QQmlEngine *, QJSEngine *) -> QObject* {
        return new UserService();
    }
);
```

```cpp
// Qt 6 style — preferred from Qt 6.0 onward
// In userservice.h, add the QML_ELEMENT macro:
class UserService : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
    // ...
};
```

```qml
// Widget.qml  — explicit, self-documenting import
import QtQuick 2.15
import com.example.services 1.0    // ← dependency is visible!

Text {
    text: UserService.userName     // ← type-checked by Qt Creator
}
```

### 9.2 Use Q_PROPERTY and Signals Correctly

Ensure every property that QML binds to has a `NOTIFY` signal, otherwise
bindings do not update automatically.

```cpp
class AppModel : public QObject
{
    Q_OBJECT
    // ✓  has NOTIFY — binding updates automatically
    Q_PROPERTY(int  count READ count WRITE setCount NOTIFY countChanged)

    // ✗  missing NOTIFY — QML binding updates only once!
    Q_PROPERTY(QString title READ title)

public:
    // ...
signals:
    void countChanged();
};
```

### 9.3 Limit Context Property Usage

When context properties are unavoidable (e.g., for very few global
singletons), keep the set minimal and document them.

```cpp
// Good practice: inject only truly global, long-lived objects
engine.rootContext()->setContextProperty("app",    &appController);
// ↑ One well-known object that acts as the application façade

// Avoid: injecting domain-specific or transient objects
// engine.rootContext()->setContextProperty("currentOrder", &order); // BAD
```

### 9.4 Architecture Comparison

```
  Context Properties          vs.   Registered QML Types
  ─────────────────────────────────────────────────────────
  Injected from C++                 Declared in C++ header
  String-based names                Import statement in QML
  Invisible in QML file             Visible via import
  No tooling support                Full IDE completion
  Hard to unit-test                 Easy to mock/inject
  Risk of silent undefined          Compile-time checking (Qt6)
  Fine for 1-2 global singletons    Preferred for everything else
```

---

## 10. Summary

QML uses a **two-layer scoping model**:

**Lexical scope** mirrors the QML object tree. Each object can access
properties of its ancestors. The `id` mechanism gives named references
within a single component document and takes priority over context
look-up. Ids are not visible across component boundaries — a deliberate
encapsulation boundary.

**Dynamic scope** is provided by `QQmlContext`. The C++ side populates
context properties (name → value pairs) which become visible to any QML
expression evaluated within that context or its children. The `rootContext`
of a `QQmlApplicationEngine` is the most common injection point, making
objects available application-wide.

**Context properties are powerful but dangerous** at scale. Their key
weaknesses are stringly-typed names (silent failures on typos), hidden
coupling (dependencies invisible in the QML file), poor testability
(full C++ setup required), lifetime hazards (dangling pointers on early
destruction), and uncontrolled shadowing in child contexts.

**The recommended modern approach** (especially in Qt 6) is to register
C++ types with `QML_ELEMENT` / `QML_SINGLETON` and use explicit QML
`import` statements. This makes all dependencies self-documenting,
enables IDE tooling and type-checking, and produces components that
can be unit-tested in isolation.

Context properties remain useful for a small number of truly global,
application-lifetime singletons — provided their names are carefully
curated and their C++ objects outlive the engine.

```
  ┌─────────────────────────────────────────────────────────────┐
  │  Decision Guide                                             │
  │                                                             │
  │  Need 1-2 app-wide singletons?                              │
  │    └─► rootContext()->setContextProperty()  ✓ acceptable    │
  │                                                             │
  │  Need type-safety, tooling, testability?                    │
  │    └─► QML_ELEMENT / QML_SINGLETON + import  ✓ preferred    │
  │                                                             │
  │  Need per-instance data in a dynamic delegate?              │
  │    └─► Pass data through Q_PROPERTY on the model  ✓ safe    │
  │        (never create ad-hoc child contexts manually)        │
  └─────────────────────────────────────────────────────────────┘
```

---

*Qt documentation references:*
*`QQmlContext`, `QQmlEngine::rootContext`, `QML_ELEMENT`, `QML_SINGLETON`,*
*Qt Qml — Scope and Naming Resolution (Qt 5/6 official docs)*