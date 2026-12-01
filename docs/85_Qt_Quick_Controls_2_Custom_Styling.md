# 85. Qt Quick Controls 2 — Custom Styling

1. **Overview** — how QQC2 resolves styles, with an ASCII architecture diagram
2. **Style Architecture** — file layout and the resolution flow diagram
3. **C++ Style Plugin** — full `CMakeLists.txt`, plugin registration, the `MyStyleTheme` C++ singleton (with all design tokens: colors, radii, elevation, typography), and the QML singleton facade
4. **Control Templates** — complete `Button.qml`, `Slider.qml`, and `TextField.qml` using `T.Button` (Templates layer), state overlays, Behavior animations, and token references; each prefaced with an ASCII anatomy diagram
5. **Material Theme Tokens** — how to read Material palette values from C++ and QML, plus an attached property bridge for per-subtree overrides
6. **Distribution** — CMake install rules, `QT_QUICK_CONTROLS_STYLE` env var, `qt.conf`, and resource embedding
7. **Full Example** — complete project structure, root CMake, and a working demo `main.qml`
8. **Summary** — reference table of all layers, a good/bad practices box, a lifecycle diagram, and a key API cheat sheet — all in ASCII graphics


> **Topic:** Creating a custom style with `QML_SINGLETON` style plugin, overriding control templates,
> using Material theme tokens, and distributing a style as a Qt module.

---

## Table of Contents

1. [Overview](#1-overview)
2. [Architecture of a Qt Quick Style](#2-architecture-of-a-qt-quick-controls-2-style)
3. [Creating a Style Plugin (C++ + QML_SINGLETON)](#3-creating-a-style-plugin-c--qml_singleton)
4. [Overriding Control Templates](#4-overriding-control-templates)
5. [Using Material Theme Tokens](#5-using-material-theme-tokens)
6. [Distributing a Style as a Qt Module](#6-distributing-a-style-as-a-qt-module)
7. [Putting It All Together — Full Example](#7-putting-it-all-together--full-example)
8. [Summary](#8-summary)

---

## 1. Overview

Qt Quick Controls 2 (QQC2) ships with several built-in styles — **Basic**, **Fusion**, **Material**,
**Universal**, **Imagine**, and **iOS**. For product-grade applications you often need a completely
custom look and feel that matches a corporate design system or brand guide.

The recommended approach since Qt 5.10 / Qt 6 is to ship your own **style plugin**: a QML module
that Qt Quick Controls discovers automatically and applies to every control it renders.

```
┌──────────────────────────────────────────────────────────┐
│                  Your Application                        │
│                                                          │
│   main.qml  →  Button {}  Slider {}  ComboBox {} …       │
│                    │          │           │              │
│              ╔═════▼══════════▼═══════════▼════════╗     │
│              ║   STYLE RESOLUTION (QQC2 engine)    ║     │
│              ╚═════════════════╤═══════════════════╝     │
│                                │                         │
│              ╔═════════════════▼═══════════════════╗     │
│              ║      MyStyle  (your plugin)         ║     │
│              ║   Button.qml  Slider.qml  …         ║     │
│              ║   MyStyle.qml (QML_SINGLETON)       ║     │
│              ╚═════════════════════════════════════╝     │
└──────────────────────────────────────────────────────────┘
```

### Key Concepts

| Concept | Purpose |
|---|---|
| **Style plugin** | QML module that provides control templates |
| **QML_SINGLETON** | Single shared object exposing theme tokens |
| **Control template** | Full QML replacement for a control's visual tree |
| **Theme tokens** | Named design values (colors, radii, font sizes…) |
| **Qt module** | Installable artifact (CMake / qmake) |

---

## 2. Architecture of a Qt Quick Controls 2 Style

### 2.1 How QQC2 Resolves a Style

```
Application startup
        │
        ▼
 QQuickStyle::setStyle("MyStyle")        ← C++ or env-var
        │
        ▼
 Qt searches QML import path for
 a module named  "MyStyle"
        │
   ┌────┴────────────────────────────────────────┐
   │  Found?                                     │
   │   YES → load MyStyle/qmldir                 │
   │          for each control type:             │
   │            check MyStyle/Button.qml         │
   │            check MyStyle/Slider.qml  …      │
   │   NO  → fall back to "Basic" style          │
   └─────────────────────────────────────────────┘
```

### 2.2 File Layout of a Minimal Custom Style

```
MyStyle/
├── qmldir                    ← module manifest
├── MyStyle.qml               ← QML_SINGLETON (theme tokens)
├── Button.qml                ← overrides Button template
├── CheckBox.qml
├── ComboBox.qml
├── Slider.qml
├── TextField.qml
├── libMyStyleplugin.so       ← C++ plugin (optional but recommended)
└── MyStylePlugin.cpp / .h
```

---

## 3. Creating a Style Plugin (C++ + QML_SINGLETON)

### 3.1 CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.21)
project(MyStyle VERSION 1.0 LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2)

# ── C++ plugin library ──────────────────────────────────────────────────────
qt_add_library(MyStylePlugin SHARED)

qt_add_qml_module(MyStylePlugin
    URI            MyStyle          # ← the import name used in QML
    VERSION        1.0
    PLUGIN_TARGET  MyStylePlugin
    QML_FILES
        MyStyle.qml                 # singleton
        Button.qml
        CheckBox.qml
        ComboBox.qml
        Slider.qml
        TextField.qml
    SOURCES
        mystyle_plugin.cpp
        mystyle_plugin.h
        mystyletheme.cpp
        mystyletheme.h
)

target_link_libraries(MyStylePlugin
    PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Qml
        Qt6::Quick
        Qt6::QuickControls2
)
```

### 3.2 C++ Plugin Registration

**mystyle_plugin.h**

```cpp
#pragma once
#include <QQmlEngineExtensionPlugin>

class MyStylePlugin : public QQmlEngineExtensionPlugin
{
    Q_OBJECT
    // Qt auto-generates the metadata from CMake qt_add_qml_module
    Q_PLUGIN_METADATA(IID QQmlEngineExtensionInterface_iid)

public:
    explicit MyStylePlugin(QObject *parent = nullptr);
    void registerTypes(const char *uri) override;
};
```

**mystyle_plugin.cpp**

```cpp
#include "mystyle_plugin.h"
#include "mystyletheme.h"
#include <QtQml/qqml.h>
#include <QtQuickControls2/qquickstyle.h>

MyStylePlugin::MyStylePlugin(QObject *parent)
    : QQmlEngineExtensionPlugin(parent)
{}

void MyStylePlugin::registerTypes(const char *uri)
{
    Q_ASSERT(QLatin1String(uri) == QLatin1String("MyStyle"));

    // Register the C++ theme object as a QML singleton so that
    // QML can import it with:  import MyStyle 1.0
    qmlRegisterSingletonType<MyStyleTheme>(
        uri, 1, 0,
        "MyStyleTheme",
        [](QQmlEngine *, QJSEngine *) -> QObject * {
            return new MyStyleTheme();
        }
    );
}
```

### 3.3 Theme Object (C++)

**mystyletheme.h**

```cpp
#pragma once
#include <QObject>
#include <QColor>
#include <QFont>
#include <QtQml/qqmlregistration.h>

/**
 * @brief Singleton that exposes all design tokens to QML.
 *
 * QML usage:
 *   import MyStyle 1.0
 *   color: MyStyleTheme.primary
 */
class MyStyleTheme : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // ── Color tokens ─────────────────────────────────────────
    Q_PROPERTY(QColor primary      READ primary      CONSTANT)
    Q_PROPERTY(QColor onPrimary    READ onPrimary    CONSTANT)
    Q_PROPERTY(QColor secondary    READ secondary    CONSTANT)
    Q_PROPERTY(QColor surface      READ surface      CONSTANT)
    Q_PROPERTY(QColor onSurface    READ onSurface    CONSTANT)
    Q_PROPERTY(QColor background   READ background   CONSTANT)
    Q_PROPERTY(QColor error        READ error        CONSTANT)
    Q_PROPERTY(QColor outline      READ outline      CONSTANT)

    // ── Shape tokens ─────────────────────────────────────────
    Q_PROPERTY(qreal  radiusSmall  READ radiusSmall  CONSTANT)
    Q_PROPERTY(qreal  radiusMedium READ radiusMedium CONSTANT)
    Q_PROPERTY(qreal  radiusLarge  READ radiusLarge  CONSTANT)

    // ── Elevation ─────────────────────────────────────────────
    Q_PROPERTY(qreal  elevation1   READ elevation1   CONSTANT)
    Q_PROPERTY(qreal  elevation2   READ elevation2   CONSTANT)

    // ── Typography ────────────────────────────────────────────
    Q_PROPERTY(QFont  labelLarge   READ labelLarge   CONSTANT)
    Q_PROPERTY(QFont  bodyMedium   READ bodyMedium   CONSTANT)
    Q_PROPERTY(QFont  titleMedium  READ titleMedium  CONSTANT)

public:
    explicit MyStyleTheme(QObject *parent = nullptr);

    // Color
    QColor primary()      const { return m_primary; }
    QColor onPrimary()    const { return m_onPrimary; }
    QColor secondary()    const { return m_secondary; }
    QColor surface()      const { return m_surface; }
    QColor onSurface()    const { return m_onSurface; }
    QColor background()   const { return m_background; }
    QColor error()        const { return m_error; }
    QColor outline()      const { return m_outline; }

    // Shape
    qreal  radiusSmall()  const { return 4.0; }
    qreal  radiusMedium() const { return 8.0; }
    qreal  radiusLarge()  const { return 16.0; }

    // Elevation (dp)
    qreal  elevation1()   const { return 1.0; }
    qreal  elevation2()   const { return 3.0; }

    // Typography
    QFont  labelLarge()   const;
    QFont  bodyMedium()   const;
    QFont  titleMedium()  const;

    // Runtime dark-mode switching
    Q_INVOKABLE void setDarkMode(bool dark);

signals:
    void themeChanged();

private:
    void applyLightTheme();
    void applyDarkTheme();

    QColor m_primary, m_onPrimary, m_secondary;
    QColor m_surface, m_onSurface, m_background;
    QColor m_error,   m_outline;
};
```

**mystyletheme.cpp**

```cpp
#include "mystyletheme.h"

MyStyleTheme::MyStyleTheme(QObject *parent)
    : QObject(parent)
{
    applyLightTheme();
}

void MyStyleTheme::applyLightTheme()
{
    // Material 3 seed palette (indigo primary)
    m_primary    = QColor("#4F46E5");
    m_onPrimary  = QColor("#FFFFFF");
    m_secondary  = QColor("#6366F1");
    m_surface    = QColor("#FFFFFF");
    m_onSurface  = QColor("#1C1B1F");
    m_background = QColor("#F5F5F5");
    m_error      = QColor("#B00020");
    m_outline    = QColor("#79747E");
}

void MyStyleTheme::applyDarkTheme()
{
    m_primary    = QColor("#A5B4FC");
    m_onPrimary  = QColor("#1E1B4B");
    m_secondary  = QColor("#818CF8");
    m_surface    = QColor("#1C1B1F");
    m_onSurface  = QColor("#E6E1E5");
    m_background = QColor("#121212");
    m_error      = QColor("#CF6679");
    m_outline    = QColor("#938F99");
}

void MyStyleTheme::setDarkMode(bool dark)
{
    dark ? applyDarkTheme() : applyLightTheme();
    emit themeChanged();
}

QFont MyStyleTheme::labelLarge() const
{
    QFont f("Roboto", 14, QFont::Medium);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 0.1);
    return f;
}

QFont MyStyleTheme::bodyMedium() const
{
    return QFont("Roboto", 14, QFont::Normal);
}

QFont MyStyleTheme::titleMedium() const
{
    QFont f("Roboto", 16, QFont::Medium);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 0.15);
    return f;
}
```

### 3.4 QML Singleton — MyStyle.qml

This file doubles as the "style descriptor" QQC2 uses for palette inheritance:

```qml
// MyStyle/MyStyle.qml
pragma Singleton
import QtQuick
import MyStyle 1.0          // C++ MyStyleTheme singleton

QtObject {
    // Re-export theme tokens so QML files can do:
    //   import MyStyle
    //   color: MyStyle.primary
    readonly property color primary:      MyStyleTheme.primary
    readonly property color onPrimary:    MyStyleTheme.onPrimary
    readonly property color secondary:    MyStyleTheme.secondary
    readonly property color surface:      MyStyleTheme.surface
    readonly property color onSurface:    MyStyleTheme.onSurface
    readonly property color background:   MyStyleTheme.background
    readonly property color error:        MyStyleTheme.error
    readonly property color outline:      MyStyleTheme.outline

    readonly property real  radiusSmall:  MyStyleTheme.radiusSmall
    readonly property real  radiusMedium: MyStyleTheme.radiusMedium
    readonly property real  radiusLarge:  MyStyleTheme.radiusLarge

    readonly property font  labelLarge:   MyStyleTheme.labelLarge
    readonly property font  bodyMedium:   MyStyleTheme.bodyMedium
}
```

**qmldir** entry for the singleton:

```
module MyStyle
singleton MyStyle 1.0 MyStyle.qml
Button    1.0 Button.qml
CheckBox  1.0 CheckBox.qml
ComboBox  1.0 ComboBox.qml
Slider    1.0 Slider.qml
TextField 1.0 TextField.qml
plugin    MyStylePlugin
```

---

## 4. Overriding Control Templates

QQC2 controls are built from **three layers**:

```
┌────────────────────────────────────────────────────────┐
│  Control (logical + input handling)                    │
│  ┌──────────────────────────────────────────────────┐  │
│  │  background  (Item)  ← you replace this          │  │
│  │  ┌────────────────────────────────────────────┐  │  │
│  │  │  contentItem  (Item)  ← you replace this   │  │  │
│  │  │  ┌──────────────────────────────────────┐  │  │  │
│  │  │  │  indicator / handle / …              │  │  │  │
│  │  │  └──────────────────────────────────────┘  │  │  │
│  │  └────────────────────────────────────────────┘  │  │
│  └──────────────────────────────────────────────────┘  │
└────────────────────────────────────────────────────────┘
```

### 4.1 Button.qml

```qml
// MyStyle/Button.qml
import QtQuick
import QtQuick.Controls.impl          // IconImage, etc.
import QtQuick.Templates 2.15 as T
import MyStyle

T.Button {
    id: control

    implicitWidth:  Math.max(implicitBackgroundWidth  + leftInset + rightInset,
                             implicitContentWidth     + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset + bottomInset,
                             implicitContentHeight    + topPadding + bottomPadding)

    leftPadding: 24;  rightPadding: 24
    topPadding:  10;  bottomPadding: 10
    spacing: 8

    font: MyStyle.labelLarge

    // ── State layer (ripple colour) ────────────────────────────────────────
    readonly property color _stateColor:
        control.down    ? Qt.rgba(MyStyle.primary.r, MyStyle.primary.g, MyStyle.primary.b, 0.12) :
        control.hovered ? Qt.rgba(MyStyle.primary.r, MyStyle.primary.g, MyStyle.primary.b, 0.08) :
                          "transparent"

    // ── Background ────────────────────────────────────────────────────────
    background: Rectangle {
        implicitWidth:  64
        implicitHeight: 40
        radius:         MyStyle.radiusLarge   // fully-rounded (pill)
        color:          control.enabled ? MyStyle.primary : Qt.rgba(MyStyle.onSurface.r,
                                                                    MyStyle.onSurface.g,
                                                                    MyStyle.onSurface.b, 0.12)
        // State overlay
        Rectangle {
            anchors.fill: parent
            radius: parent.radius
            color: control._stateColor
        }

        // Elevation shadow  (Level 1 → Level 2 on hover)
        layer.enabled: control.enabled
        layer.effect: MultiEffect {
            shadowEnabled: true
            shadowColor:   "#44000000"
            shadowBlur:    control.hovered ? MyStyle.elevation2 * 4
                                           : MyStyle.elevation1 * 4
            shadowVerticalOffset: control.hovered ? MyStyle.elevation2
                                                  : MyStyle.elevation1
        }

        Behavior on color    { ColorAnimation  { duration: 150 } }
        Behavior on layer.effect.shadowBlur { NumberAnimation { duration: 150 } }
    }

    // ── Content (icon + label) ─────────────────────────────────────────────
    contentItem: IconLabel {
        spacing:    control.spacing
        mirrored:   control.mirrored
        display:    control.display
        icon:       control.icon
        text:       control.text
        font:       control.font
        color:      control.enabled ? MyStyle.onPrimary
                                    : Qt.rgba(MyStyle.onSurface.r,
                                              MyStyle.onSurface.g,
                                              MyStyle.onSurface.b, 0.38)
    }
}
```

### 4.2 Slider.qml

```
Slider anatomy:
                   ┌─── handle ───┐
 ──────────────────●──────────────
 ╠═══════════╣    ↑             ╠╣
  filled       position       track
  (primary)                  (outline)
```

```qml
// MyStyle/Slider.qml
import QtQuick
import QtQuick.Templates 2.15 as T
import MyStyle

T.Slider {
    id: control

    implicitWidth:  Math.max(implicitBackgroundWidth  + leftInset + rightInset,
                             implicitHandleWidth      + leftPadding + rightPadding)
    implicitHeight: Math.max(implicitBackgroundHeight + topInset   + bottomInset,
                             implicitHandleHeight     + topPadding + bottomPadding)

    padding: 6

    // ── Track ──────────────────────────────────────────────────────────────
    background: Item {
        x: control.leftPadding
        y: control.topPadding + (control.availableHeight - height) / 2
        width:  control.availableWidth
        height: 4

        // Inactive (right of handle)
        Rectangle {
            anchors.fill: parent
            radius: 2
            color:  MyStyle.outline
        }

        // Active (left of handle, filled with primary)
        Rectangle {
            width:  control.visualPosition * parent.width
            height: parent.height
            radius: 2
            color:  control.enabled ? MyStyle.primary
                                    : Qt.rgba(MyStyle.onSurface.r,
                                              MyStyle.onSurface.g,
                                              MyStyle.onSurface.b, 0.38)
            Behavior on width { NumberAnimation { duration: 80 } }
        }
    }

    // ── Handle ─────────────────────────────────────────────────────────────
    handle: Rectangle {
        x:      control.leftPadding + control.visualPosition
                    * (control.availableWidth - width)
        y:      control.topPadding + (control.availableHeight - height) / 2
        width:  control.pressed ? 24 : 20
        height: width
        radius: width / 2
        color:  control.enabled ? MyStyle.primary : MyStyle.outline

        // Pressed ripple
        Rectangle {
            anchors.centerIn: parent
            width:  40; height: 40; radius: 20
            color:  Qt.rgba(MyStyle.primary.r, MyStyle.primary.g, MyStyle.primary.b, 0.12)
            visible: control.pressed || control.hovered
        }

        Behavior on width { NumberAnimation { duration: 100 } }
    }
}
```

### 4.3 TextField.qml

```
TextField visual states:
 ┌─────────────────────────────────┐
 │ Label (float up when focused)   │
 ├─────────────────────────────────┤  ← bottom border
 │ user input text…                │
 └─────────────────────────────────┘
      └── helper / error text
```

```qml
// MyStyle/TextField.qml
import QtQuick
import QtQuick.Templates 2.15 as T
import MyStyle

T.TextField {
    id: control

    implicitWidth:  implicitBackgroundWidth  + leftInset  + rightInset
                    || Math.ceil(Math.max(contentWidth,  placeholder.implicitWidth))
                       + leftPadding + rightPadding
    implicitHeight: implicitBackgroundHeight + topInset   + bottomInset
                    || Math.ceil(Math.max(contentHeight, placeholder.implicitHeight))
                       + topPadding  + bottomPadding

    topPadding:    16;  bottomPadding: 8
    leftPadding:   16;  rightPadding:  16

    font:  MyStyle.bodyMedium
    color: control.enabled ? MyStyle.onSurface
                           : Qt.rgba(MyStyle.onSurface.r,
                                     MyStyle.onSurface.g,
                                     MyStyle.onSurface.b, 0.38)

    selectionColor:      MyStyle.primary
    selectedTextColor:   MyStyle.onPrimary
    placeholderTextColor: Qt.rgba(MyStyle.onSurface.r,
                                  MyStyle.onSurface.g,
                                  MyStyle.onSurface.b, 0.60)
    cursorDelegate: Rectangle {
        width: 2; color: MyStyle.primary
        visible: control.cursorVisible
        SequentialAnimation on opacity {
            loops: Animation.Infinite
            NumberAnimation { to: 0; duration: 500 }
            NumberAnimation { to: 1; duration: 500 }
        }
    }

    // ── Filled container background ────────────────────────────────────────
    background: Rectangle {
        implicitWidth:  200
        implicitHeight: 56
        radius:         MyStyle.radiusSmall
        color:          Qt.rgba(MyStyle.onSurface.r,
                                MyStyle.onSurface.g,
                                MyStyle.onSurface.b, 0.04)

        // Bottom indicator line
        Rectangle {
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: control.activeFocus ? 2 : 1
            color:  control.activeFocus ? MyStyle.primary : MyStyle.outline
            Behavior on height { NumberAnimation { duration: 120 } }
            Behavior on color  { ColorAnimation  { duration: 120 } }
        }
    }
}
```

---

## 5. Using Material Theme Tokens

Qt 6 ships `QtQuick.Controls.Material` which exposes its own token set.  
You can **read** Material tokens in your style to stay consistent:

```cpp
// C++: reading and forwarding Material accent colour
#include <QtQuickControls2/private/qquickmaterialstyle_p.h>

QColor MyStyleTheme::materialPrimary(QQuickItem *contextItem) const
{
    // Attach the Material style to the item to read its properties
    auto *mat = qobject_cast<QQuickMaterialStyle*>(
        QQuickMaterialStyle::qmlAttachedProperties(contextItem));
    if (!mat)
        return m_primary;

    return mat->accentColor();
}
```

Or purely in QML, inherit and forward Material tokens:

```qml
// MyStyle/MyStyle.qml  (excerpt — Material token bridge)
pragma Singleton
import QtQuick
import QtQuick.Controls.Material as M

QtObject {
    // Re-use Material 3 tonal palette from the built-in theme
    // when the app already configures Material:
    //   Material.theme: Material.Dark
    //   Material.accent: Material.Indigo
    readonly property color primary: M.Material.color(M.Material.Indigo)
    readonly property color error:   M.Material.color(M.Material.Red, M.Material.Shade700)

    // Shape (matches Material 3 shape scale)
    readonly property real radiusExtraSmall: 4
    readonly property real radiusSmall:      8
    readonly property real radiusMedium:    12
    readonly property real radiusLarge:     16
    readonly property real radiusExtraLarge:28
    readonly property real radiusFull:     100   // pill
}
```

### 5.1 Attached Property Bridge (C++)

For runtime palette changes the best approach is an attached C++ object:

```cpp
// mystylestyle.h  — QQC2 AttachedStyle pattern
#pragma once
#include <QObject>
#include <QColor>
#include <QtQml/qqmlregistration.h>

class MyStyleAttached;

class MyStyleStyle : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Attached property only")
    QML_ATTACHED(MyStyleAttached)

public:
    static MyStyleAttached *qmlAttachedProperties(QObject *object);
};

class MyStyleAttached : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QColor accent READ accent WRITE setAccent NOTIFY accentChanged)
    Q_PROPERTY(bool   dark   READ dark   WRITE setDark   NOTIFY darkChanged)

public:
    explicit MyStyleAttached(QObject *parent = nullptr);

    QColor accent() const { return m_accent; }
    void   setAccent(const QColor &c) { if (m_accent != c) { m_accent = c; emit accentChanged(); } }

    bool   dark()   const { return m_dark; }
    void   setDark(bool d) { if (m_dark != d) { m_dark = d; emit darkChanged(); } }

signals:
    void accentChanged();
    void darkChanged();

private:
    QColor m_accent { "#4F46E5" };
    bool   m_dark   { false };
};
```

QML usage of the attached property:

```qml
// main.qml
import QtQuick
import QtQuick.Controls
import MyStyle

ApplicationWindow {
    width: 800; height: 600
    visible: true
    title: "My Styled App"

    // Apply accent to the whole window tree
    MyStyleStyle.accent: "#E11D48"   // rose-600
    MyStyleStyle.dark:   systemDarkMode

    Column {
        anchors.centerIn: parent
        spacing: 16

        Button  { text: "Filled Button" }
        Slider  { from: 0; to: 100; value: 40 }
        TextField { placeholderText: "Enter name…" }
    }
}
```

---

## 6. Distributing a Style as a Qt Module

### 6.1 Installation Paths

```
Install layout for Qt 6 (GNUInstallDirs):

  $QT_DIR/
    qml/
      MyStyle/               ← auto-discovered by QML engine
        qmldir
        MyStyle.qml
        Button.qml
        …
        libMyStylePlugin.so  (Linux)
        MyStylePlugin.dll    (Windows)
        MyStylePlugin.dylib  (macOS)
```

CMake install rules:

```cmake
# Install the QML module to the Qt qml directory
install(
    TARGETS MyStylePlugin
    RUNTIME DESTINATION "${QT_INSTALL_QML}/MyStyle"
    LIBRARY DESTINATION "${QT_INSTALL_QML}/MyStyle"
)

install(
    FILES
        ${CMAKE_CURRENT_BINARY_DIR}/MyStyle/qmldir
        ${CMAKE_CURRENT_BINARY_DIR}/MyStyle/MyStyle.qml
        Button.qml  CheckBox.qml  ComboBox.qml  Slider.qml  TextField.qml
    DESTINATION "${QT_INSTALL_QML}/MyStyle"
)
```

### 6.2 Registering the Style at Runtime (C++)

**main.cpp**

```cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QIcon>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // ── 1. Tell QQC2 which style to use ───────────────────────────────────
    QQuickStyle::setStyle("MyStyle");

    // ── 2. (Optional) add fallback for controls not in MyStyle ───────────
    QQuickStyle::setFallbackStyle("Material");

    // ── 3. Add extra QML import paths if style lives outside Qt dir ───────
    // (useful during development / CI)
    QStringList importPaths = { QStringLiteral(":/qt/qml") };
    QQmlApplicationEngine engine;
    for (const auto &p : importPaths)
        engine.addImportPath(p);

    app.setWindowIcon(QIcon(":/icons/app.png"));

    const QUrl url("qrc:/main.qml");
    engine.load(url);

    return app.exec();
}
```

### 6.3 Environment-Variable Fallback

The style can also be selected without recompiling:

```bash
# Linux / macOS
export QT_QUICK_CONTROLS_STYLE=MyStyle
./my_app

# Or embed in the app's qt.conf
[Controls]
Style=MyStyle
```

### 6.4 Embedding the Style as a Qt Resource

For fully self-contained deployment:

```cmake
# Embed all QML files into the executable resource
qt_add_resources(MyStylePlugin "mystyle_qml"
    PREFIX "/qt/qml/MyStyle"
    FILES
        qmldir
        MyStyle.qml
        Button.qml
        CheckBox.qml
        ComboBox.qml
        Slider.qml
        TextField.qml
)
```

---

## 7. Putting It All Together — Full Example

### 7.1 Project Structure

```
my-app/
├── CMakeLists.txt
├── main.cpp
├── main.qml
└── style/
    └── MyStyle/
        ├── CMakeLists.txt        ← style sub-project
        ├── mystyle_plugin.h/.cpp
        ├── mystyletheme.h/.cpp
        ├── mystylestyle.h/.cpp   ← attached property
        ├── qmldir
        ├── MyStyle.qml           ← singleton
        ├── Button.qml
        ├── CheckBox.qml
        ├── ComboBox.qml
        ├── Slider.qml
        └── TextField.qml
```

### 7.2 Root CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.21)
project(MyApp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_AUTOMOC ON)

find_package(Qt6 REQUIRED COMPONENTS Core Gui Qml Quick QuickControls2)

add_subdirectory(style/MyStyle)    # ← builds + registers style plugin

qt_add_executable(MyApp main.cpp)

qt_add_qml_module(MyApp
    URI     App
    VERSION 1.0
    QML_FILES main.qml
)

target_link_libraries(MyApp
    PRIVATE
        Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick Qt6::QuickControls2
        MyStylePlugin
)
```

### 7.3 main.qml — Demo UI

```qml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import MyStyle

ApplicationWindow {
    id: root
    width: 480; height: 640
    visible: true
    title: "MyStyle Demo"
    color: MyStyle.background

    // ── Dark mode toggle ───────────────────────────────────────────────────
    header: ToolBar {
        background: Rectangle { color: MyStyle.primary }
        RowLayout {
            anchors { left: parent.left; right: parent.right; verticalCenter: parent.verticalCenter }
            anchors.margins: 16
            Label {
                text: "MyStyle Demo"
                font: MyStyle.titleMedium
                color: MyStyle.onPrimary
                Layout.fillWidth: true
            }
            Switch {
                text: "Dark"
                font: MyStyle.labelLarge
                onCheckedChanged: MyStyleTheme.setDarkMode(checked)
            }
        }
    }

    // ── Main content ───────────────────────────────────────────────────────
    ScrollView {
        anchors.fill: parent
        contentWidth: availableWidth

        ColumnLayout {
            width: parent.width
            spacing: 24
            anchors.margins: 24

            // Buttons
            Label { text: "Buttons"; font: MyStyle.titleMedium; color: MyStyle.onSurface }
            RowLayout {
                spacing: 12
                Button { text: "Filled" }
                Button { text: "Disabled"; enabled: false }
                Button { text: "Icon"; icon.name: "mail" }
            }

            // Slider
            Label { text: "Slider"; font: MyStyle.titleMedium; color: MyStyle.onSurface }
            Slider { from: 0; to: 100; value: 60; Layout.fillWidth: true }

            // TextField
            Label { text: "Text Input"; font: MyStyle.titleMedium; color: MyStyle.onSurface }
            TextField { placeholderText: "Email address"; Layout.fillWidth: true }
            TextField { placeholderText: "Password"; echoMode: TextInput.Password;
                        Layout.fillWidth: true }

            // CheckBox
            Label { text: "CheckBox"; font: MyStyle.titleMedium; color: MyStyle.onSurface }
            CheckBox { text: "Remember me"; checked: true }
            CheckBox { text: "Send notifications" }
        }
    }
}
```

### 7.4 Runtime Flow

```
  main()
    │
    ├─ QQuickStyle::setStyle("MyStyle")
    │       │
    │       └─► QML engine searches import paths for "MyStyle"
    │                   │
    │                   └─► Loads qmldir
    │                           │
    │                           ├─► MyStylePlugin::registerTypes()
    │                           │       └─► registers MyStyleTheme singleton (C++)
    │                           │
    │                           └─► singleton MyStyle.qml loaded once
    │
    ├─ engine.load("main.qml")
    │
    └─ For every Button {} in the QML tree:
            │
            └─► QQC2 resolves → MyStyle/Button.qml
                    │
                    └─► reads MyStyle.primary, MyStyle.labelLarge
                            (proxied from C++ MyStyleTheme singleton)
```

---

## 8. Summary

Qt Quick Controls 2 custom styling is a layered, plugin-based system. The table below captures all the moving parts:

| Layer | File(s) | Role |
|---|---|---|
| **Style discovery** | `qmldir`, `CMakeLists.txt` | Tells QQC2 where to find control QML files |
| **C++ plugin** | `mystyle_plugin.cpp` | Entry point; registers C++ types |
| **Theme singleton** | `MyStyleTheme` (C++) | Single source of truth for design tokens |
| **QML singleton** | `MyStyle.qml` | Thin QML facade; re-exports tokens |
| **Control templates** | `Button.qml`, `Slider.qml`, … | Full visual replacement for each control |
| **Attached property** | `MyStyleStyle` (C++) | Per-item overrides (accent, dark mode) |
| **Distribution** | `CMake install()` / resources | Deploys to `$QT_DIR/qml/MyStyle/` |

### Design Guidelines

```
 ┌─────────────────── GOOD PRACTICES ──────────────────────┐
 │                                                         │
 │  +  Keep all design tokens in ONE singleton (C++)       │
 │  +  Use T.Button (Templates) not Controls.Button        │
 │  +  Implement Behavior {} for smooth state transitions  │
 │  +  Respect control.enabled / control.hovered states    │
 │  +  Set implicitWidth / implicitHeight on every item    │
 │  +  Use QQuickStyle::setFallbackStyle for missing ctrls │
 │  +  Embed QML as Qt resources for single-binary deploy  │
 │                                                         │
 │  -  Never import Controls (non-Templates) in templates  │
 │  -  Avoid hard-coded colours — always use theme tokens  │
 │  -  Don't skip padding / inset properties               │
 │  -  Never mutate singleton state from multiple threads  │
 │                                                         │
 └─────────────────────────────────────────────────────────┘
```

### Lifecycle of a Styled Control

```
  QML Parser
      │
      ▼
  T.Button          ← logical control (input, states, accessible)
      │
      ├── background: Rectangle { … }    ← from Button.qml in MyStyle
      │       reads: MyStyle.primary, MyStyle.radiusLarge
      │
      ├── contentItem: IconLabel { … }   ← from Button.qml in MyStyle
      │       reads: MyStyle.onPrimary, MyStyle.labelLarge
      │
      └── overlay animations, Behavior  ← smooth transitions
```

### Key API Summary

```cpp
// --- Style selection (before engine load) ---
QQuickStyle::setStyle("MyStyle");
QQuickStyle::setFallbackStyle("Material");

// --- Custom singleton registration ---
qmlRegisterSingletonType<MyStyleTheme>(uri, 1, 0, "MyStyleTheme", factory);

// --- Attached property registration ---
QML_ATTACHED(MyStyleAttached)
static MyStyleAttached *qmlAttachedProperties(QObject *);

// --- QML import path (dev/CI) ---
engine.addImportPath(":/qt/qml");

// --- Environment override (no recompile) ---
// QT_QUICK_CONTROLS_STYLE=MyStyle
```

---

*Generated for Qt 6.5+ · Qt Quick Controls 2 · CMake build system*