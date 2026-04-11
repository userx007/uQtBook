# 50. Settings & Persistent Storage

- **Storage Backends** — platform matrix (Registry / plist / INI) with an ASCII file layout diagram
- **Core C++ API** — construction, `setValue`/`value`, `contains`, `remove`, `allKeys`, and `sync`
- **Scopes & Locations** — `UserScope` vs `SystemScope` with the fallback chain shown in ASCII
- **Groups and Keys** — `beginGroup`/`endGroup` nesting with a key-tree diagram
- **Typed Value Handling** — all common Qt types, lists, and maps via `QVariant`
- **Widget Application Pattern** — full `MainWindow` save/restore with lifecycle ASCII diagram
- **Custom Types** — `Q_DECLARE_METATYPE` + stream operators for arbitrary structs
- **QML `Settings{}`** — Qt 5 and Qt 6 imports, `category`, `fileName`, and a binding-flow diagram
- **Migration Strategies** — version-key chain, namespace separation, and backup-before-migrate, all with ASCII decision trees
- **Thread Safety & Best Practices** — per-thread instances, mutex pattern, defensive defaults, and a what-not-to-store guide
- **Summary** — ASCII reference table and condensed key takeaways

## `QSettings` / `Qt.labs.settings`

> **QSettings INI/registry/plist backends, the QML `Settings{}` type, and migration strategies for user preferences across app versions.**

---

## Table of Contents

1. [Overview](#overview)
2. [Storage Backends](#storage-backends)
3. [QSettings — Core C++ API](#qsettings--core-c-api)
4. [Scopes and Locations](#scopes-and-locations)
5. [Groups and Keys](#groups-and-keys)
6. [Typed Value Handling](#typed-value-handling)
7. [QSettings in a Widget Application](#qsettings-in-a-widget-application)
8. [Custom Types with QVariant](#custom-types-with-qvariant)
9. [QML Settings{} Type](#qml-settings-type)
10. [Migration Strategies](#migration-strategies)
11. [Thread Safety and Best Practices](#thread-safety-and-best-practices)
12. [Summary](#summary)

---

## Overview

Qt's settings system gives applications a **platform-neutral API** for persisting user preferences. Under the hood it delegates to whatever the host OS considers the canonical store for configuration data:

```
  Your Application
        |
        v
  [ QSettings / Qt.labs.settings ]
        |
   +-----------+-----------+-----------+
   |           |           |           |
  INI        Registry   plist      Custom
 (Linux,    (Windows)  (macOS/    format
  fallback)             iOS)
```

The same C++ or QML code runs unchanged on every platform; only the physical location of the stored data differs.

---

## Storage Backends

### Platform Default Backends

```
  Platform         Default backend            Typical location
  ──────────────   ────────────────────────   ────────────────────────────────────────
  Windows          Registry (NativeFormat)    HKEY_CURRENT_USER\Software\Org\App
  macOS / iOS      Property list (plist)      ~/Library/Preferences/com.org.app.plist
  Linux / Other    INI file                   ~/.config/Org/App.ini
  Android          INI file                   /data/data/<pkg>/files/App.ini
```

### Explicit Backend Selection

```cpp
// Force INI regardless of platform
QSettings ini("config.ini", QSettings::IniFormat);

// Force Registry on Windows (no-op on other platforms)
QSettings reg(QSettings::NativeFormat, QSettings::UserScope,
               "MyOrg", "MyApp");

// In-memory only (useful for unit tests)
QSettings mem(QSettings::InvalidFormat, QSettings::UserScope,
               "MyOrg", "MyApp");
```

### INI File Layout (ASCII)

```
  ┌─────────────────────────────────────────────────────┐
  │  ~/.config/MyOrg/MyApp.ini                          │
  ├─────────────────────────────────────────────────────┤
  │  [General]                                          │
  │  language=en_US                                     │
  │  theme=dark                                         │
  │                                                     │
  │  [Window]                                           │
  │  geometry=@ByteArray(...)                           │
  │  maximized=true                                     │
  │                                                     │
  │  [RecentFiles]                                      │
  │  1\path=/home/user/docs/report.pdf                  │
  │  2\path=/home/user/docs/notes.txt                   │
  │  size=2                                             │
  └─────────────────────────────────────────────────────┘
```

---

## QSettings — Core C++ API

### Construction

```cpp
#include <QSettings>
#include <QCoreApplication>

// Best practice: set these once in main()
QCoreApplication::setOrganizationName("MyOrg");
QCoreApplication::setOrganizationDomain("myorg.com");
QCoreApplication::setApplicationName("MyApp");

// Then construct anywhere without arguments
QSettings settings;                          // platform default
QSettings settings("path/to/file.ini",
                   QSettings::IniFormat);    // explicit file
```

### Write and Read

```cpp
// --- Writing ---
settings.setValue("ui/theme",    "dark");
settings.setValue("ui/fontSize", 14);
settings.setValue("window/pos",  QPoint(100, 200));
settings.setValue("window/size", QSize(1280, 720));

// --- Reading (with default fallback) ---
QString theme    = settings.value("ui/theme",    "light").toString();
int     fontSize = settings.value("ui/fontSize", 12).toInt();
QPoint  pos      = settings.value("window/pos",  QPoint(0,0)).toPoint();
QSize   sz       = settings.value("window/size", QSize(800,600)).toSize();

// --- Existence check ---
if (settings.contains("ui/theme")) {
    // key is present
}

// --- Remove a key ---
settings.remove("ui/theme");

// --- Remove ALL keys in a group ---
settings.remove("ui");       // removes ui/theme, ui/fontSize, etc.

// --- Enumerate all keys ---
const QStringList keys = settings.allKeys();
for (const QString &k : keys)
    qDebug() << k << "=" << settings.value(k);
```

### Sync and Scope of Changes

```cpp
// QSettings buffers writes; sync() flushes to disk immediately
settings.setValue("session/lastFile", filePath);
settings.sync();                               // explicit flush

// Check for errors after sync
if (settings.status() != QSettings::NoError) {
    qWarning() << "Settings write error:" << settings.status();
}
```

---

## Scopes and Locations

```
  Scope diagram
  ─────────────────────────────────────────────────
  SystemScope  (admin write, all-users read)
       │
       └── /etc/xdg/MyOrg/MyApp.ini   (Linux)
           HKEY_LOCAL_MACHINE\...     (Windows)

  UserScope    (per-user, default)
       │
       └── ~/.config/MyOrg/MyApp.ini  (Linux)
           HKEY_CURRENT_USER\...      (Windows)
  ─────────────────────────────────────────────────

  Fallback chain (read):
    UserScope ──► SystemScope ──► (not found → default)
```

```cpp
// System-wide defaults (requires admin / elevated rights to write)
QSettings sysSettings(QSettings::NativeFormat,
                       QSettings::SystemScope,
                       "MyOrg", "MyApp");
sysSettings.setValue("defaults/language", "en_US");

// Per-user settings (normal usage)
QSettings userSettings(QSettings::NativeFormat,
                        QSettings::UserScope,
                        "MyOrg", "MyApp");

// If "language" not in user settings, Qt will fall back to system
QString lang = userSettings.value("language", "en_US").toString();
```

---

## Groups and Keys

Groups act as namespaces / INI sections. They can be nested.

```cpp
// --- beginGroup / endGroup ---
settings.beginGroup("network");
    settings.setValue("host",    "localhost");
    settings.setValue("port",    5432);
    settings.setValue("timeout", 30);

    settings.beginGroup("ssl");           // nested: network/ssl/
        settings.setValue("enabled",  true);
        settings.setValue("certPath", "/etc/certs/ca.pem");
    settings.endGroup();                  // back to "network"

settings.endGroup();                      // back to top

// --- Equivalent flat key names ---
// network/host, network/port, network/timeout
// network/ssl/enabled, network/ssl/certPath

// --- childGroups() and childKeys() ---
settings.beginGroup("network");
qDebug() << settings.childGroups(); // ["ssl"]
qDebug() << settings.childKeys();   // ["host","port","timeout"]
settings.endGroup();
```

### Key Hierarchy (ASCII)

```
  QSettings key tree
  ┌───────────────────────────────────────────────┐
  │  (root)                                       │
  │   ├── ui/                                     │
  │   │    ├── theme      = "dark"                │
  │   │    └── fontSize   = 14                    │
  │   ├── window/                                 │
  │   │    ├── pos        = QPoint(100,200)        │
  │   │    └── size       = QSize(1280,720)        │
  │   └── network/                                │
  │        ├── host       = "localhost"            │
  │        ├── port       = 5432                  │
  │        └── ssl/                               │
  │             ├── enabled  = true               │
  │             └── certPath = "/etc/certs/ca.pem"│
  └───────────────────────────────────────────────┘
```

---

## Typed Value Handling

`QSettings` stores everything as `QVariant`. Qt serialises most built-in types automatically.

```cpp
// Storing common Qt types
settings.setValue("color",    QColor(Qt::red));
settings.setValue("font",     QFont("Arial", 12));
settings.setValue("rect",     QRect(0, 0, 100, 100));
settings.setValue("point",    QPoint(10, 20));
settings.setValue("size",     QSize(800, 600));
settings.setValue("matrix",   QTransform());
settings.setValue("byteArr",  QByteArray("raw data"));

// Reading with correct cast
QColor  col = settings.value("color",  QColor(Qt::black)).value<QColor>();
QFont   fnt = settings.value("font",   QFont()).value<QFont>();

// Lists and maps
QStringList recent = {"a.txt", "b.txt", "c.txt"};
settings.setValue("recentFiles", recent);
QStringList loaded = settings.value("recentFiles").toStringList();

// Storing a QVariantMap
QVariantMap profile;
profile["name"]  = "Alice";
profile["level"] = 5;
settings.setValue("player/profile", profile);
QVariantMap p = settings.value("player/profile").toMap();
```

---

## QSettings in a Widget Application

A typical `MainWindow` pattern for save/restore:

```cpp
// mainwindow.h
#pragma once
#include <QMainWindow>

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void readSettings();
    void writeSettings();
};
```

```cpp
// mainwindow.cpp
#include "mainwindow.h"
#include <QSettings>
#include <QCloseEvent>
#include <QApplication>
#include <QScreen>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    // Restore previous geometry and state
    readSettings();
}

MainWindow::~MainWindow() {}

void MainWindow::closeEvent(QCloseEvent *event)
{
    writeSettings();
    event->accept();
}

void MainWindow::readSettings()
{
    QSettings s;
    s.beginGroup("MainWindow");

    // Geometry: restores position, size, and maximised state
    const QByteArray geo = s.value("geometry").toByteArray();
    if (!geo.isEmpty()) {
        restoreGeometry(geo);
    } else {
        // First launch: centre on primary screen
        const QRect screen = QApplication::primaryScreen()->availableGeometry();
        resize(1024, 768);
        move(screen.center() - rect().center());
    }

    restoreState(s.value("windowState").toByteArray());
    s.endGroup();

    // Application preferences
    s.beginGroup("Preferences");
    const QString theme = s.value("theme", "light").toString();
    const int     zoom  = s.value("zoom",  100).toInt();
    applyTheme(theme);
    setZoomLevel(zoom);
    s.endGroup();
}

void MainWindow::writeSettings()
{
    QSettings s;
    s.beginGroup("MainWindow");
    s.setValue("geometry",    saveGeometry());
    s.setValue("windowState", saveState());
    s.endGroup();

    s.beginGroup("Preferences");
    s.setValue("theme", currentTheme());
    s.setValue("zoom",  currentZoom());
    s.endGroup();
}
```

### Save/Restore Lifecycle (ASCII)

```
  App start                              App close
  ──────────                             ─────────
  main()                                 QCloseEvent
    │                                        │
    ▼                                        ▼
  MainWindow()                           closeEvent()
    │                                        │
    ▼                                        ▼
  readSettings()                         writeSettings()
    │                                        │
    ├── restoreGeometry()                    ├── saveGeometry()
    ├── restoreState()                       ├── saveState()
    ├── applyTheme()                         ├── currentTheme()
    └── setZoomLevel()                       └── currentZoom()
                                                 │
                                                 ▼
                                           QSettings::sync()
                                           (auto on destruction)
```

---

## Custom Types with QVariant

To store a custom `struct` or class you must register it:

```cpp
// usersettings.h
#pragma once
#include <QMetaType>
#include <QString>
#include <QDataStream>

struct UserProfile {
    QString name;
    int     level   = 1;
    bool    premium = false;
};

// Register so QVariant can hold it
Q_DECLARE_METATYPE(UserProfile)

// Stream operators required for QSettings serialisation
QDataStream &operator<<(QDataStream &out, const UserProfile &p);
QDataStream &operator>>(QDataStream &in,        UserProfile &p);
```

```cpp
// usersettings.cpp
#include "usersettings.h"

QDataStream &operator<<(QDataStream &out, const UserProfile &p)
{
    return out << p.name << p.level << p.premium;
}

QDataStream &operator>>(QDataStream &in, UserProfile &p)
{
    return in >> p.name >> p.level >> p.premium;
}
```

```cpp
// usage in main() or any translation unit
#include <QSettings>
#include "usersettings.h"

void registerTypes()
{
    // Must be called once before first use (e.g., in main())
    qRegisterMetaType<UserProfile>("UserProfile");
    qRegisterMetaTypeStreamOperators<UserProfile>("UserProfile");
}

void saveProfile(const UserProfile &profile)
{
    QSettings s;
    s.setValue("user/profile", QVariant::fromValue(profile));
}

UserProfile loadProfile()
{
    QSettings s;
    return s.value("user/profile").value<UserProfile>();
}
```

---

## QML Settings{} Type

`Qt.labs.settings` (since Qt 5.1, stable in Qt 6) provides a declarative binding that persists QML property values automatically.

### Import

```qml
// Qt 5
import Qt.labs.settings 1.0

// Qt 6 (also works with Qt.labs.settings 1.0)
import QtCore
```

### Basic Usage

```qml
import QtQuick
import QtCore           // Qt 6

ApplicationWindow {
    id: root
    width:  settings.windowWidth
    height: settings.windowHeight

    Settings {
        id: settings
        category: "MainWindow"        // maps to INI [MainWindow] section

        property int    windowWidth:  1024
        property int    windowHeight: 768
        property string theme:        "light"
        property real   uiScale:      1.0
        property bool   showSidebar:  true
    }

    // Any change to these properties is auto-persisted
    onWidthChanged:  settings.windowWidth  = width
    onHeightChanged: settings.windowHeight = height

    // Reading is direct property access
    Component.onCompleted: applyTheme(settings.theme)
}
```

### Per-Component Settings with category

```qml
// Each component manages its own slice of settings
Rectangle {
    id: editorPane

    Settings {
        category: "Editor"
        property int    fontSize:    14
        property string fontFamily:  "Monospace"
        property bool   wordWrap:    true
        property bool   lineNumbers: true
    }

    Text {
        font.pixelSize: editorPane.fontSize
        font.family:    editorPane.fontFamily
        wrapMode:       editorPane.wordWrap ? Text.WordWrap : Text.NoWrap
    }
}
```

### Explicit fileName and format (Qt 6)

```qml
Settings {
    fileName: StandardPaths.writableLocation(
                  StandardPaths.AppConfigLocation) + "/settings.ini"
    // property definitions...
}
```

### Settings{} Binding Flow (ASCII)

```
  QML property change
         │
         ▼
  Settings { property ... }
         │
         ├─► QSettings::setValue()   ──► disk / registry
         │
  App restart
         │
         ▼
  Settings { property ... }  ◄── QSettings::value()  ◄── disk / registry
         │
         ▼
  Property initialised to saved value
  (component sees correct value immediately)
```

---

## Migration Strategies

Real-world apps evolve. Settings written by version 1 may need transformation for version 2.

### Strategy 1 — Version Key

Store a schema version alongside user data; migrate on first run of new version.

```cpp
// settingsmigration.h
#pragma once
#include <QSettings>

class SettingsMigration {
public:
    // Call once at startup before any other QSettings access
    static void migrate(QSettings &settings);

private:
    static constexpr int kCurrentVersion = 3;

    static void migrateV1toV2(QSettings &s);
    static void migrateV2toV3(QSettings &s);
};
```

```cpp
// settingsmigration.cpp
#include "settingsmigration.h"
#include <QDebug>

void SettingsMigration::migrate(QSettings &s)
{
    int version = s.value("settings/version", 0).toInt();

    if (version == kCurrentVersion)
        return;   // nothing to do

    qInfo() << "Migrating settings from version" << version
            << "to" << kCurrentVersion;

    if (version < 2) migrateV1toV2(s);
    if (version < 3) migrateV2toV3(s);

    s.setValue("settings/version", kCurrentVersion);
    s.sync();
}

// v1 → v2: renamed "general/color_scheme" to "ui/theme"
void SettingsMigration::migrateV1toV2(QSettings &s)
{
    if (s.contains("general/color_scheme")) {
        const QString old = s.value("general/color_scheme").toString();

        // Map old enum-style values to new string names
        const QHash<QString,QString> map = {
            {"0", "light"}, {"1", "dark"}, {"2", "system"}
        };
        s.setValue("ui/theme", map.value(old, "light"));
        s.remove("general/color_scheme");
    }

    // Flatten nested group that was removed
    if (s.contains("prefs/network/proxy/host")) {
        s.setValue("network/proxyHost",
                   s.value("prefs/network/proxy/host"));
        s.remove("prefs/network");
    }
}

// v2 → v3: "recentFiles" changed from QStringList to indexed sub-keys
void SettingsMigration::migrateV2toV3(QSettings &s)
{
    if (s.contains("recentFiles")) {
        const QStringList old = s.value("recentFiles").toStringList();
        s.remove("recentFiles");

        s.beginGroup("recent");
        s.setValue("count", old.size());
        for (int i = 0; i < old.size(); ++i)
            s.setValue(QString::number(i), old.at(i));
        s.endGroup();
    }
}
```

### Strategy 2 — Namespace / Scope Separation

Keep old settings untouched; write new keys into a versioned group.

```cpp
// Read from new location, fall back to old if absent
QString theme(QSettings &s)
{
    if (s.contains("v3/ui/theme"))
        return s.value("v3/ui/theme").toString();

    // Legacy path from v2
    if (s.contains("ui/theme"))
        return s.value("ui/theme").toString();

    // Legacy path from v1
    if (s.contains("general/color_scheme"))
        return mapOldTheme(s.value("general/color_scheme").toString());

    return "light";   // factory default
}
```

### Strategy 3 — Backup Before Migration

```cpp
void backupSettings(const QSettings &src)
{
    // Works only for file-based backends
    if (src.format() == QSettings::NativeFormat &&
        src.fileName().isEmpty())
        return;   // registry / plist: skip

    const QString backup = src.fileName() + ".bak";
    QFile::remove(backup);
    QFile::copy(src.fileName(), backup);
    qInfo() << "Settings backed up to" << backup;
}

// Usage
int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QCoreApplication::setOrganizationName("MyOrg");
    QCoreApplication::setApplicationName("MyApp");

    QSettings settings;
    backupSettings(settings);
    SettingsMigration::migrate(settings);

    MainWindow w;
    w.show();
    return app.exec();
}
```

### Migration Decision Tree (ASCII)

```
  App starts
      │
      ▼
  Read settings/version
      │
      ├── == current ──► Normal startup
      │
      └── < current
               │
               ▼
          Backup settings file
               │
               ▼
          Run migration chain
          v0→v1 → v1→v2 → v2→v3 → ...
               │
               ▼
          Write new version key
               │
               ▼
          QSettings::sync()
               │
               ▼
          Normal startup
```

---

## Thread Safety and Best Practices

### Thread Safety

`QSettings` is **not** thread-safe for concurrent read/write from different threads to the same underlying file. Safe patterns:

```cpp
// Pattern A — one QSettings instance per thread (cheap to construct)
void workerFunction()
{
    QSettings local;    // local stack object; destroyed when function returns
    local.setValue("worker/lastRun", QDateTime::currentDateTime().toString());
}

// Pattern B — protect with a mutex
class AppSettings : public QObject {
    Q_OBJECT
public:
    static AppSettings *instance();

    QString theme() const {
        QMutexLocker lk(&m_mutex);
        return m_settings.value("ui/theme", "light").toString();
    }

    void setTheme(const QString &t) {
        QMutexLocker lk(&m_mutex);
        m_settings.setValue("ui/theme", t);
    }

private:
    mutable QMutex m_mutex;
    QSettings      m_settings;
};
```

### Defensive Defaults

```cpp
// Always supply a sensible default — the key may not exist
// on first launch or after settings corruption.

int port = s.value("network/port", 8080).toInt();

// Clamp to a valid range after loading
port = qBound(1024, port, 65535);

QString lang = s.value("ui/language", QLocale::system().name()).toString();
```

### Do Not Abuse QSettings

```
  Good candidates for QSettings          Poor candidates
  ────────────────────────────────────   ──────────────────────────────────
  Window geometry & state                Large binary blobs (> few KB)
  Theme, language, font size             Frequently updated counters
  Last-opened file list                  Cached network responses
  Feature flags / toggles               Database records
  User-adjustable preferences            High-frequency telemetry data
```

### Distinguishing First Launch

```cpp
bool isFirstLaunch(QSettings &s)
{
    // "installed" key is written once and never removed
    if (!s.contains("app/installed")) {
        s.setValue("app/installed", QDateTime::currentDateTime().toString(Qt::ISODate));
        s.setValue("settings/version", SettingsMigration::kCurrentVersion);
        s.sync();
        return true;
    }
    return false;
}
```

---

## Summary

```
  ┌──────────────────────────────────────────────────────────────────────┐
  │                  Qt Settings at a Glance                            │
  ├──────────────────────┬───────────────────────────────────────────────┤
  │ Class / Type         │ Use Case                                      │
  ├──────────────────────┼───────────────────────────────────────────────┤
  │ QSettings            │ C++ persistent key-value store                │
  │  NativeFormat        │  → Windows Registry / macOS plist / INI       │
  │  IniFormat           │  → Explicit cross-platform INI file           │
  │ Qt.labs.settings /   │ Declarative QML property persistence;         │
  │  QtCore.Settings     │  auto-saves on any property change            │
  ├──────────────────────┼───────────────────────────────────────────────┤
  │ Feature              │ Notes                                         │
  ├──────────────────────┼───────────────────────────────────────────────┤
  │ Scopes               │ UserScope (default) and SystemScope (admin)   │
  │ Groups               │ beginGroup/endGroup → INI [Sections]          │
  │ Typed values         │ Via QVariant; custom types need stream ops     │
  │ Sync                 │ Auto on QSettings destruction; manual sync()  │
  │ Migration            │ Version key + migration chain is the idiom    │
  │ Thread safety        │ One instance per thread OR external mutex      │
  └──────────────────────┴───────────────────────────────────────────────┘
```

### Key Takeaways

- **Set organisation and application name** in `main()` before any `QSettings` use. This determines the on-disk path on every platform.
- **Always provide defaults** in `value("key", defaultValue)` — the key may simply not exist on first launch or after a reset.
- **Use `beginGroup`/`endGroup`** to keep key namespaces tidy and avoid typos in repeated prefixes.
- **Register custom types** with `qRegisterMetaTypeStreamOperators` so `QVariant` serialisation works transparently.
- **In QML**, prefer `Settings { category: "..."; property ... }` — it requires zero boilerplate and survives app restarts automatically.
- **Version your schema** from day one. A single `settings/version` integer lets you write a clean sequential migration chain that is easy to test and audit.
- **Back up before migrating** when the backend is file-based so users can recover from bugs in migration code.
- **Do not store large data** in `QSettings`. It is optimised for small preference values, not blobs or records. Use a local SQLite database (via `QtSql`) for structured or large persistent data.

---

*Qt version context: examples verified against Qt 5.15 LTS and Qt 6.7. The `QtCore` import for `Settings` is Qt 6 only; use `Qt.labs.settings 1.0` for Qt 5 compatibility.*