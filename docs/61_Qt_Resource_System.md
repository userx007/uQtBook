# 61. Qt Resource System (QRC & CMake)

**Architecture** — ASCII pipeline diagrams showing how `rcc` converts `.qrc` files into C++ translation units and how the virtual file engine resolves `:/` paths at runtime.

**Core CMake APIs:**
- `qt_add_resources()` — inline file embedding with prefix, BASE, and OPTIONS (compression control)
- `qt_add_big_resources()` — two-pass object-file strategy for files > ~5 MB, with a decision table on when to use each
- `qt_add_qml_module()` — QML-specific resource registration with URI-based path derivation

**Runtime APIs:**
- `QFile`, `QPixmap`, `QIcon`, `QFontDatabase` — all with `:/` prefix examples
- `QResource::registerResource()` — loading `.rcc` packs from disk path or raw memory (`uchar*`), with a critical note on memory lifetime
- `QDirIterator` — recursive resource enumeration
- `rcc --binary` and `rcc --list` — command-line tooling

**Common pitfalls** section covers the most frequent mistakes: missing leading slash, case sensitivity (even on Windows), dangling pointer with in-memory registration, resource name collisions, and QML URI vs. path confusion.

> Embedding assets with `qt_add_resources()`, accessing via `:/` prefix,
> large file strategy with `qt_add_big_resources()`, and runtime resource loading.

---

## Table of Contents

1. [Overview](#1-overview)
2. [How the Resource System Works](#2-how-the-resource-system-works)
3. [Classic QRC File Format](#3-classic-qrc-file-format)
4. [CMake Integration — `qt_add_resources()`](#4-cmake-integration--qt_add_resources)
5. [Accessing Resources at Runtime](#5-accessing-resources-at-runtime)
6. [Alias Mapping and Prefixes](#6-alias-mapping-and-prefixes)
7. [Large File Strategy — `qt_add_big_resources()`](#7-large-file-strategy--qt_add_big_resources)
8. [Runtime Resource Loading — `QResource::registerResource()`](#8-runtime-resource-loading--qresourceregisterresource)
9. [Qt Quick / QML Resources](#9-qt-quick--qml-resources)
10. [Listing and Inspecting Resources](#10-listing-and-inspecting-resources)
11. [Common Pitfalls](#11-common-pitfalls)
12. [Summary](#12-summary)

---

## 1. Overview

The **Qt Resource System** lets you bundle files (images, fonts, QML files, JSON
data, shaders, translations, …) directly into your compiled application binary or
into stand-alone binary resource files (`.rcc`).  At runtime every embedded file
is accessible through a uniform virtual file system rooted at `:/`.

```
  Source tree                  Compiled binary
  ───────────                  ───────────────
  icons/logo.png  ──────────►  :/images/logo.png
  data/config.json ─────────►  :/data/config.json
  fonts/Roboto.ttf ─────────►  :/fonts/Roboto.ttf
```

Key benefits:

- No installation path assumptions — the app is self-contained.
- Works identically on Windows, macOS, Linux, Android, iOS, and WebAssembly.
- Resources are compressed with zlib by default.
- Accessible via `QFile`, `QPixmap`, `QIcon`, `QFontDatabase`, `QUrl("qrc:/…")`, etc.

---

## 2. How the Resource System Works

```
  ┌─────────────────────────────────────────────────────────────┐
  │                     Build-time pipeline                     │
  │                                                             │
  │  *.qrc / CMakeLists.txt                                     │
  │         │                                                   │
  │         ▼                                                   │
  │    [ rcc tool ]  ──► qrc_<name>.cpp   (C++ source)          │
  │         │                 │                                 │
  │         │                 ▼                                 │
  │         │          [ C++ Compiler ]                         │
  │         │                 │                                 │
  │         ▼                 ▼                                 │
  │    [ rcc --binary ]  ──► <name>.rcc   (external binary)     │
  │                                                             │
  └─────────────────────────────────────────────────────────────┘

  ┌─────────────────────────────────────────────────────────────┐
  │                    Runtime virtual FS                       │
  │                                                             │
  │   QFile f(":/images/logo.png");                             │
  │         │                                                   │
  │         ▼                                                   │
  │   QAbstractFileEngine                                       │
  │         │                                                   │
  │         ▼                                                   │
  │   QResourceFileEngine  ──► finds data in binary segment     │
  │                             or registered .rcc blob         │
  └─────────────────────────────────────────────────────────────┘
```

`rcc` (the Resource Compiler) reads `.qrc` XML files, compresses the raw bytes,
and emits a C++ translation unit that registers itself at program startup via a
static initialiser.  When using `qt_add_big_resources()` the output is an object
file instead to avoid compiler limits on very large C++ files.

---

## 3. Classic QRC File Format

Even when using modern CMake you will still encounter hand-written `.qrc` files
in legacy projects.

```xml
<!DOCTYPE RCC>
<RCC version="1.0">

    <!--
        prefix="/images"  → all files in this group are mounted at :/images/
        lang="de"         → optional locale filter
    -->
    <qresource prefix="/images">
        <file>icons/logo.png</file>
        <file alias="banner.jpg">marketing/banner_v3_final.jpg</file>
    </qresource>

    <qresource prefix="/data">
        <file>config/defaults.json</file>
        <file>translations/app_de.qm</file>
    </qresource>

    <!--  threshold="0"  → never compress this entry  -->
    <qresource prefix="/fonts">
        <file threshold="0">fonts/Roboto-Regular.ttf</file>
    </qresource>

</RCC>
```

The `alias` attribute lets you hide the real on-disk path and expose a clean
virtual name.

---

## 4. CMake Integration — `qt_add_resources()`

Modern Qt 6 projects declare resources directly in `CMakeLists.txt` — no
separate `.qrc` file required.

### 4.1 Minimal example

```cmake
cmake_minimum_required(VERSION 3.22)
project(MyApp LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Core Widgets)
qt_standard_project_setup()

qt_add_executable(MyApp
    main.cpp
    mainwindow.cpp
)

# ── Embed resources ──────────────────────────────────────────────────────────
qt_add_resources(MyApp "app_resources"
    PREFIX  "/images"
    FILES
        icons/logo.png
        icons/toolbar_open.png
        icons/toolbar_save.png
)

qt_add_resources(MyApp "app_data"
    PREFIX  "/data"
    FILES
        config/defaults.json
        shaders/vertex.glsl
        shaders/fragment.glsl
)

target_link_libraries(MyApp PRIVATE Qt6::Core Qt6::Widgets)
```

The first argument after the target name is the *resource name* (unique within
the target).  CMake internally generates the `.qrc` and runs `rcc` for you.

### 4.2 With alias mapping

```cmake
qt_add_resources(MyApp "fonts"
    PREFIX "/fonts"
    BASE   "${CMAKE_CURRENT_SOURCE_DIR}/assets/fonts"
    FILES
        assets/fonts/Roboto-Regular.ttf
        assets/fonts/Roboto-Bold.ttf
)
```

`BASE` strips the given directory prefix so that
`assets/fonts/Roboto-Regular.ttf` becomes `:/fonts/Roboto-Regular.ttf`.

### 4.3 Compression control

```cmake
qt_add_resources(MyApp "raw_assets"
    PREFIX  "/raw"
    OPTIONS "--no-compress"          # disable zlib for this resource set
    FILES
        data/binary_blob.dat
)
```

---

## 5. Accessing Resources at Runtime

All standard Qt I/O classes accept the `:/` path prefix.

### 5.1 Reading a text file

```cpp
#include <QFile>
#include <QTextStream>
#include <QDebug>

void loadDefaultConfig()
{
    QFile file(":/data/defaults.json");

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Cannot open resource:" << file.errorString();
        return;
    }

    QTextStream in(&file);
    QString content = in.readAll();
    qDebug() << "Config:" << content;
}
```

### 5.2 Loading an image / pixmap

```cpp
#include <QPixmap>
#include <QLabel>

QLabel *makeLogoLabel(QWidget *parent)
{
    QLabel *label = new QLabel(parent);
    // Qt recognises :/ as a resource URL — no extra steps needed
    label->setPixmap(QPixmap(":/images/logo.png"));
    return label;
}
```

### 5.3 Registering a custom font

```cpp
#include <QFontDatabase>
#include <QApplication>

void registerFonts()
{
    int id = QFontDatabase::addApplicationFont(":/fonts/Roboto-Regular.ttf");
    if (id == -1) {
        qWarning() << "Failed to load font from resources";
        return;
    }
    QStringList families = QFontDatabase::applicationFontFamilies(id);
    qDebug() << "Loaded font families:" << families;

    // Use the font
    QFont roboto(families.first(), 12);
    QApplication::setFont(roboto);
}
```

### 5.4 Using `QUrl` (QML / network stack)

```cpp
// In C++
QUrl iconUrl("qrc:/images/logo.png");

// In QML
Image { source: "qrc:/images/logo.png" }
// or the shorter form recognised by the QML engine:
Image { source: ":/images/logo.png"    }
```

---

## 6. Alias Mapping and Prefixes

```
  On-disk layout            qrc prefix="/ui"     Virtual path
  ─────────────             ────────────────     ────────────
  res/
  ├── ui/
  │   ├── dark_theme.qss    alias="dark.qss"  →  :/ui/dark.qss
  │   └── light_theme.qss   alias="light.qss" →  :/ui/light.qss
  └── icons/
      ├── 16x16/open.png                      →  :/icons/16x16/open.png
      └── 32x32/open.png                      →  :/icons/32x32/open.png
```

CMake example with aliases:

```cmake
qt_add_resources(MyApp "stylesheets"
    PREFIX "/ui"
    FILES
        res/ui/dark_theme.qss
        res/ui/light_theme.qss
)
# The files are accessed as :/ui/dark_theme.qss  (CMake strips BASE by default)
```

To set explicit aliases with CMake you still write a `.qrc`:

```xml
<!-- styles.qrc -->
<RCC>
  <qresource prefix="/ui">
    <file alias="dark.qss">res/ui/dark_theme.qss</file>
    <file alias="light.qss">res/ui/light_theme.qss</file>
  </qresource>
</RCC>
```

```cmake
# Reference an existing .qrc file instead of inline FILES
qt_add_resources(MyApp "stylesheets" styles.qrc)
```

---

## 7. Large File Strategy — `qt_add_big_resources()`

When a resource set contains very large files (e.g., large videos, databases,
lookup tables) the generated C++ translation unit can exceed compiler limits or
dramatically slow down compilation.

`qt_add_big_resources()` solves this by producing a compiled **object file**
directly instead of C++ source, bypassing compiler constraints.

```
  Normal resources                  Big resources
  ────────────────                  ─────────────

  .qrc  ──►  rcc  ──►  .cpp         .qrc  ──►  rcc --pass1  ──►  .cpp (tiny)
                          │                                              │
                     Compiler                                       Compiler
                          │                                              │
                        .obj         .qrc  ──►  rcc --pass2  ──►  .obj (large)
                          │                                              │
                       Linker ◄────────────────────────────────────────┘
```

### CMake usage

```cmake
qt_add_big_resources(BIG_RESOURCE_OBJECTS "heavy_assets"
    PREFIX "/assets"
    FILES
        videos/intro.mp4          # 120 MB
        databases/lookup.db       # 80 MB
)

qt_add_executable(MyApp
    main.cpp
    ${BIG_RESOURCE_OBJECTS}       # add the object files to the target
)
```

Note: `qt_add_big_resources()` returns a list of object files in the output
variable, which must be added to the target manually.

### When to choose which function

```
  ┌──────────────────────────┬───────────────────────────────────────────┐
  │  Scenario                │  Recommended function                     │
  ├──────────────────────────┼───────────────────────────────────────────┤
  │  Icons, QML, JSON < 5MB  │  qt_add_resources()       (default)       │
  │  Fonts, shaders, audio   │  qt_add_resources()       (default)       │
  │  Large binary blobs      │  qt_add_big_resources()   (object file)   │
  │  Shipping separately     │  rcc --binary → .rcc file (see §8)        │
  └──────────────────────────┴───────────────────────────────────────────┘
```

---

## 8. Runtime Resource Loading — `QResource::registerResource()`

Sometimes you want to ship resource data as **separate binary files** (e.g.,
DLC content, plugin assets, locale packs) and load them on demand.

### 8.1 Creating a binary .rcc file

```cmake
# CMakeLists.txt — build a stand-alone .rcc
add_custom_command(
    OUTPUT  "${CMAKE_BINARY_DIR}/locale_pack.rcc"
    COMMAND Qt6::rcc
            --binary
            --name locale_pack
            -o "${CMAKE_BINARY_DIR}/locale_pack.rcc"
            "${CMAKE_CURRENT_SOURCE_DIR}/locale_pack.qrc"
    DEPENDS locale_pack.qrc
    COMMENT "Building binary resource file locale_pack.rcc"
)
add_custom_target(LocalePack ALL
    DEPENDS "${CMAKE_BINARY_DIR}/locale_pack.rcc"
)
```

Or from the command line:

```bash
rcc --binary --name locale_pack -o locale_pack.rcc locale_pack.qrc
```

### 8.2 Loading a .rcc file at runtime

```cpp
#include <QResource>
#include <QFile>
#include <QMessageBox>

// ── Load from file path ─────────────────────────────────────────────────────
bool loadResourcePack(const QString &rccPath, const QString &mountPoint)
{
    // mountPoint example: "/locale"  → files appear at :/locale/…
    if (!QResource::registerResource(rccPath, mountPoint)) {
        qWarning() << "Failed to register resource:" << rccPath;
        return false;
    }
    qDebug() << "Registered" << rccPath << "at" << mountPoint;
    return true;
}

// ── Load from a QByteArray (e.g., downloaded from server) ──────────────────
bool loadResourceFromMemory(const QByteArray &data, const QString &mountPoint)
{
    // IMPORTANT: The QByteArray must stay alive as long as resources are used.
    // registerResource() with uchar* does NOT copy the data.
    const uchar *raw = reinterpret_cast<const uchar *>(data.constData());
    return QResource::registerResource(raw, mountPoint);
}

// ── Unload when no longer needed ────────────────────────────────────────────
void unloadResourcePack(const QString &rccPath, const QString &mountPoint)
{
    QResource::unregisterResource(rccPath, mountPoint);
}
```

### 8.3 Complete runtime loading example

```cpp
#include <QApplication>
#include <QResource>
#include <QFile>
#include <QPixmap>
#include <QLabel>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // Load built-in resources (embedded at compile time)
    // — these are available immediately via :/

    // Load an optional runtime pack
    const QString packPath = QApplication::applicationDirPath()
                             + "/plugins/skin_blue.rcc";

    if (QFile::exists(packPath)) {
        if (QResource::registerResource(packPath, "/skins")) {
            qDebug() << "Skin pack loaded.";
        }
    }

    // Now use :/skins/background.png if the pack was loaded
    QLabel *bg = new QLabel;
    if (QFile::exists(":/skins/background.png")) {
        bg->setPixmap(QPixmap(":/skins/background.png"));
    } else {
        bg->setPixmap(QPixmap(":/default/background.png")); // fallback
    }
    bg->show();

    return app.exec();
}
```

---

## 9. Qt Quick / QML Resources

QML files and their assets must be registered so the QML engine can find them.
Use `qt_add_qml_module()` which internally calls `qt_add_resources()`.

```cmake
qt_add_qml_module(MyApp
    URI         com.example.myapp
    VERSION     1.0
    QML_FILES
        qml/Main.qml
        qml/HomeScreen.qml
        qml/SettingsScreen.qml
    RESOURCES
        images/background.png
        images/avatar_placeholder.png
)
```

Access in QML:

```qml
// Main.qml
import QtQuick 2.15
import com.example.myapp 1.0

Rectangle {
    width: 800; height: 600

    Image {
        anchors.fill: parent
        // Resources declared in the same module are accessible directly
        source: "images/background.png"
        // Or via full qrc path:
        // source: "qrc:/com/example/myapp/images/background.png"
    }
}
```

---

## 10. Listing and Inspecting Resources

### 10.1 Enumerate everything mounted at a path

```cpp
#include <QDirIterator>
#include <QDebug>

void listAllResources(const QString &rootPath = ":/")
{
    QDirIterator it(rootPath,
                    QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);
    while (it.hasNext()) {
        qDebug() << it.next();
    }
}
```

### 10.2 Inspect a single resource entry

```cpp
#include <QResource>

void inspectResource(const QString &path)
{
    QResource res(path);
    if (!res.isValid()) {
        qDebug() << path << "not found in resources";
        return;
    }

    qDebug() << "Path       :" << path;
    qDebug() << "Size       :" << res.size() << "bytes";
    qDebug() << "Compressed :" << (res.compressionAlgorithm()
                                   != QResource::NoCompression);
    // res.data() returns a raw pointer to the (possibly compressed) data
}
```

### 10.3 Using rcc to list contents offline

```bash
# List all files that would be embedded
rcc --list myapp.qrc

# Dump the binary resource structure for debugging
rcc --binary -o /tmp/check.rcc myapp.qrc
rcc --list /tmp/check.rcc       # list contents of a binary rcc
```

---

## 11. Common Pitfalls

### 11.1 Forgetting the leading slash in the path

```cpp
// ✗ Wrong — file not found
QFile f("images/logo.png");

// ✓ Correct
QFile f(":/images/logo.png");
```

### 11.2 Case sensitivity

The resource virtual file system is **case-sensitive on all platforms**,
including Windows:

```cpp
// ✗ Wrong if the file is stored as "Logo.png"
QPixmap px(":/images/logo.png");

// ✓ Must match the case exactly as declared in CMake / .qrc
QPixmap px(":/images/Logo.png");
```

### 11.3 Memory lifetime for in-memory registration

```cpp
void danger()
{
    QByteArray data = loadRccFromNetwork();
    // registerResource() does NOT copy — it stores a raw pointer!
    QResource::registerResource(
        reinterpret_cast<const uchar *>(data.constData()), "/net");

    // data goes out of scope here → dangling pointer → crash!
}

// ✓ Keep data alive as a member or static:
class ResourceManager {
    QByteArray m_rccData;         // kept alive
public:
    bool load(const QByteArray &rcc) {
        m_rccData = rcc;
        return QResource::registerResource(
            reinterpret_cast<const uchar *>(m_rccData.constData()), "/net");
    }
};
```

### 11.4 Resource name collisions

Each `qt_add_resources()` call needs a **unique resource name** within the target:

```cmake
# ✗ Both use the name "resources" — second one silently wins
qt_add_resources(MyApp "resources" PREFIX "/a" FILES a.txt)
qt_add_resources(MyApp "resources" PREFIX "/b" FILES b.txt)

# ✓ Use distinct names
qt_add_resources(MyApp "res_a"  PREFIX "/a" FILES a.txt)
qt_add_resources(MyApp "res_b"  PREFIX "/b" FILES b.txt)
```

### 11.5 Qt Quick module URI vs. resource path

When a QML file is part of a `qt_add_qml_module()`, its resource path is derived
from the URI, not the source directory:

```
URI: com.example.myapp
File: qml/HomeScreen.qml
→ Resource path: :/com/example/myapp/HomeScreen.qml
```

Do not hardcode the full path — use the short relative form inside the same
module.

---

## 12. Summary

```
  ┌─────────────────────────────────────────────────────────────────────────┐
  │                   Qt Resource System — Quick Reference                  │
  ├──────────────────────────┬──────────────────────────────────────────────┤
  │  Goal                    │  Tool / API                                  │
  ├──────────────────────────┼──────────────────────────────────────────────┤
  │  Embed small/medium files│  qt_add_resources()  in CMakeLists.txt       │
  │  Embed very large files  │  qt_add_big_resources()  → object files      │
  │  Ship assets separately  │  rcc --binary → .rcc file                    │
  │  Load .rcc at runtime    │  QResource::registerResource(path, mount)    │
  │  Load .rcc from memory   │  QResource::registerResource(uchar*, mount)  │
  │  Unload a pack           │  QResource::unregisterResource(...)          │
  │  Access any resource     │  QFile / QPixmap / QIcon with ":/" prefix    │
  │  Access from QML         │  "qrc:/..." or relative path in same module  │
  │  List resources          │  QDirIterator on ":/"  or  rcc --list        │
  │  Inspect a resource      │  QResource(path).size() / .data()            │
  ├──────────────────────────┴──────────────────────────────────────────────┤
  │                           Key rules                                     │
  │                                                                         │
  │  • Always prefix paths with :/  when reading resources from C++         │
  │  • Virtual FS is case-sensitive on ALL platforms                        │
  │  • Keep QByteArray alive when registering in-memory resources           │
  │  • Use unique names per qt_add_resources() call within a target         │
  │  • qt_add_qml_module() handles QML resource registration automatically  │
  │  • Big resources bypass compiler limits — use for files > ~5 MB         │
  └─────────────────────────────────────────────────────────────────────────┘
```

The Qt Resource System provides a clean, cross-platform mechanism for bundling
all application assets into the binary.  For typical projects, `qt_add_resources()`
in CMakeLists.txt is all you need.  For large assets use `qt_add_big_resources()`,
and for dynamically loaded or user-distributed asset packs use
`QResource::registerResource()` with externally built `.rcc` files.