# 04. Qt Property System (Q_PROPERTY)

**What's included:**

- **Core syntax** — every `Q_PROPERTY` attribute explained with the formal grammar
- **READ / WRITE / NOTIFY** — the classic triad with guarded setters and why the guard matters
- **RESET, CONSTANT, FINAL, DESIGNABLE, STORED** — each with a focused code snippet
- **Qt 6 BINDABLE** — `QProperty<T>`, `QBindable<T>`, `Q_OBJECT_BINDABLE_PROPERTY`, and reactive lambda bindings
- **QML integration** — both `qmlRegisterType()` (Qt 5/6) and the preferred `QML_ELEMENT` (Qt 6) compile-time registration, plus QML usage patterns
- **Dynamic properties** — `setProperty()` / `property()` for runtime metadata
- **QMetaObject introspection** — enumerating and generically writing properties at runtime
- **ASCII diagrams** — macro expansion, signal dispatch flow, Qt 6 binding graph, and the C++↔QML bridge
- **Complete worked example** — a `TemperatureSensor` class using all features, with Qt 5/6 conditional compilation
- **Summary table** — quick reference card for all attributes and rules

---

## Table of Contents

1. [Introduction](#introduction)
2. [The Q_PROPERTY Macro — Core Syntax](#the-q_property-macro--core-syntax)
3. [READ / WRITE / NOTIFY — The Classic Triad](#read--write--notify--the-classic-triad)
4. [RESET, STORED, DESIGNABLE, SCRIPTABLE, CONSTANT, FINAL](#reset-stored-designable-scriptable-constant-final)
5. [Qt 6: BINDABLE and Qt Property Bindings](#qt-6-bindable-and-qt-property-bindings)
6. [Exposing C++ Properties to QML](#exposing-c-properties-to-qml)
7. [Dynamic Properties](#dynamic-properties)
8. [Property Introspection via QMetaObject](#property-introspection-via-qmetaobject)
9. [ASCII Architecture Overview](#ascii-architecture-overview)
10. [Complete Worked Example](#complete-worked-example)
11. [Summary](#summary)

---

## Introduction

The **Qt Property System** is a meta-object mechanism that extends standard C++ with a
declarative way to expose object attributes — their readers, writers, change-notification
signals, and (in Qt 6) reactive bindings — to the Qt runtime, QML, Qt Designer, and
third-party tooling.

Properties sit on top of ordinary C++ member variables but are fully visible to:

- **Qt's introspection / reflection** (`QMetaObject`, `QMetaProperty`)
- **QML / JavaScript** engines — properties become first-class QML properties
- **Qt Designer** — DESIGNABLE properties appear in the property editor
- **Qt's animation and state-machine frameworks** — properties can be animated
- **Qt 6 binding engine** — BINDABLE properties participate in reactive data flow

The macro that declares a property is `Q_PROPERTY`, and it lives inside a `QObject`-derived
class alongside the `Q_OBJECT` macro.

---

## The Q_PROPERTY Macro — Core Syntax

```
Q_PROPERTY(type name
           READ    getter
           [WRITE  setter]
           [RESET  resetter]
           [NOTIFY signal]
           [BINDABLE bindableGetter]   // Qt 6 only
           [REVISION int]
           [DESIGNABLE bool]
           [SCRIPTABLE  bool]
           [STORED      bool]
           [CONSTANT]
           [FINAL]
           [REQUIRED])
```

Every `Q_PROPERTY` declaration **must** be placed inside the class body, before any
`Q_OBJECT` member functions. The `READ` accessor is the only mandatory attribute.

---

## READ / WRITE / NOTIFY — The Classic Triad

### Minimal read-only property

```cpp
// temperature.h
#pragma once
#include <QObject>

class Thermometer : public QObject
{
    Q_OBJECT

    // READ-only — no setter, no signal needed for simple cases
    Q_PROPERTY(double temperature READ temperature)

public:
    explicit Thermometer(QObject *parent = nullptr);
    double temperature() const { return m_temperature; }

private:
    double m_temperature = 0.0;
};
```

### Read-Write property with change notification

```cpp
// person.h
#pragma once
#include <QObject>
#include <QString>

class Person : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QString name
               READ  name
               WRITE setName
               NOTIFY nameChanged)

    Q_PROPERTY(int age
               READ  age
               WRITE setAge
               NOTIFY ageChanged)

public:
    explicit Person(QObject *parent = nullptr);

    QString name() const;
    int     age()  const;

public slots:
    void setName(const QString &name);
    void setAge(int age);

signals:
    void nameChanged(const QString &name);   // carries new value — best practice
    void ageChanged(int age);

private:
    QString m_name;
    int     m_age = 0;
};
```

```cpp
// person.cpp
#include "person.h"

Person::Person(QObject *parent) : QObject(parent) {}

QString Person::name() const { return m_name; }
int     Person::age()  const { return m_age;  }

void Person::setName(const QString &name)
{
    if (m_name == name)      // guard: avoid redundant signals
        return;
    m_name = name;
    emit nameChanged(m_name);
}

void Person::setAge(int age)
{
    if (m_age == age)
        return;
    m_age = age;
    emit ageChanged(m_age);
}
```

**Key rule — always guard the setter:**  
Emitting `nameChanged` even when the value has not changed causes infinite loops in
bindings, unnecessary QML re-evaluations, and wasted CPU cycles.

---

## RESET, STORED, DESIGNABLE, SCRIPTABLE, CONSTANT, FINAL

### RESET — restore to a default value

```cpp
class Widget : public QObject
{
    Q_OBJECT

    Q_PROPERTY(QColor backgroundColor
               READ  backgroundColor
               WRITE setBackgroundColor
               RESET resetBackgroundColor
               NOTIFY backgroundColorChanged)

public:
    QColor backgroundColor() const { return m_bgColor; }
    void   setBackgroundColor(const QColor &c);
    void   resetBackgroundColor();           // called by Q_PROPERTY machinery

signals:
    void backgroundColorChanged(const QColor &c);

private:
    QColor m_bgColor { Qt::white };          // default
};
```

```cpp
void Widget::setBackgroundColor(const QColor &c)
{
    if (m_bgColor == c) return;
    m_bgColor = c;
    emit backgroundColorChanged(m_bgColor);
}

void Widget::resetBackgroundColor()
{
    setBackgroundColor(Qt::white);           // delegates to setter — signal fires
}
```

### CONSTANT — immutable after construction

```cpp
class Device : public QObject
{
    Q_OBJECT

    // No WRITE, no NOTIFY; value is set once in the constructor
    Q_PROPERTY(QString serialNumber READ serialNumber CONSTANT)

public:
    explicit Device(const QString &serial, QObject *parent = nullptr)
        : QObject(parent), m_serial(serial) {}

    QString serialNumber() const { return m_serial; }

private:
    const QString m_serial;
};
```

### FINAL — cannot be overridden in subclasses

```cpp
Q_PROPERTY(bool enabled READ isEnabled WRITE setEnabled NOTIFY enabledChanged FINAL)
```

This lets the compiler and QML engine optimise property access since no override is
possible.

### DESIGNABLE and STORED

```cpp
Q_PROPERTY(QString toolTip
           READ  toolTip
           WRITE setToolTip
           DESIGNABLE true    // show in Qt Designer property editor (default: true)
           STORED     true)   // include when serialising (default: true)
```

Set `DESIGNABLE false` for internal/runtime properties that should not appear in Qt
Designer. Set `STORED false` for derived/computed properties that need not be persisted.

---

## Qt 6: BINDABLE and Qt Property Bindings

Qt 6 introduced a **reactive binding engine** built on `QProperty<T>` and
`QBindable<T>`. When a property is declared `BINDABLE`, any change to a dependency
automatically propagates to every binding that reads it — without explicit signal/slot
wiring.

### QProperty<T> — the storage type

```cpp
// sensor.h  (Qt 6)
#pragma once
#include <QObject>
#include <QProperty>

class Sensor : public QObject
{
    Q_OBJECT

    // Classic Qt 5-style accessors kept for binary compatibility
    Q_PROPERTY(double value
               READ     value
               WRITE    setValue
               NOTIFY   valueChanged
               BINDABLE bindableValue)   // <-- Qt 6 addition

public:
    explicit Sensor(QObject *parent = nullptr);

    double value() const        { return m_value.value(); }
    void   setValue(double v)   { m_value.setValue(v);    }

    // Returns a QBindable<T> handle — the public binding API
    QBindable<double> bindableValue() { return &m_value; }

signals:
    void valueChanged(double value);   // emitted automatically by QProperty

private:
    // QProperty handles storage + notification + binding tracking
    Q_OBJECT_BINDABLE_PROPERTY(Sensor, double, m_value, &Sensor::valueChanged)
};
```

The macro `Q_OBJECT_BINDABLE_PROPERTY` wires the `QProperty<double>` to the signal
automatically. When `m_value` changes the signal fires — no manual emit required.

### Creating a reactive binding

```cpp
#include "sensor.h"
#include <QDebug>

int main()
{
    Sensor raw;
    raw.setValue(100.0);

    // A separate "calibrated" property — always = raw.value * 0.95
    QProperty<double> calibrated;

    calibrated.setBinding([&raw]() {
        return raw.bindableValue().value() * 0.95;
    });

    qDebug() << calibrated.value();   // 95.0

    raw.setValue(200.0);
    qDebug() << calibrated.value();   // 190.0  — updated automatically, no signal wiring
}
```

### QBindable<T> — the consumer-side API

```cpp
// Display class that binds to any QBindable<double>
class Display : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double displayValue
               READ     displayValue
               BINDABLE bindableDisplayValue)

public:
    QBindable<double> bindableDisplayValue() { return &m_display; }
    double displayValue() const { return m_display.value(); }

    // Bind this display to an external source
    void bindTo(QBindable<double> source)
    {
        m_display.setBinding(source.makeBinding());
    }

private:
    Q_OBJECT_BINDABLE_PROPERTY(Display, double, m_display)
};
```

### Binding with QObjectBindableProperty for member-variable initialisation

```cpp
class Rectangle : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double area READ area BINDABLE bindableArea)
    Q_PROPERTY(double width  READ width  WRITE setWidth  BINDABLE bindableWidth)
    Q_PROPERTY(double height READ height WRITE setHeight BINDABLE bindableHeight)

public:
    double width()  const { return m_width.value();  }
    double height() const { return m_height.value(); }
    double area()   const { return m_area.value();   }

    void setWidth (double w) { m_width.setValue(w);  }
    void setHeight(double h) { m_height.setValue(h); }

    QBindable<double> bindableWidth()  { return &m_width;  }
    QBindable<double> bindableHeight() { return &m_height; }
    QBindable<double> bindableArea()   { return &m_area;   }

private:
    Q_OBJECT_BINDABLE_PROPERTY(Rectangle, double, m_width)
    Q_OBJECT_BINDABLE_PROPERTY(Rectangle, double, m_height)

    // Derived property — automatically recomputed when width or height changes
    Q_OBJECT_BINDABLE_PROPERTY_WITH_ARGS(Rectangle, double, m_area, 0.0)

    void setupBindings()
    {
        m_area.setBinding([this]() {
            return m_width.value() * m_height.value();
        });
    }
};
```

---

## Exposing C++ Properties to QML

Any `Q_PROPERTY` on a `QObject`-derived class that is registered with the QML engine
becomes a first-class QML property: readable, writable (if WRITE is present), and
bindable via QML's `:=` or JavaScript assignment.

### Step 1 — Register the type

**Qt 5 / Qt 6 — qmlRegisterType (runtime registration)**

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QtQml>
#include "person.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // uri, major, minor, QML type name
    qmlRegisterType<Person>("com.example", 1, 0, "Person");

    QQmlApplicationEngine engine;
    engine.load(QUrl("qrc:/main.qml"));
    return app.exec();
}
```

**Qt 6 — QML_ELEMENT (compile-time registration — preferred)**

```cpp
// person.h  (Qt 6 preferred style)
#pragma once
#include <QObject>
#include <QString>
#include <QtQml/qqml.h>

class Person : public QObject
{
    Q_OBJECT
    QML_ELEMENT                     // registers as "Person" in the module URI

    Q_PROPERTY(QString name
               READ  name
               WRITE setName
               NOTIFY nameChanged)

    Q_PROPERTY(int age
               READ  age
               WRITE setAge
               NOTIFY ageChanged)
    // ... rest unchanged
};
```

And in `CMakeLists.txt`:

```cmake
qt_add_qml_module(myapp
    URI com.example
    VERSION 1.0
    SOURCES person.h person.cpp
    QML_FILES main.qml
)
```

### Step 2 — Use the property in QML

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import com.example 1.0

ApplicationWindow {
    visible: true
    width: 400; height: 200
    title: "Qt Property System Demo"

    Person {
        id: myPerson
        name: "Ada Lovelace"
        age: 36

        onNameChanged: console.log("Name changed to:", name)
        onAgeChanged:  console.log("Age changed to:",  age)
    }

    Column {
        anchors.centerIn: parent
        spacing: 10

        Text {
            // Property binding — updates automatically when myPerson.name changes
            text: "Name: " + myPerson.name
        }

        Text {
            text: "Age: " + myPerson.age
        }

        Button {
            text: "Birthday!"
            onClicked: myPerson.age += 1
        }
    }
}
```

### BINDABLE properties in QML

Declaring a property `BINDABLE` enables QML's `Qt.binding()` and the `:=` syntax to
use the C++ binding engine directly, bypassing signal-slot overhead:

```qml
Rectangle {
    id: box
    width: 200

    // ":=" uses the BINDABLE binding engine — more efficient than JS binding
    height: width * 0.75
}
```

On the C++ side this corresponds to the `BINDABLE bindableHeight` accessor described
above.

### Readonly and CONSTANT properties in QML

```cpp
Q_PROPERTY(QString deviceId READ deviceId CONSTANT)
```

```qml
Text {
    text: "Device: " + sensor.deviceId   // read once; QML knows it never changes
}
```

### Q_INVOKABLE alongside properties

To expose a method (not a property) to QML, use `Q_INVOKABLE`:

```cpp
Q_INVOKABLE void resetAllSensors();
```

This is complementary to `Q_PROPERTY` — together they form the full C++/QML API.

---

## Dynamic Properties

Qt allows attaching ad-hoc properties to any `QObject` at runtime without `Q_PROPERTY`:

```cpp
QObject obj;

// Set a dynamic property
obj.setProperty("customTag", QVariant("experimental"));
obj.setProperty("priority",  QVariant(42));

// Read it back
QVariant tag = obj.property("customTag");
qDebug() << tag.toString();   // "experimental"

// Iterate all dynamic properties
const QList<QByteArray> dynProps = obj.dynamicPropertyNames();
for (const QByteArray &name : dynProps) {
    qDebug() << name << "=" << obj.property(name.constData());
}
```

Dynamic properties are useful for:

- Tagging objects in stylesheet selectors (`QSS` uses `[customTag="experimental"]`)
- Storing per-object metadata in generic frameworks
- Passing data through object trees without subclassing

They do **not** generate `NOTIFY` signals. If you need notifications, use `Q_PROPERTY`.

---

## Property Introspection via QMetaObject

`QMetaObject` lets you enumerate and manipulate properties at runtime — the foundation
for serialisation, UI generation, and scripting bridges.

```cpp
#include <QMetaObject>
#include <QMetaProperty>
#include <QDebug>
#include "person.h"

void inspectProperties(QObject *obj)
{
    const QMetaObject *meta = obj->metaObject();

    qDebug() << "Class:" << meta->className();
    qDebug() << "Property count:" << meta->propertyCount();

    // propertyOffset() skips QObject's own properties (objectName)
    for (int i = meta->propertyOffset(); i < meta->propertyCount(); ++i)
    {
        QMetaProperty prop = meta->property(i);

        qDebug() << "  Property:" << prop.name()
                 << "  type:"     << prop.typeName()
                 << "  readable:" << prop.isReadable()
                 << "  writable:" << prop.isWritable()
                 << "  has notify signal:" << prop.hasNotifySignal()
                 << "  value:"    << prop.read(obj);
    }
}

// Usage:
Person p;
p.setName("Grace Hopper");
p.setAge(85);
inspectProperties(&p);
```

### Using QMetaProperty::write for generic UI binding

```cpp
void applySettings(QObject *target, const QVariantMap &settings)
{
    const QMetaObject *meta = target->metaObject();

    for (auto it = settings.constBegin(); it != settings.constEnd(); ++it)
    {
        int idx = meta->indexOfProperty(it.key().toUtf8().constData());
        if (idx < 0) continue;

        QMetaProperty prop = meta->property(idx);
        if (prop.isWritable())
            prop.write(target, it.value());
    }
}
```

---

## ASCII Architecture Overview

### Q_PROPERTY macro expansion (conceptual)

```
  ┌─────────────────────────────────────────────────────────────────────┐
  │  class Person : public QObject                                      │
  │  {                                                                  │
  │    Q_OBJECT  ──────────────────┐                                    │
  │                                │ generates moc_person.cpp           │
  │    Q_PROPERTY(QString name     │                                    │
  │               READ  name       │                                    │
  │               WRITE setName    │                                    │
  │               NOTIFY nameChanged) ──┐                               │
  │                                     │                               │
  │    QString name() const;            │  registered in QMetaObject    │
  │    void setName(const QString&);    │  property table               │
  │  signals:                           │                               │
  │    void nameChanged(const QString&);│                               │
  │  private:                           │                               │
  │    QString m_name;                  │                               │
  │  };                            ─────┘                               │
  └─────────────────────────────────────────────────────────────────────┘

  QMetaObject property table (generated by moc)
  ┌───────────┬─────────┬──────────┬────────────┬──────────────────────┐
  │  Index    │  Name   │  Type    │  Flags     │  Notify Signal Index │
  ├───────────┼─────────┼──────────┼────────────┼──────────────────────┤
  │  0        │ objectName│ QString│ R/W        │  (none)              │
  │  1        │ name    │ QString  │ R/W/Notify │  0 (nameChanged)     │
  │  2        │ age     │ int      │ R/W/Notify │  1 (ageChanged)      │
  └───────────┴─────────┴──────────┴────────────┴──────────────────────┘
```

### Signal-slot notification flow

```
  C++ code                  Qt runtime                  QML / bindings
  ────────                  ──────────                  ──────────────
  setName("Ada")
      │
      ├─ guard: m_name != "Ada"?
      │      YES ──►  m_name = "Ada"
      │               emit nameChanged("Ada")
      │                    │
      │                    ▼
      │            QMetaObject dispatch
      │            ┌────────────────────┐
      │            │  connected slots   │
      │            │  ┌──────────────┐  │
      │            │  │ C++ slot     │──┼──► void MyClass::onNameChanged(...)
      │            │  └──────────────┘  │
      │            │  ┌──────────────┐  │
      │            │  │ QML engine   │──┼──► Text { text: person.name }
      │            │  └──────────────┘  │        re-evaluates binding
      │            │  ┌──────────────┐  │
      │            │  │ QProperty    │──┼──► dependent QProperty<T> re-runs
      │            │  │ binding      │  │        its lambda
      │            │  └──────────────┘  │
      │            └────────────────────┘
      │      NO ──► return (no signal, no re-evaluation)
```

### Qt 6 reactive binding graph

```
  ┌──────────────────────────────────────────────────────────────────┐
  │                   Qt 6 Binding Engine                            │
  │                                                                  │
  │   QProperty<double> width   QProperty<double> height             │
  │          │                         │                             │
  │          └──────────┬──────────────┘                             │
  │                     │   dependency tracking                      │
  │                     ▼                                            │
  │             binding lambda:                                      │
  │             [this]() { return width * height; }                  │
  │                     │                                            │
  │                     ▼                                            │
  │          QProperty<double> area   ──► QML binding                │
  │                                       Text { text: rect.area }   │
  │                                                                  │
  │  When width or height changes:                                   │
  │  1. Binding engine marks area as dirty                           │
  │  2. area re-evaluates lambda on next read                        │
  │  3. QML Text updates automatically                               │
  └──────────────────────────────────────────────────────────────────┘
```

### C++ ↔ QML property bridge

```
  ┌─────────────────────────┐          ┌──────────────────────────────┐
  │      C++ Side           │          │         QML Side             │
  │                         │          │                              │
  │  class Sensor           │          │  Sensor {                    │
  │  {                      │          │      id: s                   │
  │    Q_OBJECT             │          │      value: 0.0              │
  │    QML_ELEMENT          │◄────────►│                              │
  │                         │  moc +   │      onValueChanged: {       │
  │    Q_PROPERTY(double    │  QML     │          label.text = value  │
  │      value              │  engine  │      }                       │
  │      READ  value        │          │  }                           │
  │      WRITE setValue     │          │                              │
  │      NOTIFY valueChanged│          │  Text {                      │
  │      BINDABLE           │          │      id: label               │
  │        bindableValue)   │          │      text: s.value           │
  │                         │          │  }                           │
  │   // C++ can also call: │          │                              │
  │   // sensor->setValue() │          │  // QML can also write:      │
  │   // and QML updates    │          │  // s.value = 99.5           │
  │  };                     │          │                              │
  └─────────────────────────┘          └──────────────────────────────┘
```

---

## Complete Worked Example

This example ties together all features: `READ/WRITE/NOTIFY`, `RESET`, `CONSTANT`,
`BINDABLE` (Qt 6), QML exposure, and introspection.

### temperature_sensor.h

```cpp
#pragma once
#include <QObject>
#include <QString>
#include <QtQml/qqml.h>

#ifdef QT_VERSION_MAJOR
#  if QT_VERSION_MAJOR >= 6
#    include <QProperty>
#    define HAS_BINDABLE 1
#  endif
#endif

class TemperatureSensor : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // --- Identity (immutable after construction) ---
    Q_PROPERTY(QString sensorId
               READ  sensorId
               CONSTANT)

    // --- Primary measurement ---
#ifdef HAS_BINDABLE
    Q_PROPERTY(double temperature
               READ     temperature
               WRITE    setTemperature
               RESET    resetTemperature
               NOTIFY   temperatureChanged
               BINDABLE bindableTemperature)

    Q_PROPERTY(QString unit
               READ     unit
               WRITE    setUnit
               NOTIFY   unitChanged
               BINDABLE bindableUnit)

    // Derived: always Fahrenheit equivalent — no explicit WRITE
    Q_PROPERTY(double fahrenheit
               READ     fahrenheit
               NOTIFY   fahrenheitChanged
               BINDABLE bindableFahrenheit)
#else
    Q_PROPERTY(double  temperature
               READ  temperature
               WRITE setTemperature
               RESET resetTemperature
               NOTIFY temperatureChanged)

    Q_PROPERTY(QString unit
               READ  unit
               WRITE setUnit
               NOTIFY unitChanged)

    Q_PROPERTY(double fahrenheit
               READ   fahrenheit
               NOTIFY fahrenheitChanged)
#endif

    // --- Status ---
    Q_PROPERTY(bool online
               READ  isOnline
               WRITE setOnline
               NOTIFY onlineChanged
               DESIGNABLE false)   // internal — hide from Qt Designer

public:
    explicit TemperatureSensor(const QString &id,
                               QObject *parent = nullptr);

    // Accessors
    QString sensorId()    const;
    double  temperature() const;
    QString unit()        const;
    double  fahrenheit()  const;
    bool    isOnline()    const;

    // Mutators
    void setTemperature(double celsius);
    void resetTemperature();
    void setUnit(const QString &unit);
    void setOnline(bool online);

#ifdef HAS_BINDABLE
    QBindable<double>  bindableTemperature() { return &m_temperature; }
    QBindable<QString> bindableUnit()        { return &m_unit;        }
    QBindable<double>  bindableFahrenheit()  { return &m_fahrenheit;  }
#endif

signals:
    void temperatureChanged(double temperature);
    void fahrenheitChanged(double fahrenheit);
    void unitChanged(const QString &unit);
    void onlineChanged(bool online);

private:
    const QString m_id;

#ifdef HAS_BINDABLE
    Q_OBJECT_BINDABLE_PROPERTY(TemperatureSensor, double,
                               m_temperature, &TemperatureSensor::temperatureChanged)
    Q_OBJECT_BINDABLE_PROPERTY(TemperatureSensor, QString,
                               m_unit, &TemperatureSensor::unitChanged)
    Q_OBJECT_BINDABLE_PROPERTY(TemperatureSensor, double,
                               m_fahrenheit, &TemperatureSensor::fahrenheitChanged)
#else
    double  m_temperature = 0.0;
    QString m_unit        = "°C";
    double  m_fahrenheit  = 32.0;
#endif

    bool m_online = false;

    static constexpr double DEFAULT_TEMP = 20.0;

    void setupBindings();   // Qt 6 only
};
```

### temperature_sensor.cpp

```cpp
#include "temperature_sensor.h"

TemperatureSensor::TemperatureSensor(const QString &id, QObject *parent)
    : QObject(parent), m_id(id)
{
#ifdef HAS_BINDABLE
    setupBindings();
#endif
    // Set defaults through setters so signals fire on first assignment
    setTemperature(DEFAULT_TEMP);
    setUnit("°C");
}

QString TemperatureSensor::sensorId()    const { return m_id;           }
bool    TemperatureSensor::isOnline()    const { return m_online;       }

#ifdef HAS_BINDABLE

double  TemperatureSensor::temperature() const { return m_temperature.value(); }
QString TemperatureSensor::unit()        const { return m_unit.value();        }
double  TemperatureSensor::fahrenheit()  const { return m_fahrenheit.value();  }

void TemperatureSensor::setupBindings()
{
    // fahrenheit is DERIVED — recomputed whenever m_temperature changes
    m_fahrenheit.setBinding([this]() -> double {
        return m_temperature.value() * 9.0 / 5.0 + 32.0;
    });
}

void TemperatureSensor::setTemperature(double celsius)
{
    m_temperature.setValue(celsius);   // Q_OBJECT_BINDABLE_PROPERTY emits signal
}

void TemperatureSensor::setUnit(const QString &unit)
{
    m_unit.setValue(unit);
}

#else  // Qt 5

double  TemperatureSensor::temperature() const { return m_temperature; }
QString TemperatureSensor::unit()        const { return m_unit;        }
double  TemperatureSensor::fahrenheit()  const { return m_fahrenheit;  }

void TemperatureSensor::setTemperature(double celsius)
{
    if (qFuzzyCompare(m_temperature, celsius)) return;
    m_temperature = celsius;
    m_fahrenheit  = celsius * 9.0 / 5.0 + 32.0;
    emit temperatureChanged(m_temperature);
    emit fahrenheitChanged(m_fahrenheit);
}

void TemperatureSensor::setUnit(const QString &unit)
{
    if (m_unit == unit) return;
    m_unit = unit;
    emit unitChanged(m_unit);
}

#endif

void TemperatureSensor::resetTemperature()
{
    setTemperature(DEFAULT_TEMP);
}

void TemperatureSensor::setOnline(bool online)
{
    if (m_online == online) return;
    m_online = online;
    emit onlineChanged(m_online);
}
```

### main.cpp — instantiation, introspection, and binding

```cpp
#include <QCoreApplication>
#include <QDebug>
#include <QMetaProperty>
#include "temperature_sensor.h"

void printProperties(QObject *obj)
{
    const QMetaObject *meta = obj->metaObject();
    qDebug() << "\n==" << meta->className() << "properties ==";

    for (int i = 0; i < meta->propertyCount(); ++i) {
        QMetaProperty p = meta->property(i);
        qDebug().nospace()
            << "  [" << i << "] " << p.typeName() << " " << p.name()
            << "  R=" << p.isReadable()
            << "  W=" << p.isWritable()
            << "  N=" << p.hasNotifySignal()
            << "  val=" << p.read(obj);
    }
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    TemperatureSensor sensor("SENSOR-001");
    printProperties(&sensor);

    // Change via setter
    sensor.setTemperature(100.0);
    qDebug() << "\nAfter setTemperature(100.0):";
    qDebug() << "  temperature =" << sensor.temperature();
    qDebug() << "  fahrenheit  =" << sensor.fahrenheit();   // 212.0

    // Change via QMetaObject::property (generic / reflection path)
    int idx = sensor.metaObject()->indexOfProperty("temperature");
    sensor.metaObject()->property(idx).write(&sensor, QVariant(37.0));
    qDebug() << "\nAfter generic write(37.0):";
    qDebug() << "  temperature =" << sensor.temperature();
    qDebug() << "  fahrenheit  =" << sensor.fahrenheit();   // 98.6

    // RESET
    sensor.resetTemperature();
    qDebug() << "\nAfter reset:";
    qDebug() << "  temperature =" << sensor.temperature();  // 20.0

    return 0;
}
```

### sensor.qml — QML consumer

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import com.example 1.0

ApplicationWindow {
    visible: true
    width: 360; height: 260
    title: "Temperature Sensor"

    TemperatureSensor {
        id: sensor
        // sensorId is CONSTANT — assigned in constructor; read-only from QML

        onTemperatureChanged: (temp) =>
            console.log("C++ property changed:", temp, "°C →", fahrenheit, "°F")
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 20
        spacing: 12

        Label { text: "Sensor: " + sensor.sensorId; font.bold: true }

        // Automatic binding — updates whenever temperature changes in C++
        Label { text: "Temperature: " + sensor.temperature.toFixed(1) + " °C" }
        Label { text: "Fahrenheit:  " + sensor.fahrenheit.toFixed(1)  + " °F" }

        RowLayout {
            Slider {
                from: -40; to: 150; value: sensor.temperature
                onValueChanged: sensor.temperature = value
            }
        }

        Button {
            text: "Reset to default"
            onClicked: sensor.resetTemperature()
        }
    }
}
```

---

## Summary

```
  ┌───────────────────────────────────────────────────────────────────────┐
  │                  Qt Property System — Quick Reference                 │
  ├─────────────────┬─────────────────────────────────────────────────────┤
  │ Attribute       │ Purpose                                             │
  ├─────────────────┼─────────────────────────────────────────────────────┤
  │ READ            │ Getter function (mandatory)                         │
  │ WRITE           │ Setter function — makes property writable           │
  │ NOTIFY          │ Signal emitted when value changes                   │
  │ RESET           │ Restores property to default                        │
  │ BINDABLE        │ Qt 6: exposes QBindable<T> for reactive bindings    │
  │ CONSTANT        │ No WRITE/NOTIFY; immutable after construction       │
  │ FINAL           │ Cannot be overridden in derived classes             │
  │ DESIGNABLE      │ Visibility in Qt Designer (default: true)           │
  │ STORED          │ Include in serialisation (default: true)            │
  │ REQUIRED        │ Must be set before object is usable                 │
  ├─────────────────┼─────────────────────────────────────────────────────┤
  │ Qt 6 Types      │ Purpose                                             │
  ├─────────────────┼─────────────────────────────────────────────────────┤
  │ QProperty<T>    │ Storage + lazy re-evaluation + binding tracking     │
  │ QBindable<T>    │ Public handle to a QProperty (safe to pass around)  │
  │ Q_OBJECT_       │ Wires QProperty to a NOTIFY signal automatically    │
  │  BINDABLE_      │                                                     │
  │  PROPERTY(...)  │                                                     │
  ├─────────────────┼─────────────────────────────────────────────────────┤
  │ QML Integration │ How-to                                              │
  ├─────────────────┼─────────────────────────────────────────────────────┤
  │ Expose type     │ QML_ELEMENT (Qt 6) or qmlRegisterType() (Qt 5/6)    │
  │ Read property   │ object.propertyName  (automatic binding in QML)     │
  │ Write property  │ object.propertyName = value                         │
  │ React to change │ onPropertyNameChanged: { ... }                      │
  │ BINDABLE in QML │ := binding syntax + Qt.binding()                    │
  ├─────────────────┼─────────────────────────────────────────────────────┤
  │ Key Rules       │                                                     │
  ├─────────────────┼─────────────────────────────────────────────────────┤
  │  1. Always guard setters with "if (m_x == x) return;"                 │
  │  2. NOTIFY signal should carry the new value as a parameter           │
  │  3. Q_OBJECT macro must appear in every QObject subclass              │
  │  4. moc must process the header (auto-handled by CMake/qmake)         │
  │  5. Qt 6 QProperty: use Q_OBJECT_BINDABLE_PROPERTY, not raw QProperty │
  │  6. CONSTANT implies no WRITE and no NOTIFY                           │
  │  7. Dynamic properties (setProperty) do not emit NOTIFY signals       │
  └───────────────────────────────────────────────────────────────────────┘
```

The Qt Property System is the backbone of Qt's object model. By declaring properties
with `Q_PROPERTY` you get automatic QML integration, Qt Designer support, animation
framework compatibility, and — in Qt 6 — a zero-boilerplate reactive binding engine
that eliminates entire categories of manual signal wiring. The consistent getter-guard-
emit pattern keeps UIs responsive and avoids infinite feedback loops, while
`QMetaObject` introspection makes it possible to build generic serialisers, UI
generators, and scripting bridges without knowing the concrete class at compile time.