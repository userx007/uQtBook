# 57. Qt WebSockets & MQTT

- **Protocol architecture** — ASCII diagrams of the WebSocket handshake, MQTT pub/sub topology, QoS 0/1/2 handshake flows, and topic wildcards
- **`QWebSocket` client & `QWebSocketServer`** — complete echo server with multi-client management, binary frame parsing
- **Framing & Ping/Pong** — a production-grade keep-alive class with missed-pong detection and RTT measurement
- **`QMqttClient`** — publisher with last-will messages and retained status announcements, subscriber with wildcard topic filters
- **Live QML models** — a full `QAbstractListModel` subclass (`SensorModel`) with `addOrUpdate` logic wired to both WebSocket and MQTT sources, plus the QML `ListView` delegate
- **Reconnection** — exponential back-off with a cap for WebSockets; `keepAlive` + `stateChanged` for MQTT
- **TLS** — `QSslConfiguration` patterns for both `wss://` and port-8883 MQTTS, including mutual TLS

## Table of Contents

1. [Overview](#overview)
2. [Protocol Architecture](#protocol-architecture)
3. [QWebSocket Client](#qwebsocket-client)
4. [QWebSocketServer](#qwebsocketserver)
5. [WebSocket Framing & Ping/Pong](#websocket-framing--pingpong)
6. [QtMqtt for IoT Telemetry](#qtmqtt-for-iot-telemetry)
7. [MQTT Topics, QoS, and Retained Messages](#mqtt-topics-qos-and-retained-messages)
8. [Connecting WebSocket Data to Live QML Models](#connecting-websocket-data-to-live-qml-models)
9. [Combining WebSockets and MQTT in One Application](#combining-websockets-and-mqtt-in-one-application)
10. [Error Handling and Reconnection](#error-handling-and-reconnection)
11. [Security: TLS for WebSockets and MQTT](#security-tls-for-websockets-and-mqtt)
12. [Summary](#summary)

---

## Overview

Qt provides two powerful real-time communication mechanisms:

- **Qt WebSockets** (`Qt::WebSockets`) — A full-duplex, persistent TCP channel
  layered over HTTP upgrade, following RFC 6455. Ideal for browser-to-server or
  server-to-server streaming.
- **Qt MQTT** (`Qt::Mqtt`) — An implementation of the MQTT 3.1.1 / 5.0 publish-
  subscribe protocol tailored for constrained IoT devices, telemetry pipelines,
  and message brokering.

Both modules integrate naturally with Qt's signal/slot system and event loop,
and both can be connected to QML models to drive live UI updates without manual
polling.

### Module Setup in CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.21)
project(MyIoTApp LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS
    Core Widgets Quick
    WebSockets   # Qt::WebSockets
    Mqtt         # Qt::Mqtt
)

qt_standard_project_setup()

qt_add_executable(MyIoTApp main.cpp)

target_link_libraries(MyIoTApp PRIVATE
    Qt6::Core Qt6::Widgets Qt6::Quick
    Qt6::WebSockets Qt6::Mqtt
)
```

### Module Setup in qmake

```pro
QT += core widgets quick websockets mqtt
```

---

## Protocol Architecture

```
┌─────────────────────────────────────────────────────────────────────┐
│                        TRANSPORT LAYER                              │
│                                                                     │
│   ┌─────────────────────────┐   ┌───────────────────────────────┐   │
│   │      WebSocket          │   │           MQTT                │   │
│   │  (RFC 6455 over TCP)    │   │   (ISO/IEC 20922, port 1883)  │   │
│   │                         │   │                               │   │
│   │  Client ←──────► Server │   │  Publisher ──► Broker         │   │
│   │   (full duplex)         │   │  Subscriber ◄── Broker        │   │
│   │                         │   │  (pub/sub via topics)         │   │
│   └─────────────────────────┘   └───────────────────────────────┘   │
│              │                                   │                  │
│              ▼                                   ▼                  │
│   ┌─────────────────────────┐   ┌───────────────────────────────┐   │
│   │    QWebSocket           │   │       QMqttClient             │   │
│   │    QWebSocketServer     │   │       QMqttSubscription       │   │
│   └─────────────────────────┘   └───────────────────────────────┘   │
│                                                                     │
│                     Qt Signal/Slot Bridge                           │
│                              │                                      │
│                              ▼                                      │
│              ┌───────────────────────────────┐                      │
│              │     QAbstractListModel /      │                      │
│              │     QML ListModel / Property  │                      │
│              └───────────────────────────────┘                      │
└─────────────────────────────────────────────────────────────────────┘
```

### WebSocket Handshake Flow

```
Client                                Server
  │                                     │
  │──── HTTP GET /chat HTTP/1.1 ───────►│
  │     Upgrade: websocket              │
  │     Connection: Upgrade             │
  │     Sec-WebSocket-Key: <base64>     │
  │                                     │
  │◄─── HTTP/1.1 101 Switching ─────────│
  │     Protocols                       │
  │     Upgrade: websocket              │
  │     Sec-WebSocket-Accept: <hash>    │
  │                                     │
  │◄═══════ Full-duplex Frames ════════►│
  │    TEXT / BINARY / PING / PONG /    │
  │         CLOSE frames                │
```

---

## QWebSocket Client

`QWebSocket` is the client-side class. It wraps a TCP connection and implements
the WebSocket framing protocol transparently. Communication happens entirely
through Qt signals and slots.

### Basic Client

```cpp
// wsclient.h
#pragma once
#include <QObject>
#include <QWebSocket>

class WsClient : public QObject
{
    Q_OBJECT
public:
    explicit WsClient(const QUrl &url, QObject *parent = nullptr);

public slots:
    void sendMessage(const QString &message);

signals:
    void messageReceived(const QString &message);
    void connected();
    void disconnected();

private slots:
    void onConnected();
    void onTextMessageReceived(const QString &message);
    void onError(QAbstractSocket::SocketError error);

private:
    QWebSocket m_socket;
    QUrl       m_url;
};
```

```cpp
// wsclient.cpp
#include "wsclient.h"
#include <QDebug>

WsClient::WsClient(const QUrl &url, QObject *parent)
    : QObject(parent), m_url(url)
{
    connect(&m_socket, &QWebSocket::connected,
            this, &WsClient::onConnected);

    connect(&m_socket, &QWebSocket::textMessageReceived,
            this, &WsClient::onTextMessageReceived);

    connect(&m_socket, &QWebSocket::disconnected,
            this, &WsClient::disconnected);

    connect(&m_socket,
            QOverload<QAbstractSocket::SocketError>::of(&QWebSocket::error),
            this, &WsClient::onError);

    // Open the WebSocket connection
    m_socket.open(url);
}

void WsClient::onConnected()
{
    qDebug() << "WebSocket connected to" << m_url;
    emit connected();

    // Send an initial handshake message
    m_socket.sendTextMessage(QStringLiteral(R"({"type":"hello","client":"Qt"})"));
}

void WsClient::onTextMessageReceived(const QString &message)
{
    qDebug() << "Received:" << message;
    emit messageReceived(message);
}

void WsClient::sendMessage(const QString &message)
{
    if (m_socket.state() == QAbstractSocket::ConnectedState)
        m_socket.sendTextMessage(message);
    else
        qWarning() << "Cannot send — socket not connected";
}

void WsClient::onError(QAbstractSocket::SocketError error)
{
    qWarning() << "WebSocket error:" << error
               << m_socket.errorString();
}
```

### Binary Frame Client

```cpp
// Sending and receiving binary frames (e.g., sensor data packets)
void WsClient::sendBinaryFrame(const QByteArray &data)
{
    m_socket.sendBinaryMessage(data);
}

// In constructor, also connect binaryMessageReceived:
connect(&m_socket, &QWebSocket::binaryMessageReceived,
        this, [this](const QByteArray &data) {
    // Parse a simple 8-byte sensor packet: [uint32 id][float value]
    if (data.size() >= 8) {
        QDataStream ds(data);
        ds.setByteOrder(QDataStream::BigEndian);
        quint32 sensorId;
        float   value;
        ds >> sensorId >> value;
        qDebug() << "Sensor" << sensorId << "=" << value;
    }
});
```

---

## QWebSocketServer

`QWebSocketServer` listens for incoming WebSocket upgrade requests. It manages
multiple concurrent `QWebSocket` client connections, each delivered via the
`newConnection()` signal.

### Echo Server

```cpp
// wsserver.h
#pragma once
#include <QObject>
#include <QWebSocketServer>
#include <QList>
#include <QWebSocket>

class WsServer : public QObject
{
    Q_OBJECT
public:
    explicit WsServer(quint16 port, QObject *parent = nullptr);
    ~WsServer();

    void broadcastTextMessage(const QString &message);

private slots:
    void onNewConnection();
    void onTextMessageReceived(const QString &message);
    void onClientDisconnected();

private:
    QWebSocketServer          *m_server;
    QList<QWebSocket *>        m_clients;
};
```

```cpp
// wsserver.cpp
#include "wsserver.h"
#include <QDebug>

WsServer::WsServer(quint16 port, QObject *parent)
    : QObject(parent)
    , m_server(new QWebSocketServer(QStringLiteral("Qt Echo Server"),
                                    QWebSocketServer::NonSecureMode, this))
{
    if (m_server->listen(QHostAddress::Any, port)) {
        qDebug() << "WebSocket server listening on port" << port;
        connect(m_server, &QWebSocketServer::newConnection,
                this, &WsServer::onNewConnection);
    } else {
        qWarning() << "Failed to start server:" << m_server->errorString();
    }
}

WsServer::~WsServer()
{
    m_server->close();
    qDeleteAll(m_clients);
}

void WsServer::onNewConnection()
{
    QWebSocket *client = m_server->nextPendingConnection();

    connect(client, &QWebSocket::textMessageReceived,
            this, &WsServer::onTextMessageReceived);
    connect(client, &QWebSocket::disconnected,
            this, &WsServer::onClientDisconnected);

    m_clients.append(client);
    qDebug() << "New client:" << client->peerAddress().toString()
             << "total:" << m_clients.size();

    client->sendTextMessage(QStringLiteral(R"({"type":"welcome"})"));
}

void WsServer::onTextMessageReceived(const QString &message)
{
    QWebSocket *sender = qobject_cast<QWebSocket *>(this->sender());
    qDebug() << "Message from" << sender->peerAddress().toString()
             << ":" << message;

    // Echo back to sender and broadcast to all others
    sender->sendTextMessage(QStringLiteral("echo: ") + message);
    broadcastTextMessage(message);
}

void WsServer::onClientDisconnected()
{
    QWebSocket *client = qobject_cast<QWebSocket *>(this->sender());
    qDebug() << "Client disconnected:" << client->peerAddress().toString();
    m_clients.removeAll(client);
    client->deleteLater();
}

void WsServer::broadcastTextMessage(const QString &message)
{
    for (QWebSocket *client : std::as_const(m_clients))
        client->sendTextMessage(message);
}
```

### Multi-Client Topology

```
                    ┌───────────────────────────────┐
                    │       QWebSocketServer        │
                    │    listen(:8080)              │
                    │                               │
                    │  m_clients[]                  │
                    │  ┌───────┐ ┌───────┐  ┌─────┐ │
                    │  │ WS[0] │ │ WS[1] │  │ ... │ │
                    │  └───┬───┘ └───┬───┘  └──┬──┘ │
                    └──────┼─────────┼─────────┼────┘
                           │         │         │
                    ┌──────┘  ┌──────┘  ┌──────┘
                    │         │         │
                 Client A  Client B  Client C
                (Browser) (Qt App)  (Python)
```

---

## WebSocket Framing & Ping/Pong

The WebSocket protocol defines several frame types. Qt exposes the most
important ones directly.

### Frame Types

```
 0                   1                   2                   3
 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1 2 3 4 5 6 7 8 9 0 1
┌─┬─┬─┬─┬───────┬─┬───────────────────────────────────────────────┐
│F│R│R│R│opcode │M│    Payload length (7 / 7+16 / 7+64 bits)      │
│I│S│S│S│ 4 bits│A│                                               │
│N│V│V│V│       │S│                                               │
│ │1│2│3│       │K│                                               │
├─┴─┴─┴─┴───────┴─┴───────────────────────────────────────────────┤
│  Masking key (32 bits, present only if MASK bit is set)         │
├─────────────────────────────────────────────────────────────────┤
│  Payload data                                                   │
└─────────────────────────────────────────────────────────────────┘

Opcodes:
  0x0  Continuation frame
  0x1  Text frame       ←── QWebSocket::sendTextMessage()
  0x2  Binary frame     ←── QWebSocket::sendBinaryMessage()
  0x8  Close frame      ←── QWebSocket::close()
  0x9  Ping frame       ←── QWebSocket::ping()
  0xA  Pong frame       (automatic reply, or QWebSocket::pong())
```

### Ping/Pong Keep-Alive

```cpp
// keepalive.h
#pragma once
#include <QObject>
#include <QWebSocket>
#include <QTimer>
#include <QElapsedTimer>

class KeepAliveWsClient : public QObject
{
    Q_OBJECT
public:
    explicit KeepAliveWsClient(const QUrl &url, QObject *parent = nullptr);

    // Round-trip latency from last ping/pong exchange
    qint64 latencyMs() const { return m_latencyMs; }

signals:
    void latencyUpdated(qint64 ms);
    void connectionLost();

private slots:
    void sendPing();
    void onPong(quint64 elapsedMs, const QByteArray &payload);

private:
    QWebSocket   m_socket;
    QTimer       m_pingTimer;
    QElapsedTimer m_pingElapsed;
    qint64       m_latencyMs = -1;
    int          m_missedPongs = 0;

    static constexpr int kPingIntervalMs  = 5000;  // 5 s
    static constexpr int kMaxMissedPongs  = 3;
};
```

```cpp
// keepalive.cpp
#include "keepalive.h"
#include <QDebug>

KeepAliveWsClient::KeepAliveWsClient(const QUrl &url, QObject *parent)
    : QObject(parent)
{
    connect(&m_socket, &QWebSocket::connected, this, [this]() {
        m_pingTimer.start();
    });

    connect(&m_socket, &QWebSocket::pong,
            this, &KeepAliveWsClient::onPong);

    // ping timer fires every kPingIntervalMs
    m_pingTimer.setInterval(kPingIntervalMs);
    connect(&m_pingTimer, &QTimer::timeout,
            this, &KeepAliveWsClient::sendPing);

    m_socket.open(url);
}

void KeepAliveWsClient::sendPing()
{
    if (m_socket.state() != QAbstractSocket::ConnectedState) {
        m_pingTimer.stop();
        return;
    }

    ++m_missedPongs;
    if (m_missedPongs > kMaxMissedPongs) {
        qWarning() << "Too many missed pongs — connection considered lost";
        m_pingTimer.stop();
        m_socket.abort();
        emit connectionLost();
        return;
    }

    m_pingElapsed.restart();
    // Qt sends a PING frame; payload is arbitrary binary data
    m_socket.ping(QByteArrayLiteral("qt-ping"));
}

void KeepAliveWsClient::onPong(quint64 /*elapsedMs*/,
                               const QByteArray &payload)
{
    m_missedPongs = 0;                         // reset on receipt
    m_latencyMs   = m_pingElapsed.elapsed();   // measure round-trip
    qDebug() << "Pong received. RTT:" << m_latencyMs
             << "ms  payload:" << payload;
    emit latencyUpdated(m_latencyMs);
}
```

### Ping/Pong Timeline

```
Client                    Server
  │                          │
  │──[PING "qt-ping"]───────►│
  │  (start timer)           │  (automatic pong reply from server)
  │                          │
  │◄──[PONG "qt-ping"]───────│
  │  (stop timer → RTT)      │
  │                          │
  │──[PING "qt-ping"]───────►│  (next interval)
  │                          │
  │     ... (no pong) ...    │  (server unresponsive)
  │──[PING "qt-ping"]───────►│  (missed count = 2)
  │──[PING "qt-ping"]───────►│  (missed count = 3 → abort)
  │                          │
  │  connectionLost()        │
```

---

## QtMqtt for IoT Telemetry

The `QtMqtt` module provides a full MQTT 3.1.1 client (`QMqttClient`) and
supporting classes. It supports publish, subscribe, QoS levels 0/1/2, retained
messages, last-will messages, and clean sessions.

### MQTT Architecture

```
┌──────────────┐  publish("sensors/temp")   ┌─────────────────┐
│ Temperature  │ ─────────────────────────► │                 │
│  Sensor      │                            │  MQTT Broker    │
│ (Publisher)  │                            │  (e.g. Mosquitto│
└──────────────┘                            │   port 1883)    │
                                            │                 │
┌──────────────┐  subscribe("sensors/#")    │                 │
│  Qt Dashboard│ ◄───────────────────────── │                 │
│  (Subscriber)│                            │                 │
└──────────────┘                            └─────────────────┘
                                                    ▲
┌──────────────┐  publish("sensors/humidity")       │
│  Humidity    │ ─────────────────────────────────► │
│  Sensor      │
└──────────────┘
```

### QMqttClient — Publisher

```cpp
// mqttpublisher.h
#pragma once
#include <QObject>
#include <QMqttClient>
#include <QTimer>

class MqttPublisher : public QObject
{
    Q_OBJECT
public:
    explicit MqttPublisher(const QString &host, quint16 port,
                           QObject *parent = nullptr);

public slots:
    void publish(const QString &topic, const QByteArray &payload,
                 quint8 qos = 0, bool retain = false);

private slots:
    void onConnected();
    void onDisconnected();
    void publishSensorData();    // driven by a timer

private:
    QMqttClient m_client;
    QTimer      m_timer;
};
```

```cpp
// mqttpublisher.cpp
#include "mqttpublisher.h"
#include <QDebug>
#include <QJsonObject>
#include <QJsonDocument>
#include <QRandomGenerator>

MqttPublisher::MqttPublisher(const QString &host, quint16 port,
                             QObject *parent)
    : QObject(parent)
{
    m_client.setHostname(host);
    m_client.setPort(port);
    m_client.setClientId(QStringLiteral("qt-publisher-001"));
    m_client.setUsername(QStringLiteral("admin"));
    m_client.setPassword(QStringLiteral("secret").toUtf8());

    // Last-will message: broker sends this if we disconnect unexpectedly
    m_client.setWillTopic(QStringLiteral("devices/qt-publisher-001/status"));
    m_client.setWillMessage(QByteArrayLiteral(R"({"online":false})"));
    m_client.setWillQoS(1);
    m_client.setWillRetain(true);

    connect(&m_client, &QMqttClient::connected,
            this, &MqttPublisher::onConnected);
    connect(&m_client, &QMqttClient::disconnected,
            this, &MqttPublisher::onDisconnected);

    // Publish sensor data every 2 seconds
    m_timer.setInterval(2000);
    connect(&m_timer, &QTimer::timeout,
            this, &MqttPublisher::publishSensorData);

    m_client.connectToHost();
}

void MqttPublisher::onConnected()
{
    qDebug() << "MQTT connected";

    // Announce presence with retained message
    publish(QStringLiteral("devices/qt-publisher-001/status"),
            QByteArrayLiteral(R"({"online":true})"),
            /*qos=*/1, /*retain=*/true);

    m_timer.start();
}

void MqttPublisher::onDisconnected()
{
    qDebug() << "MQTT disconnected";
    m_timer.stop();
}

void MqttPublisher::publishSensorData()
{
    // Simulate a temperature reading
    double temp = 20.0 + QRandomGenerator::global()->bounded(100) / 10.0;

    QJsonObject payload {
        { QStringLiteral("sensor_id"), QStringLiteral("T-01") },
        { QStringLiteral("value"),     temp },
        { QStringLiteral("unit"),      QStringLiteral("°C") },
        { QStringLiteral("ts"),        QDateTime::currentSecsSinceEpoch() }
    };

    publish(QStringLiteral("sensors/temperature"),
            QJsonDocument(payload).toJson(QJsonDocument::Compact));
}

void MqttPublisher::publish(const QString &topic,
                            const QByteArray &payload,
                            quint8 qos, bool retain)
{
    if (m_client.state() != QMqttClient::Connected) {
        qWarning() << "Not connected — message dropped";
        return;
    }

    QMqttTopicName mqttTopic(topic);
    auto *pub = m_client.publish(mqttTopic, payload, qos, retain);
    if (!pub && qos > 0)
        qWarning() << "Publish failed for topic:" << topic;
}
```

### QMqttClient — Subscriber

```cpp
// mqttsubscriber.h
#pragma once
#include <QObject>
#include <QMqttClient>
#include <QMqttSubscription>

class MqttSubscriber : public QObject
{
    Q_OBJECT
public:
    explicit MqttSubscriber(const QString &host, quint16 port,
                            QObject *parent = nullptr);

signals:
    void messageReceived(const QString &topic, const QByteArray &payload);

private slots:
    void onConnected();
    void onMessageReceived(const QMqttMessage &message);

private:
    QMqttClient *m_client;
};
```

```cpp
// mqttsubscriber.cpp
#include "mqttsubscriber.h"
#include <QDebug>

MqttSubscriber::MqttSubscriber(const QString &host, quint16 port,
                               QObject *parent)
    : QObject(parent)
    , m_client(new QMqttClient(this))
{
    m_client->setHostname(host);
    m_client->setPort(port);
    m_client->setClientId(QStringLiteral("qt-subscriber-001"));

    connect(m_client, &QMqttClient::connected,
            this, &MqttSubscriber::onConnected);

    // stateChanged is useful for UI feedback
    connect(m_client, &QMqttClient::stateChanged,
            this, [](QMqttClient::ClientState state) {
        qDebug() << "MQTT state changed:"
                 << (state == QMqttClient::Connected   ? "Connected"   :
                     state == QMqttClient::Connecting  ? "Connecting"  :
                                                         "Disconnected");
    });

    m_client->connectToHost();
}

void MqttSubscriber::onConnected()
{
    qDebug() << "Subscriber connected";

    // Subscribe to a wildcard topic, QoS 1
    // "#" matches any number of levels; "+" matches exactly one level
    QMqttTopicFilter filter(QStringLiteral("sensors/#"));
    auto *subscription = m_client->subscribe(filter, /*qos=*/1);

    if (!subscription) {
        qWarning() << "Subscription failed";
        return;
    }

    connect(subscription, &QMqttSubscription::messageReceived,
            this, &MqttSubscriber::onMessageReceived);

    qDebug() << "Subscribed to" << filter.filter()
             << "QoS:" << subscription->qos();
}

void MqttSubscriber::onMessageReceived(const QMqttMessage &message)
{
    const QString  topic   = message.topic().name();
    const QByteArray payload = message.payload();

    qDebug() << "Topic:" << topic
             << "Payload:" << payload
             << "QoS:"    << message.qos()
             << "Retain:" << message.retain();

    emit messageReceived(topic, payload);
}
```

---

## MQTT Topics, QoS, and Retained Messages

### Topic Hierarchy and Wildcards

```
Topic tree for an IoT system:

  devices/
  ├── factory-01/
  │   ├── sensors/
  │   │   ├── temperature    ← devices/factory-01/sensors/temperature
  │   │   ├── humidity       ← devices/factory-01/sensors/humidity
  │   │   └── pressure       ← devices/factory-01/sensors/pressure
  │   └── status             ← devices/factory-01/status
  └── factory-02/
      └── sensors/
          └── temperature    ← devices/factory-02/sensors/temperature

Wildcard subscriptions:
  "devices/+/sensors/temperature"  → matches ONE level with +
  "devices/factory-01/#"           → matches ALL sub-levels with #
  "devices/#"                      → matches everything under devices/
```

### QoS Levels

```
QoS 0 — At most once (fire and forget)
─────────────────────────────────────
Publisher ──[PUBLISH]──► Broker ──[PUBLISH]──► Subscriber
           (no ACK)               (no ACK)
           May be lost if broker/subscriber is offline.

QoS 1 — At least once (acknowledged delivery)
──────────────────────────────────────────────
Publisher ──[PUBLISH]──► Broker ──────────────► Subscriber
          ◄──[PUBACK]───         ◄──[PUBACK]───
           Retried until PUBACK. May be received more than once.

QoS 2 — Exactly once (four-part handshake)
───────────────────────────────────────────
Publisher ──[PUBLISH]──► Broker
          ◄──[PUBREC]───
          ──[PUBREL]───►
          ◄──[PUBCOMP]──
           Guaranteed exactly once — most overhead.
```

### Retained Messages in Code

```cpp
// Publish a retained "last known value" for any new subscribers
void publishRetained(QMqttClient &client, const QString &topic,
                     const QByteArray &payload)
{
    // retain = true means the broker stores the last message
    // and delivers it immediately to any future subscriber
    client.publish(QMqttTopicName(topic), payload,
                   /*qos=*/1, /*retain=*/true);
}

// Subscribing: retained messages arrive immediately after subscribe()
// They are flagged with message.retain() == true
auto *sub = client.subscribe(QMqttTopicFilter("sensors/temperature"), 1);
connect(sub, &QMqttSubscription::messageReceived,
        [](const QMqttMessage &msg) {
    if (msg.retain())
        qDebug() << "Retained (last known) value:" << msg.payload();
    else
        qDebug() << "Live value:" << msg.payload();
});
```

---

## Connecting WebSocket Data to Live QML Models

A common pattern is to receive JSON over a WebSocket and expose that data to QML
as a live list model. The C++ model is updated in the signal handler;
QML reacts automatically through the model's `dataChanged` signal.

### C++ Live Model

```cpp
// sensormodel.h
#pragma once
#include <QAbstractListModel>
#include <QJsonObject>
#include <QList>

struct SensorReading {
    QString sensorId;
    double  value;
    QString unit;
    qint64  timestamp;
};

class SensorModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    enum Roles {
        SensorIdRole = Qt::UserRole + 1,
        ValueRole,
        UnitRole,
        TimestampRole
    };

    explicit SensorModel(QObject *parent = nullptr);

    int      rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

public slots:
    void updateFromJson(const QByteArray &json);  // slot for WebSocket

signals:
    void countChanged();

private:
    void addOrUpdate(const SensorReading &reading);

    QList<SensorReading> m_readings;
};
```

```cpp
// sensormodel.cpp
#include "sensormodel.h"
#include <QJsonDocument>
#include <QJsonArray>
#include <algorithm>

SensorModel::SensorModel(QObject *parent)
    : QAbstractListModel(parent) {}

int SensorModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_readings.size();
}

QVariant SensorModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_readings.size())
        return {};

    const auto &r = m_readings.at(index.row());
    switch (role) {
    case SensorIdRole:  return r.sensorId;
    case ValueRole:     return r.value;
    case UnitRole:      return r.unit;
    case TimestampRole: return r.timestamp;
    default:            return {};
    }
}

QHash<int, QByteArray> SensorModel::roleNames() const
{
    return {
        { SensorIdRole,  "sensorId"  },
        { ValueRole,     "value"     },
        { UnitRole,      "unit"      },
        { TimestampRole, "timestamp" },
    };
}

void SensorModel::updateFromJson(const QByteArray &json)
{
    // Accepts both a single object or an array of objects
    const QJsonDocument doc = QJsonDocument::fromJson(json);

    auto processObject = [this](const QJsonObject &obj) {
        SensorReading r;
        r.sensorId  = obj.value(QLatin1String("sensor_id")).toString();
        r.value     = obj.value(QLatin1String("value")).toDouble();
        r.unit      = obj.value(QLatin1String("unit")).toString();
        r.timestamp = obj.value(QLatin1String("ts")).toInteger();
        addOrUpdate(r);
    };

    if (doc.isObject())
        processObject(doc.object());
    else if (doc.isArray())
        for (const QJsonValue &v : doc.array())
            if (v.isObject())
                processObject(v.toObject());
}

void SensorModel::addOrUpdate(const SensorReading &reading)
{
    auto it = std::find_if(m_readings.begin(), m_readings.end(),
        [&](const SensorReading &r) {
            return r.sensorId == reading.sensorId;
        });

    if (it != m_readings.end()) {
        // Update existing row
        int row = static_cast<int>(std::distance(m_readings.begin(), it));
        *it = reading;
        QModelIndex idx = index(row);
        emit dataChanged(idx, idx, { ValueRole, TimestampRole });
    } else {
        // Append new row
        int row = m_readings.size();
        beginInsertRows({}, row, row);
        m_readings.append(reading);
        endInsertRows();
        emit countChanged();
    }
}
```

### main.cpp — Wiring Model, WebSocket, and QML Engine

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "wsclient.h"
#include "sensormodel.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    SensorModel model;
    WsClient    wsClient(QUrl(QStringLiteral("ws://localhost:8080")));

    // Bridge: when WebSocket receives text, feed it to the model
    QObject::connect(&wsClient, &WsClient::messageReceived,
                     &model,    &SensorModel::updateFromJson);

    QQmlApplicationEngine engine;

    // Expose the C++ model to QML under the name "sensorModel"
    engine.rootContext()->setContextProperty(
        QStringLiteral("sensorModel"), &model);

    engine.loadFromModule("MyIoTApp", "Main");

    return app.exec();
}
```

### QML View (Main.qml)

```qml
// Main.qml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

ApplicationWindow {
    visible: true
    width: 640; height: 480
    title: "Live Sensor Dashboard"

    ListView {
        anchors.fill: parent
        model: sensorModel            // the C++ SensorModel via context property
        spacing: 4

        delegate: Rectangle {
            width: ListView.view.width
            height: 60
            color: index % 2 === 0 ? "#f0f0f0" : "#ffffff"
            radius: 4

            RowLayout {
                anchors.fill: parent
                anchors.margins: 8

                Label {
                    text: model.sensorId
                    font.bold: true
                    Layout.preferredWidth: 120
                }
                Label {
                    text: model.value.toFixed(2) + " " + model.unit
                    Layout.fillWidth: true
                }
                Label {
                    text: new Date(model.timestamp * 1000).toLocaleTimeString()
                    color: "gray"
                }
            }
        }
    }
}
```

### Data Flow Diagram

```
WebSocket Frame (JSON text)
         │
         ▼
  WsClient::textMessageReceived()
         │  signal
         ▼
  SensorModel::updateFromJson()   ← slot
         │
         ├─► addOrUpdate() ─► beginInsertRows() / dataChanged()
         │                               │
         ▼                               ▼
  QAbstractListModel signals ──────► QML ListView
  (dataChanged, rowsInserted)         delegate
                                       binds to
                                    model.value, etc.
```

---

## Combining WebSockets and MQTT in One Application

A real-world IoT dashboard often consumes data from both protocols. The pattern
is to have two "source" objects — a `WsClient` and a `MqttSubscriber` — both
feeding into the same `SensorModel`.

```cpp
// dashboard.cpp — combining both sources
#include "wsclient.h"
#include "mqttsubscriber.h"
#include "sensormodel.h"
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    SensorModel     model;

    // Source 1: WebSocket (high-frequency streaming)
    WsClient wsClient(QUrl(QStringLiteral("ws://dataserver.local:8080")));
    QObject::connect(&wsClient, &WsClient::messageReceived,
                     &model,    &SensorModel::updateFromJson);

    // Source 2: MQTT (field device telemetry via broker)
    MqttSubscriber mqttSub(QStringLiteral("mqtt.broker.local"), 1883);
    QObject::connect(&mqttSub, &MqttSubscriber::messageReceived,
                     &model,
                     [&model](const QString &/*topic*/,
                              const QByteArray &payload) {
                         model.updateFromJson(payload);
                     });

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(
        QStringLiteral("sensorModel"), &model);
    engine.loadFromModule("Dashboard", "Main");

    return app.exec();
}
```

### Combined Architecture

```
┌─────────────────────────────────────────────────────────────────┐
│                    Qt Application                               │
│                                                                 │
│  ┌─────────────────┐        ┌──────────────────────────────┐    │
│  │   WsClient      │        │      MqttSubscriber          │    │
│  │  ws://...       │        │   mqtt://broker:1883         │    │
│  │                 │        │   topic: "sensors/#"         │    │
│  └────────┬────────┘        └──────────────┬───────────────┘    │
│           │ messageReceived()              │ messageReceived()  │
│           └──────────────┬─────────────────┘                    │
│                          ▼                                      │
│               ┌──────────────────────┐                          │
│               │     SensorModel      │                          │
│               │  QAbstractListModel  │                          │
│               └──────────┬───────────┘                          │
│                          │ dataChanged / rowsInserted           │
│                          ▼                                      │
│               ┌──────────────────────┐                          │
│               │  QML ListView        │                          │
│               │  Live sensor tiles   │                          │
│               └──────────────────────┘                          │
└─────────────────────────────────────────────────────────────────┘
```

---

## Error Handling and Reconnection

Both protocols need reconnection logic for production applications.

```cpp
// reconnectingwsclient.h
#pragma once
#include <QObject>
#include <QWebSocket>
#include <QTimer>

class ReconnectingWsClient : public QObject
{
    Q_OBJECT
public:
    explicit ReconnectingWsClient(const QUrl &url, QObject *parent = nullptr);

signals:
    void messageReceived(const QString &msg);

private slots:
    void onDisconnected();
    void attemptReconnect();

private:
    QWebSocket m_socket;
    QTimer     m_reconnectTimer;
    QUrl       m_url;
    int        m_retryCount   = 0;

    static constexpr int kMaxRetries   = 10;
    static constexpr int kBaseDelayMs  = 1000;   // 1 second base
    static constexpr int kMaxDelayMs   = 30000;  // 30 second cap
};
```

```cpp
// reconnectingwsclient.cpp
#include "reconnectingwsclient.h"
#include <QDebug>
#include <algorithm>

ReconnectingWsClient::ReconnectingWsClient(const QUrl &url, QObject *parent)
    : QObject(parent), m_url(url)
{
    connect(&m_socket, &QWebSocket::connected, this, [this]() {
        m_retryCount = 0;
        m_reconnectTimer.stop();
        qDebug() << "Connected.";
    });

    connect(&m_socket, &QWebSocket::textMessageReceived,
            this, &ReconnectingWsClient::messageReceived);

    connect(&m_socket, &QWebSocket::disconnected,
            this, &ReconnectingWsClient::onDisconnected);

    m_reconnectTimer.setSingleShot(true);
    connect(&m_reconnectTimer, &QTimer::timeout,
            this, &ReconnectingWsClient::attemptReconnect);

    m_socket.open(m_url);
}

void ReconnectingWsClient::onDisconnected()
{
    qWarning() << "WebSocket disconnected.";
    if (m_retryCount < kMaxRetries) {
        // Exponential back-off with cap
        int delay = std::min(kBaseDelayMs * (1 << m_retryCount), kMaxDelayMs);
        qDebug() << "Reconnecting in" << delay << "ms (attempt"
                 << m_retryCount + 1 << "/" << kMaxRetries << ")";
        m_reconnectTimer.start(delay);
    } else {
        qCritical() << "Max retries reached. Giving up.";
    }
}

void ReconnectingWsClient::attemptReconnect()
{
    ++m_retryCount;
    m_socket.open(m_url);
}
```

### Reconnection Back-Off Diagram

```
Attempt │ Delay
────────┼──────────────────────────────────────
  0     │   1 s  ──[CONNECT]── fail
  1     │   2 s  ──[CONNECT]── fail
  2     │   4 s  ──[CONNECT]── fail
  3     │   8 s  ──[CONNECT]── fail
  4     │  16 s  ──[CONNECT]── success → reset count
  ...   │ (cap at 30 s)
```

### MQTT Reconnection

```cpp
// MQTT also needs reconnection; it has a built-in keepAliveInterval
m_client.setKeepAlive(60);  // send PINGREQ every 60 s; broker disconnects
                             // if no response within 1.5 × keepAlive

// Monitor state changes and reconnect on Disconnected
connect(&m_client, &QMqttClient::stateChanged,
        this, [this](QMqttClient::ClientState state) {
    if (state == QMqttClient::Disconnected) {
        QTimer::singleShot(5000, this, [this]() {
            m_client.connectToHost();
        });
    }
});
```

---

## Security: TLS for WebSockets and MQTT

### Secure WebSocket (wss://)

```cpp
#include <QSslConfiguration>
#include <QSslCertificate>
#include <QSslKey>

void WsClient::connectSecure(const QUrl &wssUrl)
{
    QSslConfiguration sslConfig = QSslConfiguration::defaultConfiguration();

    // Load a custom CA certificate for self-signed servers
    const QList<QSslCertificate> caCerts =
        QSslCertificate::fromPath(QStringLiteral(":/certs/ca.crt"));
    sslConfig.setCaCertificates(caCerts);

    // Optionally load client certificate for mutual TLS
    QFile certFile(QStringLiteral(":/certs/client.crt"));
    certFile.open(QIODevice::ReadOnly);
    const QSslCertificate clientCert(&certFile, QSsl::Pem);

    QFile keyFile(QStringLiteral(":/certs/client.key"));
    keyFile.open(QIODevice::ReadOnly);
    const QSslKey clientKey(&keyFile, QSsl::Rsa, QSsl::Pem);

    sslConfig.setLocalCertificate(clientCert);
    sslConfig.setPrivateKey(clientKey);

    // Apply and open
    m_socket.setSslConfiguration(sslConfig);
    m_socket.open(wssUrl);      // wss://host:443/path

    // Handle SSL errors
    connect(&m_socket, &QWebSocket::sslErrors,
            this, [this](const QList<QSslError> &errors) {
        qWarning() << "SSL errors:";
        for (const QSslError &e : errors)
            qWarning() << "  " << e.errorString();
        // Only call ignoreSslErrors() if you are certain the server is trusted!
        // m_socket.ignoreSslErrors();
    });
}
```

### Secure MQTT (mqtts:// / port 8883)

```cpp
void MqttPublisher::connectSecure()
{
    QSslConfiguration sslConfig = QSslConfiguration::defaultConfiguration();
    sslConfig.setProtocol(QSsl::TlsV1_3OrLater);

    const QList<QSslCertificate> caCerts =
        QSslCertificate::fromPath(QStringLiteral(":/certs/broker-ca.crt"));
    sslConfig.setCaCertificates(caCerts);

    m_client.setSslConfiguration(sslConfig);
    m_client.setPort(8883);               // standard MQTTS port
    m_client.connectToHostEncrypted(m_client.hostname());
}
```

---

## Summary

| Feature | Qt Class | Key Signals/Methods |
|---|---|---|
| WebSocket client | `QWebSocket` | `open()`, `sendTextMessage()`, `sendBinaryMessage()`, `ping()`, `close()` |
| WebSocket server | `QWebSocketServer` | `listen()`, `newConnection()`, `nextPendingConnection()` |
| WebSocket keep-alive | `QWebSocket` | `ping()` / `pong` signal, elapsed timer |
| MQTT client | `QMqttClient` | `connectToHost()`, `publish()`, `subscribe()`, `stateChanged` |
| MQTT subscription | `QMqttSubscription` | `messageReceived(QMqttMessage)` |
| Live QML model | `QAbstractListModel` | `dataChanged()`, `beginInsertRows()`, `roleNames()` |
| Secure WebSocket | `QSslConfiguration` + `QWebSocket` | `setSslConfiguration()`, `sslErrors` |
| Secure MQTT | `QSslConfiguration` + `QMqttClient` | `setSslConfiguration()`, `connectToHostEncrypted()` |

### Key Design Principles

**WebSocket** is best when you need a persistent, low-latency, full-duplex
channel — for example a browser-facing API, a game server, or streaming sensor
data where every frame must arrive in order.

**MQTT** is best for IoT telemetry where devices are constrained, network links
are unreliable, and a decoupled publish-subscribe topology is needed. The broker
handles fan-out, retained values, and QoS guarantees so your client code does
not have to.

**Feeding QML with C++ models** (`QAbstractListModel` + `QQmlContext::
setContextProperty`) is the canonical approach for live dashboards. The model
acts as a thread-safe, signal-driven contract between the network layer and the
declarative UI. No polling, no manual `ListView.model = ...` reassignment —
just emit `dataChanged()` and QML updates automatically.

**Reconnection logic** is mandatory for production code. Use exponential
back-off with a cap for WebSockets, and leverage `QMqttClient::keepAlive` plus
a `stateChanged` watcher for MQTT.

**TLS** should be standard in any deployment beyond a local LAN: `wss://` for
WebSockets and port 8883 for MQTTS, both configured via `QSslConfiguration`.