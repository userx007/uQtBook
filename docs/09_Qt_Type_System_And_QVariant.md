# 09. Qt Type System & QVariant

- **ASCII diagrams** throughout — including the QVariant memory layout, type conversion graph, the meta-type registry table, direct vs. queued connection flow, and the big-picture architecture diagram at the end.
- **`Q_DECLARE_METATYPE`** — requirements, a custom `SensorReading` struct, and templated types like `QVector<double>`.
- **`qRegisterMetaType()`** — the compile-time vs. runtime distinction table, registering for queued connections, type aliases, and the `Q_GADGET` pattern.
- **Packing/unpacking** — all four packing methods and four unpacking strategies, including safe patterns with `canConvert()` and type checks.
- **`QVariantMap`** — as a config bag, message/event envelope carrier, plugin argument map, and JSON round-trip partner.
- **`QVariantList` / `QVariantHash`** — comparison table and usage examples.
- **Cross-thread signals** — full producer/consumer example showing why `qRegisterMetaType` is mandatory for queued connections.
- **Advanced patterns** — `QDataStream` streaming operators, equality comparison, and practical design patterns.
- **Pitfall guide** and **summary table** for quick reference.

---

## Table of Contents

1. [Overview](#1-overview)
2. [The Qt Meta-Object Type System](#2-the-qt-meta-object-type-system)
3. [QVariant — The Universal Value Container](#3-qvariant--the-universal-value-container)
4. [Registering Custom Types with Q_DECLARE_METATYPE](#4-registering-custom-types-with-q_declare_metatype)
5. [Runtime Registration with qRegisterMetaType()](#5-runtime-registration-with-qregistermetatype)
6. [Packing and Unpacking QVariant](#6-packing-and-unpacking-qvariant)
7. [QVariantMap as a Generic Data Carrier](#7-qvariantmap-as-a-generic-data-carrier)
8. [QVariantList and QVariantHash](#8-qvariantlist-and-qvarianthash)
9. [Type Conversion and canConvert()](#9-type-conversion-and-canconvert)
10. [QVariant in Signals and Slots](#10-qvariant-in-signals-and-slots)
11. [Advanced: Custom Types in QVariant](#11-advanced-custom-types-in-qvariant)
12. [Practical Patterns and Best Practices](#12-practical-patterns-and-best-practices)
13. [Summary](#13-summary)

---

## 1. Overview

Qt's **type system** extends C++'s native type system with a powerful runtime reflection
and introspection layer, built on top of the **Meta-Object Compiler (MOC)**. At the heart
of this system sits `QVariant` — a discriminated union that can hold a value of almost
any type, look it up by name at runtime, and participate in Qt's signal/slot machinery
and property system.

```
  C++ Native Types          Qt Built-in Types         User Custom Types
  +--------------+          +----------------+         +----------------+
  | int          |          | QString        |         | MyStruct       |
  | double       |  ====>   | QPoint         |  ====>  | SensorReading  |
  | bool         |  QMeta   | QColor         |  Reg.   | NetworkPacket  |
  | float        |  Type    | QDateTime      |         | ...            |
  +--------------+  System  +----------------+         +----------------+
         |                         |                          |
         +-------------------------+--------------------------+
                                   |
                             +----------+
                             | QVariant |   <-- holds ANY of the above
                             +----------+
```

**Why does this matter?**

- `QVariant` enables **type-safe generic containers** without templates at the call site.
- It powers Qt's **property system** (`Q_PROPERTY`), **model/view** (`QAbstractItemModel`),
  **QSettings**, **JSON/XML parsers**, and **database (QtSql)** layers.
- Registering custom types with the meta-type system allows them to be used across
  thread boundaries in **queued connections**, stored in `QSettings`, and inspected at
  runtime by name.

---

## 2. The Qt Meta-Object Type System

Every type known to Qt has an integer **type ID** (`QMetaType::Type` enum or a dynamic
integer for custom types). The system maps between:

```
  Type Name (string)  <--->  Type ID (int)  <--->  Actual C++ type
  "int"               <--->  2              <--->  int
  "QString"           <--->  10             <--->  QString
  "MyStruct"          <--->  1024+          <--->  MyStruct
```

```
  QMetaType Registry (internal)
  +--------------------------------------------+
  |  ID  |  Name        |  sizeof | Operations |
  +------+--------------+---------+------------|
  |   2  | "int"        |    4    | copy/dtor  |
  |  10  | "QString"    |   32    | copy/dtor  |
  |  25  | "QDateTime"  |   ?     | copy/dtor  |
  | 1024 | "MyStruct"   |   ?     | copy/dtor  |
  +--------------------------------------------+
```

### Querying the Type System

```cpp
#include <QMetaType>
#include <QDebug>

void exploreMetaTypes() {
    // Get type ID from name
    int id = QMetaType::type("QString");        // returns 10
    qDebug() << "QString type ID:" << id;

    // Get type name from ID
    const char* name = QMetaType::typeName(id); // returns "QString"
    qDebug() << "Name for ID 10:" << name;

    // Check if a type is registered
    bool known = QMetaType::isRegistered(id);
    qDebug() << "Is registered:" << known;

    // Check if a type name is registered
    bool byName = (QMetaType::type("MyCustomType") != QMetaType::UnknownType);
    qDebug() << "MyCustomType registered:" << byName;
}
```

---

## 3. QVariant — The Universal Value Container

`QVariant` is Qt's equivalent of a dynamically-typed variable. Internally it stores:
- A **type tag** (the meta-type ID)
- A **value buffer** (either inline for small PODs or heap-allocated for larger objects)
- **Reference counting** for shared data

```
  QVariant Memory Layout (conceptual)
  +----------------------------------+
  |  type_id  : int       (4 bytes)  |
  +----------------------------------+
  |  is_null  : bool      (1 byte)   |
  +----------------------------------+
  |  data buffer (union):            |
  |  +----------------------------+  |
  |  |  b  : bool                 |  |  <-- small types stored inline
  |  |  i  : int                  |  |
  |  |  ll : long long            |  |
  |  |  ptr: void*                |  |  <-- large types heap-allocated
  |  +----------------------------+  |
  +----------------------------------+
```

### Basic Construction and Access

```cpp
#include <QVariant>
#include <QString>
#include <QDebug>

void basicQVariant() {
    // Constructing QVariant from various types
    QVariant v1(42);                     // int
    QVariant v2(3.14);                   // double
    QVariant v3(true);                   // bool
    QVariant v4(QString("Hello Qt"));    // QString
    QVariant v5;                         // null/invalid variant

    // Querying type
    qDebug() << v1.typeName();           // "int"
    qDebug() << v4.typeName();           // "QString"
    qDebug() << v5.isNull();             // true
    qDebug() << v5.isValid();            // false

    // Extracting values — must match type or use conversion
    int    n = v1.toInt();               // 42
    double d = v2.toDouble();            // 3.14
    bool   b = v3.toBool();              // true
    QString s = v4.toString();           // "Hello Qt"

    qDebug() << n << d << b << s;

    // Type checking before extraction
    if (v1.type() == QVariant::Int) {
        qDebug() << "v1 is an int:" << v1.toInt();
    }
}
```

---

## 4. Registering Custom Types with Q_DECLARE_METATYPE

To store a **user-defined type** inside a `QVariant`, Qt must know how to copy and
destroy it. The macro `Q_DECLARE_METATYPE(T)` does this at **compile time** by
specialising the `QMetaTypeId<T>` template.

### Requirements for Q_DECLARE_METATYPE

```
  For Q_DECLARE_METATYPE(T) to work, T must have:

  +-----------------------------+
  |  public default constructor |
  |  public copy constructor    |
  |  public destructor          |
  +-----------------------------+
```

### Example: Declaring a Custom Struct

```cpp
// --- sensor_reading.h ---

#include <QMetaType>
#include <QString>
#include <QDateTime>

struct SensorReading {
    QString  sensorId;
    double   value;
    QString  unit;
    QDateTime timestamp;

    SensorReading() : value(0.0) {}  // default constructor required

    SensorReading(const QString& id, double val, const QString& u)
        : sensorId(id), value(val), unit(u),
          timestamp(QDateTime::currentDateTimeUtc())
    {}
};

// Must be placed OUTSIDE any namespace at global scope (or in same namespace)
// and after the struct definition.
Q_DECLARE_METATYPE(SensorReading)
```

```cpp
// --- main.cpp ---

#include "sensor_reading.h"
#include <QVariant>
#include <QDebug>

int main() {
    SensorReading r("TEMP-01", 23.7, "Celsius");

    // Wrap in QVariant using QVariant::fromValue<T>()
    QVariant v = QVariant::fromValue(r);

    qDebug() << "Type name:" << v.typeName();  // "SensorReading"
    qDebug() << "Is valid: " << v.isValid();   // true

    // Extract back: use value<T>()
    SensorReading extracted = v.value<SensorReading>();
    qDebug() << "Sensor:"  << extracted.sensorId;
    qDebug() << "Reading:" << extracted.value << extracted.unit;

    return 0;
}
```

### Q_DECLARE_METATYPE with Templates

For templated types, you must provide a unique name:

```cpp
#include <QVector>
#include <QMetaType>

// Declare a specialisation for QVector<double>
Q_DECLARE_METATYPE(QVector<double>)
Q_DECLARE_METATYPE(QVector<int>)
Q_DECLARE_METATYPE(QVector<QString>)

void templateMetaTypes() {
    QVector<double> readings = {1.1, 2.2, 3.3, 4.4};
    QVariant v = QVariant::fromValue(readings);

    qDebug() << v.typeName();  // "QVector<double>"

    QVector<double> back = v.value<QVector<double>>();
    qDebug() << back;          // QVector(1.1, 2.2, 3.3, 4.4)
}
```

---

## 5. Runtime Registration with qRegisterMetaType()

`Q_DECLARE_METATYPE` alone is sufficient for storing in `QVariant` within the same
thread. However, to use a type in **queued signal/slot connections** (across threads)
or with `QObject::property()`, you must also call `qRegisterMetaType<T>()` at
**runtime**, typically in `main()` or in a static initialiser.

```
  Q_DECLARE_METATYPE vs qRegisterMetaType

  Q_DECLARE_METATYPE(T)          qRegisterMetaType<T>()
  +-------------------------+    +-------------------------------+
  | Compile-time            |    | Runtime                       |
  | Enables QVariant usage  |    | Enables queued connections    |
  | Enables value<T>()      |    | Enables QObject::setProperty  |
  | No dynamic lookup       |    | Registers name in type table  |
  +-------------------------+    +-------------------------------+
         Both are often needed together!
```

### Registering for Queued Connections

```cpp
// --- network_packet.h ---

#include <QByteArray>
#include <QString>
#include <QMetaType>

struct NetworkPacket {
    quint32    sequenceNumber;
    QByteArray payload;
    QString    sourceAddress;

    NetworkPacket() : sequenceNumber(0) {}
};

Q_DECLARE_METATYPE(NetworkPacket)
```

```cpp
// --- main.cpp ---

#include <QCoreApplication>
#include <QMetaType>
#include "network_packet.h"
#include "packet_processor.h"

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    // Register BEFORE any threads are created or connections made
    qRegisterMetaType<NetworkPacket>("NetworkPacket");

    // Also register pointer variant if needed across threads
    qRegisterMetaType<NetworkPacket*>("NetworkPacket*");

    // Now queued (cross-thread) connections using NetworkPacket work:
    // connect(producer, &Producer::packetReady,
    //         consumer,  &Consumer::processPacket,
    //         Qt::QueuedConnection);   // <-- requires runtime registration

    PacketProcessor processor;
    processor.start();

    return app.exec();
}
```

### Registering a Type Alias

```cpp
// You can register the same type under multiple names
qRegisterMetaType<QList<int>>("QList<int>");
qRegisterMetaType<QList<int>>("IntList");   // alias

// Now both names resolve to the same type ID
int id1 = QMetaType::type("QList<int>");
int id2 = QMetaType::type("IntList");
qDebug() << (id1 == id2);  // true
```

### Self-Registering Pattern (using Q_GADGET)

For classes with Qt meta-object capabilities but without `QObject` overhead:

```cpp
class Config {
    Q_GADGET                        // enables meta-object features without QObject
    Q_PROPERTY(QString host MEMBER m_host)
    Q_PROPERTY(int port    MEMBER m_port)

public:
    Config() : m_port(8080) {}

    QString m_host{"localhost"};
    int     m_port;
};

Q_DECLARE_METATYPE(Config)

// In registration:
void registerTypes() {
    qRegisterMetaType<Config>("Config");
}
```

---

## 6. Packing and Unpacking QVariant

### Packing (Storing Values)

```cpp
#include <QVariant>
#include <QPoint>
#include <QColor>
#include <QDateTime>

void packingExamples() {
    // ---- Method 1: Constructor (for built-in Qt types) ----
    QVariant v_int      (100);
    QVariant v_double   (2.718281828);
    QVariant v_string   (QString("pack me"));
    QVariant v_bool     (false);
    QVariant v_bytearray(QByteArray("\x01\x02\x03", 3));

    // ---- Method 2: QVariant::fromValue<T>() (universal) ----
    QPoint  pt(10, 20);
    QColor  col(Qt::red);

    QVariant v_point = QVariant::fromValue(pt);
    QVariant v_color = QVariant::fromValue(col);

    // ---- Method 3: Assignment operator ----
    QVariant v;
    v = 42;                              // int
    v = QString("reassigned");           // now a QString
    v = QDateTime::currentDateTime();    // now a QDateTime

    // ---- Method 4: setValue<T>() ----
    QVariant v2;
    v2.setValue(QPoint(5, 10));
    v2.setValue(3.14f);   // replaces previous value
}
```

### Unpacking (Retrieving Values)

```cpp
void unpackingExamples() {
    QVariant v(QString("42"));

    // ---- Method 1: Explicit conversion methods ----
    // These apply type coercion where possible:
    QString str  = v.toString();     // "42"
    int     i    = v.toInt();        // 42   (string -> int conversion)
    double  d    = v.toDouble();     // 42.0 (string -> double conversion)
    bool    b    = v.toBool();       // true (non-empty string)

    qDebug() << str << i << d << b;

    // ---- Method 2: value<T>() — no conversion, strict type match ----
    QVariant v2 = QVariant::fromValue(QPoint(3, 7));

    QPoint pt   = v2.value<QPoint>(); // correct: returns QPoint(3, 7)
    QString bad = v2.value<QString>(); // wrong type: returns default QString()

    qDebug() << pt;   // QPoint(3, 7)
    qDebug() << bad;  // ""

    // ---- Method 3: Safe unpacking with type check ----
    QVariant v3(99);

    if (v3.type() == QVariant::Int) {
        int safe = v3.toInt();
        qDebug() << "Safe int:" << safe;
    }

    // ---- Method 4: canConvert<T>() before converting ----
    QVariant v4("3.14");
    if (v4.canConvert<double>()) {
        double safeDouble = v4.toDouble();
        qDebug() << "Converted double:" << safeDouble;
    }
}
```

### Unpacking Custom Types

```cpp
// Using the SensorReading struct from earlier
void customTypeUnpack() {
    SensorReading original("HUM-03", 65.2, "%RH");
    QVariant v = QVariant::fromValue(original);

    // value<T>() is the correct way for custom types
    if (v.canConvert<SensorReading>()) {
        SensorReading r = v.value<SensorReading>();
        qDebug() << r.sensorId << r.value << r.unit;
    }

    // Attempting wrong type returns default-constructed value
    SensorReading wrong = QVariant(42).value<SensorReading>();
    // wrong.sensorId == ""  (default-constructed)
    // wrong.value    == 0.0
}
```

---

## 7. QVariantMap as a Generic Data Carrier

`QVariantMap` is `typedef QMap<QString, QVariant>`. It acts as a heterogeneous,
dictionary-style container — essentially a **JSON object** in Qt's type system.
It is widely used for configuration, message passing, serialisation, and as a
flexible record type.

```
  QVariantMap  (like a JSON object / Python dict with typed values)

  +-----------+          +------------------+
  | "name"    |  ------> | QVariant(QString)|  "Alice"
  | "age"     |  ------> | QVariant(int)    |  30
  | "score"   |  ------> | QVariant(double) |  98.5
  | "active"  |  ------> | QVariant(bool)   |  true
  | "tags"    |  ------> | QVariant(QList)  |  ["admin","user"]
  +-----------+          +------------------+
  (QMap<QString,QVariant>)
```

### Building a QVariantMap

```cpp
#include <QVariantMap>
#include <QVariantList>
#include <QDebug>

QVariantMap buildUserRecord(const QString& name, int age,
                             double score, bool active) {
    QVariantMap record;

    record["name"]   = name;
    record["age"]    = age;
    record["score"]  = score;
    record["active"] = active;

    // Nested list
    QVariantList tags;
    tags << "user" << "verified";
    record["tags"] = tags;

    // Nested map
    QVariantMap address;
    address["street"] = QString("Main St 1");
    address["city"]   = QString("Wetzlar");
    address["zip"]    = QString("35578");
    record["address"] = address;

    return record;
}

void printUserRecord(const QVariantMap& rec) {
    qDebug() << "Name:  " << rec["name"].toString();
    qDebug() << "Age:   " << rec["age"].toInt();
    qDebug() << "Score: " << rec["score"].toDouble();
    qDebug() << "Active:" << rec["active"].toBool();

    // Unpack nested list
    QVariantList tags = rec["tags"].toList();
    for (const QVariant& tag : tags) {
        qDebug() << "  Tag:" << tag.toString();
    }

    // Unpack nested map
    QVariantMap addr = rec["address"].toMap();
    qDebug() << "City:" << addr["city"].toString();
}
```

### QVariantMap as a Message/Event Carrier

A common Qt pattern is passing `QVariantMap` through signals as a generic,
schema-flexible message envelope:

```cpp
// --- event_bus.h ---
#include <QObject>
#include <QVariantMap>

class EventBus : public QObject {
    Q_OBJECT
public:
    explicit EventBus(QObject* parent = nullptr) : QObject(parent) {}

    void publish(const QString& eventType, const QVariantMap& data) {
        QVariantMap envelope;
        envelope["type"]      = eventType;
        envelope["timestamp"] = QDateTime::currentMSecsSinceEpoch();
        envelope["data"]      = data;
        emit eventPublished(envelope);
    }

signals:
    void eventPublished(const QVariantMap& envelope);
};
```

```cpp
// --- handler usage ---
#include "event_bus.h"

class DashboardWidget : public QObject {
    Q_OBJECT
public slots:
    void onEvent(const QVariantMap& envelope) {
        QString type = envelope["type"].toString();
        QVariantMap data = envelope["data"].toMap();

        if (type == "temperature_update") {
            double temp = data["value"].toDouble();
            QString unit = data["unit"].toString();
            qDebug() << "Temperature:" << temp << unit;
        }
        else if (type == "user_login") {
            QString user = data["username"].toString();
            qDebug() << "User logged in:" << user;
        }
    }
};

// In main or wherever events are triggered:
void sendEvents(EventBus& bus) {
    QVariantMap tempData;
    tempData["value"] = 21.5;
    tempData["unit"]  = "Celsius";
    bus.publish("temperature_update", tempData);

    QVariantMap loginData;
    loginData["username"] = "alice";
    loginData["role"]     = "admin";
    bus.publish("user_login", loginData);
}
```

### Iterating a QVariantMap

```cpp
void iterateMap(const QVariantMap& map) {
    // Range-based for on (key, value) pairs
    for (auto it = map.constBegin(); it != map.constEnd(); ++it) {
        qDebug() << it.key() << "=>" << it.value().typeName()
                 << ":" << it.value().toString();
    }

    // Check for key existence
    if (map.contains("name")) {
        qDebug() << "Name is:" << map.value("name").toString();
    }

    // Safe access with default
    int port = map.value("port", QVariant(8080)).toInt();
    qDebug() << "Port:" << port;
}
```

---

## 8. QVariantList and QVariantHash

Beyond `QVariantMap`, Qt provides two more variant containers:

| Container       | Typedef                          | Ordered | Key type |
|-----------------|----------------------------------|---------|----------|
| `QVariantList`  | `QList<QVariant>`                | Yes     | Index    |
| `QVariantMap`   | `QMap<QString, QVariant>`        | Yes     | QString  |
| `QVariantHash`  | `QHash<QString, QVariant>`       | No      | QString  |

```
  QVariantList — ordered heterogeneous sequence
  +-------+-------+----------+---------+---------+
  | [0]   | [1]   | [2]      | [3]     | [4]     |
  | "Bob" |  42   | 3.14     | true    | QPoint  |
  | (str) | (int) | (double) | (bool)  | (QPoint)|
  +-------+-------+----------+---------+---------+
```

```cpp
#include <QVariantList>
#include <QVariantHash>

void variantCollections() {
    // ---- QVariantList ----
    QVariantList list;
    list << QString("first") << 2 << 3.0 << true << QPoint(1, 2);

    for (int i = 0; i < list.size(); ++i) {
        qDebug() << i << list[i].typeName() << list[i].toString();
    }

    // Build from QStringList
    QStringList names = {"Alice", "Bob", "Carol"};
    QVariantList nameVariants;
    for (const QString& n : names) {
        nameVariants.append(QVariant(n));
    }

    // ---- QVariantHash — faster lookup, unordered ----
    QVariantHash hash;
    hash.insert("cpu",    "Intel i9");
    hash.insert("ram_gb", 32);
    hash.insert("ssd_tb", 2.0);
    hash.insert("gpu",    QString("RTX 4090"));

    qDebug() << hash["cpu"].toString();        // "Intel i9"
    qDebug() << hash["ram_gb"].toInt();        // 32

    // Checking type before use
    QVariant ramVal = hash.value("ram_gb");
    if (ramVal.type() == QVariant::Int) {
        qDebug() << "RAM:" << ramVal.toInt() << "GB";
    }
}
```

---

## 9. Type Conversion and canConvert()

`QVariant` supports automatic coercion between many compatible types. The conversion
graph for common types looks like this:

```
  QVariant Type Conversion Graph (selected paths)

  bool <--------> int <--------> double <-----> QString
    |               |                              |
    +--------> longlong <-----> uint               |
                    |                              |
               QByteArray <--------------------> QString
                    |
                QDateTime <----> QString
                    |
                  QDate  <----> QString
                  QTime  <----> QString
```

```cpp
#include <QVariant>
#include <QDebug>

void conversionExamples() {
    // String to numeric conversions
    QVariant sv("255");
    qDebug() << sv.canConvert<int>();     // true
    qDebug() << sv.toInt();              // 255
    qDebug() << sv.toDouble();           // 255.0

    QVariant sv2("not_a_number");
    qDebug() << sv2.canConvert<int>();   // true (canConvert doesn't validate!)
    qDebug() << sv2.toInt();             // 0 (conversion fails silently)

    // Use convert() for in-place conversion with success check
    QVariant v("3.14");
    bool ok = v.convert(QMetaType::Double);
    if (ok) {
        qDebug() << "Converted to double:" << v.toDouble();  // 3.14
        qDebug() << "New type:" << v.typeName();             // "double"
    }

    // Numeric to string
    QVariant nv(42);
    qDebug() << nv.toString();           // "42"

    QVariant dv(1.5);
    qDebug() << dv.toString();           // "1.5"

    // Bool conversions
    QVariant bv(true);
    qDebug() << bv.toInt();              // 1
    qDebug() << bv.toString();           // "true"

    // Strict check: type() vs canConvert
    QVariant iv(100);
    bool isNativeInt    = (iv.type() == QVariant::Int);      // true
    bool canBeDouble    = iv.canConvert<double>();            // true
    bool isNativeDouble = (iv.type() == QVariant::Double);   // false!

    qDebug() << isNativeInt << canBeDouble << isNativeDouble;
}
```

---

## 10. QVariant in Signals and Slots

`QVariant` shines in **Qt's signal/slot** system, especially with `Qt::QueuedConnection`
(cross-thread). Without registration, the queued dispatcher cannot marshal the data.

```
  Direct Connection (same thread):
  +-----------+   signal()   +----------+
  | Emitter   | -----------> | Receiver |
  +-----------+              +----------+
        (no type marshalling needed)

  Queued Connection (different threads):
  +-----------+              +-------------------+
  | Emitter   | ---event---> | Qt Event Queue    |
  | (Thread1) |              | [type, args copy] | <-- type must be registered!
  +-----------+              +-------------------+
                                      |
                             +--------v---------+
                             | Receiver         |
                             | (Thread2)        |
                             +------------------+
```

### Passing Custom Types Across Threads

```cpp
// --- data_producer.h ---
#include <QObject>
#include <QThread>
#include "sensor_reading.h"   // includes Q_DECLARE_METATYPE(SensorReading)

class DataProducer : public QObject {
    Q_OBJECT
signals:
    void readingAvailable(const SensorReading& reading);

public slots:
    void startProducing() {
        for (int i = 0; i < 5; ++i) {
            SensorReading r("TEMP-" + QString::number(i),
                            20.0 + i * 0.5, "Celsius");
            emit readingAvailable(r);
            QThread::msleep(100);
        }
    }
};
```

```cpp
// --- data_consumer.h ---
#include <QObject>
#include "sensor_reading.h"

class DataConsumer : public QObject {
    Q_OBJECT
public slots:
    void handleReading(const SensorReading& r) {
        qDebug() << "[Consumer thread] Received:"
                 << r.sensorId << r.value << r.unit;
    }
};
```

```cpp
// --- main.cpp ---
#include <QCoreApplication>
#include "data_producer.h"
#include "data_consumer.h"

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);

    // CRITICAL: Register before creating threads
    qRegisterMetaType<SensorReading>("SensorReading");

    DataProducer producer;
    DataConsumer consumer;

    QThread workerThread;
    producer.moveToThread(&workerThread);

    // Qt::QueuedConnection — crosses thread boundary
    QObject::connect(&producer, &DataProducer::readingAvailable,
                     &consumer, &DataConsumer::handleReading,
                     Qt::QueuedConnection);

    QObject::connect(&workerThread, &QThread::started,
                     &producer, &DataProducer::startProducing);

    QObject::connect(&producer, &DataProducer::readingAvailable,
                     &app, [&app](const SensorReading&) {
                         static int count = 0;
                         if (++count >= 5) app.quit();
                     });

    workerThread.start();
    return app.exec();
}
```

---

## 11. Advanced: Custom Types in QVariant

### Enabling Streaming for QDataStream

To use custom types with `QDataStream` (serialisation, `QSettings`), define the
streaming operators:

```cpp
// --- gps_coordinate.h ---
#include <QMetaType>
#include <QDataStream>

struct GpsCoordinate {
    double latitude;
    double longitude;
    double altitude;

    GpsCoordinate() : latitude(0), longitude(0), altitude(0) {}
    GpsCoordinate(double lat, double lon, double alt = 0.0)
        : latitude(lat), longitude(lon), altitude(alt) {}
};

Q_DECLARE_METATYPE(GpsCoordinate)

// DataStream operators enable QSettings and QVariant serialisation
inline QDataStream& operator<<(QDataStream& out, const GpsCoordinate& g) {
    out << g.latitude << g.longitude << g.altitude;
    return out;
}

inline QDataStream& operator>>(QDataStream& in, GpsCoordinate& g) {
    in >> g.latitude >> g.longitude >> g.altitude;
    return in;
}
```

```cpp
// --- usage ---
#include "gps_coordinate.h"
#include <QSettings>
#include <QVariant>

void gpsSettings() {
    // Register with streaming
    qRegisterMetaType<GpsCoordinate>("GpsCoordinate");
    qRegisterMetaTypeStreamOperators<GpsCoordinate>("GpsCoordinate");

    GpsCoordinate home(50.5628, 8.5031, 172.0); // Wetzlar, Germany

    // Store in QSettings via QVariant
    QSettings settings("MyApp", "GpsDemo");
    settings.setValue("lastPosition", QVariant::fromValue(home));

    // Retrieve
    QVariant stored = settings.value("lastPosition");
    GpsCoordinate loaded = stored.value<GpsCoordinate>();

    qDebug() << "Loaded lat:" << loaded.latitude;    // 50.5628
    qDebug() << "Loaded lon:" << loaded.longitude;   // 8.5031
}
```

### Comparison and Equality

To enable `QVariant::operator==` for custom types, provide `operator==`:

```cpp
struct Color3f {
    float r, g, b;
    Color3f() : r(0), g(0), b(0) {}
    Color3f(float r, float g, float b) : r(r), g(g), b(b) {}

    bool operator==(const Color3f& o) const {
        return r == o.r && g == o.g && b == o.b;
    }
};
Q_DECLARE_METATYPE(Color3f)

void colorComparison() {
    Color3f red(1.0f, 0.0f, 0.0f);
    Color3f alsoRed(1.0f, 0.0f, 0.0f);
    Color3f blue(0.0f, 0.0f, 1.0f);

    QVariant vRed1 = QVariant::fromValue(red);
    QVariant vRed2 = QVariant::fromValue(alsoRed);
    QVariant vBlue = QVariant::fromValue(blue);

    qDebug() << (vRed1 == vRed2);  // true
    qDebug() << (vRed1 == vBlue);  // false
}
```

---

## 12. Practical Patterns and Best Practices

### Pattern 1: Configuration Map

```cpp
// Using QVariantMap as a flexible config bag
class AppConfig {
public:
    static QVariantMap defaults() {
        QVariantMap cfg;
        cfg["server_host"]    = "localhost";
        cfg["server_port"]    = 8080;
        cfg["timeout_ms"]     = 5000;
        cfg["retry_count"]    = 3;
        cfg["debug_mode"]     = false;
        cfg["log_level"]      = "INFO";
        return cfg;
    }

    static QVariantMap merge(const QVariantMap& base,
                              const QVariantMap& overrides) {
        QVariantMap merged = base;
        for (auto it = overrides.constBegin();
             it != overrides.constEnd(); ++it) {
            merged[it.key()] = it.value();
        }
        return merged;
    }
};

void configUsage() {
    QVariantMap cfg = AppConfig::defaults();

    // Apply overrides from environment / file
    QVariantMap overrides;
    overrides["server_host"] = "192.168.1.100";
    overrides["debug_mode"]  = true;

    cfg = AppConfig::merge(cfg, overrides);

    qDebug() << cfg["server_host"].toString(); // "192.168.1.100"
    qDebug() << cfg["server_port"].toInt();    // 8080 (default kept)
    qDebug() << cfg["debug_mode"].toBool();    // true
}
```

### Pattern 2: Plugin / Dynamic Dispatch

```cpp
// QVariantMap as a universal method argument bag for plugins
class PluginInterface {
public:
    virtual QVariant execute(const QString& command,
                              const QVariantMap& args) = 0;
    virtual ~PluginInterface() = default;
};

class MathPlugin : public PluginInterface {
public:
    QVariant execute(const QString& cmd, const QVariantMap& args) override {
        if (cmd == "add") {
            double a = args.value("a", 0.0).toDouble();
            double b = args.value("b", 0.0).toDouble();
            return QVariant(a + b);
        }
        else if (cmd == "multiply") {
            double a = args.value("a", 1.0).toDouble();
            double b = args.value("b", 1.0).toDouble();
            return QVariant(a * b);
        }
        return QVariant();  // null variant = unsupported command
    }
};

void pluginUsage() {
    MathPlugin plugin;

    QVariantMap args;
    args["a"] = 7.5;
    args["b"] = 3.0;

    QVariant result = plugin.execute("add", args);
    qDebug() << "7.5 + 3.0 =" << result.toDouble();  // 10.5

    result = plugin.execute("multiply", args);
    qDebug() << "7.5 * 3.0 =" << result.toDouble();  // 22.5
}
```

### Pattern 3: JSON Round-Trip via QVariant

Qt's `QJsonDocument` integrates directly with `QVariantMap`/`QVariantList`:

```cpp
#include <QJsonDocument>
#include <QJsonObject>
#include <QVariantMap>
#include <QDebug>

void jsonRoundTrip() {
    // Build a QVariantMap
    QVariantMap data;
    data["id"]       = 1001;
    data["name"]     = "Widget Pro";
    data["price"]    = 49.99;
    data["inStock"]  = true;

    QVariantList features;
    features << "wireless" << "rechargeable" << "compact";
    data["features"] = features;

    // Serialise to JSON
    QJsonObject  jsonObj  = QJsonObject::fromVariantMap(data);
    QJsonDocument doc(jsonObj);
    QByteArray jsonBytes = doc.toJson(QJsonDocument::Indented);

    qDebug().noquote() << jsonBytes;
    // Output:
    // {
    //     "features": ["wireless", "rechargeable", "compact"],
    //     "id": 1001,
    //     "inStock": true,
    //     "name": "Widget Pro",
    //     "price": 49.99
    // }

    // Deserialise from JSON
    QJsonDocument doc2 = QJsonDocument::fromJson(jsonBytes);
    QVariantMap   back = doc2.object().toVariantMap();

    qDebug() << back["name"].toString();         // "Widget Pro"
    qDebug() << back["price"].toDouble();        // 49.99
    QVariantList feats = back["features"].toList();
    qDebug() << feats[0].toString();             // "wireless"
}
```

### Common Pitfalls

```
  PITFALL GUIDE
  +--------------------------------------------+-----------------------------------+
  | Problem                                    | Solution                          |
  +--------------------------------------------+-----------------------------------+
  | Custom type in QVariant causes crash       | Add Q_DECLARE_METATYPE(T)         |
  | Queued connection drops custom type args   | Call qRegisterMetaType<T>()       |
  | value<T>() returns default on valid data   | Check typeName() — type mismatch  |
  | canConvert() returns true but toX() = 0    | String not numeric; check input   |
  | QSettings can't store custom type          | Add qRegisterMetaTypeStreamOps    |
  | QVariant copy unexpectedly expensive       | Use QSharedDataPointer inside T   |
  +--------------------------------------------+-----------------------------------+
```

---

## 13. Summary

Qt's **type system** and `QVariant` form a foundational layer that makes Qt's dynamic
features possible — from the property system and model/view to cross-thread signals
and plugin architectures.

```
  Qt Type System — Big Picture

  +-----------------+    Q_DECLARE_METATYPE    +--------------------+
  | Your C++ Types  | -----------------------> | Qt Meta-Type Table |
  | (structs,       |    (compile-time)        | ID <-> Name <-> T  |
  |  classes)       |                          +--------------------+
  +-----------------+    qRegisterMetaType()           |
         |           ----------------------->          |
         |               (runtime)               QVariant can
         |                                       hold the type
         v
  +-------------------------------------------------------------+
  |                        QVariant                             |
  |  packs any registered type into a single, copyable object   |
  +-------------------------------------------------------------+
         |                     |                    |
         v                     v                    v
  QVariantMap            Signal/Slot           QSettings
  QVariantList           (queued,              QAbstractItemModel
  QVariantHash            cross-thread)        QJsonDocument
  (generic carriers)     (thread-safe          (serialisation)
                          dispatch)
```

### Key Takeaways

| Topic                        | What to Remember                                                              |
|------------------------------|-------------------------------------------------------------------------------|
| `Q_DECLARE_METATYPE(T)`      | Compile-time declaration; enables `QVariant::fromValue<T>()` and `value<T>()` |
| `qRegisterMetaType<T>()`     | Runtime registration; required for queued connections and `QObject::property` |
| `QVariant::fromValue<T>()`   | Universal packing; works for any declared metatype                            |
| `QVariant::value<T>()`       | Strict unpacking; returns default if type does not match                      |
| `QVariant::toXxx()`          | Coercing unpacking; applies conversion rules for compatible built-in types    |
| `canConvert<T>()`            | Tests convertibility; does **not** validate data validity                     |
| `QVariantMap`                | `QMap<QString,QVariant>`; the go-to generic record/config/message carrier     |
| `QVariantList`               | `QList<QVariant>`; ordered heterogeneous sequence                             |
| Stream operators             | Required for `QDataStream`, `QSettings`, and binary serialisation             |
| `Q_GADGET`                   | Adds meta-object support to plain structs without full `QObject` overhead     |

The combination of `Q_DECLARE_METATYPE`, `qRegisterMetaType`, and `QVariant` lets
Qt bridge the gap between C++'s static type system and the dynamic, introspective
runtime that modern GUI and network applications demand — cleanly, safely, and with
minimal boilerplate.

---

*End of Chapter 09 — Qt Type System & QVariant*