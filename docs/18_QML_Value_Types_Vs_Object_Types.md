# 18. QML Value Types vs. Object Types

- **Fundamental distinction table** — storage, identity, lifetime, QObject base, and instantiation syntax compared side by side
- **Primitive value types** — all built-in QML types with their C++ equivalents (`int`, `real`, `color`, `size`, `rect`, `point`, `font`, matrices, etc.) with QML usage examples
- **Structured value types** — how sub-property access works on `color`, `font`, `border`, and why you must replace the whole value to trigger bindings
- **Qt 6.4+ inline components & `QML_STRUCTURED_VALUE`** — declaring inline components, registering `Q_GADGET` structs with `QML_VALUE_TYPE` + `QML_STRUCTURED_VALUE`, and using them in QML
- **C++ integration** — full examples for both value types (`Q_GADGET`, `TemperatureReading`, `SensorData`) and object types (`Sensor`, `SensorsModel`) with proper `NOTIFY` signals and `QML_ELEMENT` macros
- **Property binding mechanics** — how whole-value replacement triggers value-type bindings vs. per-property signals for object types
- **Common pitfalls** — mutating local copies, `===` identity vs. content equality, untyped `var`, missing `QML_STRUCTURED_VALUE`
- **ASCII diagrams** — memory layout, copy vs. reference assignment, structured value type binding chain, and binding re-evaluation trigger patterns


> **Topic:** Primitive value types (`int`, `real`, `color`, `size`, `rect`), structured value types
> (Qt 6.4+ inline components), and when copies vs. references are made.

---

## Table of Contents

1. [Overview](#overview)
2. [The Fundamental Distinction](#the-fundamental-distinction)
3. [Primitive Value Types](#primitive-value-types)
4. [Structured Value Types](#structured-value-types)
5. [Qt 6.4+ Inline Components as Value Types](#qt-64-inline-components-as-value-types)
6. [Copy Semantics vs. Reference Semantics](#copy-semantics-vs-reference-semantics)
7. [C++ Integration: Exposing Value Types](#c-integration-exposing-value-types)
8. [C++ Integration: Exposing Object Types](#c-integration-exposing-object-types)
9. [Property Binding and Change Notifications](#property-binding-and-change-notifications)
10. [Common Pitfalls](#common-pitfalls)
11. [ASCII Reference Diagrams](#ascii-reference-diagrams)
12. [Summary](#summary)

---

## Overview

QML distinguishes between two broad categories of types: **value types** and **object types**.
Understanding this distinction is essential for writing correct, efficient, and maintainable QML
and C++ code. The wrong mental model leads to bugs that are notoriously hard to track down —
especially around property bindings and change notifications.

---

## The Fundamental Distinction

| Aspect              | Value Type                          | Object Type                              |
|---------------------|-------------------------------------|------------------------------------------|
| Storage             | Stored by value (copy)              | Stored by pointer/reference (heap)       |
| Identity            | No identity; equal if contents equal | Has identity (QObject pointer)          |
| Lifetime            | Tied to owner                       | Managed by QML engine / parent           |
| Change notification | Whole value replaced to notify      | Individual property changes notify       |
| QObject base        | No                                  | Yes (inherits QObject)                   |
| Can have children   | No                                  | Yes                                      |
| Instantiation in QML| Used as property values             | `TypeName { }` block syntax              |

---

## Primitive Value Types

QML ships with a set of built-in primitive value types. These map directly to C++ or Qt types
and are always passed **by copy**.

### Built-in Primitive Value Types

| QML Type   | C++ / Qt Equivalent | Description                          |
|------------|---------------------|--------------------------------------|
| `bool`     | `bool`              | Boolean true/false                   |
| `int`      | `int`               | 32-bit signed integer                |
| `real`     | `double`            | Floating-point number                |
| `double`   | `double`            | Same as real                         |
| `string`   | `QString`           | Unicode text string                  |
| `url`      | `QUrl`              | Resource locator                     |
| `color`    | `QColor`            | ARGB color value                     |
| `font`     | `QFont`             | Font description                     |
| `size`     | `QSizeF`            | Width × height pair                  |
| `point`    | `QPointF`           | x, y coordinate pair                 |
| `rect`     | `QRectF`            | x, y, width, height rectangle        |
| `vector2d` | `QVector2D`         | 2D vector                            |
| `vector3d` | `QVector3D`         | 3D vector                            |
| `vector4d` | `QVector4D`         | 4D vector                            |
| `quaternion`| `QQuaternion`      | Rotation quaternion                  |
| `matrix4x4`| `QMatrix4x4`        | 4×4 transformation matrix            |
| `date`     | `QDateTime`         | Date and time                        |
| `var`      | `QVariant`          | Generic/dynamic type                 |

### QML Usage Example

```qml
// Primitive value types in QML
Rectangle {
    id: box

    // int
    property int count: 0

    // real
    property real opacity: 0.85

    // color — several valid literals
    color: "#3498db"
    // color: Qt.rgba(0.2, 0.6, 1.0, 1.0)
    // color: "steelblue"

    // size
    property size thumbnailSize: Qt.size(64, 64)

    // rect
    property rect hotspot: Qt.rect(10, 10, 80, 40)

    // point
    property point origin: Qt.point(0, 0)
}
```

---

## Structured Value Types

Structured value types group several primitive fields into one named type. They are still
**value types** — passed and stored by copy — but expose named sub-properties.

### Accessing Sub-Properties

Sub-properties of a value type can be read individually, but **assigning to a sub-property
replaces the entire value**. This is key to how change notifications work.

```qml
Rectangle {
    id: demo

    // 'font' is a structured value type
    font.pixelSize: 16
    font.bold: true
    font.family: "Roboto"

    // 'border' (on Rectangle) is also a structured value type
    border.width: 2
    border.color: "black"

    Text {
        id: label
        text: "Hello"

        // Accessing sub-properties of 'font' value type
        Component.onCompleted: {
            console.log(label.font.pixelSize)   // 16
            console.log(label.font.bold)         // true

            // Assigning sub-property: QML creates a copy,
            // modifies it, and writes it back as a whole
            label.font.pixelSize = 20
        }
    }
}
```

### The `color` Type in Detail

`color` is one of the most-used structured value types. It exposes `.r`, `.g`, `.b`, `.a`
sub-properties (read-only in QML; write via `Qt.rgba()` or a new color literal).

```qml
Rectangle {
    id: colorDemo
    color: "coral"

    Component.onCompleted: {
        // Reading sub-properties
        console.log(color.r)    // 1
        console.log(color.g)    // 0.498...
        console.log(color.b)    // 0.314...
        console.log(color.a)    // 1

        // You cannot write: color.r = 0.5  -- this does NOT work reliably
        // Instead, replace the whole value:
        color = Qt.rgba(0.5, color.g, color.b, color.a)
    }
}
```

---

## Qt 6.4+ Inline Components as Value Types

Qt 6.4 introduced **inline components** defined with `component` inside a QML file.
When registered as value types via `QML_VALUE_TYPE` on the C++ side (or used as
`QtObject`-based inline types), they gain structured-value-type semantics.

### Declaring an Inline Component

```qml
// In a file, e.g. MyTypes.qml or at the top of a component file
pragma ComponentBehavior: Bound

import QtQuick

Item {
    // Inline component definition (Qt 5.15+)
    component Address: QtObject {
        property string street
        property string city
        property string country
        property int zipCode
    }

    // Inline component used as a property type (Qt 6.4+ value-type semantics)
    property Address homeAddress: Address {
        street: "Bahnhofstrasse 1"
        city:   "Wetzlar"
        country: "DE"
        zipCode: 35578
    }

    Text {
        text: parent.homeAddress.city   // "Wetzlar"
    }
}
```

### C++ Registration for Value-Type Semantics (Qt 6.4+)

```cpp
// address.h
#pragma once
#include <QObject>
#include <QString>
#include <QtQml/qqml.h>

// A plain struct — NOT a QObject — registered as a QML value type
struct Address {
    Q_GADGET
    QML_VALUE_TYPE(address)        // Registers as lowercase "address" in QML
    QML_STRUCTURED_VALUE           // Qt 6.4+: enables structured-value semantics

    Q_PROPERTY(QString street  MEMBER street)
    Q_PROPERTY(QString city    MEMBER city)
    Q_PROPERTY(QString country MEMBER country)
    Q_PROPERTY(int     zipCode MEMBER zipCode)

public:
    QString street;
    QString city;
    QString country;
    int     zipCode = 0;

    bool operator==(const Address &other) const {
        return street == other.street && city == other.city
            && country == other.country && zipCode == other.zipCode;
    }
};
```

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "address.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;
    // address type is auto-registered via QML_VALUE_TYPE macro
    engine.loadFromModule("MyApp", "Main");
    return app.exec();
}
```

```qml
// Main.qml — using the registered value type
import QtQuick
import MyApp   // imports the module where Address is registered

Window {
    id: root
    visible: true

    // 'address' is now a first-class QML value type
    property address officeAddress: ({
        street:  "Lissaboner Allee 4",
        city:    "Dortmund",
        country: "DE",
        zipCode: 44269
    })

    Text {
        text: root.officeAddress.city + ", " + root.officeAddress.zipCode
    }

    // Changing a sub-property replaces the whole value and fires the binding
    Button {
        text: "Move office"
        onClicked: root.officeAddress.city = "Berlin"
    }
}
```

---

## Copy Semantics vs. Reference Semantics

This is the most important conceptual difference and the source of most subtle bugs.

### Value Types: Copy Semantics

When you read a value-type property into a local variable, you get an **independent copy**.
Modifying the local variable does **not** modify the original property — and does **not**
trigger any property binding updates.

```qml
Rectangle {
    id: r
    property rect hotspot: Qt.rect(10, 10, 100, 50)

    function moveHotspot() {
        // WRONG: local copy — original property is NOT changed
        var copy = hotspot          // copy is a separate rect value
        copy.x = 999                // modifies only the local copy
        console.log(hotspot.x)      // still 10 !

        // CORRECT: assign a new rect back to the property
        hotspot = Qt.rect(999, hotspot.y, hotspot.width, hotspot.height)
        console.log(hotspot.x)      // now 999, binding is notified
    }
}
```

### Object Types: Reference Semantics

Object types inherit `QObject`. When you read an object-type property, you get a
**reference (pointer)** to the same underlying object. Modifying properties on it
changes the original and fires individual property change signals.

```qml
Rectangle {
    id: parent

    // 'childRect' is an object type (Rectangle inherits QObject)
    Rectangle {
        id: childRect
        width: 100; height: 50
        color: "tomato"
    }

    function resizeChild() {
        // This IS a reference — modifying it changes the actual object
        var ref = childRect
        ref.width = 200          // childRect.width is now 200
        console.log(childRect.width)  // 200 — same object
    }
}
```

### Practical Implication: Sub-Property Assignment

```qml
Item {
    Rectangle {
        id: box
        width: 200; height: 100
        color: "lightblue"

        // 'font' on Text is a VALUE TYPE — sub-property assign replaces whole font
        Text {
            id: lbl
            text: "Demo"
            font.pixelSize: 14

            Component.onCompleted: {
                // These are equivalent — both replace the entire font value:
                lbl.font.pixelSize = 20          // QML rewrites whole font
                lbl.font = Qt.font({ pixelSize: 20, bold: true })
            }
        }

        // 'anchors' is an OBJECT TYPE — sub-property assign mutates the object
        Text {
            id: lbl2
            text: "Anchored"
            anchors.centerIn: parent   // mutates the anchors object directly
            // anchors.left, anchors.top etc. are individual properties
        }
    }
}
```

---

## C++ Integration: Exposing Value Types

### Using Q_GADGET (the classic approach)

`Q_GADGET` gives a struct the Qt meta-object features (property system, `Q_PROPERTY`,
invokables) **without** inheriting `QObject`. This makes it suitable as a value type.

```cpp
// temperaturereading.h
#pragma once
#include <QObject>
#include <QtQml/qqml.h>

class TemperatureReading {
    Q_GADGET
    QML_VALUE_TYPE(temperatureReading)

    Q_PROPERTY(double celsius    READ celsius    WRITE setCelsius)
    Q_PROPERTY(double fahrenheit READ fahrenheit STORED false)
    Q_PROPERTY(QString label     MEMBER m_label)

public:
    TemperatureReading() = default;
    TemperatureReading(double c, const QString &label)
        : m_celsius(c), m_label(label) {}

    double celsius() const { return m_celsius; }
    void   setCelsius(double c) { m_celsius = c; }

    double fahrenheit() const { return m_celsius * 9.0 / 5.0 + 32.0; }

    QString m_label;

private:
    double  m_celsius = 0.0;
};

Q_DECLARE_METATYPE(TemperatureReading)
```

```qml
// Usage in QML
Item {
    property temperatureReading current: ({ celsius: 22.5, label: "Room" })

    Text {
        text: root.current.label + ": "
            + root.current.celsius.toFixed(1) + " °C / "
            + root.current.fahrenheit.toFixed(1) + " °F"
    }
}
```

### Registering a Value Type from C++ for Use in QML

```cpp
// sensordata.h
#pragma once
#include <QObject>
#include <QDateTime>
#include <QtQml/qqml.h>

struct SensorData {
    Q_GADGET
    QML_VALUE_TYPE(sensorData)
    QML_STRUCTURED_VALUE   // Qt 6.4+

    Q_PROPERTY(int       sensorId  MEMBER sensorId)
    Q_PROPERTY(double    value     MEMBER value)
    Q_PROPERTY(QString   unit      MEMBER unit)
    Q_PROPERTY(QDateTime timestamp MEMBER timestamp)

public:
    int       sensorId  = -1;
    double    value     = 0.0;
    QString   unit;
    QDateTime timestamp;

    bool operator==(const SensorData &o) const {
        return sensorId == o.sensorId && value == o.value
            && unit == o.unit && timestamp == o.timestamp;
    }
};
Q_DECLARE_METATYPE(SensorData)
```

---

## C++ Integration: Exposing Object Types

Object types must inherit `QObject` and use `Q_OBJECT`. They are heap-allocated and
managed by the QML engine (unless you set `QML_UNCREATABLE` or manage the parent chain).

```cpp
// sensor.h
#pragma once
#include <QObject>
#include <QtQml/qqml.h>

class Sensor : public QObject {
    Q_OBJECT
    QML_ELEMENT          // Registers as "Sensor" in QML
    QML_UNCREATABLE("")  // Cannot be created from QML; only returned from C++

    Q_PROPERTY(int     id      READ id      CONSTANT)
    Q_PROPERTY(double  value   READ value   NOTIFY valueChanged)
    Q_PROPERTY(QString name    READ name    WRITE setName  NOTIFY nameChanged)
    Q_PROPERTY(bool    active  READ active  WRITE setActive NOTIFY activeChanged)

public:
    explicit Sensor(int id, QObject *parent = nullptr);

    int     id()     const { return m_id;     }
    double  value()  const { return m_value;  }
    QString name()   const { return m_name;   }
    bool    active() const { return m_active; }

    void setName(const QString &name);
    void setActive(bool active);

    // Invokable method — callable from QML
    Q_INVOKABLE void reset();

signals:
    void valueChanged();
    void nameChanged();
    void activeChanged();

public slots:
    void onNewReading(double v);

private:
    int     m_id     = -1;
    double  m_value  = 0.0;
    QString m_name;
    bool    m_active = false;
};
```

```cpp
// sensor.cpp
#include "sensor.h"

Sensor::Sensor(int id, QObject *parent)
    : QObject(parent), m_id(id) {}

void Sensor::setName(const QString &name) {
    if (m_name == name) return;
    m_name = name;
    emit nameChanged();
}

void Sensor::setActive(bool active) {
    if (m_active == active) return;
    m_active = active;
    emit activeChanged();
}

void Sensor::reset() {
    m_value = 0.0;
    emit valueChanged();
}

void Sensor::onNewReading(double v) {
    m_value = v;
    emit valueChanged();
}
```

```cpp
// sensorsmodel.h — exposes a list of Sensor objects to QML
#pragma once
#include <QObject>
#include <QList>
#include <QtQml/qqml.h>
#include "sensor.h"

class SensorsModel : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QList<Sensor*> sensors READ sensors NOTIFY sensorsChanged)

public:
    explicit SensorsModel(QObject *parent = nullptr);
    QList<Sensor*> sensors() const { return m_sensors; }

signals:
    void sensorsChanged();

private:
    QList<Sensor*> m_sensors;
};
```

```qml
// Using the object type in QML — reference semantics apply
import QtQuick
import MyApp

Window {
    id: root
    SensorsModel { id: model }

    ListView {
        model: model.sensors   // list of Sensor* — each element is a reference

        delegate: Row {
            required property Sensor modelData  // reference to Sensor object

            Text { text: modelData.name + ": " + modelData.value.toFixed(2) }

            Button {
                text: modelData.active ? "Deactivate" : "Activate"
                onClicked: modelData.active = !modelData.active  // mutates through reference
            }
        }
    }
}
```

---

## Property Binding and Change Notifications

### Value Types: Whole-Value Replacement Required

A QML engine property binding is re-evaluated whenever the **bound property emits its
`NOTIFY` signal**. For value types, the signal fires only when the **entire value is
replaced**. Mutating a sub-property on a copy triggers nothing.

```cpp
// C++ side: property with notify signal
class Display : public QObject {
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QRectF viewport READ viewport WRITE setViewport NOTIFY viewportChanged)

public:
    QRectF viewport() const { return m_viewport; }

    void setViewport(const QRectF &r) {
        if (m_viewport == r) return;  // Guard: only emit if value actually changed
        m_viewport = r;
        emit viewportChanged();       // Fires binding re-evaluation for whole rect
    }

    // Convenience: move only, still fires viewportChanged
    void setViewportOrigin(qreal x, qreal y) {
        QRectF r = m_viewport;
        r.setX(x); r.setY(y);
        setViewport(r);               // Goes through setter, fires signal
    }

signals:
    void viewportChanged();

private:
    QRectF m_viewport;
};
```

```qml
Display {
    id: disp

    // This binding updates whenever viewportChanged() fires
    Text {
        text: "W=" + disp.viewport.width.toFixed(0)
            + " H=" + disp.viewport.height.toFixed(0)
    }
}
```

### Object Types: Per-Property Signals

Object types emit individual `NOTIFY` signals per property. Bindings subscribe only to
the signals they actually depend on, making them more granular and efficient.

```cpp
// Each property has its own NOTIFY signal
class Camera : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(qreal zoom   READ zoom   WRITE setZoom   NOTIFY zoomChanged)
    Q_PROPERTY(qreal tilt   READ tilt   WRITE setTilt   NOTIFY tiltChanged)
    Q_PROPERTY(bool  active READ active WRITE setActive NOTIFY activeChanged)

    // ... (implementation omitted for brevity)

signals:
    void zoomChanged();
    void tiltChanged();
    void activeChanged();
};
```

```qml
// Bindings subscribe individually:
Camera {
    id: cam

    Text { text: "Zoom: " + cam.zoom }    // Only re-evaluates on zoomChanged
    Text { text: "Tilt: " + cam.tilt }    // Only re-evaluates on tiltChanged
}
```

---

## Common Pitfalls

### Pitfall 1: Mutating a Local Copy of a Value Type

```qml
// BUG: modifying a copy, original unchanged, no binding fires
Item {
    property rect area: Qt.rect(0, 0, 100, 100)

    function expandArea() {
        var copy = area         // copy by value
        copy.width += 50        // only modifies local copy
        // area is STILL Qt.rect(0, 0, 100, 100) — binding not fired!
    }

    // FIX: assign a new value back
    function expandAreaFixed() {
        area = Qt.rect(area.x, area.y, area.width + 50, area.height)
    }
}
```

### Pitfall 2: Comparing Value Types vs. Object Types

```qml
// Value types: equality by content
property color a: "red"
property color b: "red"
console.log(a === b)   // true — same content

// Object types: equality by identity (pointer)
Rectangle { id: r1 }
Rectangle { id: r2; width: r1.width; height: r1.height }
console.log(r1 === r2)   // false — different objects even with same property values
```

### Pitfall 3: Using var Instead of a Typed Property

```qml
// Untyped — loses value-type copy semantics, harder to optimize
property var position: Qt.point(0, 0)   // BAD for known-type data

// Typed — explicit copy semantics, better tooling support
property point position: Qt.point(0, 0) // GOOD
```

### Pitfall 4: Forgetting QML_STRUCTURED_VALUE in Qt 6.4+

Without `QML_STRUCTURED_VALUE`, a `Q_GADGET`-based type registered with `QML_VALUE_TYPE`
cannot have its sub-properties individually bound in QML. The entire value must be replaced
as a unit, and sub-property access is read-only from a binding perspective.

```cpp
// Without QML_STRUCTURED_VALUE — sub-property bindings don't update independently
struct Point2D {
    Q_GADGET
    QML_VALUE_TYPE(point2d)
    // No QML_STRUCTURED_VALUE — bindings on .x or .y won't work
    Q_PROPERTY(double x MEMBER x)
    Q_PROPERTY(double y MEMBER y)
public:
    double x = 0, y = 0;
};

// With QML_STRUCTURED_VALUE — full sub-property binding support
struct Point2D {
    Q_GADGET
    QML_VALUE_TYPE(point2d)
    QML_STRUCTURED_VALUE   // Qt 6.4+
    Q_PROPERTY(double x MEMBER x)
    Q_PROPERTY(double y MEMBER y)
public:
    double x = 0, y = 0;
    bool operator==(const Point2D &o) const { return x == o.x && y == o.y; }
};
```

---

## ASCII Reference Diagrams

### Diagram 1: Memory Layout — Value Type vs. Object Type

```
VALUE TYPE (e.g., QRectF, color, int)
======================================

  Parent Object (QObject on heap)
  +----------------------------------+
  |  QObject vtable ptr              |
  |  property signals / connections  |
  |  ...                             |
  |  +--------------------------+    |
  |  |  rect property (inline)  |    |
  |  |  x:  10.0                |    |
  |  |  y:  20.0                |    |
  |  |  w: 100.0                |    |
  |  |  h:  50.0                |    |
  |  +--------------------------+    |
  +----------------------------------+

  When you read the property:

  var copy = myObj.rect
             ┌──────────────────┐
             │ x:  10.0  (copy) │   <-- Independent copy on JS stack/heap
             │ y:  20.0  (copy) │       Changing copy.x does NOT affect myObj.rect
             │ w: 100.0  (copy) │
             │ h:  50.0  (copy) │
             └──────────────────┘


OBJECT TYPE (e.g., Rectangle, Camera, Sensor)
==============================================

  Parent Object                  Child QObject
  +-------------------+          +-------------------+
  |  ...              |          |  QObject vtable   |
  |  child: ptr ------+--------> |  width:  200      |
  |  ...              |          |  height: 100      |
  +-------------------+          |  color: "red"     |
                                 +-------------------+

  var ref = childRect
            ref
             |
             v
            +-------------------+
            |  SAME object      |   <-- Pointer to the SAME QObject
            |  width:  200      |       Changing ref.width DOES affect original
            |  height: 100      |
            +-------------------+
```

### Diagram 2: Copy vs. Reference — Assignment Behavior

```
VALUE TYPE ASSIGNMENT (copy)
=============================

  Before:                          After: myObj.color = Qt.rgba(1,0,0,1)

  myObj                            myObj
  +----------------+               +----------------+
  | color          |               | color          |
  |  r: 0.0        |               |  r: 1.0        |  <-- Entire value replaced
  |  g: 0.5        |    =====>     |  g: 0.0        |      colorChanged() fired
  |  b: 1.0        |               |  b: 0.0        |
  |  a: 1.0        |               |  a: 1.0        |
  +----------------+               +----------------+

  Local var copy = myObj.color
  +-----------+       +-----------+
  | myObj     |       | copy      |      Modifying copy.r
  | color.r=0 |       | color.r=0 |  =>  does NOT affect myObj.color
  |           |       |           |      does NOT fire colorChanged()
  +-----------+       +-----------+


OBJECT TYPE ASSIGNMENT (reference)
====================================

  myObj                 ref = myObj.sensor
  +-------------+            |
  | sensor: ptr +----------->+------------+
  +-------------+            | Sensor     |
                             | id:   42   |
                             | value: 3.14|
                             +------------+
                                  ^
                             ref.value = 9.99
                             Both myObj.sensor.value
                             AND ref.value are now 9.99
                             valueChanged() IS fired
```

### Diagram 3: Qt 6.4+ Structured Value Type Chain

```
  QML Property System
  ====================

  Without QML_STRUCTURED_VALUE:
  ┌────────────────────────────────────────────────────┐
  │  property point2d pos: ({x: 10, y: 20})            │
  │                                                    │
  │  Text { text: pos.x }   <-- reads x OK             │
  │  onPosChanged: ...       <-- fires when pos = new  │
  │                               whole value          │
  │                                                    │
  │  Binding: pos.x -> text  (NOT granular)            │
  │  Must replace whole pos to trigger anything        │
  └────────────────────────────────────────────────────┘

  With QML_STRUCTURED_VALUE (Qt 6.4+):
  ┌────────────────────────────────────────────────────┐
  │  property point2d pos: ({x: 10, y: 20})            │
  │                                                    │
  │  Text { text: pos.x }   <-- granular binding       │
  │  onPos.xChanged: ...    <-- fires when only x      │
  │  onPos.yChanged: ...        changes                │
  │                                                    │
  │  Sub-property assign:                              │
  │    pos.x = 99  =>  engine writes back full copy    │
  │                    but fires pos.xChanged only     │
  └────────────────────────────────────────────────────┘
```

### Diagram 4: Binding Re-evaluation Triggers

```
  VALUE TYPE PROPERTY
  ┌──────────────────────────────────────────────────────┐
  │                                                      │
  │  C++ setViewport(newRect) ──> emit viewportChanged() │
  │                                        │             │
  │                                        v             │
  │  ALL bindings on viewport fire:                      │
  │    - text: viewport.width              │             │
  │    - text: viewport.height             │             │
  │    - visible: viewport.x > 0           │             │
  │                       (all re-evaluate regardless)   │
  └──────────────────────────────────────────────────────┘

  OBJECT TYPE PROPERTIES
  ┌──────────────────────────────────────────────────────┐
  │                                                      │
  │  camera.zoom = 2.0 ──> emit zoomChanged()            │
  │                               │                      │
  │                               v                      │
  │  ONLY zoom bindings fire:                            │
  │    - text: camera.zoom ──> re-evaluates  ✓           │
  │    - text: camera.tilt ──> NOT re-evaluated ✗        │
  │                                                      │
  │  camera.tilt = 15 ──> emit tiltChanged()             │
  │    - text: camera.tilt ──> re-evaluates  ✓           │
  │    - text: camera.zoom ──> NOT re-evaluated ✗        │
  └──────────────────────────────────────────────────────┘
```

---

## Summary

QML's type system divides all types into two categories with fundamentally different semantics:

**Value types** (`int`, `real`, `color`, `size`, `rect`, `font`, `point`, and custom `Q_GADGET`
types) are stored and passed **by copy**. There is no shared identity between instances. The
entire value must be **replaced** to trigger property bindings and `NOTIFY` signals. Reading a
value-type property into a local variable gives you an independent copy — modifying it has no
effect on the original or its bindings. Qt 6.4's `QML_STRUCTURED_VALUE` macro extends this by
enabling granular sub-property bindings on custom gadgets, while preserving copy semantics.

**Object types** (anything that inherits `QObject`, such as `Rectangle`, `Item`, custom
`QML_ELEMENT` classes) are heap-allocated and accessed **by reference (pointer)**. Multiple
variables can refer to the same object. Each property has its own `NOTIFY` signal, so bindings
fire granularly — only those depending on the changed property re-evaluate. The QML engine
manages object lifetime through the parent-child hierarchy.

The most common bugs in this area stem from:
1. Mutating a local copy of a value type and expecting the original to change.
2. Using `var` instead of a typed property, losing copy-semantics clarity.
3. Forgetting `QML_STRUCTURED_VALUE` in Qt 6.4+ and wondering why sub-property bindings
   do not update.
4. Comparing object-type references with `===` expecting content equality (it gives identity).

Choosing the right type category is a design decision: value types are lightweight, cheap to
copy, and ideal for small data (coordinates, colors, counts); object types are appropriate
for entities with rich behavior, signals, children, or significant state that must be shared.

---

*Qt version references: Qt 5.15 (inline components), Qt 6.0 (QML_ELEMENT, QML_VALUE_TYPE),
Qt 6.4 (QML_STRUCTURED_VALUE for full sub-property binding support).*