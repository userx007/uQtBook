# 100. Qt Application Architecture at Scale

**Sections at a glance:**

1. **Introduction** — why the architecture matters and what problems it solves
2. **The Monolithic Problem** — an ASCII dependency graph showing the "Big Ball of Mud" and why it collapses at scale
3. **Feature-Based Module Layout** — horizontal vs vertical decomposition with a full annotated directory tree
4. **CMake Component Libraries** — root `CMakeLists.txt`, per-feature library targets, alias namespacing (`EnterpriseApp::FeatureDashboard`), and a reusable `ea_add_feature_library` macro
5. **Plugin Registries** — `IExporterPlugin` interface, `PluginRegistry` with `QPluginLoader`, a concrete `PdfExporterPlugin` implementation with metadata JSON, and runtime loading in `AppController`
6. **Shared QML Design System** — `DSTokens` singleton with colour, spacing and typography tokens, a full `DSButton` component with variants and loading state
7. **Service Locator / DI** — type-safe `ServiceLocator<T>` using `std::shared_ptr<void>` and `std::type_index`, wired up in `main.cpp`
8. **EventBus** — typed pub/sub system (`UserLoggedInEvent`, `ReportRequestedEvent`) demonstrating zero-coupling between features
9. **CI/CD with ctest + LCOV** — mock-based unit tests, `Coverage.cmake` with lcov/genhtml, a full GitHub Actions matrix workflow, and `ctest -L unit` label strategy
10. **Reference Architecture** — a full ASCII layer diagram and bootstrap sequence timeline
11. **Summary** — concise synthesis of all five patterns

> Structuring large Qt/QML codebases: feature-based module layout, CMake component
> libraries, plugin registries, shared QML design system, and CI/CD pipelines with
> ctest + LCOV coverage.

---

## Table of Contents

1. [Introduction](#1-introduction)
2. [The Problem with Monolithic Qt Applications](#2-the-problem-with-monolithic-qt-applications)
3. [Feature-Based Module Layout](#3-feature-based-module-layout)
4. [CMake Component Libraries](#4-cmake-component-libraries)
5. [Plugin Registries](#5-plugin-registries)
6. [Shared QML Design System](#6-shared-qml-design-system)
7. [Service Locator and Dependency Injection](#7-service-locator-and-dependency-injection)
8. [Inter-Module Communication](#8-inter-module-communication)
9. [CI/CD Pipelines with ctest and LCOV](#9-cicd-pipelines-with-ctest-and-lcov)
10. [Putting It All Together: A Reference Application](#10-putting-it-all-together-a-reference-application)
11. [Summary](#11-summary)

---

## 1. Introduction

Building a small Qt application is straightforward. Building a Qt application that
hundreds of developers can work on simultaneously, that ships to multiple platforms,
and that remains maintainable over years — that is an architectural challenge. Qt
provides an excellent foundation, but the framework itself does not mandate how to
structure large codebases. Poor decisions made early compound into crippling technical
debt: circular dependencies, impossibly long build times, untestable business logic,
and QML files importing everything from everywhere.

This document covers the proven patterns and concrete techniques for architecting
Qt/QML applications at scale:

- **Feature-based module decomposition** — vertical slices instead of horizontal layers
- **CMake component libraries** — enforcing boundaries at the build system level
- **Plugin registries** — runtime extensibility without compile-time coupling
- **Shared QML design system** — consistent UI from a single source of truth
- **CI/CD with ctest + LCOV** — automated quality gates and coverage tracking

The architecture described here is grounded in patterns from real industrial Qt
applications: HMI systems, medical devices, automotive clusters, and enterprise
desktop suites.

---

## 2. The Problem with Monolithic Qt Applications

A typical small Qt project looks like this:

```
MyApp/
├── main.cpp
├── mainwindow.h / mainwindow.cpp
├── database.h / database.cpp
├── networking.h / networking.cpp
├── settings.h / settings.cpp
└── qml/
    ├── main.qml
    ├── Dashboard.qml
    └── Settings.qml
```

This works fine at small scale. As the project grows to tens of thousands of lines,
problems emerge:

```
MONOLITHIC DEPENDENCY GRAPH (the "Big Ball of Mud")
====================================================

  MainWindow ───────────────────────────────────────┐
      │                                             │
      ├──► NetworkManager ──► Database              │
      │         │                 │                 │
      │         └──► Settings ◄───┘                 │
      │                  │                          │
      ├──► Dashboard ─────┤                         │
      │         │         ▼                         │
      │         └──► Reporting ──► NetworkManager   │
      │                                  │          │
      └──────────────────────────────────┘◄─────────┘

  Problem: Everything depends on everything.
  - Circular dependencies cause linker errors
  - A change in Database forces recompilation of ALL modules
  - Unit testing Dashboard requires instantiating NetworkManager
  - Two developers cannot work on the same file simultaneously
```

The solution is to introduce explicit, enforced module boundaries.

---

## 3. Feature-Based Module Layout

### 3.1 Horizontal vs Vertical Decomposition

The traditional approach splits code by *type* (horizontal layers):

```
HORIZONTAL (LAYER-BASED) — AVOID AT SCALE
==========================================

  src/
  ├── models/          ← all data models
  ├── views/           ← all UI files
  ├── controllers/     ← all business logic
  ├── services/        ← all services
  └── utils/           ← everything else

  Problem: Adding the "User Management" feature means touching
  four directories. A merge conflict in models/ blocks everyone.
```

The scalable approach decomposes by *feature* (vertical slices):

```
VERTICAL (FEATURE-BASED) — RECOMMENDED
=======================================

  Each feature owns its full stack: model + view + service

  src/
  ├── app/                    ← application shell only
  ├── features/
  │   ├── dashboard/          ← Dashboard feature (self-contained)
  │   ├── user-management/    ← User Management feature
  │   ├── reporting/          ← Reporting feature
  │   └── settings/           ← Settings feature
  ├── plugins/                ← Runtime extensions
  └── shared/
      ├── core/               ← Stable, low-level abstractions
      ├── design-system/      ← QML component library
      └── testing/            ← Test helpers and fixtures
```

### 3.2 Full Directory Layout

```
EnterpriseApp/
│
├── CMakeLists.txt                    ← Root CMake
├── cmake/
│   ├── EnterpriseAppConfig.cmake     ← Package config
│   ├── Coverage.cmake                ← LCOV helpers
│   └── QtHelpers.cmake               ← Qt-specific macros
│
├── app/                              ← Application shell
│   ├── CMakeLists.txt
│   ├── main.cpp
│   ├── AppController.h/.cpp
│   ├── PluginLoader.h/.cpp
│   └── qml/
│       └── main.qml
│
├── features/
│   ├── dashboard/
│   │   ├── CMakeLists.txt
│   │   ├── include/
│   │   │   └── dashboard/
│   │   │       ├── DashboardController.h
│   │   │       └── IDashboardDataProvider.h   ← Interface
│   │   ├── src/
│   │   │   ├── DashboardController.cpp
│   │   │   └── DefaultDashboardDataProvider.cpp
│   │   ├── qml/
│   │   │   ├── DashboardView.qml
│   │   │   └── widgets/
│   │   └── tests/
│   │       ├── CMakeLists.txt
│   │       └── tst_DashboardController.cpp
│   │
│   ├── user-management/
│   │   ├── CMakeLists.txt
│   │   ├── include/user-management/
│   │   ├── src/
│   │   ├── qml/
│   │   └── tests/
│   │
│   └── reporting/
│       ├── CMakeLists.txt
│       ├── include/reporting/
│       ├── src/
│       ├── qml/
│       └── tests/
│
├── plugins/
│   ├── pdf-exporter/
│   │   ├── CMakeLists.txt
│   │   └── PdfExporterPlugin.cpp
│   └── cloud-sync/
│       ├── CMakeLists.txt
│       └── CloudSyncPlugin.cpp
│
└── shared/
    ├── core/
    │   ├── CMakeLists.txt
    │   ├── include/core/
    │   │   ├── IService.h
    │   │   ├── ServiceLocator.h
    │   │   ├── EventBus.h
    │   │   └── Result.h
    │   └── src/
    ├── design-system/
    │   ├── CMakeLists.txt
    │   ├── include/design-system/
    │   └── qml/
    │       ├── DS/                   ← QML module namespace
    │       ├── components/
    │       └── tokens/
    └── testing/
        ├── CMakeLists.txt
        └── include/testing/
            ├── MockServiceLocator.h
            └── QmlTestHelper.h
```

---

## 4. CMake Component Libraries

CMake is the enforcement mechanism for module boundaries. Each feature is a CMake
`STATIC` or `OBJECT` library with explicit `target_link_libraries` declarations that
act as a dependency manifest. If you try to use a symbol from a module you haven't
declared as a dependency, the build fails — by design.

### 4.1 Root CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.25)
project(EnterpriseApp VERSION 2.0.0 LANGUAGES CXX)

# ── Global C++ standard ──────────────────────────────────────────────────────
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# ── Qt configuration ─────────────────────────────────────────────────────────
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS
    Core Gui Widgets Quick QuickControls2 Qml Sql Network Test)

# ── Global compile options ───────────────────────────────────────────────────
add_compile_options(
    -Wall -Wextra -Wpedantic
    $<$<CONFIG:Debug>:-fsanitize=address,undefined>
)
add_link_options(
    $<$<CONFIG:Debug>:-fsanitize=address,undefined>
)

# ── Custom CMake modules ──────────────────────────────────────────────────────
list(APPEND CMAKE_MODULE_PATH "${CMAKE_SOURCE_DIR}/cmake")
include(Coverage)
include(QtHelpers)

# ── Enable testing ────────────────────────────────────────────────────────────
enable_testing()

# ── Subdirectories (order matters: dependencies first) ────────────────────────
add_subdirectory(shared/core)
add_subdirectory(shared/design-system)
add_subdirectory(shared/testing)
add_subdirectory(features/dashboard)
add_subdirectory(features/user-management)
add_subdirectory(features/reporting)
add_subdirectory(plugins/pdf-exporter)
add_subdirectory(plugins/cloud-sync)
add_subdirectory(app)
```

### 4.2 Shared Core Library

```cmake
# shared/core/CMakeLists.txt

qt_add_library(SharedCore STATIC
    src/ServiceLocator.cpp
    src/EventBus.cpp
    src/Logger.cpp
)

target_include_directories(SharedCore
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        src/
)

target_link_libraries(SharedCore
    PUBLIC
        Qt6::Core
        Qt6::Qml
)

# Alias for use as SharedCore::SharedCore in other targets
add_library(EnterpriseApp::SharedCore ALIAS SharedCore)
```

### 4.3 Feature Library (Dashboard)

```cmake
# features/dashboard/CMakeLists.txt

# ── Library ───────────────────────────────────────────────────────────────────
qt_add_library(FeatureDashboard STATIC
    src/DashboardController.cpp
    src/DefaultDashboardDataProvider.cpp
    src/DashboardModel.cpp
)

target_include_directories(FeatureDashboard
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE
        src/
)

target_link_libraries(FeatureDashboard
    PUBLIC
        EnterpriseApp::SharedCore
        Qt6::Quick
        Qt6::Charts
    PRIVATE
        Qt6::Sql          # implementation detail — not exposed
)

add_library(EnterpriseApp::FeatureDashboard ALIAS FeatureDashboard)

# ── QML Module ────────────────────────────────────────────────────────────────
qt_add_qml_module(FeatureDashboard
    URI "EnterpriseApp.Dashboard"
    VERSION 1.0
    QML_FILES
        qml/DashboardView.qml
        qml/widgets/KpiCard.qml
        qml/widgets/TrendChart.qml
    RESOURCES
        qml/assets/chart-icon.svg
)

# ── Tests ─────────────────────────────────────────────────────────────────────
add_subdirectory(tests)
```

### 4.4 Dependency Graph Enforcement

```
ENFORCED DEPENDENCY GRAPH
==========================

  The CMake ALIAS targets make invalid imports fail at build time.

  [app]
    │
    ├──► [FeatureDashboard]    ──► [SharedCore] ──► Qt6::Core
    ├──► [FeatureUserMgmt]     ──► [SharedCore]
    ├──► [FeatureReporting]    ──► [SharedCore]
    └──► [PluginPdfExporter]   ──► [SharedCore]

  FORBIDDEN (linker error if attempted):
    FeatureDashboard ──✗──► FeatureReporting
    FeatureReporting ──✗──► FeatureUserMgmt

  Features communicate ONLY through SharedCore interfaces.
  This is enforced by CMake — not just convention.
```

### 4.5 Custom Qt CMake Helpers

```cmake
# cmake/QtHelpers.cmake

# Macro: ea_add_feature_library
# Creates a Qt static library + QML module with standard settings.
macro(ea_add_feature_library TARGET_NAME URI VERSION)
    qt_add_library(${TARGET_NAME} STATIC)

    target_link_libraries(${TARGET_NAME}
        PUBLIC EnterpriseApp::SharedCore Qt6::Quick)

    add_library(EnterpriseApp::${TARGET_NAME} ALIAS ${TARGET_NAME})

    qt_add_qml_module(${TARGET_NAME}
        URI ${URI}
        VERSION ${VERSION}
        ${ARGN}  # QML_FILES, RESOURCES, etc. passed through
    )
endmacro()

# Macro: ea_add_feature_test
# Creates a test executable linked to the feature under test.
macro(ea_add_feature_test TARGET_NAME FEATURE_LIB)
    qt_add_executable(${TARGET_NAME} ${ARGN})

    target_link_libraries(${TARGET_NAME}
        PRIVATE
            EnterpriseApp::${FEATURE_LIB}
            EnterpriseApp::SharedTesting
            Qt6::Test
    )

    add_test(NAME ${TARGET_NAME} COMMAND ${TARGET_NAME})
    set_tests_properties(${TARGET_NAME}
        PROPERTIES TIMEOUT 30 LABELS "unit")
endmacro()
```

---

## 5. Plugin Registries

Plugins allow capabilities to be added at runtime without recompiling the core
application. Qt's `QPluginLoader` and `QObject`-based plugin interface system make
this straightforward.

### 5.1 Plugin Interface Definition (in SharedCore)

```cpp
// shared/core/include/core/IExporterPlugin.h
#pragma once
#include <QtPlugin>
#include <QString>
#include <QByteArray>
#include <QVariantMap>

class IExporterPlugin
{
public:
    virtual ~IExporterPlugin() = default;

    // Human-readable plugin name (shown in UI)
    virtual QString name() const = 0;

    // MIME type this plugin exports to
    virtual QString mimeType() const = 0;

    // File extension (without dot)
    virtual QString fileExtension() const = 0;

    // Export data and return raw bytes of the output file.
    // params contains format-specific options (e.g. page size, DPI).
    virtual QByteArray exportData(const QVariantMap &data,
                                   const QVariantMap &params) = 0;

    // Returns true if this plugin can handle the given MIME type.
    virtual bool canExport(const QString &mimeType) const
    { return this->mimeType() == mimeType; }
};

// Qt plugin interface declaration — each plugin DLL must implement this.
Q_DECLARE_INTERFACE(IExporterPlugin, "com.enterprise.IExporterPlugin/1.0")
```

### 5.2 Plugin Registry (in SharedCore)

```cpp
// shared/core/include/core/PluginRegistry.h
#pragma once
#include <QObject>
#include <QMap>
#include <QList>
#include <QString>
#include <memory>
#include "IExporterPlugin.h"

class QPluginLoader;

class PluginRegistry : public QObject
{
    Q_OBJECT
public:
    explicit PluginRegistry(QObject *parent = nullptr);
    ~PluginRegistry() override;

    // Scans a directory for plugin shared libraries and loads them.
    int loadPluginsFromDirectory(const QString &path);

    // Returns the plugin that handles mimeType, or nullptr.
    IExporterPlugin *exporterForMimeType(const QString &mimeType) const;

    // Returns all registered exporter plugins.
    QList<IExporterPlugin *> allExporters() const;

    // Register a plugin instance directly (useful in tests).
    void registerExporter(IExporterPlugin *plugin);

signals:
    void pluginLoaded(const QString &name);
    void pluginLoadFailed(const QString &path, const QString &error);

private:
    QList<QPluginLoader *>    m_loaders;
    QList<IExporterPlugin *>  m_exporters;
};
```

```cpp
// shared/core/src/PluginRegistry.cpp
#include "core/PluginRegistry.h"
#include <QDir>
#include <QPluginLoader>
#include <QDebug>

PluginRegistry::PluginRegistry(QObject *parent)
    : QObject(parent)
{}

PluginRegistry::~PluginRegistry()
{
    for (auto *loader : m_loaders) {
        loader->unload();
        delete loader;
    }
}

int PluginRegistry::loadPluginsFromDirectory(const QString &path)
{
    QDir dir(path);
    if (!dir.exists()) {
        qWarning() << "Plugin directory does not exist:" << path;
        return 0;
    }

    // Platform-correct filter: *.so on Linux, *.dll on Windows, *.dylib on macOS
    const QStringList filters = {
#if defined(Q_OS_WIN)
        "*.dll"
#elif defined(Q_OS_MACOS)
        "*.dylib"
#else
        "*.so"
#endif
    };

    int loaded = 0;
    for (const QString &fileName : dir.entryList(filters, QDir::Files)) {
        const QString filePath = dir.absoluteFilePath(fileName);
        auto *loader = new QPluginLoader(filePath, this);

        QObject *instance = loader->instance();
        if (!instance) {
            emit pluginLoadFailed(filePath, loader->errorString());
            delete loader;
            continue;
        }

        auto *exporter = qobject_cast<IExporterPlugin *>(instance);
        if (exporter) {
            m_exporters.append(exporter);
            m_loaders.append(loader);
            emit pluginLoaded(exporter->name());
            ++loaded;
        } else {
            loader->unload();
            delete loader;
        }
    }
    return loaded;
}

IExporterPlugin *PluginRegistry::exporterForMimeType(const QString &mimeType) const
{
    for (auto *p : m_exporters) {
        if (p->canExport(mimeType))
            return p;
    }
    return nullptr;
}

QList<IExporterPlugin *> PluginRegistry::allExporters() const
{
    return m_exporters;
}

void PluginRegistry::registerExporter(IExporterPlugin *plugin)
{
    m_exporters.append(plugin);
}
```

### 5.3 Implementing a Plugin (PDF Exporter)

```cpp
// plugins/pdf-exporter/PdfExporterPlugin.h
#pragma once
#include <QObject>
#include <core/IExporterPlugin.h>

class PdfExporterPlugin : public QObject, public IExporterPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.enterprise.IExporterPlugin/1.0"
                      FILE "pdf-exporter.json")
    Q_INTERFACES(IExporterPlugin)

public:
    explicit PdfExporterPlugin(QObject *parent = nullptr);

    QString   name()          const override { return QStringLiteral("PDF Exporter"); }
    QString   mimeType()      const override { return QStringLiteral("application/pdf"); }
    QString   fileExtension() const override { return QStringLiteral("pdf"); }
    QByteArray exportData(const QVariantMap &data,
                          const QVariantMap &params) override;
};
```

```cpp
// plugins/pdf-exporter/PdfExporterPlugin.cpp
#include "PdfExporterPlugin.h"
#include <QPdfWriter>
#include <QPainter>
#include <QBuffer>
#include <QPageSize>

PdfExporterPlugin::PdfExporterPlugin(QObject *parent)
    : QObject(parent)
{}

QByteArray PdfExporterPlugin::exportData(const QVariantMap &data,
                                          const QVariantMap &params)
{
    QByteArray buffer;
    QBuffer    device(&buffer);
    device.open(QIODevice::WriteOnly);

    QPdfWriter writer(&device);
    writer.setTitle(data.value("title").toString());
    writer.setPageSize(QPageSize::A4);
    writer.setResolution(params.value("dpi", 96).toInt());

    QPainter painter(&writer);

    // Render data rows as a simple table
    const auto rows = data.value("rows").toList();
    int y = 100;
    for (const auto &row : rows) {
        painter.drawText(100, y, row.toString());
        y += painter.fontMetrics().height() + 4;
        if (y > writer.height() - 100) {
            writer.newPage();
            y = 100;
        }
    }

    painter.end();
    return buffer;
}
```

```json
// plugins/pdf-exporter/pdf-exporter.json
{
    "Keys": ["application/pdf"]
}
```

### 5.4 Plugin Loading at Application Start

```cpp
// app/src/AppController.cpp (excerpt)
#include "AppController.h"
#include <core/PluginRegistry.h>
#include <QCoreApplication>
#include <QDir>

void AppController::initialize()
{
    auto *registry = ServiceLocator::instance().get<PluginRegistry>();

    // Standard plugin directory: next to the executable
    const QString pluginPath =
        QDir(QCoreApplication::applicationDirPath()).filePath("plugins");

    const int count = registry->loadPluginsFromDirectory(pluginPath);
    qInfo() << "Loaded" << count << "plugins from" << pluginPath;

    connect(registry, &PluginRegistry::pluginLoadFailed,
            this, [](const QString &path, const QString &err) {
                qWarning() << "Plugin failed:" << path << "-" << err;
            });
}
```

---

## 6. Shared QML Design System

A design system is a library of pre-built, styled QML components and design tokens
(colours, fonts, spacing values) that all features consume. It ensures visual
consistency and means UI changes to a button style propagate everywhere instantly.

### 6.1 Design Token Architecture

```
DESIGN SYSTEM LAYER STRUCTURE
==============================

  ┌──────────────────────────────────────────────┐
  │         Feature QML (DashboardView.qml)      │
  │  import EnterpriseApp.Dashboard 1.0          │
  │  import DS.Components 1.0     ← design sys   │
  └──────────────────┬───────────────────────────┘
                     │ uses
  ┌──────────────────▼───────────────────────────┐
  │         DS.Components (Button, Card, …)      │
  │  import DS.Tokens 1.0         ← tokens       │
  └──────────────────┬───────────────────────────┘
                     │ uses
  ┌──────────────────▼───────────────────────────┐
  │  DS.Tokens (DSTokens singleton)              │
  │  Colors: primary, surface, onPrimary …       │
  │  Typography: bodyMedium, headlineLarge …     │
  │  Spacing: xs=4, sm=8, md=16, lg=24, xl=40    │
  └──────────────────────────────────────────────┘
```

### 6.2 Design Token Singleton (QML)

```qml
// shared/design-system/qml/DS/Tokens/DSTokens.qml
pragma Singleton
import QtQuick 2.15

QtObject {
    id: root

    // ── Colour Palette ──────────────────────────────────────────────────────
    readonly property color primary:        "#1976D2"
    readonly property color primaryVariant: "#1565C0"
    readonly property color secondary:      "#26A69A"
    readonly property color background:     "#FAFAFA"
    readonly property color surface:        "#FFFFFF"
    readonly property color error:          "#B00020"

    readonly property color onPrimary:      "#FFFFFF"
    readonly property color onBackground:   "#212121"
    readonly property color onSurface:      "#212121"
    readonly property color onError:        "#FFFFFF"

    // ── Spacing ──────────────────────────────────────────────────────────────
    readonly property int spacingXs:  4
    readonly property int spacingSm:  8
    readonly property int spacingMd: 16
    readonly property int spacingLg: 24
    readonly property int spacingXl: 40

    // ── Elevation (dp) ───────────────────────────────────────────────────────
    readonly property int elevation1:  1
    readonly property int elevation2:  2
    readonly property int elevation4:  4
    readonly property int elevation8:  8
    readonly property int elevation16: 16

    // ── Typography ───────────────────────────────────────────────────────────
    readonly property font headlineLarge:  Qt.font({ family: "Inter", pixelSize: 32, weight: Font.Bold })
    readonly property font headlineMedium: Qt.font({ family: "Inter", pixelSize: 28, weight: Font.Medium })
    readonly property font titleLarge:     Qt.font({ family: "Inter", pixelSize: 22, weight: Font.Medium })
    readonly property font bodyLarge:      Qt.font({ family: "Inter", pixelSize: 16 })
    readonly property font bodyMedium:     Qt.font({ family: "Inter", pixelSize: 14 })
    readonly property font labelSmall:     Qt.font({ family: "Inter", pixelSize: 11, weight: Font.Medium })

    // ── Border Radius ────────────────────────────────────────────────────────
    readonly property int radiusSm:  4
    readonly property int radiusMd:  8
    readonly property int radiusLg: 12
    readonly property int radiusFull: 9999
}
```

### 6.3 Base Button Component

```qml
// shared/design-system/qml/DS/Components/DSButton.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import DS.Tokens 1.0

Button {
    id: root

    // ── Public API ───────────────────────────────────────────────────────────
    enum Variant { Primary, Secondary, Outlined, Text }
    property int variant: DSButton.Variant.Primary
    property bool loading: false

    // ── Geometry ─────────────────────────────────────────────────────────────
    implicitHeight: 40
    implicitWidth:  Math.max(contentItem.implicitWidth + DSTokens.spacingLg * 2, 88)
    horizontalPadding: DSTokens.spacingLg

    // ── Background ────────────────────────────────────────────────────────────
    background: Rectangle {
        radius: DSTokens.radiusFull
        color: {
            if (!root.enabled)         return Qt.rgba(0, 0, 0, 0.12)
            if (root.pressed)          return pressedColor()
            if (root.hovered)          return hoveredColor()
            return baseColor()
        }

        Behavior on color { ColorAnimation { duration: 120 } }

        border.width: root.variant === DSButton.Variant.Outlined ? 1 : 0
        border.color: root.enabled ? DSTokens.primary : Qt.rgba(0, 0, 0, 0.12)
    }

    // ── Label ─────────────────────────────────────────────────────────────────
    contentItem: Item {
        implicitWidth: label.implicitWidth + (root.loading ? 24 : 0)

        Text {
            id: label
            anchors.centerIn: parent
            text: root.text
            font: DSTokens.labelSmall
            color: labelColor()
            visible: !root.loading
        }

        // Indeterminate spinner (shown during loading)
        BusyIndicator {
            anchors.centerIn: parent
            visible: root.loading
            running: root.loading
            width: 20; height: 20
        }
    }

    // ── Private helpers ───────────────────────────────────────────────────────
    function baseColor(): color {
        switch (root.variant) {
        case DSButton.Variant.Primary:  return DSTokens.primary
        case DSButton.Variant.Secondary:return DSTokens.secondary
        default:                        return "transparent"
        }
    }
    function hoveredColor(): color {
        return Qt.lighter(baseColor(), 1.08)
    }
    function pressedColor(): color {
        return Qt.darker(baseColor(), 1.12)
    }
    function labelColor(): color {
        if (!root.enabled) return Qt.rgba(0,0,0,0.38)
        switch (root.variant) {
        case DSButton.Variant.Primary:
        case DSButton.Variant.Secondary: return DSTokens.onPrimary
        default:                         return DSTokens.primary
        }
    }
}
```

### 6.4 Design System CMake Setup

```cmake
# shared/design-system/CMakeLists.txt

qt_add_library(SharedDesignSystem STATIC
    src/DesignSystemPlugin.cpp    # registers QML singleton
)

qt_add_qml_module(SharedDesignSystem
    URI "DS.Tokens"
    VERSION 1.0
    QML_FILES
        qml/DS/Tokens/DSTokens.qml
    RESOURCES
        fonts/Inter-Regular.ttf
        fonts/Inter-Medium.ttf
        fonts/Inter-Bold.ttf
)

# Second QML module shares the same C++ library
qt_add_qml_module(DSComponents
    URI "DS.Components"
    VERSION 1.0
    QML_FILES
        qml/DS/Components/DSButton.qml
        qml/DS/Components/DSCard.qml
        qml/DS/Components/DSTextField.qml
        qml/DS/Components/DSDialog.qml
        qml/DS/Components/DSChip.qml
        qml/DS/Components/DSSnackbar.qml
    DEPENDENCIES
        SharedDesignSystem
)

target_link_libraries(SharedDesignSystem
    PUBLIC Qt6::Quick Qt6::QuickControls2)

add_library(EnterpriseApp::SharedDesignSystem ALIAS SharedDesignSystem)
```

---

## 7. Service Locator and Dependency Injection

Features should not construct their own dependencies. A Service Locator (or DI
container) decouples the creation of services from their use, making unit testing
trivial: just register a mock.

### 7.1 Service Locator Implementation

```cpp
// shared/core/include/core/ServiceLocator.h
#pragma once
#include <QObject>
#include <typeindex>
#include <unordered_map>
#include <memory>
#include <stdexcept>

class ServiceLocator
{
public:
    static ServiceLocator &instance()
    {
        static ServiceLocator s_instance;
        return s_instance;
    }

    // Register a service instance (takes ownership).
    template<typename Interface, typename Impl>
    void registerService(std::unique_ptr<Impl> impl)
    {
        static_assert(std::is_base_of_v<Interface, Impl>,
                      "Impl must derive from Interface");
        m_services[std::type_index(typeid(Interface))] =
            std::move(impl);
    }

    // Register a raw pointer (does NOT take ownership — for singletons).
    template<typename Interface>
    void registerService(Interface *raw)
    {
        m_rawServices[std::type_index(typeid(Interface))] = raw;
    }

    // Retrieve a service. Throws if not registered.
    template<typename Interface>
    Interface *get() const
    {
        const auto key = std::type_index(typeid(Interface));

        if (auto it = m_rawServices.find(key); it != m_rawServices.end())
            return static_cast<Interface *>(it->second);

        if (auto it = m_services.find(key); it != m_services.end())
            return static_cast<Interface *>(it->second.get());

        throw std::runtime_error(
            std::string("Service not registered: ") + typeid(Interface).name());
    }

    // Clear all registrations (use in test teardown).
    void reset() { m_services.clear(); m_rawServices.clear(); }

private:
    ServiceLocator() = default;

    std::unordered_map<std::type_index, std::unique_ptr<void, void(*)(void*)>>
        m_services;          // owned services

    // For owned services we need a type-erased deleter:
    using OwnedMap = std::unordered_map<
        std::type_index,
        std::shared_ptr<void>
    >;
    OwnedMap m_owned;

    std::unordered_map<std::type_index, void *> m_rawServices;  // non-owned
};
```

A cleaner, production-ready version using `std::shared_ptr`:

```cpp
// Production-grade ServiceLocator (simplified)
class ServiceLocator
{
public:
    static ServiceLocator &instance()
    {
        static ServiceLocator inst;
        return inst;
    }

    template<typename T>
    void bind(std::shared_ptr<T> service)
    {
        m_registry[std::type_index(typeid(T))] = service;
    }

    template<typename T>
    std::shared_ptr<T> resolve() const
    {
        auto it = m_registry.find(std::type_index(typeid(T)));
        if (it == m_registry.end())
            throw std::runtime_error("Not registered");
        return std::static_pointer_cast<T>(it->second);
    }

    void reset() { m_registry.clear(); }

private:
    std::unordered_map<std::type_index, std::shared_ptr<void>> m_registry;
};
```

### 7.2 Registering Services in main.cpp

```cpp
// app/main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <core/ServiceLocator.h>
#include <core/PluginRegistry.h>
#include <dashboard/DashboardController.h>
#include "AppController.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    app.setApplicationName("EnterpriseApp");
    app.setApplicationVersion("2.0.0");
    app.setOrganizationName("Acme Corp");

    auto &sl = ServiceLocator::instance();

    // ── Register infrastructure services ─────────────────────────────────────
    auto pluginRegistry = std::make_shared<PluginRegistry>();
    sl.bind<PluginRegistry>(pluginRegistry);

    // ── Register feature controllers ─────────────────────────────────────────
    auto dashboardCtrl = std::make_shared<DashboardController>();
    sl.bind<DashboardController>(dashboardCtrl);

    // ── Expose controllers to QML ─────────────────────────────────────────────
    QQmlApplicationEngine engine;
    engine.setInitialProperties({
        {"dashboardController", QVariant::fromValue(dashboardCtrl.get())}
    });

    // ── Application-level initialization ─────────────────────────────────────
    AppController appCtrl;
    appCtrl.initialize();

    engine.load(QUrl(QStringLiteral("qrc:/app/qml/main.qml")));
    if (engine.rootObjects().isEmpty())
        return EXIT_FAILURE;

    return QGuiApplication::exec();
}
```

---

## 8. Inter-Module Communication

Since features cannot depend on each other directly, they communicate through two
mechanisms: a typed **EventBus** for fire-and-forget notifications, and **shared
service interfaces** for synchronous collaboration.

### 8.1 Typed EventBus

```cpp
// shared/core/include/core/EventBus.h
#pragma once
#include <QObject>
#include <functional>
#include <unordered_map>
#include <typeindex>
#include <vector>

// Base event — all events must derive from this.
struct AppEvent {
    virtual ~AppEvent() = default;
};

// ── Concrete event types (in shared/core or per-feature headers) ───────────
struct UserLoggedInEvent : AppEvent {
    QString userId;
    QString displayName;
};

struct ReportRequestedEvent : AppEvent {
    QString reportType;   // e.g. "monthly-sales"
    QVariantMap filters;
};

struct ExportCompletedEvent : AppEvent {
    bool    success;
    QString filePath;
    QString errorMessage;
};

// ── EventBus ───────────────────────────────────────────────────────────────
class EventBus : public QObject
{
    Q_OBJECT
public:
    using HandlerId = int;

    static EventBus &instance()
    {
        static EventBus bus;
        return bus;
    }

    // Subscribe to events of type T.
    // Returns a handler ID that can be used to unsubscribe.
    template<typename T>
    HandlerId subscribe(std::function<void(const T &)> handler)
    {
        static_assert(std::is_base_of_v<AppEvent, T>,
                      "T must derive from AppEvent");
        const int id = ++m_nextId;
        m_handlers[std::type_index(typeid(T))].push_back({
            id,
            [handler](const AppEvent &e) {
                handler(static_cast<const T &>(e));
            }
        });
        return id;
    }

    // Unsubscribe by handler ID.
    void unsubscribe(HandlerId id)
    {
        for (auto &[key, vec] : m_handlers) {
            vec.erase(
                std::remove_if(vec.begin(), vec.end(),
                    [id](const auto &h){ return h.id == id; }),
                vec.end()
            );
        }
    }

    // Publish an event to all subscribers.
    template<typename T>
    void publish(const T &event)
    {
        auto it = m_handlers.find(std::type_index(typeid(T)));
        if (it == m_handlers.end()) return;
        for (auto &h : it->second)
            h.fn(event);
    }

private:
    struct HandlerEntry {
        int id;
        std::function<void(const AppEvent &)> fn;
    };

    std::unordered_map<std::type_index, std::vector<HandlerEntry>> m_handlers;
    int m_nextId{0};
};
```

### 8.2 Using the EventBus in a Feature

```cpp
// features/user-management/src/UserManagementController.cpp
#include "user-management/UserManagementController.h"
#include <core/EventBus.h>
#include <QDebug>

UserManagementController::UserManagementController(QObject *parent)
    : QObject(parent)
{
    // The Dashboard subscribes to login events published by UserManagement.
    // Neither module knows about the other directly.
}

void UserManagementController::loginUser(const QString &username,
                                          const QString &password)
{
    // ... authenticate ...
    const bool ok = authenticate(username, password);
    if (ok) {
        UserLoggedInEvent ev;
        ev.userId      = fetchUserId(username);
        ev.displayName = fetchDisplayName(username);
        EventBus::instance().publish(ev);
    }
}
```

```cpp
// features/dashboard/src/DashboardController.cpp
#include "dashboard/DashboardController.h"
#include <core/EventBus.h>

DashboardController::DashboardController(QObject *parent)
    : QObject(parent)
{
    // Subscribe to login events — no dependency on UserManagementController
    m_loginHandlerId = EventBus::instance().subscribe<UserLoggedInEvent>(
        [this](const UserLoggedInEvent &ev) {
            onUserLoggedIn(ev.userId, ev.displayName);
        }
    );
}

DashboardController::~DashboardController()
{
    EventBus::instance().unsubscribe(m_loginHandlerId);
}

void DashboardController::onUserLoggedIn(const QString &userId,
                                          const QString &displayName)
{
    m_currentUserId = userId;
    emit welcomeMessageChanged(tr("Welcome, %1").arg(displayName));
    refreshDashboardData();
}
```

---

## 9. CI/CD Pipelines with ctest and LCOV

### 9.1 Writing Testable Feature Code

Good architecture makes testing easy. Each feature's controller is a plain C++ class
that takes interfaces, not concrete classes:

```cpp
// features/dashboard/include/dashboard/IDashboardDataProvider.h
#pragma once
#include <QList>
#include <QVariantMap>
#include <functional>

class IDashboardDataProvider
{
public:
    virtual ~IDashboardDataProvider() = default;

    // Asynchronous: calls callback with results on completion.
    virtual void fetchKpis(
        std::function<void(const QList<QVariantMap> &)> callback) = 0;

    virtual void fetchTrendData(
        const QString &metric,
        int            periodDays,
        std::function<void(const QList<double> &)> callback) = 0;
};
```

```cpp
// features/dashboard/src/DashboardController.h
#pragma once
#include <QObject>
#include <memory>
#include "IDashboardDataProvider.h"

class DashboardController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList kpis READ kpis NOTIFY kpisChanged)
    Q_PROPERTY(bool loading READ isLoading NOTIFY loadingChanged)

public:
    explicit DashboardController(
        std::shared_ptr<IDashboardDataProvider> provider,
        QObject *parent = nullptr);

    QVariantList kpis()    const { return m_kpis; }
    bool         isLoading() const { return m_loading; }

public slots:
    void refresh();

signals:
    void kpisChanged();
    void loadingChanged();
    void welcomeMessageChanged(const QString &msg);

private:
    void onUserLoggedIn(const QString &userId, const QString &displayName);
    void refreshDashboardData();

    std::shared_ptr<IDashboardDataProvider> m_provider;
    QVariantList m_kpis;
    bool         m_loading{false};
    int          m_loginHandlerId{-1};
    QString      m_currentUserId;
};
```

### 9.2 Unit Test with a Mock Provider

```cpp
// features/dashboard/tests/tst_DashboardController.cpp
#include <QtTest/QtTest>
#include <dashboard/DashboardController.h>
#include <dashboard/IDashboardDataProvider.h>
#include <core/EventBus.h>

// ── Mock implementation ───────────────────────────────────────────────────────
class MockDashboardDataProvider : public IDashboardDataProvider
{
public:
    // Preset data for the mock
    QList<QVariantMap> kpisToReturn;
    bool               shouldFail{false};

    void fetchKpis(std::function<void(const QList<QVariantMap> &)> cb) override
    {
        if (!shouldFail)
            cb(kpisToReturn);
        // If shouldFail, callback is never called (simulates timeout)
    }

    void fetchTrendData(const QString &, int,
                        std::function<void(const QList<double> &)> cb) override
    {
        cb({1.0, 2.0, 3.5, 4.1});
    }
};

// ── Test class ────────────────────────────────────────────────────────────────
class TestDashboardController : public QObject
{
    Q_OBJECT

private slots:
    void initTestCase()
    {
        EventBus::instance().reset();  // clean slate for each test run
    }

    void cleanup()
    {
        EventBus::instance().reset();
    }

    // ── Test: initial state ──────────────────────────────────────────────────
    void test_initialState()
    {
        auto provider = std::make_shared<MockDashboardDataProvider>();
        DashboardController ctrl(provider);

        QVERIFY(ctrl.kpis().isEmpty());
        QVERIFY(!ctrl.isLoading());
    }

    // ── Test: refresh populates KPIs ─────────────────────────────────────────
    void test_refreshPopulatesKpis()
    {
        auto provider = std::make_shared<MockDashboardDataProvider>();
        provider->kpisToReturn = {
            {{"label", "Revenue"},  {"value", 42000.0}},
            {{"label", "Users"},    {"value", 1337}}
        };

        DashboardController ctrl(provider);

        QSignalSpy kpisSpy(&ctrl, &DashboardController::kpisChanged);
        ctrl.refresh();

        // Mock is synchronous, so no event loop needed
        QCOMPARE(kpisSpy.count(), 1);
        QCOMPARE(ctrl.kpis().count(), 2);
        QCOMPARE(ctrl.kpis().at(0).toMap()["label"].toString(),
                 QStringLiteral("Revenue"));
    }

    // ── Test: event bus login triggers data refresh ───────────────────────────
    void test_loginEventTriggersRefresh()
    {
        auto provider = std::make_shared<MockDashboardDataProvider>();
        provider->kpisToReturn = {{{"label", "KPI1"}, {"value", 99}}};

        DashboardController ctrl(provider);
        QSignalSpy spy(&ctrl, &DashboardController::kpisChanged);

        // Simulate a login from UserManagement (no direct dependency!)
        UserLoggedInEvent ev;
        ev.userId      = "user-42";
        ev.displayName = "Alice";
        EventBus::instance().publish(ev);

        QVERIFY(spy.count() >= 1);
    }

    // ── Test: welcome message emitted on login ────────────────────────────────
    void test_welcomeMessageOnLogin()
    {
        auto provider = std::make_shared<MockDashboardDataProvider>();
        DashboardController ctrl(provider);

        QSignalSpy spy(&ctrl, &DashboardController::welcomeMessageChanged);

        UserLoggedInEvent ev;
        ev.userId      = "user-1";
        ev.displayName = "Bob";
        EventBus::instance().publish(ev);

        QCOMPARE(spy.count(), 1);
        QVERIFY(spy.at(0).at(0).toString().contains("Bob"));
    }

    // ── Test: loading state transitions ──────────────────────────────────────
    void test_loadingStateTransitions()
    {
        auto provider = std::make_shared<MockDashboardDataProvider>();
        DashboardController ctrl(provider);

        // With synchronous mock, loading should be false immediately after
        QSignalSpy spy(&ctrl, &DashboardController::loadingChanged);
        ctrl.refresh();

        // loadingChanged emitted at least twice: true then false
        QVERIFY(spy.count() >= 2);
        QVERIFY(!ctrl.isLoading());  // settled to false
    }
};

QTEST_MAIN(TestDashboardController)
#include "tst_DashboardController.moc"
```

### 9.3 Test CMakeLists.txt

```cmake
# features/dashboard/tests/CMakeLists.txt

ea_add_feature_test(tst_DashboardController
    FeatureDashboard          # library under test
    tst_DashboardController.cpp
)

ea_add_feature_test(tst_DashboardModel
    FeatureDashboard
    tst_DashboardModel.cpp
)
```

### 9.4 Coverage Setup (cmake/Coverage.cmake)

```cmake
# cmake/Coverage.cmake
# Requires: lcov, genhtml, gcov

option(ENABLE_COVERAGE "Enable gcov/LCOV coverage reporting" OFF)

function(target_enable_coverage TARGET)
    if (NOT ENABLE_COVERAGE)
        return()
    endif()

    target_compile_options(${TARGET} PRIVATE
        --coverage -fprofile-arcs -ftest-coverage -O0 -g)
    target_link_options(${TARGET} PRIVATE --coverage)
endfunction()

# Add a custom target that:
#  1. Zeroes all counters
#  2. Runs ctest
#  3. Captures coverage with lcov
#  4. Generates HTML report with genhtml
add_custom_target(coverage
    COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
    COMMAND lcov
        --capture
        --directory ${CMAKE_BINARY_DIR}
        --output-file coverage.info
        --rc branch_coverage=1
    COMMAND lcov
        --remove coverage.info
            "${CMAKE_SOURCE_DIR}/build/*"
            "*/moc_*"
            "*/qrc_*"
            "/usr/*"
            "*/tests/*"
        --output-file coverage_filtered.info
    COMMAND genhtml coverage_filtered.info
        --output-directory ${CMAKE_BINARY_DIR}/coverage_html
        --branch-coverage
        --legend
        --title "${PROJECT_NAME} Coverage"
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    COMMENT "Running tests and generating LCOV coverage report..."
)
```

### 9.5 CI/CD Pipeline (GitHub Actions)

```yaml
# .github/workflows/ci.yml
name: CI

on:
  push:
    branches: [main, develop]
  pull_request:
    branches: [main]

jobs:
  build-and-test:
    runs-on: ubuntu-24.04

    strategy:
      matrix:
        build_type: [Debug, Release]
        qt_version:  ["6.6.0", "6.7.0"]

    steps:
      - name: Checkout
        uses: actions/checkout@v4
        with:
          submodules: recursive

      # ── Qt installation ────────────────────────────────────────────────────
      - name: Install Qt ${{ matrix.qt_version }}
        uses: jurplel/install-qt-action@v3
        with:
          version: ${{ matrix.qt_version }}
          host:    linux
          target:  desktop
          arch:    gcc_64
          modules: qtcharts qtquick3d

      # ── System dependencies ────────────────────────────────────────────────
      - name: Install system tools
        run: |
          sudo apt-get update -q
          sudo apt-get install -y lcov gcov ninja-build

      # ── Configure ─────────────────────────────────────────────────────────
      - name: Configure CMake
        run: |
          cmake -B build -G Ninja \
            -DCMAKE_BUILD_TYPE=${{ matrix.build_type }} \
            -DENABLE_COVERAGE=${{ matrix.build_type == 'Debug' && 'ON' || 'OFF' }} \
            -DCMAKE_C_COMPILER=gcc-13 \
            -DCMAKE_CXX_COMPILER=g++-13

      # ── Build ──────────────────────────────────────────────────────────────
      - name: Build
        run: cmake --build build --parallel $(nproc)

      # ── Test ───────────────────────────────────────────────────────────────
      - name: Run Tests
        working-directory: build
        run: |
          ctest --output-on-failure \
                --timeout 60 \
                --parallel $(nproc) \
                -L unit

      # ── Coverage ───────────────────────────────────────────────────────────
      - name: Generate Coverage Report
        if: matrix.build_type == 'Debug'
        working-directory: build
        run: cmake --build . --target coverage

      - name: Upload Coverage to Codecov
        if: matrix.build_type == 'Debug'
        uses: codecov/codecov-action@v4
        with:
          files: build/coverage_filtered.info
          token: ${{ secrets.CODECOV_TOKEN }}
          fail_ci_if_error: true

      # ── Artifact upload ────────────────────────────────────────────────────
      - name: Upload HTML Coverage Report
        if: matrix.build_type == 'Debug'
        uses: actions/upload-artifact@v4
        with:
          name: coverage-report-qt${{ matrix.qt_version }}
          path: build/coverage_html/
          retention-days: 14

  static-analysis:
    runs-on: ubuntu-24.04
    steps:
      - uses: actions/checkout@v4

      - name: Run clang-tidy
        uses: cpp-linter/cpp-linter-action@v2
        with:
          style:        'file'
          tidy-checks:  'modernize-*,readability-*,performance-*,bugprone-*'
          lines-changed-only: true
```

### 9.6 Coverage Flow Visualization

```
CI/CD PIPELINE FLOW
====================

  Developer pushes a branch
          │
          ▼
  ┌──────────────────┐
  │  GitHub Actions  │
  │  Triggered       │
  └────────┬─────────┘
           │
     ┌─────┴──────┐
     │            │
     ▼            ▼
  [Debug]      [Release]
     │            │
     ▼            ▼
  cmake        cmake
  configure    configure
     │            │
     ▼            ▼
  ninja        ninja
  build        build
     │            │
     ▼            ▼
  ctest        ctest
  (unit +      (unit +
  integration) integration)
     │            │
     ▼            └──► Merge if green ✓
  lcov
  capture
     │
     ▼
  genhtml
     │
     ▼
  HTML report
  + Codecov
  upload
     │
     ▼
  Coverage gate
  (fail if < 80%)
```

### 9.7 CTest Labels and Test Organisation

```cmake
# Tagging tests with labels for selective execution

# Run only unit tests:
#   ctest -L unit
# Run only integration tests:
#   ctest -L integration
# Run specific feature's tests:
#   ctest -L dashboard

set_tests_properties(tst_DashboardController PROPERTIES
    LABELS "unit;dashboard"
    TIMEOUT 10
)

set_tests_properties(tst_DashboardIntegration PROPERTIES
    LABELS "integration;dashboard"
    TIMEOUT 60
    ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
)
```

---

## 10. Putting It All Together: A Reference Application

### 10.1 The Full Architecture Picture

```
ENTERPRISE QT APPLICATION — FULL ARCHITECTURE
===============================================

  ┌──────────────────────────────────────────────────────────────────────┐
  │                        APPLICATION SHELL (app/)                      │
  │  main.cpp  ──►  AppController  ──►  QQmlApplicationEngine            │
  │                      │                        │                      │
  │                      │ bootstraps              │ loads               │
  │                      ▼                        ▼                      │
  │              ServiceLocator             main.qml                     │
  └──────────────────────┬───────────────────────────────────────────────┘
                         │ registers / resolves
         ┌───────────────┼──────────────────────────────┐
         │               │                              │
         ▼               ▼                              ▼
  ┌─────────────┐ ┌──────────────────┐        ┌──────────────────┐
  │  Feature:   │ │  Feature:        │        │  Feature:        │
  │  Dashboard  │ │  User Management │        │  Reporting       │
  │             │ │                  │        │                  │
  │ Controller  │ │  Controller      │        │  Controller      │
  │ Model       │ │  Model           │        │  Model           │
  │ QML Views   │ │  QML Views       │        │  QML Views       │
  └──────┬──────┘ └────────┬─────────┘        └────────┬─────────┘
         │                 │                           │
         └─────────────────┼───────────────────────────┘
                           │ all communicate via
                           ▼
                  ┌─────────────────┐
                  │   SHARED CORE   │
                  │  EventBus       │
                  │  ServiceLocator │
                  │  IService       │
                  │  Result<T,E>    │
                  └────────┬────────┘
                           │
          ┌────────────────┼────────────────┐
          ▼                ▼                ▼
  ┌──────────────┐ ┌──────────────┐ ┌──────────────────┐
  │  PLUGIN:     │ │  PLUGIN:     │ │  DS (Design Sys) │
  │  PdfExporter │ │  CloudSync   │ │  DS.Tokens       │
  │  (IExporter) │ │  (ISync)     │ │  DS.Components   │
  └──────────────┘ └──────────────┘ └──────────────────┘

  DEPENDENCY DIRECTION (only goes DOWN or SIDEWAYS to shared/):
  Feature ──► SharedCore          ✓
  Feature ──► DS.Components       ✓
  Feature ──► Feature             ✗  (forbidden)
  Plugin  ──► SharedCore          ✓
  Plugin  ──► Feature             ✗  (forbidden)
```

### 10.2 Application Bootstrap Sequence

```
BOOTSTRAP SEQUENCE (main.cpp → first QML frame)
================================================

  main()
    │
    ├─1─► QGuiApplication created
    │
    ├─2─► ServiceLocator::instance()
    │       ├── bind<PluginRegistry>(...)
    │       ├── bind<DashboardController>(...)
    │       ├── bind<UserManagementController>(...)
    │       └── bind<ReportingController>(...)
    │
    ├─3─► AppController::initialize()
    │       ├── PluginRegistry::loadPluginsFromDirectory("plugins/")
    │       │       ├── PdfExporterPlugin loaded   ✓
    │       │       └── CloudSyncPlugin loaded     ✓
    │       └── EventBus subscribers connected
    │
    ├─4─► QQmlApplicationEngine created
    │       ├── Import paths set
    │       │     ├── "qrc:/DS"        → design system
    │       │     ├── "qrc:/Dashboard" → dashboard QML
    │       │     └── "qrc:/UserMgmt"  → user-mgmt QML
    │       └── setInitialProperties(controllers)
    │
    ├─5─► engine.load("qrc:/app/qml/main.qml")
    │       └── QML engine initializes root item
    │
    └─6─► QGuiApplication::exec()   ← event loop starts
```

### 10.3 Result Type for Error Handling

```cpp
// shared/core/include/core/Result.h
// A minimal Result<T, E> monad to avoid exceptions across module boundaries.
#pragma once
#include <variant>
#include <functional>

template<typename T, typename E = QString>
class Result
{
public:
    static Result ok(T value)    { return Result(std::in_place_index<0>, std::move(value)); }
    static Result err(E error)   { return Result(std::in_place_index<1>, std::move(error)); }

    bool isOk()  const { return m_data.index() == 0; }
    bool isErr() const { return m_data.index() == 1; }

    const T &value() const { return std::get<0>(m_data); }
    const E &error() const { return std::get<1>(m_data); }

    // Monadic map: apply f to the value if Ok, propagate error otherwise.
    template<typename F>
    auto map(F &&f) const -> Result<std::invoke_result_t<F, T>, E>
    {
        if (isOk())
            return Result<std::invoke_result_t<F, T>, E>::ok(f(value()));
        return Result<std::invoke_result_t<F, T>, E>::err(error());
    }

    // Monadic and_then (flatMap): chain operations that return Result.
    template<typename F>
    auto and_then(F &&f) const -> std::invoke_result_t<F, T>
    {
        if (isOk()) return f(value());
        return std::invoke_result_t<F, T>::err(error());
    }

private:
    template<std::size_t I, typename V>
    Result(std::in_place_index_t<I> tag, V &&v) : m_data(tag, std::forward<V>(v)) {}

    std::variant<T, E> m_data;
};

// Usage example:
//   Result<QList<KpiData>, QString> loadKpis() { ... }
//
//   auto result = loadKpis()
//       .map([](const auto &list) { return list.size(); })  // Result<int, QString>
//       .and_then([](int count) -> Result<QString, QString> {
//           if (count > 0) return Result<QString, QString>::ok("OK");
//           return Result<QString, QString>::err("No KPIs found");
//       });
```

---

## 11. Summary

Building a Qt/QML application that scales to large teams and long lifetimes requires
deliberate architectural choices enforced at every layer of the toolchain:

**Feature-Based Module Layout** organises code into vertical slices — each feature
owns its model, view, and controller. Features are cohesive internally and decoupled
from each other. The directory structure is self-documenting: a new developer can
identify every capability by browsing the `features/` directory.

**CMake Component Libraries** turn architectural intent into compile-time law. Each
feature is a named CMake target with a declared, minimal dependency set. Attempting
to link a feature against another feature causes a build error, not a code-review
comment. The `add_library(EnterpriseApp::FeatureDashboard ALIAS ...)` pattern provides
namespaced targets that scale cleanly to hundreds of modules.

**Plugin Registries** extend the application without modifying it. New export formats,
data sources, or UI panels ship as independent shared libraries and are discovered at
runtime via `QPluginLoader`. The `IExporterPlugin` interface in SharedCore is the only
contract; neither the application nor the plugin needs to know about the other's
internals.

**Shared QML Design System** ensures all 200+ QML files in a large codebase share the
same colours, typography, and spacing. Design tokens in `DSTokens.qml` act as a
single source of truth: changing `DSTokens.primary` propagates to every button, card,
and header instantly. Component library items like `DSButton` encapsulate accessibility,
animation, and loading states, so feature developers write business logic instead of
re-implementing UI primitives.

**CI/CD with ctest + LCOV** automates quality. Every pull request runs the full test
suite with parallel workers, fails fast on any test failure, and posts a coverage
report to Codecov. Coverage gates (typically 80–85% line, 70% branch) prevent the
regression of untested code into the codebase. The `ctest -L unit` label system lets
developers run only the tests relevant to the module they are changing during
development, while the CI server runs everything.

Together, these five patterns form a mutually reinforcing system: feature isolation
makes tests fast, fast tests enable a strict CI gate, and the CI gate keeps the
architecture honest. The result is a codebase that can scale from three developers to
thirty without the build time, merge conflict, or bug-density metrics that typically
accompany that growth.

---

*Document version 1.0 — Qt 6.6+ / CMake 3.25+ / C++20*