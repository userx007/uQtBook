# 08. QString, QByteArray & Text Handling

- **Unicode Internals** — code points, UTF-16 surrogate pairs, UTF-8 byte widths, and why `QString::length()` can surprise you with emoji.
- **QString** — construction with `u"..."_s` literals, search/replace, comparisons, and `QCollator` for locale-aware sorting.
- **QByteArray** — raw byte storage, hex/Base64 encoding, and the embedded-null pitfall.
- **Encoding Conversions** — a full conversion map diagram, the silent `toLatin1()` data-loss trap, the UTF-8 double-encoding pitfall, BOM handling, and the Qt6 `QStringConverter` API.
- **QStringView** — zero-copy reads, lifetime rules, allocation comparison table, and `QByteArrayView`.
- **Formatting** — `arg()` with width/fill/base/float options vs `std::format()` (C++20), side-by-side feature comparison table, and bridging both worlds.
- **6 Practical Examples** — file reading, safe encoding pipeline, efficient config parsing with `QStringView`, locale-aware number/date formatting, Base64 transport encoding, and Unicode-aware code-point counting.
- **Summary** — key rules and a quick-reference table for every common task.

All graphics are ASCII art diagrams as requested.

> **Qt Topic Series** | C++ Programming with Qt 6

---

## Table of Contents

1. [Overview](#1-overview)
2. [Unicode Internals](#2-unicode-internals)
3. [QString – The Qt String Class](#3-qstring--the-qt-string-class)
4. [QByteArray – Raw Byte Buffers](#4-qbytearray--raw-byte-buffers)
5. [Encoding Conversions & Pitfalls](#5-encoding-conversions--pitfalls)
6. [QStringView – Zero-Copy Reads](#using-qstringview)
7. [Text Formatting: arg() vs std::format](#7-text-formatting-arg-vs-stdformat)
8. [Practical Code Examples](#8-practical-code-examples)
9. [Summary](#9-summary)

---

## 1. Overview

Qt provides a rich text-handling ecosystem built around two primary classes:

- **`QString`** – A Unicode string class (UTF-16 encoded internally) for all human-readable text.
- **`QByteArray`** – A raw byte-buffer class for binary data and encoded text (UTF-8, Latin-1, etc.).

Understanding the relationship between these two classes, the Unicode standard, and the various encoding pitfalls is essential for writing correct, portable Qt applications.

```
  ┌─────────────────────────────────────────────────────────────────┐
  │                   Qt Text Handling Ecosystem                    │
  │                                                                 │
  │  ┌─────────────┐   encode/decode   ┌──────────────────────┐     │
  │  │   QString   │◄─────────────────►│    QByteArray        │     │
  │  │  (UTF-16)   │                   │  (raw bytes / UTF-8) │     │
  │  └──────┬──────┘                   └──────────────────────┘     │
  │         │                                      ▲                │
  │         │ zero-copy view                       │                │
  │         ▼                                      │                │
  │  ┌──────────────┐              ┌───────────────┴─────────┐      │
  │  │ QStringView  │              │  QTextCodec / QStringC- │      │
  │  │ (read-only)  │              │  onverter (Qt6)         │      │
  │  └──────────────┘              └─────────────────────────┘      │
  └─────────────────────────────────────────────────────────────────┘
```

---

## 2. Unicode Internals

### What is Unicode?

Unicode assigns a unique **code point** (an integer, written U+XXXX) to every character in every writing system. The Unicode standard currently defines over 140,000 characters.

```
  Code Point Examples:
  ┌──────────────┬─────────┬──────────────────────┐
  │  Character   │  U+     │  Description         │
  ├──────────────┼─────────┼──────────────────────┤
  │     A        │ U+0041  │  Latin Capital A     │
  │     ä        │ U+00E4  │  Latin Small a umlaut│
  │     中       │ U+4E2D  │  CJK Unified Ideogr.  │
  │     😀       │ U+1F600 │  Grinning Face Emoji │
  └──────────────┴─────────┴──────────────────────┘
```

### UTF-16 (Qt's Internal Encoding)

`QString` stores characters as **UTF-16**. Most code points fit in a single 16-bit `QChar` (the Basic Multilingual Plane, U+0000 to U+FFFF). Code points above U+FFFF require **surrogate pairs** – two `QChar` values that together represent one logical character.

```
  UTF-16 Memory Layout (QString):
  ┌─────────────────────────────────────────────────────────────────┐
  │  QString s = "Hi 😀";                                           │
  │                                                                 │
  │  Index:  [ 0 ][ 1 ][ 2 ][ 3 ][ 4 ]                              │
  │  QChar:  [ H ][ i ][ ] [surr.hi][surr.lo]                       │
  │  UTF-16: [0048][0069][0020][D83D][DE00]                         │
  │                              ↑─── surrogate pair for U+1F600    │
  │                                                                 │
  │  s.length() == 5   (code units, NOT code points!)               │
  │  s.size()   == 5                                                │
  └─────────────────────────────────────────────────────────────────┘
```

**Key implication:** `QString::length()` counts UTF-16 **code units**, not logical characters. An emoji counts as 2.

### UTF-8 Encoding

UTF-8 is a variable-length encoding using 1–4 bytes per code point. It is the standard for file I/O, networking, and JSON.

```
  UTF-8 Byte Width by Code Point Range:
  ┌──────────────────┬──────────┬──────────────────────────────────┐
  │  Code Point      │  Bytes   │  Byte Pattern                    │
  ├──────────────────┼──────────┼──────────────────────────────────┤
  │  U+0000-007F     │    1     │  0xxxxxxx                        │
  │  U+0080-07FF     │    2     │  110xxxxx 10xxxxxx               │
  │  U+0800-FFFF     │    3     │  1110xxxx 10xxxxxx 10xxxxxx      │
  │  U+10000-10FFFF  │    4     │  11110xxx 10xxxxxx 10xxxxxx ...  │
  └──────────────────┴──────────┴──────────────────────────────────┘
```

---

## 3. QString – The Qt String Class

`QString` is Qt's primary string class. It is implicitly shared (copy-on-write), handles Unicode correctly, and integrates deeply with all Qt APIs.

### Construction

```cpp
#include <QString>

// From string literals
QString s1 = "Hello, World!";       // Latin-1 literal → converted to UTF-16
QString s2 = u"Hello, World!"_s;    // Qt6: UTF-16 literal, no conversion (preferred)
QString s3 = QString::fromUtf8("Héllo");  // Explicit UTF-8 source

// From numbers
QString sNum = QString::number(42);
QString sDbl = QString::number(3.14159, 'f', 2);  // "3.14"

// Null vs empty
QString nullStr;              // isNull() == true, isEmpty() == true
QString emptyStr = "";        // isNull() == false, isEmpty() == true
```

### Common Operations

```cpp
QString s = "The quick brown fox";

// Length (code units!)
int len = s.length();           // 19

// Access
QChar c = s[4];                 // 'q'
QChar first = s.front();        // 'T'
QChar last  = s.back();         // 'x'

// Searching
int pos = s.indexOf("brown");   // 10
bool has = s.contains("quick"); // true
bool starts = s.startsWith("The"); // true

// Substrings
QString sub = s.mid(4, 5);      // "quick"
QString left = s.left(3);       // "The"
QString right = s.right(3);     // "fox"

// Modification
s.replace("fox", "cat");        // "The quick brown cat"
s = s.toUpper();                // "THE QUICK BROWN CAT"
s = s.trimmed();                // removes leading/trailing whitespace

// Splitting
QStringList parts = s.split(' ');   // ["THE", "QUICK", "BROWN", "CAT"]
```

### Comparison

`QString` comparison is Unicode-aware and case-sensitive by default:

```cpp
QString a = "apple";
QString b = "Banana";

bool eq   = (a == b);                         // false
bool less = (a < b);                          // false (lowercase 'a' > uppercase 'B' in Unicode)
int  cmp  = QString::compare(a, b);           // > 0
int  icmp = QString::compare(a, b, Qt::CaseInsensitive);  // < 0 ("apple" < "banana")

// Locale-aware comparison (for user-facing sorting)
QCollator collator;
collator.setCaseSensitivity(Qt::CaseInsensitive);
bool result = collator.compare(a, b) < 0;     // true: "apple" < "Banana"
```

---

## 4. QByteArray – Raw Byte Buffers

`QByteArray` stores a sequence of raw bytes (`char`). It is used for:
- Binary data (file I/O, network protocols, images)
- Text in a specific encoding (UTF-8, Latin-1, Base64)
- FFI with C APIs expecting `const char*`

```cpp
#include <QByteArray>

// Construction
QByteArray ba1 = "Hello";                          // from C string literal
QByteArray ba2("Hello\x00World", 11);              // with embedded null (size = 11)
QByteArray ba3 = QByteArray::fromHex("48656c6c6f"); // from hex: "Hello"
QByteArray ba4 = QByteArray::fromBase64("SGVsbG8="); // from base64

// Common operations
ba1.append(" Qt");                  // "Hello Qt"
int size = ba1.size();              // 8 (bytes, not characters)
const char* raw = ba1.constData();  // C-string pointer (null-terminated)

// Hex and Base64 encoding
QByteArray encoded = ba1.toBase64();    // "SGVsbG8gUXQ="
QByteArray hex     = ba1.toHex();       // "48656c6c6f205174"

// Search and replace
ba1.replace("Qt", "World");             // "Hello World"
```

### QByteArray Memory Layout

```
  QByteArray ba("ABC\x00\xFF", 5);

  Memory:
  ┌──────┬──────┬──────┬──────┬──────┬──────┐
  │  41  │  42  │  43  │  00  │  FF  │  00  │  ← trailing null (always added)
  │ 'A'  │ 'B'  │ 'C'  │ NUL  │ 0xFF │(end) │
  └──────┴──────┴──────┴──────┴──────┴──────┘
   ba[0]  ba[1]  ba[2]  ba[3]  ba[4]
   ba.size() == 5  (does NOT count the trailing null)
```

---

## 5. Encoding Conversions & Pitfalls

This is the most error-prone area of Qt text handling. The chart below shows all the conversion paths:

```
  ┌─────────────────────────────────────────────────────────────────────┐
  │                  Encoding Conversion Map                            │
  │                                                                     │
  │    QString (UTF-16)                                                 │
  │        │                                                            │
  │        ├──toUtf8()──────────────► QByteArray (UTF-8)                │
  │        │   fromUtf8() ◄──────────                                   │
  │        │                                                            │
  │        ├──toLatin1()─────────────► QByteArray (Latin-1 / ISO-8859-1)│
  │        │   fromLatin1() ◄─────────  ⚠ lossy if non-Latin chars!    │
  │        │                                                            │
  │        ├──toLocal8Bit()──────────► QByteArray (system locale enc.)  │
  │        │   fromLocal8Bit() ◄──────  ⚠ platform-specific!           │
  │        │                                                            │
  │        └──toStdString()──────────► std::string (UTF-8 in Qt6)       │
  │            fromStdString() ◄──────                                  │
  └─────────────────────────────────────────────────────────────────────┘
```

### Latin-1 Pitfall

```cpp
// ⚠ DANGER: toLatin1() silently truncates non-Latin-1 characters
QString greek = "Ελληνικά";   // Greek text (U+0395 and above)
QByteArray bad = greek.toLatin1();
// bad contains '?' for each character that has no Latin-1 equivalent!

// ✅ CORRECT: always use UTF-8 for round-trip safety
QByteArray good = greek.toUtf8();
QString back    = QString::fromUtf8(good);
// back == greek  ✓
```

### UTF-8 Pitfall: Double Encoding

```cpp
// ⚠ DANGER: treating a UTF-8 QByteArray as Latin-1 (common with file I/O)
QFile file("data.txt");
file.open(QIODevice::ReadOnly);
QByteArray rawData = file.readAll();

// BAD: QString(rawData) implicitly uses fromLatin1() in Qt5!
// In Qt6 this is an error – but Qt5 code may silently corrupt data:
QString wrong = QString(rawData);              // Qt5: Latin-1 interpretation!

// ✅ CORRECT: be explicit about encoding
QString correct = QString::fromUtf8(rawData);  // Always explicit
```

### UTF-16 Byte Order Mark (BOM)

When writing UTF-16 to files or network streams, a BOM (U+FEFF) is often prepended to indicate byte order (big-endian vs little-endian):

```cpp
// Writing UTF-16 with BOM
QString text = "Hello, 世界";
QFile file("output.txt");
file.open(QIODevice::WriteOnly);

// Write BOM + UTF-16LE data
QTextStream stream(&file);
stream.setEncoding(QStringConverter::Utf16);
stream << text;

// Reading back
QFile inFile("output.txt");
inFile.open(QIODevice::ReadOnly);
QTextStream in(&inFile);
in.setAutoDetectUnicode(true);   // detects BOM automatically
QString result = in.readAll();
```

### QStringConverter (Qt 6)

Qt 6 replaced the deprecated `QTextCodec` with `QStringConverter`:

```cpp
#include <QStringConverter>

// Encode QString → QByteArray
QStringEncoder toUtf8(QStringConverter::Utf8);
QByteArray encoded = toUtf8("Héllo Wörld");

// Decode QByteArray → QString
QStringDecoder fromUtf8(QStringConverter::Utf8);
QString decoded = fromUtf8(encoded);

// Check if encoding is supported
auto enc = QStringConverter::encodingForName("Shift-JIS");
if (enc) {
    QStringDecoder decoder(*enc);
    QString japanese = decoder(someByteArray);
}
```

---

## 6. QStringView – Zero-Copy Reads

`QStringView` (introduced in Qt 5.10) is a **non-owning, read-only view** over a sequence of UTF-16 characters. It avoids memory allocations when you only need to read string data.

```
  QString memory (owns the data):
  ┌──────────────────────────────────────────┐
  │  H │ e │ l │ l │ o │   │ W │ o │ r │ d  │
  └──────────────────────────────────────────┘
         ▲               ▲
         │               │
  QStringView(s, 0, 5)   QStringView(s, 6, 4)
  "Hello" (no copy)      "Word" (no copy)
```

### Using QStringView

```cpp
#include <QStringView>

// Create from QString
QString source = "Hello, World!";
QStringView view(source);

// Substring view (zero allocation)
QStringView hello = view.left(5);    // "Hello"
QStringView world = view.mid(7, 5);  // "World"

// All read operations work on QStringView
bool starts = view.startsWith(u"Hello");  // true
int  idx    = view.indexOf(u',');         // 5
QStringView trimmed = view.trimmed();     // removes whitespace view

// Pass to functions – prefer QStringView over const QString& for read-only params
void printLength(QStringView sv) {
    qDebug() << sv.length();
}
printLength(source);           // works with QString
printLength(u"literal");       // works with string literals directly
printLength(QStringLiteral("Qt literal"));  // works with QStringLiteral

// Convert to QString only when needed
QString copy = hello.toString();
```

### QStringView vs const QString&

```
  ┌──────────────────────────────────────────────────────────────────┐
  │  Function Signature Comparison                                   │
  │                                                                  │
  │  void f(const QString& s)   → always requires a QString object   │
  │                               string literals get converted!     │
  │                                                                  │
  │  void f(QStringView sv)     → accepts QString, string literals,  │
  │                               std::wstring views, sub-views —    │
  │                               no allocation needed!              │
  └──────────────────────────────────────────────────────────────────┘

  Benchmark (simplified):
  ┌──────────────────────────────────┬─────────────────┐
  │  Operation                       │  Allocations    │
  ├──────────────────────────────────┼─────────────────┤
  │  f(const QString&) + literal     │       1         │
  │  f(QStringView)    + literal     │       0         │
  │  f(const QString&) + mid(2,4)    │       1         │
  │  f(QStringView)    + mid(2,4)    │       0         │
  └──────────────────────────────────┴─────────────────┘
```

### QByteArrayView

Similarly, `QByteArrayView` provides a zero-copy read-only view over byte data:

```cpp
#include <QByteArrayView>

QByteArray data = "Binary\x00Data";
QByteArrayView view(data.constData(), data.size());

// Inspect without copying
bool startsWithBin = view.startsWith("Binary");
QByteArrayView sub = view.sliced(0, 6);  // "Binary"
```

---

## 7. Text Formatting: arg() vs std::format

Qt and modern C++ both provide string formatting, each with different strengths.

### QString::arg() – Qt Style

`arg()` uses `%1`, `%2`, … as numbered placeholders. It is safe (no type mismatch crashes) and supports Unicode formatting.

```cpp
// Basic usage
QString name = "Alice";
int age = 30;
QString msg = QString("Name: %1, Age: %2").arg(name).arg(age);
// "Name: Alice, Age: 30"

// Multiple args in one call (up to 9)
QString result = QString("%1 + %2 = %3").arg(3).arg(4).arg(7);
// "3 + 4 = 7"

// Width and alignment
QString padded = QString("%1").arg(42, 6);           // "    42"  (right-aligned, width 6)
QString leftPad = QString("%1").arg(42, -6);         // "42    "  (left-aligned)
QString zeroPad = QString("%1").arg(42, 6, 10, QChar('0')); // "000042"

// Base formatting for integers
QString hex  = QString("0x%1").arg(255, 4, 16, QChar('0'));  // "0x00ff"
QString oct  = QString("%1").arg(255, 0, 8);                 // "377"
QString bin  = QString("%1").arg(7, 4, 2, QChar('0'));       // "0111"

// Floating point
QString flt = QString("%1").arg(3.14159, 0, 'f', 2);  // "3.14"
QString sci = QString("%1").arg(12345.6, 0, 'e', 2);  // "1.23e+04"
```

### std::format() – C++20 Style

`std::format` (C++20) provides Python-like format strings with compile-time format string checking (with `std::format_string`).

```cpp
#include <format>

std::string name = "Alice";
int age = 30;

// Basic
std::string msg = std::format("Name: {}, Age: {}", name, age);

// Indexed
std::string r = std::format("{0} + {1} = {2}", 3, 4, 7);

// Width, fill, alignment
std::string padded  = std::format("{:>6}",  42);     // "    42"
std::string leftPad = std::format("{:<6}",  42);     // "42    "
std::string zeroPad = std::format("{:0>6}", 42);     // "000042"

// Numeric bases
std::string hex = std::format("{:#06x}", 255);       // "0x00ff"
std::string oct = std::format("{:#o}",   255);       // "0377"
std::string bin = std::format("{:#010b}", 7);        // "0b00000111"

// Floating point
std::string flt = std::format("{:.2f}", 3.14159);    // "3.14"
std::string sci = std::format("{:.2e}", 12345.6);    // "1.23e+04"
```

### Mixing Qt and std::format

```cpp
// std::format returns std::string, convert to QString with fromStdString
std::string formatted = std::format("Hello, {}!", "World");
QString qtStr = QString::fromStdString(formatted);

// Or use QString::fromStdString inline
auto makeGreeting = [](std::string_view who) -> QString {
    return QString::fromStdString(std::format("Hello, {}!", who));
};
```

### arg() vs std::format Comparison

```
  ┌──────────────────────────┬────────────────────┬────────────────────────┐
  │  Feature                 │  QString::arg()    │  std::format()         │
  ├──────────────────────────┼────────────────────┼────────────────────────┤
  │  Type safety             │  Runtime (safe)    │  Compile-time check    │
  │  Qt type support         │  Native            │  Needs adapters        │
  │  i18n / translation      │  ✅ (QObject::tr)  │  ❌ (use arg() for i18n)│
  │  Positional args         │  ✅ %1 %2 %3       │  ✅ {0} {1} {2}         │
  │  Locale-aware numbers    │  ✅                │  ❌ (use std::locale)   │
  │  Performance (simple)    │  Good              │  Slightly better       │
  │  C++ standard            │  Qt only           │  C++20 standard        │
  │  Return type             │  QString           │  std::string           │
  └──────────────────────────┴────────────────────┴────────────────────────┘
```

**Rule of thumb:**
- Use `arg()` for UI strings, translatable text, and when working primarily in Qt APIs.
- Use `std::format()` for internal/non-UI strings in modern C++20 codebases.

---

## 8. Practical Code Examples

### Example 1: Reading a UTF-8 Text File

```cpp
#include <QFile>
#include <QTextStream>
#include <QString>
#include <QDebug>

bool readUtf8File(const QString& path, QString& outContent)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Cannot open file:" << file.errorString();
        return false;
    }

    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);   // Qt6 explicit UTF-8
    outContent = in.readAll();
    return true;
}

// Usage
QString content;
if (readUtf8File("data.txt", content)) {
    qDebug() << "Read" << content.size() << "UTF-16 code units";
    qDebug() << "First 80 chars:" << content.left(80);
}
```

### Example 2: Safe Encoding Conversion Pipeline

```cpp
#include <QString>
#include <QByteArray>
#include <QStringConverter>

// Converts arbitrary encoded data to QString safely
QString decodeBytes(const QByteArray& raw, const char* encodingName)
{
    // Try to find the requested encoding
    auto enc = QStringConverter::encodingForName(encodingName);
    if (!enc) {
        qWarning() << "Unknown encoding:" << encodingName
                   << "– falling back to UTF-8";
        return QString::fromUtf8(raw);
    }

    QStringDecoder decoder(*enc, QStringConverter::Flag::ConvertInvalidToNull);
    QString result = decoder(raw);

    if (decoder.hasError()) {
        qWarning() << "Decoding error encountered in" << encodingName << "data";
    }
    return result;
}

// Usage
QByteArray latin1Data = "\xC4pfel";     // "Äpfel" in Latin-1
QString decoded = decodeBytes(latin1Data, "ISO-8859-1");
qDebug() << decoded;                    // "Äpfel"
```

### Example 3: QStringView for Efficient Parsing

```cpp
#include <QStringView>
#include <QList>

// Parse "key=value" pairs from a config line without heap allocations
struct KeyValue {
    QStringView key;
    QStringView value;
};

QList<KeyValue> parseConfigLine(QStringView line)
{
    QList<KeyValue> result;

    // Split on ';' without creating new QStrings
    qsizetype start = 0;
    while (start <= line.size()) {
        qsizetype end = line.indexOf(u';', start);
        if (end == -1) end = line.size();

        QStringView pair = line.sliced(start, end - start).trimmed();
        if (!pair.isEmpty()) {
            qsizetype eq = pair.indexOf(u'=');
            if (eq != -1) {
                result.push_back({
                    pair.left(eq).trimmed(),
                    pair.mid(eq + 1).trimmed()
                });
            }
        }
        start = end + 1;
    }
    return result;
}

// Usage – the QString stays alive for the lifetime of the views
QString config = "host=localhost; port=5432; dbname=mydb";
auto pairs = parseConfigLine(config);
for (const auto& kv : pairs) {
    qDebug() << kv.key << "=" << kv.value;
}
// host = localhost
// port = 5432
// dbname = mydb
```

### Example 4: Formatting Numbers and Dates

```cpp
#include <QString>
#include <QLocale>
#include <QDateTime>
#include <format>

void demonstrateFormatting()
{
    // ── Qt locale-aware formatting ───────────────────────────────
    QLocale german(QLocale::German, QLocale::Germany);
    QLocale english(QLocale::English, QLocale::UnitedStates);

    double price = 1234567.89;
    qDebug() << german.toString(price, 'f', 2);   // "1.234.567,89"
    qDebug() << english.toString(price, 'f', 2);  // "1,234,567.89"

    // ── Date and time ────────────────────────────────────────────
    QDateTime now = QDateTime::currentDateTime();
    QString isoDate = now.toString(Qt::ISODate);
    QString humanDate = german.toString(now, QLocale::LongFormat);
    qDebug() << isoDate;     // "2025-07-15T14:30:00"
    qDebug() << humanDate;   // "Dienstag, 15. Juli 2025 14:30:00 MESZ"

    // ── arg() formatting ─────────────────────────────────────────
    QString report = QString("Revenue: %1\nUsers: %2\nDate: %3")
        .arg(german.toString(price, 'f', 2))
        .arg(42'000)
        .arg(isoDate);
    qDebug().noquote() << report;

    // ── std::format for non-UI internal use ──────────────────────
    auto logMsg = std::format("[{:s}] {:>10.2f} EUR | {:d} transactions",
                              "2025-07-15", price, 42000);
    qDebug() << QString::fromStdString(logMsg);
}
```

### Example 5: QByteArray – Base64 and Network Data

```cpp
#include <QByteArray>
#include <QString>

// Encode binary data for embedding in JSON or URLs
QString encodeForTransport(const QByteArray& binaryData)
{
    // Base64 encoding (URL-safe variant)
    QByteArray b64 = binaryData.toBase64(
        QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
    return QString::fromLatin1(b64);  // Base64 is always ASCII, Latin-1 is safe
}

// Decode back
QByteArray decodeFromTransport(const QString& encoded)
{
    QByteArray b64 = encoded.toLatin1();  // ASCII-only, toLatin1 is safe here
    return QByteArray::fromBase64(b64,
        QByteArray::Base64UrlEncoding | QByteArray::AbortOnBase64DecodingErrors);
}

// Usage
QByteArray secret = "Sensitive\x00Binary\xFFData";
secret.resize(20);

QString transported = encodeForTransport(secret);
qDebug() << "Encoded:" << transported;

QByteArray recovered = decodeFromTransport(transported);
qDebug() << "Recovered matches:" << (recovered == secret);  // true
```

### Example 6: Unicode-Aware String Processing

```cpp
#include <QString>
#include <QChar>

// Count actual Unicode code points (not UTF-16 code units)
int countCodePoints(const QString& s)
{
    int count = 0;
    for (qsizetype i = 0; i < s.size(); ++i) {
        if (!s[i].isLowSurrogate())   // skip low surrogates (second half of pair)
            ++count;
    }
    return count;
}

// Safely truncate to N code points (not code units)
QString truncateToCodePoints(const QString& s, int maxCodePoints)
{
    int cp = 0;
    for (qsizetype i = 0; i < s.size(); ++i) {
        if (!s[i].isLowSurrogate()) {
            if (cp == maxCodePoints)
                return s.left(i);
            ++cp;
        }
    }
    return s;
}

// Demo
QString mixed = "Hi 😀🌍 World!";         // contains two emoji (4 code units)
qDebug() << "Code units:"  << mixed.length();           // 14
qDebug() << "Code points:" << countCodePoints(mixed);   // 12
qDebug() << truncateToCodePoints(mixed, 5);             // "Hi 😀🌍"
```

---

## 9. Summary

```
  ┌─────────────────────────────────────────────────────────────────────┐
  │                       CHAPTER SUMMARY                               │
  └─────────────────────────────────────────────────────────────────────┘

  Unicode Internals
  ─────────────────
  • Unicode assigns code points (U+XXXX) to all characters.
  • QString is UTF-16: most chars = 1 QChar, emoji/rare = 2 QChars (surrogate pair).
  • QString::length() returns UTF-16 code units, NOT logical characters.
  • Be aware of surrogates when iterating or truncating strings.

  QString
  ───────
  • Use u"..."_s literals (Qt6) to avoid Latin-1 conversion overhead.
  • Comparison is Unicode-ordinal by default; use QCollator for locale-aware sort.
  • Prefer const QString& in APIs; prefer QStringView for read-only parameters.

  QByteArray
  ──────────
  • Stores raw bytes; size() counts bytes, not characters.
  • Do NOT use toLatin1()/fromLatin1() for arbitrary text; data loss is silent.
  • Always use toUtf8()/fromUtf8() for round-trip text safety.

  Encoding Conversions – Key Rules
  ─────────────────────────────────
  • fromUtf8 / toUtf8     → safe for all Unicode, use by default.
  • fromLatin1 / toLatin1 → only for ASCII or genuinely Latin-1 data.
  • fromLocal8Bit          → platform-dependent; avoid for portable code.
  • Qt6: use QStringConverter (replaces deprecated QTextCodec).
  • Always be explicit – never rely on implicit encoding assumptions.

  QStringView (zero-copy)
  ───────────────────────
  • Read-only, non-owning view: no heap allocation.
  • Use as function parameters instead of const QString& when only reading.
  • Source QString MUST outlive the view – dangling views cause UB.
  • Also available: QByteArrayView for byte data.

  Formatting: arg() vs std::format()
  ────────────────────────────────────
  • arg()        → Qt-native, i18n-safe (works with QObject::tr()), locale-aware.
  • std::format  → C++20, compile-time format errors, std::string output.
  • Use arg()    for UI/translatable strings.
  • Use format() for internal/log strings in modern C++20 codebases.
  • Convert:     QString::fromStdString(std::format(...)) to bridge both worlds.

  Quick Reference
  ───────────────
  ┌─────────────────────────────┬────────────────────────────────────────┐
  │  Task                       │  Recommended API                       │
  ├─────────────────────────────┼────────────────────────────────────────┤
  │  Store text                 │  QString                               │
  │  Store raw bytes / network  │  QByteArray                            │
  │  Read-only string param     │  QStringView                           │
  │  Read-only byte param       │  QByteArrayView                        │
  │  File I/O text              │  QTextStream + setEncoding(Utf8)       │
  │  Encode text → bytes        │  QString::toUtf8()                     │
  │  Decode bytes → text        │  QString::fromUtf8()                   │
  │  Format UI strings          │  QString::arg()                        │
  │  Format internal strings    │  std::format() (C++20)                 │
  │  Locale-aware numbers       │  QLocale::toString()                   │
  │  Count real characters      │  Iterate, skip isLowSurrogate()        │
  └─────────────────────────────┴────────────────────────────────────────┘
```

---

*Qt Topic Series – Chapter 08 | Generated for Qt 6 / C++20*