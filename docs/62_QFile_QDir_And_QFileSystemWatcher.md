# 62. QFile, QDir & QFileSystemWatcher

**QDir** — path construction with `filePath()` / `cleanPath()`, recursive directory listing with filters and sort flags, `mkpath()` / `removeRecursively()`, and the `QStandardPaths` approach for proper app data locations.

**QFile** — the open-flag matrix is shown in ASCII, then six concrete examples: sequential text read, text write, binary random-access with `seek()` / `pos()`, whole-file `readAll()`, crash-safe atomic writes with `QSaveFile`, and copy/rename/remove operations.

**QFileSystemWatcher** — an ASCII event-flow diagram shows how OS-native mechanisms (`inotify`, `FSEvents`, `ReadDirectoryChangesW`) feed into Qt signals. The critical **delete-then-create editor problem** is illustrated and solved, plus a platform limit reference for inotify watch counts.

**Live Reload example** — a complete `ConfigManager` class ties all three together: watches a JSON config directory, debounces rapid events with a `QTimer`, re-adds paths lost after editor renames, and emits a `configChanged()` signal — a production-ready pattern.

## Cross-Platform File I/O and Live Filesystem Monitoring in Qt

---

## Table of Contents

1. [Overview](#overview)
2. [Architecture Overview (ASCII)](#architecture-overview)
3. [QDir — Cross-Platform Path & Directory Handling](#qdir)
4. [QFile — Sequential vs. Random-Access I/O](#qfile)
5. [QFileSystemWatcher — Live Reload Patterns](#qfilesystemwatcher)
6. [Combining All Three: Live Config Reload](#combining-all-three-live-config-reload)
7. [Error Handling & Best Practices](#error-handling--best-practices)
8. [Summary](#summary)

---

## Overview

Qt provides a rich, cross-platform filesystem API built around three complementary classes:

| Class | Purpose |
|---|---|
| `QDir` | Navigate, list, create, and query directories and paths |
| `QFile` | Read/write files — both sequential (streaming) and random-access |
| `QFileSystemWatcher` | Monitor files and directories for changes at runtime |

Together they form the backbone of Qt file operations — from simple config reads to complex live-reload systems — all without writing a single platform-specific line of code.

---

## Architecture Overview

```
  APPLICATION LAYER
  ┌───────────────────────────────────────────────────────────┐
  │                                                           │
  │   ┌───────────┐    ┌───────────┐    ┌─────────────────┐   │
  │   │  QDir     │    │  QFile    │    │ QFileSystem-    │   │
  │   │           │    │           │    │ Watcher         │   │
  │   │ path ops  │    │ read/write│    │                 │   │
  │   │ listing   │    │ seek/tell │    │ fileChanged()   │   │
  │   │ filters   │    │ stream I/O│    │ dirChanged()    │   │
  │   └─────┬─────┘    └─────┬─────┘    └────────┬────────┘   │
  │         │               │                    │            │
  └─────────┼───────────────┼────────────────────┼────────────┘
            │               │                    │
  ┌─────────▼───────────────▼────────────────────▼────────────┐
  │              Qt Abstraction Layer (QAbstractFileEngine)   │
  └──────────────────────────┬────────────────────────────────┘
                             │
            ┌────────────────┼────────────────┐
            │                │                │
     ┌──────▼──────┐  ┌──────▼──────┐  ┌─────▼──────┐
     │   Windows   │  │   Linux     │  │   macOS    │
     │  Win32 API  │  │POSIX/inotify│  │  FSEvents  │
     └─────────────┘  └─────────────┘  └────────────┘
```

```
  QFILE ACCESS MODES
  ┌──────────────────────────────────────────────────────┐
  │                                                      │
  │  Sequential Access (Streaming)                       │
  │  ┌────┬────┬────┬────┬────┬────┬────┬────┐           │
  │  │ B0 │ B1 │ B2 │ B3 │ B4 │ B5 │ B6 │ B7 │           │
  │  └────┴────┴────┴────┴────┴────┴────┴────┘           │
  │  ──────────────►  (read/write forward only)          │
  │                                                      │
  │  Random Access (seek/tell)                           │
  │  ┌────┬────┬────┬────┬────┬────┬────┬────┐           │
  │  │ B0 │ B1 │ B2 │ B3 │ B4 │ B5 │ B6 │ B7 │           │
  │  └────┴────┴────┴────┴────┴────┴────┴────┘           │
  │       ▲              ▲         ▲                     │
  │       │              │         └── seek(6)           │
  │       │              └──────────── seek(3)           │
  │       └─────────────────────────── seek(1)           │
  └──────────────────────────────────────────────────────┘
```

---

## QDir

`QDir` is Qt's cross-platform directory and path-manipulation class. It handles separator differences (`\` vs `/`), provides powerful file listing with filters and sort flags, and enables safe path construction that works identically on all platforms.

### 1. Path Construction & Normalization

Qt always uses `/` internally. `QDir::toNativeSeparators()` converts to the OS convention for display, but the Qt-internal form always works.

```cpp
#include <QDir>
#include <QDebug>

void pathDemo()
{
    // Construct paths safely — no need to worry about \ vs /
    QDir homeDir = QDir::home();
    QString configPath = homeDir.filePath("myapp/config.ini");

    qDebug() << "Home:"       << homeDir.absolutePath();
    qDebug() << "Config:"     << configPath;
    qDebug() << "Native sep:" << QDir::toNativeSeparators(configPath);

    // Clean up a messy path (removes .., extra slashes, etc.)
    QString messy = "/home/user/../user/./docs//file.txt";
    QString clean = QDir::cleanPath(messy);
    qDebug() << "Cleaned:" << clean;
    // Output: "/home/user/docs/file.txt"

    // Compute relative path between two absolute paths
    QDir base("/home/user/projects");
    QString rel = base.relativeFilePath("/home/user/projects/qt/demo.cpp");
    qDebug() << "Relative:" << rel;   // "qt/demo.cpp"
}
```

### 2. Listing Directory Contents

```cpp
#include <QDir>
#include <QFileInfoList>
#include <QDebug>

void listDirectory(const QString &path)
{
    QDir dir(path);

    // Filter: only files, no hidden, only *.cpp and *.h
    QStringList nameFilters = {"*.cpp", "*.h"};
    QDir::Filters filters   = QDir::Files | QDir::NoDotAndDotDot;
    QDir::SortFlags sorting = QDir::Name | QDir::IgnoreCase;

    QFileInfoList entries = dir.entryInfoList(nameFilters, filters, sorting);

    qDebug() << "Sources in" << path << ":";
    for (const QFileInfo &fi : entries) {
        qDebug() << QString("  %-40s  %8lld bytes  %s")
                        .arg(fi.fileName(), -40)
                        .arg(fi.size())
                        .arg(fi.lastModified().toString(Qt::ISODate));
    }
}
```

### 3. Creating and Removing Directories

```cpp
#include <QDir>
#include <QDebug>

bool ensureDirectoryExists(const QString &path)
{
    QDir dir(path);
    if (dir.exists()) {
        qDebug() << "Directory already exists:" << path;
        return true;
    }

    // mkpath() creates all intermediate directories — like mkdir -p
    if (!dir.mkpath(".")) {
        qDebug() << "ERROR: could not create" << path;
        return false;
    }
    qDebug() << "Created:" << path;
    return true;
}

void removeTemporaryDir(const QString &path)
{
    QDir dir(path);
    // removeRecursively() — Qt 5.0+
    if (dir.removeRecursively()) {
        qDebug() << "Removed:" << path;
    } else {
        qDebug() << "Failed to remove:" << path;
    }
}
```

### 4. Special Directories

```cpp
void specialDirs()
{
    qDebug() << "Home:    " << QDir::homePath();
    qDebug() << "Temp:    " << QDir::tempPath();
    qDebug() << "Current: " << QDir::currentPath();
    qDebug() << "Root:    " << QDir::rootPath();

    // QStandardPaths is the modern, recommended approach for app data dirs
    #include <QStandardPaths>
    QString appData = QStandardPaths::writableLocation(
                          QStandardPaths::AppDataLocation);
    qDebug() << "AppData: " << appData;
}
```

---

## QFile

`QFile` inherits `QIODevice`, giving it a unified read/write interface. It supports two fundamental access patterns:

- **Sequential**: read line by line or in chunks from start to end (suitable for large files)
- **Random Access**: seek to arbitrary positions (suitable for binary formats, in-place editing)

### Open Flags Reference

```
  ┌──────────────────────────────────────────────────────────┐
  │  QIODevice Open Flags                                    │
  │                                                          │
  │  QIODevice::ReadOnly   ──► Open for reading only         │
  │  QIODevice::WriteOnly  ──► Open for writing only         │
  │  QIODevice::ReadWrite  ──► Open for reading + writing    │
  │  QIODevice::Append     ──► Writes go to end of file      │
  │  QIODevice::Truncate   ──► Erase existing content        │
  │  QIODevice::Text       ──► Translate \n <-> \r\n (OS)    │
  │  QIODevice::Unbuffered ──► Bypass OS buffer              │
  │                                                          │
  │  Common combinations:                                    │
  │   ReadOnly | Text    ──► Text file reading               │
  │   WriteOnly | Text                                       │
  │   | Truncate         ──► Text file (over)writing         │
  │   ReadWrite          ──► Binary random-access            │
  │   WriteOnly | Append ──► Log file appending              │
  └──────────────────────────────────────────────────────────┘
```

### 1. Text File Reading (Sequential)

```cpp
#include <QFile>
#include <QTextStream>
#include <QDebug>

void readTextFile(const QString &filePath)
{
    QFile file(filePath);

    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "Cannot open file:" << file.errorString();
        return;
    }

    QTextStream in(&file);
    in.setEncoding(QStringConverter::Utf8);  // Qt 6; use setCodec() in Qt 5

    int lineNumber = 0;
    while (!in.atEnd()) {
        QString line = in.readLine();   // reads one line, strips \n
        ++lineNumber;
        qDebug() << QString("%4d: %s").arg(lineNumber).arg(line);
    }

    file.close();   // optional — RAII closes on destruction
}
```

### 2. Text File Writing (Sequential)

```cpp
#include <QFile>
#include <QTextStream>

bool writeTextFile(const QString &filePath, const QStringList &lines)
{
    QFile file(filePath);

    if (!file.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) {
        qWarning() << "Cannot write file:" << file.errorString();
        return false;
    }

    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);

    for (const QString &line : lines) {
        out << line << "\n";
    }

    // Ensure all buffered data is written before closing
    out.flush();
    file.close();
    return true;
}
```

### 3. Binary File — Random Access with Seek/Tell

```cpp
#include <QFile>
#include <QDataStream>
#include <QDebug>

struct FileHeader {
    quint32 magic;      // 4 bytes: "MYFT" = 0x4D594654
    quint16 version;    // 2 bytes
    quint32 dataOffset; // 4 bytes: byte offset to first data record
};
// Total header: 10 bytes

void randomAccessDemo(const QString &filePath)
{
    QFile file(filePath);

    if (!file.open(QIODevice::ReadWrite)) {
        qWarning() << "Open failed:" << file.errorString();
        return;
    }

    QDataStream ds(&file);
    ds.setByteOrder(QDataStream::LittleEndian);

    // ── Write a header at position 0 ─────────────────────────
    file.seek(0);
    ds << quint32(0x4D594654)   // magic
       << quint16(1)            // version
       << quint32(10);          // data starts at byte 10

    // ── Write some data records ───────────────────────────────
    file.seek(10);
    ds << quint32(42) << 3.14f;
    ds << quint32(99) << 2.71f;

    qDebug() << "File size after write:" << file.size();

    // ── Seek back and read the header ─────────────────────────
    file.seek(0);
    quint32 magic;    ds >> magic;
    quint16 version;  ds >> version;
    quint32 dataOff;  ds >> dataOff;

    qDebug() << QString("Magic: 0x%1  Version: %2  DataOffset: %3")
                    .arg(magic, 8, 16, QChar('0'))
                    .arg(version)
                    .arg(dataOff);

    // ── Seek to data offset and read records ──────────────────
    file.seek(dataOff);
    quint32 id; float value;

    ds >> id >> value;
    qDebug() << "Record 1:" << id << value;

    ds >> id >> value;
    qDebug() << "Record 2:" << id << value;

    // ── Report current position ───────────────────────────────
    qDebug() << "Current position:" << file.pos();

    file.close();
}
```

### 4. Whole-File Read/Write with QByteArray

```cpp
#include <QFile>

QByteArray readEntireFile(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        qWarning() << "Read failed:" << file.errorString();
        return {};
    }
    return file.readAll();   // reads entire file into memory
}

bool writeEntireFile(const QString &filePath, const QByteArray &data)
{
    QFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        qWarning() << "Write failed:" << file.errorString();
        return false;
    }
    return file.write(data) == data.size();
}
```

### 5. Safe Atomic Write (Temp File + Rename)

Never write directly to the target file if a crash mid-write would leave it corrupt.

```cpp
#include <QFile>
#include <QSaveFile>  // Qt 5.1+

bool atomicWrite(const QString &targetPath, const QByteArray &data)
{
    // QSaveFile writes to a temp file, then atomically renames on commit()
    QSaveFile file(targetPath);

    if (!file.open(QIODevice::WriteOnly)) {
        qWarning() << "Cannot open save file:" << file.errorString();
        return false;
    }

    file.write(data);

    if (!file.commit()) {   // atomic rename into place
        qWarning() << "Commit failed:" << file.errorString();
        return false;
    }
    return true;
}
```

### 6. File Copy, Rename, Remove

```cpp
void fileOps(const QString &src, const QString &dst)
{
    // Copy (will fail if dst exists — remove first if needed)
    if (QFile::exists(dst)) {
        QFile::remove(dst);
    }
    if (!QFile::copy(src, dst)) {
        qWarning() << "Copy failed";
    }

    // Rename / move (atomic on same filesystem)
    if (!QFile::rename(src, dst + ".bak")) {
        qWarning() << "Rename failed";
    }

    // Remove
    if (!QFile::remove(dst)) {
        qWarning() << "Remove failed";
    }
}
```

---

## QFileSystemWatcher

`QFileSystemWatcher` monitors specific files and directories for changes. Under the hood it uses the most efficient native mechanism available: `inotify` on Linux, `FSEvents` / `kqueue` on macOS, and `ReadDirectoryChangesW` on Windows.

### Watcher Architecture

```
  ┌────────────────────────────────────────────────────────────┐
  │  QFileSystemWatcher event flow                             │
  │                                                            │
  │                    ┌─────────────┐                         │
  │    ┌───────────────► inotify /   │                         │
  │    │               │ FSEvents /  │                         │
  │    │               │ Win32 API   │                         │
  │    │               └──────┬──────┘                         │
  │    │                      │ OS event                       │
  │    │               ┌──────▼──────┐                         │
  │    │               │QFileSystem  │                         │
  │    │               │Watcher      │                         │
  │    │               │  internal   │                         │
  │    │               │  thread     │                         │
  │    │               └──────┬──────┘                         │
  │    │                      │ queued signal (thread-safe)    │
  │    │               ┌──────▼──────┐                         │
  │  Filesystem        │ Qt Event    │                         │
  │  changes           │ Loop        │                         │
  │    │               └──────┬──────┘                         │
  │    │                      │                                │
  │    │          ┌───────────┴───────────┐                    │
  │    │          │                       │                    │
  │    │   ┌──────▼──────┐       ┌────────▼──────┐             │
  │    │   │fileChanged()│       │ dirChanged()  │             │
  │    │   │  signal     │       │  signal       │             │
  │    │   └──────┬──────┘       └────────┬──────┘             │
  │    │          │                       │                    │
  │    │   ┌──────▼──────┐       ┌────────▼──────┐             │
  │    │   │  App slot:  │       │  App slot:    │             │
  │    │   │  reload     │       │  refresh list │             │
  │    │   │  config     │       │  of files     │             │
  │    └───│─────────────│───────│───────────────┘             │
  │        └─────────────┘       └───────────────┘             │
  └────────────────────────────────────────────────────────────┘
```

### 1. Basic Watcher Setup

```cpp
#include <QFileSystemWatcher>
#include <QDebug>

class FileWatcherDemo : public QObject
{
    Q_OBJECT

public:
    explicit FileWatcherDemo(QObject *parent = nullptr) : QObject(parent)
    {
        // Watch a specific file
        m_watcher.addPath("/etc/myapp/config.ini");

        // Watch a directory (fires when files are added/removed/renamed)
        m_watcher.addPath("/var/log/myapp");

        connect(&m_watcher, &QFileSystemWatcher::fileChanged,
                this, &FileWatcherDemo::onFileChanged);

        connect(&m_watcher, &QFileSystemWatcher::directoryChanged,
                this, &FileWatcherDemo::onDirectoryChanged);

        qDebug() << "Watching files:"    << m_watcher.files();
        qDebug() << "Watching dirs:"     << m_watcher.directories();
    }

private slots:
    void onFileChanged(const QString &path)
    {
        qDebug() << "[FILE CHANGED]" << path;
        // NOTE: On some systems, editors do delete-then-create.
        // The file may briefly disappear — re-add it if needed.
        if (!QFile::exists(path)) {
            qDebug() << "  File was deleted (or moved). Waiting for re-creation...";
        } else {
            qDebug() << "  File modified in place.";
            // Re-add: editors that do delete+create remove the path from the watcher
            if (!m_watcher.files().contains(path)) {
                m_watcher.addPath(path);
            }
        }
    }

    void onDirectoryChanged(const QString &path)
    {
        qDebug() << "[DIR CHANGED]" << path;
        QDir dir(path);
        QStringList current = dir.entryList(QDir::Files | QDir::NoDotAndDotDot);
        qDebug() << "  Current contents:" << current;
    }

private:
    QFileSystemWatcher m_watcher;
};
```

### 2. The "Delete-then-Create" Editor Problem

```
  Most editors use one of two save strategies:
  ┌─────────────────────────────────────────────────────────┐
  │                                                         │
  │  Strategy A: Modify in place (e.g. notepad.exe)         │
  │  ─────────────────────────────────────────────          │
  │  file.ini ──modify──► file.ini   [inode unchanged]      │
  │  Result: fileChanged() fires, path stays watched        │
  │                                                         │
  │  Strategy B: Delete + rename (e.g. vim, Kate, nano)     │
  │  ─────────────────────────────────────────────          │
  │  file.ini ──delete──► (gone)                            │
  │  file.ini~ ──rename──► file.ini  [new inode!]           │
  │  Result: fileChanged() fires, path is REMOVED           │
  │          from watcher! Must re-add it!                  │
  └─────────────────────────────────────────────────────────┘
```

```cpp
// Robust handler that re-adds the path after delete+create saves
void onFileChanged(const QString &path)
{
    // Small delay to allow the editor to finish renaming
    QTimer::singleShot(100, this, [this, path]() {
        if (QFile::exists(path)) {
            // Ensure the watcher still covers this path
            if (!m_watcher.files().contains(path)) {
                m_watcher.addPath(path);
                qDebug() << "Re-added to watcher:" << path;
            }
            reloadConfig(path);
        } else {
            qDebug() << "File removed, no longer watching:" << path;
        }
    });
}
```

---

## Combining All Three: Live Config Reload

A practical pattern that ties all three classes together: watch a config directory, detect file changes, and reload configuration without restarting the application.

```
  LIVE RELOAD ARCHITECTURE
  ┌─────────────────────────────────────────────────────────────┐
  │                                                             │
  │  /etc/myapp/                                                │
  │  ├── config.ini    ◄──── QFileSystemWatcher monitors        │
  │  ├── rules.json         this entire directory               │
  │  └── themes/                                                │
  │                                                             │
  │  1. User edits config.ini with external editor              │
  │  2. QFileSystemWatcher fires fileChanged() or dirChanged()  │
  │  3. App reads new file via QFile + QTextStream / QSettings  │
  │  4. App updates internal state — no restart needed          │
  │                                                             │
  └─────────────────────────────────────────────────────────────┘
```

```cpp
#ifndef CONFIGMANAGER_H
#define CONFIGMANAGER_H

#include <QObject>
#include <QFile>
#include <QDir>
#include <QFileSystemWatcher>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QDebug>

/**
 * ConfigManager
 *
 * - Watches a configuration directory with QFileSystemWatcher
 * - Reloads JSON config files automatically when they change
 * - Handles the delete+create editor pattern gracefully
 * - Debounces rapid changes with a QTimer
 */
class ConfigManager : public QObject
{
    Q_OBJECT

public:
    explicit ConfigManager(const QString &configDir, QObject *parent = nullptr)
        : QObject(parent)
        , m_configDir(configDir)
    {
        // ── Ensure the config directory exists ───────────────
        QDir dir(configDir);
        if (!dir.exists()) {
            if (!dir.mkpath(".")) {
                qFatal("Cannot create config directory: %s",
                       qPrintable(configDir));
            }
        }

        // ── Set up debounce timer ─────────────────────────────
        // Many editors produce multiple events in rapid succession.
        // Wait 200 ms of silence before reloading.
        m_debounce.setSingleShot(true);
        m_debounce.setInterval(200);
        connect(&m_debounce, &QTimer::timeout,
                this, &ConfigManager::performReload);

        // ── Watch directory and all existing .json files ──────
        m_watcher.addPath(configDir);

        const QStringList jsonFiles =
            dir.entryList({"*.json"}, QDir::Files | QDir::NoDotAndDotDot);
        for (const QString &f : jsonFiles) {
            m_watcher.addPath(dir.filePath(f));
        }

        connect(&m_watcher, &QFileSystemWatcher::fileChanged,
                this, &ConfigManager::onFileChanged);
        connect(&m_watcher, &QFileSystemWatcher::directoryChanged,
                this, &ConfigManager::onDirChanged);

        // ── Initial load ──────────────────────────────────────
        loadAllConfigs();

        qDebug() << "ConfigManager ready, watching:" << configDir;
    }

    QJsonObject config(const QString &filename) const
    {
        return m_configs.value(filename);
    }

signals:
    void configChanged(const QString &filename, const QJsonObject &newConfig);

private slots:
    void onFileChanged(const QString &path)
    {
        qDebug() << "File event:" << path;

        // Re-add if editor did a delete+create
        if (!m_watcher.files().contains(path) && QFile::exists(path)) {
            m_watcher.addPath(path);
        }

        m_pendingPath = path;
        m_debounce.start();   // restart the 200 ms debounce window
    }

    void onDirChanged(const QString &path)
    {
        qDebug() << "Directory event:" << path;

        // Newly created files won't be watched yet — add them
        QDir dir(path);
        const QStringList files =
            dir.entryList({"*.json"}, QDir::Files | QDir::NoDotAndDotDot);

        for (const QString &f : files) {
            const QString fullPath = dir.filePath(f);
            if (!m_watcher.files().contains(fullPath)) {
                m_watcher.addPath(fullPath);
                qDebug() << "  Now watching new file:" << fullPath;
            }
        }

        m_pendingPath.clear();   // reload everything
        m_debounce.start();
    }

    void performReload()
    {
        if (m_pendingPath.isEmpty()) {
            loadAllConfigs();
        } else {
            loadConfig(m_pendingPath);
            m_pendingPath.clear();
        }
    }

private:
    void loadAllConfigs()
    {
        QDir dir(m_configDir);
        const QStringList files =
            dir.entryList({"*.json"}, QDir::Files | QDir::NoDotAndDotDot);
        for (const QString &f : files) {
            loadConfig(dir.filePath(f));
        }
    }

    void loadConfig(const QString &filePath)
    {
        QFile file(filePath);
        if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            qWarning() << "Cannot open config:" << file.errorString();
            return;
        }

        const QByteArray raw = file.readAll();
        QJsonParseError err;
        const QJsonDocument doc = QJsonDocument::fromJson(raw, &err);

        if (err.error != QJsonParseError::NoError) {
            qWarning() << "JSON parse error in" << filePath
                       << ":" << err.errorString();
            return;
        }

        const QString filename = QFileInfo(filePath).fileName();
        const QJsonObject obj  = doc.object();

        m_configs[filename] = obj;
        qDebug() << "Loaded config:" << filename
                 << "(" << obj.keys().size() << "keys )";

        emit configChanged(filename, obj);
    }

    QString               m_configDir;
    QFileSystemWatcher    m_watcher;
    QTimer                m_debounce;
    QString               m_pendingPath;
    QMap<QString, QJsonObject> m_configs;
};

#endif // CONFIGMANAGER_H
```

### Usage in main.cpp

```cpp
#include <QCoreApplication>
#include "configmanager.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    ConfigManager manager(QDir::homePath() + "/.config/myapp");

    QObject::connect(&manager, &ConfigManager::configChanged,
        [](const QString &filename, const QJsonObject &cfg) {
            qDebug() << "==> Config reloaded:" << filename;
            // Apply the new settings in your application here
        });

    return app.exec();
}
```

---

## Error Handling & Best Practices

### Error Handling Patterns

```cpp
#include <QFile>
#include <QTextStream>
#include <stdexcept>

// Pattern 1: Boolean return — simple
bool readConfig(const QString &path, QString &outContent)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        qWarning() << "readConfig:" << f.errorString();
        return false;
    }
    outContent = QTextStream(&f).readAll();
    return true;
}

// Pattern 2: Exception — for deep call stacks
QString readConfigOrThrow(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        throw std::runtime_error(
            QString("Cannot open '%1': %2")
                .arg(path, f.errorString())
                .toStdString());
    }
    return QTextStream(&f).readAll();
}

// Pattern 3: Expected / optional — modern Qt 6 style
std::optional<QString> tryReadConfig(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return std::nullopt;
    return QTextStream(&f).readAll();
}
```

### Best Practices Checklist

```
  ┌───────────────────────────────────────────────────────────┐
  │  QFile / QDir / QFileSystemWatcher Best Practices         │
  │                                                           │
  │  + Always check open() return value before reading        │
  │  + Use QSaveFile for critical writes (atomic)             │
  │  + Prefer QDir::cleanPath() for user-supplied paths       │
  │  + Use QStandardPaths for app data, cache, config dirs    │
  │  + Re-add watcher paths after fileChanged() if deleted    │
  │  + Debounce watcher signals (editors fire many in a row)  │
  │  + Watch parent directory for delete+create pattern       │
  │  + Always call out.flush() before closing a QTextStream   │
  │  + Set QTextStream encoding explicitly (UTF-8)            │
  │  + Use QFile::exists() before destructive operations      │
  │                                                           │
  │  - Don't hardcode path separators (\ or /)                │
  │  - Don't write directly on top of important files         │
  │  - Don't assume watcher keeps watching after rename       │
  │  - Don't ignore QFile::errorString() on failure           │
  │  - Don't mix QDataStream versions across platforms        │
  └───────────────────────────────────────────────────────────┘
```

### Platform Watcher Limits

```
  ┌────────────────────────────────────────────────────────────┐
  │  OS-level watcher constraints                              │
  │                                                            │
  │  Linux (inotify)                                           │
  │  ├── Default limit: /proc/sys/fs/inotify/max_user_watches  │
  │  │   = 8192 watches (may need tuning for large dirs)       │
  │  └── Increase: echo 524288 > /proc/.../max_user_watches    │
  │                                                            │
  │  macOS (FSEvents / kqueue)                                 │
  │  ├── kqueue: one fd per watched path (file descriptor      │
  │  │   limit applies: ulimit -n)                             │
  │  └── FSEvents: watches directory trees, very efficient     │
  │                                                            │
  │  Windows (ReadDirectoryChangesW)                           │
  │  ├── Watches directories, not individual files directly    │
  │  └── Buffer overflow possible under very high I/O load     │
  └────────────────────────────────────────────────────────────┘
```

---

## Summary

| Feature | Class | Key API |
|---|---|---|
| Path construction | `QDir` | `filePath()`, `cleanPath()`, `absolutePath()` |
| List directory | `QDir` | `entryInfoList(filters, nameFilters, sort)` |
| Create directory tree | `QDir` | `mkpath(".")` |
| Remove directory tree | `QDir` | `removeRecursively()` |
| Open file for reading | `QFile` | `open(ReadOnly | Text)` |
| Sequential text I/O | `QTextStream` | `readLine()`, `readAll()`, `<<` |
| Binary random-access | `QFile + QDataStream` | `seek()`, `pos()`, `size()` |
| Safe atomic write | `QSaveFile` | `open()`, `write()`, `commit()` |
| Quick whole-file read | `QFile` | `readAll()` → `QByteArray` |
| Monitor file changes | `QFileSystemWatcher` | `addPath()`, `fileChanged()` signal |
| Monitor dir changes | `QFileSystemWatcher` | `addPath()`, `directoryChanged()` signal |
| Re-add after rename | `QFileSystemWatcher` | check `files().contains(path)` in slot |
| Debounce rapid events | `QTimer` | `setSingleShot(true)`, `start()` |

**QDir** abstracts path handling so the same code works on Windows, macOS, and Linux.
**QFile** provides both streaming (sequential) and direct-seek (random-access) I/O over `QIODevice`, with `QSaveFile` for crash-safe atomic writes.
**QFileSystemWatcher** delivers OS-native filesystem events through Qt signals, enabling live-reload patterns — with the important caveat that editors which delete-then-create require the application to re-add the file path to the watcher after each change event.

Used together, these three classes cover essentially the full spectrum of desktop file I/O scenarios without a single `#ifdef _WIN32`.

---

*Qt documentation references: [QDir](https://doc.qt.io/qt-6/qdir.html) · [QFile](https://doc.qt.io/qt-6/qfile.html) · [QSaveFile](https://doc.qt.io/qt-6/qsavefile.html) · [QFileSystemWatcher](https://doc.qt.io/qt-6/qfilesystemwatcher.html) · [QTextStream](https://doc.qt.io/qt-6/qtextstream.html) · [QDataStream](https://doc.qt.io/qt-6/qdatastream.html)*