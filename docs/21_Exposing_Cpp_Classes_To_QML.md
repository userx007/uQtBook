# 21. Exposing C++ Classes to QML (`QML_ELEMENT`)

- **Architecture diagram** — how the C++/QML bridge layers together at compile, link, and runtime
- **Old vs. New approach** — `qmlRegisterType()` vs. the macro workflow, with a clear explanation of why the old way is discouraged
- **`QML_ELEMENT`** — basic registration with a `Counter` class, plus a diagram of what moc generates internally
- **`QML_NAMED_ELEMENT`** — name mapping diagram and use cases for decoupling C++ naming from QML naming
- **`QML_UNCREATABLE`** — both use cases (enum namespaces and abstract bases), with a comparison table
- **`qt_add_qml_module`** — all key parameters, generated build artefacts, and a multi-module project layout
- **Properties, signals, invokables** — `Q_PROPERTY` flags (`FINAL`, `REQUIRED`, `CONSTANT`), binding flow diagram
- **Enums** — `Q_ENUM` registration and access path diagram
- **Singletons** — `QML_SINGLETON` with factory function, lifecycle diagram
- **Complete working example** — a full task manager app with all concepts combined
- **Common pitfalls** — 6 concrete before/after anti-patterns
- **Summary** — quick reference tables and the full 3-step workflow recap


> **Qt Topic Series — Chapter 21**
> Covers: `QML_ELEMENT`, `QML_NAMED_ELEMENT`, `QML_UNCREATABLE`, and the CMake
> `qt_add_qml_module` workflow to register types without `qmlRegisterType()`.

---

## Table of Contents

1. [Overview](#overview)
2. [Architecture: C++ ↔ QML Bridge](#architecture)
3. [The Old Way vs. The New Way](#old-vs-new)
4. [QML_ELEMENT — Basic Type Registration](#qml_element)
5. [QML_NAMED_ELEMENT — Custom QML Type Name](#qml_named_element)
6. [QML_UNCREATABLE — Non-Instantiable Types](#qml_uncreatable)
7. [CMake: qt_add_qml_module](#cmake-workflow)
8. [Properties, Signals, and Invokables](#properties-signals-invokables)
9. [Enums in QML](#enums-in-qml)
10. [Singleton Types](#singleton-types)
11. [Complete Working Example](#complete-example)
12. [Common Pitfalls](#common-pitfalls)
13. [Summary](#summary)

---

## 1. Overview <a name="overview"></a>

Qt's QML engine is written in C++ but designed to be extended from C++. The primary
mechanism for making your C++ classes available inside QML files is **type registration**.

Since Qt 5.15 / Qt 6, the **declarative macro approach** replaces the older
`qmlRegisterType<T>()` calls. A single macro placed directly in your class header,
combined with a CMake function, is all you need.

```
  C++ World                          QML World
  ──────────────────────────────     ─────────────────────────────
  class Counter : public QObject     import MyApp.Controls 1.0
  {                                  
      Q_OBJECT                       Counter {
      QML_ELEMENT                        id: myCounter
      Q_PROPERTY(int value ...)          value: 0
  };                                 }
```

---

## 2. Architecture: C++ ↔ QML Bridge <a name="architecture"></a>

```
  ┌──────────────────────────────────────────────────────────────┐
  │                     QML Engine (C++)                         │
  │                                                              │
  │  ┌────────────────────┐    ┌──────────────────────────────┐  │
  │  │   QML Type System  │    │    QML Component Cache       │  │
  │  │  (type registry)   │◄───│    (.qmlc files)             │  │
  │  └────────┬───────────┘    └──────────────────────────────┘  │
  │           │                                                   │
  │           │  resolves types at load time                      │
  │           ▼                                                   │
  │  ┌────────────────────────────────────────────────────────┐  │
  │  │              QQmlEngine Module Imports                  │  │
  │  │  import MyApp.Controls 1.0  →  URI "MyApp.Controls"    │  │
  │  └────────────────────────────────────────────────────────┘  │
  └──────────────────────────────────────────────────────────────┘
           ▲                          ▲
           │  qt_add_qml_module()     │  QML_ELEMENT / QML_NAMED_ELEMENT
           │                          │
  ┌────────┴───────────┐    ┌─────────┴──────────────┐
  │   CMakeLists.txt   │    │  C++ Header (.h)        │
  │                    │    │                         │
  │  qt_add_qml_module │    │  class Foo              │
  │  ( TARGET myapp    │    │    : public QObject {   │
  │    URI "MyApp..."  │    │    Q_OBJECT             │
  │    SOURCES ...     │    │    QML_ELEMENT          │
  │  )                 │    │  };                     │
  └────────────────────┘    └─────────────────────────┘
```

The bridge works in three layers:

- **Compile time**: CMake's `qt_add_qml_module()` generates a `.cpp` registration
  file (`<target>_qmltyperegistrations.cpp`) and a `qmldir` resource.
- **Link time**: The generated registration file is compiled into your binary.
- **Runtime**: The QML engine reads the `qmldir`, finds the registered C++ types,
  and instantiates them on demand.

---

## 3. The Old Way vs. The New Way <a name="old-vs-new"></a>

### Old Way (Qt 5, still valid but discouraged)

```cpp
// main.cpp — scattered registrations
#include <QQmlEngine>
#include "counter.h"
#include "colormodel.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);

    // Must call this BEFORE engine creation
    qmlRegisterType<Counter>("MyApp.Controls", 1, 0, "Counter");
    qmlRegisterType<ColorModel>("MyApp.Models", 1, 0, "ColorModel");
    qmlRegisterUncreatableType<Status>(
        "MyApp.Controls", 1, 0, "Status",
        "Status is an enum holder, not creatable"
    );

    QQmlEngine engine;
    // ...
}
```

**Problems with this approach:**
- Registration code is far from the class definition.
- No compile-time validation.
- No `qmldir` generation — tooling (Qt Creator, `qmlls`) cannot introspect types.
- Verbose and error-prone (typos in string URI go undetected).

### New Way (Qt 5.15+ / Qt 6 — recommended)

```cpp
// counter.h — registration lives with the class
#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>

class Counter : public QObject {
    Q_OBJECT
    QML_ELEMENT   // ← That's it. No main.cpp changes needed.
    Q_PROPERTY(int value READ value WRITE setValue NOTIFY valueChanged)

public:
    explicit Counter(QObject *parent = nullptr);
    int value() const;

public slots:
    void setValue(int v);
    void increment();

signals:
    void valueChanged();

private:
    int m_value = 0;
};
```

```cmake
# CMakeLists.txt
qt_add_qml_module(myapp
    URI "MyApp.Controls"
    VERSION 1.0
    SOURCES
        counter.h counter.cpp
    QML_FILES
        Main.qml
)
```

---

## 4. `QML_ELEMENT` — Basic Type Registration <a name="qml_element"></a>

`QML_ELEMENT` registers the C++ class under **its own C++ class name** as the QML
type name.

### Header

```cpp
// counter.h
#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>

class Counter : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(int value READ value WRITE setValue NOTIFY valueChanged FINAL)

public:
    explicit Counter(QObject *parent = nullptr);

    int value() const { return m_value; }
    void setValue(int v);

public slots:
    Q_INVOKABLE void increment(int step = 1);
    Q_INVOKABLE void reset();

signals:
    void valueChanged();

private:
    int m_value = 0;
};
```

### Implementation

```cpp
// counter.cpp
#include "counter.h"

Counter::Counter(QObject *parent) : QObject(parent) {}

void Counter::setValue(int v) {
    if (m_value == v) return;
    m_value = v;
    emit valueChanged();
}

void Counter::increment(int step) {
    setValue(m_value + step);
}

void Counter::reset() {
    setValue(0);
}
```

### QML Usage

```qml
// Main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import MyApp.Controls 1.0   // ← URI from qt_add_qml_module

ApplicationWindow {
    visible: true
    width: 300; height: 200

    Counter {
        id: myCounter
        value: 0
        onValueChanged: console.log("New value:", value)
    }

    Column {
        anchors.centerIn: parent
        spacing: 10

        Text { text: "Count: " + myCounter.value; font.pixelSize: 24 }

        Button {
            text: "Increment"
            onClicked: myCounter.increment()
        }
        Button {
            text: "Increment by 5"
            onClicked: myCounter.increment(5)
        }
        Button {
            text: "Reset"
            onClicked: myCounter.reset()
        }
    }
}
```

### What `QML_ELEMENT` Does Internally

```
  Compile-time (moc processing):
  ┌─────────────────────────────────────────────┐
  │  QML_ELEMENT expands to:                    │
  │                                             │
  │  QT_MOC_COMPAT_PROPERTY(                   │
  │    __qmljs_type_Counter,                    │
  │    Counter,                                 │
  │    ...                                      │
  │  )                                          │
  │                                             │
  │  moc generates registration metadata       │
  │  in moc_counter.cpp                        │
  └─────────────────────────────────────────────┘
              │
              ▼
  qt_add_qml_module collects all sources,
  generates myapp_qmltyperegistrations.cpp
  which calls:
    qmlRegisterTypesAndRevisions<Counter>(uri, major);
```

---

## 5. `QML_NAMED_ELEMENT` — Custom QML Type Name <a name="qml_named_element"></a>

Use `QML_NAMED_ELEMENT(Name)` when you want the QML type name to differ from the
C++ class name. Common reasons:

- The C++ class has a prefix (`MyAppCounter` → `Counter` in QML).
- You want to avoid exposing internal naming conventions.
- Renaming without breaking existing QML code.

```cpp
// myapp_counter.h
#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>

class MyAppCounter : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Counter)   // QML sees "Counter", not "MyAppCounter"

    Q_PROPERTY(int value READ value WRITE setValue NOTIFY valueChanged FINAL)

public:
    explicit MyAppCounter(QObject *parent = nullptr);
    int value() const { return m_value; }
    void setValue(int v);

signals:
    void valueChanged();

private:
    int m_value = 0;
};
```

```qml
// QML usage — identical to before
import MyApp.Controls 1.0

Counter {   // Works! Maps to MyAppCounter internally.
    value: 10
}
```

### Name Mapping Diagram

```
  C++ Class Name          QML Type Name
  ─────────────────────   ──────────────────────────────
  MyAppCounter      ───►  Counter         (QML_NAMED_ELEMENT)
  Counter           ───►  Counter         (QML_ELEMENT, same name)
  NetworkStatusImpl ───►  NetworkStatus   (QML_NAMED_ELEMENT)
  AbstractBaseModel ───►  [not exposed]   (no macro = not registered)
```

---

## 6. `QML_UNCREATABLE` — Non-Instantiable Types <a name="qml_uncreatable"></a>

Some C++ types should be **accessible** in QML (e.g., to use their enums or as
property return types) but **never directly instantiated** in QML code.
`QML_UNCREATABLE("reason string")` handles this.

### Use Case 1: Enum Namespaces

```cpp
// direction.h
#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>

class Direction : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Direction is an enum namespace, not creatable.")

public:
    enum Value {
        North,
        South,
        East,
        West
    };
    Q_ENUM(Value)
};
```

```qml
import MyApp.Controls 1.0

Item {
    property int heading: Direction.North  // ✓ Enum access works

    // Direction { }  ← This would print the error message and fail
}
```

### Use Case 2: Abstract Base Types

```cpp
// abstractsensor.h
#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>

class AbstractSensor : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("AbstractSensor cannot be instantiated directly. Use a concrete subclass.")

    Q_PROPERTY(double reading READ reading NOTIFY readingChanged)

public:
    virtual double reading() const = 0;

signals:
    void readingChanged();
};
```

```cpp
// temperaturesensor.h
#pragma once
#include "abstractsensor.h"

class TemperatureSensor : public AbstractSensor {
    Q_OBJECT
    QML_ELEMENT   // This one IS creatable

public:
    explicit TemperatureSensor(QObject *parent = nullptr);
    double reading() const override { return m_temp; }

public slots:
    void simulate();   // pretend to read hardware

private:
    double m_temp = 20.0;
};
```

```qml
// QML usage
AbstractSensor { }     // ← Runtime error with clear message
TemperatureSensor { }  // ← Works fine
```

### `QML_UNCREATABLE` vs. No Macro

```
  ┌────────────────────────┬──────────────────┬────────────────────────┐
  │ Scenario               │ QML Instantiation│ QML Property/Enum Use  │
  ├────────────────────────┼──────────────────┼────────────────────────┤
  │ No registration macro  │ Not available    │ Not available          │
  │ QML_ELEMENT            │ Allowed          │ Allowed                │
  │ QML_NAMED_ELEMENT      │ Allowed          │ Allowed                │
  │ QML_UNCREATABLE        │ Runtime error    │ Allowed ← key benefit  │
  │   + QML_ELEMENT        │   (with message) │                        │
  └────────────────────────┴──────────────────┴────────────────────────┘
```

---

## 7. CMake: `qt_add_qml_module` <a name="cmake-workflow"></a>

`qt_add_qml_module` is the single CMake function that replaces manual `qmldir`
writing and `qmlRegisterType()` scattering.

### Minimal Example

```cmake
cmake_minimum_required(VERSION 3.16)
project(SensorApp VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 REQUIRED COMPONENTS Quick)

qt_add_executable(sensorapp
    main.cpp
)

qt_add_qml_module(sensorapp
    URI "MyApp.Controls"
    VERSION 1.0
    SOURCES
        counter.h          counter.cpp
        direction.h
        abstractsensor.h
        temperaturesensor.h temperaturesensor.cpp
    QML_FILES
        Main.qml
        SensorView.qml
    RESOURCES
        icons/sensor.png
)

target_link_libraries(sensorapp PRIVATE Qt6::Quick)
```

### What Gets Generated

```
  Build directory layout after cmake --build:
  ┌────────────────────────────────────────────────────────────────┐
  │  sensorapp_build/                                              │
  │  ├── sensorapp                          (executable)           │
  │  ├── sensorapp_qmltyperegistrations.cpp (auto-generated)       │
  │  └── qmldir                             (embedded as resource) │
  │      ├── module MyApp.Controls                                 │
  │      ├── typeinfo sensorapp.qmltypes                           │
  │      ├── Counter 1.0 Counter.qml  (or C++ backed)             │
  │      └── TemperatureSensor 1.0 ...                             │
  └────────────────────────────────────────────────────────────────┘
```

### Key Parameters

```cmake
qt_add_qml_module(
    <target>                    # Your executable or library target

    URI     "com.example.app"   # Import URI used in QML "import" statement
    VERSION 1.0                 # Major.Minor version

    SOURCES                     # C++ headers + sources with QML_ELEMENT etc.
        foo.h foo.cpp
        bar.h bar.cpp

    QML_FILES                   # .qml files that become part of the module
        Main.qml
        components/Button.qml

    RESOURCES                   # Non-QML assets bundled with the module
        images/logo.png

    NO_PLUGIN                   # Don't generate a plugin (for statically linked)
    STATIC                      # Force static plugin
    DESIGNER_SUPPORTED          # Mark module as Qt Designer compatible
)
```

### Multi-Module Layout

```
  Large project with multiple QML modules:

  myproject/
  ├── CMakeLists.txt
  ├── main.cpp
  ├── controls/
  │   ├── CMakeLists.txt       ← qt_add_qml_module(controls URI "MyApp.Controls")
  │   ├── button.h/cpp
  │   └── Button.qml
  ├── models/
  │   ├── CMakeLists.txt       ← qt_add_qml_module(models URI "MyApp.Models")
  │   ├── listmodel.h/cpp
  │   └── FilterBar.qml
  └── main.qml
       ├── import MyApp.Controls 1.0
       └── import MyApp.Models 1.0
```

---

## 8. Properties, Signals, and Invokables <a name="properties-signals-invokables"></a>

The bridge between C++ and QML relies on Qt's meta-object system.
`Q_PROPERTY`, `Q_INVOKABLE`, and `signals`/`slots` are your main tools.

```cpp
// personmodel.h
#pragma once
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

class PersonModel : public QObject {
    Q_OBJECT
    QML_ELEMENT

    // READ-WRITE property with change notification
    Q_PROPERTY(QString name
               READ  name
               WRITE setName
               NOTIFY nameChanged
               FINAL)          // FINAL = no further subclass override (enables optimisation)

    // READ-ONLY property (no WRITE)
    Q_PROPERTY(int age
               READ  age
               NOTIFY ageChanged
               FINAL)

    // CONSTANT property (never changes, no NOTIFY needed)
    Q_PROPERTY(QString id
               READ  id
               CONSTANT)

    // REQUIRED property (must be set in QML, no default)
    Q_PROPERTY(QString email
               READ  email
               WRITE setEmail
               NOTIFY emailChanged
               REQUIRED)

public:
    explicit PersonModel(QObject *parent = nullptr);

    QString name()  const { return m_name; }
    int     age()   const { return m_age;  }
    QString id()    const { return m_id;   }
    QString email() const { return m_email; }

    void setName(const QString &name);
    void setEmail(const QString &email);

    // Callable directly from QML: person.greet("World")
    Q_INVOKABLE QString greet(const QString &target) const;

    // Callable as slot or from Connections{}
    Q_INVOKABLE void incrementAge();

signals:
    void nameChanged();
    void ageChanged();
    void emailChanged();

    // Custom signals with parameters
    void birthdayCelebrated(int newAge);

private:
    QString m_name;
    int     m_age   = 0;
    QString m_id;
    QString m_email;
};
```

```cpp
// personmodel.cpp
#include "personmodel.h"
#include <QUuid>

PersonModel::PersonModel(QObject *parent)
    : QObject(parent)
    , m_id(QUuid::createUuid().toString(QUuid::WithoutBraces))
{}

void PersonModel::setName(const QString &name) {
    if (m_name == name) return;
    m_name = name;
    emit nameChanged();
}

void PersonModel::setEmail(const QString &email) {
    if (m_email == email) return;
    m_email = email;
    emit emailChanged();
}

QString PersonModel::greet(const QString &target) const {
    return QString("Hello, %1! My name is %2.").arg(target, m_name);
}

void PersonModel::incrementAge() {
    m_age++;
    emit ageChanged();
    emit birthdayCelebrated(m_age);
}
```

```qml
// PersonCard.qml
import QtQuick 2.15
import MyApp.Models 1.0

PersonModel {
    id: person
    name: "Alice"
    email: "alice@example.com"   // REQUIRED — must be set

    onBirthdayCelebrated: (newAge) => {
        console.log("Happy birthday! Now", newAge, "years old.")
    }
}

Column {
    Text { text: person.greet("QML World") }
    Text { text: "ID: " + person.id }
    Button {
        text: "Have Birthday"
        onClicked: person.incrementAge()
    }
}
```

### Property Binding Flow

```
  C++ side                        QML side
  ───────────────────────────     ────────────────────────────────
  m_name = "Bob"                  name: "Alice"   ← initial binding
  emit nameChanged()    ───────►  Text { text: person.name }
                                       ↑ automatically updates

  person.setName("Carol") ◄──────  person.name = "Carol"
  m_name == "Carol"
  emit nameChanged()    ───────►  Text re-evaluates binding
```

---

## 9. Enums in QML <a name="enums-in-qml"></a>

Enums defined with `Q_ENUM` are automatically available in QML when the class is
registered.

```cpp
// trafficlight.h
#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>

class TrafficLight : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(State currentState
               READ  currentState
               WRITE setCurrentState
               NOTIFY currentStateChanged
               FINAL)

public:
    enum State {
        Red    = 0,
        Yellow = 1,
        Green  = 2
    };
    Q_ENUM(State)   // ← Makes enum available to QML AND qmlTypes tooling

    explicit TrafficLight(QObject *parent = nullptr);

    State currentState() const { return m_state; }
    void  setCurrentState(State s);

    Q_INVOKABLE State nextState() const;

signals:
    void currentStateChanged();

private:
    State m_state = Red;
};
```

```cpp
// trafficlight.cpp
#include "trafficlight.h"

TrafficLight::TrafficLight(QObject *parent) : QObject(parent) {}

void TrafficLight::setCurrentState(State s) {
    if (m_state == s) return;
    m_state = s;
    emit currentStateChanged();
}

TrafficLight::State TrafficLight::nextState() const {
    switch (m_state) {
        case Red:    return Green;
        case Green:  return Yellow;
        case Yellow: return Red;
    }
    return Red;
}
```

```qml
// TrafficLightView.qml
import QtQuick 2.15
import MyApp.Controls 1.0

TrafficLight {
    id: light

    Rectangle {
        width:  60; height: 60; radius: 30
        color: {
            if (light.currentState === TrafficLight.Red)    return "red"
            if (light.currentState === TrafficLight.Yellow) return "yellow"
            return "limegreen"
        }
    }

    Timer {
        interval: 2000; running: true; repeat: true
        onTriggered: light.currentState = light.nextState()
    }
}
```

### ASCII Diagram: Enum Access Path

```
  C++ QML_ELEMENT class           QML code
  ──────────────────────────────  ──────────────────────────────────
  class TrafficLight {            import MyApp.Controls 1.0
      enum State {                
          Red, Yellow, Green      TrafficLight.Red     ← namespace access
      };                          TrafficLight.Green
      Q_ENUM(State)               
  }                               light.currentState === TrafficLight.Yellow
```

---

## 10. Singleton Types <a name="singleton-types"></a>

Sometimes you need exactly **one instance** of a C++ object accessible globally in
QML — for example, an application settings object, a theme provider, or a service
locator.

### Method A: `QML_SINGLETON` + Factory Function

```cpp
// appsettings.h
#pragma once
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>

class AppSettings : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON   // ← Marks this as a QML singleton

    Q_PROPERTY(QString theme     READ theme     WRITE setTheme     NOTIFY themeChanged     FINAL)
    Q_PROPERTY(int     fontSize  READ fontSize  WRITE setFontSize  NOTIFY fontSizeChanged  FINAL)
    Q_PROPERTY(bool    darkMode  READ darkMode  WRITE setDarkMode  NOTIFY darkModeChanged  FINAL)

public:
    // QML_SINGLETON requires a static create() factory if you want custom init
    static AppSettings *create(QQmlEngine *engine, QJSEngine *jsEngine);

    QString theme()    const { return m_theme;    }
    int     fontSize() const { return m_fontSize; }
    bool    darkMode() const { return m_darkMode; }

    void setTheme(const QString &t);
    void setFontSize(int s);
    void setDarkMode(bool d);

signals:
    void themeChanged();
    void fontSizeChanged();
    void darkModeChanged();

private:
    explicit AppSettings(QObject *parent = nullptr);

    QString m_theme    = "default";
    int     m_fontSize = 14;
    bool    m_darkMode = false;
};
```

```cpp
// appsettings.cpp
#include "appsettings.h"

AppSettings::AppSettings(QObject *parent) : QObject(parent) {}

AppSettings *AppSettings::create(QQmlEngine *, QJSEngine *) {
    // Return a heap-allocated instance; QML engine takes ownership
    return new AppSettings();
}

void AppSettings::setTheme(const QString &t) {
    if (m_theme == t) return;
    m_theme = t;
    emit themeChanged();
}

void AppSettings::setFontSize(int s) {
    if (m_fontSize == s) return;
    m_fontSize = s;
    emit fontSizeChanged();
}

void AppSettings::setDarkMode(bool d) {
    if (m_darkMode == d) return;
    m_darkMode = d;
    emit darkModeChanged();
}
```

```qml
// AnyFile.qml — access singleton without instantiation
import MyApp.Controls 1.0

Text {
    font.pixelSize: AppSettings.fontSize
    color: AppSettings.darkMode ? "white" : "black"
    text: "Current theme: " + AppSettings.theme
}

Switch {
    checked: AppSettings.darkMode
    onToggled: AppSettings.darkMode = checked
}
```

### Singleton Lifecycle

```
  Application Start
       │
       ▼
  QML engine imports "MyApp.Controls"
       │
       ▼
  Engine calls AppSettings::create(engine, jsEngine)  ← once only
       │
       ▼
  Single AppSettings* instance lives for app lifetime
       │
       ├──► QML file 1: AppSettings.fontSize = 16   ─┐
       ├──► QML file 2: AppSettings.fontSize         ─┤ same object
       └──► QML file N: AppSettings.onFontSizeChanged─┘
```

---

## 11. Complete Working Example <a name="complete-example"></a>

A small but complete application demonstrating all the concepts together.

### Project Layout

```
  taskapp/
  ├── CMakeLists.txt
  ├── main.cpp
  ├── taskitem.h
  ├── taskitem.cpp
  ├── taskmanager.h
  ├── taskmanager.cpp
  ├── appconstants.h       ← QML_UNCREATABLE enum holder
  └── Main.qml
```

### `appconstants.h`

```cpp
#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>

class AppConstants : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("AppConstants holds enums only.")

public:
    enum Priority { Low = 0, Normal = 1, High = 2, Critical = 3 };
    Q_ENUM(Priority)

    enum Status  { Todo = 0, InProgress = 1, Done = 2 };
    Q_ENUM(Status)
};
```

### `taskitem.h`

```cpp
#pragma once
#include <QObject>
#include <QString>
#include <QtQml/qqmlregistration.h>
#include "appconstants.h"

class TaskItem : public QObject {
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(QString           title    READ title    WRITE setTitle    NOTIFY titleChanged    FINAL)
    Q_PROPERTY(AppConstants::Priority priority READ priority WRITE setPriority NOTIFY priorityChanged FINAL)
    Q_PROPERTY(AppConstants::Status   status   READ status   WRITE setStatus   NOTIFY statusChanged   FINAL)

public:
    explicit TaskItem(QObject *parent = nullptr);

    QString                title()    const { return m_title;    }
    AppConstants::Priority  priority() const { return m_priority; }
    AppConstants::Status    status()   const { return m_status;   }

    void setTitle(const QString &t);
    void setPriority(AppConstants::Priority p);
    void setStatus(AppConstants::Status s);

    Q_INVOKABLE void complete();
    Q_INVOKABLE void start();

signals:
    void titleChanged();
    void priorityChanged();
    void statusChanged();

private:
    QString                m_title;
    AppConstants::Priority  m_priority = AppConstants::Normal;
    AppConstants::Status    m_status   = AppConstants::Todo;
};
```

### `taskitem.cpp`

```cpp
#include "taskitem.h"

TaskItem::TaskItem(QObject *parent) : QObject(parent) {}

void TaskItem::setTitle(const QString &t) {
    if (m_title == t) return;
    m_title = t;
    emit titleChanged();
}

void TaskItem::setPriority(AppConstants::Priority p) {
    if (m_priority == p) return;
    m_priority = p;
    emit priorityChanged();
}

void TaskItem::setStatus(AppConstants::Status s) {
    if (m_status == s) return;
    m_status = s;
    emit statusChanged();
}

void TaskItem::complete() { setStatus(AppConstants::Done);       }
void TaskItem::start()    { setStatus(AppConstants::InProgress); }
```

### `taskmanager.h`

```cpp
#pragma once
#include <QObject>
#include <QList>
#include <QString>
#include <QtQml/qqmlregistration.h>
#include "taskitem.h"

class TaskManager : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(int taskCount READ taskCount NOTIFY taskCountChanged FINAL)

public:
    static TaskManager *create(QQmlEngine *, QJSEngine *) {
        return new TaskManager();
    }

    int taskCount() const { return m_tasks.size(); }

    Q_INVOKABLE TaskItem *addTask(const QString &title,
                                  AppConstants::Priority priority = AppConstants::Normal);
    Q_INVOKABLE void      removeTask(TaskItem *task);
    Q_INVOKABLE QList<QObject*> allTasks() const;

signals:
    void taskCountChanged();
    void taskAdded(TaskItem *task);

private:
    explicit TaskManager(QObject *parent = nullptr);
    QList<TaskItem*> m_tasks;
};
```

### `taskmanager.cpp`

```cpp
#include "taskmanager.h"

TaskManager::TaskManager(QObject *parent) : QObject(parent) {}

TaskItem *TaskManager::addTask(const QString &title, AppConstants::Priority priority) {
    auto *task = new TaskItem(this);
    task->setTitle(title);
    task->setPriority(priority);
    m_tasks.append(task);
    emit taskCountChanged();
    emit taskAdded(task);
    return task;
}

void TaskManager::removeTask(TaskItem *task) {
    if (m_tasks.removeOne(task)) {
        task->deleteLater();
        emit taskCountChanged();
    }
}

QList<QObject*> TaskManager::allTasks() const {
    QList<QObject*> result;
    for (auto *t : m_tasks) result.append(t);
    return result;
}
```

### `main.cpp`

```cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);

    QQmlApplicationEngine engine;

    const QUrl url(u"qrc:/taskapp/Main.qml"_qs);
    QObject::connect(&engine, &QQmlApplicationEngine::objectCreated,
                     &app, [url](QObject *obj, const QUrl &objUrl) {
        if (!obj && url == objUrl) QCoreApplication::exit(-1);
    }, Qt::QueuedConnection);

    engine.load(url);
    return app.exec();
}
```

### `CMakeLists.txt`

```cmake
cmake_minimum_required(VERSION 3.16)
project(taskapp VERSION 1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.2 REQUIRED COMPONENTS Quick)

qt_standard_project_setup(REQUIRES 6.2)

qt_add_executable(taskapp
    main.cpp
)

qt_add_qml_module(taskapp
    URI "MyApp.Tasks"
    VERSION 1.0
    SOURCES
        appconstants.h
        taskitem.h          taskitem.cpp
        taskmanager.h       taskmanager.cpp
    QML_FILES
        Main.qml
)

target_link_libraries(taskapp PRIVATE Qt6::Quick)
```

### `Main.qml`

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import MyApp.Tasks 1.0

ApplicationWindow {
    visible: true
    width: 480; height: 640
    title: "Task App — " + TaskManager.taskCount + " tasks"

    Component.onCompleted: {
        TaskManager.addTask("Buy groceries",  AppConstants.Low)
        TaskManager.addTask("Fix bug #42",    AppConstants.Critical)
        TaskManager.addTask("Write docs",     AppConstants.Normal)
    }

    ListView {
        anchors.fill: parent
        model: TaskManager.allTasks()

        delegate: ItemDelegate {
            required property var modelData
            width: ListView.view.width

            contentItem: RowLayout {
                spacing: 12

                Rectangle {
                    width: 12; height: 12; radius: 6
                    color: {
                        switch (modelData.priority) {
                            case AppConstants.Critical: return "red"
                            case AppConstants.High:     return "orange"
                            case AppConstants.Normal:   return "steelblue"
                            default:                    return "gray"
                        }
                    }
                }

                Label {
                    text: modelData.title
                    Layout.fillWidth: true
                    font.strikeout: modelData.status === AppConstants.Done
                }

                Button {
                    text: modelData.status === AppConstants.Done ? "✓" : "Done"
                    enabled: modelData.status !== AppConstants.Done
                    onClicked: modelData.complete()
                }
            }
        }
    }
}
```

---

## 12. Common Pitfalls <a name="common-pitfalls"></a>

### 1. Missing `#include <QtQml/qqmlregistration.h>`

```cpp
// ❌ WRONG — QML_ELEMENT macro is undefined
#include <QObject>

class Foo : public QObject {
    Q_OBJECT
    QML_ELEMENT   // Error: 'QML_ELEMENT' was not declared
};

// ✅ CORRECT
#include <QObject>
#include <QtQml/qqmlregistration.h>

class Foo : public QObject {
    Q_OBJECT
    QML_ELEMENT
};
```

### 2. No Default Constructor

```cpp
// ❌ WRONG — QML cannot instantiate without a default-constructible type
class Foo : public QObject {
    Q_OBJECT
    QML_ELEMENT
public:
    Foo(int requiredArg, QObject *parent = nullptr);  // No default ctor
};

// ✅ CORRECT — parent pointer alone is fine
class Foo : public QObject {
    Q_OBJECT
    QML_ELEMENT
public:
    explicit Foo(QObject *parent = nullptr);
};
```

### 3. Not Listing Headers in `SOURCES`

```cmake
# ❌ WRONG — counter.h not listed, QML_ELEMENT macro not seen by moc
qt_add_qml_module(myapp
    URI "MyApp"
    VERSION 1.0
    SOURCES counter.cpp   # header missing!
)

# ✅ CORRECT — always pair .h and .cpp
qt_add_qml_module(myapp
    URI "MyApp"
    VERSION 1.0
    SOURCES counter.h counter.cpp
)
```

### 4. Forgetting `Q_ENUM` for Enums

```cpp
// ❌ WRONG — enum exists but QML cannot see it
enum Color { Red, Green, Blue };

// ✅ CORRECT
enum Color { Red, Green, Blue };
Q_ENUM(Color)
```

### 5. `NOTIFY` Missing on Bindable Properties

```cpp
// ❌ WRONG — QML bindings on 'value' will never update
Q_PROPERTY(int value READ value WRITE setValue)

// ✅ CORRECT
Q_PROPERTY(int value READ value WRITE setValue NOTIFY valueChanged)
// ... and emit valueChanged() in setValue()
```

### 6. QML_SINGLETON Without Factory When Using Custom Init

```cpp
// ❌ WRONG — QML engine cannot construct the private-ctor singleton
class Settings : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
private:
    Settings();  // private — no static create() provided
};

// ✅ CORRECT — provide the factory
class Settings : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    static Settings *create(QQmlEngine *, QJSEngine *) {
        return new Settings();
    }
private:
    Settings(QObject *parent = nullptr);
};
```

---

## 13. Summary <a name="summary"></a>

### Key Macros at a Glance

```
  Macro                        Purpose
  ─────────────────────────── ──────────────────────────────────────────────
  QML_ELEMENT                  Register class under its own C++ name
  QML_NAMED_ELEMENT(Name)      Register class under a custom QML name
  QML_UNCREATABLE("msg")       Allow enum/property access but block new {}
  QML_SINGLETON                One shared instance, no QML instantiation
```

### Full Registration Workflow

```
  ┌─────────────────────────────────────────────────────────────────────┐
  │                    REGISTRATION WORKFLOW                            │
  │                                                                     │
  │  1. Add to .h:                                                      │
  │     #include <QtQml/qqmlregistration.h>                            │
  │     class Foo : public QObject {                                    │
  │         Q_OBJECT                                                    │
  │         QML_ELEMENT   (or NAMED/UNCREATABLE/SINGLETON)              │
  │     };                                                              │
  │                                                                     │
  │  2. Add to CMakeLists.txt:                                          │
  │     qt_add_qml_module(target                                        │
  │         URI "com.example.mymodule"                                  │
  │         VERSION 1.0                                                 │
  │         SOURCES foo.h foo.cpp                                       │
  │     )                                                               │
  │                                                                     │
  │  3. Use in QML:                                                     │
  │     import com.example.mymodule 1.0                                │
  │     Foo { id: myFoo }                                               │
  │                                                                     │
  │  That's it. No qmlRegisterType(). No manual qmldir.                 │
  └─────────────────────────────────────────────────────────────────────┘
```

### What the Toolchain Gives You Automatically

By following the `QML_ELEMENT` + `qt_add_qml_module` pattern you get, for free:

- A **generated `qmldir`** embedded as a Qt resource.
- A **`.qmltypes` file** for IDE autocompletion (Qt Creator, VS Code + Qt extension).
- **`qmlls` language server** support for live diagnostics.
- **`qmllint`** integration for static analysis of QML files.
- **No runtime string typos** — the URI is centralised in CMake.
- **Proper versioning** — `VERSION` in CMake maps to the QML import version.

### Quick Decision Guide

```
  I want to...                                      Use...
  ──────────────────────────────────────────────── ──────────────────────
  Expose a creatable widget/model to QML            QML_ELEMENT
  Keep C++ name internal, expose a friendlier name  QML_NAMED_ELEMENT
  Expose enums or act as abstract base              QML_UNCREATABLE
  Provide one shared service/settings object        QML_SINGLETON
  Register multiple types in one module             qt_add_qml_module
  Support Qt Designer drag-and-drop                 DESIGNER_SUPPORTED
```

---

*End of Chapter 21 — Exposing C++ Classes to QML (`QML_ELEMENT`)*