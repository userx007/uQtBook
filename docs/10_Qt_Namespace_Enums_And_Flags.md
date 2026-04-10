# 10. Qt Namespace, Enums & Flags

**Structure overview:**
- **Q_ENUM** — registration inside `QObject`/`Q_GADGET` classes with `QMetaEnum` introspection, name↔value conversion, and `QVariant` round-trips
- **Q_FLAG** — bitfield enums with `valueToKeys`/`keysToValue` support, contrasted with `Q_ENUM`
- **QFlags<>** — the type-safe bitmask template, `Q_DECLARE_FLAGS`, `Q_DECLARE_OPERATORS_FOR_FLAGS`, and `testFlag()` — including a bitfield ASCII diagram showing individual bit positions
- **Q_NAMESPACE** — enabling meta-object support in plain namespaces with `Q_ENUM_NS`/`Q_FLAG_NS`, with an architecture ASCII diagram
- **Meta-object introspection** — runtime iteration of all enums registered on a class
- **QML exposure** — Qt 6 `QML_ELEMENT`/`QML_SINGLETON` approach plus legacy `qmlRegisterUncreatableType`
- **Serialization** — `QDebug` named output, `QDataStream`, and JSON round-trips via a reusable template helper
- **Advanced patterns** — `Q_GADGET` for non-QObject structs, combining multiple flag groups, `Q_PROPERTY` integration
- **Summary** — a layered ASCII diagram showing how each macro builds on the previous, plus a pitfall/fix table


> **Topic:** `Q_ENUM`, `Q_FLAG`, `Q_NAMESPACE` for exposing enumerations to the meta-object
> system and QML, plus `QFlags<>` type-safe bitfield patterns.

---

## Table of Contents

1. [Overview](#1-overview)
2. [Plain C++ Enums vs Qt Enums](#2-plain-c-enums-vs-qt-enums)
3. [Q_ENUM — Enums Inside a QObject Class](#3-q_enum--enums-inside-a-qobject-class)
4. [Q_FLAG — Bitfield Enums Inside a QObject Class](#4-q_flag--bitfield-enums-inside-a-qobject-class)
5. [QFlags<> — Type-Safe Bitfield Combinations](#5-qflags--type-safe-bitfield-combinations)
6. [Q_NAMESPACE and Q_ENUM_NS / Q_FLAG_NS](#6-q_namespace-and-q_enum_ns--q_flag_ns)
7. [Meta-Object Introspection at Runtime](#7-meta-object-introspection-at-runtime)
8. [Exposing Enums and Flags to QML](#8-exposing-enums-and-flags-to-qml)
9. [Enum Serialization with QDataStream and QDebug](#9-enum-serialization-with-qdatastream-and-qdebug)
10. [Advanced Patterns and Best Practices](#10-advanced-patterns-and-best-practices)
11. [Summary](#11-summary)

---

## 1. Overview

Qt's meta-object system (MOC) extends standard C++ with runtime type information,
signals/slots, and property binding. A key part of this system is the ability to
**register enumerations and flag types** so they become first-class citizens of:

- `QMetaObject` introspection
- `QVariant` serialization / deserialization
- Qt's property system (`Q_PROPERTY`)
- QML type exposure
- Debug output via `QDebug`

The four primary macros involved are:

```
┌────────────────────┬──────────────────────────────────────────────────────────┐
│ Macro              │ Purpose                                                  │
├────────────────────┼──────────────────────────────────────────────────────────┤
│ Q_ENUM(E)          │ Register enum E (inside a QObject/Q_GADGET class)        │
│ Q_FLAG(F)          │ Register bitfield enum F (inside a QObject/Q_GADGET)     │
│ Q_ENUM_NS(E)       │ Register enum E inside a plain namespace                 │
│ Q_FLAG_NS(F)       │ Register bitfield enum F inside a plain namespace        │
│ Q_NAMESPACE        │ Enable meta-object support for a plain namespace         │
└────────────────────┴──────────────────────────────────────────────────────────┘
```

Supporting type template:

```
QFlags<Enum>   — type-safe OR-combinable wrapper around an integer bitmask
```

---

## 2. Plain C++ Enums vs Qt Enums

### 2.1 Without Qt Macros

```cpp
// plain_enum.h
enum class Direction { North, South, East, West };

Direction d = Direction::North;
// Cannot be stored in QVariant, cannot be printed by name,
// cannot be used in QML without extra boilerplate.
```

### 2.2 The Problem

```
  C++ enum                      Qt meta-object world
  ──────────────────────        ─────────────────────────────────
  Direction::North   ──────✗──▶  QVariant("North")  ?  FAILS
  Direction::East    ──────✗──▶  qDebug() << d      →  prints "2"
  Direction::South   ──────✗──▶  QML property       →  inaccessible
```

Qt macros bridge this gap.

---

## 3. Q_ENUM — Enums Inside a QObject Class

### 3.1 Declaration

`Q_ENUM` must appear **inside** a class that has the `Q_OBJECT` macro (or `Q_GADGET`
for non-QObject value types). It must be placed **after** the enum definition.

```cpp
// network_manager.h
#ifndef NETWORKMANAGER_H
#define NETWORKMANAGER_H

#include <QObject>

class NetworkManager : public QObject
{
    Q_OBJECT

public:
    // ── Enum definition ──────────────────────────────────────────────────────
    enum class Status {
        Disconnected = 0,
        Connecting   = 1,
        Connected    = 2,
        Error        = 3
    };
    Q_ENUM(Status)   // ← registers Status with the meta-object system

    enum Protocol {
        Http  = 0,
        Https = 1,
        Ftp   = 2,
        Ssh   = 3
    };
    Q_ENUM(Protocol)  // ← works with both scoped and unscoped enums

    explicit NetworkManager(QObject *parent = nullptr);

    Status    currentStatus() const;
    Protocol  currentProtocol() const;

signals:
    void statusChanged(Status newStatus);

public slots:
    void connect(Protocol proto);
};

#endif // NETWORKMANAGER_H
```

### 3.2 Implementation

```cpp
// network_manager.cpp
#include "network_manager.h"
#include <QDebug>

NetworkManager::NetworkManager(QObject *parent)
    : QObject(parent)
    , m_status(Status::Disconnected)
    , m_protocol(Http)
{}

NetworkManager::Status NetworkManager::currentStatus() const
{
    return m_status;
}

NetworkManager::Protocol NetworkManager::currentProtocol() const
{
    return m_protocol;
}

void NetworkManager::connect(Protocol proto)
{
    m_protocol = proto;
    m_status   = Status::Connecting;
    emit statusChanged(m_status);

    // Enum values print by name thanks to Q_ENUM:
    qDebug() << "Connecting via protocol:" << proto;
    //  Output: Connecting via protocol: Https
    //  (without Q_ENUM it would print: Connecting via protocol: 1)
}
```

### 3.3 Meta-Object Interaction

```cpp
// main.cpp
#include "network_manager.h"
#include <QMetaEnum>
#include <QDebug>

int main()
{
    // ── Convert enum value → string ──────────────────────────────────────
    QMetaEnum me = QMetaEnum::fromType<NetworkManager::Status>();

    const char *name = me.valueToKey(
        static_cast<int>(NetworkManager::Status::Connected));
    qDebug() << "Name of Connected:" << name;
    // Output: Name of Connected: Connected

    // ── Convert string → enum value ──────────────────────────────────────
    bool ok = false;
    int val = me.keyToValue("Error", &ok);
    qDebug() << "Value of 'Error':" << val << "ok=" << ok;
    // Output: Value of 'Error': 3  ok= true

    // ── Iterate all values ───────────────────────────────────────────────
    qDebug() << "All Status values:";
    for (int i = 0; i < me.keyCount(); ++i) {
        qDebug() << " " << me.key(i) << "=" << me.value(i);
    }
    // Output:
    //   Disconnected = 0
    //   Connecting   = 1
    //   Connected    = 2
    //   Error        = 3

    return 0;
}
```

### 3.4 QMetaEnum Visual

```
  QMetaEnum (for NetworkManager::Status)
  ┌──────────────────────────────────────────┐
  │  name()        → "Status"                │
  │  scope()       → "NetworkManager"        │
  │  keyCount()    → 4                       │
  │                                          │
  │  key(0)  "Disconnected"  value(0)  0     │
  │  key(1)  "Connecting"    value(1)  1     │
  │  key(2)  "Connected"     value(2)  2     │
  │  key(3)  "Error"         value(3)  3     │
  └──────────────────────────────────────────┘
```

---

## 4. Q_FLAG — Bitfield Enums Inside a QObject Class

`Q_FLAG` is used when individual enum values represent **independent bits** that can be
combined with bitwise OR. It registers both the enum *and* tells Qt it is a flag type.

### 4.1 Declaration Pattern

```cpp
// file_handler.h
#include <QObject>

class FileHandler : public QObject
{
    Q_OBJECT

public:
    // Step 1: define enum with power-of-two values
    enum Permission {
        NoPermission  = 0x00,
        ReadOnly      = 0x01,
        WriteOnly     = 0x02,
        Execute       = 0x04,
        ReadWrite     = ReadOnly | WriteOnly  // combination is allowed here
    };
    // Step 2: declare the Q_DECLARE_FLAGS typedef (see Section 5)
    Q_DECLARE_FLAGS(Permissions, Permission)

    // Step 3: register with meta-object
    Q_FLAG(Permissions)   // ← use Q_FLAG, NOT Q_ENUM

    explicit FileHandler(QObject *parent = nullptr);

    void setPermissions(Permissions perms);
    Permissions permissions() const;

private:
    Permissions m_perms { NoPermission };
};
```

### 4.2 Difference: Q_ENUM vs Q_FLAG

```
  Q_ENUM                            Q_FLAG
  ────────────────────────          ─────────────────────────────────────
  Single value at a time            Multiple bits OR-combined
  e.g. Status::Connected            e.g. ReadOnly | Execute
  QMetaEnum::isFlag() → false       QMetaEnum::isFlag() → true
  valueToKey()  →  one name         valueToKeys()  →  "ReadOnly|Execute"
  keyToValue()  →  one int          keysToValue()  →  0x05
```

### 4.3 Usage

```cpp
// main.cpp
#include "file_handler.h"
#include <QMetaEnum>
#include <QDebug>

int main()
{
    FileHandler fh;
    fh.setPermissions(FileHandler::ReadOnly | FileHandler::Execute);

    // Meta-object aware of combined flags:
    QMetaEnum me = QMetaEnum::fromType<FileHandler::Permissions>();

    int combinedValue = static_cast<int>(
        FileHandler::ReadOnly | FileHandler::Execute);  // = 0x05

    QByteArray keys = me.valueToKeys(combinedValue);
    qDebug() << "Flags set:" << keys;
    // Output: Flags set: "ReadOnly|Execute"

    int decoded = me.keysToValue("WriteOnly|Execute");
    qDebug() << "Decoded:" << Qt::hex << decoded;
    // Output: Decoded: 0x6

    return 0;
}
```

---

## 5. QFlags<> — Type-Safe Bitfield Combinations

`QFlags<Enum>` is a template class that wraps an `int` bitmask but enforces that only
values of type `Enum` are combined into it.  It prevents the classic C++ mistake of
accidentally ORing unrelated enumerations.

### 5.1 The Problem QFlags Solves

```cpp
// Without QFlags — unsafe:
int perms = FileHandler::ReadOnly | Qt::LeftButton;  // compiles! Logical error.

// With QFlags — caught at compile time:
FileHandler::Permissions perms =
    FileHandler::ReadOnly | Qt::LeftButton;  // ← compile error
```

### 5.2 Q_DECLARE_FLAGS Macro

```cpp
// Always pair with Q_DECLARE_FLAGS immediately after the enum:
enum Permission { ReadOnly = 0x01, WriteOnly = 0x02, Execute = 0x04 };
Q_DECLARE_FLAGS(Permissions, Permission)
//              ^^^^^^^^^^^  ^^^^^^^^^
//              typedef name  enum name
```

This is equivalent to:
```cpp
typedef QFlags<Permission> Permissions;
```

### 5.3 Q_DECLARE_OPERATORS_FOR_FLAGS

To allow the `|` operator to return `QFlags<Enum>` rather than `int` outside of a
class scope, add this in the same header (outside the class):

```cpp
Q_DECLARE_OPERATORS_FOR_FLAGS(FileHandler::Permissions)
```

Without it, `FileHandler::ReadOnly | FileHandler::Execute` returns an `int`.

### 5.4 Complete Self-Contained Example

```cpp
// window_flags_demo.h
#ifndef WINDOWFLAGSDEMO_H
#define WINDOWFLAGSDEMO_H

#include <QObject>
#include <QFlags>

class WindowOptions : public QObject
{
    Q_OBJECT

public:
    enum Option {
        NoOption        = 0x00,
        Resizable       = 0x01,
        Closable        = 0x02,
        Maximizable     = 0x04,
        Minimizable     = 0x08,
        AlwaysOnTop     = 0x10,
        Frameless       = 0x20
    };
    Q_DECLARE_FLAGS(Options, Option)
    Q_FLAG(Options)

    explicit WindowOptions(QObject *parent = nullptr);

    // Fluent API using QFlags<>
    WindowOptions &setOption(Option opt, bool enabled = true);
    bool           hasOption(Option opt) const;
    Options        options()             const;

    void dump() const;

private:
    Options m_opts { Resizable | Closable };  // default flags
};

Q_DECLARE_OPERATORS_FOR_FLAGS(WindowOptions::Options)

#endif // WINDOWFLAGSDEMO_H
```

```cpp
// window_flags_demo.cpp
#include "window_flags_demo.h"
#include <QMetaEnum>
#include <QDebug>

WindowOptions::WindowOptions(QObject *parent) : QObject(parent) {}

WindowOptions &WindowOptions::setOption(Option opt, bool enabled)
{
    if (enabled)
        m_opts |= opt;   // set bit
    else
        m_opts &= ~opt;  // clear bit
    return *this;
}

bool WindowOptions::hasOption(Option opt) const
{
    return m_opts.testFlag(opt);   // QFlags<>::testFlag()
}

WindowOptions::Options WindowOptions::options() const
{
    return m_opts;
}

void WindowOptions::dump() const
{
    QMetaEnum me = QMetaEnum::fromType<Options>();
    qDebug() << "Active options:"
             << me.valueToKeys(static_cast<int>(m_opts));
}
```

```cpp
// main.cpp
#include "window_flags_demo.h"
#include <QDebug>

int main()
{
    WindowOptions wo;

    wo.setOption(WindowOptions::AlwaysOnTop)
      .setOption(WindowOptions::Maximizable)
      .setOption(WindowOptions::Frameless);

    wo.dump();
    // Output: Active options: "Resizable|Closable|Maximizable|AlwaysOnTop|Frameless"

    qDebug() << "Has Resizable?  " << wo.hasOption(WindowOptions::Resizable);
    qDebug() << "Has Minimizable?" << wo.hasOption(WindowOptions::Minimizable);
    // Output:
    //   Has Resizable?   true
    //   Has Minimizable? false

    // Remove a flag:
    wo.setOption(WindowOptions::Frameless, false);
    wo.dump();
    // Output: Active options: "Resizable|Closable|Maximizable|AlwaysOnTop"

    return 0;
}
```

### 5.5 QFlags<> Bitfield Layout

```
  Options value (8-bit representation):
  ┌───┬───┬───┬───┬───┬───┬───┬───┐
  │ 7 │ 6 │ 5 │ 4 │ 3 │ 2 │ 1 │ 0 │  bit position
  ├───┼───┼───┼───┼───┼───┼───┼───┤
  │ 0 │ 0 │ 1 │ 1 │ 0 │ 1 │ 1 │ 1 │  value = 0x37
  └───┴───┴───┴───┴───┴───┴───┴───┘
        │   │       │   │   │
        │   │       │   │   └── Resizable   (0x01)
        │   │       │   └────── Closable    (0x02)
        │   │       └────────── Maximizable (0x04)
        │   └────────────────── AlwaysOnTop (0x10)
        └────────────────────── Frameless   (0x20)
```

---

## 6. Q_NAMESPACE and Q_ENUM_NS / Q_FLAG_NS

For enums that do not belong to a class, Qt provides namespace-level registration
using `Q_NAMESPACE` plus `Q_ENUM_NS` / `Q_FLAG_NS`.

### 6.1 Why Use Q_NAMESPACE?

```
  Without Q_NAMESPACE          With Q_NAMESPACE
  ─────────────────────        ─────────────────────────────────────────
  namespace AppTypes {         namespace AppTypes {
    enum Color { ... };            Q_NAMESPACE
  }                              enum Color { ... };
  // Not accessible in QML        Q_ENUM_NS(Color)
  // No QMetaEnum support       }
                               // Fully accessible in QML & meta-object
```

### 6.2 Complete Example

```cpp
// app_types.h
#ifndef APPTYPES_H
#define APPTYPES_H

#include <QObject>    // needed for Q_NAMESPACE

namespace AppTypes
{
    Q_NAMESPACE   // ← must come first inside the namespace

    // ── Scoped enum for log levels ────────────────────────────────────────
    enum class LogLevel {
        Trace   = 0,
        Debug   = 1,
        Info    = 2,
        Warning = 3,
        Error   = 4,
        Fatal   = 5
    };
    Q_ENUM_NS(LogLevel)

    // ── Bitfield enum for log output targets ─────────────────────────────
    enum LogTarget {
        NoTarget    = 0x00,
        Console     = 0x01,
        File        = 0x02,
        Network     = 0x04,
        Database    = 0x08
    };
    Q_DECLARE_FLAGS(LogTargets, LogTarget)
    Q_FLAG_NS(LogTargets)

} // namespace AppTypes

Q_DECLARE_OPERATORS_FOR_FLAGS(AppTypes::LogTargets)

#endif // APPTYPES_H
```

```cpp
// logger.cpp
#include "app_types.h"
#include <QMetaEnum>
#include <QDebug>

void demonstrateNamespaceEnum()
{
    // ── Q_ENUM_NS introspection ───────────────────────────────────────────
    QMetaEnum levelEnum = QMetaEnum::fromType<AppTypes::LogLevel>();
    qDebug() << "Enum scope:" << levelEnum.scope();    // "AppTypes"
    qDebug() << "Enum name: " << levelEnum.name();     // "LogLevel"

    const char *key = levelEnum.valueToKey(
        static_cast<int>(AppTypes::LogLevel::Warning));
    qDebug() << "Level 3 is:" << key;                  // "Warning"

    // ── Q_FLAG_NS introspection ───────────────────────────────────────────
    QMetaEnum targetEnum = QMetaEnum::fromType<AppTypes::LogTargets>();
    int combo = AppTypes::Console | AppTypes::File | AppTypes::Network;
    qDebug() << "Targets:" << targetEnum.valueToKeys(combo);
    // Output: Targets: "Console|File|Network"
}
```

### 6.3 Q_NAMESPACE Architecture

```
  namespace AppTypes
  ┌─────────────────────────────────────────────────────────────┐
  │  Q_NAMESPACE                                                │
  │    └── MOC generates: extern const QMetaObject staticMeta  │
  │                                                             │
  │  enum class LogLevel { ... }                                │
  │  Q_ENUM_NS(LogLevel)                                        │
  │    └── Registers LogLevel into staticMeta                   │
  │                                                             │
  │  enum LogTarget { ... }                                     │
  │  Q_DECLARE_FLAGS(LogTargets, LogTarget)                     │
  │  Q_FLAG_NS(LogTargets)                                      │
  │    └── Registers LogTargets as flag type into staticMeta    │
  └─────────────────────────────────────────────────────────────┘
                │
                ▼
  QMetaObject::staticMetaObject  ←  accessible via
  AppTypes::staticMetaObject        QMetaEnum::fromType<>()
```

---

## 7. Meta-Object Introspection at Runtime

### 7.1 Iterating All Registered Enums of a Class

```cpp
// introspect.cpp
#include "network_manager.h"
#include <QMetaObject>
#include <QMetaEnum>
#include <QDebug>

void printAllEnums(const QMetaObject &mo)
{
    qDebug() << "=== Enums in" << mo.className() << "===";

    for (int i = 0; i < mo.enumeratorCount(); ++i) {
        QMetaEnum me = mo.enumerator(i);

        qDebug() << "\nEnum:" << me.name()
                 << "  isFlag:" << me.isFlag()
                 << "  scope:" << me.scope();

        for (int j = 0; j < me.keyCount(); ++j) {
            qDebug() << QString("  %-20s = %d")
                            .arg(me.key(j))
                            .arg(me.value(j));
        }
    }
}

int main()
{
    printAllEnums(NetworkManager::staticMetaObject);
    return 0;
}
```

```
  === Enums in NetworkManager ===

  Enum: Status   isFlag: false   scope: NetworkManager
    Disconnected         = 0
    Connecting           = 1
    Connected            = 2
    Error                = 3

  Enum: Protocol   isFlag: false   scope: NetworkManager
    Http                 = 0
    Https                = 1
    Ftp                  = 2
    Ssh                  = 3
```

### 7.2 QVariant Round-Trip with Q_ENUM

```cpp
// variant_roundtrip.cpp
#include "network_manager.h"
#include <QVariant>
#include <QDebug>

int main()
{
    NetworkManager::Status s = NetworkManager::Status::Connected;

    // ── Store enum in QVariant ────────────────────────────────────────────
    QVariant v = QVariant::fromValue(s);

    qDebug() << "Type name:" << v.typeName();
    // Output: Type name: NetworkManager::Status

    // ── Retrieve typed value ──────────────────────────────────────────────
    NetworkManager::Status recovered = v.value<NetworkManager::Status>();
    qDebug() << "Recovered == Connected:"
             << (recovered == NetworkManager::Status::Connected);
    // Output: Recovered == Connected: true

    // ── String conversion via QVariant ────────────────────────────────────
    QVariant asString = v.toString();
    qDebug() << "As string:" << asString;
    // Output: As string: "Connected"

    return 0;
}
```

---

## 8. Exposing Enums and Flags to QML

### 8.1 QML Registration (Qt 6)

```cpp
// app_enums.h  — Qt 6 approach with QML_ELEMENT
#ifndef APPENUMS_H
#define APPENUMS_H

#include <QObject>
#include <QtQml/qqml.h>

class AppEnums : public QObject
{
    Q_OBJECT
    QML_ELEMENT           // makes the class available as "AppEnums" in QML
    QML_SINGLETON         // optional: single instance accessible in all QML files

public:
    enum class Theme {
        Light  = 0,
        Dark   = 1,
        System = 2
    };
    Q_ENUM(Theme)

    enum Alignment {
        Left   = 0x01,
        Center = 0x02,
        Right  = 0x04,
        Top    = 0x08,
        Bottom = 0x10
    };
    Q_DECLARE_FLAGS(Alignments, Alignment)
    Q_FLAG(Alignments)

    explicit AppEnums(QObject *parent = nullptr);
    static AppEnums *create(QQmlEngine *, QJSEngine *) {
        return new AppEnums();
    }
};

Q_DECLARE_OPERATORS_FOR_FLAGS(AppEnums::Alignments)

#endif // APPENUMS_H
```

```cpp
// main.cpp (Qt 6 QML app)
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "app_enums.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Qt 6: registration happens automatically via QML_ELEMENT.
    // For older approaches or manual registration:
    // qmlRegisterUncreatableType<AppEnums>("com.myapp", 1, 0,
    //     "AppEnums", "Use as enum namespace only");

    QQmlApplicationEngine engine;
    engine.load(QUrl("qrc:/main.qml"));
    return app.exec();
}
```

### 8.2 Using Registered Enums in QML

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import com.myapp 1.0   // imports AppEnums (if using qmlRegisterUncreatableType)

ApplicationWindow {
    visible: true
    width: 640
    height: 480

    property int currentTheme: AppEnums.Theme.Dark  // ← access enum by name

    Rectangle {
        color: currentTheme === AppEnums.Theme.Dark ? "#1e1e1e" : "#ffffff"

        Text {
            text: {
                switch (currentTheme) {
                    case AppEnums.Theme.Light:  return "Light Theme"
                    case AppEnums.Theme.Dark:   return "Dark Theme"
                    case AppEnums.Theme.System: return "System Theme"
                    default: return "Unknown"
                }
            }
        }
    }
}
```

### 8.3 QML Enum Accessibility Diagram

```
  C++ Side                      QML Side
  ─────────────────────         ──────────────────────────────────────
  class AppEnums                AppEnums.Theme.Light   → 0
    Q_OBJECT                    AppEnums.Theme.Dark    → 1
    QML_ELEMENT                 AppEnums.Theme.System  → 2
    enum class Theme { ... }
    Q_ENUM(Theme)    ──────────────────────────────────────▶ available
                                                             as named
    enum Alignment { ... }                                   constants
    Q_FLAG(Alignments) ────────────────────────────────────▶ in QML
```

---

## 9. Enum Serialization with QDataStream and QDebug

### 9.1 QDebug Output

With `Q_ENUM` registered, `QDebug` automatically prints enum names:

```cpp
#include "network_manager.h"
#include <QDebug>

int main()
{
    NetworkManager::Status s = NetworkManager::Status::Error;
    qDebug() << "Status:" << s;
    // Without Q_ENUM → Status: 3
    // With    Q_ENUM → Status: NetworkManager::Status(Error)

    NetworkManager::Protocol p = NetworkManager::Https;
    qDebug() << "Protocol:" << p;
    // With Q_ENUM → Protocol: NetworkManager::Protocol(Https)

    return 0;
}
```

### 9.2 QDataStream Serialization

```cpp
// serialization.cpp
#include "network_manager.h"
#include <QDataStream>
#include <QBuffer>
#include <QDebug>

int main()
{
    // ── Serialize ─────────────────────────────────────────────────────────
    QBuffer buffer;
    buffer.open(QIODevice::ReadWrite);
    QDataStream out(&buffer);

    NetworkManager::Status status = NetworkManager::Status::Connected;
    out << static_cast<qint32>(status);  // must cast; QDataStream doesn't
                                          // handle enum directly pre-Qt6

    // Qt 6.0+ supports direct enum streaming if Q_ENUM is declared:
    // out << status;   ← works in Qt 6

    // ── Deserialize ───────────────────────────────────────────────────────
    buffer.seek(0);
    QDataStream in(&buffer);
    qint32 raw;
    in >> raw;

    NetworkManager::Status recovered =
        static_cast<NetworkManager::Status>(raw);
    qDebug() << "Deserialized:" << recovered;
    // Output: Deserialized: NetworkManager::Status(Connected)

    return 0;
}
```

### 9.3 JSON Serialization with Enum Names

```cpp
// json_enum.cpp
#include "network_manager.h"
#include <QMetaEnum>
#include <QJsonObject>
#include <QJsonDocument>
#include <QDebug>

// Helper: serialize enum value to its name string
template<typename T>
QString enumToString(T value)
{
    QMetaEnum me = QMetaEnum::fromType<T>();
    return QString::fromLatin1(me.valueToKey(static_cast<int>(value)));
}

// Helper: deserialize enum from name string
template<typename T>
T stringToEnum(const QString &key, bool *ok = nullptr)
{
    QMetaEnum me = QMetaEnum::fromType<T>();
    int val = me.keyToValue(key.toLatin1().constData(), ok);
    return static_cast<T>(val);
}

int main()
{
    // ── Serialize to JSON ─────────────────────────────────────────────────
    QJsonObject obj;
    obj["status"]   = enumToString(NetworkManager::Status::Connecting);
    obj["protocol"] = enumToString(NetworkManager::Https);

    QJsonDocument doc(obj);
    qDebug() << "JSON:" << doc.toJson(QJsonDocument::Compact);
    // Output: JSON: {"protocol":"Https","status":"Connecting"}

    // ── Deserialize from JSON ─────────────────────────────────────────────
    bool ok;
    auto status = stringToEnum<NetworkManager::Status>(
        obj["status"].toString(), &ok);
    qDebug() << "Parsed status:" << status << "ok=" << ok;
    // Output: Parsed status: NetworkManager::Status(Connecting) ok= true

    return 0;
}
```

---

## 10. Advanced Patterns and Best Practices

### 10.1 Q_GADGET — Enums in Non-QObject Value Types

For lightweight types (structs, value classes) that don't inherit `QObject`, use
`Q_GADGET` to enable meta-object features including `Q_ENUM`:

```cpp
// point_type.h
#include <QObject>  // required for Q_GADGET

struct CoordinateInfo
{
    Q_GADGET                   // ← no QObject inheritance needed

    enum class Unit {
        Pixels,
        Millimeters,
        Inches,
        Points
    };
    Q_ENUM(Unit)

    double value { 0.0 };
    Unit   unit  { Unit::Pixels };
};

// Usage:
CoordinateInfo ci { 72.0, CoordinateInfo::Unit::Points };
QMetaEnum me = QMetaEnum::fromType<CoordinateInfo::Unit>();
qDebug() << me.valueToKey(static_cast<int>(ci.unit));  // "Points"
```

### 10.2 Combining Multiple Flag Groups

```cpp
// combined_flags.h
#include <QObject>

class Widget : public QObject
{
    Q_OBJECT

public:
    // Independent flag groups — each needs its own Q_DECLARE_FLAGS + Q_FLAG
    enum EdgeFlag  { NoEdge = 0, Left=1, Right=2, Top=4, Bottom=8 };
    enum StateFlag { Normal=0, Hovered=1, Pressed=2, Disabled=4, Focused=8 };

    Q_DECLARE_FLAGS(Edges,  EdgeFlag)
    Q_DECLARE_FLAGS(States, StateFlag)

    Q_FLAG(Edges)
    Q_FLAG(States)

    explicit Widget(QObject *parent = nullptr);

    Edges  edges()  const { return m_edges; }
    States states() const { return m_states; }

    void setBorder(Edges e)  { m_edges  = e; }
    void setState(States s)  { m_states = s; }

private:
    Edges  m_edges  { NoEdge };
    States m_states { Normal };
};

Q_DECLARE_OPERATORS_FOR_FLAGS(Widget::Edges)
Q_DECLARE_OPERATORS_FOR_FLAGS(Widget::States)
```

```cpp
// main.cpp
int main()
{
    Widget w;
    w.setBorder(Widget::Left | Widget::Right);
    w.setState(Widget::Hovered | Widget::Focused);

    QMetaEnum edgeEnum  = QMetaEnum::fromType<Widget::Edges>();
    QMetaEnum stateEnum = QMetaEnum::fromType<Widget::States>();

    qDebug() << "Borders:"
             << edgeEnum.valueToKeys(static_cast<int>(w.edges()));
    // Output: Borders: "Left|Right"

    qDebug() << "States:"
             << stateEnum.valueToKeys(static_cast<int>(w.states()));
    // Output: States: "Hovered|Focused"

    return 0;
}
```

### 10.3 Q_PROPERTY with Enum and Flag Types

```cpp
// settings.h
#include <QObject>

class Settings : public QObject
{
    Q_OBJECT

    // Q_PROPERTY uses the registered enum type directly
    Q_PROPERTY(Theme      theme      READ theme      WRITE setTheme
               NOTIFY themeChanged)
    Q_PROPERTY(Alignments alignment  READ alignment  WRITE setAlignment
               NOTIFY alignmentChanged)

public:
    enum class Theme { Light, Dark, System };
    Q_ENUM(Theme)

    enum Alignment { Left=1, Center=2, Right=4, Top=8, Bottom=16 };
    Q_DECLARE_FLAGS(Alignments, Alignment)
    Q_FLAG(Alignments)

    explicit Settings(QObject *parent = nullptr);

    Theme      theme()     const { return m_theme; }
    Alignments alignment() const { return m_alignment; }

    void setTheme(Theme t)         { if(m_theme!=t)     { m_theme=t;     emit themeChanged(t); } }
    void setAlignment(Alignments a){ if(m_alignment!=a) { m_alignment=a; emit alignmentChanged(a); } }

signals:
    void themeChanged(Theme);
    void alignmentChanged(Alignments);

private:
    Theme      m_theme     { Theme::System };
    Alignments m_alignment { Center };
};

Q_DECLARE_OPERATORS_FOR_FLAGS(Settings::Alignments)
```

### 10.4 Macro Usage Summary

```
  Situation                              Macro(s) to use
  ─────────────────────────────────────  ──────────────────────────────────────
  Enum inside QObject/Q_GADGET class     Q_ENUM(EnumName)
  Flags inside QObject/Q_GADGET class    Q_DECLARE_FLAGS(FlagsName, EnumName)
                                         Q_FLAG(FlagsName)
  Enum inside a plain namespace          Q_NAMESPACE  (in the namespace)
                                         Q_ENUM_NS(EnumName)
  Flags inside a plain namespace         Q_NAMESPACE  (in the namespace)
                                         Q_DECLARE_FLAGS(FlagsName, EnumName)
                                         Q_FLAG_NS(FlagsName)
  Enable | operator outside class        Q_DECLARE_OPERATORS_FOR_FLAGS(Scope::FlagsName)
  Expose to QML (Qt 6)                   QML_ELEMENT on the containing class
  Expose to QML (Qt 5)                   qmlRegisterUncreatableType<Class>(...)
```

### 10.5 Common Pitfalls

```
  ✗  Pitfall                             ✓  Fix
  ────────────────────────────────────   ──────────────────────────────────────
  Q_ENUM before enum definition          Always place Q_ENUM after the enum
  Q_ENUM on a non-power-of-two bitmask   Use Q_FLAG for bitmasks
  Missing Q_DECLARE_OPERATORS_FOR_FLAGS  Add outside the class/namespace
  Forgetting Q_NAMESPACE                 Required before Q_ENUM_NS/Q_FLAG_NS
  Using int in API instead of QFlags<>   Declare the typedef and use it
  Casting QFlags to int in QDataStream   Use static_cast<qint32>() explicitly
  Q_FLAG without Q_DECLARE_FLAGS first   Q_DECLARE_FLAGS must precede Q_FLAG
```

---

## 11. Summary

Qt's enumeration macros form a layered system that progressively enriches plain C++
enums with runtime capabilities:

```
  Layer 0 — Plain C++ enum
  ┌─────────────────────────────────────────────────────────────────────┐
  │  enum Color { Red, Green, Blue };                                   │
  │  → Only compile-time type safety. No runtime name, no QVariant.    │
  └─────────────────────────────────────────────────────────────────────┘
                              │  add Q_ENUM / Q_ENUM_NS
                              ▼
  Layer 1 — Meta-object registered enum
  ┌─────────────────────────────────────────────────────────────────────┐
  │  Q_ENUM(Color)                                                      │
  │  → valueToKey / keyToValue, QDebug names, QVariant round-trip,     │
  │    QML access                                                       │
  └─────────────────────────────────────────────────────────────────────┘
                              │  add Q_DECLARE_FLAGS + Q_FLAG
                              ▼
  Layer 2 — Type-safe bitfield (QFlags<>)
  ┌─────────────────────────────────────────────────────────────────────┐
  │  Q_DECLARE_FLAGS(Colors, Color)                                     │
  │  Q_FLAG(Colors)                                                     │
  │  → Safe | operator, testFlag(), valueToKeys / keysToValue,         │
  │    compile-time protection against mixing unrelated enums           │
  └─────────────────────────────────────────────────────────────────────┘
                              │  add Q_NAMESPACE or Q_GADGET
                              ▼
  Layer 3 — Namespace / value-type scoped
  ┌─────────────────────────────────────────────────────────────────────┐
  │  Q_NAMESPACE + Q_ENUM_NS / Q_FLAG_NS  (for namespaces)             │
  │  Q_GADGET    + Q_ENUM / Q_FLAG        (for value structs)          │
  │  → All Layer-1 and Layer-2 features without QObject overhead       │
  └─────────────────────────────────────────────────────────────────────┘
```

### Key Takeaways

- **Always use `Q_ENUM`** (never just a plain enum) inside `QObject`/`Q_GADGET` classes
  when the enum is part of the public interface.
- **Always use `Q_FLAG`** (not `Q_ENUM`) for enums whose values are combined with `|`.
- **Always pair `Q_FLAG` with `Q_DECLARE_FLAGS`** and add
  `Q_DECLARE_OPERATORS_FOR_FLAGS` at the header's global scope.
- **Use `Q_NAMESPACE` + `Q_ENUM_NS`/`Q_FLAG_NS`** to avoid forcing enums into classes
  solely for the sake of meta-object registration.
- **`QFlags<T>`** provides compile-time safety: ORing unrelated enums becomes a
  type error, not a silent logic bug.
- Registered enums integrate seamlessly with `QVariant`, `QDebug`, `Q_PROPERTY`,
  `QDataStream` (with cast), and **QML** without any additional boilerplate beyond
  the macros shown above.

---

*Document covers Qt 5.12+ and Qt 6.x. Qt 6 additions include direct enum streaming
in `QDataStream` and the `QML_ELEMENT` / `QML_SINGLETON` registration macros.*