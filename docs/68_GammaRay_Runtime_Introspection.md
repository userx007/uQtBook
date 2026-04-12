# 68. GammaRay — Runtime Qt Introspection

**Architecture** — ASCII diagram showing how the injected probe communicates with the GammaRay client GUI via TCP or in-process transport.

**Five core inspectors with C++ examples:**
- **QObject Tree** — recursive property printing, `objectName` best practices, ASCII tree view
- **Signal/Slot Connections** — `Producer`/`Consumer` demo with Direct, Queued, and Lambda connections; ASCII connection table
- **Qt Quick Scene Graph** — QML app with a `QSGNode` tree walkthrough in C++ and ASCII
- **State Machine** — full traffic-light `QStateMachine` with nested states, ASCII transition diagram, and timing annotations
- **Network Inspector** — `QNetworkAccessManager`-based client + in-code network logger mirroring GammaRay's capture

**Additional topics:** in-process probe embedding, custom plugin skeleton with CMake, scripting console JavaScript examples, and a best-practices section with an `objectName` naming convention table and remote-debugging checklist.

The summary closes with a comparison table mapping each GammaRay plugin to its primary diagnostic value.


> **Using GammaRay to inspect the QObject tree, signal/slot connections, scene graph nodes,
> state machines, and network traffic at runtime.**

---

## Table of Contents

1. [Introduction](#introduction)
2. [What is GammaRay?](#what-is-gammaray)
3. [Architecture Overview](#architecture-overview)
4. [Installation and Integration](#installation-and-integration)
5. [Probing a Qt Application](#probing-a-qt-application)
6. [QObject Tree Inspector](#qobject-tree-inspector)
7. [Signal/Slot Connection Viewer](#signalslot-connection-viewer)
8. [Qt Quick / Scene Graph Inspector](#qt-quick--scene-graph-inspector)
9. [State Machine Inspector](#state-machine-inspector)
10. [Network Traffic Inspector](#network-traffic-inspector)
11. [In-Process GammaRay Integration](#in-process-gammaray-integration)
12. [Custom GammaRay Plugins](#custom-gammaray-plugins)
13. [Scripting and Automation](#scripting-and-automation)
14. [Best Practices and Tips](#best-practices-and-tips)
15. [Summary](#summary)

---

## Introduction

Debugging complex Qt applications can be challenging when issues involve object lifecycle,
signal routing, QML scene structure, or network behaviour. Qt's own debugger integration
covers memory and stack traces, but it does not offer a live, structured view of the
running Qt meta-object system.

**GammaRay** fills exactly this gap. It is a free, open-source introspection tool
developed by KDAB that attaches to a running Qt application (or launches it under a probe)
and exposes the entire runtime state of the Qt framework — QObject trees, connections,
state machines, QML scene graphs, resource usage, network traffic, and much more — all
without modifying a single line of production code.

---

## What is GammaRay?

GammaRay is a **Qt application introspection tool** that works by injecting a probe
library into the target process. The probe hooks into Qt's internal meta-object
infrastructure and streams live data to a separate GammaRay client GUI.

Key capabilities at a glance:

| Feature                    | What You Can Do                                              |
|----------------------------|--------------------------------------------------------------|
| QObject Tree               | Browse the live object hierarchy, read/write properties      |
| Signal & Slot Connections  | Visualise all connections, monitor emission counts           |
| Qt Quick Scene Graph       | Walk scene graph nodes, inspect geometry and shader state    |
| State Machines             | Watch active states and transitions in real time             |
| Network Inspector          | Capture QNetworkRequest / QNetworkReply pairs with headers   |
| Timer Inspector            | Find firing timers and stale timer leaks                     |
| Resource Browser           | Browse embedded Qt resources (:/...)                         |
| Font Browser               | See all loaded fonts and their metrics                       |
| Model/View Inspector       | Inspect QAbstractItemModel data at runtime                   |
| Wayland Compositor         | Inspect Wayland surfaces and clients                         |

---

## Architecture Overview

```
  ┌─────────────────────────────────────────────────────────┐
  │                   Target Process                        │
  │                                                         │
  │  ┌──────────────┐     ┌───────────────────────────────┐ │
  │  │  Qt App Code │────▶│  GammaRay Probe (injected .so)│ │
  │  └──────────────┘     │                               │ │
  │                       │  ┌─────────────────────────┐  │ │
  │                       │  │  QObject Hook           │  │ │
  │                       │  │  QMetaObject Hook       │  │ │
  │                       │  │  QSignalSpyCallbackSet  │  │ │
  │                       │  │  Scene Graph Hook       │  │ │
  │                       │  └─────────┬───────────────┘  │ │
  │                       └────────────┼──────────────────┘ │
  └────────────────────────────────────┼────────────────────┘
                                       │  TCP / in-process
                                       ▼
  ┌─────────────────────────────────────────────────────────┐
  │               GammaRay Client GUI                       │
  │                                                         │
  │  ┌──────────┐ ┌──────────┐ ┌──────────┐ ┌───────────┐   │
  │  │ QObject  │ │ Signals  │ │  Scene   │ │  State    │   │
  │  │  Tree    │ │  View    │ │  Graph   │ │ Machine   │   │
  │  └──────────┘ └──────────┘ └──────────┘ └───────────┘   │
  └─────────────────────────────────────────────────────────┘
```

The probe uses Qt's own `QSignalSpyCallbackSet` and internal factory hooks — the same
hooks used by `QSignalSpy` in unit tests — so it is entirely non-invasive and works
with release builds (though debug builds with symbols are richer).

---

## Installation and Integration

### Building from Source

```bash
git clone https://github.com/KDAB/GammaRay.git
cd GammaRay
cmake -B build -DCMAKE_BUILD_TYPE=Release \
      -DGAMMARAY_BUILD_UI=ON \
      -DGAMMARAY_PROBE_ONLY_BUILD=OFF
cmake --build build -j$(nproc)
sudo cmake --install build
```

### Package Managers

```bash
# Debian / Ubuntu
sudo apt install gammaray

# Arch Linux
sudo pacman -S gammaray

# macOS (Homebrew)
brew install gammaray

# Windows — download installer from https://www.kdab.com/gammaray
```

### CMake Integration for Your Project (optional in-process probe)

```cmake
# CMakeLists.txt
find_package(GammaRay QUIET)

if(GammaRay_FOUND)
    gammaray_add_probe(MyApp)          # optional: embed the probe
    target_link_libraries(MyApp PRIVATE GammaRay::Core)
endif()
```

---

## Probing a Qt Application

### Launch-and-Attach (most common)

```bash
# Launch your application under GammaRay
gammaray --inject-only ./myapp

# Or use the GUI launcher:
gammaray
# Then: File → Attach to Running Process  (select your PID)
```

### Attaching to a Running Process

```bash
gammaray --pid <PID>
```

### Remote Probing (e.g., embedded target)

```bash
# On the target device — start with network endpoint
GAMMARAY_SERVER_ADDRESS=tcp:0.0.0.0:11732 ./myapp

# On the host machine
gammaray --connect tcp://<device-ip>:11732
```

### Minimal Application Under Test

```cpp
// main.cpp  — ordinary Qt application, no GammaRay headers needed
#include <QApplication>
#include <QMainWindow>
#include <QPushButton>
#include <QVBoxLayout>
#include <QLabel>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    QMainWindow window;
    window.setWindowTitle("GammaRay Demo");

    QWidget *central = new QWidget(&window);
    QVBoxLayout *layout = new QVBoxLayout(central);

    QLabel  *label  = new QLabel("Hello GammaRay!", central);
    label->setObjectName("greetingLabel");          // shows up in QObject tree

    QPushButton *button = new QPushButton("Click me", central);
    button->setObjectName("clickButton");

    QObject::connect(button, &QPushButton::clicked,
                     label,  [label]() {
        label->setText("Button was clicked!");
    });

    layout->addWidget(label);
    layout->addWidget(button);
    window.setCentralWidget(central);
    window.show();

    return app.exec();
}
```

Run it under GammaRay:

```bash
gammaray ./gammaray_demo
```

---

## QObject Tree Inspector

GammaRay's **Object Inspector** shows the live QObject hierarchy.  The probe intercepts
`QObject::QObject()` and `QObject::~QObject()` to maintain an accurate, always-current
tree.

### Navigating the Tree (ASCII)

```
QApplication  [gammaray_demo]
├── QMainWindow  "MainWindow"
│   ├── QWidget  (central widget)
│   │   ├── QVBoxLayout
│   │   ├── QLabel        "greetingLabel"   text="Hello GammaRay!"
│   │   └── QPushButton   "clickButton"     text="Click me"
│   ├── QMenuBar
│   ├── QStatusBar
│   └── QToolBar  (none)
├── QStyle   "QFusionStyle"
└── QSessionManager
```

### Demonstrating Object Naming (C++)

Proper `objectName` usage dramatically improves GammaRay readability:

```cpp
#include <QObject>
#include <QTimer>
#include <QDebug>

class DataManager : public QObject
{
    Q_OBJECT
public:
    explicit DataManager(QObject *parent = nullptr)
        : QObject(parent)
    {
        setObjectName("DataManager");           // visible in GammaRay tree

        m_pollTimer = new QTimer(this);
        m_pollTimer->setObjectName("pollTimer");// visible as child node
        m_pollTimer->setInterval(1000);

        connect(m_pollTimer, &QTimer::timeout,
                this, &DataManager::onPollTimeout);
        m_pollTimer->start();
    }

signals:
    void dataReady(const QByteArray &data);

private slots:
    void onPollTimeout() {
        qDebug() << "Polling...";
        emit dataReady(QByteArray("sample"));
    }

private:
    QTimer *m_pollTimer = nullptr;
};
```

### Reading and Writing Properties at Runtime

GammaRay's property panel lets you change `QObject` properties live.  The same can
be done programmatically:

```cpp
// Enumerate all Q_PROPERTY entries of any QObject at runtime
void printProperties(QObject *obj)
{
    const QMetaObject *meta = obj->metaObject();

    qDebug() << "=== Properties of" << meta->className()
             << "(" << obj->objectName() << ") ===";

    for (int i = 0; i < meta->propertyCount(); ++i) {
        QMetaProperty prop = meta->property(i);
        QVariant value = prop.read(obj);
        qDebug() << " " << prop.name() << ":" << value
                 << (prop.isWritable() ? "[writable]" : "[read-only]");
    }
}

// Usage:
//   printProperties(myButton);
// Output:
//   === Properties of QPushButton (clickButton) ===
//     objectName : "clickButton"  [writable]
//     text       : "Click me"     [writable]
//     enabled    : true           [writable]
//     visible    : true           [writable]
//     ...
```

---

## Signal/Slot Connection Viewer

GammaRay's **Connections** tab shows every connection registered via `QObject::connect`,
including the sender, signal, receiver, slot, connection type (direct/queued/blocking),
and a live emission counter.

### Connection Types Illustrated (ASCII)

```
  Sender              Signal            Receiver            Slot / Lambda
  ──────────────────────────────────────────────────────────────────────
  QPushButton         clicked()    ──▶  DataManager         refreshData()
  QTimer(pollTimer)   timeout()    ──▶  DataManager         onPollTimeout()
  DataManager         dataReady()  ──▶  NetworkClient       sendPayload()
  DataManager         dataReady()  ──▶  LogWidget           appendLine()   [queued]
```

### Building a Richer Connection Scenario

```cpp
#include <QObject>
#include <QTimer>
#include <QNetworkAccessManager>
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QUrl>
#include <QDebug>

// ---------------------------------------------------------------------------
// Producer — emits periodic data
// ---------------------------------------------------------------------------
class Producer : public QObject
{
    Q_OBJECT
public:
    explicit Producer(QObject *parent = nullptr) : QObject(parent)
    {
        setObjectName("Producer");
        m_timer = new QTimer(this);
        m_timer->setObjectName("produceTimer");
        m_timer->setInterval(500);
        connect(m_timer, &QTimer::timeout, this, &Producer::produce);
    }

    void start() { m_timer->start(); }

signals:
    void valueProduced(int value);

private slots:
    void produce() {
        emit valueProduced(m_counter++);
    }

private:
    QTimer *m_timer = nullptr;
    int     m_counter = 0;
};

// ---------------------------------------------------------------------------
// Consumer — receives values, direct connection
// ---------------------------------------------------------------------------
class Consumer : public QObject
{
    Q_OBJECT
public:
    explicit Consumer(QObject *parent = nullptr) : QObject(parent)
    {
        setObjectName("Consumer");
    }

public slots:
    void onValue(int v) {
        qDebug() << objectName() << "received:" << v;
    }
};

// ---------------------------------------------------------------------------
// Wire them up — GammaRay will show all three connections
// ---------------------------------------------------------------------------
int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    Producer *prod    = new Producer(&app);
    Consumer *consA   = new Consumer(&app);
    Consumer *consB   = new Consumer(&app);
    consA->setObjectName("ConsumerA");
    consB->setObjectName("ConsumerB");

    // Direct connection  — consA lives in same thread
    QObject::connect(prod, &Producer::valueProduced,
                     consA, &Consumer::onValue,
                     Qt::DirectConnection);

    // Queued connection  — consB would normally be on another thread;
    // shown here for GammaRay demonstration
    QObject::connect(prod, &Producer::valueProduced,
                     consB, &Consumer::onValue,
                     Qt::QueuedConnection);

    // Lambda connection  — also visible in GammaRay
    QObject::connect(prod, &Producer::valueProduced,
                     &app, [](int v){
        qDebug() << "Lambda received:" << v;
    });

    prod->start();
    return app.exec();
}
```

### Programmatic Connection Inspection

```cpp
// Inspect connections without GammaRay, using Qt's own internals
// (GammaRay does this internally for its UI)
#include <QMetaObject>
#include <QMetaMethod>

void listConnections(QObject *sender, const char *signalName)
{
    const QMetaObject *meta = sender->metaObject();
    int idx = meta->indexOfSignal(QMetaObject::normalizedSignature(signalName));
    if (idx < 0) {
        qWarning() << "Signal not found:" << signalName;
        return;
    }
    qDebug() << "Connections for signal" << signalName << "on"
             << sender->objectName();
    // Note: direct introspection of connection internals requires
    // Qt internals or GammaRay's probe API; shown conceptually here.
}
```

---

## Qt Quick / Scene Graph Inspector

For QML applications GammaRay exposes the **Qt Quick scene graph** — the tree of
`QSGNode` objects that Qt Quick's renderer walks each frame.

### Sample Qt Quick Application

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("appTitle", "GammaRay QML Demo");
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));

    if (engine.rootObjects().isEmpty())
        return -1;

    return app.exec();
}
```

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    id: root
    objectName: "rootWindow"          // visible in GammaRay
    visible: true
    width: 640
    height: 480
    title: appTitle

    ColumnLayout {
        objectName: "mainLayout"
        anchors.centerIn: parent
        spacing: 12

        Text {
            objectName: "titleText"
            text: appTitle
            font.pixelSize: 24
            color: "#2c3e50"
        }

        Rectangle {
            objectName: "colorBox"
            width: 200; height: 200
            radius: 16
            color: mouseArea.containsMouse ? "#3498db" : "#2ecc71"

            MouseArea {
                objectName: "boxMouseArea"
                id: mouseArea
                anchors.fill: parent
                hoverEnabled: true
                onClicked: colorBox.color = Qt.rgba(Math.random(),
                                                     Math.random(),
                                                     Math.random(), 1)
            }

            Text {
                anchors.centerIn: parent
                text: "Click me"
                color: "white"
                font.pixelSize: 16
            }
        }

        Slider {
            objectName: "opacitySlider"
            Layout.fillWidth: true
            from: 0.0; to: 1.0; value: 1.0
            onValueChanged: colorBox.opacity = value
        }
    }
}
```

### Scene Graph Node Tree (ASCII)

As shown by GammaRay's Scene Graph plugin:

```
QSGRootNode  [rootWindow]
└── QSGTransformNode
    └── QSGOpacityNode
        ├── QSGTransformNode   (ColumnLayout)
        │   ├── QSGGeometryNode  "titleText"   [ClipNode → TextNode]
        │   ├── QSGTransformNode "colorBox"
        │   │   ├── QSGGeometryNode  (rectangle fill, color=#2ecc71)
        │   │   └── QSGGeometryNode  "Click me" (text)
        │   └── QSGTransformNode "opacitySlider"
        │       ├── QSGGeometryNode  (groove)
        │       └── QSGGeometryNode  (handle)
        └── QSGClipNode  (window border)
```

### Accessing Scene Graph Programmatically

```cpp
#include <QQuickItem>
#include <QSGNode>

// Walk the scene graph tree recursively (mirrors what GammaRay shows)
void walkSceneGraph(QSGNode *node, int depth = 0)
{
    if (!node) return;

    QString indent(depth * 2, ' ');
    QString type;
    switch (node->type()) {
        case QSGNode::BasicNodeType:     type = "BasicNode";     break;
        case QSGNode::GeometryNodeType:  type = "GeometryNode";  break;
        case QSGNode::TransformNodeType: type = "TransformNode"; break;
        case QSGNode::ClipNodeType:      type = "ClipNode";      break;
        case QSGNode::OpacityNodeType:   type = "OpacityNode";   break;
        default:                          type = "RootNode";      break;
    }

    qDebug().noquote() << indent << type
                       << "(children:" << node->childCount() << ")";

    for (QSGNode *child = node->firstChild(); child; child = child->nextSibling())
        walkSceneGraph(child, depth + 1);
}

// Called from QQuickItem::updatePaintNode or a QQuickWindow::afterRendering slot:
//   walkSceneGraph(window->contentItem()->updatePaintNode(nullptr, nullptr));
```

---

## State Machine Inspector

GammaRay's **State Machine** plugin provides a real-time animated diagram of any
`QStateMachine` or SCXML state chart in the application.  Active states are highlighted
and transition edges flash when fired.

### Traffic-Light State Machine Example

```cpp
// trafficlight.h
#pragma once
#include <QObject>
#include <QStateMachine>
#include <QState>
#include <QTimer>

class TrafficLight : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString currentColor READ currentColor NOTIFY colorChanged)

public:
    explicit TrafficLight(QObject *parent = nullptr);
    void start();
    QString currentColor() const { return m_currentColor; }

signals:
    void colorChanged(const QString &color);

private:
    void setupMachine();

    QStateMachine *m_machine  = nullptr;
    QState        *m_red      = nullptr;
    QState        *m_redAmber = nullptr;
    QState        *m_green    = nullptr;
    QState        *m_amber    = nullptr;
    QTimer        *m_timer    = nullptr;
    QString        m_currentColor;
};
```

```cpp
// trafficlight.cpp
#include "trafficlight.h"
#include <QDebug>

TrafficLight::TrafficLight(QObject *parent) : QObject(parent)
{
    setObjectName("TrafficLight");       // visible in GammaRay
    setupMachine();
}

void TrafficLight::setupMachine()
{
    m_machine  = new QStateMachine(this);
    m_machine->setObjectName("TrafficLightSM");   // GammaRay will label the machine

    m_timer    = new QTimer(this);
    m_timer->setObjectName("lightTimer");
    m_timer->setSingleShot(true);

    // ── States ──────────────────────────────────────────────────────────
    m_red      = new QState(m_machine);   m_red->setObjectName("Red");
    m_redAmber = new QState(m_machine);   m_redAmber->setObjectName("RedAmber");
    m_green    = new QState(m_machine);   m_green->setObjectName("Green");
    m_amber    = new QState(m_machine);   m_amber->setObjectName("Amber");

    m_machine->setInitialState(m_red);

    // ── Entry actions (GammaRay shows these in state detail panel) ──────
    connect(m_red, &QState::entered, this, [this]() {
        m_currentColor = "Red";
        emit colorChanged(m_currentColor);
        qDebug() << ">> RED";
        m_timer->start(3000);
    });
    connect(m_redAmber, &QState::entered, this, [this]() {
        m_currentColor = "Red+Amber";
        emit colorChanged(m_currentColor);
        qDebug() << ">> RED+AMBER";
        m_timer->start(1000);
    });
    connect(m_green, &QState::entered, this, [this]() {
        m_currentColor = "Green";
        emit colorChanged(m_currentColor);
        qDebug() << ">> GREEN";
        m_timer->start(3000);
    });
    connect(m_amber, &QState::entered, this, [this]() {
        m_currentColor = "Amber";
        emit colorChanged(m_currentColor);
        qDebug() << ">> AMBER";
        m_timer->start(1500);
    });

    // ── Transitions (QSignalTransition on timer timeout) ─────────────────
    m_red->addTransition(m_timer, &QTimer::timeout, m_redAmber);
    m_redAmber->addTransition(m_timer, &QTimer::timeout, m_green);
    m_green->addTransition(m_timer, &QTimer::timeout, m_amber);
    m_amber->addTransition(m_timer, &QTimer::timeout, m_red);
}

void TrafficLight::start()
{
    m_machine->start();
}
```

### State Machine Diagram (ASCII)

```
  ┌─────────────────────────────────────────────────────────────────┐
  │                  TrafficLightSM  (QStateMachine)                │
  │                                                                 │
  │   ┌───────┐  3s   ┌──────────┐  1s   ┌───────┐  3s   ┌───────┐  │
  │   │  Red  │──────▶│ RedAmber │──────▶│ Green │──────▶│ Amber │  │
  │   └───────┘       └──────────┘       └───────┘       └───┬───┘  │
  │       ▲                                                  │ 1.5s │
  │       └──────────────────────────────────────────────────┘      │
  │                                                                 │
  │   [Active state is highlighted in GammaRay in real time]        │
  └─────────────────────────────────────────────────────────────────┘
```

### Nested State Example

```cpp
// Hierarchical state — GammaRay renders the nesting visually
QState *operational = new QState(m_machine);
operational->setObjectName("Operational");

QState *idle    = new QState(operational);
idle->setObjectName("Idle");

QState *working = new QState(operational);
working->setObjectName("Working");

operational->setInitialState(idle);

QState *error = new QState(m_machine);
error->setObjectName("Error");

// Any state inside Operational can jump to Error
operational->addTransition(this, &MyClass::errorOccurred, error);
```

---

## Network Traffic Inspector

GammaRay's **Network** plugin hooks into Qt's `QNetworkAccessManager` and records every
HTTP/HTTPS request and reply, including headers, status codes, timing, and payload.

### Network Client Setup

```cpp
// networkclient.h
#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QUrl>

class NetworkClient : public QObject
{
    Q_OBJECT
public:
    explicit NetworkClient(QObject *parent = nullptr);
    void fetchUrl(const QUrl &url);

signals:
    void fetchFinished(int statusCode, const QByteArray &body);
    void fetchError(const QString &errorString);

private slots:
    void onReplyFinished(QNetworkReply *reply);

private:
    QNetworkAccessManager *m_nam = nullptr;
};
```

```cpp
// networkclient.cpp
#include "networkclient.h"
#include <QNetworkRequest>
#include <QDebug>

NetworkClient::NetworkClient(QObject *parent) : QObject(parent)
{
    setObjectName("NetworkClient");

    m_nam = new QNetworkAccessManager(this);
    m_nam->setObjectName("NetworkAccessManager");   // GammaRay labels it

    // GammaRay hooks this signal to intercept all replies
    connect(m_nam, &QNetworkAccessManager::finished,
            this,  &NetworkClient::onReplyFinished);
}

void NetworkClient::fetchUrl(const QUrl &url)
{
    QNetworkRequest request(url);

    // Custom headers — visible in GammaRay's request detail panel
    request.setHeader(QNetworkRequest::UserAgentHeader,
                      "GammaRayDemoApp/1.0");
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::NoLessSafeRedirectPolicy);

    qDebug() << "Fetching:" << url.toString();
    m_nam->get(request);
}

void NetworkClient::onReplyFinished(QNetworkReply *reply)
{
    const int statusCode =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();

    if (reply->error() != QNetworkReply::NoError) {
        qWarning() << "Network error:" << reply->errorString();
        emit fetchError(reply->errorString());
    } else {
        QByteArray body = reply->readAll();
        qDebug() << "Status:" << statusCode
                 << "  Bytes:" << body.size();
        emit fetchFinished(statusCode, body);
    }

    reply->deleteLater();   // GammaRay tracks the reply lifetime
}
```

### Network Traffic View (ASCII)

```
  GammaRay — Network Inspector
  ┌─────────────────────────────────────────────────────────────────────┐
  │  #  │ Method │ URL                       │ Status │ Size  │ Time    │
  │─────┼────────┼───────────────────────────┼────────┼───────┼─────────│
  │  1  │ GET    │ https://api.example.com/v1│  200   │  4 KB │  142 ms │
  │  2  │ GET    │ https://api.example.com/v1│  200   │  1 KB │   87 ms │
  │  3  │ POST   │ https://api.example.com/lo│  201   │ 512 B │  210 ms │
  │  4  │ GET    │ https://cdn.example.com/im│  304   │   0 B │   23 ms │
  └─────────────────────────────────────────────────────────────────────┘
  Selected: #1
  ┌── Request Headers ──────────────┐  ┌── Response Headers ────────────┐
  │ User-Agent: GammaRayDemoApp/1.0 │  │ Content-Type: application/json │
  │ Accept:     */*                 │  │ Content-Length: 4096           │
  │ Connection: keep-alive          │  │ Cache-Control: max-age=300     │
  └─────────────────────────────────┘  └────────────────────────────────┘
```

### Logging Network Activity Programmatically

```cpp
// Mirror what GammaRay does — useful for CI or headless environments
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QElapsedTimer>

class NetworkLogger : public QObject
{
    Q_OBJECT
public:
    explicit NetworkLogger(QNetworkAccessManager *nam, QObject *parent = nullptr)
        : QObject(parent)
    {
        setObjectName("NetworkLogger");
        connect(nam, &QNetworkAccessManager::finished,
                this, &NetworkLogger::logReply);
    }

private slots:
    void logReply(QNetworkReply *reply)
    {
        int status = reply->attribute(
            QNetworkRequest::HttpStatusCodeAttribute).toInt();

        qDebug() << "[NET]"
                 << reply->request().url().toString()
                 << "->" << status
                 << "(" << reply->size() << "bytes )";

        // Log all response headers
        for (const QByteArray &header : reply->rawHeaderList()) {
            qDebug() << "   " << header << ":"
                     << reply->rawHeader(header);
        }
    }
};
```

---

## In-Process GammaRay Integration

For embedded targets or automated testing you can embed GammaRay's probe directly in
the application binary.

```cpp
// In-process launch — no separate gammaray binary needed
#include <probe.h>   // GammaRay probe header

int main(int argc, char *argv[])
{
    // Start probe before QApplication so object construction is captured
    GammaRay::Probe::startupHook();

    QApplication app(argc, argv);

    // ... create your widgets ...

    // Optional: connect probe to a running GammaRay client on port 11732
    // (set via environment: GAMMARAY_SERVER_ADDRESS=tcp:0.0.0.0:11732)

    return app.exec();
}
```

```cmake
# CMakeLists.txt (in-process)
find_package(GammaRay REQUIRED)

target_link_libraries(MyApp PRIVATE GammaRay::Core)
target_compile_definitions(MyApp PRIVATE GAMMARAY_INPROCESS)
```

---

## Custom GammaRay Plugins

GammaRay exposes a plugin API so you can write your own introspection panels for
domain-specific objects.

### Minimal Plugin Skeleton

```cpp
// myplugin.h
#pragma once
#include <core/toolfactory.h>
#include <core/objecttypefilterproxymodel.h>
#include <QObject>

class MyWidget;

// The interface between probe and UI is declared here
class MyPlugin : public GammaRay::ToolFactory
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "com.example.MyPlugin")
    Q_INTERFACES(GammaRay::ToolFactory)

public:
    explicit MyPlugin(QObject *parent = nullptr);

    // Return the name shown in GammaRay's left sidebar
    QString name() const override { return "My Inspector"; }

    // Types this plugin handles
    QStringList supportedTypes() const override {
        return { "MyDomainObject" };
    }

    // Called by the probe when a matching object is created
    void init(GammaRay::ProbeInterface *probe) override;

    // Create the widget shown in the GammaRay client
    QWidget *createWidget(QWidget *parentWidget) override;
};
```

```cpp
// myplugin.cpp
#include "myplugin.h"
#include <core/probeinterface.h>
#include <QLabel>

MyPlugin::MyPlugin(QObject *parent) : GammaRay::ToolFactory(parent) {}

void MyPlugin::init(GammaRay::ProbeInterface *probe)
{
    // Access the probe's object store
    connect(probe->probe(), &QObject::destroyed,
            this, [](){ qDebug() << "Probe destroyed"; });
}

QWidget *MyPlugin::createWidget(QWidget *parentWidget)
{
    // Return your custom inspection widget
    auto *label = new QLabel("My Domain Inspector", parentWidget);
    return label;
}
```

```cmake
# Plugin CMakeLists.txt
find_package(GammaRay REQUIRED)

add_library(myplugin MODULE myplugin.cpp myplugin.h)
target_link_libraries(myplugin PRIVATE GammaRay::Core GammaRay::UI)

install(TARGETS myplugin
        LIBRARY DESTINATION ${GAMMARAY_PLUGIN_INSTALL_DIR})
```

---

## Scripting and Automation

GammaRay exposes a JavaScript scripting console that can interact with any QObject
in the target process.

### Script Examples (GammaRay Console)

```javascript
// Find all QLabel instances in the process
var labels = ObjectBrowser.find("QLabel");
labels.forEach(function(l) {
    print(l.objectName + " text=" + l.text);
});

// Change a property live
var btn = ObjectBrowser.findOne("clickButton");
if (btn) {
    btn.text = "Modified at runtime!";
    btn.enabled = false;
}

// Trigger a signal programmatically
var timer = ObjectBrowser.findOne("pollTimer");
if (timer) {
    timer.start(200);   // Speed up polling for testing
}
```

### Triggering Scripted Inspection from C++

```cpp
// Expose custom objects to the GammaRay script engine
#include <QObject>
#include <QVariant>

class InspectableEngine : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int frameRate READ frameRate WRITE setFrameRate NOTIFY frameRateChanged)
    Q_PROPERTY(bool debugOverlay READ debugOverlay WRITE setDebugOverlay)

public:
    explicit InspectableEngine(QObject *parent = nullptr) : QObject(parent)
    {
        setObjectName("RenderEngine");   // scriptable from GammaRay console
    }

    int  frameRate()    const { return m_frameRate; }
    bool debugOverlay() const { return m_debugOverlay; }

    void setFrameRate(int fps) {
        if (m_frameRate == fps) return;
        m_frameRate = fps;
        emit frameRateChanged(fps);
    }

    void setDebugOverlay(bool on) { m_debugOverlay = on; }

    // Invocable from the GammaRay scripting console:
    //   engine.dumpStats()
    Q_INVOKABLE void dumpStats() const {
        qDebug() << "=== RenderEngine Stats ==="
                 << "\n  frameRate:"    << m_frameRate
                 << "\n  debugOverlay:" << m_debugOverlay;
    }

signals:
    void frameRateChanged(int fps);

private:
    int  m_frameRate    = 60;
    bool m_debugOverlay = false;
};
```

---

## Best Practices and Tips

### 1. Always Set `objectName`

```cpp
// BAD  — object appears as unnamed in GammaRay tree
QTimer *t = new QTimer(this);

// GOOD — immediately identifiable
QTimer *t = new QTimer(this);
t->setObjectName("refreshTimer");
```

### 2. Use `Q_CLASSINFO` for Richer GammaRay Metadata

```cpp
class MyService : public QObject
{
    Q_OBJECT
    Q_CLASSINFO("GammaRay.Label",   "Payment Service")
    Q_CLASSINFO("GammaRay.Version", "2.1")
    // ...
};
```

### 3. Avoid Anonymous Connections in Hot Paths

```cpp
// Harder to identify in GammaRay (connection shows "lambda")
connect(src, &Source::ready, this, [this](){ doWork(); });

// Easier to trace (shows named slot)
connect(src, &Source::ready, this, &MyClass::onSourceReady);
```

### 4. Use `QLoggingCategory` Alongside GammaRay

```cpp
Q_LOGGING_CATEGORY(lcNetwork, "app.network")
Q_LOGGING_CATEGORY(lcRender,  "app.render")

// GammaRay's log viewer can filter by category
qCDebug(lcNetwork) << "Request dispatched:" << url;
qCDebug(lcRender)  << "Frame rendered in"   << elapsed << "ms";
```

### 5. Naming Convention Summary (ASCII)

```
  ┌────────────────────────────────────────────────────────────┐
  │           Recommended objectName conventions               │
  │                                                            │
  │  QTimer      →  <purpose>Timer    e.g. "refreshTimer"      │
  │  QThread     →  <role>Thread      e.g. "workerThread"      │
  │  QWidget     →  <role>Widget      e.g. "settingsPanel"     │
  │  QStateMach. →  <domain>SM        e.g. "trafficLightSM"    │
  │  QNAManager  →  <service>Nam      e.g. "apiNam"            │
  │  QAbsModel   →  <data>Model       e.g. "userListModel"     │
  └────────────────────────────────────────────────────────────┘
```

### 6. Remote Debugging Checklist

```
  [ ] GAMMARAY_SERVER_ADDRESS=tcp:0.0.0.0:11732  set in environment
  [ ] Port 11732 open in firewall
  [ ] GammaRay version on host == version of probe on device
  [ ] Qt version of probe matches Qt version used to build the app
  [ ] App built with -g for richest property/type information
```

---

## Summary

GammaRay is an essential **zero-code-change** introspection tool for Qt applications.
By injecting a probe into any running Qt process it provides a live, structured window
into the entire Qt meta-object runtime.

### What Each Inspector Gives You

```
  ┌──────────────────────┬─────────────────────────────────────────────┐
  │  GammaRay Plugin     │  Primary Value                              │
  ├──────────────────────┼─────────────────────────────────────────────┤
  │  QObject Tree        │  Find leaked / orphaned / misparented       │
  │                      │  objects; live property editing             │
  ├──────────────────────┼─────────────────────────────────────────────┤
  │  Signal/Slot View    │  Detect missing connections, double         │
  │                      │  connections, and signal storm hot spots    │
  ├──────────────────────┼─────────────────────────────────────────────┤
  │  Scene Graph         │  Diagnose QML rendering glitches, invisible │
  │                      │  nodes, wrong z-order, geometry issues      │
  ├──────────────────────┼─────────────────────────────────────────────┤
  │  State Machine       │  Verify correct state transitions; spot     │
  │                      │  unreachable states in live traffic         │
  ├──────────────────────┼─────────────────────────────────────────────┤
  │  Network Inspector   │  Audit HTTP traffic, headers, status codes  │
  │                      │  without a separate proxy or Wireshark      │
  ├──────────────────────┼─────────────────────────────────────────────┤
  │  Timer Inspector     │  Identify stale or misfiring timers that    │
  │                      │  drain battery or cause jank                │
  └──────────────────────┴─────────────────────────────────────────────┘
```

### Key Takeaways

- GammaRay **requires no code changes** to the application being inspected.
- It works with both **C++ and QML** Qt applications on Desktop, Embedded, and Android.
- Setting meaningful `objectName` values dramatically improves readability in all panels.
- The **probe must match the Qt version** of the target application exactly.
- For CI environments, GammaRay can run **in-process** or be driven by its **scripting API**.
- Custom plugins let you expose **domain-specific objects** in the same introspection UI.

GammaRay transforms Qt debugging from a guesswork activity into a precise, visual
inspection process — making it indispensable for both development and post-release
diagnostics of complex Qt applications.

---

*Document covers GammaRay 2.x / Qt 5.15 – Qt 6.x.  
Source: https://github.com/KDAB/GammaRay*