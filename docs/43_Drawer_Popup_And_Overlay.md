# 43. Drawer, Popup & Overlay in Qt Quick Controls 2

- **Popup base type** — properties, signals, open/close transitions in QML
- **Modal vs Non-modal** — how `modal: true/false` affects input blocking, with ASCII stack diagrams showing the scrim layer
- **Overlay** — `Overlay.modal`, `Overlay.modeless`, and `Overlay.overlay` item access for custom decoration
- **Drawer** — all four edge attachments, `position` 0.0–1.0, `interactive` drag, and the Bottom Sheet pattern with ASCII layouts
- **Z-ordering** — stacking rules, multiple popup interaction, and explicit `z` override
- **C++ Integration** — a full `PopupController` class with `Q_PROPERTY` bindings, context registration, and QML binding examples
- **Full combined example** — a single QML file demonstrating all concepts together, with ASCII wireframes showing the UI in each state
- **Summary table and design checklist** — quick reference for best practices

---

## Table of Contents

1. [Introduction](#1-introduction)
2. [Popup — The Base Type](#2-popup--the-base-type)
3. [Modal vs Non-Modal Popups](#3-modal-vs-non-modal-popups)
4. [Overlay Backgrounds](#4-overlay-backgrounds)
5. [Drawer — Edge-Attached Panel](#5-drawer--edge-attached-panel)
6. [Z-Ordering and Stacking](#6-z-ordering-and-stacking)
7. [Practical C++ Integration](#7-practical-c-integration)
8. [Full Combined Example](#8-full-combined-example)
9. [Summary](#9-summary)

---

## 1. Introduction

Qt Quick Controls 2 provides a layered system for transient UI elements that appear above the
main application content. The three central players are:

- **Popup** — the base type for floating, dismissable panels
- **Overlay** — the transparent or semi-transparent scrim rendered behind all popups
- **Drawer** — a panel that slides in from any screen edge

These components interact through a shared stacking layer managed by the QML scene graph,
ensuring correct z-order, input blocking, and visual presentation.

```
+-----------------------------------------------+
|              Application Window               |
|  +-------------------------------------------+|
|  |          Main Content (z=0)               ||
|  |                                           ||
|  |   [Button]  [Label]  [Image]              ||
|  +-------------------------------------------+|
|  +-------------------------------------------+|
|  |     Overlay / Scrim (z=1, optional)       ||  <-- Overlay item
|  +-------------------------------------------+|
|  +-------------------+                        |
|  |   Popup / Drawer  |  (z=2, topmost)        |  <-- Popup / Drawer
|  |   (floating UI)   |                        |
|  +-------------------+                        |
+-----------------------------------------------+
```

The `ApplicationWindow` from `QtQuick.Controls` is required as the root to use Overlays
and Drawers correctly. Without it, the overlay mechanism will not function.

---

## 2. Popup — The Base Type

`Popup` is an abstract base that all overlay controls inherit from (`Dialog`, `Menu`,
`Drawer`, `ToolTip`). It is **not** a visual Item by itself; it needs to be placed inside
an `ApplicationWindow`.

### Key Properties

| Property         | Type    | Description                                               |
|------------------|---------|-----------------------------------------------------------|
| `visible`        | bool    | Opens/closes the popup                                    |
| `modal`          | bool    | Blocks input to items behind when `true`                  |
| `dim`            | bool    | Whether the overlay background is dimmed                  |
| `closePolicy`    | flags   | When the popup closes (click outside, Escape, etc.)       |
| `x`, `y`         | real    | Position relative to parent or window                     |
| `width`, `height`| real    | Dimensions of the popup content area                      |
| `padding`        | real    | Internal content padding                                  |
| `enter`, `exit`  | Transition | Animation when opening/closing                         |
| `background`     | Item    | Background delegate                                       |
| `contentItem`    | Item    | Main content delegate                                     |

### Opening and Closing

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true
    width: 640
    height: 480
    title: "Popup Demo"

    Button {
        anchors.centerIn: parent
        text: "Open Popup"
        onClicked: myPopup.open()
    }

    Popup {
        id: myPopup
        x: 100
        y: 100
        width: 200
        height: 120
        padding: 12

        // Close by pressing Escape or clicking outside
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        contentItem: Column {
            spacing: 8
            Text { text: "Hello from Popup!" }
            Button {
                text: "Close"
                onClicked: myPopup.close()
            }
        }
    }
}
```

### Popup Signals

```qml
Popup {
    id: infoPopup

    onOpened:  console.log("Popup opened")
    onClosed:  console.log("Popup closed")
    onAboutToShow: console.log("About to show")
    onAboutToHide: console.log("About to hide")
}
```

### Open/Close Transitions

```qml
Popup {
    id: animatedPopup
    width: 300
    height: 200

    enter: Transition {
        NumberAnimation { property: "opacity"; from: 0.0; to: 1.0; duration: 200 }
        NumberAnimation { property: "scale";   from: 0.8; to: 1.0; duration: 200 }
    }
    exit: Transition {
        NumberAnimation { property: "opacity"; from: 1.0; to: 0.0; duration: 150 }
        NumberAnimation { property: "scale";   from: 1.0; to: 0.8; duration: 150 }
    }

    contentItem: Text { text: "Animated Popup"; anchors.centerIn: parent }
}
```

---

## 3. Modal vs Non-Modal Popups

### Non-Modal (Default)

A non-modal popup floats above the content but **does not block** input to items behind it.
The user can still interact with the main window while the popup is visible.

```
+-------------------------------+
|  Main Window                  |
|                               |
|  [Button still clickable]     |
|                               |
|      +-------------+          |
|      |  Non-Modal  |          |
|      |   Popup     |          |
|      +-------------+          |
|                               |
+-------------------------------+
  No scrim, background active
```

```qml
Popup {
    id: nonModalPopup
    modal: false          // default
    dim:   false          // no overlay scrim
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    contentItem: Text { text: "Non-modal: background is still interactive" }
}
```

### Modal

A modal popup renders a dimmed **Overlay** behind itself and blocks all pointer and keyboard
input to items beneath it. The user must dismiss the popup before interacting with the rest
of the application.

```
+-------------------------------+
|  Main Window                  |
|                               |
|  ::::::::::::::::::::::::     |
|  :  [Button - BLOCKED]  :     | <-- Overlay scrim (semi-transparent)
|  :                       :    |
|  :    +-------------+    :    |
|  :    |   MODAL     |    :    | <-- Popup on top
|  :    |   Popup     |    :    |
|  :    +-------------+    :    |
|  :::::::::::::::::::::::::::  |
+-------------------------------+
  Input to background BLOCKED
```

```qml
Popup {
    id: modalPopup
    modal: true          // blocks background input
    dim:   true          // shows dimmed overlay (default when modal: true)
    closePolicy: Popup.CloseOnEscape  // cannot close by clicking outside (modal)

    contentItem: Column {
        spacing: 10
        Text  { text: "You must respond to this dialog." }
        Button { text: "OK"; onClicked: modalPopup.close() }
    }
}
```

### closePolicy Flags

```qml
// Available flags (can be combined with |):
Popup.NoAutoClose                   // Never auto-close
Popup.CloseOnEscape                 // Close on Escape key
Popup.CloseOnPressOutside           // Close on press outside popup area
Popup.CloseOnPressOutsideParent     // Close on press outside parent item
Popup.CloseOnReleaseOutside         // Close on release outside popup
Popup.CloseOnReleaseOutsideParent   // Close on release outside parent

// Example: standard dialog behaviour
closePolicy: Popup.CloseOnEscape
```

---

## 4. Overlay Backgrounds

The `Overlay` is a singleton attached property that represents the scrim layer rendered
behind all open popups and drawers. It has two sub-properties for controlling appearance
in modal and non-modal contexts.

### Overlay.modal and Overlay.modeless

```qml
// Customize the overlay for ALL popups in the window
Overlay.modal: Rectangle {
    color: "#80000000"       // semi-transparent black for modal popups
}

Overlay.modeless: Rectangle {
    color: "#20000000"       // very light scrim for non-modal (optional)
}
```

These are set as **attached properties** on the `ApplicationWindow` or `Window`:

```qml
ApplicationWindow {
    id: root
    visible: true
    width: 640
    height: 480

    // Global overlay customization
    Overlay.modal: Rectangle {
        color: Color.transparent
        Rectangle {
            width: parent.width
            height: parent.height
            color: "#AA000000"  // dark scrim
            radius: 0
        }
    }

    Overlay.modeless: Rectangle {
        color: "#33000000"  // very faint scrim
    }
}
```

### Accessing the Overlay Item Directly

The `Overlay` singleton exposes the actual overlay `Item`, which you can use as a parent
for custom decorations or to query its geometry:

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true
    width: 640; height: 480

    Button {
        text: "Show Modal"
        onClicked: dlg.open()
    }

    Dialog {
        id: dlg
        modal: true
        title: "Confirm"
        standardButtons: Dialog.Ok | Dialog.Cancel
        Label { text: "Are you sure?" }
    }

    // Attach a spinner ON TOP of the overlay but BELOW the popup
    BusyIndicator {
        parent: Overlay.overlay           // Overlay.overlay is the actual Item
        anchors.centerIn: parent
        running: dlg.visible
        z: dlg.z - 1                      // below the dialog, above the scrim
    }
}
```

### Overlay Scrim Visualization

```
 Window
 +--------------------------------------------------+
 |  Background content (z=0)                        |
 |  +--------+      +----------+                    |
 |  | Widget |      |  Widget  |                    |
 |  +--------+      +----------+                    |
 +--------------------------------------------------+
 |  Overlay / Scrim layer (z=1)                     |
 |  ################################################|  <- dim rectangle
 |  # (semi-transparent, input-blocking if modal) # |
 |  ################################################|
 +--------------------------------------------------+
 |  Popup / Drawer (z=2)                            |
 |  +--------------------+                          |
 |  |  Floating content  |                          |
 |  +--------------------+                          |
 +--------------------------------------------------+
```

---

## 5. Drawer — Edge-Attached Panel

`Drawer` extends `Popup` and slides in from one of the four screen edges (`Qt.LeftEdge`,
`Qt.RightEdge`, `Qt.TopEdge`, `Qt.BottomEdge`). It supports both programmatic control and
interactive drag gestures.

### Basic Drawer

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true
    width: 640
    height: 480

    Button {
        text: "☰  Open Menu"
        onClicked: navDrawer.open()
    }

    Drawer {
        id: navDrawer
        width: 0.65 * parent.width   // 65% of window width
        height: parent.height         // full height
        edge: Qt.LeftEdge             // slides in from the left

        contentItem: Column {
            spacing: 0

            // Header
            Rectangle {
                width: parent.width
                height: 80
                color: "#3F51B5"
                Text {
                    anchors.centerIn: parent
                    text: "Navigation"
                    color: "white"
                    font.pixelSize: 20
                }
            }

            // Nav items
            Repeater {
                model: ["Home", "Profile", "Settings", "Help"]
                delegate: ItemDelegate {
                    width: navDrawer.availableWidth
                    text: modelData
                    onClicked: {
                        console.log("Navigate to:", modelData)
                        navDrawer.close()
                    }
                }
            }
        }
    }
}
```

### Drawer Edges

```
LEFT EDGE          RIGHT EDGE         TOP EDGE           BOTTOM EDGE
+---------+        +---------+        +---------+        +---------+
|###|     |        |     |###|        |#########|        |         |
|###|     |        |     |###|        |#########|        |         |
|###|     |        |     |###|        +---------+        +---------+
|###|     |        |     |###|        |         |        |#########|
|###|     |        |     |###|        |         |        |#########|
+---------+        +---------+        +---------+        +---------+
edge:              edge:              edge:              edge:
Qt.LeftEdge        Qt.RightEdge       Qt.TopEdge         Qt.BottomEdge
```

### Drawer Position and Drag

The `position` property goes from `0.0` (fully closed) to `1.0` (fully open).
Users can drag the drawer open/closed interactively.

```qml
Drawer {
    id: drawer
    width: 250
    height: parent.height
    edge: Qt.LeftEdge

    // Respond to drag position changes
    onPositionChanged: {
        // position is 0.0 -> 1.0
        mainContent.opacity = 1.0 - (position * 0.3)  // fade main content slightly
    }

    // Programmatic control
    Button {
        text: "Half-open"
        onClicked: drawer.position = 0.5
    }
}
```

### Interactive vs Non-Interactive Drawer

```qml
// Interactive (default): user can drag from edge to open
Drawer {
    id: drawerA
    interactive: true    // default
    edge: Qt.LeftEdge
    width: 250
    height: parent.height
}

// Non-interactive: only programmatic open/close, no drag gesture
Drawer {
    id: drawerB
    interactive: false   // disable drag gesture
    edge: Qt.RightEdge
    width: 250
    height: parent.height
}
```

### Bottom Sheet Pattern (Bottom Drawer)

```qml
Drawer {
    id: bottomSheet
    width: parent.width      // full width
    height: parent.height * 0.5
    edge: Qt.BottomEdge
    dim: true
    modal: true

    contentItem: Column {
        spacing: 12
        padding: 16

        // Handle bar
        Rectangle {
            width: 40
            height: 4
            radius: 2
            color: "#CCCCCC"
            anchors.horizontalCenter: parent.horizontalCenter
        }

        Text {
            text: "Share"
            font.pixelSize: 18
            font.bold: true
        }

        Row {
            spacing: 16
            Repeater {
                model: ["Copy", "Email", "Export", "Print"]
                delegate: Button { text: modelData }
            }
        }
    }
}
```

```
Bottom Sheet (closed)        Bottom Sheet (open)
+-----------------------+    +-----------------------+
|                       |    |                       |
|    Main Content       |    |    Main Content       |
|                       |    |  (dimmed by overlay)  |
|                       |    |                       |
|                       |    +-----------+           |
|                       |    |   ----    | <- handle |
|                       |    |  Share    |           |
|                       |    |           |           |
|                       |    | [Copy][Em]|           |
+-----------------------+    +-----------+           |
                             +-----------------------+
```

---

## 6. Z-Ordering and Stacking

Qt Quick Controls 2 manages z-order automatically through the `Overlay` item, but
understanding the rules helps when building complex UIs.

### The Z-Order Stack

```
z = N+1  |  Each successive popup opened gets a higher z
z = N    |  ...
z = 2    |  First popup's z
z = 1    |  Overlay scrim (always below all popups)
z = 0    |  Application content
```

### Multiple Popups — Last Opened on Top

When multiple popups are open simultaneously, the last one opened is rendered on top:

```qml
ApplicationWindow {
    visible: true
    width: 640; height: 480

    Button { text: "Open Both"; onClicked: { p1.open(); p2.open() } }

    // p2 will be rendered on top of p1 (opened last)
    Popup {
        id: p1
        x: 50; y: 100; width: 200; height: 100
        contentItem: Text { text: "Popup 1 (behind)" }
    }

    Popup {
        id: p2
        x: 120; y: 130; width: 200; height: 100
        contentItem: Text { text: "Popup 2 (on top)" }
    }
}
```

```
Z-ORDER VISUALIZATION (side view)
                          +------------------+
                          |    Popup 2 (top) |  z=3
             +------------------+            |
             |    Popup 1       |  z=2       |
+--------------------------------------------------+
| ################################################ |  Overlay scrim  z=1
+--------------------------------------------------+
|            Application Content                  |  z=0
+--------------------------------------------------+
```

### Explicit Z Control

You can manually set `z` to override stacking:

```qml
Popup {
    id: priorityPopup
    z: 100    // always above all other popups regardless of open order
    modal: true
    contentItem: Text { text: "Critical Alert!" }
}
```

### Drawer and Popup Z Interaction

```qml
ApplicationWindow {
    visible: true
    width: 640; height: 480

    Drawer {
        id: sideDrawer
        width: 250; height: parent.height
        edge: Qt.LeftEdge
        // z is managed by Overlay; drawer appears below any modal popup
    }

    Popup {
        id: confirmDialog
        modal: true
        // This will appear ABOVE the drawer because it is modal
        // and was opened after the drawer
        x: 200; y: 150; width: 220; height: 120
        contentItem: Text { text: "Dialog above drawer" }
    }
}
```

### Z-Ordering Rules Summary

```
Rule 1: All popups live in the Overlay layer (above all regular Items)
Rule 2: Within the Overlay, later-opened popups have higher z
Rule 3: Modal popups bring their own scrim (Overlay.modal background)
Rule 4: Setting z explicitly overrides automatic ordering
Rule 5: Drawer is a Popup and follows the same z rules
```

---

## 7. Practical C++ Integration

### Exposing a Popup Controller from C++

You can drive popup visibility and content from C++ using `QObject`-based controllers
registered as QML context objects or singletons.

```cpp
// popupcontroller.h
#pragma once
#include <QObject>
#include <QString>

class PopupController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool    visible READ visible WRITE setVisible NOTIFY visibleChanged)
    Q_PROPERTY(QString message READ message WRITE setMessage NOTIFY messageChanged)
    Q_PROPERTY(bool    modal   READ modal   WRITE setModal   NOTIFY modalChanged)

public:
    explicit PopupController(QObject *parent = nullptr);

    bool    visible() const { return m_visible; }
    QString message() const { return m_message; }
    bool    modal()   const { return m_modal;   }

    void setVisible(bool v);
    void setMessage(const QString &msg);
    void setModal(bool m);

public slots:
    // Call from C++ to show a message popup
    void showMessage(const QString &msg, bool modal = false);
    void dismiss();

signals:
    void visibleChanged();
    void messageChanged();
    void modalChanged();

private:
    bool    m_visible = false;
    QString m_message;
    bool    m_modal   = false;
};
```

```cpp
// popupcontroller.cpp
#include "popupcontroller.h"

PopupController::PopupController(QObject *parent)
    : QObject(parent) {}

void PopupController::setVisible(bool v)
{
    if (m_visible == v) return;
    m_visible = v;
    emit visibleChanged();
}

void PopupController::setMessage(const QString &msg)
{
    if (m_message == msg) return;
    m_message = msg;
    emit messageChanged();
}

void PopupController::setModal(bool m)
{
    if (m_modal == m) return;
    m_modal = m;
    emit modalChanged();
}

void PopupController::showMessage(const QString &msg, bool modal)
{
    setMessage(msg);
    setModal(modal);
    setVisible(true);
}

void PopupController::dismiss()
{
    setVisible(false);
}
```

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "popupcontroller.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    // Register controller as a context property
    PopupController controller;
    engine.rootContext()->setContextProperty("popupController", &controller);

    // Alternatively, register as a singleton type:
    // qmlRegisterSingletonInstance("MyApp", 1, 0, "PopupController", &controller);

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));

    // Trigger from C++ after a delay (simulating an async event)
    QTimer::singleShot(3000, [&controller]() {
        controller.showMessage("Network error detected!", true);
    });

    return app.exec();
}
```

```qml
// main.qml — bound to C++ controller
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true
    width: 640; height: 480

    Button {
        text: "Trigger from QML"
        onClicked: popupController.showMessage("Hello from QML!", false)
    }

    Popup {
        // Bind directly to C++ properties
        visible: popupController.visible
        modal:   popupController.modal
        dim:     popupController.modal

        x: (parent.width  - width)  / 2
        y: (parent.height - height) / 2
        width:  320
        height: 150

        closePolicy: Popup.CloseOnEscape

        onClosed: popupController.dismiss()

        contentItem: Column {
            spacing: 12; padding: 16
            Text  { text: popupController.message; wrapMode: Text.WordWrap; width: 280 }
            Button { text: "OK"; onClicked: popupController.dismiss() }
        }
    }
}
```

### Registering a QML Drawer Controller

```cpp
// drawerstate.h
#pragma once
#include <QObject>

class DrawerState : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool open READ isOpen WRITE setOpen NOTIFY openChanged)

public:
    explicit DrawerState(QObject *parent = nullptr);

    bool isOpen() const { return m_open; }

public slots:
    void setOpen(bool open);
    void toggle();

signals:
    void openChanged();

private:
    bool m_open = false;
};
```

```cpp
// drawerstate.cpp
#include "drawerstate.h"

DrawerState::DrawerState(QObject *parent) : QObject(parent) {}

void DrawerState::setOpen(bool open)
{
    if (m_open == open) return;
    m_open = open;
    emit openChanged();
}

void DrawerState::toggle()
{
    setOpen(!m_open);
}
```

```qml
// Using DrawerState from QML
Drawer {
    id: mainDrawer
    width: 260
    height: parent.height
    edge: Qt.LeftEdge

    // Two-way binding to C++ state
    visible: drawerState.open
    onOpened: drawerState.setOpen(true)
    onClosed:  drawerState.setOpen(false)
}

Button {
    text: "Toggle Drawer"
    onClicked: drawerState.toggle()    // calls C++ slot
}
```

---

## 8. Full Combined Example

A complete application demonstrating Drawer, Modal Popup, non-modal Popup, and Overlay
customization working together.

```qml
// CombinedDemo.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    id: window
    visible: true
    width: 640
    height: 480
    title: "Drawer, Popup & Overlay Demo"

    // -------------------------------------------------------
    // Custom overlay appearances
    // -------------------------------------------------------
    Overlay.modal: Rectangle {
        color: "#99000000"              // dark semi-transparent modal scrim
    }
    Overlay.modeless: Rectangle {
        color: "#22000000"              // faint scrim for non-modal
    }

    // -------------------------------------------------------
    // Left navigation Drawer
    // -------------------------------------------------------
    Drawer {
        id: navDrawer
        width: Math.min(window.width * 0.7, 280)
        height: window.height
        edge: Qt.LeftEdge
        dim: true
        modal: false                    // non-modal: background still interactive

        contentItem: ColumnLayout {
            spacing: 0

            // Drawer header
            Rectangle {
                Layout.fillWidth: true
                height: 100
                color: "#1565C0"
                Column {
                    anchors.centerIn: parent
                    spacing: 4
                    Rectangle {
                        width: 50; height: 50; radius: 25
                        color: "#90CAF9"
                        anchors.horizontalCenter: parent.horizontalCenter
                        Text { anchors.centerIn: parent; text: "U"; font.pixelSize: 24 }
                    }
                    Text { text: "User Name"; color: "white"; font.pixelSize: 14
                           anchors.horizontalCenter: parent.horizontalCenter }
                }
            }

            // Navigation items
            Repeater {
                model: [
                    { icon: "[H]", label: "Home"      },
                    { icon: "[P]", label: "Profile"   },
                    { icon: "[S]", label: "Settings"  },
                    { icon: "[?]", label: "About"     }
                ]
                delegate: ItemDelegate {
                    Layout.fillWidth: true
                    text: modelData.icon + "  " + modelData.label
                    font.pixelSize: 15
                    onClicked: {
                        statusText.text = "Navigated to: " + modelData.label
                        navDrawer.close()
                    }
                }
            }

            Item { Layout.fillHeight: true }   // spacer

            // Bottom drawer action
            Button {
                Layout.fillWidth: true
                Layout.margins: 12
                text: "Logout"
                onClicked: {
                    navDrawer.close()
                    logoutDialog.open()
                }
            }
        }
    }

    // -------------------------------------------------------
    // Main content
    // -------------------------------------------------------
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // App bar
        Rectangle {
            Layout.fillWidth: true
            height: 56
            color: "#1976D2"
            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 8
                anchors.rightMargin: 8
                ToolButton {
                    text: "☰"
                    font.pixelSize: 20
                    onClicked: navDrawer.open()
                    palette.buttonText: "white"
                }
                Text {
                    Layout.fillWidth: true
                    text: "My Application"
                    color: "white"
                    font.pixelSize: 18
                }
            }
        }

        // Body
        Item {
            Layout.fillWidth: true
            Layout.fillHeight: true

            Column {
                anchors.centerIn: parent
                spacing: 16

                Text {
                    id: statusText
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "Press a button below"
                    font.pixelSize: 14
                    color: "#555555"
                }

                // Non-modal tooltip-style popup
                Button {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "Non-Modal Info Popup"
                    onClicked: infoPopup.open()
                }

                // Modal confirmation dialog
                Button {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "Modal Confirm Dialog"
                    onClicked: confirmPopup.open()
                }

                // Bottom sheet
                Button {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "Bottom Sheet"
                    onClicked: bottomSheet.open()
                }
            }
        }
    }

    // -------------------------------------------------------
    // Non-modal info popup (top-right corner)
    // -------------------------------------------------------
    Popup {
        id: infoPopup
        x: window.width - width - 16
        y: 72
        width: 220
        height: 80
        modal: false
        dim: false
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 180 }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 120 }
        }

        background: Rectangle {
            color: "#323232"; radius: 6
            layer.enabled: true
        }

        contentItem: Text {
            text: "This is a non-modal notification.\nBackground is still active."
            color: "white"
            font.pixelSize: 12
            wrapMode: Text.WordWrap
        }
    }

    // -------------------------------------------------------
    // Modal confirmation dialog
    // -------------------------------------------------------
    Popup {
        id: confirmPopup
        modal: true
        dim: true
        closePolicy: Popup.CloseOnEscape

        x: (window.width  - width)  / 2
        y: (window.height - height) / 2
        width:  300
        height: 160

        enter: Transition {
            NumberAnimation { property: "scale";   from: 0.9; to: 1.0; duration: 200;
                              easing.type: Easing.OutBack }
            NumberAnimation { property: "opacity"; from: 0;   to: 1;   duration: 200 }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 150 }
        }

        background: Rectangle {
            color: "white"; radius: 8
            layer.enabled: true
        }

        contentItem: ColumnLayout {
            spacing: 12
            Text {
                Layout.fillWidth: true
                text: "Confirm Action"
                font.pixelSize: 18; font.bold: true
            }
            Text {
                Layout.fillWidth: true
                text: "Are you sure you want to proceed?"
                wrapMode: Text.WordWrap
            }
            RowLayout {
                Layout.fillWidth: true
                Button {
                    Layout.fillWidth: true
                    text: "Cancel"
                    onClicked: confirmPopup.close()
                }
                Button {
                    Layout.fillWidth: true
                    text: "OK"
                    onClicked: {
                        statusText.text = "Action confirmed!"
                        confirmPopup.close()
                    }
                }
            }
        }
    }

    // -------------------------------------------------------
    // Modal bottom sheet drawer
    // -------------------------------------------------------
    Drawer {
        id: bottomSheet
        width:  window.width
        height: window.height * 0.4
        edge:   Qt.BottomEdge
        modal:  true
        dim:    true

        contentItem: ColumnLayout {
            spacing: 12
            topPadding: 8

            // Drag handle
            Rectangle {
                Layout.alignment: Qt.AlignHCenter
                width: 36; height: 4; radius: 2; color: "#BBBBBB"
            }

            Text { text: "Share"; font.pixelSize: 18; font.bold: true
                   Layout.leftMargin: 16 }

            RowLayout {
                Layout.leftMargin: 16
                Layout.rightMargin: 16
                spacing: 12
                Repeater {
                    model: ["Copy Link", "Email", "Export", "Print"]
                    delegate: Button {
                        Layout.fillWidth: true
                        text: modelData
                        onClicked: {
                            statusText.text = "Action: " + modelData
                            bottomSheet.close()
                        }
                    }
                }
            }
        }
    }

    // -------------------------------------------------------
    // Logout confirmation (modal, highest z)
    // -------------------------------------------------------
    Popup {
        id: logoutDialog
        modal: true; dim: true
        closePolicy: Popup.CloseOnEscape
        z: 100   // Always on top

        x: (window.width  - width)  / 2
        y: (window.height - height) / 2
        width: 260; height: 140

        background: Rectangle { color: "white"; radius: 8 }

        contentItem: ColumnLayout {
            Text { text: "Logout?"; font.pixelSize: 18; font.bold: true }
            Text { text: "You will be signed out." }
            RowLayout {
                Button { text: "Cancel"; onClicked: logoutDialog.close() }
                Button { text: "Logout";
                         onClicked: { statusText.text = "Logged out"; logoutDialog.close() } }
            }
        }
    }
}
```

### Application Layout Diagram

```
+--------------------------------------------------------+
|  [ ☰ ]   My Application                                |  <- App Bar (blue)
+--------------------------------------------------------+
|                                                        |
|   +--------------------------------------------------+ |
|   |                                                  | |
|   |         Press a button below                     | |
|   |                                                  | |
|   |     [  Non-Modal Info Popup  ]                   | |
|   |     [  Modal Confirm Dialog  ]                   | |
|   |     [  Bottom Sheet          ]                   | |
|   |                                                  | |
|   +--------------------------------------------------+ |
|                                                        |
+--------------------------------------------------------+

AFTER clicking ☰ (non-modal drawer open):
+--------------------------------------------------------+
|  [ ☰ ]   My Application                                |
+-------+------------------------------------------------+
| [U]   | (faint scrim over content - non-modal)         |
| User  |                                                |
+-------+                                                |
| [H] Home    |   Press a button below                   |
| [P] Profile |                                          |
| [S] Settings|   [ Non-Modal Info Popup  ]              |
| [?] About   |   [ Modal Confirm Dialog  ]              |
+-------+     |   [ Bottom Sheet          ]              |
| Logout|     |                                          |
+-------+-----+------------------------------------------+

AFTER clicking "Modal Confirm Dialog":
+-------+------------------------------------------------+
| [U]   |  ##############################################|
| User  |  ## (dark modal scrim blocks drawer too) ##### |
+-------+  ##  +---------------------------+  ########## |
| [H]   |  ##  |  Confirm Action           |  ########## |
| [P]   |  ##  |  Are you sure?            |  ########## |
| [S]   |  ##  |  [Cancel]  [OK]           |  ########## |
| [?]   |  ##  +---------------------------+  ########## |
+-------+  ##############################################|
| Logout|                                                |
+-------+------------------------------------------------+
```

---

## 9. Summary

| Concept | Key Points |
|---------|------------|
| **Popup** | Base type for all overlays; requires `ApplicationWindow`; has `open()`/`close()` API; supports enter/exit transitions |
| **modal: true** | Blocks all input behind the popup; renders the `Overlay.modal` background; user must explicitly dismiss |
| **modal: false** | Background remains interactive; uses `Overlay.modeless` background (usually very faint or none) |
| **closePolicy** | Flags controlling auto-dismiss behavior: `CloseOnEscape`, `CloseOnPressOutside`, `NoAutoClose`, etc. |
| **Overlay.modal** | Customizable scrim `Item` shown behind any open modal popup; set as attached property on `ApplicationWindow` |
| **Overlay.modeless** | Optional scrim for non-modal popups; typically very subtle or transparent |
| **Overlay.overlay** | The actual overlay `Item` — can be used as parent for custom elements above the scrim but below the popup |
| **Drawer** | A `Popup` that slides from any edge (`Qt.LeftEdge`, `Qt.RightEdge`, `Qt.TopEdge`, `Qt.BottomEdge`); supports drag gestures via `interactive` property; `position` goes 0.0–1.0 |
| **Z-Ordering** | All popups live above application content; later-opened popups stack higher; explicit `z` property overrides automatic order; modal scrims always sit below their popup but above earlier items |
| **C++ Integration** | Expose `QObject`-based controllers via `setContextProperty` or `qmlRegisterSingletonInstance`; bind popup `visible`/`modal` to C++ properties; call `open()`/`close()` indirectly by toggling properties |

### Design Checklist

```
[ ] Use ApplicationWindow (not plain Window) as root
[ ] Set modal: true for dialogs requiring user response
[ ] Customize Overlay.modal for brand-consistent scrims
[ ] Use Drawer for persistent side-navigation patterns
[ ] Set closePolicy: Popup.CloseOnEscape for accessibility
[ ] Provide enter/exit Transitions for polished UX
[ ] Bind popup visibility to C++ Q_PROPERTY for business logic
[ ] Use z: N when a specific popup must always appear on top
[ ] Test interactive drawer drag on touch devices
[ ] Ensure modal popups have at least one dismissal path (OK/Cancel)
```

---

*Qt Quick Controls 2 — Topic 43 | Generated reference document*