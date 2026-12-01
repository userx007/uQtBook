# 89. Qt on Embedded / EGLFS & Wayland

- **EGLFS** – architecture diagram, environment variable table, a minimal application, KMS/DRM JSON config, and a custom `QEglFSDeviceIntegration` plugin skeleton.
- **Qt Wayland Compositor** – multi-process architecture diagram, CMake/qmake setup, and a full `QWaylandCompositor` subclass with surface lifecycle management.
- **XDG Shell Protocol** – the request/configure/ack sequence diagram, a complete `XdgShellHandler` class, configure-event sending helpers, and a QML `ShellSurfaceItem` delegate.
- **Hardware Cursor Optimisation** – DRM cursor plane concept diagram, `drmModeSetCursor`/`drmModeMoveCursor` usage, a Wayland-side `HardwareCursorManager`, and an ASCII performance comparison chart.
- **Complete example** – a launch-script + `main.cpp` tying the compositor, QML shell, and client apps together.

---

## Table of Contents

1. [Introduction](#1-introduction)
2. [EGLFS – Single-App Framebuffer](#2-eglfs--single-app-framebuffer)
3. [Qt Wayland Compositor](#3-qt-wayland-compositor)
4. [XDG Shell Protocol](#4-xdg-shell-protocol)
5. [Hardware Cursor Optimisation](#5-hardware-cursor-optimisation)
6. [Putting It All Together – A Complete Example](#6-putting-it-all-together--a-complete-example)
7. [Summary](#7-summary)

---

## 1. Introduction

Deploying Qt applications on embedded Linux targets requires a different mindset from
desktop development. There is often no X11 server, no window manager, and limited GPU
memory. Qt addresses these constraints through two complementary mechanisms:

- **EGLFS** (EGL Full-Screen) – a platform plugin that renders a single Qt application
  directly to the hardware framebuffer via EGL/OpenGL ES, with zero compositor overhead.
- **Qt Wayland Compositor** – a Qt-based library that lets you build a full Wayland
  compositor (display server) in C++/QML, enabling multi-process, multi-window embedded
  shell environments.

Understanding when to use each is the first design decision:

```
  Single Application?          Multi-Application Shell?
  ┌────────────────────┐       ┌──────────────────────────────┐
  │  Use EGLFS         │       │  Use Qt Wayland Compositor   │
  │  • Zero overhead   │       │  • XDG-shell protocol        │
  │  • Direct EGL      │       │  • Per-process surfaces      │
  │  • HW cursor opt.  │       │  • IVI / custom shell ext.   │
  └────────────────────┘       └──────────────────────────────┘
```

Both backends share the same Qt API at the application level – only the platform plugin
and compositor layer differ.

---

## 2. EGLFS – Single-App Framebuffer

### 2.1 Architecture

EGLFS bypasses any display server entirely. Qt's `eglfs` platform plugin calls into a
*device integration* back-end (KMS/DRM, Mali, i.MX, RPi, etc.) which:

1. Opens the DRM device and allocates a GBM (Generic Buffer Management) surface.
2. Creates an EGL `PbufferSurface` or `WindowSurface` bound to the display.
3. Hands the native handle to Qt's OpenGL context machinery.

```
  ┌──────────────────────────────────────────────────────┐
  │                  Qt Application                      │
  │   QWindow / QQuickView / QPainter                    │
  └───────────────────┬──────────────────────────────────┘
                      │  Qt Platform Abstraction (QPA)
  ┌───────────────────▼──────────────────────────────────┐
  │           -platform eglfs                            │
  │   QEglFSWindow  ──►  QEglFSIntegration               │
  └───────────────────┬──────────────────────────────────┘
                      │
  ┌───────────────────▼──────────────────────────────────┐
  │      Device Integration (eglfs_kms_egldevice, etc.)  │
  │   GBM surface  ──►  KMS/DRM  ──►  Hardware display   │
  └──────────────────────────────────────────────────────┘
```

### 2.2 Environment Variables

EGLFS is configured entirely through environment variables or a JSON config file,
which is crucial on headless embedded targets:

| Variable                          | Purpose                                       |
|-----------------------------------|-----------------------------------------------|
| `QT_QPA_PLATFORM=eglfs`           | Select EGLFS plugin                           |
| `QT_QPA_EGLFS_WIDTH`              | Override screen width (pixels)                |
| `QT_QPA_EGLFS_HEIGHT`             | Override screen height (pixels)               |
| `QT_QPA_EGLFS_PHYSICAL_WIDTH`     | Physical width in mm (DPI calculation)        |
| `QT_QPA_EGLFS_PHYSICAL_HEIGHT`    | Physical height in mm                         |
| `QT_QPA_EGLFS_DEPTH`              | Colour depth (default 32)                     |
| `QT_QPA_EGLFS_HIDECURSOR`         | Hide the mouse cursor (1 = hide)              |
| `QT_QPA_EGLFS_KMS_CONFIG`         | Path to KMS JSON configuration file           |
| `QT_QPA_EGLFS_FORCEVSYNC`         | Force VSync (1 = on)                          |
| `QT_QPA_EGLFS_INTEGRATION`        | Override device integration plugin name       |

### 2.3 Minimal EGLFS Application

```cpp
// main_eglfs.cpp
// Build:  qmake && make
// Run:    QT_QPA_PLATFORM=eglfs ./myapp

#include <QGuiApplication>
#include <QQuickView>
#include <QSurfaceFormat>

int main(int argc, char *argv[])
{
    // 1. Request OpenGL ES 2 context – mandatory on most embedded SoCs
    QSurfaceFormat fmt;
    fmt.setRenderableType(QSurfaceFormat::OpenGLES);
    fmt.setVersion(2, 0);
    fmt.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
    fmt.setSwapInterval(1);          // enable VSync
    QSurfaceFormat::setDefaultFormat(fmt);

    QGuiApplication app(argc, argv);

    QQuickView view;
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.setSource(QUrl("qrc:/main.qml"));
    view.showFullScreen();           // EGLFS is always full-screen

    return app.exec();
}
```

### 2.4 KMS/DRM JSON Configuration

For multi-display or rotation, provide a KMS config:

```json
// /etc/qt-eglfs-kms.json
{
    "device": "/dev/dri/card0",
    "hwcursor": true,
    "pbuffers": true,
    "outputs": [
        {
            "name": "HDMI1",
            "mode": "1920x1080",
            "format": "argb8888",
            "rotate": 0,
            "primary": true
        },
        {
            "name": "DSI0",
            "mode": "800x480",
            "format": "argb8888",
            "rotate": 90,
            "primary": false
        }
    ]
}
```

Load it at runtime:

```bash
export QT_QPA_EGLFS_KMS_CONFIG=/etc/qt-eglfs-kms.json
./myapp -platform eglfs
```

### 2.5 Custom Device Integration Plugin

When the built-in KMS integration does not match your SoC, write your own:

```cpp
// mydevice_integration.h
#pragma once
#include <QtEglFSDeviceIntegration/private/qeglfsdeviceintegration_p.h>

class MyDeviceIntegration : public QEglFSDeviceIntegration
{
public:
    // Called once at startup; open DRM, initialise GPU
    void platformInit() override;

    // Return the EGLDisplay for your hardware
    EGLDisplay createDisplay(EGLNativeDisplayType nativeDisplay) override;

    // Return the EGLNativeWindowType for your framebuffer
    EGLNativeWindowType createNativeWindow(
            QPlatformWindow *platformWindow,
            const QSize &size,
            const QSurfaceFormat &format) override;

    // Screen geometry reported to Qt
    QSize screenSize() const override { return {1920, 1080}; }
    QSizeF physicalScreenSize() const override { return {527, 296}; } // mm

    // Swap the front/back buffers
    bool presentBuffer(QPlatformSurface *surface) override;

    // Hardware cursor support
    bool hasCapability(QPlatformIntegration::Capability cap) const override;
    void setMouseCursor(QPlatformCursor *cursor,
                        const QPoint &pos) override;
};

// mydevice_integration.cpp  (selected methods)
void MyDeviceIntegration::platformInit()
{
    // Open DRM device
    m_drmFd = open("/dev/dri/card0", O_RDWR | O_CLOEXEC);
    Q_ASSERT(m_drmFd >= 0);

    // Find connected connector + preferred mode
    drmModeRes *res = drmModeGetResources(m_drmFd);
    // ... (iterate connectors, pick mode, allocate CRTC)
    drmModeFreeResources(res);
}

// Register the plugin
class MyDeviceIntegrationPlugin : public QEglFSDeviceIntegrationPlugin
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID QEglFSDeviceIntegrationFactoryInterface_iid
                      FILE "mydevice.json")
public:
    QEglFSDeviceIntegration *create(const QString &) override
    {
        return new MyDeviceIntegration;
    }
};
```

---

## 3. Qt Wayland Compositor

### 3.1 Wayland Architecture Overview

```
  ┌─────────────────────────────────────────────────────────────┐
  │              Wayland Compositor Process (your app)          │
  │                                                             │
  │  ┌───────────────┐  ┌─────────────────┐  ┌───────────────┐  │
  │  │ WaylandOutput │  │WaylandCompositor│  │  QML Shell UI │  │
  │  │  (display)    │  │  (C++ core)     │  │  (layout/fx)  │  │
  │  └───────┬───────┘  └───────┬─────────┘  └───────┬───────┘  │
  │          └──────────────────┴────────────────────┘          │
  │                        Wayland Protocol                     │
  │         wl_compositor  wl_seat  xdg_wm_base  ...            │
  └──────────────────────────────┬──────────────────────────────┘
                                 │  UNIX domain socket
              ┌──────────────────┼──────────────────┐
              │                  │                  │
   ┌──────────▼──────┐  ┌────────▼────────┐  ┌──────▼──────────┐
   │  Client App A   │  │  Client App B   │  │  Client App C   │
   │  (Qt/GTK/etc.)  │  │  (Qt/GTK/etc.)  │  │  (Qt/GTK/etc.)  │
   └─────────────────┘  └─────────────────┘  └─────────────────┘
```

### 3.2 Project Setup (CMake / qmake)

```cmake
# CMakeLists.txt
find_package(Qt6 REQUIRED COMPONENTS
    Core Gui Qml Quick WaylandCompositor)

qt_add_executable(mycompositor
    main.cpp
    compositor.cpp  compositor.h
    xdgshell.cpp    xdgshell.h
)

target_link_libraries(mycompositor PRIVATE
    Qt6::Core
    Qt6::Gui
    Qt6::Qml
    Qt6::Quick
    Qt6::WaylandCompositor
)
```

```pro
# compositor.pro  (qmake)
QT += waylandcompositor quick qml
CONFIG += wayland-scanner
WAYLANDSERVERSOURCES += protocols/xdg-shell.xml
SOURCES += main.cpp compositor.cpp xdgshell.cpp
HEADERS += compositor.h xdgshell.h
```

### 3.3 Core Compositor Class

```cpp
// compositor.h
#pragma once
#include <QtWaylandCompositor/QWaylandCompositor>
#include <QtWaylandCompositor/QWaylandSurface>
#include <QtWaylandCompositor/QWaylandOutput>
#include <QtWaylandCompositor/QWaylandSeat>
#include <QList>
#include <QObject>

class XdgShellHandler;   // forward declaration

class MyCompositor : public QWaylandCompositor
{
    Q_OBJECT
public:
    explicit MyCompositor(QObject *parent = nullptr);

    // Call after construction to create outputs, seats, shell extensions
    void create() override;

    // Expose surfaces to QML
    Q_PROPERTY(QList<QWaylandSurface*> surfaces
               READ surfaces NOTIFY surfacesChanged)
    QList<QWaylandSurface*> surfaces() const { return m_surfaces; }

signals:
    void surfacesChanged();
    void surfaceCreated(QWaylandSurface *surface);

private slots:
    void onSurfaceCreated(QWaylandSurface *surface);
    void onSurfaceDestroyed();

private:
    XdgShellHandler   *m_xdgShell  = nullptr;
    QWaylandOutput    *m_output    = nullptr;
    QList<QWaylandSurface*> m_surfaces;
};
```

```cpp
// compositor.cpp
#include "compositor.h"
#include "xdgshell.h"
#include <QtWaylandCompositor/QWaylandOutput>
#include <QtWaylandCompositor/QWaylandOutputMode>
#include <QGuiApplication>
#include <QScreen>

MyCompositor::MyCompositor(QObject *parent)
    : QWaylandCompositor(parent)
{
}

void MyCompositor::create()
{
    // 1. Create the Wayland output (maps to a physical screen)
    QWaylandOutputMode mode(QGuiApplication::primaryScreen()->size(),
                            60000 /* mHz refresh rate */);
    m_output = new QWaylandOutput(this, nullptr);
    m_output->addMode(mode, /*preferred=*/true);
    m_output->setCurrentMode(mode);

    // 2. Attach the XDG-shell extension (see Section 4)
    m_xdgShell = new XdgShellHandler(this);

    // 3. Let QWaylandCompositor initialise all protocols
    QWaylandCompositor::create();

    // 4. Connect surface lifecycle signals
    connect(this, &QWaylandCompositor::surfaceCreated,
            this, &MyCompositor::onSurfaceCreated);
}

void MyCompositor::onSurfaceCreated(QWaylandSurface *surface)
{
    connect(surface, &QWaylandSurface::surfaceDestroyed,
            this,    &MyCompositor::onSurfaceDestroyed);
    m_surfaces.append(surface);
    emit surfacesChanged();
    emit surfaceCreated(surface);
}

void MyCompositor::onSurfaceDestroyed()
{
    auto *surface = qobject_cast<QWaylandSurface*>(sender());
    m_surfaces.removeAll(surface);
    emit surfacesChanged();
}
```

---

## 4. XDG Shell Protocol

### 4.1 What Is XDG Shell?

`xdg-shell` is the standard Wayland protocol extension that gives surfaces
"toplevel" (normal window) or "popup" (context menu / tooltip) semantics.
Without it, client surfaces have no title, no move/resize negotiation, and
no close request. Qt Wayland Compositor exposes it through
`QWaylandXdgShell` and `QWaylandXdgToplevel`.

```
  Client side (wayland-client)       Compositor side (wayland-server)
  ────────────────────────────       ──────────────────────────────────
  xdg_wm_base                   ←→  QWaylandXdgShell
    └── xdg_surface              ←→  QWaylandXdgSurface
          ├── xdg_toplevel       ←→  QWaylandXdgToplevel
          └── xdg_popup          ←→  QWaylandXdgPopup
```

### 4.2 XDG Shell Handler

```cpp
// xdgshell.h
#pragma once
#include <QtWaylandCompositor/QWaylandXdgShell>
#include <QtWaylandCompositor/QWaylandXdgToplevel>
#include <QObject>
#include <QMap>

class MyCompositor;

// Wraps a single toplevel window with its state
struct ToplevelWindow {
    QWaylandXdgSurface   *xdgSurface  = nullptr;
    QWaylandXdgToplevel  *toplevel    = nullptr;
    QSize                 windowSize;
    QString               appId;
    QString               title;
};

class XdgShellHandler : public QObject
{
    Q_OBJECT
public:
    explicit XdgShellHandler(MyCompositor *compositor);

    const QList<ToplevelWindow*>& windows() const { return m_windows; }

signals:
    void toplevelAdded(ToplevelWindow *win);
    void toplevelRemoved(ToplevelWindow *win);

private slots:
    void onXdgSurfaceCreated(QWaylandXdgSurface *xdgSurface);
    void onToplevelCreated(QWaylandXdgToplevel *toplevel,
                           QWaylandXdgSurface *xdgSurface);
    void onToplevelDestroyed(ToplevelWindow *win);
    void onTitleChanged(ToplevelWindow *win);
    void onAppIdChanged(ToplevelWindow *win);

private:
    QWaylandXdgShell         *m_shell;
    QList<ToplevelWindow*>    m_windows;
    QMap<QWaylandXdgToplevel*, ToplevelWindow*> m_toplevelMap;
};
```

```cpp
// xdgshell.cpp
#include "xdgshell.h"
#include "compositor.h"
#include <QtWaylandCompositor/QWaylandXdgShell>
#include <QtWaylandCompositor/QWaylandXdgSurface>
#include <QtWaylandCompositor/QWaylandXdgToplevel>
#include <QDebug>

XdgShellHandler::XdgShellHandler(MyCompositor *compositor)
    : QObject(compositor)
{
    m_shell = new QWaylandXdgShell(compositor);

    // Fired when a client calls xdg_wm_base_get_xdg_surface()
    connect(m_shell, &QWaylandXdgShell::xdgSurfaceCreated,
            this,    &XdgShellHandler::onXdgSurfaceCreated);

    // Fired when a client calls xdg_surface_get_toplevel()
    connect(m_shell, &QWaylandXdgShell::toplevelCreated,
            this,    &XdgShellHandler::onToplevelCreated);
}

void XdgShellHandler::onXdgSurfaceCreated(QWaylandXdgSurface *xdgSurface)
{
    qDebug() << "[XDG] xdg_surface created for client"
             << xdgSurface->surface()->client()->processId();
}

void XdgShellHandler::onToplevelCreated(QWaylandXdgToplevel *toplevel,
                                        QWaylandXdgSurface  *xdgSurface)
{
    auto *win = new ToplevelWindow;
    win->xdgSurface = xdgSurface;
    win->toplevel   = toplevel;
    m_windows.append(win);
    m_toplevelMap[toplevel] = win;

    // --- Send initial configure: maximised, 1920x1080 ----------
    // The compositor MUST call sendConfigure() before the client
    // commits its first buffer.  Sending size (0,0) means "choose
    // whatever size you like".
    toplevel->sendConfigure({0, 0},
        {QWaylandXdgToplevel::State::ActivatedState,
         QWaylandXdgToplevel::State::MaximizedState});

    // --- Property change notifications --------------------------
    connect(toplevel, &QWaylandXdgToplevel::titleChanged, this, [this, win]() {
        win->title = win->toplevel->title();
        emit toplevelAdded(win);        // refresh QML model
    });

    connect(toplevel, &QWaylandXdgToplevel::appIdChanged, this, [this, win]() {
        win->appId = win->toplevel->appId();
        qDebug() << "[XDG] App ID:" << win->appId;
    });

    // --- Close request from client ------------------------------
    connect(toplevel, &QWaylandXdgToplevel::startResize, this,
            [this, win](QWaylandSeat *seat,
                        Qt::Edges edges) {
        Q_UNUSED(seat); Q_UNUSED(edges);
        qDebug() << "[XDG] Resize requested";
    });

    // --- Surface destroyed --------------------------------------
    connect(xdgSurface->surface(), &QWaylandSurface::surfaceDestroyed,
            this, [this, win]() { onToplevelDestroyed(win); });

    emit toplevelAdded(win);
}

void XdgShellHandler::onToplevelDestroyed(ToplevelWindow *win)
{
    m_windows.removeAll(win);
    m_toplevelMap.remove(win->toplevel);
    emit toplevelRemoved(win);
    delete win;
}
```

### 4.3 Sending Compositor-Side Configure Events

The XDG protocol is driven by a request/configure/ack cycle:

```
  Compositor                    Client
  ──────────                    ──────
  sendConfigure(size, states) ──────►  xdg_toplevel::configure
                                       xdg_surface::configure
                               ◄──────  xdg_surface_ack_configure(serial)
                               ◄──────  wl_surface_commit (with new buffer)
                 frameStarted()
                 redraw scene
```

```cpp
// Handling resize from the shell UI (e.g., user drags resize handle)
void MyCompositor::resizeToplevel(QWaylandXdgToplevel *toplevel,
                                  const QSize &newSize)
{
    // Send configure – client will ack and re-render
    toplevel->sendConfigure(newSize,
        {QWaylandXdgToplevel::State::ActivatedState});
}

// Handling close request (e.g., user clicks "X" button in shell UI)
void MyCompositor::closeToplevel(QWaylandXdgToplevel *toplevel)
{
    toplevel->sendClose();
}
```

### 4.4 Rendering Surfaces in QML

```qml
// CompositorWindow.qml
import QtQuick
import QtWayland.Compositor
import QtWayland.Compositor.XdgShell

WaylandCompositor {
    id: compositor

    WaylandOutput {
        sizeFollowsWindow: true
        window: Window {
            id: outputWindow
            width:  1920
            height: 1080
            visible: true

            // Stack of client surfaces
            Repeater {
                model: shellSurfaceModel    // QAbstractListModel fed from C++

                delegate: ShellSurfaceItem {
                    id: surfaceItem
                    shellSurface: model.shellSurface

                    // Auto-maximise every window on embedded
                    Component.onCompleted: {
                        surfaceItem.x = 0
                        surfaceItem.y = 0
                        surfaceItem.width  = outputWindow.width
                        surfaceItem.height = outputWindow.height
                    }

                    // Forward touch/mouse input back to the client
                    focusOnClick: true
                    sendKeyboardFocusToSurface: true
                }
            }
        }
    }

    XdgShell {
        onToplevelCreated: (toplevel, xdgSurface) => {
            shellSurfaceModel.addSurface(toplevel)
        }
    }
}
```

---

## 5. Hardware Cursor Optimisation

### 5.1 Why It Matters

On embedded SoCs with a small GPU, re-compositing the entire framebuffer every frame
just to move a cursor by a few pixels wastes memory bandwidth and prevents smooth 60 Hz
rendering of background content. The DRM subsystem solves this with a dedicated
*hardware cursor plane* – a small (typically 64×64) hardware overlay positioned by the
CRTC without touching the main framebuffer.

```
  Framebuffer (main plane)          Hardware cursor plane
  ┌─────────────────────────┐       ┌───────┐
  │                         │       │  ✛    │  <-- ARGB32 64x64 sprite
  │   Application content   │   +   │       │      positioned by CRTC
  │   (rendered once/frame) │       └───────┘
  │                         │           │
  └─────────────────────────┘           │ DRM CRTC blends at scanout
              │                         │
              └──────────┬──────────────┘
                         ▼
                  Physical display
                 (no GPU composite)
```

### 5.2 Enabling Hardware Cursor in EGLFS

Hardware cursor is enabled by default in the KMS/DRM device integration when a
compatible cursor plane is detected. To explicitly control it:

```cpp
// In your QEglFSDeviceIntegration subclass:
bool MyDeviceIntegration::hasCapability(
        QPlatformIntegration::Capability cap) const
{
    if (cap == QPlatformIntegration::ThreadedPixmaps)
        return true;
    if (cap == QPlatformIntegration::OpenGL)
        return true;
    // Advertise hardware cursor support to Qt
    if (cap == QPlatformIntegration::ThreadedOpenGL)
        return true;
    return QEglFSDeviceIntegration::hasCapability(cap);
}

// Upload cursor sprite to DRM cursor plane
void MyDeviceIntegration::setMouseCursor(
        QPlatformCursor * /*cursor*/,
        const QPoint &hotspot)
{
    // Create a 64x64 ARGB32 dumb buffer for the cursor
    struct drm_mode_create_dumb createDumb {};
    createDumb.width  = 64;
    createDumb.height = 64;
    createDumb.bpp    = 32;
    ioctl(m_drmFd, DRM_IOCTL_MODE_CREATE_DUMB, &createDumb);

    // Map and write cursor pixels
    struct drm_mode_map_dumb mapDumb {};
    mapDumb.handle = createDumb.handle;
    ioctl(m_drmFd, DRM_IOCTL_MODE_MAP_DUMB, &mapDumb);
    uint32_t *pixels = static_cast<uint32_t*>(
        mmap(nullptr, createDumb.size, PROT_WRITE, MAP_SHARED,
             m_drmFd, mapDumb.offset));

    // Draw a simple arrow cursor (ASCII art of what the 64x64 sprite looks like):
    //
    //  .*            row 0
    //  ..*           row 1
    //  ...*          row 2
    //  ....*         row 3
    //  .....         row 4
    //  ...**         row 5  (tail)
    //  ..*           ...
    //
    // In practice you would load a PNG; here we stamp a white pixel at [0,0]
    // as a minimal demonstration.
    memset(pixels, 0, createDumb.size);   // fully transparent
    pixels[0] = 0xFFFFFFFF;              // single white pixel at origin

    munmap(pixels, createDumb.size);

    // Tell the CRTC to use this buffer as the hardware cursor
    drmModeSetCursor(m_drmFd, m_crtcId,
                     createDumb.handle, 64, 64);

    // Position it
    drmModeMoveCursor(m_drmFd, m_crtcId,
                      m_cursorPos.x() - hotspot.x(),
                      m_cursorPos.y() - hotspot.y());
}
```

### 5.3 Updating Cursor Position Without Redraw

The key optimisation is `drmModeMoveCursor` – it repositions the sprite in the
CRTC hardware registers during the blanking interval, costing ~0% GPU time:

```cpp
// Called from Qt's input thread on every mouse move event
void MyDeviceIntegration::moveCursor(const QPoint &globalPos)
{
    m_cursorPos = globalPos;

    // This IOCTL is asynchronous and extremely cheap (<1 µs)
    drmModeMoveCursor(m_drmFd, m_crtcId,
                      globalPos.x() - m_cursorHotspot.x(),
                      globalPos.y() - m_cursorHotspot.y());
}
```

### 5.4 Hardware Cursor in a Wayland Compositor

Wayland clients set their own cursor surfaces via `wl_pointer::set_cursor`. The
compositor can either:

- **Software path**: blend the cursor surface into the scene during composition
  (simple but wastes GPU).
- **Hardware path**: upload the client-provided cursor buffer to the DRM cursor
  plane.

```cpp
// In your compositor's seat/pointer handler:
#include <QtWaylandCompositor/QWaylandSeat>
#include <QtWaylandCompositor/QWaylandPointer>
#include <QtWaylandCompositor/QWaylandView>

class HardwareCursorManager : public QObject
{
    Q_OBJECT
public:
    explicit HardwareCursorManager(QWaylandSeat *seat,
                                   int drmFd,
                                   uint32_t crtcId,
                                   QObject *parent = nullptr)
        : QObject(parent), m_drmFd(drmFd), m_crtcId(crtcId)
    {
        // When a client changes the pointer cursor image:
        connect(seat->pointer(), &QWaylandPointer::cursorSurfaceRequest,
                this, &HardwareCursorManager::onCursorSurfaceChanged);
    }

private slots:
    void onCursorSurfaceChanged(QWaylandSurface *cursorSurface,
                                int hotspotX, int hotspotY)
    {
        if (!cursorSurface) {
            // Client requested hidden cursor
            drmModeSetCursor(m_drmFd, m_crtcId, 0, 0, 0);
            return;
        }

        m_hotspot = {hotspotX, hotspotY};

        // Access the client's wl_buffer content
        QWaylandBufferRef buf = cursorSurface->bufferRef();
        if (!buf.hasBuffer()) return;

        // For SHM buffers: copy pixels to a DRM dumb buffer
        if (buf.bufferFormatIsShm()) {
            uploadShmCursorToDrm(buf);
        }
        // For DMA-BUF buffers: use drmModeSetCursor2 with fb handle
        // (omitted for brevity)
    }

    void uploadShmCursorToDrm(const QWaylandBufferRef &buf)
    {
        // buf.image() gives a QImage view into the shared memory
        QImage img = buf.image();
        QImage cursor64 = img.scaled(64, 64,
                                     Qt::KeepAspectRatio,
                                     Qt::SmoothTransformation)
                            .convertToFormat(QImage::Format_ARGB32);

        // (Re-)create dumb buffer and upload – same pattern as §5.2
        // uploadDumbBuffer(cursor64.bits(), cursor64.sizeInBytes());
        Q_UNUSED(cursor64);
    }

    int      m_drmFd;
    uint32_t m_crtcId;
    QPoint   m_hotspot;
};
```

### 5.5 Cursor Performance Comparison (ASCII chart)

```
  GPU time per frame (1920×1080 @ 60 Hz, cursor moving every frame)

  Method                │ GPU time  │ Memory bandwidth
  ──────────────────────┼───────────┼──────────────────
  Full repaint (naive)  │▓▓▓▓▓▓▓▓▓▓ │ 8.3 MB/frame
  SW cursor overlay     │▓▓▓▓▓▓     │ 5.1 MB/frame
  HW cursor plane       │▓          │ 0.05 MB/frame
  ──────────────────────┴───────────┴──────────────────
  (▓ = ~0.5 ms GPU time)
```

---

## 6. Putting It All Together – A Complete Example

This section shows a minimal but complete embedded shell using Qt Wayland
Compositor running on EGLFS with a hardware cursor.

### 6.1 System Architecture

```
  ┌─────────────────────────────────────────────────────────┐
  │          compositor process  (runs on EGLFS)            │
  │                                                         │
  │  main.cpp                                               │
  │    │                                                    │
  │    ├── MyCompositor (QWaylandCompositor)                │
  │    │     ├── QWaylandOutput  ──► EGLFS window           │
  │    │     ├── XdgShellHandler ──► xdg_wm_base            │
  │    │     └── HardwareCursorManager                      │
  │    │                                                    │
  │    └── QQuickView (CompositorWindow.qml)                │
  │          └── ShellSurfaceItem × N                       │
  └──────────────────────────┬──────────────────────────────┘
                             │  $WAYLAND_DISPLAY
              ┌──────────────┼────────────────┐
              │              │                │
  ┌───────────▼───┐  ┌───────▼──────┐  ┌──────▼─────────┐
  │  Qt app A     │  │  Qt app B    │  │  Qt app C      │
  │  -platform    │  │  -platform   │  │  -platform     │
  │  wayland      │  │  wayland     │  │  wayland       │
  └───────────────┘  └──────────────┘  └────────────────┘
```

### 6.2 main.cpp

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQuickView>
#include <QSurfaceFormat>
#include "compositor.h"

int main(int argc, char *argv[])
{
    // EGLFS + OpenGL ES surface format
    QSurfaceFormat fmt;
    fmt.setRenderableType(QSurfaceFormat::OpenGLES);
    fmt.setVersion(2, 0);
    fmt.setSwapBehavior(QSurfaceFormat::DoubleBuffer);
    fmt.setSwapInterval(1);
    QSurfaceFormat::setDefaultFormat(fmt);

    // The compositor itself is a Qt application running on EGLFS
    // Client apps connect via $WAYLAND_DISPLAY socket
    QGuiApplication app(argc, argv);

    MyCompositor compositor;
    compositor.create();        // sets up Wayland socket, extensions

    QQuickView view;
    view.rootContext()->setContextProperty("compositor", &compositor);
    view.setSource(QUrl("qrc:/CompositorWindow.qml"));
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.showFullScreen();

    return app.exec();
}
```

### 6.3 Launch Script

```bash
#!/bin/sh
# launch_compositor.sh  – typical embedded startup script

# Tell Qt to use EGLFS for the compositor itself
export QT_QPA_PLATFORM=eglfs
export QT_QPA_EGLFS_KMS_CONFIG=/etc/qt-eglfs-kms.json

# The Wayland socket name
export WAYLAND_DISPLAY=wayland-0

# Start the compositor
./compositor &
COMPOSITOR_PID=$!

# Give it a moment to open the socket
sleep 0.5

# Launch client applications using the Wayland backend
QT_QPA_PLATFORM=wayland ./app_a &
QT_QPA_PLATFORM=wayland ./app_b &
QT_QPA_PLATFORM=wayland ./app_c &

wait $COMPOSITOR_PID
```

---

## 7. Summary

| Feature | EGLFS | Qt Wayland Compositor |
|---|---|---|
| **Use case** | Single-app kiosk / instrument cluster | Multi-app embedded shell / IVI |
| **Protocol** | Direct EGL → KMS/DRM | Wayland (xdg-shell, IVI-shell, …) |
| **Process model** | One process, one surface | One compositor + N client processes |
| **Input handling** | libinput via QPA | wl_seat forwarded to focused surface |
| **GPU overhead** | Minimal (direct flip) | Low (scene-graph composition) |
| **HW cursor** | `drmModeSetCursor` / `drmModeMoveCursor` | Upload client cursor buffer to DRM plane |
| **Qt module** | `qt-eglfs` (built-in QPA) | `Qt6::WaylandCompositor` |
| **Config** | Environment variables / KMS JSON | C++ `QWaylandCompositor` subclass |

**Key takeaways:**

- Use **EGLFS** when one Qt application owns the display exclusively. Configure via
  `QT_QPA_EGLFS_KMS_CONFIG` for multi-screen or rotation needs.
- Use **Qt Wayland Compositor** when multiple independent processes need independent
  windows. Implement `QWaylandXdgShell` to support the standard `xdg-shell` protocol.
- Always implement the **XDG configure/ack cycle** correctly; missing `sendConfigure`
  before the first buffer commit is the most common compositor bug.
- **Hardware cursor** is the single highest-value optimisation for embedded displays:
  `drmModeMoveCursor` repositions the cursor in hardware at scanout time with
  negligible CPU/GPU cost.
- The `QEglFSDeviceIntegration` plugin system allows full portability across SoC
  families without changing application code.

---

*Document covers Qt 6.5+ / Wayland 1.20+ / Linux kernel 5.15+ DRM/KMS API.*