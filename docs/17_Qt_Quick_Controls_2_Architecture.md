# 17. Qt Quick Controls 2 Architecture

**Architecture** — ASCII diagram of the three-layer model: your app QML → QQC2 C++ logic layer → active style QML → Qt RHI scene graph.

**Style System** — All seven built-in styles (Material, Universal, Fusion, Imagine, Basic, iOS, FluentWinUI3) with priority resolution rules, `QQuickStyle::setStyle()` C++ usage (with the critical "must precede `engine.load()`" note), and `qtquickcontrols2.conf` configuration.

**Control Anatomy** — ASCII box diagrams showing how `background`, `contentItem`, and `padding` nest, plus the `overlay` z-order stack for popups. Covers `indicator`, `handle`, and `delegate` for the controls that use them.

**Customisation** — Inline per-instance overrides (gradient button, custom slider handle, ComboBox delegate), and global palette/font propagation via `ApplicationWindow`.

**Custom Style creation** — Directory layout, `qmldir` file, and `addImportPath()` / `setFallbackStyle()` wiring.

**C++ Integration** — Three full patterns: a `StyleEngine` singleton with `QML_SINGLETON` driving themes from C++; a `StarRating` `QQuickItem` subclass with scene-graph painting; and a `ThemeController` singleton feeding live dark/light colours into `ApplicationWindow.palette`.

**Common Pitfalls** — Five concrete mistakes with wrong/correct code pairs (late style setting, missing `implicitWidth`, hard-coded handle positions, Popup overlay confusion, mixing QQC1/QQC2 imports).

---

## Table of Contents

1. [Overview](#overview)
2. [Architectural Layers](#architectural-layers)
3. [The Style System](#the-style-system)
   - [Available Styles](#available-styles)
   - [Setting a Style at Runtime (C++)](#setting-a-style-at-runtime-c)
   - [Setting a Style via qtquickcontrols2.conf](#setting-a-style-via-qtquickcontrols2conf)
4. [Control Anatomy](#control-anatomy)
   - [background](#background)
   - [contentItem](#contentitem)
   - [overlay](#overlay)
   - [indicator / handle / delegate](#indicator--handle--delegate)
5. [Customising Controls via Delegates](#customising-controls-via-delegates)
6. [Creating a Custom Style](#creating-a-custom-style)
7. [C++ Integration Patterns](#c-integration-patterns)
   - [Registering a Custom Style Engine](#registering-a-custom-style-engine)
   - [Subclassing QQuickControl](#subclassing-qquickcontrol)
   - [Exposing C++ Properties to QML Controls](#exposing-c-properties-to-qml-controls)
8. [Style Comparison Table](#style-comparison-table)
9. [Common Pitfalls](#common-pitfalls)
10. [Summary](#summary)

---

## Overview

Qt Quick Controls 2 (QQC2) — introduced in Qt 5.7 and significantly matured through Qt 6 — is a set of UI controls designed specifically for hardware-accelerated, fluid applications built with Qt Quick (QML + OpenGL/Vulkan/Metal/Direct3D via the RHI). It supersedes the original Qt Quick Controls 1, which was built on top of Qt Widgets and suffered from performance limitations.

QQC2's central design decision is the **separation of logic from appearance**: every control is a plain C++/QML object that holds state and behaviour, while its visual representation is entirely delegated to swappable QML components. This is what makes the style system possible.

```
  ┌─────────────────────────────────────────────────────────────────────┐
  │                        Your Application                             │
  │                                                                     │
  │   main.qml:  Button { text: "OK"; onClicked: doSomething() }        │
  └────────────────────────────┬────────────────────────────────────────┘
                               │  imports QtQuick.Controls 2.x
                               ▼
  ┌─────────────────────────────────────────────────────────────────────┐
  │               Qt Quick Controls 2  (Logic Layer)                    │
  │                                                                     │
  │   QQuickButton  ──── pressed / checked / hovered / enabled          │
  │   QQuickAbstractButton                                              │
  │   QQuickControl  ──── background / contentItem / padding / font     │
  └────────────────────────────┬────────────────────────────────────────┘
                               │  delegates visual appearance to:
                               ▼
  ┌──────────────────────────────────────────────────────────────────────┐
  │                    Active Style  (Visual Layer)                      │
  │                                                                      │
  │   Material/  Universal/  Fusion/  Imagine/  Basic/  Custom           │
  │   Button.qml  Button.qml  Button.qml  Button.qml  ...                │
  │                                                                      │
  │   Each file sets:  background, contentItem, font, palette …          │
  └──────────────────────────────────────────────────────────────────────┘
                               │
                               ▼
  ┌──────────────────────────────────────────────────────────────────────┐
  │                    Qt Quick Scene Graph                              │
  │          (GPU-accelerated rendering via Qt RHI)                      │
  └──────────────────────────────────────────────────────────────────────┘
```

---

## Architectural Layers

QQC2 is built from three distinct layers:

```
  Layer 3 ──  Application QML
              Your .qml files that instantiate controls and bind properties.

  Layer 2 ──  Style QML Files  (per-style, per-control)
              Button.qml, Slider.qml, ComboBox.qml …
              Each defines background, contentItem, and optional sub-components.
              Located in:  Qt install / qml / QtQuick / Controls / <StyleName> /

  Layer 1 ──  C++ Control Classes
              QQuickButton, QQuickSlider, QQuickComboBox …
              Hold all logic: state machine, accessibility, key handling.
              Exposed to QML as the "type" you import.
```

The import chain that wires these together:

```
  import QtQuick.Controls          →  selects the active style directory
  import QtQuick.Controls.Basic    →  forces the Basic (unstyled) fallback
  import QtQuick.Controls.Material →  forces Material regardless of env var
```

---

## The Style System

### Available Styles

| Style | Platform Target | Description |
|-------|----------------|-------------|
| **Basic** | All | Minimal, unthemed. Used as fallback and base for custom styles. |
| **Fusion** | Desktop (cross-platform) | Looks like classic Qt Widgets. |
| **Material** | Android / all | Google Material Design 2. Elevation, ripple, bold colour. |
| **Universal** | Windows / all | Microsoft Fluent / UWP design language. |
| **Imagine** | Embedded / all | Image-asset-based. Replace PNG/SVG assets → new look. |
| **iOS** | iOS | Native iOS appearance (added Qt 6.4). |
| **FluentWinUI3** | Windows 11 | WinUI3 / Fluent Design (added Qt 6.6). |

```
  Style selection priority (highest → lowest):
  ┌─────────────────────────────────────────────────────────┐
  │ 1. C++ call:  QQuickStyle::setStyle("Material")         │
  │ 2. QML env:   QT_QUICK_CONTROLS_STYLE=Material          │
  │ 3. Config:    qtquickcontrols2.conf  [Controls] Style   │
  │ 4. Default:   Basic  (or platform default in Qt 6)      │
  └─────────────────────────────────────────────────────────┘
```

---

### Setting a Style at Runtime (C++)

The style **must** be set before the QML engine loads any Controls type. Placing the call immediately after `QGuiApplication` construction (and before `QQmlApplicationEngine`) is the correct pattern.

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>          // Qt Quick Controls 2 style API

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // ---------------------------------------------------------------
    // MUST be called before QQmlApplicationEngine loads any QML file.
    // ---------------------------------------------------------------
    QQuickStyle::setStyle("Material");

    // Optional: set a fallback style for controls not provided by the
    // primary style (useful when building a partial custom style).
    QQuickStyle::setFallbackStyle("Basic");

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));

    return app.exec();
}
```

Query available styles programmatically:

```cpp
#include <QQuickStyle>
#include <QDebug>

void printAvailableStyles()
{
    // Returns styles found on the QML import path
    const QStringList styles = QQuickStyle::availableStyles();
    for (const QString &s : styles) {
        qDebug() << "Style:" << s;
    }

    qDebug() << "Active style:" << QQuickStyle::name();
}
```

---

### Setting a Style via qtquickcontrols2.conf

For deployment scenarios where you cannot (or don't want to) change the binary, place a `qtquickcontrols2.conf` file in the application's resource root:

```ini
; qtquickcontrols2.conf
[Controls]
Style=Material

[Material]
Theme=Dark
Accent=DeepOrange
Primary=BlueGrey

[Universal]
Theme=System
Accent=#0078D4
```

Load it explicitly from C++ (or let Qt auto-discover it from the resource system):

```cpp
// Explicit loading (optional — Qt auto-discovers :/qtquickcontrols2.conf)
#include <QSettings>
#include <QQuickStyle>

void applyConfigFile(const QString &path)
{
    QSettings settings(path, QSettings::IniFormat);

    settings.beginGroup("Controls");
    const QString styleName = settings.value("Style", "Basic").toString();
    settings.endGroup();

    QQuickStyle::setStyle(styleName);
}
```

---

## Control Anatomy

Every QQC2 control inherits from `QQuickControl`, which exposes a set of **visual slots** — QML properties that accept arbitrary Item subtrees. The style's QML file assigns these slots to shaped rectangles, images, or any other Quick item.

```
  ┌─────────────────────────────────────────────────────────┐
  │                     QQuickControl                       │
  │                                                         │
  │   ┌─────────────────────────────────────────────────┐   │
  │   │              background  (Item)                 │   │
  │   │  The decorative shell: rectangle, shadow,       │   │
  │   │  border, ripple animation, image …              │   │
  │   │                                                 │   │
  │   │   ┌───────────────────────────────────────┐     │   │
  │   │   │         contentItem  (Item)           │     │   │
  │   │   │  The meaningful part: label, icon,    │     │   │
  │   │   │  text field, list view …              │     │   │
  │   │   └───────────────────────────────────────┘     │   │
  │   │                                                 │   │
  │   └─────────────────────────────────────────────────┘   │
  │                                                         │
  │   padding / leftPadding / rightPadding …                │
  │   font  /  palette  /  locale  /  mirrored              │
  └─────────────────────────────────────────────────────────┘

  overlay  →  ApplicationWindow.overlay  (modal dimming layer)
  popup    →  Popup / Drawer / Menu use overlay for dimming
```

### background

The `background` item occupies the full bounding box of the control. It should be purely decorative — sizing logic, state reactions, and animations live here. The control's `implicitWidth` / `implicitHeight` are derived from `background.implicitWidth` / `implicitHeight` if not otherwise set.

```qml
// Example: custom Button.qml (inside a custom style directory)
import QtQuick
import QtQuick.Controls.Basic  // inherit from Basic as fallback
import QtQuick.Controls.impl   // ColorImage, IconLabel helpers

Button {
    id: control

    // --- background ---
    background: Rectangle {
        implicitWidth:  80
        implicitHeight: 32
        radius:          6
        color: control.pressed  ? "#0053a0"
             : control.hovered  ? "#0078d4"
             : control.enabled  ? "#0067c0"
             :                    "#a0a0a0"

        // Smooth colour transition
        Behavior on color { ColorAnimation { duration: 120 } }

        // Inset border for focus indication
        Rectangle {
            anchors.fill: parent
            anchors.margins: 2
            radius: parent.radius - 2
            color: "transparent"
            border.color: "#ffffff"
            border.width: control.visualFocus ? 2 : 0
            opacity: 0.8
        }
    }

    // --- contentItem ---
    contentItem: Text {
        text:             control.text
        font:             control.font
        color:            control.enabled ? "#ffffff" : "#c0c0c0"
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment:   Text.AlignVCenter
        elide:            Text.ElideRight
    }
}
```

### contentItem

`contentItem` is the semantic content of the control — the part that makes the control useful. For a `Button`, it is the label (and optional icon). For a `Slider`, it is the track. The control positions `contentItem` within the space left after `padding` is applied.

```
  Control bounding box
  ┌────────────────────────────────────────────┐
  │  background                                │
  │  ┌──────────────────────────────────────┐  │
  │  │  paddingTop                          │  │
  │  │  ┌────────────────────────────────┐  │  │
  │  │  │      contentItem               │  │  │
  │  │  │  (positioned by the control)   │  │  │
  │  │  └────────────────────────────────┘  │  │
  │  │  paddingBottom                       │  │
  │  └──────────────────────────────────────┘  │
  └────────────────────────────────────────────┘
```

### overlay

`Popup`, `Dialog`, `Drawer`, and `Menu` render above the normal item tree via `ApplicationWindow.overlay`, a transparent full-screen `Item` layered on top of everything else.

```
  ApplicationWindow z-order (bottom → top):
  ┌─────────────────────────────────────────────────┐
  │ z=0   Normal content items (your pages, etc.)   │
  ├─────────────────────────────────────────────────┤
  │ z=1   ApplicationWindow.header / footer         │
  ├─────────────────────────────────────────────────┤
  │ z=2   ApplicationWindow.overlay                 │
  │        ├── dim Rectangle (modal popups)         │
  │        └── Popup / Drawer / Menu items          │
  └─────────────────────────────────────────────────┘
```

Customising the overlay's dim colour:

```qml
// In your root ApplicationWindow or via a style's Overlay.qml
import QtQuick.Controls

ApplicationWindow {
    id: root

    Overlay.modal: Rectangle {
        color: Qt.rgba(0, 0, 0, 0.45)
    }

    Overlay.modeless: Rectangle {
        color: Qt.rgba(0, 0, 0, 0.15)
    }
}
```

### indicator / handle / delegate

Several controls have additional named sub-components beyond `background` and `contentItem`:

| Control | Extra sub-components |
|---------|---------------------|
| `CheckBox`, `RadioButton`, `Switch` | `indicator` |
| `Slider`, `RangeSlider`, `ScrollBar` | `handle` |
| `ComboBox` | `popup`, `delegate` (per-item) |
| `ListView` / `TreeView` | `delegate`, `section.delegate`, `highlight` |
| `TabBar` | `TabButton` (each tab is a control itself) |

---

## Customising Controls via Delegates

### Inline Customisation (per-instance)

The simplest approach: assign directly on the instance. This overrides the style's version for that single object only.

```qml
import QtQuick
import QtQuick.Controls

ApplicationWindow {
    visible: true
    width:   480
    height:  320
    title:   "QQC2 Customisation Demo"

    Column {
        anchors.centerIn: parent
        spacing: 16

        // ── Custom background only ──────────────────────────────────────
        Button {
            text: "Gradient Button"

            background: Rectangle {
                implicitWidth:  140
                implicitHeight: 40
                radius:          20  // pill shape

                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "#ff6b6b" }
                    GradientStop { position: 1.0; color: "#feca57" }
                }

                scale: parent.pressed ? 0.95 : 1.0
                Behavior on scale { NumberAnimation { duration: 80 } }
            }

            contentItem: Text {
                text:  parent.text
                color: "white"
                font { bold: true; pixelSize: 14 }
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment:   Text.AlignVCenter
            }
        }

        // ── Custom Slider handle ────────────────────────────────────────
        Slider {
            from:  0;  to: 100;  value: 60
            width: 280

            handle: Rectangle {
                x:      parent.leftPadding + parent.visualPosition
                          * (parent.availableWidth - width)
                y:      parent.topPadding  + parent.availableHeight / 2 - height / 2
                width:  22;  height: 22;  radius: 11
                color:  parent.pressed ? "#e74c3c" : "#3498db"
                border.color: "white";  border.width: 3

                // Drop-shadow simulation
                Rectangle {
                    anchors.fill: parent
                    anchors.margins: -1
                    radius: parent.radius + 1
                    color: "transparent"
                    border.color: Qt.rgba(0,0,0,0.25)
                    border.width: 1
                    z: -1
                }
            }
        }

        // ── Custom ComboBox delegate (per-item in the popup) ────────────
        ComboBox {
            model: ["Option Alpha", "Option Beta", "Option Gamma"]
            width: 200

            delegate: ItemDelegate {
                width: ListView.view.width

                contentItem: Text {
                    text:  modelData
                    color: highlighted ? "#ffffff" : "#2c3e50"
                    font.pixelSize: 14
                    verticalAlignment: Text.AlignVCenter
                }

                background: Rectangle {
                    color: highlighted ? "#3498db" : "transparent"
                }

                highlighted: control.highlightedIndex === index
            }
        }
    }
}
```

### Global Customisation via QML Singleton (palette/font)

```qml
// In main.qml — font and palette flow down to all descendants
ApplicationWindow {
    font.family:   "Inter"
    font.pixelSize: 14

    palette.button:     "#0078d4"
    palette.buttonText: "#ffffff"
    palette.highlight:  "#005a9e"
    palette.base:       "#1e1e1e"
    palette.window:     "#252526"
    palette.windowText: "#cccccc"
}
```

---

## Creating a Custom Style

A custom style is a directory on the QML import path that contains per-control `.qml` files. Qt falls back to the **fallback style** for any control not present in your custom style.

```
  MyStyle/
  ├── Button.qml
  ├── CheckBox.qml
  ├── Slider.qml
  ├── TextField.qml
  ├── MyStyle.pri         (optional, for qmake)
  └── qmldir             ← REQUIRED
```

`qmldir` file:

```
module MyStyle
Button 2.0 Button.qml
CheckBox 2.0 CheckBox.qml
Slider 2.0 Slider.qml
```

Register the directory from C++:

```cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQuickStyle>
#include <QDir>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Add the directory containing "MyStyle/" to the QML import path
    QQmlApplicationEngine engine;
    engine.addImportPath(QStringLiteral(":/styles"));   // via Qt resource
    // or:
    engine.addImportPath(QDir::currentPath() + "/styles");

    // Fallback to Basic for controls not in MyStyle
    QQuickStyle::setStyle("MyStyle");
    QQuickStyle::setFallbackStyle("Basic");

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

---

## C++ Integration Patterns

### Registering a Custom Style Engine

For complex product UIs (e.g., automotive HMI, medical devices), you may want a C++ class to drive style-level decisions — themes, density, accessibility settings.

```cpp
// StyleEngine.h
#pragma once
#include <QObject>
#include <QColor>
#include <QString>
#include <qqml.h>

class StyleEngine : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString  themeName   READ themeName   WRITE setThemeName   NOTIFY themeChanged)
    Q_PROPERTY(QColor   accentColor READ accentColor WRITE setAccentColor  NOTIFY themeChanged)
    Q_PROPERTY(int      density     READ density     WRITE setDensity      NOTIFY themeChanged)

public:
    explicit StyleEngine(QObject *parent = nullptr);

    static StyleEngine *create(QQmlEngine *, QJSEngine *) {
        // Singleton factory: return the application-wide instance
        return instance();
    }
    static StyleEngine *instance();

    QString  themeName()   const { return m_themeName;   }
    QColor   accentColor() const { return m_accentColor; }
    int      density()     const { return m_density;     }

public slots:
    void setThemeName  (const QString  &name);
    void setAccentColor(const QColor   &color);
    void setDensity    (int             density);

    // Utility callable from QML
    Q_INVOKABLE QColor darken (QColor base, qreal factor = 0.8) const;
    Q_INVOKABLE QColor lighten(QColor base, qreal factor = 1.2) const;

signals:
    void themeChanged();

private:
    QString  m_themeName   { "light" };
    QColor   m_accentColor { "#0078d4" };
    int      m_density     { 0 };    // -1=compact, 0=normal, 1=comfortable
};
```

```cpp
// StyleEngine.cpp
#include "StyleEngine.h"
#include <QCoreApplication>

static StyleEngine *s_instance = nullptr;

StyleEngine::StyleEngine(QObject *parent) : QObject(parent)
{
    s_instance = this;
}

StyleEngine *StyleEngine::instance()
{
    if (!s_instance)
        s_instance = new StyleEngine(qApp);
    return s_instance;
}

void StyleEngine::setThemeName(const QString &name)
{
    if (m_themeName == name) return;
    m_themeName = name;
    emit themeChanged();
}

void StyleEngine::setAccentColor(const QColor &color)
{
    if (m_accentColor == color) return;
    m_accentColor = color;
    emit themeChanged();
}

void StyleEngine::setDensity(int d)
{
    if (m_density == d) return;
    m_density = d;
    emit themeChanged();
}

QColor StyleEngine::darken(QColor base, qreal factor) const
{
    base.setHslF(base.hslHueF(),
                 base.hslSaturationF(),
                 qBound(0.0, base.lightnessF() * factor, 1.0));
    return base.toRgb();
}

QColor StyleEngine::lighten(QColor base, qreal factor) const
{
    return darken(base, factor);   // same maths, factor > 1 brightens
}
```

Use the singleton in your style's QML files:

```qml
// MyStyle/Button.qml
import QtQuick
import QtQuick.Controls.Basic as Base
import com.mycompany.style 1.0   // StyleEngine registered here

Base.Button {
    id: control

    background: Rectangle {
        implicitWidth:  80 + StyleEngine.density * 8
        implicitHeight: 36 + StyleEngine.density * 4
        radius:          4
        color: control.pressed
               ? StyleEngine.darken(StyleEngine.accentColor)
               : StyleEngine.accentColor
    }
}
```

---

### Subclassing QQuickControl

When you need a control that has no QQC2 equivalent — e.g., a colour-wheel, a star-rating picker, a waveform viewer:

```cpp
// StarRating.h
#pragma once
#include <QtQuick/QQuickItem>
#include <qqml.h>

class StarRating : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int   count   READ count   WRITE setCount   NOTIFY countChanged)
    Q_PROPERTY(qreal rating  READ rating  WRITE setRating  NOTIFY ratingChanged)
    Q_PROPERTY(QColor fillColor   READ fillColor   WRITE setFillColor   NOTIFY colorsChanged)
    Q_PROPERTY(QColor emptyColor  READ emptyColor  WRITE setEmptyColor  NOTIFY colorsChanged)

public:
    explicit StarRating(QQuickItem *parent = nullptr);

    int    count()      const { return m_count;      }
    qreal  rating()     const { return m_rating;     }
    QColor fillColor()  const { return m_fillColor;  }
    QColor emptyColor() const { return m_emptyColor; }

    void setCount     (int    v);
    void setRating    (qreal  v);
    void setFillColor (const QColor &c);
    void setEmptyColor(const QColor &c);

signals:
    void countChanged();
    void ratingChanged();
    void colorsChanged();

protected:
    void mousePressEvent  (QMouseEvent *event) override;
    void mouseMoveEvent   (QMouseEvent *event) override;
    QSGNode *updatePaintNode(QSGNode *old,
                             UpdatePaintNodeData *data) override;

private:
    int    m_count      { 5 };
    qreal  m_rating     { 0.0 };
    QColor m_fillColor  { "#f39c12" };
    QColor m_emptyColor { "#bdc3c7" };

    void updateRatingFromPos(qreal x);
};
```

```cpp
// StarRating.cpp  (geometry + scene-graph painting)
#include "StarRating.h"
#include <QSGFlatColorMaterial>
#include <QSGGeometryNode>
#include <QtMath>
#include <QMouseEvent>

StarRating::StarRating(QQuickItem *parent)
    : QQuickItem(parent)
{
    setAcceptedMouseButtons(Qt::LeftButton);
    setFlag(ItemHasContents);
}

void StarRating::setRating(qreal v)
{
    v = qBound(0.0, v, static_cast<qreal>(m_count));
    if (qFuzzyCompare(m_rating, v)) return;
    m_rating = v;
    emit ratingChanged();
    update();
}

void StarRating::setCount(int v)
{
    if (m_count == v) return;
    m_count = v;
    emit countChanged();
    update();
}

void StarRating::setFillColor(const QColor &c)
{
    if (m_fillColor == c) return;
    m_fillColor = c;
    emit colorsChanged();
    update();
}

void StarRating::setEmptyColor(const QColor &c)
{
    if (m_emptyColor == c) return;
    m_emptyColor = c;
    emit colorsChanged();
    update();
}

void StarRating::updateRatingFromPos(qreal x)
{
    const qreal starWidth = width() / m_count;
    setRating(x / starWidth);
}

void StarRating::mousePressEvent(QMouseEvent *event)
{
    updateRatingFromPos(event->position().x());
    event->accept();
}

void StarRating::mouseMoveEvent(QMouseEvent *event)
{
    updateRatingFromPos(event->position().x());
    event->accept();
}

// Scene-graph node update: draws filled/empty trapezoids per star
QSGNode *StarRating::updatePaintNode(QSGNode *old, UpdatePaintNodeData *)
{
    // (Simplified: delegate actual star shape rendering to QML Canvas
    //  or a QSGGeometryNode with a polygon — full star-polygon math omitted
    //  for clarity. The pattern below shows the structure.)
    Q_UNUSED(old)
    return nullptr;   // In real code: return the geometry node tree
}
```

Register in `main.cpp`:

```cpp
#include "StarRating.h"
// QML_ELEMENT macro in the header is sufficient with CMake / qmltyperegistrar.
// No manual qmlRegisterType needed in Qt 6.
```

Usage in QML:

```qml
import MyControls 1.0

StarRating {
    count:      5
    rating:     3.5
    fillColor:  "#e74c3c"
    emptyColor: "#ecf0f1"
    width:      200
    height:     40

    onRatingChanged: console.log("New rating:", rating)
}
```

---

### Exposing C++ Properties to QML Controls

A common need is feeding live data (sensor values, theme colours, user preferences) into controls from C++.

```cpp
// ThemeController.h
#pragma once
#include <QObject>
#include <QColor>
#include <qqml.h>

class ThemeController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool  darkMode   READ darkMode   WRITE setDarkMode   NOTIFY darkModeChanged)
    Q_PROPERTY(QColor surface   READ surface    NOTIFY darkModeChanged)
    Q_PROPERTY(QColor onSurface READ onSurface  NOTIFY darkModeChanged)

public:
    explicit ThemeController(QObject *parent = nullptr);

    static ThemeController *create(QQmlEngine *, QJSEngine *)
    { return instance(); }
    static ThemeController *instance();

    bool   darkMode()  const { return m_dark; }
    QColor surface()   const { return m_dark ? QColor("#1e1e2e") : QColor("#ffffff"); }
    QColor onSurface() const { return m_dark ? QColor("#cdd6f4") : QColor("#1e1e2e"); }

    void setDarkMode(bool dark);

signals:
    void darkModeChanged();

private:
    bool m_dark { false };
};
```

```cpp
// ThemeController.cpp
#include "ThemeController.h"
#include <QCoreApplication>

static ThemeController *s_tc = nullptr;

ThemeController::ThemeController(QObject *parent) : QObject(parent)
{ s_tc = this; }

ThemeController *ThemeController::instance()
{
    if (!s_tc) s_tc = new ThemeController(qApp);
    return s_tc;
}

void ThemeController::setDarkMode(bool dark)
{
    if (m_dark == dark) return;
    m_dark = dark;
    emit darkModeChanged();
}
```

```qml
// main.qml — consuming the singleton
import QtQuick
import QtQuick.Controls
import com.myapp 1.0

ApplicationWindow {
    visible: true
    width: 480; height: 320

    // Drive the window palette from C++ theme
    palette.window:     ThemeController.surface
    palette.windowText: ThemeController.onSurface
    palette.button:     ThemeController.surface
    palette.buttonText: ThemeController.onSurface

    // Toggle dark mode from QML
    Switch {
        anchors.centerIn: parent
        text: "Dark Mode"
        checked: ThemeController.darkMode
        onToggled: ThemeController.darkMode = checked
    }
}
```

---

## Style Comparison Table

```
  ┌───────────────┬─────────────┬──────────────┬───────────────┬──────────────┐
  │  Feature      │  Material   │  Universal   │   Fusion      │   Imagine    │
  ├───────────────┼─────────────┼──────────────┼───────────────┼──────────────┤
  │ Ripple effect │     Yes     │      No      │      No       │     No       │
  │ Elevation/    │     Yes     │      No      │      No       │     No       │
  │  shadows      │  (dp-based) │              │               │              │
  ├───────────────┼─────────────┼──────────────┼───────────────┼──────────────┤
  │ Accent colour │     Yes     │     Yes      │    Limited    │  Via assets  │
  │ theming       │             │              │               │              │
  ├───────────────┼─────────────┼──────────────┼───────────────┼──────────────┤
  │ Dark theme    │     Yes     │     Yes      │      No       │  Via assets  │
  ├───────────────┼─────────────┼──────────────┼───────────────┼──────────────┤
  │ Custom assets │     No      │      No      │      No       │     YES      │
  │ (images/SVG)  │             │              │               │  (primary!)  │
  ├───────────────┼─────────────┼──────────────┼───────────────┼──────────────┤
  │ Best on       │  Android/   │  Windows/    │  Desktop/     │  Embedded/   │
  │               │   mobile    │   Win RT     │   Linux       │   kiosk      │
  ├───────────────┼─────────────┼──────────────┼───────────────┼──────────────┤
  │ GPU cost      │   Medium    │    Low       │     Low       │    Low       │
  │               │(animations) │              │               │(image based) │
  └───────────────┴─────────────┴──────────────┴───────────────┴──────────────┘
```

### Material Style — Attachment Properties

The Material style exposes per-item attached properties:

```qml
import QtQuick.Controls.Material

ApplicationWindow {
    Material.theme:   Material.Dark
    Material.accent:  Material.DeepOrange
    Material.primary: Material.BlueGrey

    Button {
        text: "Elevated"
        Material.elevation: 6       // drop-shadow depth (dp)
        Material.roundedScale: Material.FullScale  // fully rounded (Qt 6.3+)
    }

    TextField {
        placeholderText: "Enter value"
        Material.containerStyle: Material.Outlined   // Qt 6.3+
    }
}
```

### Imagine Style — Asset Naming Convention

```
  Control:    Button
  State:      normal / pressed / hovered / disabled / focused / checked

  File names follow the pattern:
  ┌──────────────────────────────────────────────────────────────────────┐
  │  button-background.9.png           (9-patch, normal state)           │
  │  button-background-pressed.9.png   (pressed)                         │
  │  button-background-hovered.9.png   (hovered)                         │
  │  button-background-disabled.9.png  (disabled)                        │
  │  button-background-focused.9.png   (keyboard focused)                │
  └──────────────────────────────────────────────────────────────────────┘

  Set the asset path:
      [Imagine]
      Path=:/imagine-assets
```

---

## Common Pitfalls

### 1. Style set too late

```cpp
// WRONG — engine has already resolved Qt.Quick.Controls imports
QQmlApplicationEngine engine;
engine.load(QUrl("qrc:/main.qml"));
QQuickStyle::setStyle("Material");  // ← has no effect

// CORRECT
QQuickStyle::setStyle("Material");
engine.load(QUrl("qrc:/main.qml"));
```

### 2. Forgetting implicitWidth / implicitHeight in custom background

```qml
// WRONG — control collapses to 0×0
background: Rectangle {
    color: "steelblue"
    // No implicitWidth / implicitHeight set
}

// CORRECT
background: Rectangle {
    implicitWidth:  80
    implicitHeight: 36
    color: "steelblue"
}
```

### 3. Hard-coding sizes instead of using available* properties in handle/indicator

```qml
// WRONG for Slider — does not respond to control resizing
handle: Rectangle {
    x: 50   // fixed pixel offset
    y: 10
}

// CORRECT
handle: Rectangle {
    x: control.leftPadding
         + control.visualPosition * (control.availableWidth - width)
    y: control.topPadding
         + control.availableHeight / 2 - height / 2
    width:  20; height: 20; radius: 10
}
```

### 4. Overriding background on a Popup (uses overlay, not normal stacking)

```qml
// A Popup's background is its own visual shell (the white card).
// Overlay dimming is set on the ApplicationWindow, not the Popup.
Popup {
    background: Rectangle {
        color:  "#2c2c2c"
        radius: 8
        // The dim layer behind is controlled by:
        // ApplicationWindow { Overlay.modal: Rectangle { color: "…" } }
    }
}
```

### 5. Mixing QQC1 and QQC2 imports

```qml
// WRONG — never mix these in the same file
import QtQuick.Controls 1.4   // QQC1
import QtQuick.Controls 2.15  // QQC2

// CORRECT — use only one, prefer QQC2
import QtQuick.Controls
```

---

## Summary

Qt Quick Controls 2 achieves its flexibility through a strict, three-layer architecture:

```
  ┌──────────────────────────────────────────────────────────────────────┐
  │                        Architecture Summary                          │
  │                                                                      │
  │  C++ Logic Layer                                                     │
  │  ─────────────                                                       │
  │  QQuickControl / QQuickButton / QQuickSlider …                       │
  │  • Holds all state (pressed, checked, hovered, enabled …)            │
  │  • Handles input events and accessibility                            │
  │  • Exposes visual slots: background, contentItem, indicator …        │
  │                                                                      │
  │  Style / Visual Layer                                                │
  │  ────────────────────                                                │
  │  Per-style QML files that fill the visual slots                      │
  │  • Material  → elevation, ripple, colour system                      │
  │  • Universal → Fluent accent-colour system                           │
  │  • Fusion    → classic widget look                                   │
  │  • Imagine   → 100% image-asset driven                               │
  │  • Custom    → any directory you add to QML import path              │
  │                                                                      │
  │  Customisation Surface                                               │
  │  ──────────────────────                                              │
  │  background     → decorative shell (shape, colour, shadow)           │
  │  contentItem    → meaningful content (label, icon, track)            │
  │  indicator      → toggle/selection mark (checkbox tick, etc.)        │
  │  handle         → draggable knob (slider, scrollbar)                 │
  │  delegate       → per-item component (list, combobox popup)          │
  │  overlay / Overlay.modal → dim layer behind modal popups             │
  │                                                                      │
  │  Key C++ APIs                                                        │
  │  ─────────────                                                       │
  │  QQuickStyle::setStyle()         — must precede engine.load()        │
  │  QQuickStyle::setFallbackStyle() — partial custom styles             │
  │  QQmlEngine::addImportPath()     — register custom style dir         │
  │  QML_ELEMENT / QML_SINGLETON     — expose C++ to QML (Qt 6)          │
  └──────────────────────────────────────────────────────────────────────┘
```

The key engineering insight is that you can customise at any granularity — from a single property on a single instance, through per-type overrides using a custom style directory, up to a fully C++-driven design system. Because the visual layer is pure QML assigned at object-construction time, all customisation is zero-cost at the C++ level: the GPU renders whatever QML item tree you assign, with no branching inside the engine.

---

*Document: 17 – Qt Quick Controls 2 Architecture | Qt 6 Series*