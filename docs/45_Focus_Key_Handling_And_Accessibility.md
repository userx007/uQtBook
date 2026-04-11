# 45. Focus, Key Handling & Accessibility in Qt/Qt Quick

**`focus` vs. `activeFocus`** — explains the request/confirmation distinction with an ASCII tree showing how one FocusScope can be active while the other merely remembers its focused child, plus a QML example using colour changes driven by `activeFocus`.

**`FocusScope`** — shows the "scope memory" mechanism with a before/after diagram when switching tabs, a reusable `LabeledInput` component, and C++ dynamic instantiation.

**`Keys.onPressed`** — documents all common handlers, illustrates the event-flow pipeline (pre-item → item → post-item → parent), provides a WASD movement example and a priority/forwarding example, plus a C++ `QObject` event filter.

**`Accessible` attached property** — full property/role reference tables, an accessibility-tree ASCII diagram, a complete QML form with button/checkbox/password-field annotations, and C++ `QAccessibleInterface` querying and a custom `QQuickPaintedItem` with `accessibleRole()`.

**Keyboard navigation loops** — linear vs. closed-loop ASCII diagrams, a 2D grid illustration, QML examples using both manual `forceActiveFocus()` wrapping and the `KeyNavigation` attached property, plus a C++ `FocusChainHelper` utility class.

The document closes with a **complete login form** integrating all five concepts and a design checklist.


---

## Table of Contents

1. [Introduction](#introduction)
2. [focus vs. activeFocus](#focus-vs-activefocus)
3. [FocusScope](#focusscope)
4. [Key Handling with Keys.onPressed](#key-handling-with-keysonpressed)
5. [Qt Quick Accessibility — Accessible Attached Property](#qt-quick-accessibility--accessible-attached-property)
6. [Keyboard Navigation Loops](#keyboard-navigation-loops)
7. [C++ Integration: QQuickItem Focus API](#c-integration-qquickitem-focus-api)
8. [Complete Worked Example](#complete-worked-example)
9. [Summary](#summary)

---

## Introduction

Focus management and keyboard accessibility are core concerns for any professional Qt Quick
application. Users relying exclusively on keyboard navigation — or assistive technologies such
as screen readers — depend on a well-structured focus model to operate the UI correctly.

Qt Quick provides two distinct but related focus properties (`focus` and `activeFocus`),
a scoping primitive (`FocusScope`), a rich key-event attachment (`Keys`), and a declarative
accessibility layer (`Accessible`). Together these form a complete system for building
keyboard-driven, accessible user interfaces.

---

## focus vs. activeFocus

### Conceptual Distinction

| Property | Type | Meaning |
|---|---|---|
| `focus` | `bool` (read/write) | *Requests* focus within the item's parent scope |
| `activeFocus` | `bool` (read-only) | *Confirms* that this item holds the active input focus |

Setting `focus: true` on an item is a *request*. Whether the item actually receives active
focus depends on whether its enclosing `FocusScope` (if any) is itself active, and whether
no sibling has already claimed focus.

`activeFocus` is `true` only on the single item in the entire scene that currently owns
keyboard input. Reading `activeFocus` is the reliable way to drive visual state changes
(e.g., drawing a highlight ring).

### ASCII Illustration — Focus Propagation

```
 Window (root scope)
 +------------------------------------------+
 |                                           |
 |  FocusScope A  (focus: true)              |
 |  +--------------------+                   |
 |  | ItemA1 (focus:true)|  <-- activeFocus  |
 |  | ItemA2             |                   |
 |  +--------------------+                   |
 |                                           |
 |  FocusScope B  (focus: false)             |
 |  +--------------------+                   |
 |  | ItemB1 (focus:true)|  NOT activeFocus  |
 |  | ItemB2             |                   |
 |  +--------------------+                   |
 |                                           |
 +------------------------------------------+

  activeFocus == true  =>  [ ItemA1 ]
  focus == true        =>  [ ItemA1, ItemB1 ]  (B1 would be active IF scope B were active)
```

### QML Code Example

```qml
// focus_demo.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    width: 400; height: 200
    color: "#1e1e2e"

    // Item that shows whether it truly has active focus
    Rectangle {
        id: box1
        x: 40; y: 60; width: 140; height: 60
        color: activeFocus ? "#89b4fa" : "#313244"   // blue when active
        border.color: activeFocus ? "white" : "transparent"
        border.width: 2
        focus: true          // requests focus on startup

        Text {
            anchors.centerIn: parent
            text: parent.activeFocus ? "ACTIVE" : "inactive"
            color: "white"
        }

        Keys.onReturnPressed: console.log("box1 confirmed")
    }

    Rectangle {
        id: box2
        x: 220; y: 60; width: 140; height: 60
        color: activeFocus ? "#a6e3a1" : "#313244"   // green when active
        border.color: activeFocus ? "white" : "transparent"
        border.width: 2

        Text {
            anchors.centerIn: parent
            text: parent.activeFocus ? "ACTIVE" : "inactive"
            color: "white"
        }
    }
}
```

### C++ Equivalent

```cpp
// main.cpp – manipulate focus from C++ side
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include <QQuickItem>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/focus_demo.qml")));

    QQuickWindow *window = qobject_cast<QQuickWindow*>(
        engine.rootObjects().first());

    // Find items by objectName and force focus programmatically
    QQuickItem *box2 = window->findChild<QQuickItem*>("box2");
    if (box2)
        box2->forceActiveFocus(Qt::TabFocusReason);

    return app.exec();
}
```

---

## FocusScope

### Why FocusScope Exists

Without a `FocusScope`, only one item in the *entire* tree may have `focus: true` at a time
— setting focus on a new item automatically clears all others. `FocusScope` partitions the
tree so each scope independently remembers which of its children last held focus. When a scope
becomes active, focus is automatically restored to the remembered child.

This is essential for:
- Tabbed UIs (each tab is a `FocusScope`)
- Reusable components (each component manages its own internal focus)
- Panels, drawers, dialogs that are shown/hidden

### ASCII Illustration — FocusScope Memory

```
 Tab 1 (FocusScope, active)        Tab 2 (FocusScope, inactive)
 +---------------------------+      +---------------------------+
 | [Field A]  [Field B*]     |      | [Field C*] [Field D]      |
 |              ^activeFocus |      |   ^ remembered, not active |
 +---------------------------+      +---------------------------+

  User switches to Tab 2:
 +---------------------------+      +---------------------------+
 | [Field A]  [Field B*]     |      | [Field C*] [Field D]      |
 |   remembered, not active  |      |              ^activeFocus  |
 +---------------------------+      +---------------------------+
```

### QML Code Example — Reusable Component with FocusScope

```qml
// LabeledInput.qml  — a reusable component
import QtQuick 2.15
import QtQuick.Controls 2.15

FocusScope {
    id: root
    width: 260; height: 48
    property alias label: lbl.text
    property alias text:  field.text

    Text {
        id: lbl
        anchors { left: parent.left; verticalCenter: parent.verticalCenter }
        width: 80
        color: "#cdd6f4"
    }

    Rectangle {
        anchors { left: lbl.right; leftMargin: 8; right: parent.right }
        height: parent.height
        color: "#313244"
        border.color: field.activeFocus ? "#89b4fa" : "#585b70"
        border.width: 2
        radius: 4

        TextInput {
            id: field
            anchors { fill: parent; margins: 8 }
            color: "white"
            focus: true          // claims focus within this FocusScope
            verticalAlignment: TextInput.AlignVCenter
            Keys.onTabPressed: nextItemInFocusChain().forceActiveFocus()
        }
    }
}
```

```qml
// Form.qml — host two LabeledInput components
import QtQuick 2.15
import QtQuick.Window 2.15

Window {
    visible: true; width: 380; height: 180
    color: "#1e1e2e"
    title: "FocusScope Demo"

    Column {
        anchors.centerIn: parent
        spacing: 16

        LabeledInput {
            id: nameInput
            label: "Name:"
            focus: true          // this scope is initially active
        }

        LabeledInput {
            id: emailInput
            label: "Email:"
        }
    }
}
```

### C++ — Creating a FocusScope Programmatically

```cpp
#include <QQuickItem>
#include <QQmlEngine>
#include <QQmlComponent>

// Dynamically instantiate a FocusScope and embed a child
void buildFocusScope(QQuickItem *parent, QQmlEngine *engine)
{
    QQmlComponent comp(engine);
    comp.setData(R"(
        import QtQuick 2.15
        FocusScope {
            width: 200; height: 40
            TextInput {
                anchors.fill: parent
                focus: true
                color: "white"
            }
        }
    )", QUrl());

    QQuickItem *scope = qobject_cast<QQuickItem*>(comp.create());
    if (scope) {
        scope->setParentItem(parent);
        // Give this scope the active focus
        scope->forceActiveFocus(Qt::OtherFocusReason);
    }
}
```

---

## Key Handling with Keys.onPressed

### Overview of the Keys Attached Property

The `Keys` attached property intercepts keyboard events on any `Item`. It fires *before* the
item's parent chain (pre-handler) and optionally after (post-handler). Events can be
accepted to stop propagation.

**Commonly Used Handlers**

| Handler | Trigger |
|---|---|
| `Keys.onPressed` | Any key press |
| `Keys.onReleased` | Any key release |
| `Keys.onReturnPressed` | Return / Enter |
| `Keys.onTabPressed` | Tab |
| `Keys.onBacktabPressed` | Shift+Tab |
| `Keys.onEscapePressed` | Escape |
| `Keys.onUpPressed` | Up arrow |
| `Keys.onDownPressed` | Down arrow |
| `Keys.onLeftPressed` | Left arrow |
| `Keys.onRightPressed` | Right arrow |
| `Keys.onDeletePressed` | Delete |

### ASCII Illustration — Key Event Flow

```
  Key Press Event
       |
       v
  Item with Keys.priority: Keys.BeforeItem
  +------------------------------------------+
  |  Keys.onPressed  (pre-handler)            |
  |   -> if event.accepted = true  STOP       |
  +------------------------------------------+
       |
       v
  Item's own default key handling
  (e.g., TextInput cursor movement)
       |
       v
  Keys.priority: Keys.AfterItem (post-handler)
  +------------------------------------------+
  |  Keys.onPressed (post-handler)            |
  +------------------------------------------+
       |
       v
  Parent item (event bubbles up)
```

### QML Code Example — Game-Style WASD Navigation

```qml
import QtQuick 2.15
import QtQuick.Window 2.15

Window {
    visible: true; width: 480; height: 360
    color: "#1e1e2e"
    title: "Keys.onPressed Demo"

    Rectangle {
        id: player
        width: 40; height: 40
        x: 220; y: 160
        color: "#89b4fa"
        radius: 6
        focus: true              // player receives key events

        property int step: 16

        Keys.onPressed: function(event) {
            switch (event.key) {
            case Qt.Key_W: case Qt.Key_Up:    y -= step; break
            case Qt.Key_S: case Qt.Key_Down:  y += step; break
            case Qt.Key_A: case Qt.Key_Left:  x -= step; break
            case Qt.Key_D: case Qt.Key_Right: x += step; break
            case Qt.Key_R:
                x = 220; y = 160          // reset
                break
            default:
                return                    // don't accept; let it bubble
            }
            event.accepted = true         // consume the event
        }

        Text {
            anchors.centerIn: parent
            text: "▶"
            color: "#1e1e2e"
            font.pixelSize: 20
        }
    }

    Text {
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
        bottomPadding: 10
        text: "WASD / Arrow keys to move  •  R to reset"
        color: "#6c7086"
        font.pixelSize: 13
    }
}
```

### QML Code Example — Priority and Forwarding

```qml
import QtQuick 2.15

Rectangle {
    width: 400; height: 200
    focus: true

    // Pre-handler: intercept Escape before the item gets it
    Keys.priority: Keys.BeforeItem
    Keys.onEscapePressed: {
        console.log("Escape caught pre-item")
        event.accepted = true
    }

    TextInput {
        id: editor
        anchors.fill: parent
        anchors.margins: 20
        focus: true
        color: "white"
        font.pixelSize: 16
        text: "Type here..."

        // Post-handler on the TextInput itself
        Keys.priority: Keys.AfterItem
        Keys.onReturnPressed: {
            console.log("Enter after TextInput handled it")
        }
    }

    // Forward all unhandled keys to another item
    Keys.forwardTo: [editor]
}
```

### C++ — Installing a Key Event Filter

```cpp
// KeyFilter.h
#pragma once
#include <QObject>
#include <QQuickItem>

class KeyFilter : public QObject
{
    Q_OBJECT
public:
    explicit KeyFilter(QQuickItem *target, QObject *parent = nullptr)
        : QObject(parent)
    {
        // Install as an event filter on the QQuickItem's window later,
        // or use QQuickItem::installEventFilter after the window is shown.
        Q_UNUSED(target)
    }

    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent*>(event);
            if (ke->key() == Qt::Key_F1) {
                emit helpRequested();
                return true;   // consume
            }
        }
        return QObject::eventFilter(watched, event);
    }

Q_SIGNALS:
    void helpRequested();
};
```

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include "KeyFilter.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));

    QQuickWindow *win = qobject_cast<QQuickWindow*>(
        engine.rootObjects().first());

    auto *filter = new KeyFilter(nullptr, &app);
    win->installEventFilter(filter);

    QObject::connect(filter, &KeyFilter::helpRequested, [](){
        qDebug("F1 pressed – show help");
    });

    return app.exec();
}
```

---

## Qt Quick Accessibility — Accessible Attached Property

### Purpose

The `Accessible` attached property annotates QML items with semantic metadata that assistive
technologies (screen readers, braille displays, switch access) consume via the platform
accessibility API (MSAA/UIA on Windows, AT-SPI2 on Linux, NSAccessibility on macOS).

### Core Properties

| Property | Type | Purpose |
|---|---|---|
| `Accessible.role` | enum | What kind of control this is |
| `Accessible.name` | string | Short human-readable label |
| `Accessible.description` | string | Longer descriptive text |
| `Accessible.focusable` | bool | Whether AT can navigate here |
| `Accessible.focused` | bool | Mirrors activeFocus for AT |
| `Accessible.checkable` | bool | For toggle-type controls |
| `Accessible.checked` | bool | Current checked state |
| `Accessible.enabled` | bool | Whether the control is enabled |
| `Accessible.passwordEdit` | bool | Mask text for passwords |
| `Accessible.ignored` | bool | Exclude from AT entirely |

### Common Roles

```
Accessible.Button       Accessible.CheckBox
Accessible.RadioButton  Accessible.Slider
Accessible.SpinBox      Accessible.TextField
Accessible.TextEdit     Accessible.ComboBox
Accessible.List         Accessible.ListItem
Accessible.Table        Accessible.ColumnHeader
Accessible.RowHeader    Accessible.Link
Accessible.Heading      Accessible.StaticText
Accessible.Dialog       Accessible.Window
Accessible.Pane         Accessible.Grouping
```

### ASCII Illustration — Accessibility Tree

```
  QML Visual Tree               Accessibility Tree (AT sees)
  +---------------------+       +------------------------------+
  | Rectangle           |       |  [ignored – no role]         |
  |  +---------------+  |  =>   |  Button: "Save document"     |
  |  | Rectangle     |  |       |    State: enabled, focusable |
  |  |  (button)     |  |       |    Description: "Saves file" |
  |  +---------------+  |       |                              |
  |  +---------------+  |       |  TextField: "Search"         |
  |  | TextInput     |  |       |    State: enabled, editable  |
  |  +---------------+  |       +------------------------------+
  +---------------------+
```

### QML Code Example — Accessible Button and TextField

```qml
import QtQuick 2.15
import QtQuick.Window 2.15

Window {
    visible: true; width: 400; height: 260
    color: "#1e1e2e"
    title: "Accessibility Demo"

    // ── Custom Button ──────────────────────────────────────────
    Rectangle {
        id: saveBtn
        x: 40; y: 40; width: 140; height: 44
        color: activeFocus ? "#89b4fa" : "#313244"
        border.color: activeFocus ? "white" : "#585b70"
        border.width: 2
        radius: 6
        focus: true

        // Semantic metadata for screen readers
        Accessible.role: Accessible.Button
        Accessible.name: "Save document"
        Accessible.description: "Saves the current document to disk"
        Accessible.focusable: true
        Accessible.focused: activeFocus
        Accessible.onPressAction: saveBtn.clicked()  // AT can activate

        signal clicked
        onClicked: console.log("saved")

        Keys.onReturnPressed: clicked()
        Keys.onSpacePressed:  clicked()

        Text {
            anchors.centerIn: parent
            text: "Save"
            color: "white"
            font.bold: true
        }
    }

    // ── Custom CheckBox ───────────────────────────────────────
    Rectangle {
        id: checkBox
        x: 40; y: 110; width: 200; height: 44
        color: "transparent"
        focus: false

        property bool checked: false

        Accessible.role: Accessible.CheckBox
        Accessible.name: "Remember me"
        Accessible.checkable: true
        Accessible.checked: checkBox.checked
        Accessible.focusable: true
        Accessible.focused: activeFocus

        Keys.onSpacePressed: checked = !checked
        Keys.onReturnPressed: checked = !checked

        Rectangle {
            id: tick
            width: 24; height: 24
            anchors.verticalCenter: parent.verticalCenter
            color: checkBox.checked ? "#89b4fa" : "#313244"
            border.color: checkBox.activeFocus ? "white" : "#585b70"
            border.width: 2
            radius: 4

            Text {
                anchors.centerIn: parent
                text: checkBox.checked ? "✓" : ""
                color: "#1e1e2e"
                font.bold: true
            }
        }

        Text {
            anchors { left: tick.right; leftMargin: 10; verticalCenter: parent.verticalCenter }
            text: "Remember me"
            color: "#cdd6f4"
        }
    }

    // ── Password Field ────────────────────────────────────────
    Rectangle {
        x: 40; y: 180; width: 200; height: 44
        color: "#313244"
        border.color: pwInput.activeFocus ? "#89b4fa" : "#585b70"
        border.width: 2; radius: 4

        TextInput {
            id: pwInput
            anchors { fill: parent; margins: 8 }
            echoMode: TextInput.Password
            color: "white"
            font.pixelSize: 15
            verticalAlignment: TextInput.AlignVCenter

            Accessible.role: Accessible.EditableText
            Accessible.name: "Password"
            Accessible.description: "Enter your password"
            Accessible.passwordEdit: true
            Accessible.focusable: true
            Accessible.focused: activeFocus
        }
    }
}
```

### C++ — Checking Accessibility from QQuickItem

```cpp
#include <QAccessible>
#include <QAccessibleInterface>
#include <QQuickItem>
#include <QQuickWindow>

void inspectAccessibility(QQuickWindow *window)
{
    // Obtain the accessibility interface for the window
    QAccessibleInterface *iface =
        QAccessible::queryAccessibleInterface(window);

    if (!iface) {
        qWarning("Accessibility not available");
        return;
    }

    qDebug() << "Window role:"  << iface->role();
    qDebug() << "Window name:"  << iface->text(QAccessible::Name);
    qDebug() << "Child count:"  << iface->childCount();

    // Walk children
    for (int i = 0; i < iface->childCount(); ++i) {
        QAccessibleInterface *child = iface->child(i);
        if (child) {
            qDebug() << "  Child" << i
                     << "role:"   << child->role()
                     << "name:"   << child->text(QAccessible::Name);
        }
    }
}
```

```cpp
// Expose a custom C++ QQuickItem to accessibility
// CustomButton.h
#pragma once
#include <QQuickItem>
#include <QAccessibleInterface>

class CustomButton : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QString label READ label WRITE setLabel NOTIFY labelChanged)
public:
    explicit CustomButton(QQuickItem *parent = nullptr);

    QString label() const { return m_label; }
    void setLabel(const QString &l) {
        if (m_label != l) { m_label = l; emit labelChanged(); }
    }

    // Called by Qt accessibility subsystem
    QAccessible::Role accessibleRole() const override {
        return QAccessible::Button;
    }

Q_SIGNALS:
    void labelChanged();
    void clicked();

protected:
    void mousePressEvent(QMouseEvent *) override { emit clicked(); }
    void keyPressEvent(QKeyEvent *ev) override {
        if (ev->key() == Qt::Key_Return || ev->key() == Qt::Key_Space)
            emit clicked();
        else
            QQuickItem::keyPressEvent(ev);
    }

private:
    QString m_label;
};
```

---

## Keyboard Navigation Loops

### The Navigation Problem

Without explicit wiring, Tab/Shift+Tab traversal follows document order, which may be
counter-intuitive for non-linear layouts (e.g., circular control groups, modals, toolbars).
Qt Quick provides two complementary mechanisms:

1. **Automatic chaining** via `KeyNavigation` attached property
2. **Manual override** via `nextItemInFocusChain()` / `forceActiveFocus()`
3. **Closing the loop** — making the last item wrap back to the first

### ASCII Illustration — Navigation Loop

```
  Linear (default Tab order):
  [Field A] --> [Field B] --> [Field C] --> (leaves window?)

  Closed Loop:
  +--------------------------------------------------+
  |                                                  |
  v                                                  |
  [Field A] --> [Field B] --> [Field C] --> [Btn OK] -+
     ^                                        |
     +---- Shift+Tab wraps here too ----------+
```

### ASCII Illustration — 2D KeyNavigation Grid

```
  KeyNavigation.right / .left / .up / .down

       Col 0       Col 1       Col 2
  Row0 [ Btn00 ] <-> [ Btn01 ] <-> [ Btn02 ]
          ^               ^               ^
          |               |               |
  Row1 [ Btn10 ] <-> [ Btn11 ] <-> [ Btn12 ]
          ^               ^               ^
          |               |               |
  Row2 [ Btn20 ] <-> [ Btn21 ] <-> [ Btn22 ]

  Top row up    -> wraps to bottom row (manual)
  Bottom row down -> wraps to top row (manual)
```

### QML Code Example — Closed Tab Loop

```qml
import QtQuick 2.15
import QtQuick.Window 2.15

Window {
    visible: true; width: 400; height: 300
    color: "#1e1e2e"
    title: "Focus Loop Demo"

    // Helper component
    component FocusBox: Rectangle {
        property alias label: lbl.text
        width: 120; height: 44
        color: activeFocus ? "#89b4fa" : "#313244"
        border.color: activeFocus ? "white" : "#585b70"
        border.width: 2; radius: 6
        focus: false

        Text { id: lbl; anchors.centerIn: parent; color: "white" }
    }

    Column {
        anchors.centerIn: parent
        spacing: 16

        FocusBox { id: f1; label: "Field 1"; focus: true  }
        FocusBox { id: f2; label: "Field 2" }
        FocusBox { id: f3; label: "Field 3" }
        FocusBox { id: f4; label: "OK"      }
    }

    // ── Wire Tab / Shift+Tab in a closed loop ──────────────────
    Keys.forwardTo: [f1, f2, f3, f4]   // let window distribute events

    // Intercept Tab on last item -> wrap to first
    Component.onCompleted: {
        [f1, f2, f3, f4].forEach(function(item) {
            item.Keys.onTabPressed = function(event) {
                var chain = [f1, f2, f3, f4]
                var idx   = chain.indexOf(item)
                chain[(idx + 1) % chain.length].forceActiveFocus(Qt.TabFocusReason)
                event.accepted = true
            }
            item.Keys.onBacktabPressed = function(event) {
                var chain = [f1, f2, f3, f4]
                var idx   = chain.indexOf(item)
                chain[(idx + 3) % chain.length].forceActiveFocus(Qt.BacktabFocusReason)
                event.accepted = true
            }
        })
    }
}
```

### QML Code Example — 2D Grid with KeyNavigation

```qml
import QtQuick 2.15
import QtQuick.Window 2.15

Window {
    visible: true; width: 360; height: 320
    color: "#1e1e2e"
    title: "2D KeyNavigation Grid"

    // 3×3 grid of navigable cells
    Grid {
        anchors.centerIn: parent
        columns: 3; rows: 3; spacing: 12

        Repeater {
            model: ["A","B","C","D","E","F","G","H","I"]
            Rectangle {
                id: cell
                required property string modelData
                required property int    index
                width: 80; height: 60
                color: activeFocus ? "#89b4fa" : "#313244"
                border.color: activeFocus ? "white" : "#585b70"
                border.width: 2; radius: 6
                focus: index === 0

                Text {
                    anchors.centerIn: parent
                    text: parent.modelData
                    color: "white"
                    font.pixelSize: 22; font.bold: true
                }
            }
        }
    }

    // Wire navigation after all children are created
    Component.onCompleted: {
        var cells = []
        // Collect the 9 Rectangle items (skip the Grid and Repeater)
        for (var i = 0; i < contentItem.children.length; ++i)
            cells.push(/* ... collected via objectName in real code */)

        // For brevity – a real implementation iterates the grid's children
        // and sets KeyNavigation.right/left/up/down on each cell,
        // with wrapping at edges.
    }
}
```

### QML Code Example — KeyNavigation Attached Property (Explicit Wiring)

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Window 2.15

Window {
    visible: true; width: 420; height: 200
    color: "#1e1e2e"
    title: "KeyNavigation Demo"

    Row {
        anchors.centerIn: parent; spacing: 20

        Button {
            id: btnA; text: "Cancel"
            focus: true
            // Tab  -> btnB,  Shift+Tab -> btnC  (loop)
            KeyNavigation.right: btnB
            KeyNavigation.tab:   btnB
            KeyNavigation.left:  btnC
            KeyNavigation.backtab: btnC
        }

        Button {
            id: btnB; text: "Apply"
            KeyNavigation.right: btnC
            KeyNavigation.tab:   btnC
            KeyNavigation.left:  btnA
            KeyNavigation.backtab: btnA
        }

        Button {
            id: btnC; text: "OK"
            KeyNavigation.right: btnA    // wrap back
            KeyNavigation.tab:   btnA
            KeyNavigation.left:  btnB
            KeyNavigation.backtab: btnB
        }
    }
}
```

### C++ — Querying and Manipulating the Focus Chain

```cpp
// FocusChainHelper.h
#pragma once
#include <QQuickItem>
#include <QVector>

class FocusChainHelper
{
public:
    // Collect all focusable items under 'root' in tab order
    static QVector<QQuickItem*> collectFocusable(QQuickItem *root)
    {
        QVector<QQuickItem*> result;
        walkTree(root, result);
        return result;
    }

    // Move focus to next item; wrap if at end
    static void focusNext(QQuickItem *current, QQuickItem *root)
    {
        auto chain = collectFocusable(root);
        int idx = chain.indexOf(current);
        if (idx < 0) return;
        chain[(idx + 1) % chain.size()]
            ->forceActiveFocus(Qt::TabFocusReason);
    }

    // Move focus to previous item; wrap if at start
    static void focusPrev(QQuickItem *current, QQuickItem *root)
    {
        auto chain = collectFocusable(root);
        int idx = chain.indexOf(current);
        if (idx < 0) return;
        int prev = (idx - 1 + chain.size()) % chain.size();
        chain[prev]->forceActiveFocus(Qt::BacktabFocusReason);
    }

private:
    static void walkTree(QQuickItem *item, QVector<QQuickItem*> &out)
    {
        if (!item) return;
        if (item->isFocusScope() || item->activeFocusOnTab())
            out.append(item);
        for (auto *child : item->childItems())
            walkTree(child, out);
    }
};
```

```cpp
// Usage in a QML-exposed C++ controller
#include <QQmlApplicationEngine>
#include <QQuickWindow>
#include "FocusChainHelper.h"

void trapFocusInDialog(QQuickWindow *win, const QString &dialogName)
{
    QQuickItem *dialog = win->findChild<QQuickItem*>(dialogName);
    if (!dialog) return;

    // Install event filter on the window to catch Tab/Shift+Tab
    // and redirect to FocusChainHelper::focusNext/focusPrev
    // relative to `dialog` instead of the whole window.
    Q_UNUSED(dialog)
    // (full implementation uses QObject::installEventFilter)
}
```

---

## C++ Integration: QQuickItem Focus API

### Key Methods and Signals

```cpp
// QQuickItem focus API summary

class QQuickItem : public QObject, public QQmlParserStatus
{
    // Properties
    bool hasFocus()       const;  // == QML focus
    bool hasActiveFocus() const;  // == QML activeFocus
    bool isFocusScope()   const;

    // Methods
    void forceActiveFocus(Qt::FocusReason reason = Qt::OtherFocusReason);
    QQuickItem *nextItemInFocusChain(bool forward = true);
    bool activeFocusOnTab() const;
    void setActiveFocusOnTab(bool);

    // Signals
    void focusChanged(bool);
    void activeFocusChanged(bool);

protected:
    // Override in subclasses for custom key handling
    virtual void keyPressEvent(QKeyEvent *event);
    virtual void keyReleaseEvent(QKeyEvent *event);
    virtual void focusInEvent(QFocusEvent *event);
    virtual void focusOutEvent(QFocusEvent *event);
};
```

### C++ Custom Item with Full Focus/Key Support

```cpp
// NavigableItem.h
#pragma once
#include <QQuickPaintedItem>
#include <QPainter>

class NavigableItem : public QQuickPaintedItem
{
    Q_OBJECT
    Q_PROPERTY(QString text READ text WRITE setText NOTIFY textChanged)
    Q_PROPERTY(bool    checked READ checked WRITE setChecked NOTIFY checkedChanged)
public:
    explicit NavigableItem(QQuickItem *parent = nullptr)
        : QQuickPaintedItem(parent)
    {
        setAcceptedMouseButtons(Qt::LeftButton);
        setActiveFocusOnTab(true);   // participate in Tab chain
        setFlag(ItemAcceptsInputMethod);
    }

    QString text()    const { return m_text; }
    bool    checked() const { return m_checked; }

    void setText(const QString &t)  { m_text = t; emit textChanged(); update(); }
    void setChecked(bool c)         { m_checked = c; emit checkedChanged(); update(); }

    // Accessibility
    QAccessible::Role accessibleRole() const override {
        return QAccessible::CheckBox;
    }

    void paint(QPainter *p) override {
        p->setRenderHint(QPainter::Antialiasing);
        // Outer box
        QPen pen(hasActiveFocus() ? QColor("#89b4fa") : QColor("#585b70"), 2);
        p->setPen(pen);
        p->setBrush(QColor(m_checked ? "#89b4fa" : "#313244"));
        p->drawRoundedRect(boundingRect().adjusted(1,1,-1,-1), 6, 6);
        // Check mark
        if (m_checked) {
            p->setPen(QPen(QColor("#1e1e2e"), 3));
            QRectF r = boundingRect();
            p->drawLine(r.left()+8, r.center().y(),
                        r.center().x(), r.bottom()-8);
            p->drawLine(r.center().x(), r.bottom()-8,
                        r.right()-6, r.top()+8);
        }
        // Label
        p->setPen(QColor("#cdd6f4"));
        p->drawText(boundingRect().adjusted(40, 0, 0, 0),
                    Qt::AlignVCenter | Qt::AlignLeft, m_text);
    }

protected:
    void keyPressEvent(QKeyEvent *ev) override {
        if (ev->key() == Qt::Key_Space || ev->key() == Qt::Key_Return) {
            setChecked(!m_checked);
            ev->accept();
        } else {
            QQuickPaintedItem::keyPressEvent(ev);
        }
    }

    void mousePressEvent(QMouseEvent *ev) override {
        forceActiveFocus(Qt::MouseFocusReason);
        setChecked(!m_checked);
        ev->accept();
    }

    void focusInEvent(QFocusEvent *ev) override {
        update();   // repaint to show focus ring
        QQuickPaintedItem::focusInEvent(ev);
    }

    void focusOutEvent(QFocusEvent *ev) override {
        update();   // repaint to remove focus ring
        QQuickPaintedItem::focusOutEvent(ev);
    }

Q_SIGNALS:
    void textChanged();
    void checkedChanged();

private:
    QString m_text;
    bool    m_checked = false;
};
```

```cpp
// Registration in main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "NavigableItem.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    qmlRegisterType<NavigableItem>("MyControls", 1, 0, "NavigableItem");

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

```qml
// main.qml – using the C++ item
import QtQuick 2.15
import QtQuick.Window 2.15
import MyControls 1.0

Window {
    visible: true; width: 360; height: 220
    color: "#1e1e2e"

    Column {
        anchors.centerIn: parent
        spacing: 12

        NavigableItem {
            width: 260; height: 44
            text: "Enable notifications"
            focus: true
        }
        NavigableItem {
            width: 260; height: 44
            text: "Dark mode"
            checked: true
        }
        NavigableItem {
            width: 260; height: 44
            text: "Sync on startup"
        }
    }
}
```

---

## Complete Worked Example

The following integrates all five concepts — `focus`/`activeFocus`, `FocusScope`, `Keys`,
`Accessible`, and navigation loops — into a single self-contained mini login form.

```
  ASCII Layout
  +--------------------------------------------+
  |  [ Login Form                             ] |
  |                                             |
  |  Username: [________________________]       |
  |  Password: [************************]       |
  |                                             |
  |  [   Cancel   ]         [   Login   ]       |
  |                                             |
  |  Tab order:  Username -> Password ->        |
  |              Cancel   -> Login   -> (loop)  |
  +--------------------------------------------+
```

```qml
// LoginForm.qml
import QtQuick 2.15
import QtQuick.Window 2.15

Window {
    id: root
    visible: true
    width: 440; height: 280
    color: "#1e1e2e"
    title: "Login"

    Accessible.role: Accessible.Dialog
    Accessible.name: "Login dialog"

    // ── Helper component: labelled text field ──────────────────
    component Field: FocusScope {
        id: fieldScope
        width: 280; height: 44
        property alias label:       lbl.text
        property alias text:        inp.text
        property alias echoMode:    inp.echoMode
        property alias displayText: inp.displayText

        Text {
            id: lbl
            width: 80
            anchors.verticalCenter: parent.verticalCenter
            color: "#a6adc8"
            font.pixelSize: 14
            horizontalAlignment: Text.AlignRight
        }

        Rectangle {
            anchors { left: lbl.right; leftMargin: 8; right: parent.right }
            height: parent.height
            color: "#313244"
            border.color: inp.activeFocus ? "#89b4fa" : "#585b70"
            border.width: 2; radius: 6

            TextInput {
                id: inp
                anchors { fill: parent; margins: 10 }
                color: "white"
                font.pixelSize: 14
                verticalAlignment: TextInput.AlignVCenter
                focus: true   // claims focus within FocusScope

                Accessible.role: Accessible.EditableText
                Accessible.name: fieldScope.label
                Accessible.focusable: true
                Accessible.focused: activeFocus
                Accessible.passwordEdit: echoMode === TextInput.Password
            }
        }
    }

    // ── Helper component: button ───────────────────────────────
    component Btn: Rectangle {
        id: btn
        width: 110; height: 44
        radius: 6
        color: activeFocus ? "#89b4fa" : (primary ? "#45475a" : "#313244")
        border.color: activeFocus ? "white" : "#585b70"
        border.width: 2

        property bool   primary: false
        property alias  label:   txt.text
        signal clicked

        Accessible.role: Accessible.Button
        Accessible.name: label
        Accessible.focusable: true
        Accessible.focused: activeFocus
        Accessible.onPressAction: btn.clicked()

        Keys.onReturnPressed: clicked()
        Keys.onSpacePressed:  clicked()

        Text {
            id: txt
            anchors.centerIn: parent
            color: parent.activeFocus ? "#1e1e2e" : "#cdd6f4"
            font.pixelSize: 14; font.bold: parent.primary
        }
    }

    // ── Form layout ────────────────────────────────────────────
    Column {
        anchors.centerIn: parent
        spacing: 16

        Field {
            id: userField
            label: "Username:"
            focus: true     // first focus scope active on startup
        }

        Field {
            id: passField
            label: "Password:"
            echoMode: TextInput.Password
        }

        Row {
            spacing: 20
            anchors.right: userField.right

            Btn {
                id: cancelBtn
                label: "Cancel"
                onClicked: Qt.quit()
            }

            Btn {
                id: loginBtn
                label: "Login"
                primary: true
                onClicked: console.log("Login:", userField.text)
            }
        }
    }

    // ── Closed Tab-navigation loop across the four focus points ─
    Component.onCompleted: {
        var stops = [userField, passField, cancelBtn, loginBtn]

        stops.forEach(function(item, i) {
            item.Keys.onTabPressed = function(ev) {
                stops[(i + 1) % stops.length].forceActiveFocus(Qt.TabFocusReason)
                ev.accepted = true
            }
            item.Keys.onBacktabPressed = function(ev) {
                stops[(i + stops.length - 1) % stops.length]
                    .forceActiveFocus(Qt.BacktabFocusReason)
                ev.accepted = true
            }
        })
    }

    // Escape closes the window
    Keys.onEscapePressed: Qt.quit()
}
```

---

## Summary

| Concept | Key Points |
|---|---|
| **`focus`** | Declarative request for focus within the current scope; may be `true` on multiple items simultaneously |
| **`activeFocus`** | Read-only; exactly one item per scene has `activeFocus: true`; use this to drive visual state |
| **`FocusScope`** | Partitions the item tree so each scope independently remembers its focused child; essential for reusable components and panels |
| **`Keys`** | Attached property providing per-key handlers (`onPressed`, `onReturnPressed`, etc.); supports priority ordering (before/after item) and event forwarding |
| **`Accessible`** | Attached property annotating items with semantic roles, names, states, and actions for screen readers and other assistive technologies |
| **Navigation loops** | Achieved via `KeyNavigation` attached property for explicit directional wiring, or manually with `forceActiveFocus()` and modulo arithmetic to wrap Tab/Shift+Tab |
| **C++ API** | `QQuickItem::forceActiveFocus()`, `activeFocusOnTab()`, `keyPressEvent()`, `focusInEvent()`, `accessibleRole()` provide complete programmatic control |

### Design Checklist

```
  [ ] Every interactive item has focus: true or activeFocusOnTab: true
  [ ] Custom components wrap internal items in FocusScope
  [ ] Visual focus indicator tied to activeFocus (not focus)
  [ ] Keys.onPressed/onReturnPressed wired for keyboard activation
  [ ] Accessible.role, .name set on every custom control
  [ ] Accessible.focused mirrors activeFocus
  [ ] Tab order forms a closed loop — no dead ends
  [ ] Modal dialogs trap focus within themselves
  [ ] KeyNavigation.tab / .backtab explicitly close wrapping loops
```

---

*Qt version referenced: Qt 6.x / Qt Quick 2.15*
*C++ standard: C++17*