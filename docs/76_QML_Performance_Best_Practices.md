# 76. QML Performance Best Practices

**1. Binding Recalculation Storms** — explains fan-out dependency graphs with ASCII timeline diagrams, contrasts bad deep-chain bindings with a flat `QtObject` layout pattern, and shows a full C++ `LayoutProvider` that emits all derived signals in one batch.

**2. Asynchronous Image Loading** — compares sync vs async with an ASCII frame-timeline, covers `asynchronous: true`, `sourceSize` (with a memory impact diagram showing the 300× difference), and a complete `QQuickAsyncImageProvider` + `QQuickImageResponse` implementation that runs image decoding on a thread pool.

**3. Delegate Recycling in ListView** — illustrates the delegate pool with an ASCII scroll diagram, shows a lightweight delegate with a lazy `Loader` for detail panels, and a `QAbstractListModel::updateContact()` that emits only the specific roles that changed (avoiding full delegate redraws).

**4. Reducing QML Object Instantiations** — covers `Loader { active: false }` for lazy screens, `Component.createObject` for on-demand dialogs, flattening `Item` hierarchies, `Q_GADGET` value types to avoid `QObject` heap cost, and `TableView { reuseItems: true }`.

Closes with a profiling section and a summary table mapping each technique to its primary gain and the exact API to reach for.


> **Qt / QML Topic Series — Document 76**
> Covers: Binding recalculation storms · Asynchronous image loading · Delegate recycling · Reducing QML object instantiations

---

## Table of Contents

1. [Introduction](#introduction)
2. [Avoiding Binding Recalculation Storms](#1-avoiding-binding-recalculation-storms)
3. [Asynchronous Image Loading](#2-asynchronous-image-loading)
4. [Delegate Recycling in ListView](#3-delegate-recycling-in-listview)
5. [Reducing QML Object Instantiations](#4-reducing-qml-object-instantiations)
6. [Profiling and Measurement Tools](#5-profiling-and-measurement-tools)
7. [Summary](#summary)

---

## Introduction

QML is a declarative language built on top of Qt's C++ engine. Its reactive binding system and
JavaScript integration make it highly productive, but they also introduce performance pitfalls
that are easy to fall into and hard to notice until the UI becomes sluggish. This document
covers the four most impactful best-practice areas for QML performance, each accompanied by
C++ backend code where applicable, QML snippets, and ASCII diagrams illustrating what happens
internally.

---

## 1. Avoiding Binding Recalculation Storms

### What Are Binding Recalculation Storms?

Every QML property binding `width: parent.width * 0.5` registers a dependency. When a
dependency changes, the QML engine re-evaluates the binding and propagates the new value to
all observers. If dozens of properties each depend on a common source, a single change can
trigger a cascade — a **binding storm**.

```
  ASCII: Binding Dependency Graph (BAD — fan-out storm)

          ┌─────────────┐
          │  rootWidth  │  ← ONE property changes
          └──────┬──────┘
       ┌─────────┼──────────┐
       ▼         ▼          ▼
  [colA.w]  [colB.w]   [colC.w]   ← each recalculates
       │         │          │
       ▼         ▼          ▼
  [A1.w]    [B1.w]     [C1.w]     ← cascade continues
  [A2.w]    [B2.w]     [C2.w]     ← 9 evaluations from 1 change
  [A3.w]    [B3.w]     [C3.w]
```

### Root Cause: Intermediate Bindings

The storm is worst when intermediate nodes are themselves bindings, not just final sinks.
Each intermediate binding fires its own change notification, which triggers the next level.

```
  ASCII: Binding Storm Timeline

  t=0   rootWidth changes
         │
  t=1   ├─► colA.width re-evaluates  → emits widthChanged
         ├─► colB.width re-evaluates  → emits widthChanged
         └─► colC.width re-evaluates  → emits widthChanged
                │               │               │
  t=2           ├─► A1,A2,A3    ├─► B1,B2,B3    ├─► C1,C2,C3
                │   re-eval     │   re-eval     │   re-eval
                └───────────────┴───────────────┘
               Total JS evaluations: 3 + 9 = 12  (for only 3 levels)
```

### Bad Pattern

```qml
// BAD: deep binding chains
Rectangle {
    id: root
    width: 800

    Rectangle {
        id: col
        width: root.width / 3          // binding 1

        Rectangle {
            width: col.width - 10      // binding 2, depends on binding 1
            Rectangle {
                width: parent.width / 2  // binding 3, depends on binding 2
            }
        }
    }
}
```

### Good Pattern: Break Chains with Intermediate Properties

```qml
// GOOD: freeze computed values into QtObject properties
QtObject {
    id: layout
    // Compute ONCE; children read these, not each other
    readonly property real columnWidth:  root.width / 3
    readonly property real innerWidth:   columnWidth - 10
    readonly property real halfInner:    innerWidth / 2
}

Rectangle {
    id: root
    width: 800
    Rectangle {
        width: layout.columnWidth          // flat dependency on layout
        Rectangle {
            width: layout.innerWidth       // flat dependency on layout
            Rectangle {
                width: layout.halfInner    // flat dependency on layout
            }
        }
    }
}
```

```
  ASCII: Flat Dependency Graph (GOOD)

          ┌──────────────┐
          │  rootWidth   │  ← changes here
          └──────┬───────┘
                 ▼
          ┌──────────────┐
          │    layout    │  ← re-evaluates 3 properties
          └──┬──────┬────┘
             │      │
    ┌────────▼─┐  ┌─▼──────────┐
    │  colA.w  │  │  colB.w    │  ← all read from layout (no chain)
    └──────────┘  └────────────┘
    Total re-evaluations: 3 + N (flat, N = number of consumers)
```

### C++ Backend: Exposing Computed Layout to QML

```cpp
// layoutprovider.h
#pragma once
#include <QObject>
#include <QtQml/qqml.h>

class LayoutProvider : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(qreal rootWidth  READ rootWidth  WRITE setRootWidth  NOTIFY rootWidthChanged)
    Q_PROPERTY(qreal columnWidth READ columnWidth NOTIFY columnWidthChanged)
    Q_PROPERTY(qreal innerWidth  READ innerWidth  NOTIFY innerWidthChanged)

public:
    explicit LayoutProvider(QObject *parent = nullptr);

    qreal rootWidth()   const { return m_rootWidth; }
    qreal columnWidth() const { return m_rootWidth / 3.0; }
    qreal innerWidth()  const { return columnWidth() - 10.0; }

    void setRootWidth(qreal w);

signals:
    void rootWidthChanged();
    void columnWidthChanged();   // emitted together when root changes
    void innerWidthChanged();

private:
    qreal m_rootWidth = 800.0;
};
```

```cpp
// layoutprovider.cpp
#include "layoutprovider.h"

LayoutProvider::LayoutProvider(QObject *parent) : QObject(parent) {}

void LayoutProvider::setRootWidth(qreal w)
{
    if (qFuzzyCompare(w, m_rootWidth))
        return;
    m_rootWidth = w;
    // Emit all derived signals in ONE go — QML engine batches recalculations
    emit rootWidthChanged();
    emit columnWidthChanged();
    emit innerWidthChanged();
}
```

```qml
// main.qml — consuming the C++ layout object
import QtQuick 2.15
import MyApp 1.0   // registered via QML_ELEMENT

Window {
    LayoutProvider {
        id: layout
        rootWidth: width
    }

    Row {
        Repeater {
            model: 3
            Rectangle {
                width:  layout.columnWidth
                height: 200
                color:  Qt.rgba(index * 0.3, 0.5, 0.8, 1)
            }
        }
    }
}
```

### Key Rules for Binding Hygiene

- Use `readonly property` for derived values so the engine knows they cannot be written externally.
- Group intermediate computations in a `QtObject` or a C++ `QObject`.
- Avoid JavaScript functions in bindings when a pure expression suffices.
- Never bind to a property that is itself bound to another changing property (avoid long chains).
- Use `Binding { when: ... }` to conditionally attach bindings rather than always-on bindings.

---

## 2. Asynchronous Image Loading

### The Problem with Synchronous Image Loading

By default, `Image` in QML blocks the main (GUI) thread while it loads image data from disk or
the network. With large images or slow storage, this causes visible frame drops.

```
  ASCII: Synchronous vs Asynchronous Load

  SYNCHRONOUS (BAD):
  ──────────────────────────────────────────────────────►  time
  │ frame │ frame │ LOAD IMAGE (disk I/O, decode) │ frame │
                  └──────── UI freezes here ───────┘

  ASYNCHRONOUS (GOOD):
  ──────────────────────────────────────────────────────►  time
  │ frame │ frame │ frame │ frame │ frame │ frame │
                  │ load thread: I/O + decode     │
                             └── notify → paint   ┘
```

### QML: Enabling Asynchronous Loading

```qml
Image {
    id: heroImage
    source:        "qrc:/assets/large_photo.jpg"
    asynchronous:  true          // off-thread loading
    smooth:        true
    fillMode:      Image.PreserveAspectFit

    // Show a placeholder while loading
    Rectangle {
        anchors.fill: parent
        color:   "#E0E0E0"
        visible: heroImage.status !== Image.Ready

        BusyIndicator {
            anchors.centerIn: parent
            running: parent.visible
        }
    }
}
```

### Progressive Loading with sourceSize

Loading a 4K image to display at 200×200 pixels wastes memory and CPU. Use `sourceSize` to
request a prescaled version from the image provider.

```qml
Image {
    width:       200
    height:      200
    source:      "image://photos/12345"
    sourceSize:  Qt.size(200, 200)   // request exact resolution
    asynchronous: true
    cache:        true
}
```

```
  ASCII: Memory Impact of sourceSize

  Without sourceSize:         With sourceSize Qt.size(200,200):
  ┌──────────────────────┐    ┌──────────────────────┐
  │  4096 × 3072 px      │    │  200 × 200 px        │
  │  = ~48 MB VRAM       │    │  = ~160 KB VRAM      │
  │  (displayed at 200px)│    │  (displayed at 200px)│
  └──────────────────────┘    └──────────────────────┘
       300× more memory!
```

### C++ Custom Image Provider (Async)

For custom image sources (database blobs, procedural images, network), implement an
asynchronous `QQuickImageProvider`:

```cpp
// asyncimageprovider.h
#pragma once
#include <QQuickAsyncImageProvider>
#include <QThreadPool>
#include <QRunnable>

// Response object — bridges the loader thread to QML
class AsyncImageResponse : public QQuickImageResponse, public QRunnable
{
public:
    AsyncImageResponse(const QString &id, const QSize &requestedSize)
        : m_id(id), m_requestedSize(requestedSize)
    {
        setAutoDelete(false);
    }

    // Called on the loader thread
    void run() override;

    // Called by QML engine on GUI thread after run() finishes
    QQuickTextureFactory *textureFactory() const override
    {
        return QQuickTextureFactory::textureFactoryForImage(m_image);
    }

private:
    QString  m_id;
    QSize    m_requestedSize;
    QImage   m_image;
};

class AsyncImageProvider : public QQuickAsyncImageProvider
{
public:
    QQuickImageResponse *requestImageResponse(
        const QString &id,
        const QSize   &requestedSize) override;
};
```

```cpp
// asyncimageprovider.cpp
#include "asyncimageprovider.h"
#include <QImage>
#include <QPainter>

void AsyncImageResponse::run()
{
    // Simulate loading from disk / network / DB
    QSize sz = m_requestedSize.isValid() ? m_requestedSize : QSize(256, 256);
    m_image  = QImage(sz, QImage::Format_ARGB32);
    m_image.fill(Qt::transparent);

    QPainter p(&m_image);
    p.setBrush(QColor(70, 130, 180));
    p.drawEllipse(m_image.rect().adjusted(4, 4, -4, -4));
    p.setPen(Qt::white);
    p.drawText(m_image.rect(), Qt::AlignCenter, m_id);
    p.end();

    emit finished();  // signals QML engine to call textureFactory()
}

QQuickImageResponse *AsyncImageProvider::requestImageResponse(
    const QString &id, const QSize &requestedSize)
{
    auto *response = new AsyncImageResponse(id, requestedSize);
    QThreadPool::globalInstance()->start(response);
    return response;   // QML takes ownership
}
```

```cpp
// main.cpp — register the provider
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "asyncimageprovider.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Register as "async" → use source: "image://async/<id>"
    engine.addImageProvider("async", new AsyncImageProvider);

    engine.load(QUrl("qrc:/main.qml"));
    return app.exec();
}
```

```qml
// Using the custom async provider in QML
Repeater {
    model: photoIds   // e.g. ["42", "99", "7"]
    Image {
        source:       "image://async/" + modelData
        sourceSize:   Qt.size(128, 128)
        asynchronous: true
        smooth:       true
    }
}
```

---

## 3. Delegate Recycling in ListView

### How ListView Manages Delegates

`ListView` (and `GridView`, `TableView`) uses a **delegate pool**: it creates only as many
delegate instances as fit on screen, then recycles them as the user scrolls. If delegates are
too expensive to create or are not properly recycled, scroll performance degrades.

```
  ASCII: ListView Delegate Pool

  Screen:                    Delegate Pool:
  ┌───────────────┐          ┌──────────────────────────────┐
  │ ┌───────────┐ │          │  ACTIVE (visible on screen)  │
  │ │ Delegate 0│ │          │  [D0] [D1] [D2] [D3] [D4]    │
  │ ├───────────┤ │          ├──────────────────────────────┤
  │ │ Delegate 1│ │          │  POOLED (off-screen, reused) │
  │ ├───────────┤ │          │  [D5] [D6]  ← recycled       │
  │ │ Delegate 2│ │          └──────────────────────────────┘
  │ ├───────────┤ │
  │ │ Delegate 3│ │    Scroll down ↓
  │ ├───────────┤ │
  │ │ Delegate 4│ │    D0 leaves screen → enters pool
  └───────────────┘    D5 from pool → given model[5] data → enters screen
```

### Common Mistake: Creating Objects Inside Delegates

```qml
// BAD: Connections and complex objects inside the delegate
// These are NOT recycled — new instances are created every time!
Component {
    id: badDelegate
    Item {
        width: ListView.view.width
        height: 60

        // These get created on every delegate construction:
        property var expensiveModel: ListModel { /* ... */ }

        Loader {
            // Loader is fine, but loading heavy components synchronously here is bad
            source: "HeavyDetailPanel.qml"   // synchronous + not recycled
        }
    }
}
```

```qml
// GOOD: Keep delegates lightweight; use Loader with asynchronous
Component {
    id: goodDelegate
    Item {
        id: delegateRoot
        width:  ListView.view.width
        height: 60

        // Expand detail panel only when requested, asynchronously
        property bool showDetail: false

        Row {
            anchors { left: parent.left; verticalCenter: parent.verticalCenter }
            spacing: 8

            // Use Image with asynchronous + sourceSize (see section 2)
            Image {
                width:  40; height: 40
                source:       model.avatarUrl
                sourceSize:   Qt.size(40, 40)
                asynchronous: true
                smooth:       true
            }

            Column {
                Text { text: model.name;  font.bold: true }
                Text { text: model.email; color: "#666" }
            }
        }

        // Detail panel: only instantiated on demand
        Loader {
            active:       delegateRoot.showDetail
            asynchronous: true                     // does not block scroll
            source:       "DetailPanel.qml"
            anchors { top: parent.bottom; left: parent.left; right: parent.right }
        }

        MouseArea {
            anchors.fill: parent
            onClicked:    delegateRoot.showDetail = !delegateRoot.showDetail
        }
    }
}
```

### Using `ListView.onAdd` / `ListView.onRemove` Transitions Carefully

Delegate transitions are beautiful but expensive. Use them only for small lists or throttle
their duration:

```qml
ListView {
    model:    contactsModel
    delegate: goodDelegate

    // Keep animations short to avoid frame budget overrun
    add: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120 }
    }
    remove: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 80 }
    }
    // displaced: Transition { ... }   // careful — runs for ALL items on move
}
```

### C++ Model: Minimising Signals from QAbstractListModel

A noisy model that emits `dataChanged` for unchanged rows forces the view to re-render those
delegates.

```cpp
// contactsmodel.h
#pragma once
#include <QAbstractListModel>
#include <QVector>

struct Contact {
    int     id;
    QString name;
    QString email;
    QString avatarUrl;
};

class ContactsModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT

public:
    enum Roles {
        IdRole = Qt::UserRole + 1,
        NameRole,
        EmailRole,
        AvatarUrlRole
    };

    explicit ContactsModel(QObject *parent = nullptr);

    int      rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Efficient update: only emit for roles that actually changed
    Q_INVOKABLE void updateContact(int id, const QString &newName, const QString &newEmail);

private:
    QVector<Contact> m_contacts;
};
```

```cpp
// contactsmodel.cpp
#include "contactsmodel.h"

ContactsModel::ContactsModel(QObject *parent) : QAbstractListModel(parent)
{
    // Seed with test data
    m_contacts = {
        {1, "Alice",   "alice@example.com",   "image://async/1"},
        {2, "Bob",     "bob@example.com",     "image://async/2"},
        {3, "Charlie", "charlie@example.com", "image://async/3"},
    };
}

int ContactsModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_contacts.size();
}

QVariant ContactsModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_contacts.size())
        return {};
    const Contact &c = m_contacts.at(index.row());
    switch (role) {
    case IdRole:        return c.id;
    case NameRole:      return c.name;
    case EmailRole:     return c.email;
    case AvatarUrlRole: return c.avatarUrl;
    }
    return {};
}

QHash<int, QByteArray> ContactsModel::roleNames() const
{
    return {
        {IdRole,        "id"},
        {NameRole,      "name"},
        {EmailRole,     "email"},
        {AvatarUrlRole, "avatarUrl"},
    };
}

void ContactsModel::updateContact(int id, const QString &newName, const QString &newEmail)
{
    for (int i = 0; i < m_contacts.size(); ++i) {
        if (m_contacts[i].id != id) continue;

        QVector<int> changedRoles;

        if (m_contacts[i].name != newName) {
            m_contacts[i].name = newName;
            changedRoles << NameRole;   // only emit for what changed
        }
        if (m_contacts[i].email != newEmail) {
            m_contacts[i].email = newEmail;
            changedRoles << EmailRole;
        }

        if (!changedRoles.isEmpty()) {
            QModelIndex idx = index(i);
            emit dataChanged(idx, idx, changedRoles); // targeted signal
        }
        return;
    }
}
```

### Prefer `displayMarginBeginning` / `displayMarginEnd` Over Large `cacheBuffer`

```qml
ListView {
    // cacheBuffer: 1000   // BAD: creates many off-screen delegates, increasing memory
    cacheBuffer: 160        // GOOD: only one delegate-height worth of preloading
    model: contactsModel
    delegate: goodDelegate
}
```

---

## 4. Reducing QML Object Instantiations

### Why Object Count Matters

Every QML `Item`, `Rectangle`, `Text`, `MouseArea`, etc. allocates memory, registers
properties, and connects to the engine's scene graph. On startup and during dynamic
creation, the object count directly controls how long the first frame takes.

```
  ASCII: Object Tree Cost

  Application loads:
  ┌───────────────────────────────────────────────┐
  │  Window (1)                                   │
  │  └─ StackView (1)                             │
  │     └─ HomeScreen (1)                         │
  │        ├─ Header (1)                          │
  │        │  ├─ Row (1)                          │
  │        │  │  ├─ Image (1) ← logo              │
  │        │  │  └─ Text (1)  ← title             │
  │        │  └─ MouseArea (1) ← menu button      │
  │        └─ ListView (1)                        │
  │           └─ [delegates × N] ← recycled       │
  └───────────────────────────────────────────────┘

  VISIBLE on startup: ~8 objects  ✓
  WRONG: loading ALL screens upfront = 80+ objects  ✗
```

### Pattern 1: Lazy Loading with Loader

```qml
// main.qml — load screens only when first navigated to
ApplicationWindow {
    id: window

    StackView {
        id: stack
        initialItem: homeLoader
    }

    // Screens defined as Loader — NOT instantiated until active = true
    Loader {
        id: homeLoader
        source:     "HomeScreen.qml"   // loaded immediately (initial)
    }

    Loader {
        id: settingsLoader
        active: false                  // NOT created yet
        source: "SettingsScreen.qml"
        asynchronous: true             // when activated, loads off-thread
    }

    Loader {
        id: profileLoader
        active: false
        source: "ProfileScreen.qml"
        asynchronous: true
    }

    function showSettings() {
        settingsLoader.active = true   // create on first use
        stack.push(settingsLoader.item)
    }
}
```

### Pattern 2: Use `Component` + `createObject` for Heavy Dynamic UI

```qml
// Defer creation of popups, dialogs, overlays
Component {
    id: confirmDialogComponent
    ConfirmDialog {
        // ... dialog contents
    }
}

// Only instantiate when the user actually triggers an action
Button {
    text: "Delete"
    onClicked: {
        var dlg = confirmDialogComponent.createObject(window, {
            message: "Are you sure?"
        });
        dlg.accepted.connect(function() { doDelete(); dlg.destroy(); });
        dlg.rejected.connect(function() { dlg.destroy(); });
        dlg.open();
    }
}
```

### Pattern 3: Avoid `Item` Wrappers — Use Layouts Directly

```qml
// BAD: unnecessary Item wrappers inflate the tree
Item {
    Item {
        anchors.fill: parent
        Rectangle { /* ... */ }
    }
}

// GOOD: flatten the hierarchy
Rectangle { /* ... */ }
```

### Pattern 4: Replace Invisible Items with `visible: false` → `Loader { active: false }`

```qml
// BAD: object still exists, consumes memory and binding evaluations
SomeHeavyPanel {
    visible: showPanel   // still in scene graph!
}

// GOOD: object does not exist when not needed
Loader {
    active:  showPanel
    source:  "SomeHeavyPanel.qml"
}
```

### C++ Side: Reducing QObject Overhead with Gadgets

For simple data-carrying objects (no signals/slots needed), prefer `Q_GADGET` over `QObject`:

```cpp
// contactinfo.h — lightweight, no QObject overhead
#pragma once
#include <QObject>
#include <QString>

class ContactInfo
{
    Q_GADGET
    QML_VALUE_TYPE(contactInfo)   // Qt 6.4+: expose as value type to QML

    Q_PROPERTY(QString name  MEMBER name  CONSTANT)
    Q_PROPERTY(QString email MEMBER email CONSTANT)

public:
    QString name;
    QString email;
};
Q_DECLARE_METATYPE(ContactInfo)
```

```cpp
// Using Q_GADGET value type in a model
QVariant ContactsModel::data(const QModelIndex &index, int role) const
{
    if (role == Qt::UserRole) {
        ContactInfo info;
        info.name  = m_contacts[index.row()].name;
        info.email = m_contacts[index.row()].email;
        return QVariant::fromValue(info);  // no heap allocation for QObject
    }
    // ...
    return {};
}
```

### Pattern 5: Use `TableView` with `reuseItems: true` (Qt 5.12+)

```qml
TableView {
    model:       bigTableModel
    reuseItems:  true          // enables delegate pool (like ListView)
    columnSpacing: 1
    rowSpacing:    1

    delegate: Rectangle {
        implicitWidth:  120
        implicitHeight: 40
        color:          (row % 2) ? "#F5F5F5" : "white"
        border.color:   "#DDD"

        Text {
            anchors.centerIn: parent
            text: display    // standard model role
        }

        // Called when delegate is recycled — reset ephemeral state
        TableView.onReused: {
            // reset any transient state here
        }
    }
}
```

```
  ASCII: Object Count — Before vs After Optimizations

  BEFORE:                          AFTER:
  ┌──────────────────────────┐     ┌──────────────────────────┐
  │ All screens loaded: 320  │     │ Home screen only:  42    │
  │ All dialogs alive:  48   │     │ Dialogs on demand:  0    │
  │ 4K images in RAM:  192MB │     │ Scaled images:      8MB  │
  │ Deep Item trees:   600   │     │ Flat trees:        210   │
  └──────────────────────────┘     └──────────────────────────┘
    Total QML objects: ~1000         Total QML objects: ~250
    First frame:       480 ms        First frame:        95 ms
```

---

## 5. Profiling and Measurement Tools

No optimization is complete without measuring. Qt provides built-in tools:

```cpp
// Enable QML profiling at runtime via environment variable:
// QML_IMPORT_TRACE=1 ./myapp
// Or use Qt Creator's QML Profiler (Analyze menu)

// C++ side: time model operations
#include <QElapsedTimer>

void ContactsModel::rebuildFromDatabase()
{
    QElapsedTimer t;
    t.start();

    beginResetModel();
    m_contacts = fetchFromDb();   // your DB call
    endResetModel();

    qDebug() << "Model rebuild took" << t.elapsed() << "ms,"
             << m_contacts.size() << "rows";
}
```

### Qt Quick Scene Graph Statistics

```qml
// Add to your root Window for development builds only
Window {
    // Show scene graph stats overlay (Qt 6.x)
    Component.onCompleted: {
        if (Qt.application.arguments.indexOf("--sg-stats") !== -1)
            renderStats.visible = true;
    }

    Text {
        id: renderStats
        visible:   false
        anchors {  bottom: parent.bottom; right: parent.right; margins: 8 }
        color:     "red"
        font.pixelSize: 11
        // frameTime etc. requires QQuickWindow::sceneGraphInitialized connection
        text: "FPS: " + (1000 / Math.max(1, frameTime)).toFixed(1)
    }
}
```

---

## Summary

The four pillars of QML performance optimisation are:

```
  ASCII: QML Performance Best Practices — Overview

  ┌─────────────────────────────────────────────────────────────────────┐
  │              QML PERFORMANCE BEST PRACTICES                         │
  ├────────────────────┬────────────────────┬────────────────────┬──────┤
  │  1. BINDING        │  2. ASYNC IMAGE    │  3. DELEGATE       │  4.  │
  │  STORMS            │  LOADING           │  RECYCLING         │  OBJ │
  │                    │                    │                    │  CNT │
  │  • Break chains    │  • asynchronous:   │  • Keep delegates  │      │
  │    with QtObject   │    true            │    lightweight     │  • L │
  │  • readonly        │  • sourceSize      │  • Loader inside   │    a │
  │    properties      │  • Custom async    │    delegate        │    z │
  │  • Flat dependency │    QQuickAsync-    │  • Minimal cache-  │    y │
  │    graphs          │    ImageProvider   │    Buffer          │      │
  │  • Conditional     │  • Placeholder     │  • Targeted        │    L │
  │    Binding { when }│    while loading   │    dataChanged()   │    o │
  │                    │                    │                    │    a │
  │  Result:           │  Result:           │  Result:           │    d │
  │  Fewer JS evals    │  Smooth scrolling  │  Constant memory   │      │
  │  per frame         │  No UI freeze      │  during scroll     │    C │
  │                    │                    │                    │    o │
  │                    │                    │                    │    m │
  │                    │                    │                    │    p │
  └────────────────────┴────────────────────┴────────────────────┴──────┘
```

| Technique | Primary Gain | Key API / Pattern |
|---|---|---|
| Flat binding graphs | CPU — fewer JS evaluations | `readonly property`, `QtObject` |
| Asynchronous images | Smooth UI, no jank | `Image { asynchronous: true }`, `QQuickAsyncImageProvider` |
| `sourceSize` on images | Memory — 10–300× savings | `sourceSize: Qt.size(w, h)` |
| Delegate recycling | Constant RAM during scroll | `ListView`, `TableView { reuseItems: true }` |
| Targeted `dataChanged` | CPU — fewer delegate redraws | `emit dataChanged(idx, idx, roles)` |
| `Loader { active: false }` | Startup time, RAM | `Loader`, `asynchronous: true` |
| `Q_GADGET` value types | Heap pressure | `Q_GADGET`, `QML_VALUE_TYPE` |
| Lazy screen loading | First frame time | `Loader`, `StackView` |

By applying these patterns together, it is realistic to reduce first-frame time by 60–80%,
halve memory usage, and achieve a steady 60 fps scroll on mid-range hardware. Always profile
before and after each change using the Qt Creator QML Profiler to confirm the actual impact on
your specific workload.

---

*Qt documentation references: [QML Performance Guide](https://doc.qt.io/qt-6/qtquick-performance.html) ·
[QQuickAsyncImageProvider](https://doc.qt.io/qt-6/qquickasyncimageprovider.html) ·
[Optimizing ListView Performance](https://doc.qt.io/qt-6/qtquick-views-performance.html)*