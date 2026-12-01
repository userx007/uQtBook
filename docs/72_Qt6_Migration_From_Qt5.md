# 72. Qt 6 Migration from Qt 5

- **Removed APIs** — `QLinkedList` → `QList`/`std::list`, `QRegExp` → `QRegularExpression` with API mapping tables, and the complete high-DPI attribute removal story with a before/after table.
- **Signals & Slots** — macro vs pointer-to-member vs lambda syntax, handling overloaded signals with `qOverload`, and a complete custom `QObject` subclass example.
- **Qt5Compat module** — CMake and qmake setup, which classes it re-exposes, and the `QTextCodec` → `QStringConverter` migration side-by-side.
- **qt5to6 tool** — installation, usage, ASCII flow diagrams showing what it rewrites, what it can't handle, and a complete before/after source example.
- **Step-by-step workflow** — an ASCII flowchart of the 6-phase migration strategy from audit to final testing.
- **Summary** — a concise prose wrap-up of all four areas.


## Table of Contents

1. [Overview](#overview)
2. [Migration Landscape at a Glance](#migration-landscape-at-a-glance)
3. [Removed APIs](#removed-apis)
   - [QLinkedList Removed](#qlinkedlist-removed)
   - [QRegExp Removed](#qregexp-removed)
   - [High-DPI Changes](#high-dpi-changes)
4. [Porting Signals and Slots](#porting-signals-and-slots)
5. [The Qt5Compat Module](#the-qt5compat-module)
6. [The qt5to6 Porting Tool](#the-qt5to6-porting-tool)
7. [Other Notable Changes](#other-notable-changes)
8. [Step-by-Step Migration Workflow](#step-by-step-migration-workflow)
9. [Summary](#summary)

---

## Overview

Qt 6 was released in December 2020 and represents the most significant overhaul of the Qt
framework since Qt 5 in 2012. While Qt 6 preserves the overall programming model and keeps
most of the API surface intact, it removes deprecated features, modernises internals (C++17
is now the baseline), and reworks several subsystems. For teams migrating large codebases the
changes can be substantial. This document covers the four most impactful areas:

- Removal of `QLinkedList` and `QRegExp`
- High-DPI handling changes
- Signal/slot syntax considerations
- The `Qt5Compat` compatibility module and the `qt5to6` porting tool

---

## Migration Landscape at a Glance

```
+---------------------------+       +---------------------------+
|        Qt 5 App           |       |        Qt 6 App           |
|---------------------------|       |---------------------------|
| QLinkedList<T>            |  -->  | std::list<T> / QList<T>   |
| QRegExp                   |  -->  | QRegularExpression        |
| SIGNAL()/SLOT() macros    |  -->  | Pointer-to-member /lambdas|
| Auto high-DPI (env var)   |  -->  | Enabled by default        |
| QApplication::exec()      |  -->  | QCoreApplication::exec()  |
| Qt5Core, Qt5Widgets, ...  |  -->  | Qt6Core, Qt6Widgets, ...  |
+---------------------------+       +---------------------------+
         |                                      ^
         |   [qt5to6 tool]  +  [Qt5Compat]      |
         +--------------------------------------+
```

---

## Removed APIs

### QLinkedList Removed

`QLinkedList<T>` was a doubly-linked list container present since Qt 4. Its main claimed
benefit was O(1) insertion at arbitrary positions given an iterator. In practice, its cache
unfriendly memory layout means `QList` (now a contiguous-storage container in Qt 6) and
`std::list` are almost always preferable.

#### Qt 5 Code (broken in Qt 6)

```cpp
#include <QLinkedList>

QLinkedList<QString> names;
names.append("Alice");
names.append("Bob");
names.prepend("Zero");

QLinkedList<QString>::iterator it = names.begin();
while (it != names.end()) {
    qDebug() << *it;
    ++it;
}
```

#### Qt 6 Replacement — using QList (preferred)

```cpp
#include <QList>

QList<QString> names;
names.append("Alice");
names.append("Bob");
names.prepend("Zero");

for (const QString &name : names) {
    qDebug() << name;
}
```

#### Qt 6 Replacement — using std::list (when O(1) insertion is genuinely needed)

```cpp
#include <list>
#include <QString>
#include <QDebug>

std::list<QString> names;
names.push_back("Alice");
names.push_back("Bob");
names.push_front("Zero");

// Insert in the middle: find "Alice" and insert before it
auto it = std::find(names.begin(), names.end(), "Alice");
names.insert(it, "Inserted");

for (const QString &name : names) {
    qDebug() << name;
}
```

**Key difference in Qt 6:** `QList<T>` is now always a contiguous array (equivalent to the
old `QVector<T>`), so `QVector` is now just a type alias for `QList`.

---

### QRegExp Removed

`QRegExp` predates C++11 and uses its own regex engine with a non-standard syntax mix of
Perl and POSIX patterns. Qt 5 introduced `QRegularExpression` (backed by the PCRE2 library)
which is fully Perl-compatible and significantly faster. In Qt 6, `QRegExp` was removed from
Qt Core entirely (it still lives in the `Qt5Compat` module as a bridge).

#### Qt 5 Code (broken in Qt 6 without Qt5Compat)

```cpp
#include <QRegExp>
#include <QString>

QString text = "Date: 2024-03-15";

QRegExp rx("(\\d{4})-(\\d{2})-(\\d{2})");
if (rx.indexIn(text) != -1) {
    QString year  = rx.cap(1);  // "2024"
    QString month = rx.cap(2);  // "03"
    QString day   = rx.cap(3);  // "15"
    qDebug() << year << month << day;
}

// Splitting
QStringList parts = text.split(QRegExp("[-:]\\s*"));
```

#### Qt 6 Replacement — QRegularExpression

```cpp
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QString>
#include <QStringList>

QString text = "Date: 2024-03-15";

// Named capture groups are strongly recommended in Qt 6
QRegularExpression re(R"((?P<year>\d{4})-(?P<month>\d{2})-(?P<day>\d{2}))");
QRegularExpressionMatch match = re.match(text);

if (match.hasMatch()) {
    QString year  = match.captured("year");   // "2024"
    QString month = match.captured("month");  // "03"
    QString day   = match.captured("day");    // "15"
    qDebug() << year << month << day;
}

// Splitting (QRegularExpression is accepted by QString::split in Qt 6)
QStringList parts = text.split(QRegularExpression(R"([-:]\s*)"));
```

#### Searching and replacing globally

```cpp
#include <QRegularExpression>

QString html = "<b>Hello</b> <i>World</i>";

// Remove all HTML tags
QRegularExpression tagRe("<[^>]+>");
QString plain = html;
plain.remove(tagRe);  // "Hello World"

// Replace digits with '#'
QRegularExpression digitsRe(R"(\d)");
QString masked = QString("Order 12345").replace(digitsRe, "#");
// masked == "Order #####"
```

#### Common API mapping

```
QRegExp::indexIn(str)          -->  QRegularExpression::match(str).capturedStart()
QRegExp::cap(n)                -->  QRegularExpressionMatch::captured(n)
QRegExp::exactMatch(str)       -->  re.match(str, 0, QRegularExpression::AnchoredMatchOption).hasMatch()
QRegExp::setPatternSyntax()    -->  (removed; PCRE2 syntax is always used)
QRegExp::setCaseSensitivity()  -->  QRegularExpression::CaseInsensitiveOption flag
```

---

### High-DPI Changes

Qt 5 required the developer to manually opt-in to high-DPI support:

```cpp
// Qt 5: Must be called BEFORE QApplication is constructed
QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
QCoreApplication::setAttribute(Qt::AA_UseHighDpiPixmaps);
```

**In Qt 6 these attributes are gone and high-DPI scaling is always on.**  
The scaling factor is determined by the operating system and screen.

#### Qt 5 → Qt 6 attribute migration table

```
Qt 5 Attribute                  Qt 6 Status
-------------------------------  ------------------------------------
Qt::AA_EnableHighDpiScaling      Removed — always enabled
Qt::AA_DisableHighDpiScaling     Removed — use env var QT_SCALE_FACTOR=1
Qt::AA_UseHighDpiPixmaps         Removed — always enabled
Qt::AA_Use96Dpi                  Removed
```

#### Qt 6 High-DPI example

```cpp
#include <QApplication>
#include <QLabel>
#include <QPixmap>

int main(int argc, char *argv[])
{
    // No attribute calls needed — scaling is automatic
    QApplication app(argc, argv);

    // Supply @2x resources via Qt's resource system
    // Qt 6 automatically selects image@2x.png on 2× displays
    QLabel label;
    QPixmap px(":/icons/logo.png");  // Qt 6 auto-picks logo@2x.png
    label.setPixmap(px);
    label.show();

    return app.exec();
}
```

#### Controlling scaling at runtime (Qt 6)

```cpp
// Via environment variables (set before app starts):
//   QT_SCALE_FACTOR=1.5   — override DPI factor
//   QT_SCREEN_SCALE_FACTORS=1;1.5  — per-screen factors
//   QT_ENABLE_HIGHDPI_SCALING=0    — disable

// Or programmatically (must come before QApplication):
#include <QGuiApplication>
QGuiApplication::setHighDpiScaleFactorRoundingPolicy(
    Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
```

#### Per-screen DPI query (Qt 6)

```cpp
#include <QGuiApplication>
#include <QScreen>
#include <QDebug>

// After QGuiApplication is constructed:
for (QScreen *screen : QGuiApplication::screens()) {
    qDebug() << "Screen:" << screen->name()
             << "DPI:"    << screen->logicalDotsPerInch()
             << "Factor:" << screen->devicePixelRatio();
}
```

---

## Porting Signals and Slots

Qt 5 introduced the new pointer-to-member syntax alongside the old `SIGNAL()`/`SLOT()`
macros. Qt 6 retains both, but the new syntax is strongly recommended because:

- Connection errors are caught at **compile time** instead of runtime.
- No string-based lookup overhead.
- Lambdas and `std::function` work naturally as slots.
- Overloaded signals can be selected explicitly.

#### Old macro syntax (still compiles in Qt 6 but discouraged)

```cpp
#include <QObject>
#include <QPushButton>
#include <QLineEdit>

QPushButton *btn = new QPushButton("Click me");
QLineEdit   *edit = new QLineEdit;

// Runtime string matching — typos not caught until execution
QObject::connect(btn,  SIGNAL(clicked(bool)),
                 edit, SLOT(clear()));
```

#### New pointer-to-member syntax (Qt 5/6 preferred)

```cpp
#include <QObject>
#include <QPushButton>
#include <QLineEdit>

QPushButton *btn  = new QPushButton("Click me");
QLineEdit   *edit = new QLineEdit;

// Compile-time checked — typo = compile error
QObject::connect(btn,  &QPushButton::clicked,
                 edit, &QLineEdit::clear);
```

#### Lambda slots (very common in Qt 6 code)

```cpp
#include <QObject>
#include <QPushButton>
#include <QLabel>
#include <QString>

QPushButton *btn   = new QPushButton("Greet");
QLabel      *label = new QLabel;
int clickCount = 0;

QObject::connect(btn, &QPushButton::clicked, [&]() {
    ++clickCount;
    label->setText(QString("Clicked %1 times").arg(clickCount));
});
```

#### Handling overloaded signals

```cpp
#include <QSpinBox>
#include <QDebug>

QSpinBox *spin = new QSpinBox;

// QSpinBox::valueChanged has two overloads: (int) and (QString)
// Must disambiguate — old SIGNAL macro handled this via string name

// Qt 5 / Qt 6 way using qOverload helper:
QObject::connect(spin, qOverload<int>(&QSpinBox::valueChanged),
                 [](int v) { qDebug() << "int value:" << v; });

QObject::connect(spin, qOverload<const QString &>(&QSpinBox::valueChanged),
                 [](const QString &v) { qDebug() << "string value:" << v; });
```

#### Custom signal/slot in a QObject subclass

```cpp
#include <QObject>
#include <QString>

class Counter : public QObject
{
    Q_OBJECT

public:
    explicit Counter(QObject *parent = nullptr) : QObject(parent), m_value(0) {}

    int value() const { return m_value; }

public slots:
    void increment() {
        ++m_value;
        emit valueChanged(m_value);
    }

    void reset() {
        m_value = 0;
        emit valueChanged(m_value);
    }

signals:
    void valueChanged(int newValue);

private:
    int m_value;
};

// Usage
Counter *c = new Counter;
QObject::connect(c, &Counter::valueChanged, [](int v) {
    qDebug() << "Counter is now:" << v;
});
c->increment();  // prints: Counter is now: 1
c->increment();  // prints: Counter is now: 2
c->reset();      // prints: Counter is now: 0
```

---

## The Qt5Compat Module

For projects that cannot immediately port all Qt 5 API usage, Qt provides the
`Qt5Compat` module (officially `Qt5Compat`). It ships as an optional add-on in Qt 6 and
re-exposes selected removed classes so that a gradual migration is possible.

### Classes available in Qt5Compat (selection)

```
Module             Class / Feature
-----------------  -----------------------------------------------
Qt5Compat.Core     QLinkedList<T>
Qt5Compat.Core     QRegExp
Qt5Compat.Core     QTextCodec  (replaced by QStringConverter in Qt6)
Qt5Compat.Core     QStringRef  (replaced by QStringView)
Qt5Compat.Core     Qt::escape() helper
Qt5Compat.Gui      QFontMetricsF compat methods
```

### Enabling Qt5Compat in CMake (Qt 6)

```cmake
cmake_minimum_required(VERSION 3.16)
project(MyApp LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets)
find_package(Qt6 OPTIONAL_COMPONENTS Core5Compat)  # Qt5Compat

add_executable(MyApp main.cpp)

target_link_libraries(MyApp
    PRIVATE
        Qt6::Core
        Qt6::Widgets
        Qt6::Core5Compat          # Link the compat module
)
```

### Enabling Qt5Compat in qmake

```pro
QT += core widgets core5compat
```

### Using QRegExp via Qt5Compat

```cpp
// With Qt5Compat linked you can keep legacy code temporarily:
#include <QRegExp>  // Provided by Qt5Compat, not Qt6::Core

QString text = "foo123bar";
QRegExp rx("(\\d+)");
if (rx.indexIn(text) != -1) {
    qDebug() << "Found digits:" << rx.cap(1);  // "123"
}
```

### Using QTextCodec via Qt5Compat

```cpp
// Qt 5 style (needs Qt5Compat in Qt 6):
#include <QTextCodec>

QTextCodec *codec = QTextCodec::codecForName("UTF-8");
QByteArray  encoded = codec->fromUnicode("Héllo");
QString     decoded = codec->toUnicode(encoded);

// Qt 6 native replacement (no compat needed):
#include <QStringConverter>

auto encoder = QStringEncoder(QStringConverter::Utf8);
QByteArray encoded2 = encoder.encode("Héllo");

auto decoder = QStringDecoder(QStringConverter::Utf8);
QString decoded2 = decoder.decode(encoded2);
```

Qt5Compat is a **bridge, not a long-term solution**. The Qt project may remove it in a
future major version, and the classes it provides receive no new features.

---

## The qt5to6 Porting Tool

Qt ships a command-line porting tool called `qt5to6` (part of `Qt6::Tools`). It is a
**clang-based source rewriter** that automates the most mechanical API renames and adjustments.

### What qt5to6 does

```
+-------------------------------+  qt5to6 rewrites  +-------------------------------+
| #include <QRegExp>            |  ------------->   | #include <QRegularExpression> |
| QRegExp rx("\\d+");           |                   | QRegularExpression rx("\\d+");|
| rx.indexIn(s) != -1           |                   | rx.match(s).hasMatch()        |
+-------------------------------+                   +-------------------------------+

+-------------------------------+  qt5to6 rewrites  +-------------------------------+
| #include <QLinkedList>        |  ------------->   | #include <QList>              |
| QLinkedList<int> lst;         |                   | QList<int> lst;               |
+-------------------------------+                   +-------------------------------+

+-------------------------------+  qt5to6 rewrites  +-------------------------------+
| AA_EnableHighDpiScaling       |  ------------->   | (attribute removed, line      |
| setAttribute(...)             |                   |  deleted or commented out)    |
+-------------------------------+                   +-------------------------------+
```

### Installing and running qt5to6

```bash
# qt5to6 is installed alongside Qt 6 Tools
# Typical location: /path/to/Qt/6.x.y/gcc_64/bin/qt5to6

# Run on a single file
qt5to6 --apply mysource.cpp

# Run on an entire source tree (dry-run first)
find . -name "*.cpp" -o -name "*.h" | xargs qt5to6

# Apply changes (writes files in place)
find . -name "*.cpp" -o -name "*.h" | xargs qt5to6 --apply
```

### What qt5to6 does NOT handle

```
Limitation                        Manual work required
--------------------------------  ------------------------------------------------
QRegExp capture group API         rx.cap() --> match.captured() (logic change)
QString::split(QRegExp)           Semantics differ; manual review needed
Custom QTextCodec usage           Full rewrite to QStringConverter
QLinkedList-specific iteration    Review algorithms for correctness with QList
CMakeLists.txt / .pro files       qt5to6 only rewrites C++ sources
Business logic using regex        Pattern syntax differences (POSIX vs PCRE2)
```

### Example: Before and After qt5to6

**Before (Qt 5):**

```cpp
#include <QLinkedList>
#include <QRegExp>
#include <QCoreApplication>

int main(int argc, char *argv[])
{
    QCoreApplication::setAttribute(Qt::AA_EnableHighDpiScaling);
    QCoreApplication app(argc, argv);

    QLinkedList<int> list = {1, 2, 3, 4, 5};
    int sum = 0;
    for (int v : list) sum += v;

    QRegExp rx("(\\d+)");
    QString s = "abc 42 def";
    if (rx.indexIn(s) != -1)
        qDebug() << "Number:" << rx.cap(1);

    return app.exec();
}
```

**After (qt5to6 applied, Qt 6):**

```cpp
#include <QList>
#include <QRegularExpression>
#include <QRegularExpressionMatch>
#include <QCoreApplication>

int main(int argc, char *argv[])
{
    // AA_EnableHighDpiScaling removed (no longer needed in Qt 6)
    QCoreApplication app(argc, argv);

    QList<int> list = {1, 2, 3, 4, 5};
    int sum = 0;
    for (int v : list) sum += v;

    QRegularExpression rx("(\\d+)");
    QString s = "abc 42 def";
    QRegularExpressionMatch m = rx.match(s);
    if (m.hasMatch())
        qDebug() << "Number:" << m.captured(1);

    return app.exec();
}
```

---

## Other Notable Changes

### QString and character types

```cpp
// Qt 5: QChar could be constructed from char implicitly
QChar c = 'A';        // OK in Qt 5

// Qt 6: Still works but QAnyStringView is preferred for APIs
// that previously took QString — avoids conversions
void process(QAnyStringView text);  // accepts QString, QByteArray, const char*
process("hello");                   // no allocation
process(u"hello");                  // UTF-16 literal
```

### QVariant and metatype system

```cpp
// Qt 5: Relied on Q_DECLARE_METATYPE + qRegisterMetaType at runtime
// Qt 6: Uses compile-time metatype registration via QMetaType::fromType<T>()

#include <QVariant>
#include <QMetaType>

struct Point3D { float x, y, z; };

// Qt 5 style (still works in Qt 6 via Qt5Compat)
Q_DECLARE_METATYPE(Point3D)

// Qt 6 preferred (no runtime registration call needed for value types)
QVariant v = QVariant::fromValue(Point3D{1.0f, 2.0f, 3.0f});
Point3D p  = v.value<Point3D>();
```

### QCoreApplication::exec() deprecation note

```cpp
// In Qt 6.x QCoreApplication::exec() calls QEventLoop::exec() internally.
// For new code prefer:
#include <QEventLoop>

QEventLoop loop;
QObject::connect(&app, &QCoreApplication::aboutToQuit,
                 &loop, &QEventLoop::quit);
return loop.exec();
// Or simply keep app.exec() — it is NOT removed, just noted as legacy style.
```

---

## Step-by-Step Migration Workflow

```
Step 1: Audit
+-----------------------------------------------------------+
| Run: grep -r "QLinkedList\|QRegExp\|QTextCodec\|          |
|            AA_EnableHighDpi" src/                         |
| Estimate scope of changes                                 |
+-----------------------------------------------------------+
                        |
                        v
Step 2: Enable Qt5Compat (temporary bridge)
+-----------------------------------------------------------+
| Add Qt6::Core5Compat to CMake / qmake                     |
| Get the project compiling under Qt 6 first                |
+-----------------------------------------------------------+
                        |
                        v
Step 3: Run qt5to6
+-----------------------------------------------------------+
| qt5to6 --apply on all .cpp and .h files                   |
| Review diff carefully before committing                   |
+-----------------------------------------------------------+
                        |
                        v
Step 4: Manual review
+-----------------------------------------------------------+
| - Verify QRegularExpression patterns (PCRE2 vs old)       |
| - Check QLinkedList-based algorithms use QList correctly  |
| - Audit high-DPI painting (scaled coordinates)            |
| - Update signal/slot connections to new syntax            |
+-----------------------------------------------------------+
                        |
                        v
Step 5: Remove Qt5Compat
+-----------------------------------------------------------+
| Replace remaining QRegExp / QLinkedList / QTextCodec      |
| Remove Qt6::Core5Compat from build files                  |
| Fix any remaining compile errors                          |
+-----------------------------------------------------------+
                        |
                        v
Step 6: Test
+-----------------------------------------------------------+
| Run all unit tests                                        |
| Test on HiDPI display (or use QT_SCALE_FACTOR=2)          |
| Profile: Qt 6 is generally faster — baseline metrics      |
+-----------------------------------------------------------+
```

---

## Summary

Migrating a Qt 5 project to Qt 6 is a structured, incremental process. The four pillars of
the migration are:

**1. Removed containers and regex:**  
`QLinkedList` is replaced by `QList` (contiguous storage) or `std::list` (if true linked
semantics are needed). `QRegExp` is replaced by `QRegularExpression` which uses the modern
PCRE2 engine and named capture groups.

**2. High-DPI simplified:**  
All the `Qt::AA_EnableHighDpiScaling` attribute calls that were boilerplate in every Qt 5
main function are gone. Qt 6 enables high-DPI scaling unconditionally, reducing setup code
and eliminating blurry UI on Retina and 4K screens.

**3. Signals and slots modernised:**  
The old `SIGNAL()`/`SLOT()` macro syntax remains valid but the pointer-to-member and lambda
syntax is far superior: type errors become compile-time errors, no string matching at runtime,
and lambdas make capturing context trivial.

**4. Migration tooling:**  
The `Qt5Compat` module (`Qt6::Core5Compat`) allows the project to compile under Qt 6 while
still using `QRegExp`, `QLinkedList`, and `QTextCodec`. This bridge prevents a "big bang"
rewrite. The `qt5to6` source rewriter automates the mechanical renames and attribute removals,
cutting manual work significantly. The combination of both tools enables a safe, phased port.

A well-planned migration proceeds in three passes: first get it compiling (using Qt5Compat),
then automate the easy wins (qt5to6), then address the remaining semantic differences
manually before finally removing the compat module.