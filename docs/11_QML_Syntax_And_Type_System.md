The document covers all requested aspects across 9 sections:

- **Object Declarations** — syntax, the runtime object tree, and how the engine maps type names to C++ constructors
- **Property Definitions** — built-in, custom, alias, default, read-only, and change handlers with `onXxxChanged`
- **Attached Properties** — the side-car `QObject` mechanism with a full custom `Badge` C++ implementation
- **Grouped Properties** — inline vs. block syntax, and how to implement a `Q_GADGET` value type as a property group
- **Type System** — value types vs. object types table, sequences, enumerations
- **Parser→C++ Pipeline** — the six-stage flow from `.qml` source to live `QObject` tree (ASCII diagram)
- **Registration** — `QML_ELEMENT` / `QML_SINGLETON` (Qt 6) and legacy `qmlRegisterType<T>()` (Qt 5)
- **Bindings & Q_PROPERTY** — how signals drive the binding engine, common pitfalls (broken bindings via `=`)
- **End-to-End Example** — `TemperatureModel` combining all concepts with `CMakeLists.txt`
- **Summary** — full ASCII quick-reference table of every syntax rule

# 11. QML Syntax & Type System

> **Qt / QML Series — Chapter 11**
> Covers: Object declarations, property definitions, attached properties, grouped
> properties, and how the QML parser maps to C++ types.

---

## Table of Contents

1. [Overview](#overview)
2. [QML Object Declarations](#1-qml-object-declarations)
3. [Property Definitions](#2-property-definitions)
4. [Attached Properties](#3-attached-properties)
5. [Grouped Properties](#4-grouped-properties)
6. [The QML Type System](#5-the-qml-type-system)
7. [How the QML Parser Maps to C++ Types](#6-how-the-qml-parser-maps-to-c-types)
8. [Registering C++ Types with QML](#7-registering-c-types-with-qml)
9. [Property Bindings and the Meta-Object System](#8-property-bindings-and-the-meta-object-system)
10. [Complete End-to-End Example](#9-complete-end-to-end-example)
11. [Summary](#summary)

---

## Overview

QML (Qt Modeling Language) is a declarative language for building user interfaces.
It sits on top of the Qt meta-object system and JavaScript engine. Every QML file
describes a **tree of objects**, where each node has a type, a set of properties,
signals, and methods.

```
  ┌─────────────────────────────────────────────────────┐
  │                   QML Engine                        │
  │                                                     │
  │   .qml file ──► QML Parser ──► Object Tree          │
  │                     │                │              │
  │                     │          (instantiated)       │
  │                     ▼                ▼              │
  │             Type Registry ──► C++ QObject           │
  │             (QQmlEngine)      instances             │
  └─────────────────────────────────────────────────────┘
```

Understanding how QML syntax maps to C++ is essential for creating custom types,
optimising performance, and debugging binding errors.

---

## 1. QML Object Declarations

### Syntax

An object declaration in QML has the form:

```
TypeName {
    id: identifier
    property: value
    ...
    ChildType { ... }
}
```

Every type name resolves to a C++ class registered with the QML engine, or to
another QML component.

### Simple example

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Window 2.15

Window {                          // maps to QQuickWindow
    id: root
    width:  640
    height: 480
    visible: true
    title:  "QML Type System Demo"

    Rectangle {                   // maps to QQuickRectangle
        id: box
        anchors.centerIn: parent
        width:  200
        height: 100
        color:  "steelblue"
        radius: 8

        Text {                    // maps to QQuickText
            anchors.centerIn: parent
            text:  "Hello, QML!"
            color: "white"
        }
    }
}
```

### Object tree produced at runtime

```
  Window  (root)
  └── Rectangle  (box)
        └── Text
```

Each node in the tree is a heap-allocated `QObject` (or `QQuickItem`) subclass.
The QML engine manages their lifetimes via parent–child ownership.

---

## 2. Property Definitions

### 2.1  Built-in property assignment

Built-in properties are declared in C++ with `Q_PROPERTY`. In QML you simply
assign them by name:

```qml
Rectangle {
    width:   200       // int / qreal
    color:  "tomato"   // QColor — string auto-converted
    visible: true      // bool
    opacity: 0.8       // qreal  (0.0 – 1.0)
}
```

### 2.2  Custom property declarations

You can declare new properties inside any QML object:

```
property <type> <name> [: <default>]
```

Supported value types: `int`, `real`, `double`, `bool`, `string`, `url`,
`color`, `date`, `var`, `list<T>`, and any registered C++ type.

```qml
Rectangle {
    // custom scalar properties
    property int   count:   0
    property real  speed:   1.5
    property color highlight: "orange"
    property string label:  "item"

    // property with no default
    property var   payload

    // list property
    property list<Rectangle> tiles

    // read-only property (can only be set from C++)
    readonly property string version: "1.0.0"
}
```

### 2.3  Default properties

Each type may declare one **default property**. Child objects that appear
without an explicit property name are automatically added to it.

```qml
// In C++: Q_CLASSINFO("DefaultProperty", "data")
// Item.data is the default property of Item

Item {
    // These three children are appended to Item.data automatically:
    Rectangle { color: "red"  }
    Rectangle { color: "blue" }
    Text      { text: "Hi"    }
}
```

### 2.4  Alias properties

An **alias** forwards reads and writes to another property (possibly on a
child object):

```qml
Item {
    id: root
    property alias labelText: inner.text   // forward to child

    Text {
        id:   inner
        text: "default"
    }
}
```

### 2.5  Property change handlers

```qml
Rectangle {
    property int score: 0

    onScoreChanged: {
        console.log("Score is now:", score)
    }
}
```

---

## 3. Attached Properties

### What are they?

**Attached properties** allow a type (the *attaching type*) to inject extra
properties into *any* other QML object — without subclassing it.

```
Syntax:  AttachingType.propertyName
```

Classic examples: `Keys.onPressed`, `ListView.isCurrentItem`,
`Layout.fillWidth`, `Component.onCompleted`.

```
  ┌──────────────────────────────────────────────────────────┐
  │  Attached-property mechanism                             │
  │                                                          │
  │  QML Object (e.g. Rectangle)                             │
  │  ┌─────────────────────────────────────────────────┐     │
  │  │  own properties: width, height, color …         │     │
  │  │                                                 │     │
  │  │  Keys  ──► QQuickKeysAttached (side-car object) │     │
  │  │              .onPressed / .onReleased …         │     │
  │  │                                                 │     │
  │  │  Layout ──► QQuickLayoutAttached (side-car)     │     │
  │  │              .fillWidth / .alignment …          │     │
  │  └─────────────────────────────────────────────────┘     │
  └──────────────────────────────────────────────────────────┘
```

### QML usage

```qml
import QtQuick 2.15
import QtQuick.Layouts 1.15

RowLayout {
    spacing: 8

    Rectangle {
        Layout.fillWidth:  true    // attached property from RowLayout
        Layout.preferredHeight: 40
        color: "lightgreen"
    }

    Rectangle {
        Layout.fillWidth:  false
        Layout.preferredWidth:  80
        Layout.preferredHeight: 40
        color: "lightcoral"

        focus: true
        Keys.onReturnPressed: console.log("Return pressed!")  // Keys attached
    }
}
```

### C++ implementation of attached properties

```cpp
// ─── badgeproperty.h ───────────────────────────────────────────────────────
#pragma once
#include <QObject>
#include <QtQml/qqml.h>

// The "side-car" object that carries the attached data
class BadgeAttached : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int    count  READ count  WRITE setCount  NOTIFY countChanged)
    Q_PROPERTY(QString color READ color  WRITE setColor  NOTIFY colorChanged)
    QML_ANONYMOUS                         // not directly instantiable in QML

public:
    explicit BadgeAttached(QObject *parent = nullptr) : QObject(parent) {}

    int     count() const { return m_count; }
    QString color() const { return m_color; }

    void setCount(int v)        { if (m_count != v) { m_count = v; emit countChanged(); } }
    void setColor(const QString &c) { if (m_color != c) { m_color = c; emit colorChanged(); } }

signals:
    void countChanged();
    void colorChanged();

private:
    int     m_count{0};
    QString m_color{"red"};
};

// The *attaching type* — never instantiated itself; only provides qmlAttachedProperties()
class Badge : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_ATTACHED(BadgeAttached)           // declares this as an attaching type

public:
    // Called by the QML engine for every object that uses Badge.<property>
    static BadgeAttached *qmlAttachedProperties(QObject *object)
    {
        return new BadgeAttached(object); // side-car lives as a child
    }
};
```

```qml
// Using the custom attached property in QML
import MyApp 1.0

Rectangle {
    Badge.count: 5          // injects BadgeAttached side-car
    Badge.color: "navy"

    Text {
        text: Badge.count   // reads from the same side-car
    }
}
```

---

## 4. Grouped Properties

**Grouped properties** bundle related sub-properties under a common namespace,
making the QML readable and avoiding long dotted chains.

```
Syntax (inline):  group.subProperty: value
Syntax (block):   group { subProp1: v1; subProp2: v2 }
```

Built-in examples: `font`, `border`, `anchors`.

```qml
Text {
    // ── inline grouped property syntax ─────────────
    font.family:    "Roboto"
    font.pixelSize: 18
    font.bold:      true
    font.italic:    false

    // ── block grouped property syntax ──────────────
    font {
        family:    "Roboto"
        pixelSize: 18
        bold:      true
    }
}

Rectangle {
    border.width: 2
    border.color: "navy"
}
```

```
  Grouped property block vs inline
  ──────────────────────────────────────────────
  font.pixelSize: 18          font {
  font.bold:      true    ←→      pixelSize: 18
  font.italic:    false           bold:      true
                                  italic:    false
                              }
  Both produce identical QFont object mutations.
  ──────────────────────────────────────────────
```

### C++ implementation of a grouped property

```cpp
// ─── textformat.h ──────────────────────────────────────────────────────────
#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>

// The "group" value type — must be Q_GADGET, not QObject
class TextFormat
{
    Q_GADGET
    Q_PROPERTY(int     size   READ size   WRITE setSize)
    Q_PROPERTY(bool    bold   READ bold   WRITE setBold)
    Q_PROPERTY(QString family READ family WRITE setFamily)
    QML_VALUE_TYPE(textFormat)            // register as value type

public:
    int     size()   const { return m_size;   }
    bool    bold()   const { return m_bold;   }
    QString family() const { return m_family; }

    void setSize  (int v)           { m_size   = v; }
    void setBold  (bool v)          { m_bold   = v; }
    void setFamily(const QString &f){ m_family  = f; }

private:
    int     m_size{14};
    bool    m_bold{false};
    QString m_family{"Arial"};
};

// The host type that exposes TextFormat as a grouped property
class StyledLabel : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(TextFormat format READ format WRITE setFormat NOTIFY formatChanged)
    QML_ELEMENT

public:
    TextFormat format() const { return m_format; }
    void setFormat(const TextFormat &f) {
        if (/* changed */ true) { m_format = f; emit formatChanged(); }
    }

signals:
    void formatChanged();

private:
    TextFormat m_format;
};
```

```qml
// QML usage
StyledLabel {
    format.size:   20
    format.bold:   true
    format.family: "Roboto"

    // or block syntax:
    format {
        size:   20
        bold:   true
        family: "Roboto"
    }
}
```

---

## 5. The QML Type System

### 5.1  Type categories

```
  ┌─────────────────────────────────────────────────────────────────┐
  │                      QML Type Categories                        │
  │                                                                 │
  │  ┌────────────────┐   ┌─────────────────┐   ┌───────────────┐   │
  │  │  Value Types   │   │  Object Types   │   │ Sequence Types│   │
  │  │                │   │                 │   │               │   │
  │  │ int, real,     │   │ QObject-derived │   │ list<T>       │   │
  │  │ bool, string,  │   │ (Item, Rect,    │   │               │   │
  │  │ color, url,    │   │  Window, …)     │   │ intList,      │   │
  │  │ date, size,    │   │                 │   │ realList,     │   │
  │  │ point, rect,   │   │ QML components  │   │ stringList    │   │
  │  │ Q_GADGET types │   │ (.qml files)    │   │               │   │
  │  └────────────────┘   └─────────────────┘   └───────────────┘   │
  │                                                                 │
  │  ┌──────────────────────────────────────────────────────────┐   │
  │  │               JavaScript / var types                     │   │
  │  │   var, function, array, plain JS objects                 │   │
  │  └──────────────────────────────────────────────────────────┘   │
  └─────────────────────────────────────────────────────────────────┘
```

### 5.2  Value types vs. object types

| Feature              | Value Type (Q_GADGET)        | Object Type (QObject)         |
|----------------------|------------------------------|-------------------------------|
| Allocated on         | Stack / inline in parent     | Heap (QObject tree)           |
| Identity             | No identity (copied)         | Has pointer identity          |
| Signals              | No                           | Yes (`emit`, `connect`)       |
| Property bindings    | Via owning object's signal   | Direct                        |
| Garbage collected    | N/A                          | Via parent ownership          |
| QML keyword          | `QML_VALUE_TYPE`             | `QML_ELEMENT` / `QML_NAMED_ELEMENT` |

### 5.3  Enumerations

```cpp
// C++ enum in QML
class Direction : public QObject {
    Q_OBJECT
    QML_ELEMENT
public:
    enum Value { North, South, East, West };
    Q_ENUM(Value)
};
```

```qml
import MyApp 1.0

Item {
    property int heading: Direction.North   // use enum in QML

    onHeadingChanged: {
        if (heading === Direction.East) console.log("Heading East")
    }
}
```

---

## 6. How the QML Parser Maps to C++ Types

### 6.1  Parsing pipeline

```
  Source .qml file
        │
        ▼
  ┌─────────────────────────────────────────────────────┐
  │  QQmlEngine / QQmlComponent                         │
  │                                                     │
  │  1. Lex & parse  ──► AST (Abstract Syntax Tree)     │
  │                                                     │
  │  2. Resolve type names                              │
  │        "Rectangle" ──► QQuickRectangle (C++)        │
  │        "MyButton"  ──► MyButton.qml (compiled)      │
  │                                                     │
  │  3. Compile to QML byte-code (Qt 6: .qmlc cache)    │
  │                                                     │
  │  4. Instantiate: call C++ constructors              │
  │        new QQuickRectangle(parentItem)              │
  │                                                     │
  │  5. Apply property values                           │
  │        setWidth(200); setColor(QColor("steelblue")) │
  │                                                     │
  │  6. Establish bindings (lazy evaluation)            │
  │        width: parent.width / 2                      │
  │        → QQmlBinding watches parent.widthChanged    │
  └─────────────────────────────────────────────────────┘
        │
        ▼
  Live QObject tree in memory
```

### 6.2  Type name resolution order

```
  1. Built-in QML types          (QtQuick, QtQml, …)
  2. Imported C++ modules        (import MyApp 1.0)
  3. Imported QML directories    (import "components/")
  4. Current QML file directory  (implicit)
  5. qmldir files in import path
```

### 6.3  Property value assignment — type coercions

| QML literal      | C++ type resolved to        |
|------------------|-----------------------------|
| `200`            | `int` or `qreal`            |
| `"steelblue"`    | `QColor` (via `QColor(name)`) |
| `"https://…"`    | `QUrl`                      |
| `true` / `false` | `bool`                      |
| `"Arial"`        | `QString`                   |
| `Qt.rgba(…)`     | `QColor`                    |

---

## 7. Registering C++ Types with QML

There are two main approaches: **macro-based** (Qt 5 style) and
**declarative registration** using `QML_ELEMENT` (Qt 6 preferred).

### 7.1  Qt 6 declarative registration

```cpp
// ─── sensor.h ──────────────────────────────────────────────────────────────
#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>

class Sensor : public QObject
{
    Q_OBJECT
    QML_ELEMENT                       // registers "Sensor" in QML
    // QML_NAMED_ELEMENT("MySensor")  // use a different QML name

    Q_PROPERTY(double value    READ value    NOTIFY valueChanged)
    Q_PROPERTY(bool   active   READ active   WRITE setActive   NOTIFY activeChanged)
    Q_PROPERTY(QString unit    READ unit     CONSTANT)

public:
    explicit Sensor(QObject *parent = nullptr);

    double  value()  const { return m_value;  }
    bool    active() const { return m_active; }
    QString unit()   const { return m_unit;   }

    Q_INVOKABLE void calibrate();     // callable from QML JS
    Q_INVOKABLE void reset(double toValue = 0.0);

public slots:
    void setActive(bool active);

signals:
    void valueChanged();
    void activeChanged();

private:
    double  m_value  {0.0};
    bool    m_active {false};
    QString m_unit   {"°C"};
};
```

```cpp
// ─── main.cpp ──────────────────────────────────────────────────────────────
#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Qt 6: types annotated QML_ELEMENT are auto-registered via
    // the CMake qt_add_qml_module() command — no manual call needed.

    QQmlApplicationEngine engine;
    engine.loadFromModule("MyApp", "Main");   // loads Main.qml
    return app.exec();
}
```

```cmake
# CMakeLists.txt (relevant section)
qt_add_qml_module(myapp
    URI MyApp
    VERSION 1.0
    QML_FILES
        Main.qml
    SOURCES
        sensor.h sensor.cpp
)
```

### 7.2  Qt 5 / manual registration (legacy)

```cpp
// In main() before engine.load():
qmlRegisterType<Sensor>("MyApp", 1, 0, "Sensor");

// Singleton:
qmlRegisterSingletonType<AppController>(
    "MyApp", 1, 0, "AppController",
    [](QQmlEngine*, QJSEngine*) -> QObject* {
        return new AppController();
    }
);

// Uncreable (expose only for attached props / enum):
qmlRegisterUncreatableType<Direction>(
    "MyApp", 1, 0, "Direction", "Use Direction enum values only"
);
```

### 7.3  Singleton via QML_SINGLETON

```cpp
class Settings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON              // one shared instance in QML

    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)
    // ...
};
```

```qml
import MyApp 1.0

Rectangle {
    color: Settings.theme === "dark" ? "#1e1e1e" : "#ffffff"
}
```

---

## 8. Property Bindings and the Meta-Object System

### 8.1  How bindings work internally

```
  ┌────────────────────────────────────────────────────────────────┐
  │  Property binding: width: parent.width / 2                     │
  │                                                                │
  │  At parse time:                                                │
  │    QQmlBinding compiled to JS expression                       │
  │    Binding captures: parent, parent.widthChanged signal        │
  │                                                                │
  │  At runtime:                                                   │
  │    ┌─────────┐   widthChanged   ┌──────────────────────┐       │
  │    │ parent  │ ──────────────►  │  QQmlBinding::update │       │
  │    │ QObject │                  │  evaluates JS expr.  │       │
  │    └─────────┘                  │  calls setWidth(v/2) │       │
  │                                 └──────────────────────┘       │
  └────────────────────────────────────────────────────────────────┘
```

### 8.2  Defining a Q_PROPERTY correctly for bindings

```cpp
// ─── thermometer.h ─────────────────────────────────────────────────────────
#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>

class Thermometer : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // ┌─ READ function  ─ WRITE function ─ NOTIFY signal ──────────────────┐
    Q_PROPERTY(double temperature
               READ   temperature
               WRITE  setTemperature
               NOTIFY temperatureChanged)

    Q_PROPERTY(double fahrenheit
               READ   fahrenheit
               NOTIFY temperatureChanged)   // same signal — computed property

    Q_PROPERTY(QString status
               READ   status
               NOTIFY temperatureChanged)

public:
    explicit Thermometer(QObject *parent = nullptr) : QObject(parent) {}

    double temperature() const { return m_temp; }

    // Computed properties — no WRITE, share the notify signal
    double fahrenheit() const { return m_temp * 9.0 / 5.0 + 32.0; }

    QString status() const {
        if (m_temp < 0)   return "Freezing";
        if (m_temp < 20)  return "Cold";
        if (m_temp < 35)  return "Comfortable";
        return "Hot";
    }

    void setTemperature(double t) {
        if (qFuzzyCompare(m_temp, t)) return;   // guard against infinite loops
        m_temp = t;
        emit temperatureChanged();              // drives all bound QML properties
    }

signals:
    void temperatureChanged();

private:
    double m_temp{20.0};
};
```

```qml
// Binding chain in QML
Thermometer {
    id: thermo
    temperature: slider.value       // binding: updates whenever slider moves
}

Text {
    // These two bindings both update when thermo.temperatureChanged fires:
    text: thermo.fahrenheit.toFixed(1) + " °F"
    color: thermo.temperature > 37 ? "red" : "black"
}
```

### 8.3  Binding pitfalls

```qml
Rectangle {
    property int counter: 0
    width: 100

    // ❌ Broken: JS assignment DESTROYS the binding
    MouseArea {
        onClicked: parent.width = 50   // binding "width: 100" is now gone
    }

    // ✅ Correct: use Qt.binding() to assign a new binding imperatively
    MouseArea {
        onClicked: parent.width = Qt.binding(function() {
            return parent.counter > 5 ? 200 : 100
        })
    }
}
```

---

## 9. Complete End-to-End Example

This example ties together all concepts: custom C++ type, grouped property,
attached property, bindings, and type coercions.

### ASCII architecture diagram

```
  ┌──────────────────────────────────────────────────────────────────────┐
  │  Application Architecture                                            │
  │                                                                      │
  │  C++ Side                          QML Side                          │
  │  ──────────────────────────────    ────────────────────────────────  │
  │                                                                      │
  │  TemperatureModel                  Main.qml                          │
  │  ┌───────────────────┐             ┌──────────────────────────────┐  │
  │  │ Q_PROPERTY temp   │◄────bind────│ TempDisplay {                │  │
  │  │ Q_PROPERTY unit   │             │   model: temperatureModel    │  │
  │  │ Q_PROPERTY status │             │   style.textColor: "navy"    │  │
  │  │                   │             │   style.fontSize:  18        │  │
  │  │ Q_INVOKABLE       │◄──call──────│   Keys.onUpPressed:          │  │
  │  │   increment()     │             │     model.increment()        │  │
  │  └───────────────────┘             │ }                            │  │
  │         ▲                          └──────────────────────────────┘  │
  │         │ QML_ELEMENT                                                │
  │         │ registered via                                             │
  │         │ qt_add_qml_module                                          │
  └──────────────────────────────────────────────────────────────────────┘
```

### C++ — TemperatureModel

```cpp
// ─── temperaturemodel.h ────────────────────────────────────────────────────
#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>

// ── Grouped property: DisplayStyle ─────────────────────────────────────────
class DisplayStyle
{
    Q_GADGET
    Q_PROPERTY(QString textColor READ textColor WRITE setTextColor)
    Q_PROPERTY(int     fontSize  READ fontSize  WRITE setFontSize)
    QML_VALUE_TYPE(displayStyle)

public:
    QString textColor() const { return m_color; }
    int     fontSize()  const { return m_size;  }

    void setTextColor(const QString &c) { m_color = c; }
    void setFontSize (int s)            { m_size  = s; }

private:
    QString m_color{"black"};
    int     m_size {14};
};

// ── Main model type ─────────────────────────────────────────────────────────
class TemperatureModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(double       temperature READ temperature  NOTIFY temperatureChanged)
    Q_PROPERTY(QString      unit        READ unit         CONSTANT)
    Q_PROPERTY(QString      status      READ status       NOTIFY temperatureChanged)
    Q_PROPERTY(DisplayStyle style       READ style        WRITE setStyle
                                        NOTIFY styleChanged)
public:
    explicit TemperatureModel(QObject *parent = nullptr);

    double       temperature() const { return m_temp;  }
    QString      unit()        const { return "°C";    }
    DisplayStyle style()       const { return m_style; }

    QString status() const {
        if (m_temp < 0)   return "❄  Freezing";
        if (m_temp < 15)  return "🌬  Cold";
        if (m_temp < 28)  return "🌤  Comfortable";
        return "🔥 Hot";
    }

    Q_INVOKABLE void increment(double delta = 1.0);
    Q_INVOKABLE void reset();

public slots:
    void setStyle(const DisplayStyle &s) { m_style = s; emit styleChanged(); }

signals:
    void temperatureChanged();
    void styleChanged();

private:
    double       m_temp  {20.0};
    DisplayStyle m_style;
};
```

```cpp
// ─── temperaturemodel.cpp ──────────────────────────────────────────────────
#include "temperaturemodel.h"

TemperatureModel::TemperatureModel(QObject *parent) : QObject(parent) {}

void TemperatureModel::increment(double delta)
{
    m_temp += delta;
    emit temperatureChanged();
}

void TemperatureModel::reset()
{
    m_temp = 20.0;
    emit temperatureChanged();
}
```

### QML — Main.qml

```qml
// ─── Main.qml ──────────────────────────────────────────────────────────────
import QtQuick       2.15
import QtQuick.Window 2.15
import MyApp         1.0      // imports TemperatureModel via QML_ELEMENT

Window {
    id:      root
    width:   400
    height:  300
    visible: true
    title:   "Temperature Demo"

    // ── Instantiate our C++ type ────────────────────────────────────────────
    TemperatureModel {
        id: model

        // ── Grouped property (block syntax) ────────────────────────────────
        style {
            textColor: "steelblue"
            fontSize:  20
        }
    }

    Column {
        anchors.centerIn: parent
        spacing: 12

        Text {
            // ── Property binding ────────────────────────────────────────────
            text:  model.temperature.toFixed(1) + " " + model.unit
            color: model.style.textColor            // grouped property (inline)
            font.pixelSize: model.style.fontSize    // grouped font property
            font.bold: model.temperature > 30       // dynamic binding
        }

        Text {
            text:  model.status
            color: "gray"
            font.pixelSize: 14
        }

        Row {
            spacing: 8

            Rectangle {
                width: 80; height: 36
                radius: 6
                color: "tomato"

                Text {
                    anchors.centerIn: parent
                    text:  "＋ 1°"
                    color: "white"
                    font.pixelSize: 14
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: model.increment(1.0)   // Q_INVOKABLE
                }

                // ── Attached property (Keys) ────────────────────────────────
                focus: true
                Keys.onUpPressed: model.increment(1.0)
            }

            Rectangle {
                width: 80; height: 36
                radius: 6
                color: "steelblue"

                Text {
                    anchors.centerIn: parent
                    text:  "－ 1°"
                    color: "white"
                    font.pixelSize: 14
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: model.increment(-1.0)
                }

                Keys.onDownPressed: model.increment(-1.0)
            }

            Rectangle {
                width: 60; height: 36
                radius: 6
                color: "#555"

                Text {
                    anchors.centerIn: parent
                    text:  "Reset"
                    color: "white"
                    font.pixelSize: 14
                }

                MouseArea {
                    anchors.fill: parent
                    onClicked: model.reset()
                }
            }
        }
    }
}
```

### CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.16)
project(TemperatureDemo VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
find_package(Qt6 REQUIRED COMPONENTS Quick)

qt_add_executable(TemperatureDemo main.cpp)

qt_add_qml_module(TemperatureDemo
    URI     MyApp
    VERSION 1.0
    QML_FILES
        Main.qml
    SOURCES
        temperaturemodel.h
        temperaturemodel.cpp
)

target_link_libraries(TemperatureDemo PRIVATE Qt6::Quick)
```

---

## Summary

```
  ╔══════════════════════════════════════════════════════════════════════╗
  ║              QML Syntax & Type System — Quick Reference              ║
  ╠══════════════════════════════════════════════════════════════════════╣
  ║                                                                      ║
  ║  CONCEPT               SYNTAX / RULE                                 ║
  ║  ──────────────────────────────────────────────────────────────      ║
  ║  Object declaration    TypeName { id: x; prop: val; Child{} }        ║
  ║                                                                      ║
  ║  Custom property       property <type> <name>: <default>             ║
  ║  Read-only property    readonly property <type> <name>: <value>      ║
  ║  Alias property        property alias <name>: <target.prop>          ║
  ║                                                                      ║
  ║  Grouped property      obj.group.sub: v  ─OR─  group { sub: v }      ║
  ║  → C++ impl.           Q_GADGET + QML_VALUE_TYPE(name)               ║
  ║                                                                      ║
  ║  Attached property     AttachType.prop: v                            ║
  ║  → C++ impl.           QML_ATTACHED(AttachedClass) +                 ║
  ║                        static qmlAttachedProperties()                ║
  ║                                                                      ║
  ║  C++ type → QML        QML_ELEMENT  (Qt 6, preferred)                ║
  ║  (object type)         qmlRegisterType<T>() (Qt 5 legacy)            ║
  ║                                                                      ║
  ║  C++ value type → QML  Q_GADGET + QML_VALUE_TYPE(name)               ║
  ║                                                                      ║
  ║  Singleton             QML_ELEMENT + QML_SINGLETON                   ║
  ║                                                                      ║
  ║  Binding               prop: <expr>   → auto-updates on signals      ║
  ║  Binding (imperative)  prop = Qt.binding(function(){ return expr })  ║
  ║                                                                      ║
  ║  C++ callable from QML Q_INVOKABLE returnType methodName(args)       ║
  ║                                                                      ║
  ║  Enum in QML           Q_ENUM(EnumName)  → Type.Value                ║
  ║                                                                      ║
  ║  Notify signal rule    Every writable Q_PROPERTY MUST have NOTIFY    ║
  ║                        (omitting it silently breaks bindings)        ║
  ╚══════════════════════════════════════════════════════════════════════╝
```

### Key Takeaways

**Object declarations** map one-to-one to C++ `QObject` constructors. The QML
parser resolves each type name through the import system and instantiates the
matching C++ class, assigning properties via their `Q_PROPERTY` setters.

**Property definitions** (`property type name`) create dynamic properties backed
by the meta-object system. They automatically generate a change signal (`onXxxChanged`)
and participate fully in the binding engine.

**Attached properties** use a side-car `QObject` instance (returned by
`qmlAttachedProperties()`) to inject extra state into *any* object without
inheritance, enabling powerful cross-cutting concerns like `Keys`, `Layout`,
and `Component`.

**Grouped properties** use `Q_GADGET` value types to namespace related
sub-properties cleanly, supporting both inline dot-notation and block syntax in
QML — both generate the same C++ setter call.

**The parser→C++ mapping** proceeds through: lexing → AST → type resolution →
bytecode compilation → C++ instantiation → property assignment → binding
establishment. Understanding this pipeline is essential for performance tuning
(avoid unnecessary bindings) and debugging (signals must fire, guards must
prevent re-entrancy).

---

*Qt version: Qt 6.x (notes for Qt 5 compatibility included where relevant)*