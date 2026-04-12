# 98. Drag & Drop in Qt Quick

**Structure of the document:**

1. **Core Concepts Overview** — ASCII architecture diagram showing how `Drag`, `DropArea`, and the C++ layer relate, plus a reference table of all key types and properties.

2. **`Drag` Attached Object** — Lifecycle flowchart, a full `DraggableCard.qml` using `DragHandler`, plus the older `MouseArea`-based style for Qt 5.

3. **`DropArea`** — Signal lifecycle diagram, a complete `DropZone.qml` with animated hover feedback, and an ASCII state diagram for the three visual states.

4. **MIME Data via `QMimeData` in C++** — Full `DragSource` and `DropTarget` C++ classes with `QML_ELEMENT` registration, a MIME type reference table, and a `QMimeData`/`QDrag` usage pattern including payload serialisation with `QDataStream`.

5. **Cross-Window Drag** — ASCII two-window diagram, `Drag.dragType: Drag.Automatic` QML setup, and a C++ singleton `ItemRegistry` pattern for transferring rich objects across windows.

6. **QML-Only List Re-Ordering** — ASCII before/during-drag diagram, a full `ReorderableList.qml` with `model.move()` calls and snap-back `Behavior` animations.

7. **Summary** — Decision tree, common pitfalls table, and Qt 5.15/6.x compatibility notes.

---

## Table of Contents

1. [Introduction](#introduction)
2. [Core Concepts Overview](#core-concepts-overview)
3. [The `Drag` Attached Object](#the-drag-attached-object)
4. [The `DropArea` Element](#the-droparea-element)
5. [MIME Data via QMimeData in C++](#mime-data-via-qmimedata-in-c)
6. [Cross-Window Drag](#cross-window-drag)
7. [QML-Only Internal Re-Ordering Pattern](#qml-only-internal-re-ordering-pattern)
8. [Complete Working Example](#complete-working-example)
9. [Summary](#summary)

---

## Introduction

Drag and Drop (DnD) is a fundamental user interaction pattern that lets users move data or UI elements by pressing, dragging, and releasing. Qt Quick provides a rich, layered system for implementing DnD:

- **QML-only**: Using the `Drag` attached property and `DropArea` for in-app scenarios.
- **C++ integration**: Using `QMimeData` and `QDrag` for system-level or cross-application drag.
- **Cross-window drag**: Transferring data between separate `ApplicationWindow` instances.
- **List re-ordering**: A pure QML pattern for repositioning items inside a `ListView` or `Repeater`.

The system is event-driven and non-blocking. The dragged item emits signals as it enters, moves over, and leaves drop targets, giving each `DropArea` full control over whether to accept the drop.

---

## Core Concepts Overview

```
  ┌─────────────────────────────────────────────────────────────────┐
  │                    Drag & Drop Architecture                     │
  │                                                                 │
  │   ┌──────────────┐    drag events     ┌──────────────────────┐  │
  │   │  Draggable   │ ─────────────────► │     DropArea {}      │  │
  │   │  Item {}     │                    │                      │  │
  │   │              │  Drag.active: true │  onEntered:  ...     │  │
  │   │  Drag.active │◄── mouse/touch ──  │  onPositionChanged:  │  │
  │   │  Drag.keys   │                    │  onExited:   ...     │  │
  │   │  Drag.mimeData│                   │  onDropped:  ...     │  │
  │   └──────────────┘                    └──────────────────────┘  │
  │                                                                 │
  │   ┌──────────────────────────────────────────────────────────┐  │
  │   │  C++ Layer (optional)                                    │  │
  │   │  QMimeData* mime = new QMimeData();                      │  │
  │   │  mime->setText("payload");                               │  │
  │   │  QDrag* drag = new QDrag(sourceWidget);                  │  │
  │   │  drag->setMimeData(mime);                                │  │
  │   │  drag->exec(Qt::CopyAction | Qt::MoveAction);            │  │
  │   └──────────────────────────────────────────────────────────┘  │
  └─────────────────────────────────────────────────────────────────┘
```

### Key Qt Quick Types

| Type / Property          | Role                                              |
|--------------------------|---------------------------------------------------|
| `Drag` (attached object) | Marks an Item as a drag source                    |
| `Drag.active`            | Activates/deactivates the drag operation          |
| `Drag.keys`              | String list for matching with `DropArea.keys`     |
| `Drag.mimeData`          | Map of MIME-type → value for the drag payload     |
| `Drag.hotSpot`           | The pick-up point within the dragged item         |
| `Drag.proposedAction`    | `Qt.CopyAction`, `Qt.MoveAction`, `Qt.LinkAction` |
| `DropArea`               | A region that receives drag events                |
| `DropArea.keys`          | Filter: only accept drags with matching keys      |
| `DragEvent`              | Event object passed to `onDropped`, `onEntered`   |

---

## The `Drag` Attached Object

`Drag` is an *attached property* — it adds drag capability to any `Item` without subclassing. You activate it by setting `Drag.active: true`, typically from inside a `MouseArea` or `TapHandler`.

### Basic Draggable Item

```qml
// DraggableCard.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    id: root
    width: 120
    height: 60
    color: dragHandler.active ? "#5c9bd6" : "#2979ff"
    radius: 8
    border.color: "#1565c0"
    border.width: 2

    // --- Drag configuration ---
    Drag.active:   dragHandler.active
    Drag.hotSpot:  Qt.point(width / 2, height / 2)
    Drag.keys:     ["application/x-card"]       // filter key
    Drag.mimeData: {
        "application/x-card": root.cardId,      // payload
        "text/plain":         root.label
    }

    // Custom properties
    property string cardId: "card-001"
    property string label:  "Drag Me"

    Text {
        anchors.centerIn: parent
        text: root.label
        color: "white"
        font.bold: true
    }

    // DragHandler is preferred in Qt 6 over MouseArea for drag
    DragHandler {
        id: dragHandler
        // Snap the item back if the drop was rejected
        onActiveChanged: {
            if (!active) {
                // Drag.drop() returns the accepted action
                var result = root.Drag.drop()
                if (result === Qt.IgnoreAction) {
                    root.x = root.initialX
                    root.y = root.initialY
                }
            }
        }
    }

    // Remember home position for snap-back
    property real initialX: 0
    property real initialY: 0
    Component.onCompleted: {
        initialX = x
        initialY = y
    }
}
```

### Drag Lifecycle

```
  Mouse/Touch Press
        │
        ▼
  Drag.active = true  ──► Qt sends DragEnter events to items under cursor
        │
        ▼
  Item moves (parent = Overlay or root)
        │
        ▼
  DragHandler.onActiveChanged (active = false)
        │
        ├── Drag.drop() ──► Qt sends Drop event to topmost accepting DropArea
        │                         returns: Qt.CopyAction | Qt.MoveAction | Qt.IgnoreAction
        │
        └── If IgnoreAction ──► snap-back animation
```

### Using MouseArea Instead of DragHandler

```qml
// Older Qt 5 style — still valid
MouseArea {
    id: mouse
    anchors.fill: parent
    drag.target: parent          // move the parent item
    drag.axis:   Drag.XAndYAxis

    onPressed:  parent.Drag.active = true
    onReleased: {
        parent.Drag.drop()
        parent.Drag.active = false
    }
}
```

> **Qt 6 note:** Prefer `DragHandler` over `MouseArea drag.target`. `DragHandler` supports multi-touch and composes better with other handlers.

---

## The `DropArea` Element

`DropArea` is an invisible region that listens for drag events. It filters incoming drags by `keys` and exposes signals for each stage of the drag lifecycle.

### DropArea Signals

```
  Dragged item enters DropArea boundary
              │
              ▼
        onEntered(DragEvent drag)
              │
              ▼  (item moves inside)
        onPositionChanged(DragEvent drag)
              │
         ┌────┴────┐
         │         │
  item leaves   item released
         │         │
         ▼         ▼
      onExited  onDropped(DragEvent drag)
                    │
                    └── drag.accept(Qt.MoveAction)   // or CopyAction
                        drag.acceptProposedAction()
                        drag.source                  // the dragged Item
                        drag.x, drag.y               // position in DropArea
```

### DropArea Example

```qml
// DropZone.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    id: root
    width: 200
    height: 200
    color: dropArea.containsDrag ? "#e8f5e9" : "#f5f5f5"
    border.color: dropArea.containsDrag ? "#43a047" : "#bdbdbd"
    border.width: dropArea.containsDrag ? 3 : 1
    radius: 8

    property string zoneName: "Zone A"
    signal itemDropped(string cardId, string label)

    Text {
        anchors { top: parent.top; horizontalCenter: parent.horizontalCenter }
        anchors.topMargin: 8
        text: root.zoneName
        color: "#616161"
        font.pixelSize: 12
    }

    DropArea {
        id: dropArea
        anchors.fill: parent

        // Only accept items with this key
        keys: ["application/x-card"]

        onEntered: (drag) => {
            drag.accept(Qt.MoveAction)   // signal acceptance
        }

        onDropped: (drag) => {
            var cardId = drag.getDataAsString("application/x-card")
            var label  = drag.getDataAsString("text/plain")
            root.itemDropped(cardId, label)

            // Reparent the dragged source item into this zone
            drag.source.parent = root
            drag.source.anchors.centerIn = root
        }

        onExited: {
            // Visual feedback reset happens via containsDrag binding above
        }
    }

    // Visual highlight overlay
    Rectangle {
        anchors.fill: parent
        radius: parent.radius
        color: "transparent"
        border.color: "#66bb6a"
        border.width: 2
        opacity: dropArea.containsDrag ? 1.0 : 0.0
        Behavior on opacity { NumberAnimation { duration: 150 } }
    }
}
```

### DropArea Visual States

```
  Normal State          Drag Hovering         Drop Accepted
  ┌──────────────┐      ┌──────────────┐      ┌──────────────┐
  │              │      │╔════════════╗│      │              │
  │   Zone A     │  ──► ││  Zone A    ││  ──► │   Zone A     │
  │              │      ││            ││      │  ┌────────┐  │
  │  (empty)     │      ││  [card]    ││      │  │ card   │  │
  │              │      ││            ││      │  └────────┘  │
  └──────────────┘      │╚════════════╝│      └──────────────┘
   border: gray          border: green         item reparented
```

---

## MIME Data via QMimeData in C++

For system-level drag and drop (e.g., dragging files from the OS file manager into your app, or dragging between different applications), you work with `QMimeData` and `QDrag` on the C++ side.

### C++ Drag Source

```cpp
// dragwidget.h
#pragma once
#include <QQuickItem>
#include <QMimeData>
#include <QDrag>

class DragSource : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

public:
    explicit DragSource(QQuickItem* parent = nullptr);

    Q_INVOKABLE void startDrag(const QString& text,
                               const QUrl&    imageUrl = QUrl{});

protected:
    // Override for native drag-start from C++
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent*  event) override;

private:
    QPointF m_pressPos;
    static constexpr int kDragStartDistance = 10;
};
```

```cpp
// dragwidget.cpp
#include "dragwidget.h"
#include <QMouseEvent>
#include <QGuiApplication>
#include <QStyleHints>

DragSource::DragSource(QQuickItem* parent)
    : QQuickItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton);
    setFiltersChildMouseEvents(true);
}

void DragSource::startDrag(const QString& text, const QUrl& imageUrl)
{
    auto* mime = new QMimeData;

    // Plain text payload
    mime->setText(text);

    // Custom application data
    QByteArray payload;
    QDataStream stream(&payload, QIODevice::WriteOnly);
    stream << text << QDateTime::currentDateTime();
    mime->setData("application/x-myapp-item", payload);

    // Optionally attach a URL list (e.g. files)
    if (!imageUrl.isEmpty())
        mime->setUrls({ imageUrl });

    // HTML representation for rich targets
    mime->setHtml(QString("<b>%1</b>").arg(text.toHtmlEscaped()));

    auto* drag = new QDrag(this->window());   // parent = source window
    drag->setMimeData(mime);                  // drag takes ownership of mime

    // Optional: set a pixmap thumbnail shown under the cursor
    // drag->setPixmap(QPixmap(":/icons/card.png").scaled(64, 64));
    // drag->setHotSpot(QPoint(32, 32));

    // Blocking call — returns the action the drop target accepted
    Qt::DropAction result = drag->exec(Qt::CopyAction | Qt::MoveAction,
                                       Qt::MoveAction /*default*/);

    if (result == Qt::MoveAction) {
        qDebug() << "Item was moved";
    } else if (result == Qt::CopyAction) {
        qDebug() << "Item was copied";
    } else {
        qDebug() << "Drag ignored or cancelled";
    }
    // drag is deleted automatically after exec() returns
}

void DragSource::mousePressEvent(QMouseEvent* event)
{
    m_pressPos = event->position();
    QQuickItem::mousePressEvent(event);
}

void DragSource::mouseMoveEvent(QMouseEvent* event)
{
    auto delta = (event->position() - m_pressPos).manhattanLength();
    if (delta >= kDragStartDistance) {
        startDrag("Dragged text payload");
    }
    QQuickItem::mouseMoveEvent(event);
}
```

### C++ Drop Target

```cpp
// droptarget.h
#pragma once
#include <QQuickItem>

class DropTarget : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QString lastDroppedText READ lastDroppedText NOTIFY lastDroppedTextChanged)

public:
    explicit DropTarget(QQuickItem* parent = nullptr);
    QString lastDroppedText() const { return m_text; }

signals:
    void lastDroppedTextChanged();
    void fileDropped(const QUrl& url);

protected:
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dragMoveEvent(QDragMoveEvent*   event) override;
    void dragLeaveEvent(QDragLeaveEvent* event) override;
    void dropEvent(QDropEvent*           event) override;

private:
    QString m_text;
};
```

```cpp
// droptarget.cpp
#include "droptarget.h"
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QMimeData>

DropTarget::DropTarget(QQuickItem* parent)
    : QQuickItem(parent)
{
    setAcceptDrops(true);    // MUST enable on the QQuickItem
}

void DropTarget::dragEnterEvent(QDragEnterEvent* event)
{
    // Accept if the drag carries our custom format OR plain text
    if (event->mimeData()->hasFormat("application/x-myapp-item") ||
        event->mimeData()->hasText()) {
        event->acceptProposedAction();
    } else {
        event->ignore();
    }
}

void DropTarget::dragMoveEvent(QDragMoveEvent* event)
{
    event->acceptProposedAction();   // keep the "accept" cursor
}

void DropTarget::dragLeaveEvent(QDragLeaveEvent* event)
{
    event->accept();
    // Reset any visual highlight here via property change + notify
}

void DropTarget::dropEvent(QDropEvent* event)
{
    const QMimeData* mime = event->mimeData();

    if (mime->hasFormat("application/x-myapp-item")) {
        // Deserialise our custom payload
        QByteArray    data = mime->data("application/x-myapp-item");
        QDataStream   stream(&data, QIODevice::ReadOnly);
        QString       text;
        QDateTime     timestamp;
        stream >> text >> timestamp;

        m_text = text;
        qDebug() << "Custom drop:" << text << "at" << timestamp;

    } else if (mime->hasText()) {
        m_text = mime->text();

    } else if (mime->hasUrls()) {
        for (const QUrl& url : mime->urls()) {
            emit fileDropped(url);
        }
    }

    event->acceptProposedAction();
    emit lastDroppedTextChanged();
}
```

### Registering C++ Types with QML

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "dragwidget.h"
#include "droptarget.h"

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);

    // Qt 6: use QML_ELEMENT macro in the class + CMakeLists
    // Qt 5: register manually:
    qmlRegisterType<DragSource>("com.myapp", 1, 0, "DragSource");
    qmlRegisterType<DropTarget>("com.myapp", 1, 0, "DropTarget");

    QQmlApplicationEngine engine;
    engine.load(QUrl("qrc:/main.qml"));
    return app.exec();
}
```

```qml
// Using C++ types in QML
import com.myapp 1.0

DragSource {
    id: cppDragItem
    width: 100; height: 50
}

DropTarget {
    id: cppDropZone
    width: 200; height: 200
    onFileDropped: (url) => console.log("File dropped:", url)
    Text { text: cppDropZone.lastDroppedText }
}
```

### MIME Type Reference

```
  Common MIME types used in Qt Drag & Drop:
  ┌────────────────────────────────┬────────────────────────────────────┐
  │ MIME Type                      │ Content / Usage                    │
  ├────────────────────────────────┼────────────────────────────────────┤
  │ text/plain                     │ Plain UTF-8 string                 │
  │ text/html                      │ HTML-formatted string              │
  │ text/uri-list                  │ Newline-separated URLs / file paths│
  │ image/png                      │ PNG image bytes                    │
  │ application/x-qt-windows-mime  │ Windows clipboard format (Qt)      │
  │ application/x-myapp-*          │ Custom app-specific payload        │
  └────────────────────────────────┴────────────────────────────────────┘
```

---

## Cross-Window Drag

When your application has multiple `ApplicationWindow` instances (e.g., a detachable panel UI), you can drag QML items between windows. The key challenge is reparenting between different window roots.

```
  Window 1                          Window 2
  ┌──────────────────────┐          ┌──────────────────────┐
  │ ApplicationWindow    │          │ ApplicationWindow    │
  │                      │          │                      │
  │  ┌──────────┐        │          │   DropArea           │
  │  │  [card]  │ ───────┼──────►   │   ┌──────────────┐   │
  │  └──────────┘        │  drag    │   │  (accepts)   │   │
  │                      │          │   └──────────────┘   │
  └──────────────────────┘          └──────────────────────┘
         Drag.dragType: Drag.Automatic  (uses OS DnD)
```

### Cross-Window QML Setup

```qml
// main.qml  — two windows, items can be dragged between them
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    id: window1
    title: "Source Window"
    width: 400; height: 300
    visible: true

    Rectangle {
        id: draggableItem
        width: 80; height: 40
        color: "#ef5350"
        radius: 6

        // Drag.Automatic uses the OS drag-and-drop pipeline,
        // enabling cross-window and cross-process drops.
        Drag.dragType: Drag.Automatic
        Drag.supportedActions: Qt.MoveAction | Qt.CopyAction
        Drag.mimeData: { "text/plain": "Hello from window 1" }
        Drag.keys: ["window-item"]

        Text {
            anchors.centerIn: parent
            text: "Drag me"
            color: "white"
        }

        DragHandler {
            id: dh
            onActiveChanged: {
                if (active) {
                    // Grab a visual snapshot before the drag starts
                    draggableItem.Drag.imageSource =
                        draggableItem.grabToImage(function(result) {})
                }
            }
        }
    }
}

ApplicationWindow {
    id: window2
    title: "Target Window"
    x: 450; y: 0
    width: 400; height: 300
    visible: true

    DropArea {
        anchors.fill: parent
        keys: ["window-item"]

        Rectangle {
            anchors.fill: parent
            color: parent.containsDrag ? "#e3f2fd" : "#fafafa"
            border.color: parent.containsDrag ? "#1976d2" : "#e0e0e0"

            Text {
                anchors.centerIn: parent
                text: parent.containsDrag
                      ? "Release to drop!"
                      : "Drop items here"
                color: "#757575"
            }
        }

        onDropped: (drop) => {
            var data = drop.getDataAsString("text/plain")
            console.log("Received cross-window drop:", data)
            drop.accept(Qt.MoveAction)
        }
    }
}
```

### Cross-Window: C++ QMimeData Bridge

For richer payloads across windows, expose a shared `QObject` model and pass an identifier in the MIME data:

```cpp
// itemregistry.h  — singleton shared across windows
#pragma once
#include <QObject>
#include <QHash>
#include <QVariantMap>

class ItemRegistry : public QObject
{
    Q_OBJECT
    QML_SINGLETON
    QML_ELEMENT

public:
    static ItemRegistry* create(QQmlEngine*, QJSEngine*) {
        static ItemRegistry instance;
        return &instance;
    }

    Q_INVOKABLE void      registerItem(const QString& id, const QVariantMap& data);
    Q_INVOKABLE QVariantMap retrieveItem(const QString& id) const;
    Q_INVOKABLE void      removeItem(const QString& id);

private:
    QHash<QString, QVariantMap> m_items;
};
```

```cpp
// itemregistry.cpp
#include "itemregistry.h"

void ItemRegistry::registerItem(const QString& id, const QVariantMap& data)
{
    m_items.insert(id, data);
}

QVariantMap ItemRegistry::retrieveItem(const QString& id) const
{
    return m_items.value(id);
}

void ItemRegistry::removeItem(const QString& id)
{
    m_items.remove(id);
}
```

```qml
// Usage: store item data before drag, retrieve on drop
import com.myapp 1.0

// In source window — before starting drag:
onPressed: {
    ItemRegistry.registerItem("drag-42", {
        "title":  "My Card",
        "color":  "#ef5350",
        "value":  42
    })
    draggable.Drag.mimeData = { "application/x-item-id": "drag-42" }
    draggable.Drag.active = true
}

// In target window — on drop:
DropArea {
    onDropped: (drop) => {
        var id   = drop.getDataAsString("application/x-item-id")
        var data = ItemRegistry.retrieveItem(id)
        ItemRegistry.removeItem(id)
        myListModel.append(data)
        drop.accept(Qt.MoveAction)
    }
}
```

---

## QML-Only Internal Re-Ordering Pattern

The most common QML drag-and-drop use case is re-ordering items within a single `ListView`. This is achieved without any C++ by:

1. Using `DragHandler` on each delegate to activate `Drag`.
2. Setting the item's `parent` to the `ListView` during drag (so it isn't clipped by the viewport).
3. Using a `DropArea` on each delegate that calls `ListView.model.move()` when a drag crosses its centre.

### Visual Structure

```
  ListView (vertical)
  ┌──────────────────────────────┐
  │  Delegate 0  [= = = = = =]   │  ◄── each delegate has an
  │  Delegate 1  [= = = = = =]   │      embedded DropArea
  │  Delegate 2  [= = = = = =]   │      + DragHandler
  │  Delegate 3  [= = = = = =]   │
  │  Delegate 4  [= = = = = =]   │
  └──────────────────────────────┘

  While dragging Delegate 2 over Delegate 0:

  ┌──────────────────────────────┐
  │╔══════════════════════════╗  │  ◄── Delegate 2 floats above
  │║  Delegate 2  (dragging)  ║  │      its original position
  │╚══════════════════════════╝  │      (parent = ListView)
  │  Delegate 0  [▲ ▲ ▲ ▲ ▲]     │  ◄── DropArea top half lit:
  │  Delegate 1  [= = = = = =]   │      insert before index 0
  │  Delegate 3  [= = = = = =]   │
  │  Delegate 4  [= = = = = =]   │
  └──────────────────────────────┘
  model.move(2, 0, 1) is called
```

### Full Re-Ordering Example

```qml
// ReorderableList.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ListView {
    id: listView
    width: 320
    height: 500
    spacing: 4
    clip: true

    // Simple string list model
    model: ListModel {
        id: itemModel
        ListElement { label: "Alpha";   itemColor: "#ef5350" }
        ListElement { label: "Beta";    itemColor: "#ab47bc" }
        ListElement { label: "Gamma";   itemColor: "#1976d2" }
        ListElement { label: "Delta";   itemColor: "#00897b" }
        ListElement { label: "Epsilon"; itemColor: "#f57f17" }
    }

    // Delegate
    delegate: Item {
        id: delegateRoot

        // Access model data
        required property string label
        required property string itemColor
        required property int    index

        width:  listView.width
        height: 60

        // ── the visible card ──────────────────────────────────────
        Rectangle {
            id: card
            width:  parent.width
            height: 56
            radius: 8
            color:  delegateRoot.itemColor
            opacity: dragHandler.active ? 0.0 : 1.0   // hide original while dragging

            // The item we actually move while dragging
            Rectangle {
                id: dragProxy
                width:  card.width
                height: card.height
                radius: card.radius
                color:  card.color
                opacity: dragHandler.active ? 0.95 : 0.0
                visible: dragHandler.active

                // While dragging: parent = ListView so it's not clipped
                parent: dragHandler.active ? listView : card
                x: dragHandler.active
                    ? card.mapToItem(listView, 0, 0).x
                    : 0
                y: dragHandler.active
                    ? card.mapToItem(listView, 0, 0).y + dragHandler.translation.y
                    : 0

                // Shadow effect
                layer.enabled: true
                layer.effect: null   // replace with DropShadow from Qt.graphicaleffects if needed

                Drag.active:     dragHandler.active
                Drag.source:     delegateRoot
                Drag.keys:       ["list-item"]
                Drag.hotSpot:    Qt.point(width / 2, height / 2)

                Text {
                    anchors.centerIn: parent
                    text: delegateRoot.label
                    color: "white"
                    font.bold: true
                    font.pixelSize: 16
                }

                // Drag handle indicator on the right
                Column {
                    anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                    spacing: 4
                    Repeater {
                        model: 3
                        Rectangle { width: 20; height: 3; radius: 2; color: "#ffffff88" }
                    }
                }
            }

            Text {
                anchors.centerIn: parent
                text: delegateRoot.label
                color: "white"
                font.bold: true
                font.pixelSize: 16
            }

            Column {
                anchors { right: parent.right; rightMargin: 16; verticalCenter: parent.verticalCenter }
                spacing: 4
                Repeater {
                    model: 3
                    Rectangle { width: 20; height: 3; radius: 2; color: "#ffffff88" }
                }
            }
        }

        // ── DropArea (covers the top half and bottom half) ────────
        DropArea {
            id: topDrop
            anchors { top: parent.top; left: parent.left; right: parent.right }
            height: parent.height / 2
            keys: ["list-item"]

            onEntered: (drag) => {
                var sourceIndex = drag.source.index
                var targetIndex = delegateRoot.index
                if (sourceIndex !== targetIndex && sourceIndex !== targetIndex - 1) {
                    itemModel.move(sourceIndex,
                                   targetIndex < sourceIndex ? targetIndex : targetIndex,
                                   1)
                }
            }
        }

        DropArea {
            id: bottomDrop
            anchors { bottom: parent.bottom; left: parent.left; right: parent.right }
            height: parent.height / 2
            keys: ["list-item"]

            onEntered: (drag) => {
                var sourceIndex = drag.source.index
                var targetIndex = delegateRoot.index
                if (sourceIndex !== targetIndex && sourceIndex !== targetIndex + 1) {
                    itemModel.move(sourceIndex,
                                   targetIndex > sourceIndex ? targetIndex : targetIndex,
                                   1)
                }
            }
        }

        // ── DragHandler ───────────────────────────────────────────
        DragHandler {
            id: dragHandler
            target: null   // we manage position ourselves via dragProxy
            onActiveChanged: {
                if (!active) {
                    dragProxy.Drag.drop()
                }
            }
        }
    }
}
```

### Snap-Back Animation for Rejected Drops

```qml
// Inside the drag proxy or draggable item:
Behavior on x { enabled: !dragHandler.active; NumberAnimation { duration: 200; easing.type: Easing.OutBounce } }
Behavior on y { enabled: !dragHandler.active; NumberAnimation { duration: 200; easing.type: Easing.OutBounce } }
```

---

## Complete Working Example

This example ties together a `Drag` source, multiple typed `DropArea` targets, and a simple status display:

```qml
// main.qml — Drag & Drop Showcase
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    id: root
    title: "Qt Quick Drag & Drop Demo"
    width: 700; height: 480
    visible: true

    property string statusText: "Drag a token to a coloured zone."

    // ── Status bar ──────────────────────────────────────────────
    footer: ToolBar {
        Label {
            anchors.centerIn: parent
            text: root.statusText
            elide: Text.ElideRight
        }
    }

    RowLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 20

        // ── Token source column ─────────────────────────────────
        ColumnLayout {
            Layout.preferredWidth: 140
            spacing: 12

            Label { text: "Tokens"; font.bold: true; Layout.alignment: Qt.AlignHCenter }

            Repeater {
                model: [
                    { label: "Circle",   key: "shape-circle",   color: "#e53935" },
                    { label: "Square",   key: "shape-square",   color: "#8e24aa" },
                    { label: "Triangle", key: "shape-triangle",  color: "#039be5" },
                ]

                delegate: Item {
                    id: tokenRoot
                    Layout.alignment: Qt.AlignHCenter
                    width: 90; height: 90

                    required property var modelData

                    property real homeX: 0
                    property real homeY: 0

                    Component.onCompleted: {
                        homeX = x; homeY = y
                    }

                    Rectangle {
                        id: tokenRect
                        anchors.fill: parent
                        radius:  modelData.key === "shape-circle"   ? width / 2
                               : modelData.key === "shape-square"   ? 4
                               : 0
                        color:   tokenRoot.modelData.color
                        opacity: dh.active ? 0.3 : 1.0

                        Drag.active:   dh.active
                        Drag.keys:     [tokenRoot.modelData.key]
                        Drag.hotSpot:  Qt.point(width / 2, height / 2)
                        Drag.mimeData: {
                            "text/plain":       tokenRoot.modelData.label,
                            "application/x-shape-key": tokenRoot.modelData.key
                        }

                        Text {
                            anchors.centerIn: parent
                            text: tokenRoot.modelData.label
                            color: "white"
                            font.pixelSize: 11
                        }

                        DragHandler {
                            id: dh
                            onActiveChanged: {
                                if (!active) {
                                    var res = tokenRect.Drag.drop()
                                    if (res === Qt.IgnoreAction) {
                                        // Snap back
                                        tokenRoot.x = tokenRoot.homeX
                                        tokenRoot.y = tokenRoot.homeY
                                    }
                                }
                            }
                        }
                    }

                    Behavior on x { NumberAnimation { duration: 250; easing.type: Easing.OutQuad } }
                    Behavior on y { NumberAnimation { duration: 250; easing.type: Easing.OutQuad } }
                }
            }
        }

        // ── Drop zone grid ──────────────────────────────────────
        GridLayout {
            columns: 2
            rowSpacing: 16
            columnSpacing: 16

            Repeater {
                model: [
                    { label: "Circle Zone",   key: "shape-circle",   bg: "#ffcdd2", border: "#e53935" },
                    { label: "Square Zone",   key: "shape-square",   bg: "#e1bee7", border: "#8e24aa" },
                    { label: "Triangle Zone", key: "shape-triangle",  bg: "#b3e5fc", border: "#039be5" },
                    { label: "Any Zone",      key: "",               bg: "#f5f5f5", border: "#9e9e9e" },
                ]

                delegate: Rectangle {
                    required property var modelData

                    width: 140; height: 140
                    radius: 10
                    color:        dropZone.containsDrag ? Qt.darker(modelData.bg, 1.1) : modelData.bg
                    border.color: dropZone.containsDrag ? modelData.border : Qt.darker(modelData.border, 0.6)
                    border.width: dropZone.containsDrag ? 3 : 1

                    Behavior on color        { ColorAnimation { duration: 120 } }
                    Behavior on border.width { NumberAnimation { duration: 120 } }

                    Text {
                        anchors { top: parent.top; horizontalCenter: parent.horizontalCenter }
                        anchors.topMargin: 10
                        text: parent.modelData.label
                        font.pixelSize: 11
                        color: "#424242"
                    }

                    DropArea {
                        id: dropZone
                        anchors.fill: parent
                        keys: parent.modelData.key !== "" ? [parent.modelData.key] : []

                        onEntered: (drag) => {
                            drag.accept(Qt.CopyAction)
                        }

                        onDropped: (drag) => {
                            var shape = drag.getDataAsString("text/plain")
                            root.statusText =
                                "✔ " + shape + " dropped into "" + parent.parent.modelData.label + """
                            drag.accept(Qt.CopyAction)
                        }

                        onExited: {
                            // reset handled by containsDrag binding
                        }
                    }
                }
            }
        }
    }
}
```

---

## Summary

### Key Takeaways

Drag and Drop in Qt Quick is built on three complementary layers that can be used independently or together:

**1. `Drag` Attached Object**
Turning any `Item` into a drag source requires only setting `Drag.active: true` and supplying `Drag.keys` and `Drag.mimeData`. Use `DragHandler` (Qt 6+) or `MouseArea` to control activation. `Drag.drop()` returns the accepted `Qt.DropAction` and can be used to trigger snap-back on rejection.

**2. `DropArea`**
A passive filter that raises signals (`onEntered`, `onPositionChanged`, `onExited`, `onDropped`) as a dragged item moves over it. Filter by `keys` to ensure only compatible items are accepted. `containsDrag` is a live boolean property useful for animated visual feedback.

**3. `QMimeData` / `QDrag` in C++**
System-level and cross-application DnD uses `QMimeData` to package payloads (text, URLs, binary, HTML) and `QDrag::exec()` to run the OS drag loop. Override `dragEnterEvent` / `dropEvent` on C++ `QQuickItem` subclasses for native drop targets. Register types with `qmlRegisterType` or `QML_ELEMENT` to use them in QML.

**4. Cross-Window Drag**
Use `Drag.dragType: Drag.Automatic` to engage the native OS pipeline, which allows items to cross `ApplicationWindow` boundaries. Share a singleton C++ registry (`QML_SINGLETON`) to transfer rich object references between windows using only a lightweight string ID in the MIME data.

**5. QML-Only List Re-Ordering**
Embed a `DropArea` in each `ListView` delegate, set the `Item`'s parent to the `ListView` during drag to escape clip bounds, and call `model.move(from, to, 1)` from `onEntered` to achieve live, smooth reordering with no C++ required.

### Decision Guide

```
  What do I need?
        │
        ├── In-app item shuffle / kanban board
        │         └──► Drag{} + DropArea{} (QML only)
        │
        ├── Drag files from OS / another app
        │         └──► C++ QMimeData + override dropEvent()
        │
        ├── Drag between two ApplicationWindows
        │         └──► Drag.dragType: Drag.Automatic + shared C++ model
        │
        └── Re-order a ListView
                  └──► DragHandler + DropArea per delegate
                        + model.move()  (QML only)
```

### Common Pitfalls

| Pitfall | Solution |
|---------|----------|
| Item clipped during drag inside `ListView` | Reparent to `ListView` or `Overlay.overlay` while `Drag.active` |
| Drop never fires | Ensure `drag.accept()` is called in `onEntered` |
| Keys mismatch | Source `Drag.keys` must contain at least one value in `DropArea.keys` |
| Snap-back not working | Call `Drag.drop()` and check return value for `Qt.IgnoreAction` |
| C++ drop target silent | Ensure `setAcceptDrops(true)` is called in the constructor |
| Cross-window drag lost | Use `Drag.dragType: Drag.Automatic` (not the default `Drag.Internal`) |

---

*Document covers Qt 5.15 / Qt 6.x · Last updated: 2026*