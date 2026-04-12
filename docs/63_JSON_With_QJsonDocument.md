# 63. JSON with QJsonDocument

**Structure highlights:**

- **Class hierarchy** — ASCII diagram showing how `QJsonDocument`, `QJsonObject`, `QJsonArray`, and `QJsonValue` relate to each other
- **Parsing & Serialising** — `fromJson()` with both object and array roots; `toJson()` Compact vs Indented modes with real output shown
- **QJsonObject / QJsonArray** — Full CRUD operations, safe default extraction, iteration patterns
- **Nested structures** — Building and reading back multi-level documents with the copy-on-write flow diagram
- **Error handling** — ASCII table of all `QJsonParseError` codes, a `parseStrict()` throwing wrapper, and a schema-validation helper
- **QJsonValue type system** — Complete type table with extraction methods and implicit construction rules
- **File I/O** — `readJsonFile` / `writeJsonFile` with `std::optional` return
- **Performance comparison** — ASCII bar chart of parse speeds, memory-per-node table, pros/cons for `QJsonDocument`, `nlohmann/json`, and `simdjson`, plus a decision-tree diagram
- **Best practices** — Thread-safety model (ASCII box), cross-thread transport pattern, streaming for large files, CBOR as a binary alternative
- **Summary** — Full ASCII box recap of every key point including a mini comparison table


> **Qt Module:** `QtCore` — no additional dependencies required.  
> **Header:** `#include <QJsonDocument>` plus `QJsonObject`, `QJsonArray`, `QJsonValue`, `QJsonParseError`

---

## Table of Contents

1. [Overview](#1-overview)
2. [JSON Class Hierarchy](#2-json-class-hierarchy)
3. [Parsing JSON](#3-parsing-json)
4. [Serialising JSON](#4-serialising-json)
5. [Working with QJsonObject](#5-working-with-qjsonobject)
6. [Working with QJsonArray](#6-working-with-qjsonarray)
7. [Nested Structures](#7-nested-structures)
8. [Error Handling](#8-error-handling)
9. [QJsonValue Type System](#9-qjsonvalue-type-system)
10. [Modifying Documents](#10-modifying-documents)
11. [Reading / Writing Files](#11-reading--writing-files)
12. [Performance Comparison with Third-Party Libraries](#12-performance-comparison-with-third-party-libraries)
13. [Practical Patterns & Best Practices](#13-practical-patterns--best-practices)
14. [Summary](#14-summary)

---

## 1. Overview

Qt's built-in JSON support — introduced in **Qt 5.0** and refined through Qt 6 — centres on four closely related classes:

| Class            | Role                                               |
|------------------|----------------------------------------------------|
| `QJsonDocument`  | Root container; holds either an object or an array |
| `QJsonObject`    | Key/value map (JSON object `{ }`)                  |
| `QJsonArray`     | Ordered sequence of values (JSON array `[ ]`)      |
| `QJsonValue`     | Variant-like holder for any JSON primitive or container |
| `QJsonParseError`| Carries error code + offset on parse failure       |

All five classes are **value types** (implicitly shared / copy-on-write), so copying them is cheap until modification.

---

## 2. JSON Class Hierarchy

```
                    ┌───────────────────────────────┐
                    │        QJsonDocument          │
                    │  ┌────────────┬────────────┐  │
                    │  │  fromJson()│  toJson()  │  │
                    │  └────────────┴────────────┘  │
                    └────────────┬──────────────────┘
                                 │ contains either
              ┌──────────────────┴──────────────────┐
              │                                     │
   ┌──────────▼──────────┐             ┌────────────▼────────────┐
   │     QJsonObject     │             │       QJsonArray        │
   │  { "key": value, …} │             │  [ value, value, … ]    │
   └──────────┬──────────┘             └────────────┬────────────┘
              │                                     │
              │  values are                         │  elements are
              └──────────────┬──────────────────────┘
                             │
                  ┌──────────▼────────────────┐
                  │      QJsonValue           │
                  │  .type() returns:         │
                  │   Null                    │
                  │   Bool                    │
                  │   Double                  │
                  │   String                  │
                  │   Array  ──► QJsonArray   │
                  │   Object ──► QJsonObject  │
                  │   Undefined               │
                  └───────────────────────────┘
```

---

## 3. Parsing JSON

### 3.1 Parsing from a `QByteArray`

```cpp
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QDebug>

void parseExample()
{
    QByteArray raw = R"(
    {
        "name":    "Alice",
        "age":     30,
        "active":  true,
        "score":   98.6,
        "tags":    ["qt", "cpp", "json"]
    }
    )";

    QJsonParseError parseError;
    QJsonDocument doc = QJsonDocument::fromJson(raw, &parseError);

    if (doc.isNull()) {
        qWarning() << "Parse error at offset"
                   << parseError.offset << ":"
                   << parseError.errorString();
        return;
    }

    QJsonObject root = doc.object();
    qDebug() << "Name:"   << root["name"].toString();
    qDebug() << "Age:"    << root["age"].toInt();
    qDebug() << "Active:" << root["active"].toBool();
    qDebug() << "Score:"  << root["score"].toDouble();
}
```

### 3.2 Parsing from a JSON Array at the root level

```cpp
void parseArrayRoot()
{
    QByteArray raw = R"([ 10, 20, 30, 40, 50 ])";

    QJsonDocument doc = QJsonDocument::fromJson(raw);

    if (doc.isArray()) {
        QJsonArray arr = doc.array();
        for (const QJsonValue &val : arr) {
            qDebug() << val.toInt();   // 10, 20, 30, 40, 50
        }
    }
}
```

---

## 4. Serialising JSON

### 4.1 Compact vs. Indented output

```cpp
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>

void serialiseExample()
{
    QJsonObject person;
    person["name"]   = "Bob";
    person["age"]    = 25;
    person["active"] = false;

    QJsonArray hobbies;
    hobbies.append("cycling");
    hobbies.append("reading");
    person["hobbies"] = hobbies;

    QJsonDocument doc(person);

    // Compact — smallest byte count, suitable for network transfer
    QByteArray compact = doc.toJson(QJsonDocument::Compact);

    // Indented — human readable, suitable for config files
    QByteArray pretty  = doc.toJson(QJsonDocument::Indented);

    qDebug().noquote() << "--- Compact ---\n" << compact;
    qDebug().noquote() << "--- Indented ---\n" << pretty;
}
```

**Output (Compact):**
```
{"active":false,"age":25,"hobbies":["cycling","reading"],"name":"Bob"}
```

**Output (Indented):**
```json
{
    "active": false,
    "age": 25,
    "hobbies": [
        "cycling",
        "reading"
    ],
    "name": "Bob"
}
```

> **Note:** Keys in `QJsonObject` are stored and serialised in **sorted order** — this is a deliberate design choice for reproducible output.

---

## 5. Working with QJsonObject

### 5.1 CRUD operations

```cpp
#include <QJsonObject>
#include <QDebug>

void qjsonObjectCrud()
{
    QJsonObject obj;

    // ── CREATE ────────────────────────────────────────────────────────────
    obj.insert("city",    "Berlin");
    obj["country"] = "Germany";           // operator[] also works
    obj["population"] = 3_700_000;        // stored as double internally

    // ── READ ──────────────────────────────────────────────────────────────
    QString city = obj.value("city").toString();          // safe: returns default if missing
    QString country = obj["country"].toString();
    bool hasPop = obj.contains("population");
    qDebug() << city << country << hasPop;

    // ── UPDATE ────────────────────────────────────────────────────────────
    obj["population"] = 3_800_000;        // overwrite existing key

    // ── DELETE ────────────────────────────────────────────────────────────
    obj.remove("country");
    qDebug() << "Keys after remove:" << obj.keys();

    // ── ITERATE ───────────────────────────────────────────────────────────
    for (auto it = obj.constBegin(); it != obj.constEnd(); ++it) {
        qDebug() << it.key() << "=>" << it.value();
    }
}
```

### 5.2 Safe value extraction with defaults

```cpp
// Always provide a sensible default when the key might be absent
QString name     = obj.value("name").toString("(unknown)");
int     retries  = obj.value("retries").toInt(3);
double  timeout  = obj.value("timeout").toDouble(30.0);
bool    verbose  = obj.value("verbose").toBool(false);
```

---

## 6. Working with QJsonArray

```cpp
#include <QJsonArray>
#include <QDebug>

void qjsonArrayOps()
{
    QJsonArray arr;

    // ── APPEND ────────────────────────────────────────────────────────────
    arr.append(1);
    arr.append("two");
    arr.append(3.0);
    arr.append(true);
    arr.append(QJsonValue::Null);

    // ── INDEX ACCESS ──────────────────────────────────────────────────────
    qDebug() << arr[0].toInt();          // 1
    qDebug() << arr[1].toString();       // "two"

    // ── INSERT / REMOVE ───────────────────────────────────────────────────
    arr.insert(1, "inserted");           // arr: [1, "inserted", "two", …]
    arr.removeAt(0);                     // arr: ["inserted", "two", …]

    // ── SIZE ──────────────────────────────────────────────────────────────
    qDebug() << "Size:" << arr.size();

    // ── RANGE-FOR ITERATION ───────────────────────────────────────────────
    for (const QJsonValue &v : arr) {
        qDebug() << v.type() << v;
    }

    // ── CONVERT TO/FROM QVariantList ──────────────────────────────────────
    QVariantList vlist = arr.toVariantList();
    QJsonArray   back  = QJsonArray::fromVariantList(vlist);
}
```

---

## 7. Nested Structures

A realistic configuration document with nested objects and arrays:

```cpp
void buildNestedDoc()
{
    // ── Inner objects ─────────────────────────────────────────────────────
    QJsonObject db;
    db["host"]     = "localhost";
    db["port"]     = 5432;
    db["name"]     = "production";
    db["ssl"]      = true;

    QJsonObject cache;
    cache["host"]  = "redis.internal";
    cache["port"]  = 6379;
    cache["ttl"]   = 300;

    QJsonArray allowedHosts;
    allowedHosts.append("api.example.com");
    allowedHosts.append("admin.example.com");

    // ── Root object ───────────────────────────────────────────────────────
    QJsonObject root;
    root["version"]      = "2.1.0";
    root["debug"]        = false;
    root["database"]     = db;
    root["cache"]        = cache;
    root["allowedHosts"] = allowedHosts;

    QJsonDocument doc(root);
    QByteArray json = doc.toJson(QJsonDocument::Indented);
    qDebug().noquote() << json;
}
```

**Reading back nested values:**

```cpp
void readNested(const QByteArray &json)
{
    QJsonDocument doc = QJsonDocument::fromJson(json);
    QJsonObject   root = doc.object();

    // Drill into nested object
    QJsonObject db   = root["database"].toObject();
    QString     host = db["host"].toString();
    int         port = db["port"].toInt();

    // Iterate nested array
    QJsonArray hosts = root["allowedHosts"].toArray();
    for (const QJsonValue &v : hosts) {
        qDebug() << "Allowed:" << v.toString();
    }

    qDebug() << "DB:" << host << ":" << port;
}
```

---

## 8. Error Handling

### 8.1 QJsonParseError codes (ASCII table)

```
┌─────────────────────────────────┬──────────────────────────────────────────────┐
│  QJsonParseError::ParseError    │  Meaning                                     │
├─────────────────────────────────┼──────────────────────────────────────────────┤
│  NoError                        │  Successful parse                            │
│  UnterminatedObject             │  Missing closing '}'                         │
│  MissingNameSeparator           │  Missing ':' between key and value           │
│  UnterminatedArray              │  Missing closing ']'                         │
│  MissingValueSeparator          │  Missing ',' between values                  │
│  IllegalValue                   │  Value type not recognised                   │
│  TerminationByNumber            │  Input ended inside a number literal         │
│  IllegalNumber                  │  Malformed number (e.g. 1.2.3)               │
│  IllegalEscapeSequence          │  Bad \uXXXX or unknown escape in string      │
│  IllegalUTF8String              │  Invalid UTF-8 byte sequence                 │
│  UnterminatedString             │  Missing closing '"'                         │
│  MissingObject                  │  Expected object or array not found          │
│  DeepNesting                    │  Structure exceeds nesting limit (1024)      │
│  DocumentTooLarge               │  Input exceeds 128 MB hard limit             │
│  GarbageAtEnd                   │  Trailing non-whitespace after valid JSON    │
└─────────────────────────────────┴──────────────────────────────────────────────┘
```

### 8.2 Robust error-handling wrapper

```cpp
#include <QJsonDocument>
#include <QJsonParseError>
#include <stdexcept>

/**
 * Parse JSON strictly — throws on any error.
 * Returns the root QJsonDocument on success.
 */
QJsonDocument parseStrict(const QByteArray &data)
{
    QJsonParseError err;
    QJsonDocument   doc = QJsonDocument::fromJson(data, &err);

    if (err.error != QJsonParseError::NoError) {
        // Build a visual pointer to the error location
        int offset = static_cast<int>(err.offset);
        QByteArray snippet = data.mid(qMax(0, offset - 20), 40);
        int arrow = qMin(offset, 20);

        QString msg = QString("JSON parse error [%1] at offset %2:\n"
                              "  %3\n"
                              "  %4^\n"
                              "  %5")
            .arg(err.error)
            .arg(err.offset)
            .arg(QString::fromUtf8(snippet.replace('\n', ' ')))
            .arg(QString(arrow, ' '))
            .arg(err.errorString());

        throw std::runtime_error(msg.toStdString());
    }

    if (doc.isNull()) {
        throw std::runtime_error("JSON document is null despite no parse error");
    }

    return doc;
}

// Usage
void safeParseDemo()
{
    try {
        QJsonDocument doc = parseStrict(R"({"key": "val"  )");  // unterminated
    } catch (const std::runtime_error &ex) {
        qCritical() << ex.what();
    }
}
```

### 8.3 Schema-level validation helper

```cpp
/**
 * Validate that a QJsonObject has all required keys with expected types.
 */
struct FieldSpec {
    QString        key;
    QJsonValue::Type type;
    bool           required = true;
};

QString validateObject(const QJsonObject &obj,
                       const QList<FieldSpec> &schema)
{
    for (const FieldSpec &spec : schema) {
        if (!obj.contains(spec.key)) {
            if (spec.required)
                return QString("Missing required field: '%1'").arg(spec.key);
            continue;
        }
        QJsonValue::Type actual = obj.value(spec.key).type();
        if (actual != spec.type) {
            return QString("Field '%1': expected type %2, got %3")
                .arg(spec.key)
                .arg(spec.type)
                .arg(actual);
        }
    }
    return {};  // empty = valid
}

// Usage
void schemaValidate(const QJsonObject &person)
{
    QList<FieldSpec> schema = {
        { "name",  QJsonValue::String,  true  },
        { "age",   QJsonValue::Double,  true  },
        { "email", QJsonValue::String,  false },
    };

    QString error = validateObject(person, schema);
    if (!error.isEmpty()) {
        qWarning() << "Validation failed:" << error;
    }
}
```

---

## 9. QJsonValue Type System

```
  QJsonValue::Type enum
  ┌──────────┬──────────────┬─────────────────────────────────────────┐
  │  Name    │  JSON repr.  │  Extraction method(s)                   │
  ├──────────┼──────────────┼─────────────────────────────────────────┤
  │  Null    │  null        │  isNull()                               │
  │  Bool    │  true/false  │  toBool(bool default = false)           │
  │  Double  │  1, 3.14     │  toDouble(double def=0.0)               │
  │          │              │  toInt(int def=0)  — truncates          │
  │          │              │  toInteger(qint64 def=0)  Qt6 only      │
  │  String  │  "text"      │  toString(const QString &def="")        │
  │  Array   │  [...]       │  toArray(const QJsonArray &def={})      │
  │  Object  │  {...}       │  toObject(const QJsonObject &def={})    │
  │ Undefined│  —           │  isUndefined() — missing key result     │
  └──────────┴──────────────┴─────────────────────────────────────────┘
```

**Accessing a missing key returns `QJsonValue::Undefined`**, not a crash — always check when uncertain:

```cpp
QJsonValue val = obj["maybeAbsent"];
if (val.isUndefined()) {
    qDebug() << "Key not present";
} else {
    qDebug() << val.toString();
}
```

**Implicit construction from C++ types:**

```cpp
QJsonValue v1 = 42;           // Double
QJsonValue v2 = 3.14;         // Double
QJsonValue v3 = true;         // Bool
QJsonValue v4 = QString("hi");// String
QJsonValue v5 = QJsonArray{}; // Array
QJsonValue v6 = QJsonObject{};// Object
QJsonValue v7;                // Null  (default ctor)
```

---

## 10. Modifying Documents

`QJsonObject` and `QJsonArray` are value types — you must replace the parent reference after modification:

```cpp
void modifyNestedValue(QJsonDocument &doc)
{
    // Step 1: Extract root object (copy)
    QJsonObject root = doc.object();

    // Step 2: Extract inner object (copy)
    QJsonObject dbSection = root["database"].toObject();

    // Step 3: Modify the inner copy
    dbSection["port"] = 5433;
    dbSection["ssl"]  = true;

    // Step 4: Write inner copy back to root copy
    root["database"] = dbSection;

    // Step 5: Write root copy back to document
    doc.setObject(root);
}
```

```
  Modification flow (copy-on-write semantics)
  ┌─────────────┐   .object() ┌──────────────┐
  │QJsonDocument│ ──────────► │  QJsonObject │  (copy A)
  └─────────────┘             └──────┬───────┘
                                     │  ["database"].toObject()
                                     ▼
                              ┌──────────────┐
                              │  QJsonObject │  (copy B)
                              │  port = 5433 │  <── modify here
                              └──────┬───────┘
                                     │  copy B → root["database"]
                                     ▼
                              ┌──────────────┐
                              │  QJsonObject │  (copy A updated)
                              └──────┬───────┘
                                     │  doc.setObject(copy A)
                                     ▼
                              ┌──────────────┐
                              │QJsonDocument │  (updated)
                              └──────────────┘
```

---

## 11. Reading / Writing Files

```cpp
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

// ── Write ─────────────────────────────────────────────────────────────────────
bool writeJsonFile(const QString &path, const QJsonObject &data)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
        qWarning() << "Cannot open for writing:" << path << file.errorString();
        return false;
    }

    QJsonDocument doc(data);
    qint64 written = file.write(doc.toJson(QJsonDocument::Indented));
    return written != -1;
}

// ── Read ──────────────────────────────────────────────────────────────────────
std::optional<QJsonDocument> readJsonFile(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Cannot open for reading:" << path << file.errorString();
        return std::nullopt;
    }

    QByteArray data = file.readAll();
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(data, &err);

    if (err.error != QJsonParseError::NoError) {
        qWarning() << "Parse error in" << path << ":" << err.errorString();
        return std::nullopt;
    }

    return doc;
}

// ── Usage ─────────────────────────────────────────────────────────────────────
void fileDemo()
{
    QJsonObject config;
    config["app"]     = "MyApp";
    config["version"] = "1.0";
    config["port"]    = 8080;

    writeJsonFile("config.json", config);

    if (auto doc = readJsonFile("config.json")) {
        QJsonObject root = doc->object();
        qDebug() << "App:" << root["app"].toString();
    }
}
```

---

## 12. Performance Comparison with Third-Party Libraries

### 12.1 Overview

```
  Performance landscape (approximate, vary by workload and hardware)
  ─────────────────────────────────────────────────────────────────

  Parse speed (MB/s, single-threaded, large files ~10 MB)
  ┌────────────────────────┬───────────────────────────────────────┐
  │  Library               │  Relative throughput                  │
  ├────────────────────────┼───────────────────────────────────────┤
  │  simdjson              │  ██████████████████████████  ~3 GB/s  │
  │  nlohmann/json         │  ████                        ~300 MB/s│
  │  QJsonDocument (Qt 6)  │  ████                        ~280 MB/s│
  │  QJsonDocument (Qt 5)  │  ██                          ~180 MB/s│
  └────────────────────────┴───────────────────────────────────────┘
  Note: simdjson uses SIMD CPU instructions (AVX2/SSE4.2/NEON).
        QJsonDocument stores a binary CBOR-like cache after first parse.

  Memory usage (per parsed node, approximate)
  ┌────────────────────────┬───────────────┐
  │  Library               │  Per node     │
  ├────────────────────────┼───────────────┤
  │  simdjson (dom)        │  ~8 bytes     │
  │  simdjson (on-demand)  │  ~0 (stream)  │
  │  nlohmann/json         │  ~96 bytes    │
  │  QJsonDocument         │  ~32 bytes    │
  └────────────────────────┴───────────────┘
```

### 12.2 QJsonDocument (Qt built-in)

**Pros:**
- Zero extra dependencies — ships with Qt
- Binary format (`QJsonDocument::toBinaryData()` / `fromBinaryData()`) for fast re-parse of cached data (Qt 5; deprecated in Qt 6 in favour of CBOR)
- Seamless integration with `QSettings`, `QNetworkReply`, `QVariant`
- Copy-on-write value semantics prevent accidental aliasing bugs

**Cons:**
- Keys sorted alphabetically (predictable but not always desirable)
- All numbers stored as `double` — potential precision loss for `int64` > 2⁵³ (Qt 6 adds `toInteger()`)
- Nesting hard limit: **1 024 levels**
- File size hard limit: **128 MB**

```cpp
// Qt 6 integer precision example
QJsonObject obj;
obj["big"] = QJsonValue(Q_INT64_C(9007199254740993));   // 2^53 + 1
qDebug() << obj["big"].toInteger();  // correct via Qt6 toInteger()
qDebug() << obj["big"].toDouble();   // may be 9007199254740992.0 — precision lost!
```

### 12.3 nlohmann/json

Excellent API ergonomics, header-only, widely used in non-Qt codebases.

```cpp
// CMakeLists.txt: find_package(nlohmann_json REQUIRED)
#include <nlohmann/json.hpp>
using json = nlohmann::json;

void nlohmannExample()
{
    // Parse
    std::string raw = R"({"name":"Alice","age":30})";
    json obj = json::parse(raw);

    // Access
    std::string name = obj["name"];
    int         age  = obj.value("age", 0);

    // Build
    json output = {
        {"result", "ok"},
        {"data",   {{"x", 1}, {"y", 2}}}
    };
    std::string serialised = output.dump(4);  // 4-space indent

    // Interop with Qt — convert string
    QByteArray qtJson = QByteArray::fromStdString(serialised);
    QJsonDocument doc = QJsonDocument::fromJson(qtJson);
}
```

**Integrating nlohmann in a Qt project (CMake):**

```cmake
find_package(nlohmann_json 3.10 REQUIRED)
target_link_libraries(MyApp PRIVATE nlohmann_json::nlohmann_json Qt6::Core)
```

### 12.4 simdjson

Fastest available JSON parser; uses SIMD CPU intrinsics.

```cpp
// CMakeLists.txt: find_package(simdjson REQUIRED)
#include <simdjson.h>

void simdjsonExample()
{
    // simdjson On-Demand API (zero-allocation streaming)
    simdjson::ondemand::parser parser;
    simdjson::padded_string    raw = R"({"name":"Bob","scores":[10,20,30]})"_padded;

    simdjson::ondemand::document doc = parser.iterate(raw);

    std::string_view name   = doc["name"];
    auto             scores = doc["scores"].get_array();

    for (int64_t score : scores) {
        qDebug() << "Score:" << score;
    }

    // Bridge to Qt: convert simdjson output to QJsonDocument
    std::string serialised = simdjson::to_string(doc);  // re-serialise
    QJsonDocument qtDoc    = QJsonDocument::fromJson(
        QByteArray::fromStdString(serialised));
}
```

### 12.5 Choosing the right library

```
  Decision tree
  ─────────────
  Start
    │
    ├─── Are you in a pure Qt project with no extra deps? ──► QJsonDocument ✔
    │
    ├─── Do you need the best ergonomics / flexibility?   ──► nlohmann/json
    │         (header-only, rich API, SAX + DOM)
    │
    ├─── Parsing > 1 MB JSON in a tight loop / real-time? ──► simdjson
    │         (on-demand API uses near-zero allocations)
    │
    └─── Need int64 / uint64 precision?
              ├─ Qt 6 + toInteger() ──► QJsonDocument is fine
              └─ Qt 5              ──► nlohmann or simdjson
```

---

## 13. Practical Patterns & Best Practices

### 13.1 Converting between QJsonDocument and QVariantMap

```cpp
// QJsonObject  ──►  QVariantMap
QVariantMap toVariantMap(const QJsonObject &obj) {
    return obj.toVariantMap();
}

// QVariantMap  ──►  QJsonObject
QJsonObject fromVariantMap(const QVariantMap &map) {
    return QJsonObject::fromVariantMap(map);
}

// Useful for crossing Qt signal/slot boundaries or QML interop
```

### 13.2 Thread safety

`QJsonDocument`, `QJsonObject`, and `QJsonArray` are **not thread-safe for concurrent write access**. They follow Qt's usual detach-on-write pattern:

```
  Thread-safety model
  ┌──────────────────────────────────────────────────────┐
  │  Multiple threads reading the SAME instance:  SAFE   │
  │  Multiple threads each with their OWN copy:   SAFE   │
  │  Any thread writing while another reads:    UNSAFE   │
  └──────────────────────────────────────────────────────┘
  Solution: pass QByteArray (the serialised form) across
  threads, parse fresh in each receiving thread.
```

```cpp
// Safe cross-thread JSON transport
QByteArray jsonBytes = doc.toJson(QJsonDocument::Compact);

QFuture<void> f = QtConcurrent::run([jsonBytes]() {
    QJsonDocument localDoc = QJsonDocument::fromJson(jsonBytes);
    // work with localDoc safely in this thread
});
```

### 13.3 Streaming large JSON files

Qt has no built-in streaming/SAX parser. For files > a few MB:

```cpp
// Option A: Use simdjson on-demand (recommended for large files)
// Option B: Split the file into logical records and parse each record

// Option C: chunked reading with nlohmann SAX callback parser
#include <nlohmann/json.hpp>

struct MySaxHandler : nlohmann::json_sax<nlohmann::json> {
    bool number_unsigned(uint64_t val) override { /* handle */ return true; }
    bool string(std::string &s)        override { /* handle */ return true; }
    // ... implement other callbacks as needed
    bool parse_error(std::size_t, const std::string &,
                     const nlohmann::detail::exception &) override { return false; }
};

void streamParse(const std::string &path) {
    std::ifstream   file(path);
    MySaxHandler    handler;
    nlohmann::json::sax_parse(file, &handler);
}
```

### 13.4 Using QCborMap as a faster in-process alternative (Qt 5.12+)

```cpp
#include <QCborMap>
#include <QCborValue>

// CBOR is binary — faster than JSON for process-internal storage
QCborMap map;
map["name"_L1] = "Carol";
map["score"_L1] = 42;

QByteArray cbor = map.toCborValue().toCbor();   // compact binary

// Convert to JSON only at the API boundary
QJsonObject json = map.toJsonObject();
```

---

## 14. Summary

```
  ╔══════════════════════════════════════════════════════════════════════╗
  ║              JSON with QJsonDocument — Key Takeaways                 ║
  ╠══════════════════════════════════════════════════════════════════════╣
  ║                                                                      ║
  ║  PARSING                                                             ║
  ║  • QJsonDocument::fromJson(QByteArray, &QJsonParseError)             ║
  ║  • Always pass a QJsonParseError to detect problems gracefully       ║
  ║  • Check doc.isNull() OR err.error != NoError before use             ║
  ║                                                                      ║
  ║  SERIALISING                                                         ║
  ║  • doc.toJson(Compact) — network/storage                             ║
  ║  • doc.toJson(Indented) — human-readable config                      ║
  ║  • Keys are always sorted alphabetically by Qt                       ║
  ║                                                                      ║
  ║  QJsonObject                                                         ║
  ║  • Key/value store; [] operator and .value() with defaults           ║
  ║  • .contains(), .remove(), .keys(), .constBegin()/.constEnd()        ║
  ║                                                                      ║
  ║  QJsonArray                                                          ║
  ║  • .append(), .insert(), .removeAt(), .size(), range-for             ║
  ║                                                                      ║
  ║  QJsonValue                                                          ║
  ║  • Accessing missing key ⇒ Undefined (not a crash!)                  ║
  ║  • toInt()/toDouble()/toString()/toBool() all take safe defaults     ║
  ║  • Qt 6: toInteger() for int64 without double precision loss         ║
  ║                                                                      ║
  ║  ERROR HANDLING                                                      ║
  ║  • Use QJsonParseError::errorString() + .offset for diagnostics      ║
  ║  • Hard limits: nesting 1 024 levels, file size 128 MB               ║
  ║                                                                      ║
  ║  PERFORMANCE                                                         ║
  ║  ┌──────────────────┬───────────┬────────────┬────────────────────┐  ║
  ║  │ Library          │ Speed     │ Deps       │ Best use case      │  ║
  ║  ├──────────────────┼───────────┼────────────┼────────────────────┤  ║
  ║  │ QJsonDocument    │ Good      │ Qt only    │ Qt-native projects │  ║
  ║  │ nlohmann/json    │ Good      │ Header-only│ Rich API / portable│  ║
  ║  │ simdjson         │ Excellent │ CMake pkg  │ High-throughput    │  ║
  ║  └──────────────────┴───────────┴────────────┴────────────────────┘  ║
  ║                                                                      ║
  ║  THREADING                                                           ║
  ║  • Reads concurrent: safe. Writes concurrent: UNSAFE.                ║
  ║  • Pass QByteArray (serialised) across threads; parse locally.       ║
  ║                                                                      ║
  ╚══════════════════════════════════════════════════════════════════════╝
```

---

*Qt version: 5.15 / 6.x | C++ standard: C++17 recommended*  
*See also: [QCborDocument](https://doc.qt.io/qt-6/qcbordocument.html) for binary alternatives, [QSettings](https://doc.qt.io/qt-6/qsettings.html) for simple key-value config files.*