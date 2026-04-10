# 30. Foreign Type Registration (`QML_FOREIGN`)

- **The Core Problem** — why you can't just add macros to types you don't own, with an ASCII diagram showing the gap
- **Architecture Overview** — how the proxy struct sits between your code and the foreign type
- **All major macro combinations**: `QML_FOREIGN` + `QML_ELEMENT`, `QML_VALUE_TYPE`, `QML_SINGLETON`, and `QML_FOREIGN_NAMESPACE`
- **Complete real-world GPS library example** with third-party header, proxy registrations, CMake setup, QML frontend, and a data-flow diagram
- **Common pitfalls** — missing `Q_DECLARE_METATYPE`, singleton ownership bugs, forgetting the proxy header in CMake `SOURCES`
- **Summary table** covering supported combinations, requirements, and when to use vs. avoid the pattern


> **Qt / QML Integration Series — Topic 30**
> Wrapping third-party or pre-existing C++ types that cannot be modified,
> using `QML_FOREIGN` + `QML_ELEMENT` to create proxy registrations.

---

## Table of Contents

1. [Introduction](#introduction)
2. [The Core Problem](#the-core-problem)
3. [Architecture Overview](#architecture-overview)
4. [The `QML_FOREIGN` Macro](#the-qml_foreign-macro)
5. [Basic Proxy Registration Pattern](#basic-proxy-registration-pattern)
6. [Exposing Properties via the Proxy](#exposing-properties-via-the-proxy)
7. [Exposing Methods and Signals](#exposing-methods-and-signals)
8. [Attaching Enums from a Foreign Type](#attaching-enums-from-a-foreign-type)
9. [Using `QML_FOREIGN_NAMESPACE`](#using-qml_foreign_namespace)
10. [Value Types and `QML_FOREIGN` with `QML_VALUE_TYPE`](#value-types-and-qml_foreign-with-qml_value_type)
11. [Combining with `QML_SINGLETON`](#combining-with-qml_singleton)
12. [Complete Real-World Example](#complete-real-world-example)
13. [Common Pitfalls](#common-pitfalls)
14. [Summary](#summary)

---

## Introduction

Qt's QML type registration system (introduced in Qt 5.15 and refined in Qt 6) is
primarily designed for C++ classes you own — classes where you can freely add
`Q_OBJECT`, `QML_ELEMENT`, and other macros directly. However, real-world projects
constantly integrate:

- Third-party libraries (networking, hardware SDKs, game engines)
- Legacy or generated code that must not be altered
- Types from other Qt modules you cannot subclass cleanly
- Plain C structs or enums from C APIs

For these scenarios Qt provides the **`QML_FOREIGN`** macro, which decouples the
**registration metadata** from the **actual type**. You create a thin *proxy struct*
that carries all the QML-facing declarations, pointing to the foreign type.

---

## The Core Problem

Consider a third-party library that exposes a sensor device class:

```
  Third-Party Library (cannot modify)
  ┌─────────────────────────────────────┐
  │  class ThirdPartySensor             │
  │  {                                  │
  │    // No Q_OBJECT                   │
  │    // No QML_ELEMENT                │
  │    // No Qt macros at all           │
  │    double temperature() const;      │
  │    void   setUnit(int);             │
  │  };                                 │
  └─────────────────────────────────────┘
           |
           |  You WANT this in QML
           v
  ┌─────────────────────────────────────┐
  │  QML: ThirdPartySensor { }          │
  │        ^-- How??                    │
  └─────────────────────────────────────┘
```

Without `QML_FOREIGN` you would have to:
- Subclass and re-expose everything (fragile, lots of boilerplate)
- Use `qmlRegisterType<>()` manually (old-style, deprecated in Qt 6)

`QML_FOREIGN` solves this cleanly.

---

## Architecture Overview

```
  YOUR CODE                          THIRD-PARTY / LEGACY
  ┌──────────────────────────┐       ┌──────────────────────┐
  │  struct SensorForeign    │──────>│  class ThirdPartySensor│
  │  {                       │  ref  │  {                   │
  │    QML_FOREIGN(          │       │    double temperature│
  │      ThirdPartySensor)   │       │    void setUnit(int) │
  │    QML_ELEMENT           │       │  };                  │
  │    QML_NAMED_ELEMENT(    │       └──────────────────────┘
  │      Sensor)             │
  │  };                      │
  └──────────────────────────┘
           |
           | Qt's metatype system
           v
  ┌──────────────────────────┐
  │  QML Engine              │
  │  ThirdPartySensor ->     │
  │  registered as "Sensor"  │
  └──────────────────────────┘
```

The proxy struct (`SensorForeign`) is **never instantiated**. It exists purely
as a compile-time carrier of registration information.

---

## The `QML_FOREIGN` Macro

### Signature

```cpp
QML_FOREIGN(Type)
```

Placed inside a proxy struct/class, it instructs Qt's registration machinery:
*"The QML type being described here corresponds to the C++ type `Type`."*

### Rules

- The proxy must be a `struct` or `class` (does **not** need `Q_OBJECT`).
- Exactly **one** `QML_FOREIGN` per proxy.
- The foreign `Type` must be a complete type at the point of the proxy definition.
- Combine with `QML_ELEMENT` or `QML_NAMED_ELEMENT(name)` to give the QML name.
- The proxy itself is placed in a header; the `qmltypes` generation picks it up
  automatically via CMake's `qt_add_qml_module()`.

---

## Basic Proxy Registration Pattern

### Scenario

Third-party header (read-only):

```cpp
// thirdparty/sensor.h  — DO NOT MODIFY
#pragma once
#include <QObject>

class ThirdPartySensor : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double temperature READ temperature NOTIFY temperatureChanged)
    Q_PROPERTY(int    unit        READ unit        WRITE setUnit)
public:
    explicit ThirdPartySensor(QObject *parent = nullptr);

    double temperature() const;
    int    unit()        const;
    void   setUnit(int u);

signals:
    void temperatureChanged();
};
```

> Note: even if the foreign type already has `Q_OBJECT`, it still lacks
> `QML_ELEMENT`, so QML cannot use it.

### Proxy Header (your code)

```cpp
// sensor_foreign.h
#pragma once
#include <QtQml/qqml.h>
#include "thirdparty/sensor.h"

// Proxy struct — never instantiated, carries only registration metadata.
struct SensorForeign
{
    // Tell Qt: "this proxy describes ThirdPartySensor"
    QML_FOREIGN(ThirdPartySensor)

    // Register it under the QML name "Sensor"
    QML_NAMED_ELEMENT(Sensor)
};
```

### CMake

```cmake
qt_add_qml_module(myapp
    URI         "com.example.sensors"
    VERSION     1.0
    QML_FILES   Main.qml
    SOURCES
        sensor_foreign.h   # proxy header must be in SOURCES
        thirdparty/sensor.h
        thirdparty/sensor.cpp
)
```

### QML Usage

```qml
// Main.qml
import com.example.sensors 1.0
import QtQuick 2.15

Item {
    Sensor {
        id: mySensor
        unit: 1
        onTemperatureChanged: console.log("Temp:", temperature)
    }
}
```

```
  QML Engine resolves "Sensor"
  ┌────────────────────────────┐
  │  import com.example.sensors│
  │                            │
  │  Sensor { }                │
  │    │                       │
  │    └──> ThirdPartySensor   │
  │         (instantiated by   │
  │          the engine)       │
  └────────────────────────────┘
```

---

## Exposing Properties via the Proxy

When the foreign type is a plain (non-`Q_OBJECT`) C++ class, you cannot rely on
`Q_PROPERTY` already being declared. You must add them via `Q_DECLARE_METATYPE`
and a *wrapper* approach, or — more commonly — expose the type as a value type.

For `QObject`-derived foreign types, properties already declared with `Q_PROPERTY`
are automatically available; **no extra work is needed in the proxy**.

For non-`QObject` foreign structs:

```cpp
// Suppose this is unmodifiable:
// struct GeoCoord { double lat; double lon; };
// thirdparty/geocoord.h

// Your proxy — adds a value-type registration:
struct GeoCoordForeign
{
    QML_FOREIGN(GeoCoord)
    QML_VALUE_TYPE(geoCoord)  // lowercase: QML value type convention
};
```

```
  Value Type Registration Flow
  ┌──────────────────────────────────────────────────┐
  │                                                  │
  │   GeoCoord (C++ struct, no Qt macros)            │
  │      lat : double                                │
  │      lon : double                                │
  │         │                                        │
  │         │  QML_FOREIGN wraps it                  │
  │         v                                        │
  │   geoCoord (QML value type)                      │
  │      usable as property types, var literals, etc │
  └──────────────────────────────────────────────────┘
```

---

## Exposing Methods and Signals

If the foreign type is a `QObject` subclass, its `Q_INVOKABLE` methods and
`signals` are automatically visible to QML through the normal metatype
machinery once the type is registered.

If the foreign type is **not** a `QObject` and you still need to expose
methods, the recommended pattern is to write a *thin wrapper class* (that you
do own) and register the wrapper — not the foreign type directly.

```cpp
// wrapper_sensor.h  — you own this
#pragma once
#include <QObject>
#include <QtQml/qqml.h>
#include "thirdparty/rawsensor.h"  // plain C struct, no QObject

class SensorWrapper : public QObject
{
    Q_OBJECT
    QML_ELEMENT   // <-- register the wrapper directly

    Q_PROPERTY(double temperature READ temperature NOTIFY temperatureChanged)

public:
    explicit SensorWrapper(QObject *parent = nullptr);
    double temperature() const { return m_raw.readTemperature(); }

signals:
    void temperatureChanged();

private:
    RawSensor m_raw;  // owns the foreign object
};
```

```
  Strategy Decision Tree
  ┌──────────────────────────────────────────────────┐
  │  Foreign type is a QObject subclass?             │
  │       YES ──> Use QML_FOREIGN + QML_ELEMENT      │
  │       NO  ──> Does it need methods/signals?      │
  │                  YES ──> Write a QObject wrapper │
  │                  NO  ──> Use QML_FOREIGN +       │
  │                          QML_VALUE_TYPE          │
  └──────────────────────────────────────────────────┘
```

---

## Attaching Enums from a Foreign Type

A very common use-case is re-exposing enums from third-party code into QML.

```cpp
// thirdparty/units.h  — unmodifiable
#pragma once

class UnitSystem
{
    Q_GADGET   // assume library author added Q_GADGET but not QML_ELEMENT
    Q_ENUM(Scale)
public:
    enum Scale { Metric = 0, Imperial = 1, SI = 2 };
};
```

```cpp
// units_foreign.h
#pragma once
#include <QtQml/qqml.h>
#include "thirdparty/units.h"

struct UnitSystemForeign
{
    QML_FOREIGN(UnitSystem)
    QML_NAMED_ELEMENT(UnitSystem)   // expose to QML as "UnitSystem"
};
```

QML can now access the enum values:

```qml
import com.example.sensors 1.0

Item {
    property int myScale: UnitSystem.Metric   // works!

    Component.onCompleted: {
        if (myScale === UnitSystem.Imperial)
            console.log("Using imperial")
    }
}
```

```
  Enum Visibility via QML_FOREIGN

  C++ side                          QML side
  ─────────────────────────────     ─────────────────────────
  UnitSystem::Scale::Metric   ──>   UnitSystem.Metric
  UnitSystem::Scale::Imperial ──>   UnitSystem.Imperial
  UnitSystem::Scale::SI       ──>   UnitSystem.SI
```

---

## Using `QML_FOREIGN_NAMESPACE`

When you want to expose a **C++ namespace** (not a class) containing enums or
type aliases, use `QML_FOREIGN_NAMESPACE`:

```cpp
// thirdparty/errorcodes.h
namespace NetworkErrors {
    Q_NAMESPACE
    Q_ENUM_NS(Code)
    enum Code { Ok = 0, Timeout = 1, Refused = 2, Unknown = 99 };
}
```

```cpp
// errorcodes_foreign.h
#pragma once
#include <QtQml/qqml.h>
#include "thirdparty/errorcodes.h"

// QML_FOREIGN_NAMESPACE wraps a namespace instead of a class
struct NetworkErrorsForeign
{
    QML_FOREIGN_NAMESPACE(NetworkErrors)
    QML_NAMED_ELEMENT(NetworkErrors)
};
```

QML usage:

```qml
import com.example.network 1.0

Item {
    onSomeError: {
        if (errorCode === NetworkErrors.Timeout)
            retryConnection()
    }
}
```

```
  Namespace Wrapping

  C++ namespace                     QML singleton-like object
  ─────────────────────────────     ─────────────────────────
  namespace NetworkErrors {   ──>   NetworkErrors.Ok
    enum Code { Ok,           ──>   NetworkErrors.Timeout
                Timeout, ... }      NetworkErrors.Refused
  }
```

---

## Value Types and `QML_FOREIGN` with `QML_VALUE_TYPE`

Value types (structs passed by value, not pointer) need special handling:

```cpp
// thirdparty/color.h  — unmodifiable plain struct
#pragma once
struct RgbColor {
    float r, g, b, a;
    static RgbColor fromHex(unsigned int hex);
};

Q_DECLARE_METATYPE(RgbColor)  // required; add in YOUR code
```

```cpp
// rgbcolor_foreign.h
#pragma once
#include <QtQml/qqml.h>
#include "thirdparty/color.h"

struct RgbColorForeign
{
    QML_FOREIGN(RgbColor)
    QML_VALUE_TYPE(rgbColor)      // QML name: lowercase by convention
    QML_CONSTRUCTIBLE_VALUE       // allows RgbColor {} literal in QML
};
```

```
  Value Type vs Object Type in QML

  ┌────────────────────────────────────────────────────────┐
  │  Object Type (QObject*)         Value Type (struct)    │
  │  ─────────────────────          ──────────────────     │
  │  Lives on heap                  Copied by value        │
  │  Has identity / id              No object identity     │
  │  parent/child hierarchy         No parent              │
  │  QML_ELEMENT                    QML_VALUE_TYPE         │
  │  Rectangle { }                  rgbColor { r:1 g:0 }  │
  └────────────────────────────────────────────────────────┘
```

---

## Combining with `QML_SINGLETON`

You can also expose a singleton instance of a foreign type:

```cpp
// thirdparty/appsettings.h
#pragma once
#include <QObject>

class AppSettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString theme READ theme WRITE setTheme)
    Q_PROPERTY(int     fontSize READ fontSize)
public:
    static AppSettings* instance();
    QString theme() const;
    void    setTheme(const QString &t);
    int     fontSize() const;
};
```

```cpp
// appsettings_foreign.h
#pragma once
#include <QtQml/qqml.h>
#include "thirdparty/appsettings.h"

struct AppSettingsForeign
{
    QML_FOREIGN(AppSettings)
    QML_NAMED_ELEMENT(AppSettings)
    QML_SINGLETON

    // For singletons, the engine calls this factory function:
    static AppSettings* create(QQmlEngine*, QJSEngine*)
    {
        // Return the existing singleton — do NOT take ownership
        QQmlEngine::setObjectOwnership(
            AppSettings::instance(),
            QQmlEngine::CppOwnership);
        return AppSettings::instance();
    }
};
```

```
  Singleton Lifecycle

  C++ side                      QML Engine
  ────────────────────────────  ─────────────────────────
  AppSettings::instance()  <──  AppSettings (singleton)
       ^                              │
       │  QQmlEngine::CppOwnership   │ first access
       └──────────────────────────────┘
```

QML usage:

```qml
import com.example.app 1.0

Item {
    Component.onCompleted: {
        console.log("Theme:", AppSettings.theme)
        AppSettings.theme = "dark"
    }
}
```

---

## Complete Real-World Example

This section ties everything together. Suppose you integrate a hardware GPS
library into a Qt/QML application.

### Third-Party GPS Library (unmodifiable)

```cpp
// gpslib/gps_device.h
#pragma once
#include <QObject>
#include <QString>

class GpsDevice : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double latitude  READ latitude  NOTIFY positionChanged)
    Q_PROPERTY(double longitude READ longitude NOTIFY positionChanged)
    Q_PROPERTY(double altitude  READ altitude  NOTIFY positionChanged)
    Q_PROPERTY(int    fixStatus READ fixStatus NOTIFY fixStatusChanged)
public:
    enum FixStatus { NoFix = 0, Fix2D = 1, Fix3D = 2 };
    Q_ENUM(FixStatus)

    explicit GpsDevice(QObject *parent = nullptr);
    bool start();
    void stop();

    double latitude()  const;
    double longitude() const;
    double altitude()  const;
    int    fixStatus() const;

    Q_INVOKABLE QString formatCoordinates() const;

signals:
    void positionChanged();
    void fixStatusChanged();
};
```

```cpp
// gpslib/geo_coord.h
#pragma once
struct GeoCoord {
    double lat;
    double lon;
    double alt;
};
Q_DECLARE_METATYPE(GeoCoord)
```

### Proxy Registrations (your code)

```cpp
// qml_integration/gpsdevice_foreign.h
#pragma once
#include <QtQml/qqml.h>
#include "gpslib/gps_device.h"

// ── Proxy 1: GpsDevice as a QML object type ──────────────────────────
struct GpsDeviceForeign
{
    QML_FOREIGN(GpsDevice)
    QML_NAMED_ELEMENT(GpsDevice)
    // Properties, signals, Q_INVOKABLE methods are all auto-visible
    // because GpsDevice already has Q_OBJECT + Q_PROPERTY
};
```

```cpp
// qml_integration/geocoord_foreign.h
#pragma once
#include <QtQml/qqml.h>
#include "gpslib/geo_coord.h"

// ── Proxy 2: GeoCoord as a QML value type ────────────────────────────
struct GeoCoordForeign
{
    QML_FOREIGN(GeoCoord)
    QML_VALUE_TYPE(geoCoord)
};
```

### CMake Module Definition

```cmake
# CMakeLists.txt (relevant section)
qt_add_qml_module(gps_plugin
    URI         "com.example.gps"
    VERSION     1.0
    QML_FILES
        GpsDisplay.qml
    SOURCES
        qml_integration/gpsdevice_foreign.h
        qml_integration/geocoord_foreign.h
        gpslib/gps_device.h
        gpslib/gps_device.cpp
        gpslib/geo_coord.h
)

target_link_libraries(gps_plugin
    PRIVATE
        Qt6::Quick
        gps_hardware_lib    # the third-party library
)
```

### QML Frontend

```qml
// GpsDisplay.qml
import com.example.gps 1.0
import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    width: 400; height: 300
    color: "#1a1a2e"

    GpsDevice {
        id: gps
        Component.onCompleted: gps.start()

        onPositionChanged: {
            latLabel.text  = "Lat:  " + latitude.toFixed(6)
            lonLabel.text  = "Lon:  " + longitude.toFixed(6)
            altLabel.text  = "Alt:  " + altitude.toFixed(1) + " m"
        }
        onFixStatusChanged: {
            fixLabel.text = fixStatus === GpsDevice.Fix3D
                ? "3D Fix ✓"
                : fixStatus === GpsDevice.Fix2D
                    ? "2D Fix"
                    : "No Fix"
        }
    }

    Column {
        anchors.centerIn: parent
        spacing: 8

        Label { id: latLabel;  color: "white"; font.pixelSize: 16; text: "Lat:  --" }
        Label { id: lonLabel;  color: "white"; font.pixelSize: 16; text: "Lon:  --" }
        Label { id: altLabel;  color: "white"; font.pixelSize: 16; text: "Alt:  --" }
        Label { id: fixLabel;  color: "lime";  font.pixelSize: 18; text: "No Fix" }
    }
}
```

### Data Flow Diagram

```
  ┌────────────────────────────────────────────────────────────────┐
  │                    APPLICATION RUNTIME                         │
  │                                                                │
  │  GPS Hardware                                                  │
  │      │ (OS driver)                                             │
  │      v                                                         │
  │  GpsDevice (C++ / third-party)                                 │
  │      │ Q_PROPERTY: latitude, longitude, altitude, fixStatus    │
  │      │ signals:    positionChanged, fixStatusChanged           │
  │      │ Q_INVOKABLE: formatCoordinates()                        │
  │      │                                                         │
  │      │   registered via GpsDeviceForeign proxy                 │
  │      │   URI: com.example.gps, name: GpsDevice                 │
  │      v                                                         │
  │  QML Engine                                                    │
  │      │                                                         │
  │      v                                                         │
  │  GpsDisplay.qml                                                │
  │      │ GpsDevice { id: gps }                                   │
  │      │ access: gps.latitude, gps.longitude ...                 │
  │      │ signals: onPositionChanged { ... }                      │
  │      v                                                         │
  │  UI Labels update in real-time                                 │
  └────────────────────────────────────────────────────────────────┘
```

---

## Common Pitfalls

### 1. Forgetting `Q_DECLARE_METATYPE` for non-`Q_OBJECT` Types

If the foreign type is not a `QObject`, you must register it with Qt's
metatype system before the proxy will work:

```cpp
// ❌ Broken — GeoCoord not registered in metatype system
struct GeoCoordForeign {
    QML_FOREIGN(GeoCoord)   // GeoCoord has no Q_GADGET / Q_OBJECT
    QML_VALUE_TYPE(geoCoord)
};

// ✅ Fixed — add to the foreign header or in your own translation unit:
Q_DECLARE_METATYPE(GeoCoord)
```

### 2. Instantiating the Proxy

The proxy struct must never be instantiated. It has no data members and no
real implementation. If your code does `SensorForeign sf;` you will get
confusing linker or runtime errors.

```cpp
// ❌ WRONG
SensorForeign proxy;  // DO NOT DO THIS

// ✅ Correct: the proxy is only used by the Qt metatype registration system
```

### 3. Multiple Proxies for the Same Foreign Type

You **can** register the same foreign type under different names (for aliasing
or versioning), but each proxy must use a distinct struct name:

```cpp
// ✅ Two names for the same type — valid use-case for versioning
struct SensorV1Foreign {
    QML_FOREIGN(ThirdPartySensor)
    QML_NAMED_ELEMENT(SensorV1)
};

struct SensorV2Foreign {
    QML_FOREIGN(ThirdPartySensor)   // same foreign type
    QML_NAMED_ELEMENT(Sensor)       // preferred current name
};
```

### 4. Singleton Factory Ownership

When using `QML_SINGLETON` with a foreign type that manages its own instance,
always set `CppOwnership` to prevent the QML engine from deleting the object:

```cpp
// ❌ Dangerous — engine may try to delete your singleton!
static MyLib* create(QQmlEngine*, QJSEngine*) {
    return MyLib::instance();   // engine will assume ownership
}

// ✅ Safe — explicitly declare C++ owns this object
static MyLib* create(QQmlEngine*, QJSEngine*) {
    QQmlEngine::setObjectOwnership(
        MyLib::instance(),
        QQmlEngine::CppOwnership);
    return MyLib::instance();
}
```

### 5. Missing Header in `SOURCES` (CMake)

The proxy header must be listed under `SOURCES` in `qt_add_qml_module()`. If
omitted, `qmltyperegistrar` will not process it and the type will not appear
in the generated `_metatypes.json` or `qmltypes` files.

```cmake
# ❌ Proxy header missing from SOURCES — type not registered
qt_add_qml_module(myapp URI "com.example" VERSION 1.0
    SOURCES sensor.cpp sensor.h)   # proxy header absent!

# ✅ Correct
qt_add_qml_module(myapp URI "com.example" VERSION 1.0
    SOURCES sensor.cpp sensor.h sensor_foreign.h)
```

---

## Summary

```
  QML_FOREIGN — Feature Summary
  ═══════════════════════════════════════════════════════════════

  WHAT IT DOES
  ─────────────────────────────────────────────────────────────
  Decouples QML registration metadata from the registered type.
  Allows any C++ type (even those you cannot modify) to be used
  in QML without altering the original source.

  HOW IT WORKS
  ─────────────────────────────────────────────────────────────
  You define a proxy struct in YOUR code:

      struct MyProxy {
          QML_FOREIGN(ThirdPartyClass)   // points to foreign type
          QML_NAMED_ELEMENT(MyName)       // QML-visible name
          // optional: QML_SINGLETON, QML_VALUE_TYPE, etc.
      };

  The proxy carries metadata; ThirdPartyClass carries the data.

  SUPPORTED COMBINATIONS
  ─────────────────────────────────────────────────────────────
  QML_FOREIGN + QML_ELEMENT            Object type (QObject subclass)
  QML_FOREIGN + QML_NAMED_ELEMENT      Object type with custom name
  QML_FOREIGN + QML_VALUE_TYPE         Value type (struct / gadget)
  QML_FOREIGN + QML_SINGLETON          Singleton QObject
  QML_FOREIGN_NAMESPACE + QML_ELEMENT  C++ namespace with enums

  REQUIREMENTS
  ─────────────────────────────────────────────────────────────
  • Foreign QObject types: properties/signals auto-exposed
  • Foreign structs: add Q_DECLARE_METATYPE if no Q_GADGET
  • Proxy header must be in CMake SOURCES list
  • Use qt_add_qml_module() (Qt 6 recommended approach)
  • Proxy struct is NEVER instantiated at runtime

  WHEN TO USE
  ─────────────────────────────────────────────────────────────
  ✓ Integrating third-party or OS SDK C++ classes into QML
  ✓ Exposing generated/legacy types without modifying them
  ✓ Re-exporting enums from external namespaces into QML
  ✓ Creating typed value objects from plain C structs
  ✓ Wrapping existing singletons for QML access

  WHEN NOT TO USE
  ─────────────────────────────────────────────────────────────
  ✗ Types you own → add QML_ELEMENT directly
  ✗ Types needing heavy adaptation → write a QObject wrapper
  ✗ Complex method adaptation → subclass or compose instead
  ═══════════════════════════════════════════════════════════════
```

### Key Takeaways

`QML_FOREIGN` is a lightweight, zero-runtime-overhead mechanism that lets you
bridge the gap between arbitrary C++ types and the QML type system. It follows
the *proxy pattern*: a small declarative struct stands in for the real type,
carrying only the information the QML metatype registrar needs. The actual
instances created by the QML engine are still of the original foreign type —
the proxy is purely a compile-time construct.

When working with third-party libraries, always prefer `QML_FOREIGN` over:

- Old-style `qmlRegisterType<>()` calls (deprecated in Qt 6)
- Unnecessary subclassing just to add macros
- Manual wrapping of every property and method

Used correctly, `QML_FOREIGN` keeps your integration layer thin, maintainable,
and automatically compatible with Qt's tooling (Qt Creator, `qmllint`,
`qmlformat`, and the QML language server).

---

*Document: Topic 30 — Foreign Type Registration (`QML_FOREIGN`)*
*Qt Version: Qt 6.x | C++ Standard: C++17 or later*