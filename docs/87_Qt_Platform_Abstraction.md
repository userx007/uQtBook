# 87. Qt Platform Abstraction (QPA) Plugins

**Architecture & Concepts**
- Full ASCII layer diagram showing how QPA sits between Qt and the OS
- Explanation of why the decoupling works (no direct OS calls from Qt GUI/Widgets)

**Platform Selection**
- `-platform` CLI flag, `QT_QPA_PLATFORM` env var, and programmatic `qputenv()`
- Passing plugin-specific options (e.g., `xcb:display=:1`)

**Built-in Plugins** (xcb, wayland, windows, cocoa)
- Native handle extraction for each platform using `QPlatformNativeInterface`
- Win32 `HWND`, XCB `xcb_connection_t`, Wayland `wl_surface *`, macOS `NSView*`

**Writing a Minimal Custom QPA**
- Full 6-file project (`CMakeLists.txt`, screen, backing store, window, integration, entry point)
- JSON metadata and `Q_PLUGIN_METADATA` registration

**Advanced Topics**
- EGL/OpenGL context implementation with `QPlatformOpenGLContext`
- DRM/KMS blit example for embedded Linux (`/dev/fb0`)
- Dynamic hotplug screen add/remove via `QWindowSystemInterface`
- `QAbstractNativeEventFilter` for intercepting raw OS messages

**Debugging**
- All relevant env vars (`QT_DEBUG_PLUGINS`, `QT_LOGGING_RULES`, `WAYLAND_DEBUG`)
- ASCII plugin discovery flow diagram

**Summary** closes with a structured ASCII table of all key concepts and a written recap of the five most important design principles.

> **Topic:** How QPA decouples Qt from the OS windowing system, selecting a platform plugin
> (`-platform xcb/wayland/windows/cocoa`), and writing a minimal custom QPA.

---

## Table of Contents

1. [Overview and Architecture](#1-overview-and-architecture)
2. [How QPA Decouples Qt from the OS](#2-how-qpa-decouples-qt-from-the-os)
3. [QPA Core Interfaces](#3-qpa-core-interfaces)
4. [Selecting a Platform Plugin at Runtime](#4-selecting-a-platform-plugin-at-runtime)
5. [Built-in Platform Plugins](#5-built-in-platform-plugins)
6. [Writing a Minimal Custom QPA Plugin](#6-writing-a-minimal-custom-qpa-plugin)
7. [Window Integration Example](#7-window-integration-example)
8. [Event Handling in QPA](#8-event-handling-in-qpa)
9. [Backingstore and Painting](#9-backingstore-and-painting)
10. [Screen and Display Handling](#10-screen-and-display-handling)
11. [Advanced: OpenGL Integration](#11-advanced-opengl-integration)
12. [Debugging QPA Plugins](#12-debugging-qpa-plugins)
13. [Summary](#13-summary)

---

## 1. Overview and Architecture

Qt Platform Abstraction (QPA) is the portability layer introduced in **Qt 5** that completely
isolates Qt's widget and rendering stack from any specific operating system windowing system.
Before QPA, Qt used a sprawling set of `#ifdef` guards and platform-specific code paths woven
throughout the library. QPA replaced all of that with a clean plugin interface.

```
  ┌────────────────────────────────────────────────────────────┐
  │                    Your Application                        │
  │           QWidget / QWindow / Qt Quick / QPainter          │
  └──────────────────────────┬─────────────────────────────────┘
                             │  uses
  ┌──────────────────────────▼─────────────────────────────────┐
  │              Qt GUI / Qt Widgets Module                    │
  │   QBackingStore  QScreen  QEvent  QOpenGLContext  ...      │
  └──────────────────────────┬─────────────────────────────────┘
                             │  calls
  ┌──────────────────────────▼─────────────────────────────────┐
  │         QPlatformIntegration  (QPA Abstract Interface)     │
  │  createPlatformWindow()  createPlatformBackingStore()  ... │
  └──────┬─────────┬──────────┬──────────┬──────────┬──────────┘
         │         │          │          │          │
  ┌──────▼───┐ ┌───▼───┐ ┌────▼───┐ ┌────▼───┐ ┌────▼─────┐
  │  xcb     │ │wayland│ │windows │ │ cocoa  │ │ custom   │
  │ (Linux/  │ │       │ │        │ │(macOS) │ │  (yours) │
  │  X11)    │ │       │ │        │ │        │ │          │
  └──────────┘ └───────┘ └────────┘ └────────┘ └──────────┘
         │         │          │          │
  ┌──────▼─────────▼──────────▼──────────▼───────────────────┐
  │         Native OS: X11 / Wayland / Win32 / Cocoa         │
  └──────────────────────────────────────────────────────────┘
```

The key insight is that **Qt never calls native OS APIs directly** from `qtbase/src/gui` or
`qtbase/src/widgets`. Instead every native call is hidden behind one of the `QPlatform*`
abstract base classes.

---

## 2. How QPA Decouples Qt from the OS

### 2.1 The Plugin Loading Mechanism

QPA plugins are ordinary Qt plugins (shared libraries) discovered at startup. The platform is
chosen by:

1. The `-platform` command-line argument.
2. The `QT_QPA_PLATFORM` environment variable.
3. A compiled-in default (`xcb` on Linux, `windows` on Windows, `cocoa` on macOS).

```cpp
// main.cpp — explicit platform selection before QApplication
#include <QApplication>
#include <QDebug>
#include <QPlatformSurfaceEvent>

int main(int argc, char *argv[])
{
    // Force a specific platform programmatically (must be done BEFORE
    // constructing QGuiApplication / QApplication)
    qputenv("QT_QPA_PLATFORM", "xcb");   // or "wayland", "offscreen", etc.

    QApplication app(argc, argv);
    qDebug() << "Running on platform:" << app.platformName();
    // ...
    return app.exec();
}
```

### 2.2 Decoupling in Practice

When Qt needs to create a native window it calls:

```cpp
// Inside Qt source (simplified) — qtbase/src/gui/kernel/qwindow.cpp
QPlatformWindow *pw =
    QGuiApplicationPrivate::platformIntegration()
        ->createPlatformWindow(this);   // <-- goes to your plugin
```

That `createPlatformWindow()` call is the only connection between Qt's portable layer and the
native system. Your plugin returns a subclass of `QPlatformWindow` that wraps the native handle
(HWND, xcb_window_t, wl_surface*, etc.).

```
  Qt code (portable)              QPA Plugin (OS-specific)
  ─────────────────────           ─────────────────────────
  QWindow::create()     ──────►  MyPlatformIntegration
                                   ::createPlatformWindow()
                                     └─► xcb_create_window()
                                         (or CreateWindowEx, etc.)

  QBackingStore::flush() ──────►  MyPlatformBackingStore
                                   ::flush()
                                     └─► XCopyArea / BitBlt / etc.

  QScreen geometry       ──────►  MyPlatformScreen
                                   ::geometry()
                                     └─► XRandR / EnumDisplayMonitors
```

---

## 3. QPA Core Interfaces

All QPA abstractions live in `<qpa/qplatform*.h>` headers. The essential ones are:

| Abstract Class                  | Responsibility                                      |
|---------------------------------|-----------------------------------------------------|
| `QPlatformIntegration`          | Factory: creates all other platform objects         |
| `QPlatformWindow`               | Wraps a native window handle                        |
| `QPlatformBackingStore`         | Pixel buffer that gets composited to the screen     |
| `QPlatformScreen`               | Represents a physical display / monitor             |
| `QPlatformCursor`               | Mouse cursor shape & position                       |
| `QPlatformInputContext`         | Input method (IME) bridge                           |
| `QPlatformOpenGLContext`        | Native OpenGL/EGL context wrapper                   |
| `QPlatformFontDatabase`         | Font discovery and loading                          |
| `QPlatformClipboard`            | Copy/paste system clipboard                         |
| `QPlatformDrag`                 | Drag-and-drop support                               |
| `QPlatformNativeInterface`      | Escape hatch: expose native handles to user code    |

### 3.1 QPlatformIntegration — the Root Factory

```cpp
// qpa/qplatformintegration.h (simplified excerpt from Qt source)
class Q_GUI_EXPORT QPlatformIntegration
{
public:
    virtual ~QPlatformIntegration() = default;

    // Mandatory overrides
    virtual QPlatformWindow        *createPlatformWindow(QWindow *window) const = 0;
    virtual QPlatformBackingStore  *createPlatformBackingStore(QWindow *win) const = 0;
    virtual QAbstractEventDispatcher *createEventDispatcher() const = 0;

    // Optional — return nullptr to use Qt's software fallback
    virtual QPlatformOpenGLContext *createPlatformOpenGLContext(
                                        QOpenGLContext *context) const { return nullptr; }
    virtual QPlatformFontDatabase  *fontDatabase() const;
    virtual QPlatformClipboard     *clipboard() const { return nullptr; }
    virtual QPlatformCursor        *createPlatformCursor(QPlatformScreen *) const
                                        { return nullptr; }

    // Capability query — tell Qt what this platform can do
    virtual bool hasCapability(Capability cap) const;

    enum Capability {
        ThreadedPixmaps        = 1,
        OpenGL                 = 2,
        ThreadedOpenGL         = 3,
        SharedGraphicsCache    = 4,
        BufferQueueingOpenGL   = 5,
        WindowMasks            = 6,
        MultipleWindows        = 7,
        ApplicationState       = 8,
        ForeignWindows         = 9,
        NonFullScreenWindows   = 10,
        NativeWidgets          = 11,
        WindowManagement       = 12,
        // ...
    };
};
```

---

## 4. Selecting a Platform Plugin at Runtime

### 4.1 Command-line Switch

```bash
# X11/XCB
./myapp -platform xcb

# Wayland
./myapp -platform wayland

# Windows Direct2D (higher quality text on Windows)
myapp.exe -platform direct2d

# Minimal (no screen output — testing/CI use)
./myapp -platform minimal

# Offscreen (renders to memory, great for headless unit tests)
./myapp -platform offscreen

# VNC platform (serves a virtual framebuffer over VNC)
./myapp -platform vnc

# Your own custom plugin named "myplugin"
./myapp -platform myplugin
```

### 4.2 Environment Variable

```bash
export QT_QPA_PLATFORM=wayland          # prefer Wayland, fall back to xcb
export QT_QPA_PLATFORM=wayland;xcb      # fallback chain (Qt 6)
export QT_QPA_PLATFORM_PLUGIN_PATH=/opt/myplugins
./myapp
```

### 4.3 In Code (before QGuiApplication construction)

```cpp
#include <QGuiApplication>

int main(int argc, char *argv[])
{
    // Must be set before QGuiApplication is constructed
    QGuiApplication::setAttribute(Qt::AA_ShareOpenGLContexts);
    qputenv("QT_QPA_PLATFORM", "offscreen");

    QGuiApplication app(argc, argv);

    // Inspect which platform is active
    qDebug() << "Platform:" << QGuiApplication::platformName();          // e.g. "xcb"
    qDebug() << "Screens:"  << QGuiApplication::screens().count();

    return app.exec();
}
```

### 4.4 Passing Options to the Platform Plugin

Options after the colon are forwarded to the plugin itself:

```bash
# Tell the xcb plugin to use a specific X display
./myapp -platform xcb:display=:1

# Wayland with a specific socket
./myapp -platform wayland:wayland-socket-name=wayland-1

# Offscreen with custom resolution
./myapp -platform offscreen:display=:99
```

---

## 5. Built-in Platform Plugins

### 5.1 xcb (X11 / XCB)

The default on Linux desktops. Uses `libxcb` directly (no Xlib dependency in Qt 5+).

```cpp
// Accessing the xcb connection from application code (escape hatch)
#include <QGuiApplication>
#include <qpa/qplatformnativeinterface.h>
#include <xcb/xcb.h>

xcb_connection_t *getXcbConnection()
{
    QPlatformNativeInterface *ni = QGuiApplication::platformNativeInterface();
    if (!ni)
        return nullptr;
    return static_cast<xcb_connection_t *>(
        ni->nativeResourceForIntegration("connection"));
}

xcb_window_t getNativeWindowHandle(QWindow *window)
{
    QPlatformNativeInterface *ni = QGuiApplication::platformNativeInterface();
    return static_cast<xcb_window_t>(
        reinterpret_cast<quintptr>(
            ni->nativeResourceForWindow("handle", window)));
}
```

### 5.2 wayland

Used on modern Linux compositors. Qt acts as a Wayland client.

```cpp
// Accessing the wl_display / wl_surface (Wayland escape hatch)
#include <qpa/qplatformnativeinterface.h>
#include <wayland-client.h>

wl_display *getWaylandDisplay()
{
    auto *ni = QGuiApplication::platformNativeInterface();
    return static_cast<wl_display *>(
        ni->nativeResourceForIntegration("wl_display"));
}

wl_surface *getWaylandSurface(QWindow *window)
{
    auto *ni = QGuiApplication::platformNativeInterface();
    return static_cast<wl_surface *>(
        ni->nativeResourceForWindow("surface", window));
}
```

### 5.3 windows (Win32)

```cpp
// Getting the HWND of a Qt window on Windows
#include <windows.h>
#include <QWindow>

HWND getHWND(QWindow *window)
{
    return reinterpret_cast<HWND>(window->winId());
}

// Subclassing the native window (use sparingly!)
#include <QAbstractNativeEventFilter>

class Win32EventFilter : public QAbstractNativeEventFilter
{
public:
    bool nativeEventFilter(const QByteArray &eventType,
                           void *message, qintptr *result) override
    {
        if (eventType == "windows_generic_MSG") {
            MSG *msg = static_cast<MSG *>(message);
            if (msg->message == WM_DWMCOMPOSITIONCHANGED) {
                qDebug() << "DWM composition changed";
                return false; // let Qt continue processing
            }
        }
        return false;
    }
};
```

### 5.4 cocoa (macOS)

```cpp
// Accessing the NSWindow (macOS only, requires Objective-C++)
#ifdef Q_OS_MAC
#include <AppKit/AppKit.h>
#include <QWindow>
#include <qpa/qplatformnativeinterface.h>

NSView *getNSView(QWindow *window)
{
    auto *ni = QGuiApplication::platformNativeInterface();
    return static_cast<NSView *>(
        ni->nativeResourceForWindow("nsview", window));
}
#endif
```

---

## 6. Writing a Minimal Custom QPA Plugin

A custom QPA is useful for: embedded systems with custom framebuffers, headless rendering
pipelines, testing harnesses, or exotic display hardware.

### 6.1 Project Structure

```
myplugin/
├── CMakeLists.txt
├── mymain.cpp               ← QPA plugin entry point
├── myintegration.h/.cpp     ← QPlatformIntegration subclass
├── mywindow.h/.cpp          ← QPlatformWindow subclass
├── mybackingstore.h/.cpp    ← QPlatformBackingStore subclass
└── myscreen.h/.cpp          ← QPlatformScreen subclass
```

### 6.2 CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.16)
project(qpa_myplugin)

find_package(Qt6 REQUIRED COMPONENTS Core Gui)

qt_add_plugin(qpa_myplugin
    PLUGIN_TYPE platforms
    SOURCES
        mymain.cpp
        myintegration.cpp myintegration.h
        mywindow.cpp      mywindow.h
        mybackingstore.cpp mybackingstore.h
        myscreen.cpp      myscreen.h
)

target_link_libraries(qpa_myplugin PRIVATE
    Qt6::Core
    Qt6::CorePrivate
    Qt6::Gui
    Qt6::GuiPrivate
)

target_compile_definitions(qpa_myplugin PRIVATE
    QT_NO_FOREACH
)
```

### 6.3 The Screen — `myscreen.h/.cpp`

```cpp
// myscreen.h
#pragma once
#include <qpa/qplatformscreen.h>

class MyScreen : public QPlatformScreen
{
public:
    explicit MyScreen(int width = 800, int height = 600, int dpi = 96);

    QRect   geometry()     const override { return m_geometry; }
    QRect   availableGeometry() const override { return m_geometry; }
    int     depth()        const override { return 32; }
    QImage::Format imageFormat() const override
        { return QImage::Format_ARGB32_Premultiplied; }
    QSizeF  physicalSize() const override { return m_physicalSize; }
    qreal   devicePixelRatio() const override { return 1.0; }
    qreal   refreshRate()  const override { return 60.0; }
    QString name()         const override { return QStringLiteral("MyScreen"); }

private:
    QRect  m_geometry;
    QSizeF m_physicalSize;
};
```

```cpp
// myscreen.cpp
#include "myscreen.h"

MyScreen::MyScreen(int width, int height, int dpi)
    : m_geometry(0, 0, width, height)
{
    // Convert pixels to mm: mm = pixels / (dpi / 25.4)
    const qreal mmPerInch = 25.4;
    m_physicalSize = QSizeF(width  * mmPerInch / dpi,
                            height * mmPerInch / dpi);
}
```

### 6.4 The BackingStore — `mybackingstore.h/.cpp`

The backing store is the pixel buffer Qt paints into. On a real system you would blit this to
a framebuffer or display device.

```cpp
// mybackingstore.h
#pragma once
#include <qpa/qplatformbackingstore.h>
#include <QImage>

class MyBackingStore : public QPlatformBackingStore
{
public:
    explicit MyBackingStore(QWindow *window);

    // Called by Qt to get a QPaintDevice to paint onto
    QPaintDevice *paintDevice() override { return &m_image; }

    // Called when Qt wants the buffer pushed to the screen
    void flush(QWindow *window,
               const QRegion &region,
               const QPoint  &offset) override;

    // Called when the window resizes
    void resize(const QSize &size, const QRegion &staticContents) override;

    // Optional: compositing support for child windows
    QImage toImage() const override { return m_image; }

private:
    QImage m_image;
};
```

```cpp
// mybackingstore.cpp
#include "mybackingstore.h"
#include <QDebug>

MyBackingStore::MyBackingStore(QWindow *window)
    : QPlatformBackingStore(window)
{
}

void MyBackingStore::resize(const QSize &size, const QRegion & /*staticContents*/)
{
    if (m_image.size() == size)
        return;
    m_image = QImage(size, QImage::Format_ARGB32_Premultiplied);
    m_image.fill(Qt::white);
    qDebug() << "[MyBackingStore] resize to" << size;
}

void MyBackingStore::flush(QWindow *window,
                            const QRegion &region,
                            const QPoint  &offset)
{
    Q_UNUSED(window)
    Q_UNUSED(offset)
    // In a real plugin: write m_image pixels to the framebuffer device.
    // For this demo we just report what was dirtied.
    qDebug() << "[MyBackingStore] flush region" << region.boundingRect()
             << "— would blit" << region.rectCount() << "rect(s) to display";

    // Example: write raw pixels to /dev/fb0 (Linux framebuffer)
    // int fb = open("/dev/fb0", O_WRONLY);
    // for (const QRect &r : region)
    //     writeRect(fb, m_image, r);
    // close(fb);
}
```

### 6.5 The Window — `mywindow.h/.cpp`

```cpp
// mywindow.h
#pragma once
#include <qpa/qplatformwindow.h>

class MyWindow : public QPlatformWindow
{
public:
    explicit MyWindow(QWindow *window);
    ~MyWindow() override;

    void setGeometry(const QRect &rect) override;
    void setVisible(bool visible) override;
    void setWindowTitle(const QString &title) override;
    void raise()  override;
    void lower()  override;
    bool isExposed() const override { return m_exposed; }

    WId winId() const override
        { return static_cast<WId>(reinterpret_cast<quintptr>(this)); }

    void requestActivateWindow() override;

private:
    bool m_exposed = false;
};
```

```cpp
// mywindow.cpp
#include "mywindow.h"
#include <qpa/qwindowsysteminterface.h>
#include <QDebug>

MyWindow::MyWindow(QWindow *window)
    : QPlatformWindow(window)
{
    qDebug() << "[MyWindow] created for" << window->title();
    // Register initial geometry with Qt's window system
    QWindowSystemInterface::handleGeometryChange(
        window, window->geometry());
}

MyWindow::~MyWindow()
{
    qDebug() << "[MyWindow] destroyed";
}

void MyWindow::setGeometry(const QRect &rect)
{
    QPlatformWindow::setGeometry(rect);
    QWindowSystemInterface::handleGeometryChange(window(), rect);
    qDebug() << "[MyWindow] setGeometry" << rect;
}

void MyWindow::setVisible(bool visible)
{
    m_exposed = visible;
    // Tell Qt the window is now exposed (or hidden)
    QWindowSystemInterface::handleExposeEvent(
        window(),
        visible ? QRegion(geometry()) : QRegion());
    qDebug() << "[MyWindow] setVisible" << visible;
}

void MyWindow::setWindowTitle(const QString &title)
{
    qDebug() << "[MyWindow] title:" << title;
}

void MyWindow::raise()  { qDebug() << "[MyWindow] raise";  }
void MyWindow::lower()  { qDebug() << "[MyWindow] lower";  }

void MyWindow::requestActivateWindow()
{
    QWindowSystemInterface::handleWindowActivated(window(), Qt::ActiveWindowFocusReason);
}
```

### 6.6 The Integration — `myintegration.h/.cpp`

```cpp
// myintegration.h
#pragma once
#include <qpa/qplatformintegration.h>
#include "myscreen.h"

class MyIntegration : public QPlatformIntegration
{
public:
    MyIntegration();
    ~MyIntegration() override;

    // Mandatory factory methods
    QPlatformWindow       *createPlatformWindow(QWindow *window) const override;
    QPlatformBackingStore *createPlatformBackingStore(QWindow *window) const override;
    QAbstractEventDispatcher *createEventDispatcher() const override;

    // Capability advertisement
    bool hasCapability(QPlatformIntegration::Capability cap) const override;

    // Optional: font database
    QPlatformFontDatabase *fontDatabase() const override;

    // Called once after construction — initialise screen list here
    void initialize() override;

private:
    MyScreen *m_screen = nullptr;
    mutable QPlatformFontDatabase *m_fontDatabase = nullptr;
};
```

```cpp
// myintegration.cpp
#include "myintegration.h"
#include "mywindow.h"
#include "mybackingstore.h"

#include <qpa/qplatformfontdatabase.h>
#include <QtGui/private/qgenericunixfontdatabase_p.h>  // or use QFontDatabase fallback
#include <QtCore/private/qeventdispatcher_unix_p.h>
#include <qpa/qwindowsysteminterface.h>
#include <QDebug>

MyIntegration::MyIntegration()
{
    qDebug() << "[MyIntegration] constructing";
}

MyIntegration::~MyIntegration()
{
    // Screen is owned by Qt after registerScreen(); do not delete manually
}

void MyIntegration::initialize()
{
    // Create our virtual screen and hand it to Qt
    m_screen = new MyScreen(1280, 720, 96);
    QWindowSystemInterface::handleScreenAdded(m_screen);
    qDebug() << "[MyIntegration] screen registered:"
             << m_screen->geometry();
}

QPlatformWindow *
MyIntegration::createPlatformWindow(QWindow *window) const
{
    return new MyWindow(window);
}

QPlatformBackingStore *
MyIntegration::createPlatformBackingStore(QWindow *window) const
{
    return new MyBackingStore(window);
}

QAbstractEventDispatcher *
MyIntegration::createEventDispatcher() const
{
    // On Unix: use the generic Unix dispatcher.
    // On Windows you would return a Windows-specific dispatcher.
    return createUnixEventDispatcher();
}

bool MyIntegration::hasCapability(
        QPlatformIntegration::Capability cap) const
{
    switch (cap) {
    case ThreadedPixmaps:   return true;
    case MultipleWindows:   return true;
    case NonFullScreenWindows: return true;
    default:
        return QPlatformIntegration::hasCapability(cap);
    }
}

QPlatformFontDatabase *MyIntegration::fontDatabase() const
{
    if (!m_fontDatabase)
        m_fontDatabase = new QGenericUnixFontDatabase();
    return m_fontDatabase;
}
```

### 6.7 The Plugin Entry Point — `mymain.cpp`

```cpp
// mymain.cpp
#include "myintegration.h"
#include <qpa/qplatformintegrationplugin.h>

// The plugin factory — Qt's plugin system calls create() with the key
class MyIntegrationPlugin : public QPlatformIntegrationPlugin
{
    Q_OBJECT
    // The string "myplugin" becomes the -platform argument
    Q_PLUGIN_METADATA(IID QPlatformIntegrationFactoryInterface_iid
                      FILE "myplugin.json")
public:
    QPlatformIntegration *create(const QString &system,
                                 const QStringList &paramList) override
    {
        Q_UNUSED(paramList)
        if (system.compare(QLatin1String("myplugin"),
                           Qt::CaseInsensitive) == 0)
            return new MyIntegration();
        return nullptr;
    }
};

#include "mymain.moc"
```

```json
// myplugin.json  (identifies available keys to Qt's plugin loader)
{
    "Keys": ["myplugin"]
}
```

---

## 7. Window Integration Example

This example shows a QWidget application that inspects its QPA layer and manually triggers
a repaint cycle through the backing store:

```cpp
// windowintegration.cpp — demonstrating QPA interactions from app code
#include <QApplication>
#include <QWidget>
#include <QPainter>
#include <QWindow>
#include <QBackingStore>
#include <QDebug>
#include <qpa/qplatformnativeinterface.h>

// A custom QWidget that queries QPA information
class QpaInfoWidget : public QWidget
{
    Q_OBJECT
public:
    explicit QpaInfoWidget(QWidget *parent = nullptr) : QWidget(parent)
    {
        setWindowTitle("QPA Information");
        resize(600, 400);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), Qt::white);

        // ---- ASCII diagram of the QPA stack for this window ----
        const QFont mono("Courier", 9);
        p.setFont(mono);
        p.setPen(Qt::black);

        QStringList diagram = {
            " ┌──────────────────────────────────┐",
            " │  QpaInfoWidget (QWidget)          │",
            " │  size: " + QString("%1x%2")
                .arg(width()).arg(height()).leftJustified(24) + "│",
            " └────────────────┬─────────────────┘",
            "                  │ backed by",
            " ┌────────────────▼─────────────────┐",
            " │  QWindow  (native handle)         │",
            " │  winId: " + QString("0x%1")
                .arg(windowHandle()
                     ? (quintptr)windowHandle()->winId() : 0, 8, 16, QLatin1Char('0'))
                .leftJustified(25) + "│",
            " └────────────────┬─────────────────┘",
            "                  │ QPA plugin",
            " ┌────────────────▼─────────────────┐",
            " │  Platform: " + qApp->platformName().leftJustified(22) + "│",
            " │  Screen: "  + (screen()
                ? screen()->name().leftJustified(23)
                : QString("(none)").leftJustified(23)) + "│",
            " │  DPR: " + QString::number(devicePixelRatioF(), 'f', 2).leftJustified(27) + "│",
            " └──────────────────────────────────┘",
        };

        int y = 30;
        for (const QString &line : diagram) {
            p.drawText(10, y, line);
            y += 16;
        }

        // Screen geometry info
        if (screen()) {
            p.setPen(Qt::darkBlue);
            p.drawText(10, y + 20,
                QString("Screen geometry: %1x%2 @ %3 Hz")
                    .arg(screen()->geometry().width())
                    .arg(screen()->geometry().height())
                    .arg(screen()->refreshRate(), 0, 'f', 1));
        }
    }

    void showEvent(QShowEvent *event) override
    {
        QWidget::showEvent(event);
        // Dump QPA capabilities to the console
        logQpaCapabilities();
    }

private:
    void logQpaCapabilities()
    {
        qDebug() << "=== QPA Capabilities ===";
        qDebug() << "Platform:" << qApp->platformName();
        const auto screens = qApp->screens();
        for (const QScreen *s : screens) {
            qDebug() << "  Screen:" << s->name()
                     << s->geometry()
                     << "@" << s->refreshRate() << "Hz"
                     << "DPR:" << s->devicePixelRatio();
        }
    }
};

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QpaInfoWidget w;
    w.show();
    return app.exec();
}
#include "windowintegration.moc"
```

---

## 8. Event Handling in QPA

Events flow from the platform plugin upward into Qt via `QWindowSystemInterface`. This is the
**only** correct way for a QPA plugin to inject events into Qt's event system.

```
  Native OS Event          QPA Plugin                Qt Event System
  ─────────────────        ──────────────────────    ──────────────────
  KeyPress (xcb)  ──────►  handleKeyEvent()      ──► QKeyEvent → widget
  MouseMove       ──────►  handleMouseEvent()    ──► QMouseEvent → widget
  Expose/Damage   ──────►  handleExposeEvent()   ──► QPaintEvent → widget
  Resize          ──────►  handleGeometryChange() ─► QResizeEvent → widget
  Close           ──────►  handleCloseEvent()    ──► QCloseEvent → widget
  Focus changed   ──────►  handleWindowActivated()─► QFocusEvent → widget
```

### 8.1 Injecting Events from a Custom QPA

```cpp
// Inside your QPA's event loop / input handler:
#include <qpa/qwindowsysteminterface.h>

void MyInputHandler::dispatchKeyPress(QWindow *target,
                                       int     nativeScanCode,
                                       int     nativeVirtualKey,
                                       Qt::Key qtKey,
                                       const QString &text)
{
    // All QWindowSystemInterface calls are thread-safe (queued internally)
    QWindowSystemInterface::handleKeyEvent(
        target,
        QEvent::KeyPress,
        qtKey,
        Qt::NoModifier,
        text,
        false,          // autoRepeat
        1               // count
    );
}

void MyInputHandler::dispatchMouseMove(QWindow *target,
                                        const QPointF &local,
                                        const QPointF &global,
                                        Qt::MouseButtons buttons)
{
    QWindowSystemInterface::handleMouseEvent(
        target,
        local,
        global,
        buttons,
        Qt::NoButton,
        QEvent::MouseMove
    );
}

void MyInputHandler::dispatchTouch(QWindow *target,
                                    const QList<QWindowSystemInterface::TouchPoint> &points)
{
    static QTouchDevice *device = nullptr;
    if (!device) {
        device = new QTouchDevice;
        device->setType(QTouchDevice::TouchScreen);
        device->setCapabilities(QTouchDevice::Position | QTouchDevice::Pressure);
        QWindowSystemInterface::registerTouchDevice(device);
    }
    QWindowSystemInterface::handleTouchEvent(target, device, points);
}
```

### 8.2 Receiving Native Events in Application Code

```cpp
// Intercept native events in application code (without writing a QPA plugin)
#include <QAbstractNativeEventFilter>
#include <QGuiApplication>

class MyNativeFilter : public QAbstractNativeEventFilter
{
public:
    bool nativeEventFilter(const QByteArray &eventType,
                           void *message,
                           qintptr *result) override
    {
#if defined(Q_OS_LINUX)
        if (eventType == "xcb_generic_event_t") {
            auto *ev = static_cast<xcb_generic_event_t *>(message);
            const uint8_t responseType = ev->response_type & ~0x80;
            if (responseType == XCB_BUTTON_PRESS) {
                qDebug() << "Raw XCB button press intercepted";
            }
        }
#elif defined(Q_OS_WIN)
        if (eventType == "windows_generic_MSG") {
            MSG *msg = static_cast<MSG *>(message);
            if (msg->message == WM_INPUT)
                qDebug() << "Raw HID input received";
        }
#endif
        return false; // false = let Qt continue processing
    }
};

// Registration in main():
//   MyNativeFilter filter;
//   app.installNativeEventFilter(&filter);
```

---

## 9. Backingstore and Painting

The backing store paint path in full detail:

```
  Qt Widget tree
       │
       │  QWidget::update() marks dirty region
       ▼
  QApplication event loop
       │
       │  processes QPaintEvent
       ▼
  QWidgetRepaintManager          (qtbase/src/widgets/kernel/)
       │
       │  calls QPlatformBackingStore::beginPaint(region)
       ▼
  QPainter paints onto paintDevice()   ← your QImage / surface
       │
       │  Qt flushes dirty rectangles
       ▼
  QPlatformBackingStore::flush()       ← you blit to the display
       │
       ├──► XCB: xcb_put_image / MIT-SHM
       ├──► Wayland: wl_surface_commit + wl_buffer
       ├──► Win32:  BitBlt / UpdateLayeredWindow
       └──► Custom: write to /dev/fb0 or DRM/KMS
```

### 9.1 Software Rendering with QRasterBackingStore

For maximum compatibility you can inherit from `QRasterBackingStore` (available in Qt 6) which
already manages the QImage for you:

```cpp
#include <QtGui/private/qrasterbackingstore_p.h>

class MyRasterBackingStore : public QRasterBackingStore
{
public:
    using QRasterBackingStore::QRasterBackingStore;

    void flush(QWindow *window,
               const QRegion &region,
               const QPoint  &offset) override
    {
        // The base class has already rendered the widget tree into a QImage.
        // toImage() gives us the complete rendered frame.
        const QImage frame = toImage();

        // Push dirty rectangles to hardware
        for (const QRect &r : region) {
            const QRect src = r.translated(offset);
            blitToFramebuffer(frame, src);
        }
    }

private:
    void blitToFramebuffer(const QImage &frame, const QRect &rect)
    {
        // Write scanlines to /dev/fb0 (simplified — no pitch/stride handling)
        qDebug() << "blitting" << rect << "to framebuffer";
    }
};
```

### 9.2 DRM/KMS Blit (Embedded Linux)

```cpp
// Conceptual: blitting a QImage to a DRM dumb buffer
#include <xf86drm.h>
#include <xf86drmMode.h>
#include <QImage>

void blitImageToDRM(int drmFd, uint32_t fbId, const QImage &src, const QRect &region)
{
    // Map the dumb buffer
    struct drm_mode_map_dumb mapRequest{};
    mapRequest.handle = /* buffer handle */0;
    drmIoctl(drmFd, DRM_IOCTL_MODE_MAP_DUMB, &mapRequest);

    uint8_t *dst = static_cast<uint8_t *>(
        mmap(nullptr, src.width() * src.height() * 4,
             PROT_WRITE, MAP_SHARED, drmFd, mapRequest.offset));

    // Copy dirty scanlines
    const int bytesPerLine = src.bytesPerLine();
    for (int y = region.top(); y <= region.bottom(); ++y) {
        const uint8_t *srcLine = src.constScanLine(y) + region.left() * 4;
        uint8_t       *dstLine = dst + y * src.width() * 4 + region.left() * 4;
        memcpy(dstLine, srcLine, region.width() * 4);
    }

    munmap(dst, src.width() * src.height() * 4);

    // Page flip
    drmModePageFlip(drmFd, /* crtc id */0, fbId, DRM_MODE_PAGE_FLIP_EVENT, nullptr);
}
```

---

## 10. Screen and Display Handling

### 10.1 Dynamic Screen Addition/Removal

```cpp
// QPA plugin: adding a new screen dynamically (e.g., hotplug HDMI)
#include <qpa/qwindowsysteminterface.h>

void MyPlatformPlugin::onDisplayConnected(int width, int height)
{
    auto *newScreen = new MyScreen(width, height, 96);
    QWindowSystemInterface::handleScreenAdded(newScreen);
    qDebug() << "Screen added:" << newScreen->name() << newScreen->geometry();
}

void MyPlatformPlugin::onDisplayDisconnected(MyScreen *screen)
{
    QWindowSystemInterface::handleScreenRemoved(screen);
    // screen is deleted by Qt after this call — do not access it
}

void MyPlatformPlugin::onDpiChanged(MyScreen *screen, qreal newDpi)
{
    // Notify Qt of a logical DPI change (triggers QScreen::logicalDotsPerInchChanged)
    QWindowSystemInterface::handleScreenLogicalDotsPerInchChange(
        screen, newDpi, newDpi);
}
```

### 10.2 Multi-Screen Queries from Application Code

```cpp
#include <QGuiApplication>
#include <QScreen>

void printScreenInfo()
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    qDebug() << "Total screens:" << screens.size();

    for (const QScreen *s : screens) {
        qDebug() << "─────────────────────────────────";
        qDebug() << "  Name:              " << s->name();
        qDebug() << "  Geometry:          " << s->geometry();
        qDebug() << "  Physical size (mm):" << s->physicalSize();
        qDebug() << "  Logical DPI:       " << s->logicalDotsPerInch();
        qDebug() << "  Physical DPI:      " << s->physicalDotsPerInch();
        qDebug() << "  Refresh rate:      " << s->refreshRate() << "Hz";
        qDebug() << "  Device pixel ratio:" << s->devicePixelRatio();
        qDebug() << "  Depth:             " << s->depth() << "bpp";
        qDebug() << "  Orientation:       " << s->orientation();
    }
}

// Moving a window to a specific screen
void moveWindowToScreen(QWidget *widget, int screenIndex)
{
    const QList<QScreen *> screens = QGuiApplication::screens();
    if (screenIndex < 0 || screenIndex >= screens.size())
        return;

    QScreen *targetScreen = screens.at(screenIndex);
    widget->windowHandle()->setScreen(targetScreen);
    widget->move(targetScreen->geometry().topLeft());
    qDebug() << "Moved to screen:" << targetScreen->name();
}
```

---

## 11. Advanced: OpenGL Integration

To support `QOpenGLContext` in a custom QPA, implement `QPlatformOpenGLContext`:

```cpp
// myglcontext.h
#pragma once
#include <qpa/qplatformopenglcontext.h>
#include <EGL/egl.h>

class MyGLContext : public QPlatformOpenGLContext
{
public:
    MyGLContext(const QSurfaceFormat &format,
                EGLDisplay display,
                EGLConfig  config);
    ~MyGLContext() override;

    QSurfaceFormat format() const override { return m_format; }
    bool  isValid()        const override { return m_context != EGL_NO_CONTEXT; }
    bool  isSharing()      const override { return false; }

    bool  makeCurrent(QPlatformSurface *surface) override;
    void  doneCurrent()                          override;
    void  swapBuffers(QPlatformSurface *surface) override;

    QFunctionPointer getProcAddress(const char *procName) override;

private:
    QSurfaceFormat m_format;
    EGLDisplay     m_display = EGL_NO_DISPLAY;
    EGLContext     m_context = EGL_NO_CONTEXT;
};
```

```cpp
// myglcontext.cpp
#include "myglcontext.h"
#include <QDebug>

MyGLContext::MyGLContext(const QSurfaceFormat &format,
                          EGLDisplay display, EGLConfig config)
    : m_format(format), m_display(display)
{
    const EGLint attribs[] = {
        EGL_CONTEXT_CLIENT_VERSION, format.majorVersion(),
        EGL_NONE
    };
    m_context = eglCreateContext(display, config, EGL_NO_CONTEXT, attribs);
    if (m_context == EGL_NO_CONTEXT)
        qWarning() << "[MyGLContext] eglCreateContext failed:" << eglGetError();
}

MyGLContext::~MyGLContext()
{
    if (m_context != EGL_NO_CONTEXT)
        eglDestroyContext(m_display, m_context);
}

bool MyGLContext::makeCurrent(QPlatformSurface *surface)
{
    EGLSurface eglSurface = static_cast<EGLSurface>(
        surface->surface()); // cast from your EGLSurface wrapper
    return eglMakeCurrent(m_display, eglSurface, eglSurface, m_context) == EGL_TRUE;
}

void MyGLContext::doneCurrent()
{
    eglMakeCurrent(m_display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT);
}

void MyGLContext::swapBuffers(QPlatformSurface *surface)
{
    EGLSurface eglSurface = static_cast<EGLSurface>(surface->surface());
    eglSwapBuffers(m_display, eglSurface);
}

QFunctionPointer MyGLContext::getProcAddress(const char *procName)
{
    return reinterpret_cast<QFunctionPointer>(eglGetProcAddress(procName));
}
```

Then in your `MyIntegration`:

```cpp
QPlatformOpenGLContext *
MyIntegration::createPlatformOpenGLContext(QOpenGLContext *context) const
{
    return new MyGLContext(context->format(), m_eglDisplay, m_eglConfig);
}

bool MyIntegration::hasCapability(Capability cap) const
{
    if (cap == OpenGL)       return true;
    if (cap == ThreadedOpenGL) return false; // depends on your EGL setup
    return QPlatformIntegration::hasCapability(cap);
}
```

---

## 12. Debugging QPA Plugins

### 12.1 Environment Variables

```bash
# List all found platform plugins and their paths
QT_DEBUG_PLUGINS=1 ./myapp 2>&1 | grep -E "(Found|Loading|platform)"

# Verbose QPA event logging (Qt 6)
QT_LOGGING_RULES="qt.qpa.*=true" ./myapp

# XCB-specific tracing
QT_XCB_DEBUG=1 ./myapp

# Wayland verbose
WAYLAND_DEBUG=1 ./myapp -platform wayland

# Show which platform was actually selected
QT_QPA_VERBOSE=1 ./myapp
```

### 12.2 Runtime Inspection

```cpp
#include <QGuiApplication>
#include <qpa/qplatformintegration.h>
#include <QtGui/private/qguiapplication_p.h>

void inspectQpaPlugin()
{
    const QPlatformIntegration *pi =
        QGuiApplicationPrivate::platformIntegration();

    if (!pi) {
        qDebug() << "No platform integration loaded!";
        return;
    }

    // Check which capabilities are supported
    auto cap = [&](QPlatformIntegration::Capability c, const char *name) {
        qDebug() << QString("  %-30s").arg(name)
                 << (pi->hasCapability(c) ? "YES" : "no");
    };

    qDebug() << "=== QPA Plugin Capabilities ===";
    cap(QPlatformIntegration::ThreadedPixmaps,    "ThreadedPixmaps");
    cap(QPlatformIntegration::OpenGL,             "OpenGL");
    cap(QPlatformIntegration::ThreadedOpenGL,     "ThreadedOpenGL");
    cap(QPlatformIntegration::MultipleWindows,    "MultipleWindows");
    cap(QPlatformIntegration::WindowManagement,   "WindowManagement");
    cap(QPlatformIntegration::NonFullScreenWindows,"NonFullScreenWindows");
}
```

### 12.3 Plugin Search Path Diagnostics

```cpp
#include <QLibraryInfo>
#include <QDir>

void showPluginSearchPaths()
{
    qDebug() << "Qt library path:"
             << QLibraryInfo::path(QLibraryInfo::LibrariesPath);
    qDebug() << "Plugin paths:";
    for (const QString &p : QCoreApplication::libraryPaths())
        qDebug() << "  " << p
                 << (QDir(p + "/platforms").exists() ? " [has /platforms]" : "");
}
```

### 12.4 ASCII: Plugin Discovery Flow

```
  Application startup
         │
         ▼
  QGuiApplication constructor
         │
         ├─ Read QT_QPA_PLATFORM env var
         ├─ Parse -platform argv
         ├─ Use compiled-in default
         │
         ▼
  For each path in QCoreApplication::libraryPaths():
  ┌──────────────────────────────────────────┐
  │  path/platforms/                         │
  │   ├─ libqxcb.so          ── check key    │
  │   ├─ libqwayland.so      ── check key    │
  │   ├─ libqoffscreen.so    ── check key    │
  │   └─ libqmyplugin.so     ── check key ◄──┼── "myplugin" matches!
  └──────────────────────────────────────────┘
         │
         ▼
  Load libqmyplugin.so
         │
         ▼
  Call QPlatformIntegrationPlugin::create("myplugin", params)
         │
         ▼
  MyIntegration object created
         │
         ▼
  MyIntegration::initialize() — registers screens
         │
         ▼
  QGuiApplication::exec() ─────────────────────────────►
```

---

## 13. Summary

Qt Platform Abstraction is the architectural backbone that makes Qt genuinely cross-platform.
Here is a concise recap of everything covered:

```
  ┌──────────────────────────────────────────────────────────────────┐
  │                    QPA — Big Picture                             │
  ├──────────────────────────────────────────────────────────────────┤
  │                                                                  │
  │  CONCEPT          DETAIL                                         │
  │  ─────────────    ──────────────────────────────────────────     │
  │  What is QPA?     A plugin interface replacing all #ifdefs       │
  │                   in Qt's GUI/Widgets layer.                     │
  │                                                                  │
  │  Key Classes      QPlatformIntegration   (root factory)          │
  │                   QPlatformWindow        (native window)         │
  │                   QPlatformBackingStore  (pixel buffer)          │
  │                   QPlatformScreen        (display info)          │
  │                   QPlatformOpenGLContext (GL surface)            │
  │                                                                  │
  │  Selection        -platform <name>  or  QT_QPA_PLATFORM=<name>   │
  │                   Must be set BEFORE QGuiApplication()           │
  │                                                                  │
  │  Built-in         xcb      → Linux/X11                           │
  │  Plugins          wayland  → Linux/Wayland compositor            │
  │                   windows  → Win32 / Direct2D                    │
  │                   cocoa    → macOS AppKit                        │
  │                   offscreen→ No display, memory rendering        │
  │                   minimal  → No display, no rendering            │
  │                                                                  │
  │  Custom Plugin    Implement:                                     │
  │  Steps            1. QPlatformScreen    (geometry, DPI)          │
  │                   2. QPlatformWindow    (native handle)          │
  │                   3. QPlatformBackingStore (flush to HW)         │
  │                   4. QPlatformIntegration (factory + caps)       │
  │                   5. Q_PLUGIN_METADATA with "Keys": ["name"]     │
  │                                                                  │
  │  Event Injection  QWindowSystemInterface::handle*()              │
  │                   (thread-safe; only correct entry point)        │
  │                                                                  │
  │  Native Handles   QPlatformNativeInterface (escape hatch)        │
  │                   winId() for HWND/xcb_window_t                  │
  │                                                                  │
  │  Debugging        QT_DEBUG_PLUGINS=1                             │
  │                   QT_LOGGING_RULES="qt.qpa.*=true"               │
  │                   QT_XCB_DEBUG=1  /  WAYLAND_DEBUG=1             │
  └──────────────────────────────────────────────────────────────────┘
```

### Key Takeaways

**Decoupling by design.** Qt's GUI layer never calls any OS API directly. Every OS interaction
is routed through a `QPlatform*` virtual function. This means adding support for a new
operating system or display subsystem requires only a new QPA plugin — not changes to Qt itself.

**Plugin selection is early and irreversible.** The QPA plugin is loaded during
`QGuiApplication` construction. It cannot be changed afterwards. Always set `QT_QPA_PLATFORM`
or the `-platform` flag before any Qt application object is created.

**`QWindowSystemInterface` is the event bridge.** A QPA plugin must never post events directly
into `QCoreApplication`. All input and window-system events must flow through
`QWindowSystemInterface::handle*()`. This keeps the threading model safe and ensures Qt's
internal state remains consistent.

**Capability flags matter.** Qt checks `hasCapability()` to decide whether to use hardware
acceleration, threaded rendering, or software fallbacks. Always advertise only capabilities
your plugin actually supports; lying causes subtle crashes and rendering artifacts.

**The escape hatch is `QPlatformNativeInterface`.** When application code genuinely needs a
native handle (an `HWND`, `wl_surface *`, `xcb_window_t`), use
`QGuiApplication::platformNativeInterface()`. Prefer this over `winId()` casts because it is
type-safe and documents the platform dependency clearly.

---

*Document covers Qt 5.15 / Qt 6.x QPA API. Private headers
(`<qpa/*.h>`, `<QtGui/private/*_p.h>`) are required for plugin development and are subject
to change between Qt minor versions.*