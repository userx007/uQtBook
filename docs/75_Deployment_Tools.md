# 75. Qt Deployment: windeployqt, macdeployqt, linuxdeployqt

**Structure:**
- **Introduction** — overview of the three deployment tools and their roles
- **Understanding Qt Deployment** — ASCII diagram showing what a deployed app needs (DLLs, plugins, QML, runtimes)
- **windeployqt (Windows)** — usage, resulting directory tree in ASCII, and C++ examples for deployment checks, plugin path embedding, and programmatic invocation via `QProcess`
- **macdeployqt (macOS)** — `.app` bundle structure diagram, `qt.conf` configuration, Info.plist/CMake integration
- **linuxdeployqt / AppImage / Flatpak** — AppImage concept diagram, AppDir tree, C++ `APPDIR`-aware QML path setup, and a complete Flatpak manifest with portal-compatible file dialog usage
- **QML Import Paths** — import resolution order diagram, cross-platform `setupQmlImportPaths()` function, and `qt.conf` declarative config
- **Code Signing** — macOS notarization workflow diagram + shell commands, Windows `signtool` + C++ `WinVerifyTrust` runtime check
- **CMake Integration** — complete `CMakeLists.txt` with `qt_generate_deploy_app_script()`, post-build hooks, and a CI/CD shell script for all three platforms
- **Summary** — ASCII comparison table and bullet-point key takeaways per platform

---

## Table of Contents

1. [Introduction](#introduction)
2. [Understanding Qt Deployment](#understanding-qt-deployment)
3. [Windows: windeployqt](#windows-windeployqt)
4. [macOS: macdeployqt](#macos-macdeployqt)
5. [Linux: linuxdeployqt, AppImage & Flatpak](#linux-linuxdeployqt-appimage--flatpak)
6. [Handling QML Import Paths](#handling-qml-import-paths)
7. [Code Signing](#code-signing)
8. [CMake Integration & Automation](#cmake-integration--automation)
9. [Summary](#summary)

---

## Introduction

Shipping a Qt application to end users means more than compiling source code — it means
bundling all the Qt runtime libraries, plugins, QML modules, and platform-specific
resources your application depends on. Qt provides first-party tools for this purpose:

- **windeployqt** — Windows DLL bundler
- **macdeployqt** — macOS `.app` bundle and `.dmg` creator
- **linuxdeployqt** — Linux AppDir and AppImage creator (community tool)

Additionally, Linux packaging ecosystems provide **AppImage** and **Flatpak** as modern,
distribution-agnostic packaging formats. On macOS and Windows, **code signing** is
required for security and notarization.

---

## Understanding Qt Deployment

```
+----------------------------------------------------------+
|                   Your Qt Application                    |
|                                                          |
|  +------------------+    +---------------------------+   |
|  |  App Executable  |    |    Qt Modules Used        |   |
|  |  (myapp.exe /    |--->|  QtCore, QtWidgets,       |   |
|  |   myapp / myapp  |    |  QtNetwork, QtQml, ...    |   |
|  |   .app bundle)   |    +---------------------------+   |
|                                                          |
|  Runtime Dependencies Required:                          |
|                                                          |
|  +-------------+  +-------------+  +-----------------+   |
|  | Qt DLLs /   |  | Qt Plugins  |  | QML Modules     |   |
|  | .dylibs /   |  | (platforms/ |  | (QtQuick,       |   |
|  | .so files   |  |  imageformat|  |  QtQml,         |   |
|  |             |  |  s/, ...)   |  |  your QML, ...) |   |
|  +-------------+  +-------------+  +-----------------+   |
|                                                          |
|  +------------------+  +----------------------------+    |
|  | C++ Runtime      |  | Platform/OS Frameworks     |    |
|  | (MSVC / MinGW /  |  | (Windows: UCRT, macOS:     |    |
|  |  libstdc++)      |  |  Cocoa, Linux: glibc)      |    |
|  +------------------+  +----------------------------+    |
+----------------------------------------------------------+
```

The deployment tools inspect your executable, detect which Qt modules are imported,
and copy the correct files into a self-contained directory or bundle.

---

## Windows: windeployqt

### Overview

`windeployqt` ships with Qt and lives alongside `qmake`/`cmake` in the Qt installation.
It scans your `.exe`, reads its imports, and copies the required Qt DLLs, plugins,
and QML modules into the same directory.

```
  Qt Install Dir
  ├── bin/
  │   ├── windeployqt.exe   <-- the tool
  │   ├── Qt6Core.dll
  │   ├── Qt6Widgets.dll
  │   └── ...
  └── plugins/
      ├── platforms/
      │   └── qwindows.dll
      ├── imageformats/
      └── ...
```

### Basic Usage

```bash
# Release build (most common)
windeployqt --release myapp.exe

# Debug build
windeployqt --debug myapp.exe

# With QML support (specify QML source dir)
windeployqt --release --qmldir C:/src/myapp/qml myapp.exe

# Full example: deploy into a staging folder
mkdir deploy
copy myapp.exe deploy\
windeployqt --release --qmldir C:/src/myapp/qml deploy\myapp.exe
```

### Resulting Directory Structure

```
deploy/
├── myapp.exe
├── Qt6Core.dll
├── Qt6Gui.dll
├── Qt6Widgets.dll
├── Qt6Network.dll          (if used)
├── Qt6Qml.dll              (if QML used)
├── Qt6Quick.dll            (if QtQuick used)
├── platforms/
│   └── qwindows.dll        (platform plugin, REQUIRED)
├── imageformats/
│   ├── qjpeg.dll
│   └── qpng.dll
├── qml/
│   ├── QtQuick/
│   └── QtQml/
└── vc_redist.x64.exe       (Visual C++ runtime, if MSVC build)
```

### C++ Example: Programmatic Deployment Check

```cpp
// deploy_check.cpp
// Verifies at runtime that required Qt plugins are accessible.
// Useful in a post-deployment smoke-test tool.

#include <QApplication>
#include <QImageReader>
#include <QDebug>
#include <QDir>
#include <QLibraryInfo>

void checkDeployment()
{
    // 1. Print where Qt is looking for plugins
    qDebug() << "Plugin path:"
             << QCoreApplication::libraryPaths();

    // 2. Check platform plugin is loaded (qwindows.dll on Windows)
    // If missing, the app crashes before reaching main()
    // You can test by removing platforms/qwindows.dll

    // 3. Check image format plugins
    const QList<QByteArray> formats = QImageReader::supportedImageFormats();
    qDebug() << "Supported image formats:" << formats;
    // Expected deployed output: ["bmp","gif","jpg","jpeg","png","svg","xpm",...]

    // 4. Verify QML import path exists (if using QML)
    QDir qmlDir(QCoreApplication::applicationDirPath() + "/qml");
    if (!qmlDir.exists()) {
        qWarning() << "WARNING: QML directory not found at"
                   << qmlDir.absolutePath();
    }

    // 5. Report Qt version and build type
    qDebug() << "Qt version:" << QT_VERSION_STR;
    qDebug() << "Build type:"
             #ifdef QT_DEBUG
             << "Debug";
             #else
             << "Release";
             #endif
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    checkDeployment();
    // ... rest of application
    return app.exec();
}
```

### C++ Example: Embedding Plugin Paths for Deployed Apps

```cpp
// main.cpp - override plugin search path before QApplication is created

#include <QApplication>
#include <QDir>
#include <QCoreApplication>

int main(int argc, char *argv[])
{
    // IMPORTANT: Set plugin path BEFORE constructing QApplication
    // This is needed when your app is launched from a different working directory
    // (e.g., via a shortcut or script)

    const QString appDir = QDir(argv[0]).absolutePath();
    QCoreApplication::addLibraryPath(appDir);          // Look next to the .exe
    QCoreApplication::addLibraryPath(appDir + "/plugins"); // Optional sub-folder

    QApplication app(argc, argv);

    // Now platform plugin (qwindows.dll) and others will be found correctly
    // ...
    return app.exec();
}
```

### C++ Example: Qt Install Framework Integration

```cpp
// installer_helper.cpp
// A helper that uses QProcess to run windeployqt from within a build script
// (e.g., invoked during CMake post-build steps or CI pipelines)

#include <QProcess>
#include <QDebug>
#include <QString>

bool runWinDeployQt(const QString &qtBinDir,
                    const QString &exePath,
                    const QString &qmlSourceDir,
                    bool isRelease)
{
    QProcess proc;
    const QString tool = qtBinDir + "/windeployqt.exe";

    QStringList args;
    args << (isRelease ? "--release" : "--debug");
    args << "--no-compiler-runtime"; // Skip VC++ redist (handle separately)
    args << "--no-translations";     // Strip unused translations
    if (!qmlSourceDir.isEmpty()) {
        args << "--qmldir" << qmlSourceDir;
    }
    args << exePath;

    proc.setProgram(tool);
    proc.setArguments(args);
    proc.start();

    if (!proc.waitForFinished(60000)) {
        qCritical() << "windeployqt timed out";
        return false;
    }

    if (proc.exitCode() != 0) {
        qCritical() << "windeployqt failed:"
                    << proc.readAllStandardError();
        return false;
    }

    qDebug() << "windeployqt succeeded:"
             << proc.readAllStandardOutput();
    return true;
}
```

---

## macOS: macdeployqt

### Overview

On macOS, Qt applications are distributed as `.app` bundles — directory trees that
appear as a single icon in Finder. `macdeployqt` populates the bundle's `Frameworks/`
and `PlugIns/` directories and optionally creates a `.dmg` disk image.

```
MyApp.app/
└── Contents/
    ├── MacOS/
    │   └── MyApp              <-- the executable
    ├── Frameworks/
    │   ├── QtCore.framework/
    │   ├── QtGui.framework/
    │   └── ...                <-- Qt frameworks copied here
    ├── PlugIns/
    │   ├── platforms/
    │   │   └── libqcocoa.dylib
    │   └── imageformats/
    ├── Resources/
    │   ├── MyApp.icns
    │   └── qt.conf            <-- tells Qt where to find plugins/QML
    └── Info.plist
```

### Basic Usage

```bash
# Basic deployment
macdeployqt MyApp.app

# Create a .dmg disk image
macdeployqt MyApp.app -dmg

# With QML support
macdeployqt MyApp.app -qmldir=/path/to/qml/sources -dmg

# Sign the bundle (see Code Signing section)
macdeployqt MyApp.app -sign-for-notarization="Developer ID Application: Your Name (TEAMID)" -dmg
```

### C++ Example: qt.conf for macOS Bundle

```cpp
// qt.conf is placed in MyApp.app/Contents/Resources/
// It tells Qt where to find plugins and QML relative to the bundle.
// macdeployqt creates this automatically, but you can customise it:

/*
  File: MyApp.app/Contents/Resources/qt.conf

  [Paths]
  Prefix  = ..
  Plugins = PlugIns
  Imports = Resources/qml
  Qml2Imports = Resources/qml
*/

// In C++, you can verify Qt is reading qt.conf correctly:
#include <QCoreApplication>
#include <QLibraryInfo>
#include <QDebug>

void verifyQtConf()
{
    // Qt 6
    qDebug() << "Prefix:"
             << QLibraryInfo::path(QLibraryInfo::PrefixPath);
    qDebug() << "PluginsPath:"
             << QLibraryInfo::path(QLibraryInfo::PluginsPath);
    qDebug() << "Qml2ImportsPath:"
             << QLibraryInfo::path(QLibraryInfo::Qml2ImportsPath);
}
```

### C++ Example: macOS Bundle Info.plist Embedding

```cpp
// In CMakeLists.txt you set MACOSX_BUNDLE properties.
// In C++ you read them at runtime via QCoreApplication:

#include <QCoreApplication>
#include <QDebug>

void printBundleInfo()
{
    qDebug() << "App name:"         << QCoreApplication::applicationName();
    qDebug() << "App version:"      << QCoreApplication::applicationVersion();
    qDebug() << "Organization:"     << QCoreApplication::organizationName();
    qDebug() << "Organization URL:" << QCoreApplication::organizationDomain();
}

// CMakeLists.txt excerpt:
/*
set_target_properties(MyApp PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_NAME        "My Application"
    MACOSX_BUNDLE_BUNDLE_VERSION     "1.2.3"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "1.2"
    MACOSX_BUNDLE_GUI_IDENTIFIER     "com.example.myapp"
    MACOSX_BUNDLE_INFO_PLIST         "${CMAKE_SOURCE_DIR}/Info.plist.in"
    MACOSX_BUNDLE_ICON_FILE          "MyApp.icns"
)
*/
```

---

## Linux: linuxdeployqt, AppImage & Flatpak

### Overview

Linux has no single system like windeployqt. Instead, the ecosystem provides:

- **linuxdeployqt** — community tool that builds an AppDir
- **AppImage** — a self-contained, distribution-agnostic executable image
- **Flatpak** — sandboxed application container, distributed via Flathub

```
AppImage Concept:
+------------------------------------------------------+
|                    myapp-x86_64.AppImage             |
|   (single executable file, no install needed)        |
|                                                      |
|  +-----------+  +----------+  +-------------------+  |
|  | AppDir    |  | squashfs |  | AppImage runtime  |  |
|  | (your app |  | (all Qt  |  | (FUSE mounter,    |  |
|  |  + Qt    )|  |  libs)   |  |  self-extractor)  |  |
|  +-----------+  +----------+  +-------------------+  |
|                                                      |
|  User runs: ./myapp-x86_64.AppImage                  |
|  No sudo, no install, runs on any distro             |
+------------------------------------------------------+
```

### linuxdeployqt Usage

```bash
# Install linuxdeployqt (download from GitHub releases)
chmod +x linuxdeployqt-continuous-x86_64.AppImage

# Build your app first
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build

# Create AppDir
mkdir -p AppDir/usr/bin
cp build/myapp AppDir/usr/bin/

# Copy .desktop file (required)
mkdir -p AppDir/usr/share/applications
cp myapp.desktop AppDir/usr/share/applications/

# Copy icon (required)
mkdir -p AppDir/usr/share/icons/hicolor/256x256/apps
cp myapp.png AppDir/usr/share/icons/hicolor/256x256/apps/

# Run linuxdeployqt
./linuxdeployqt-continuous-x86_64.AppImage \
    AppDir/usr/share/applications/myapp.desktop \
    -qmake=/opt/Qt/6.7.0/gcc_64/bin/qmake \
    -qmldir=/path/to/qml/sources \
    -appimage

# Output: myapp-x86_64.AppImage
```

### AppDir Structure After linuxdeployqt

```
AppDir/
├── AppRun                     <-- entry point script
├── myapp.desktop              <-- .desktop symlink
├── myapp.png                  <-- icon symlink
└── usr/
    ├── bin/
    │   └── myapp
    ├── lib/
    │   ├── libQt6Core.so.6
    │   ├── libQt6Gui.so.6
    │   ├── libQt6Widgets.so.6
    │   └── ...                <-- all Qt .so files
    ├── plugins/
    │   ├── platforms/
    │   │   └── libqxcb.so
    │   └── imageformats/
    └── qml/                   <-- QML modules (if used)
        ├── QtQuick/
        └── QtQml/
```

### C++ Example: AppImage-Aware QML Import Path

```cpp
// When running inside an AppImage, Qt must find its QML modules
// relative to the mounted AppImage filesystem.
// The APPDIR environment variable is set by the AppImage runtime.

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QDir>
#include <QDebug>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QQmlApplicationEngine engine;

    // ---- AppImage / AppDir QML path fix ----
    // When deployed with linuxdeployqt, APPDIR env var points to the AppDir root.
    // Without this, Qt cannot find bundled QML modules.
    const QString appDir = qEnvironmentVariable("APPDIR");
    if (!appDir.isEmpty()) {
        // Add bundled QML modules path
        engine.addImportPath(appDir + "/usr/qml");
        qDebug() << "AppImage mode: QML import path set to"
                 << appDir + "/usr/qml";
    } else {
        // Development or non-AppImage deployment
        engine.addImportPath(QCoreApplication::applicationDirPath() + "/qml");
    }

    const QUrl url(u"qrc:/main.qml"_qs);
    engine.load(url);

    if (engine.rootObjects().isEmpty())
        return -1;

    return app.exec();
}
```

### Flatpak: manifest and C++ integration

```yaml
# com.example.MyApp.yaml  (Flatpak manifest)
app-id: com.example.MyApp
runtime: org.kde.Platform        # KDE Platform includes Qt 6
runtime-version: '6.7'
sdk: org.kde.Sdk
command: myapp

finish-args:
  - --share=ipc
  - --socket=wayland
  - --socket=fallback-x11
  - --device=dri               # GPU access for OpenGL

modules:
  - name: myapp
    buildsystem: cmake-ninja
    config-opts:
      - -DCMAKE_BUILD_TYPE=Release
    sources:
      - type: dir
        path: .
```

```bash
# Build and install the Flatpak locally
flatpak-builder --force-clean build-dir com.example.MyApp.yaml
flatpak-builder --user --install --force-clean build-dir com.example.MyApp.yaml

# Run
flatpak run com.example.MyApp

# Export to a .flatpak bundle for distribution
flatpak build-bundle \
    ~/.local/share/flatpak/repo \
    myapp.flatpak \
    com.example.MyApp
```

```cpp
// Flatpak sandboxing means your app runs in a confined environment.
// Use XDG portals for file dialogs, camera, etc.
// Qt 6 supports XDG portals natively via the xdg-desktop-portal backend.

// In your CMakeLists.txt, ensure you link to Qt's portal support:
/*
find_package(Qt6 REQUIRED COMPONENTS Gui Widgets)
target_link_libraries(MyApp PRIVATE Qt6::Gui Qt6::Widgets)
*/

// At runtime, file dialogs automatically use the portal in Flatpak:
#include <QFileDialog>
#include <QDebug>

void openFileInFlatpak(QWidget *parent)
{
    // Qt automatically uses the XDG portal on Flatpak.
    // No code change needed — QFileDialog "just works" in the sandbox.
    QString file = QFileDialog::getOpenFileName(parent,
        "Open File", QString(), "All Files (*)");
    qDebug() << "Selected:" << file;
}
```

---

## Handling QML Import Paths

QML applications require that Qt can locate all imported QML modules at runtime.
This is one of the most common deployment issues.

```
QML Import Resolution Order:
+---------------------------------------------+
|                                             |
|  1. engine.addImportPath() calls            |
|     (highest priority, checked first)       |
|                                             |
|  2. QML_IMPORT_PATH environment variable    |
|                                             |
|  3. qt.conf [Paths] Qml2Imports entry       |
|                                             |
|  4. Default Qt installation qml/ folder     |
|     (won't exist in a deployed app!)        |
|                                             |
+---------------------------------------------+
```

### C++ Example: Robust QML Path Setup for All Platforms

```cpp
// qml_paths.cpp
// Cross-platform QML path setup that works in development,
// AppImage, macOS bundle, and Windows deployed folder.

#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QDir>
#include <QStandardPaths>
#include <QDebug>

void setupQmlImportPaths(QQmlApplicationEngine &engine)
{
    const QString exeDir = QCoreApplication::applicationDirPath();

    // ---- Platform-specific bundle/deploy paths ----
#if defined(Q_OS_MACOS)
    // In a .app bundle: MyApp.app/Contents/MacOS/../Resources/qml
    const QString bundleQml = exeDir + "/../Resources/qml";
    if (QDir(bundleQml).exists()) {
        engine.addImportPath(bundleQml);
        qDebug() << "[macOS bundle] QML path:" << bundleQml;
    }

#elif defined(Q_OS_WIN)
    // Windows: QML modules next to the .exe
    const QString winQml = exeDir + "/qml";
    if (QDir(winQml).exists()) {
        engine.addImportPath(winQml);
        qDebug() << "[Windows] QML path:" << winQml;
    }

#elif defined(Q_OS_LINUX)
    // AppImage: use APPDIR env var
    const QString appDir = qEnvironmentVariable("APPDIR");
    if (!appDir.isEmpty()) {
        engine.addImportPath(appDir + "/usr/qml");
        qDebug() << "[AppImage] QML path:" << appDir + "/usr/qml";
    } else {
        // Installed Linux app (e.g., /opt/myapp)
        const QString linuxQml = exeDir + "/../lib/myapp/qml";
        if (QDir(linuxQml).exists()) {
            engine.addImportPath(linuxQml);
            qDebug() << "[Linux install] QML path:" << linuxQml;
        }
    }
#endif

    // Development fallback: look for qml/ next to executable
    engine.addImportPath(exeDir + "/qml");

    qDebug() << "All QML import paths:" << engine.importPathList();
}

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    setupQmlImportPaths(engine);

    engine.load(QUrl(u"qrc:/main.qml"_qs));
    if (engine.rootObjects().isEmpty())
        return -1;

    return app.exec();
}
```

### qt.conf: Declarative Path Configuration

```ini
; qt.conf (place next to executable on Windows/Linux,
;          or in MyApp.app/Contents/Resources/ on macOS)

[Paths]
Prefix        = .
Plugins       = plugins
Imports       = qml
Qml2Imports   = qml
```

```cpp
// Qt reads qt.conf automatically before any QApplication is created.
// You can verify it's being loaded:
#include <QLibraryInfo>
#include <QDebug>

void printPaths()
{
    // Qt 6 API
    qDebug() << "Prefix:"      << QLibraryInfo::path(QLibraryInfo::PrefixPath);
    qDebug() << "Plugins:"     << QLibraryInfo::path(QLibraryInfo::PluginsPath);
    qDebug() << "QML imports:" << QLibraryInfo::path(QLibraryInfo::Qml2ImportsPath);
}
```

---

## Code Signing

### macOS Code Signing and Notarization

```
macOS Signing Workflow:
+-------------------+     +------------------+     +---------------------+
|  Build MyApp.app  | --> |  Sign the bundle | --> |  Submit to Apple    |
|  (Release build)  |     |  (codesign tool) |     |  for notarization   |
+-------------------+     +------------------+     +---------------------+
                                                             |
+---------------------------+     +------------------------+ |
|  Staple notarization      | <-- |  Apple notarizes       |<+
|  ticket to .dmg / .app    |     |  (automated, ~minutes) |
+---------------------------+     +------------------------+
```

```cpp
// CMakeLists.txt excerpt for macOS signing
/*
# Enable Hardened Runtime (required for notarization)
set_target_properties(MyApp PROPERTIES
    XCODE_ATTRIBUTE_CODE_SIGN_IDENTITY "Developer ID Application: Your Name (TEAMID)"
    XCODE_ATTRIBUTE_CODE_SIGN_STYLE    "Manual"
    XCODE_ATTRIBUTE_DEVELOPMENT_TEAM  "YOURTEAMID"
    XCODE_ATTRIBUTE_ENABLE_HARDENED_RUNTIME YES
)
*/
```

```bash
# Step 1: Deploy with signing
macdeployqt MyApp.app \
    -sign-for-notarization="Developer ID Application: Your Name (TEAMID)" \
    -dmg

# Step 2: Submit for notarization (Apple's xcrun tool)
xcrun notarytool submit MyApp.dmg \
    --apple-id "you@example.com" \
    --team-id "YOURTEAMID" \
    --password "@keychain:AC_PASSWORD" \
    --wait

# Step 3: Staple the notarization ticket
xcrun stapler staple MyApp.dmg

# Verify
xcrun stapler validate MyApp.dmg
spctl --assess --type exec MyApp.app
```

```cpp
// C++ runtime check: detect if running under macOS Gatekeeper restrictions
#ifdef Q_OS_MACOS
#include <QProcess>
#include <QString>
#include <QDebug>

bool isAppNotarized()
{
    QProcess proc;
    proc.setProgram("spctl");
    proc.setArguments({"--assess", "--type", "exec",
                       QCoreApplication::applicationFilePath()});
    proc.start();
    proc.waitForFinished(10000);
    // Exit code 0 = Gatekeeper approves
    bool ok = (proc.exitCode() == 0);
    qDebug() << (ok ? "App is notarized/signed" : "App is NOT approved by Gatekeeper");
    return ok;
}
#endif
```

### Windows Code Signing

```
Windows Signing Workflow:
+-------------------+     +----------------------+     +-------------------+
|  Build & Deploy   | --> |  Sign with signtool  | --> |  Users see green  |
|  (windeployqt)    |     |  (EV cert required   |     |  SmartScreen /    |
|                   |     |   for SmartScreen)   |     |  no UAC warning   |
+-------------------+     +----------------------+     +-------------------+
```

```bash
# Sign the executable (requires Windows SDK and a code signing certificate)
signtool sign \
    /fd SHA256 \
    /tr http://timestamp.digicert.com \
    /td SHA256 \
    /f MyCert.pfx \
    /p MyPassword \
    myapp.exe

# Verify signature
signtool verify /pa myapp.exe

# Sign the installer too (e.g., NSIS or Qt IFW installer)
signtool sign /fd SHA256 /tr http://timestamp.digicert.com /td SHA256 \
    /f MyCert.pfx /p MyPassword myapp-setup.exe
```

```cpp
// C++ helper: check if the running executable is signed (Windows)
#ifdef Q_OS_WIN
#include <windows.h>
#include <wintrust.h>
#include <softpub.h>
#include <QString>
#include <QDebug>

#pragma comment(lib, "wintrust.lib")

bool isExeSigned(const QString &exePath)
{
    WINTRUST_FILE_INFO fileInfo = {};
    fileInfo.cbStruct = sizeof(WINTRUST_FILE_INFO);
    const std::wstring wPath = exePath.toStdWString();
    fileInfo.pcwszFilePath = wPath.c_str();

    GUID policyGUID = WINTRUST_ACTION_GENERIC_VERIFY_V2;

    WINTRUST_DATA trustData = {};
    trustData.cbStruct     = sizeof(WINTRUST_DATA);
    trustData.dwUIChoice   = WTD_UI_NONE;
    trustData.fdwRevocationChecks = WTD_REVOKE_NONE;
    trustData.dwUnionChoice = WTD_CHOICE_FILE;
    trustData.pFile        = &fileInfo;
    trustData.dwStateAction = WTD_STATEACTION_VERIFY;

    LONG result = WinVerifyTrust(NULL, &policyGUID, &trustData);

    // Cleanup
    trustData.dwStateAction = WTD_STATEACTION_CLOSE;
    WinVerifyTrust(NULL, &policyGUID, &trustData);

    bool signed_ = (result == ERROR_SUCCESS);
    qDebug() << (signed_ ? "Executable is signed" : "Executable is NOT signed")
             << "result:" << result;
    return signed_;
}
#endif
```

---

## CMake Integration & Automation

Modern Qt projects use CMake. Qt 6 provides deployment support via
`qt_generate_deploy_app_script()`.

### C++ Example: CMakeLists.txt with Full Deployment

```cmake
cmake_minimum_required(VERSION 3.21)
project(MyApp VERSION 1.2.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

find_package(Qt6 6.4 REQUIRED COMPONENTS
    Core Gui Widgets Qml Quick Network)

qt_standard_project_setup()   # Qt 6.3+ helper

qt_add_executable(MyApp
    main.cpp
    mainwindow.cpp
    mainwindow.h
)

qt_add_qml_module(MyApp
    URI com.example.myapp
    VERSION 1.0
    QML_FILES
        qml/Main.qml
        qml/MyComponent.qml
)

target_link_libraries(MyApp PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Widgets
    Qt6::Qml
    Qt6::Quick
    Qt6::Network
)

# ---- macOS Bundle Properties ----
set_target_properties(MyApp PROPERTIES
    MACOSX_BUNDLE TRUE
    MACOSX_BUNDLE_BUNDLE_NAME        "My Application"
    MACOSX_BUNDLE_GUI_IDENTIFIER     "com.example.myapp"
    MACOSX_BUNDLE_BUNDLE_VERSION     "${PROJECT_VERSION}"
    MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION_MAJOR}.${PROJECT_VERSION_MINOR}"
)

# ---- Windows: embed version info & icon ----
if(WIN32)
    target_sources(MyApp PRIVATE myapp.rc)
    set_target_properties(MyApp PROPERTIES
        WIN32_EXECUTABLE TRUE    # No console window
    )
endif()

# ---- Qt 6: Auto-generate deployment script ----
# This creates a cmake_install rule that calls windeployqt / macdeployqt
qt_generate_deploy_app_script(
    TARGET MyApp
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
)
install(SCRIPT ${deploy_script})

# ---- Install the executable ----
install(TARGETS MyApp
    BUNDLE  DESTINATION .          # macOS .app bundle at install root
    RUNTIME DESTINATION bin        # Windows/Linux executable
)
```

### C++ Example: Post-Build Deployment Step

```cmake
# Run windeployqt automatically after every build (development convenience)
if(WIN32)
    add_custom_command(TARGET MyApp POST_BUILD
        COMMAND "${Qt6_DIR}/../../../bin/windeployqt.exe"
            --no-compiler-runtime
            --no-translations
            "$<TARGET_FILE:MyApp>"
        COMMENT "Running windeployqt..."
        VERBATIM
    )
endif()

if(APPLE)
    add_custom_command(TARGET MyApp POST_BUILD
        COMMAND "${Qt6_DIR}/../../../bin/macdeployqt"
            "$<TARGET_FILE_DIR:MyApp>/../.."
            -qmldir="${CMAKE_SOURCE_DIR}/qml"
        COMMENT "Running macdeployqt..."
        VERBATIM
    )
endif()
```

### CI/CD Shell Script: Cross-Platform Deploy

```bash
#!/bin/bash
# deploy.sh - CI pipeline deployment script
set -e

QTDIR="${QT_DIR:-/opt/Qt/6.7.0}"
BUILDDIR="build"
DEPLOYDIR="deploy"
APPNAME="MyApp"

cmake -B "$BUILDDIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$QTDIR/gcc_64"   # adjust per platform
cmake --build "$BUILDDIR" --config Release --parallel

mkdir -p "$DEPLOYDIR"

if [[ "$OSTYPE" == "msys"* ]] || [[ "$OSTYPE" == "cygwin"* ]]; then
    # Windows
    cp "$BUILDDIR/$APPNAME.exe" "$DEPLOYDIR/"
    "$QTDIR/msvc2022_64/bin/windeployqt.exe" \
        --release \
        --no-compiler-runtime \
        --qmldir qml \
        "$DEPLOYDIR/$APPNAME.exe"

elif [[ "$OSTYPE" == "darwin"* ]]; then
    # macOS
    cp -R "$BUILDDIR/$APPNAME.app" "$DEPLOYDIR/"
    "$QTDIR/macos/bin/macdeployqt" \
        "$DEPLOYDIR/$APPNAME.app" \
        -qmldir=qml \
        -dmg

else
    # Linux - AppImage
    mkdir -p "$DEPLOYDIR/AppDir/usr/bin"
    cp "$BUILDDIR/$APPNAME" "$DEPLOYDIR/AppDir/usr/bin/"
    cp "$APPNAME.desktop"   "$DEPLOYDIR/AppDir/"
    cp "$APPNAME.png"       "$DEPLOYDIR/AppDir/"
    ./linuxdeployqt-continuous-x86_64.AppImage \
        "$DEPLOYDIR/AppDir/$APPNAME.desktop" \
        -qmake="$QTDIR/gcc_64/bin/qmake" \
        -qmldir=qml \
        -appimage
fi

echo "Deployment complete: $DEPLOYDIR"
```

---

## Summary

```
+=====================================================================+
|         Qt Deployment Tools — Platform Comparison                   |
+====================+================+================+==============+
| Feature            | windeployqt    | macdeployqt    | linuxdeploy  |
|                    | (Windows)      | (macOS)        | qt (Linux)   |
+====================+================+================+==============+
| Ships with Qt?     | YES            | YES            | NO (GitHub)  |
+--------------------+----------------+----------------+--------------+
| Output format      | Folder of DLLs | .app bundle    | AppDir /     |
|                    |                | or .dmg        | AppImage     |
+--------------------+----------------+----------------+--------------+
| QML support        | --qmldir flag  | -qmldir flag   | -qmldir flag |
+--------------------+----------------+----------------+--------------+
| Code signing       | signtool.exe   | Built-in       | gpg (AppImg) |
|                    | (external)     | support        |              |
+--------------------+----------------+----------------+--------------+
| Notarization       | SmartScreen    | Apple          | N/A          |
|                    | (EV cert)      | notarytool     |              |
+--------------------+----------------+----------------+--------------+
| CMake integration  | Post-build cmd | Post-build cmd | Manual step  |
|                    | or qt_generate | or qt_generate |              |
+--------------------+----------------+----------------+--------------+
| Sandbox option     | MSIX package   | App Sandbox    | Flatpak      |
+====================+================+================+==============+
```

### Key Takeaways

**windeployqt (Windows):**
- Run after the build; it auto-detects Qt module dependencies from the executable.
- Always pass `--release` or `--debug` to match your build type.
- Pass `--qmldir` pointing to your QML source tree so QML module dependencies are included.
- Sign with `signtool` using an EV certificate to avoid Windows SmartScreen warnings.

**macdeployqt (macOS):**
- Copies Qt frameworks into `MyApp.app/Contents/Frameworks/` and fixes up `rpath`.
- Use `-dmg` to produce a distributable disk image.
- Code sign using `-sign-for-notarization=` and then submit to Apple's notarytool.
- Staple the notarization ticket to the `.dmg` before distribution.

**linuxdeployqt / AppImage (Linux):**
- Requires a `.desktop` file and an icon — do not skip these.
- Set the `APPDIR` env var in your `AppRun` script so Qt finds its plugins/QML at runtime.
- AppImages are distribution-agnostic single-file executables — preferred for broad compatibility.
- Flatpak is preferred for Flathub distribution and sandbox security — use the KDE Platform runtime for Qt 6.

**QML Import Paths:**
- Always call `engine.addImportPath()` with the deployed QML location before loading the root QML file.
- Use the `APPDIR` environment variable on AppImage; `../Resources/qml` on macOS bundles;
  next to the `.exe` on Windows.
- A `qt.conf` file provides a declarative fallback that Qt reads before constructing `QApplication`.

**Code Signing:**
- macOS: mandatory for Gatekeeper approval; use hardened runtime and notarytool.
- Windows: use `signtool` with a trusted certificate; EV certificates suppress SmartScreen.
- Linux: AppImages can be signed with GPG; Flatpak uses OSTree signing.

**CMake:**
- Qt 6.4+ provides `qt_generate_deploy_app_script()` for cross-platform deployment integration.
- Use `add_custom_command(TARGET ... POST_BUILD ...)` to run deployment tools automatically.
- Always separate Release/Debug deployments to avoid mixing debug and release DLLs.

---

*Document version 1.0 — Qt 6.x Deployment Tools Reference*