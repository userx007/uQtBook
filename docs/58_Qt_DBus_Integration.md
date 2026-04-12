# 58. Qt D-Bus Integration

**Architecture & Concepts** — ASCII diagram of the bus topology, message types, and core terminology table (bus name, object path, interface, method, signal, property).

**Core Classes Covered:**
- `QDBusConnection` — session vs. system bus, registering services and objects
- `QDBusInterface` — synchronous proxy calls with `call()` and `QDBusReply<T>`, including a live NetworkManager example
- `QDBusAdaptor` — full hand-written adaptor pattern with `MyService` / `MyServiceAdaptor` pair showing the bridge design
- `QDBusPendingCall` / `QDBusPendingCallWatcher` — async call flow with watcher and modern lambda patterns
- `QDBusError` — comprehensive error type switching and `sendErrorReply()` from the service side
- D-Bus Properties — via `org.freedesktop.DBus.Properties` and the convenient `iface.property()` shortcut

**Tooling** — `qdbusxml2cpp` workflow with full introspection XML, shell commands for generating adaptors and proxies, and CMake integration via `qt6_add_dbus_adaptor`.

**Real-World Examples** — NetworkManager active connections, PulseAudio volume control, and systemd unit state watching.

**Best Practices** — naming conventions, bus selection rules, performance (async-first), security (PolicyKit), service activation `.service` files, and debugging commands (`qdbus`, `dbus-monitor`, `d-feet`).


## Table of Contents

1. [Introduction to D-Bus](#1-introduction-to-d-bus)
2. [D-Bus Architecture and Concepts](#2-d-bus-architecture-and-concepts)
3. [Qt D-Bus Module Setup](#3-qt-d-bus-module-setup)
4. [QDBusConnection – Connecting to the Bus](#4-qdbusconnection--connecting-to-the-bus)
5. [QDBusInterface – Calling Remote Methods](#5-qdbusinterface--calling-remote-methods)
6. [QDBusAdaptor – Exposing Services](#6-qdbusadaptor--exposing-services)
7. [Signals and Slots over D-Bus](#7-signals-and-slots-over-d-bus)
8. [Introspection and qdbusxml2cpp](#8-introspection-and-qdbusxml2cpp)
9. [Asynchronous D-Bus Calls](#9-asynchronous-d-bus-calls)
10. [Error Handling](#10-error-handling)
11. [D-Bus Properties](#11-d-bus-properties)
12. [Best Practices on Linux Desktop](#12-best-practices-on-linux-desktop)
13. [Real-World Examples](#13-real-world-examples)
14. [Summary](#14-summary)

---

## 1. Introduction to D-Bus

**D-Bus** (Desktop Bus) is a message-passing system for inter-process communication (IPC) widely used on Linux desktops. It enables applications to communicate with each other and with system services in a structured, type-safe, and permission-controlled way.

Qt provides first-class D-Bus support through the **QtDBus** module, which integrates D-Bus into Qt's signal/slot model and offers high-level C++ APIs for both consuming and exposing D-Bus services.

### Why D-Bus?

- Standard IPC mechanism on GNOME, KDE, and most Linux DEs
- Type-safe, introspectable communication
- Built-in service activation (launch services on demand)
- Two buses: **Session Bus** (per user) and **System Bus** (system-wide)
- Supported by nearly every Linux system service (NetworkManager, BlueZ, udisks2, PulseAudio, etc.)

---

## 2. D-Bus Architecture and Concepts

```
  ┌──────────────────────────────────────────────────────────────────────────┐
  │                          D-Bus Architecture                              │
  │                                                                          │
  │   ┌─────────────┐    ┌──────────────────────┐    ┌─────────────────┐     │
  │   │   Client A  │    │     D-Bus Daemon     │    │   Service B     │     │
  │   │             │    │                      │    │                 │     │
  │   │ QDBusIface  │◄──►│  [Session Bus / dbus]│◄──►│ QDBusAdaptor    │     │
  │   │             │    │                      │    │                 │     │
  │   └─────────────┘    └──────────────────────┘    └─────────────────┘     │
  │                                                                          │
  │   Key Concepts:                                                          │
  │   ┌──────────────────────────────────────────────────────────────────┐   │
  │   │  Bus Name   : "org.example.MyService"  (unique name: :1.42)      │   │
  │   │  Object Path: "/org/example/MyService/Object"                    │   │
  │   │  Interface  : "org.example.MyService.Control"                    │   │
  │   │  Member     : Method "DoSomething" or Signal "StateChanged"      │   │
  │   └──────────────────────────────────────────────────────────────────┘   │
  │                                                                          │
  │   Message Types:                                                         │
  │   ┌────────────┐  ┌────────────┐  ┌────────────┐  ┌────────────────┐     │
  │   │ MethodCall │  │   Return   │  │   Signal   │  │    Error       │     │
  │   └────────────┘  └────────────┘  └────────────┘  └────────────────┘     │
  └──────────────────────────────────────────────────────────────────────────┘
```

### Core Terminology

| Term           | Description                                                        |
|----------------|--------------------------------------------------------------------|
| **Bus Name**   | Well-known name (`org.kde.kwin`) or unique name (`:1.42`)          |
| **Object Path**| Unix-style path identifying an object on a service (`/MainWindow`) |
| **Interface**  | Named group of methods/signals/properties (`org.freedesktop.DBus`) |
| **Method**     | Callable function on a remote object                               |
| **Signal**     | Broadcast notification (no reply)                                  |
| **Property**   | Named readable/writable value on an interface                      |

---

## 3. Qt D-Bus Module Setup

### CMakeLists.txt (Qt6)

```cmake
cmake_minimum_required(VERSION 3.16)
project(MyDBusApp)

find_package(Qt6 REQUIRED COMPONENTS Core DBus)

qt_add_executable(MyDBusApp
    main.cpp
    myservice.cpp
    myservice.h
    myservice_adaptor.cpp   # generated by qdbusxml2cpp
    myservice_adaptor.h
)

target_link_libraries(MyDBusApp
    PRIVATE
        Qt6::Core
        Qt6::DBus
)
```

### qmake .pro (Qt5/Qt6)

```pro
QT += core dbus
CONFIG += c++17
TARGET = MyDBusApp
SOURCES += main.cpp myservice.cpp myservice_adaptor.cpp
HEADERS += myservice.h myservice_adaptor.h
```

### Required Header

```cpp
#include <QtDBus/QtDBus>
// or individual headers:
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusAdaptor>
#include <QDBusMessage>
#include <QDBusError>
```

---

## 4. QDBusConnection – Connecting to the Bus

`QDBusConnection` is the entry point to either the **session bus** or the **system bus**.

```
  ┌──────────────────────────────────────────────────────────────┐
  │                   QDBusConnection Buses                      │
  │                                                              │
  │   sessionBus()          systemBus()                         │
  │   ┌─────────────────┐   ┌───────────────────────────────┐  │
  │   │  Per-user dbus  │   │  System-wide / root daemons   │  │
  │   │                 │   │                               │  │
  │   │  NetworkManager │   │  BlueZ, udisks2, polkit,      │  │
  │   │  KWin, Plasma   │   │  systemd, logind              │  │
  │   │  PulseAudio     │   │                               │  │
  │   └─────────────────┘   └───────────────────────────────┘  │
  └──────────────────────────────────────────────────────────────┘
```

### Registering a Service

```cpp
// main.cpp
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDebug>
#include "myservice.h"
#include "myservice_adaptor.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // Connect to the session bus
    QDBusConnection bus = QDBusConnection::sessionBus();

    if (!bus.isConnected()) {
        qCritical() << "Cannot connect to the D-Bus session bus:"
                    << bus.lastError().message();
        return 1;
    }

    // Create the service object
    MyService *service = new MyService(&app);

    // Create and attach the adaptor (generated by qdbusxml2cpp)
    new MyServiceAdaptor(service);

    // Register the object on the bus
    if (!bus.registerObject("/org/example/MyService", service)) {
        qCritical() << "Failed to register object:"
                    << bus.lastError().message();
        return 1;
    }

    // Register the service name
    if (!bus.registerService("org.example.MyService")) {
        qCritical() << "Failed to register service name:"
                    << bus.lastError().message();
        return 1;
    }

    qInfo() << "Service 'org.example.MyService' running on session bus.";
    return app.exec();
}
```

---

## 5. QDBusInterface – Calling Remote Methods

`QDBusInterface` provides a proxy object representing a remote D-Bus object. It allows synchronous and asynchronous method calls and signal connections.

```
  ┌─────────────────────────────────────────────────────────────────────────┐
  │                     QDBusInterface Call Flow                            │
  │                                                                         │
  │   Local Process                         Remote Process (Service)        │
  │   ────────────────                      ───────────────────────         │
  │                                                                         │
  │   QDBusInterface iface(                 registerObject(path, obj)       │
  │     "org.example.Svc",   ─ connects ──► registerService("org.ex...")    │
  │     "/org/example/Svc",                                                 │
  │     "org.example.Svc"                                                   │
  │   );                                                                    │
  │                                                                         │
  │   iface.call("DoWork", 42) ──────────►  slot DoWork(int n) { ... }      │
  │                           ◄──────────── return QVariant("done")         │
  │                                                                         │
  │   QDBusReply<QString> r =               Method returns QString          │
  │     iface.call("GetName");                                              │
  │   if (r.isValid()) ...                                                  │
  └─────────────────────────────────────────────────────────────────────────┘
```

### Synchronous Method Call

```cpp
// client.cpp
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDebug>

void callRemoteService()
{
    QDBusInterface iface(
        "org.example.MyService",          // Bus name
        "/org/example/MyService",         // Object path
        "org.example.MyService.Control",  // Interface (optional, "" = default)
        QDBusConnection::sessionBus()
    );

    if (!iface.isValid()) {
        qWarning() << "Interface not valid:"
                   << QDBusConnection::sessionBus().lastError().message();
        return;
    }

    // --- Simple call with no return ---
    iface.call("Ping");

    // --- Call with arguments ---
    QDBusReply<QString> reply = iface.call("GetGreeting", QString("World"));
    if (reply.isValid()) {
        qInfo() << "Reply:" << reply.value();
    } else {
        qWarning() << "Call failed:" << reply.error().message();
    }

    // --- Call with multiple arguments ---
    QDBusReply<int> sumReply = iface.call("Add", 17, 25);
    if (sumReply.isValid()) {
        qInfo() << "Sum:" << sumReply.value(); // 42
    }

    // --- Call with QDBusMessage (full control) ---
    QDBusMessage msg = QDBusMessage::createMethodCall(
        "org.example.MyService",
        "/org/example/MyService",
        "org.example.MyService.Control",
        "SetVolume"
    );
    msg << 75; // argument: volume level
    QDBusMessage response = QDBusConnection::sessionBus().call(msg);
    if (response.type() == QDBusMessage::ErrorMessage) {
        qWarning() << "Error:" << response.errorMessage();
    }
}
```

### Calling System Services (e.g., NetworkManager)

```cpp
// Query NetworkManager connectivity state
void checkConnectivity()
{
    QDBusInterface nm(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager",
        "org.freedesktop.NetworkManager",
        QDBusConnection::systemBus()
    );

    if (!nm.isValid()) {
        qWarning() << "NetworkManager not available.";
        return;
    }

    // NM connectivity states: 0=Unknown,1=None,2=Portal,3=Limited,4=Full
    QDBusReply<uint> connectivity = nm.call("CheckConnectivity");
    if (connectivity.isValid()) {
        switch (connectivity.value()) {
        case 4:  qInfo() << "Full connectivity.";    break;
        case 3:  qInfo() << "Limited connectivity."; break;
        case 1:  qInfo() << "No connectivity.";      break;
        default: qInfo() << "Unknown connectivity state."; break;
        }
    }
}
```

---

## 6. QDBusAdaptor – Exposing Services

`QDBusAdaptor` is the recommended way to expose a `QObject` as a D-Bus service. The adaptor bridges Qt's object model with D-Bus's wire protocol.

```
  ┌──────────────────────────────────────────────────────────────────────────┐
  │                   QDBusAdaptor Design Pattern                            │
  │                                                                          │
  │   ┌───────────────────────────────────────────────────────────────┐      │
  │   │                      Your Application                         │      │
  │   │                                                               │      │
  │   │    ┌──────────────────┐       ┌─────────────────────────┐     │      │
  │   │    │   MyService      │       │   MyServiceAdaptor      │     │      │
  │   │    │  (QObject)       │◄──────│   (QDBusAdaptor)        │     │      │
  │   │    │                  │       │                         │     │      │
  │   │    │  - business      │       │  Q_CLASSINFO(...)       │     │      │
  │   │    │    logic         │       │  Q_PROPERTY(...)        │     │      │
  │   │    │  - real state    │       │  public slots ←── D-Bus │     │      │
  │   │    │                  │       │  signals  ──────► D-Bus │     │      │
  │   │    └──────────────────┘       └─────────────────────────┘     │      │
  │   │                                         │                     │      │
  │   └─────────────────────────────────────────┼─────────────────────┘      │
  │                                             │                            │
  │                                    ┌────────▼──────────┐                 │
  │                                    │   D-Bus Session   │                 │
  │                                    │      Bus          │                 │
  │                                    └───────────────────┘                 │
  └──────────────────────────────────────────────────────────────────────────┘
```

### Service Implementation (myservice.h)

```cpp
// myservice.h
#pragma once

#include <QObject>
#include <QString>

class MyService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString status READ status WRITE setStatus NOTIFY statusChanged)

public:
    explicit MyService(QObject *parent = nullptr);

    // Properties
    QString status() const;
    void setStatus(const QString &status);

    // Business methods (will be exposed via adaptor)
    QString getGreeting(const QString &name) const;
    int add(int a, int b) const;
    void ping();
    bool setVolume(int level);

signals:
    void statusChanged(const QString &newStatus);
    void eventOccurred(const QString &description, int severity);

private:
    QString m_status;
    int     m_volume = 50;
};
```

### Service Implementation (myservice.cpp)

```cpp
// myservice.cpp
#include "myservice.h"
#include <QDebug>

MyService::MyService(QObject *parent)
    : QObject(parent), m_status("idle")
{}

QString MyService::status() const { return m_status; }

void MyService::setStatus(const QString &status)
{
    if (m_status != status) {
        m_status = status;
        emit statusChanged(m_status);
    }
}

QString MyService::getGreeting(const QString &name) const
{
    return QStringLiteral("Hello, %1! (from MyService)").arg(name);
}

int MyService::add(int a, int b) const { return a + b; }

void MyService::ping() { qInfo() << "[MyService] Ping received."; }

bool MyService::setVolume(int level)
{
    if (level < 0 || level > 100) return false;
    m_volume = level;
    qInfo() << "[MyService] Volume set to" << level;
    return true;
}
```

### D-Bus Adaptor (myservice_adaptor.h)

```cpp
// myservice_adaptor.h
// (Typically generated by qdbusxml2cpp; shown manually for clarity)
#pragma once

#include <QDBusAbstractAdaptor>
#include <QString>

class MyService;

class MyServiceAdaptor : public QDBusAbstractAdaptor
{
    Q_OBJECT

    // D-Bus interface declaration
    Q_CLASSINFO("D-Bus Interface", "org.example.MyService.Control")

    // Expose properties
    Q_PROPERTY(QString status READ status WRITE setStatus NOTIFY statusChanged)

public:
    explicit MyServiceAdaptor(MyService *parent);

    // Property accessors
    QString status() const;
    void setStatus(const QString &status);

public slots:
    // Each public slot becomes a D-Bus method
    QString GetGreeting(const QString &name);
    int     Add(int a, int b);
    void    Ping();
    bool    SetVolume(int level);

signals:
    // Each signal becomes a D-Bus signal
    void statusChanged(const QString &newStatus);
    void EventOccurred(const QString &description, int severity);

private:
    MyService *m_service;
};
```

### D-Bus Adaptor (myservice_adaptor.cpp)

```cpp
// myservice_adaptor.cpp
#include "myservice_adaptor.h"
#include "myservice.h"

MyServiceAdaptor::MyServiceAdaptor(MyService *parent)
    : QDBusAbstractAdaptor(parent)
    , m_service(parent)
{
    // Relay signals from the actual service object to D-Bus
    setAutoRelaySignals(true);
}

QString MyServiceAdaptor::status() const
{
    return m_service->status();
}

void MyServiceAdaptor::setStatus(const QString &status)
{
    m_service->setStatus(status);
}

QString MyServiceAdaptor::GetGreeting(const QString &name)
{
    return m_service->getGreeting(name);
}

int MyServiceAdaptor::Add(int a, int b)
{
    return m_service->add(a, b);
}

void MyServiceAdaptor::Ping()
{
    m_service->ping();
}

bool MyServiceAdaptor::SetVolume(int level)
{
    return m_service->setVolume(level);
}
```

---

## 7. Signals and Slots over D-Bus

Qt makes connecting to D-Bus signals transparent — just use `QDBusConnection::connect()` or `QObject::connect()` with a `QDBusInterface`.

```
  ┌──────────────────────────────────────────────────────────────────────────┐
  │                D-Bus Signal Propagation                                  │
  │                                                                          │
  │   Service Process            D-Bus Daemon         Client Process         │
  │   ─────────────              ────────────         ──────────────         │
  │                                                                          │
  │   emit statusChanged()  ──►  [broadcast] ──────►  slot onStatus()        │
  │   emit EventOccurred()  ──►  [broadcast] ──────►  slot onEvent()         │
  │                                                                          │
  │   Only clients that have subscribed receive the signal.                  │
  │   Rule: "type='signal',sender='org.example.*',member='statusChanged'"    │
  └──────────────────────────────────────────────────────────────────────────┘
```

### Connecting to a D-Bus Signal (Low-level)

```cpp
// Connecting to a signal via QDBusConnection::connect()
bool connectToSignals()
{
    QDBusConnection bus = QDBusConnection::sessionBus();

    // Connect a D-Bus signal to a local slot
    bool ok = bus.connect(
        "org.example.MyService",            // sender service name
        "/org/example/MyService",           // object path
        "org.example.MyService.Control",    // interface
        "statusChanged",                    // signal name
        myReceiver,                         // QObject* receiver
        SLOT(onStatusChanged(QString))      // local slot
    );

    if (!ok) {
        qWarning() << "Failed to connect to statusChanged signal";
    }
    return ok;
}
```

### Connecting via QDBusInterface (High-level)

```cpp
// receiver.h
class SignalReceiver : public QObject
{
    Q_OBJECT
public:
    explicit SignalReceiver(QObject *parent = nullptr);
    void connectToService();

public slots:
    void onStatusChanged(const QString &newStatus);
    void onEventOccurred(const QString &description, int severity);

private:
    QDBusInterface *m_iface = nullptr;
};

// receiver.cpp
#include "receiver.h"
#include <QDBusInterface>
#include <QDBusConnection>
#include <QDebug>

SignalReceiver::SignalReceiver(QObject *parent) : QObject(parent) {}

void SignalReceiver::connectToService()
{
    m_iface = new QDBusInterface(
        "org.example.MyService",
        "/org/example/MyService",
        "org.example.MyService.Control",
        QDBusConnection::sessionBus(),
        this
    );

    if (!m_iface->isValid()) {
        qWarning() << "Cannot connect to service.";
        return;
    }

    // Connect D-Bus signal to local slot — Qt does the wiring!
    connect(m_iface, SIGNAL(statusChanged(QString)),
            this,   SLOT(onStatusChanged(QString)));

    connect(m_iface, SIGNAL(EventOccurred(QString, int)),
            this,   SLOT(onEventOccurred(QString, int)));
}

void SignalReceiver::onStatusChanged(const QString &newStatus)
{
    qInfo() << "[Client] Service status changed to:" << newStatus;
}

void SignalReceiver::onEventOccurred(const QString &description, int severity)
{
    qInfo() << "[Client] Event (sev=" << severity << "):" << description;
}
```

---

## 8. Introspection and qdbusxml2cpp

D-Bus supports **introspection**: a service can describe its interfaces in XML format. Qt provides the `qdbusxml2cpp` tool to auto-generate adaptor and proxy C++ classes from this XML.

```
  ┌──────────────────────────────────────────────────────────────────────────┐
  │                 qdbusxml2cpp Workflow                                    │
  │                                                                          │
  │   ┌─────────────────────┐                                                │
  │   │  myservice.xml      │                                                │
  │   │  (D-Bus introspect  │                                                │
  │   │   XML definition)   │                                                │
  │   └──────────┬──────────┘                                                │
  │              │                                                           │
  │              │  qdbusxml2cpp -a myservice_adaptor -p myservice_proxy     │
  │              │              myservice.xml                                │
  │              │                                                           │
  │        ┌─────┴──────────────────────────┐                                │
  │        │                                │                                │
  │        ▼                                ▼                                │
  │  ┌──────────────────┐      ┌─────────────────────────┐                   │
  │  │ myservice_adaptor│      │ myservice_proxy         │                   │
  │  │ .h / .cpp        │      │ .h / .cpp               │                   │
  │  │ (server side)    │      │ (client side)           │                   │
  │  └──────────────────┘      └─────────────────────────┘                   │
  └──────────────────────────────────────────────────────────────────────────┘
```

### D-Bus Introspection XML (myservice.xml)

```xml
<!DOCTYPE node PUBLIC
    "-//freedesktop//DTD D-BUS Object Introspection 1.0//EN"
    "http://www.freedesktop.org/standards/dbus/1.0/introspect.dtd">

<node name="/org/example/MyService">
  <interface name="org.example.MyService.Control">

    <!-- Properties -->
    <property name="status" type="s" access="readwrite">
      <annotation name="org.freedesktop.DBus.Property.EmitsChangedSignal"
                  value="true"/>
    </property>

    <!-- Methods -->
    <method name="GetGreeting">
      <arg name="name"     type="s" direction="in"/>
      <arg name="greeting" type="s" direction="out"/>
    </method>

    <method name="Add">
      <arg name="a"      type="i" direction="in"/>
      <arg name="b"      type="i" direction="in"/>
      <arg name="result" type="i" direction="out"/>
    </method>

    <method name="Ping"/>

    <method name="SetVolume">
      <arg name="level"   type="i" direction="in"/>
      <arg name="success" type="b" direction="out"/>
    </method>

    <!-- Signals -->
    <signal name="statusChanged">
      <arg name="newStatus" type="s"/>
    </signal>

    <signal name="EventOccurred">
      <arg name="description" type="s"/>
      <arg name="severity"    type="i"/>
    </signal>

  </interface>
</node>
```

### Generating Code

```bash
# Generate adaptor (server side): myservice_adaptor.h + myservice_adaptor.cpp
qdbusxml2cpp -c MyServiceAdaptor -a myservice_adaptor myservice.xml

# Generate proxy (client side): myservice_proxy.h + myservice_proxy.cpp
qdbusxml2cpp -c MyServiceProxy -p myservice_proxy myservice.xml

# Generate both at once
qdbusxml2cpp -c MyServiceAdaptor -a myservice_adaptor \
             -c MyServiceProxy   -p myservice_proxy   \
             myservice.xml
```

### Integrate with CMake (auto-generate at build time)

```cmake
# Run qdbusxml2cpp automatically
qt6_add_dbus_adaptor(ADAPTOR_SOURCES
    myservice.xml
    myservice.h        # include in generated .cpp
    MyService          # class the adaptor wraps
)

qt6_add_dbus_interface(INTERFACE_SOURCES
    myservice.xml
    myservice_proxy    # output filename prefix
)

qt_add_executable(MyDBusApp
    main.cpp
    myservice.cpp
    myservice.h
    ${ADAPTOR_SOURCES}
    ${INTERFACE_SOURCES}
)
```

### Using the Generated Proxy (Client Side)

```cpp
// Using auto-generated proxy class
#include "myservice_proxy.h"  // generated by qdbusxml2cpp -p

void useGeneratedProxy()
{
    // OrgExampleMyServiceControlInterface is the generated proxy class name
    OrgExampleMyServiceControlInterface proxy(
        "org.example.MyService",
        "/org/example/MyService",
        QDBusConnection::sessionBus()
    );

    // Direct typed method calls (no manual argument boxing!)
    QDBusReply<QString> reply = proxy.GetGreeting("World");
    if (reply.isValid())
        qInfo() << reply.value();

    QDBusReply<int> sum = proxy.Add(10, 32);
    if (sum.isValid())
        qInfo() << "10 + 32 =" << sum.value(); // 42

    // Property access
    QString status = proxy.status();
    proxy.setStatus("active");

    // Signal connections work the same way
    QObject::connect(&proxy, &OrgExampleMyServiceControlInterface::statusChanged,
                     [](const QString &s){ qInfo() << "Status:" << s; });
}
```

---

## 9. Asynchronous D-Bus Calls

Synchronous D-Bus calls block the event loop. For responsive applications, use **asynchronous** calls via `QDBusPendingCall` and `QDBusPendingCallWatcher`.

```
  ┌──────────────────────────────────────────────────────────────────────────┐
  │              Synchronous vs Asynchronous D-Bus Calls                     │
  │                                                                          │
  │  SYNCHRONOUS (blocks event loop):                                        │
  │                                                                          │
  │  [main thread] ──────── call() ──────────────────────────► [reply]       │
  │                          │ BLOCKED │                                     │
  │                         blocked for up to timeout ms                     │
  │                                                                          │
  │  ASYNCHRONOUS (event-loop friendly):                                     │
  │                                                                          │
  │  [main thread] ── asyncCall() ──► [pending]                              │
  │                  continues...                                            │
  │                                    watcher emits finished()              │
  └──────────────────────────────────────────────────────────────────────────┘
```

### QDBusPendingCallWatcher

```cpp
// async_client.h
#pragma once
#include <QObject>
#include <QDBusPendingCallWatcher>

class AsyncClient : public QObject
{
    Q_OBJECT
public:
    explicit AsyncClient(QObject *parent = nullptr);
    void requestGreeting(const QString &name);
    void requestHeavyComputation(int iterations);

private slots:
    void onGreetingReady(QDBusPendingCallWatcher *watcher);
    void onComputationDone(QDBusPendingCallWatcher *watcher);
};

// async_client.cpp
#include "async_client.h"
#include <QDBusInterface>
#include <QDBusPendingReply>
#include <QDBusPendingCallWatcher>
#include <QDebug>

AsyncClient::AsyncClient(QObject *parent) : QObject(parent) {}

void AsyncClient::requestGreeting(const QString &name)
{
    QDBusInterface iface(
        "org.example.MyService",
        "/org/example/MyService",
        "org.example.MyService.Control",
        QDBusConnection::sessionBus()
    );

    // Non-blocking call — returns immediately
    QDBusPendingCall pending = iface.asyncCall("GetGreeting", name);

    // Watcher fires finished() when the reply arrives
    auto *watcher = new QDBusPendingCallWatcher(pending, this);

    connect(watcher, &QDBusPendingCallWatcher::finished,
            this,    &AsyncClient::onGreetingReady);
}

void AsyncClient::onGreetingReady(QDBusPendingCallWatcher *watcher)
{
    // Auto-delete the watcher when done
    watcher->deleteLater();

    // Typed reply extraction
    QDBusPendingReply<QString> reply = *watcher;

    if (reply.isError()) {
        qWarning() << "Async call error:" << reply.error().message();
        return;
    }

    qInfo() << "Async greeting:" << reply.argumentAt<0>();
}

void AsyncClient::requestHeavyComputation(int iterations)
{
    QDBusInterface iface(
        "org.example.MyService",
        "/org/example/MyService",
        "org.example.MyService.Control",
        QDBusConnection::sessionBus()
    );

    auto pending = iface.asyncCall("HeavyWork", iterations);
    auto *watcher = new QDBusPendingCallWatcher(pending, this);

    connect(watcher, &QDBusPendingCallWatcher::finished,
            this,    &AsyncClient::onComputationDone);

    qInfo() << "Heavy computation dispatched, continuing...";
    // UI/event loop stays responsive here
}

void AsyncClient::onComputationDone(QDBusPendingCallWatcher *watcher)
{
    watcher->deleteLater();
    QDBusPendingReply<int> reply = *watcher;

    if (!reply.isError())
        qInfo() << "Computation result:" << reply.argumentAt<0>();
    else
        qWarning() << "Error:" << reply.error().message();
}
```

### Lambda-based Async (Qt6 style)

```cpp
void modernAsyncCall()
{
    QDBusInterface iface(
        "org.example.MyService",
        "/org/example/MyService",
        "org.example.MyService.Control",
        QDBusConnection::sessionBus()
    );

    auto pending = iface.asyncCall("Add", 19, 23);
    auto *watcher = new QDBusPendingCallWatcher(pending);

    QObject::connect(watcher, &QDBusPendingCallWatcher::finished,
    [watcher]() {
        watcher->deleteLater();
        QDBusPendingReply<int> reply = *watcher;
        if (!reply.isError())
            qInfo() << "19 + 23 =" << reply.argumentAt<0>(); // 42
    });
}
```

---

## 10. Error Handling

D-Bus errors are reported as `QDBusError`. Always check validity after calls.

```cpp
// Comprehensive error handling patterns
#include <QDBusError>

void robustDBusUsage()
{
    QDBusConnection bus = QDBusConnection::sessionBus();

    // --- Check connection ---
    if (!bus.isConnected()) {
        QDBusError err = bus.lastError();
        qCritical() << "Bus connection failed:"
                    << err.name()     // e.g. "org.freedesktop.DBus.Error.NoServer"
                    << err.message(); // human-readable explanation
        return;
    }

    QDBusInterface iface(
        "org.example.MyService",
        "/org/example/MyService",
        "org.example.MyService.Control",
        bus
    );

    // --- Check interface validity ---
    if (!iface.isValid()) {
        QDBusError err = iface.lastError();
        qWarning() << "Interface error type:" << QDBusError::errorString(err.type());
        qWarning() << "Error name:"           << err.name();
        qWarning() << "Error message:"        << err.message();
        return;
    }

    // --- Check individual call result ---
    QDBusReply<bool> reply = iface.call("SetVolume", 150); // out of range

    if (!reply.isValid()) {
        QDBusError err = reply.error();
        switch (err.type()) {
        case QDBusError::ServiceUnknown:
            qWarning() << "Service not running.";
            break;
        case QDBusError::InvalidArgs:
            qWarning() << "Bad arguments:" << err.message();
            break;
        case QDBusError::Timeout:
        case QDBusError::TimedOut:
            qWarning() << "Call timed out.";
            break;
        case QDBusError::NoError:
            // Should not reach here if !reply.isValid()
            break;
        default:
            qWarning() << "D-Bus error:" << err.name() << "-" << err.message();
        }
    } else {
        bool success = reply.value();
        qInfo() << "SetVolume returned:" << success;
    }
}

// Returning errors from a service method (in the adaptor)
void MyServiceAdaptor::SetVolume_safe(int level)
{
    if (level < 0 || level > 100) {
        // Send D-Bus error reply back to caller
        sendErrorReply(
            QDBusError::InvalidArgs,
            QString("Volume must be 0-100, got %1").arg(level)
        );
        return;
    }
    m_service->setVolume(level);
}
```

---

## 11. D-Bus Properties

D-Bus properties are first-class on the wire and accessible via `org.freedesktop.DBus.Properties` interface.

```cpp
// Reading and writing properties directly (without generated proxy)
void demoProperties()
{
    QDBusInterface props(
        "org.example.MyService",
        "/org/example/MyService",
        "org.freedesktop.DBus.Properties",   // standard properties interface
        QDBusConnection::sessionBus()
    );

    // --- Read a property ---
    QDBusReply<QVariant> getReply = props.call(
        "Get",
        QString("org.example.MyService.Control"),  // interface name
        QString("status")                          // property name
    );
    if (getReply.isValid())
        qInfo() << "status =" << getReply.value().toString();

    // --- Write a property ---
    QDBusReply<void> setReply = props.call(
        "Set",
        QString("org.example.MyService.Control"),
        QString("status"),
        QVariant::fromValue(QDBusVariant(QString("running")))
    );

    // --- Read all properties ---
    QDBusReply<QVariantMap> allProps = props.call(
        "GetAll",
        QString("org.example.MyService.Control")
    );
    if (allProps.isValid()) {
        const QVariantMap map = allProps.value();
        for (auto it = map.cbegin(); it != map.cend(); ++it)
            qInfo() << it.key() << "=" << it.value();
    }
}

// More conveniently, use QDBusInterface::property() / setProperty()
void demoPropertiesConvenient()
{
    QDBusInterface iface(
        "org.example.MyService",
        "/org/example/MyService",
        "org.example.MyService.Control",
        QDBusConnection::sessionBus()
    );

    // Read via Qt property system
    QVariant status = iface.property("status");
    qInfo() << "status =" << status.toString();

    // Write via Qt property system
    iface.setProperty("status", "active");
}
```

---

## 12. Best Practices on Linux Desktop

```
  ┌──────────────────────────────────────────────────────────────────────────┐
  │                  D-Bus Best Practices Overview                           │
  │                                                                          │
  │   ┌─────────────────────────────────────────────────────────────────┐    │
  │   │  NAMING CONVENTIONS                                             │    │
  │   │  Service  : org.<company>.<Product>                             │    │
  │   │  Path     : /org/<company>/<Product>[/<Object>]                 │    │
  │   │  Interface: org.<company>.<Product>.<Component>                 │    │
  │   │  Methods  : PascalCase  (GetStatus, SetVolume)                  │    │
  │   │  Signals  : PascalCase  (StatusChanged, DataReady)              │    │
  │   │  Properties: camelCase  (volume, currentTrack)                  │    │
  │   └─────────────────────────────────────────────────────────────────┘    │
  │                                                                          │
  │   ┌─────────────────────────────────────────────────────────────────┐    │
  │   │  BUS SELECTION                                                  │    │
  │   │  Session Bus  ─► User-level apps (media, UI, file managers)     │    │
  │   │  System Bus   ─► System daemons (network, bluetooth, power)     │    │
  │   │  Never put user data on the system bus without PolicyKit        │    │
  │   └─────────────────────────────────────────────────────────────────┘    │
  │                                                                          │
  │   ┌─────────────────────────────────────────────────────────────────┐    │
  │   │  PERFORMANCE                                                    │    │
  │   │  Prefer asyncCall() to avoid blocking the GUI thread            │    │
  │   │  Batch small calls into fewer round trips                       │    │
  │   │  Use properties for state queries (avoid polling)               │    │
  │   │  Use signals for push notifications                             │    │
  │   └─────────────────────────────────────────────────────────────────┘    │
  │                                                                          │
  │   ┌─────────────────────────────────────────────────────────────────┐    │
  │   │  SECURITY                                                       │    │
  │   │  Use PolicyKit (polkit) for privileged system bus operations    │    │
  │   │  Validate all arguments server-side (sendErrorReply on fail)    │    │
  │   │  Never expose internal state via D-Bus unnecessarily            │    │
  │   └─────────────────────────────────────────────────────────────────┘    │
  └──────────────────────────────────────────────────────────────────────────┘
```

### D-Bus Service Activation (Auto-launch)

To allow D-Bus to activate your service on demand, create a `.service` file:

```ini
# /usr/share/dbus-1/services/org.example.MyService.service
[D-BUS Service]
Name=org.example.MyService
Exec=/usr/bin/myservice
SystemdService=org.example.MyService.service
```

### PolicyKit Integration (System Bus Security)

```cpp
// For system bus services that need privilege separation,
// integrate with polkit via its D-Bus interface:
void checkPolicyKitAuth(const QString &action)
{
    QDBusInterface polkit(
        "org.freedesktop.PolicyKit1",
        "/org/freedesktop/PolicyKit1/Authority",
        "org.freedesktop.PolicyKit1.Authority",
        QDBusConnection::systemBus()
    );

    // Build the subject (caller's process)
    QVariantMap subject;
    subject["pid"]         = QVariant(static_cast<uint>(getpid()));
    subject["start-time"]  = QVariant(0U);

    QDBusReply<QVariantMap> authReply = polkit.call(
        "CheckAuthorization",
        QVariant::fromValue(QDBusArgument()),  // subject (simplified)
        action,
        QVariantMap{},   // details
        1U,              // AllowUserInteraction
        QString()        // cancellation id
    );

    // In practice, use Qt's higher-level polkit wrappers or KAuth
}
```

### Useful `dbus-send` / `qdbus` Commands for Debugging

```bash
# List all services on the session bus
qdbus

# Introspect a service
qdbus org.example.MyService /org/example/MyService

# Call a method
qdbus org.example.MyService /org/example/MyService \
      org.example.MyService.Control.GetGreeting "World"

# Watch signals in real time
dbus-monitor --session "type='signal',sender='org.example.MyService'"

# Check if a service is running
dbus-send --session --print-reply --dest=org.freedesktop.DBus \
          /org/freedesktop/DBus org.freedesktop.DBus.NameHasOwner \
          string:'org.example.MyService'
```

---

## 13. Real-World Examples

### Example A: Query NetworkManager for Active Connections

```cpp
// networkinfo.cpp — list active network connections via NM D-Bus API
#include <QCoreApplication>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDBusReply>
#include <QDBusObjectPath>
#include <QDebug>

void listNetworkConnections()
{
    QDBusInterface nm(
        "org.freedesktop.NetworkManager",
        "/org/freedesktop/NetworkManager",
        "org.freedesktop.NetworkManager",
        QDBusConnection::systemBus()
    );

    if (!nm.isValid()) {
        qWarning() << "NetworkManager not available.";
        return;
    }

    // Get list of active connection paths
    QDBusReply<QList<QDBusObjectPath>> connsReply =
        nm.call("GetActiveConnections");  // or use property

    if (!connsReply.isValid()) {
        // Fallback: read as property
        QVariant prop = nm.property("ActiveConnections");
        qInfo() << "ActiveConnections property:" << prop;
        return;
    }

    const auto paths = connsReply.value();
    qInfo() << "Active connections:" << paths.count();

    for (const QDBusObjectPath &path : paths) {
        QDBusInterface conn(
            "org.freedesktop.NetworkManager",
            path.path(),
            "org.freedesktop.NetworkManager.Connection.Active",
            QDBusConnection::systemBus()
        );
        QString id   = conn.property("Id").toString();
        QString type = conn.property("Type").toString();
        qInfo() << " -" << id << "(" << type << ")";
    }
}
```

### Example B: Control PulseAudio / PipeWire via D-Bus

```cpp
// volume_control.cpp — set sink volume via PulseAudio D-Bus
void setPulseAudioVolume(const QString &sinkName, double fraction)
{
    // fraction: 0.0 (mute) to 1.0 (100%)
    QDBusInterface pa(
        "org.PulseAudio1",
        "/org/pulseaudio/core1",
        "org.PulseAudio.Core1",
        QDBusConnection::sessionBus()
    );

    if (!pa.isValid()) {
        qWarning() << "PulseAudio D-Bus not available.";
        return;
    }

    // Look up the sink by name
    QDBusReply<QDBusObjectPath> sinkPath =
        pa.call("GetSinkByName", sinkName);

    if (!sinkPath.isValid()) {
        qWarning() << "Sink not found:" << sinkName;
        return;
    }

    QDBusInterface sink(
        "org.PulseAudio1",
        sinkPath.value().path(),
        "org.PulseAudio.Core1.Device",
        QDBusConnection::sessionBus()
    );

    // Volume is a list of channel volumes (0 = silence, 65536 = 100%)
    uint vol = static_cast<uint>(fraction * 65536.0);
    QVariant chVols = sink.property("Channels");
    int numChannels = chVols.toList().size();

    QList<uint> volumes(numChannels, vol);
    sink.setProperty("Volume", QVariant::fromValue(volumes));
    qInfo() << "Set volume to" << (fraction * 100) << "% on" << sinkName;
}
```

### Example C: Watch systemd Unit Status Changes

```cpp
// systemd_watcher.cpp — monitor a systemd unit state via D-Bus
class SystemdWatcher : public QObject
{
    Q_OBJECT
public:
    explicit SystemdWatcher(const QString &unit, QObject *parent = nullptr)
        : QObject(parent)
    {
        QDBusConnection bus = QDBusConnection::systemBus();

        // Subscribe to systemd's PropertiesChanged signal for the unit
        bus.connect(
            "org.freedesktop.systemd1",
            "/org/freedesktop/systemd1/unit/" + escapedUnitName(unit),
            "org.freedesktop.DBus.Properties",
            "PropertiesChanged",
            this,
            SLOT(onPropertiesChanged(QString, QVariantMap, QStringList))
        );

        qInfo() << "Watching unit:" << unit;
    }

private slots:
    void onPropertiesChanged(const QString &interface,
                             const QVariantMap &changed,
                             const QStringList &/*invalidated*/)
    {
        Q_UNUSED(interface)
        if (changed.contains("ActiveState"))
            qInfo() << "ActiveState ->" << changed["ActiveState"].toString();
        if (changed.contains("SubState"))
            qInfo() << "SubState    ->" << changed["SubState"].toString();
    }

private:
    // systemd escapes unit names for object paths
    static QString escapedUnitName(const QString &unit)
    {
        // Simplified: replace '-' and '.' with '_2d'/'_2e'
        QString escaped = unit;
        escaped.replace('-', "_2d").replace('.', "_2e");
        return escaped;
    }
};
```

---

## 14. Summary

```
  ┌──────────────────────────────────────────────────────────────────────────┐
  │                    Qt D-Bus Integration — Summary                        │
  │                                                                          │
  │  CORE CLASSES                                                            │
  │  ┌─────────────────────┬───────────────────────────────────────────┐     │
  │  │ QDBusConnection     │ Entry point; session or system bus        │     │
  │  │ QDBusInterface      │ Proxy for calling remote objects          │     │
  │  │ QDBusAdaptor        │ Expose QObjects as D-Bus services         │     │
  │  │ QDBusMessage        │ Low-level message construction            │     │
  │  │ QDBusReply<T>       │ Typed synchronous call result             │     │
  │  │ QDBusPendingCall    │ Async call handle                         │     │
  │  │ QDBusPendingReply<T>│ Typed async call result                   │     │
  │  │ QDBusError          │ Error info with type, name, message       │     │
  │  └─────────────────────┴───────────────────────────────────────────┘     │
  │                                                                          │
  │  WORKFLOW DECISION TREE                                                  │
  │                                                                          │
  │        Need D-Bus?                                                       │
  │             │                                                            │
  │     ┌───────┴──────────┐                                                 │
  │     │                  │                                                 │
  │  Consume             Expose                                              │
  │  service             service                                             │
  │     │                  │                                                 │
  │  Use              QDBusAdaptor                                           │
  │  QDBusInterface   + registerObject()                                     │
  │     │             + registerService()                                    │
  │     │                                                                    │
  │  Simple?   ──Yes──► QDBusInterface::call()                               │
  │     │                                                                    │
  │    No                                                                    │
  │     │                                                                    │
  │  Generated ──Yes──► qdbusxml2cpp → typed proxy class                     │
  │  XML?                                                                    │
  │     │                                                                    │
  │    No                                                                    │
  │     └──────────────────► QDBusMessage (full control)                     │
  │                                                                          │
  │  QUICK REFERENCE                                                         │
  │  ┌─────────────────────────────────────────────────────────────────┐     │
  │  │  Always use asyncCall() in GUI applications                     │     │
  │  │  Always check isValid() before using interface or reply         │     │
  │  │  Use setAutoRelaySignals(true) in adaptors for signal relay     │     │
  │  │  Use qdbusxml2cpp for stable typed API generation               │     │
  │  │  Session bus for apps; system bus for daemons (+ polkit)        │     │
  │  │  Service activation via .service files in /usr/share/dbus-1/    │     │
  │  │  Debug with: qdbus, dbus-monitor, dbus-send, d-feet (GUI)       │     │
  │  └─────────────────────────────────────────────────────────────────┘     │
  └──────────────────────────────────────────────────────────────────────────┘
```

Qt's D-Bus integration is a mature, idiomatic bridge between the Linux desktop IPC model and Qt's object system. The key patterns are:

- **Consuming services**: Use `QDBusInterface` for quick ad-hoc calls, or generate a typed proxy with `qdbusxml2cpp -p` for stable APIs to system services like NetworkManager, BlueZ, or udisks2.
- **Exposing services**: Subclass `QDBusAdaptor`, annotate slots and signals, then register via `QDBusConnection::registerObject()` and `registerService()`. Let `setAutoRelaySignals(true)` handle signal bridging automatically.
- **Introspection workflow**: Write the interface XML first, generate both adaptor and proxy with `qdbusxml2cpp`, and integrate code generation into CMake via `qt6_add_dbus_adaptor` / `qt6_add_dbus_interface`.
- **Async first**: In any application with a GUI, prefer `asyncCall()` + `QDBusPendingCallWatcher` to avoid blocking the event loop.
- **Security**: Use the session bus for user-space communication, the system bus for daemon services, and integrate **PolicyKit** for any privileged operations on the system bus.