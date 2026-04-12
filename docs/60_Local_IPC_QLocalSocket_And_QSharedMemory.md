# 60. Local IPC: QLocalSocket & QSharedMemory

**Structure:**
- **Section 1** — ASCII architecture diagram showing how all three primitives relate across process boundaries, plus a comparison table.
- **Section 2** — Full `QLocalServer` / `QLocalSocket` implementation with a reusable server class, client class, minimal `main()` wiring, and a length-prefix framing helper for binary protocols.
- **Section 3** — `QSharedMemory` with an ASCII memory-mapping diagram, writer/reader processes, and a dedicated `QImage` sharing example.
- **Section 4** — `QSystemSemaphore` semantics diagram and a cross-process mutex pattern.
- **Section 5** — Combined producer/consumer pipeline (camera → shared memory → display) using all three primitives together, with a shared header and separate producer/consumer processes.
- **Section 6** — Platform comparison table (Unix vs Windows), a pitfalls/solutions grid, and a complete single-instance application guard pattern.
- **Section 7** — Decision-guide ASCII table and prose summary of all key takeaways.


> **Inter-Process Communication (IPC)** lets separate processes exchange data and synchronise work on the same machine.  
> Qt provides three complementary mechanisms: **QLocalSocket / QLocalServer** (named pipes / Unix domain sockets),  
> **QSharedMemory** (zero-copy shared RAM), and **QSystemSemaphore** (cross-process locking).

---

## Table of Contents

1. [Overview & Architecture](#1-overview--architecture)  
2. [QLocalServer & QLocalSocket – Named Pipes](#2-qlocalserver--qlocalsocket--named-pipes)  
3. [QSharedMemory – Zero-Copy Data Sharing](#3-qsharedmemory--zero-copy-data-sharing)  
4. [QSystemSemaphore – Cross-Process Synchronisation](#4-qsystemsemaphore--cross-process-synchronisation)  
5. [Combined Pattern: Shared Memory + Semaphore](#5-combined-pattern-shared-memory--semaphore)  
6. [Platform Notes & Pitfalls](#6-platform-notes--pitfalls)  
7. [Summary](#7-summary)

---

## 1. Overview & Architecture

```
 ┌─────────────────────────────────────────────────────────────────────┐
 │                        OPERATING SYSTEM                             │
 │                                                                     │
 │   ┌──────────────────┐            ┌──────────────────┐              │
 │   │   Process A      │            │   Process B      │              │
 │   │  (Server / Writer│            │  (Client / Reader│              │
 │   │                  │            │                  │              │
 │   │  QLocalServer    │◄──socket──►│  QLocalSocket    │  (stream)    │
 │   │                  │            │                  │              │
 │   │  QSharedMemory   │◄──shared───│  QSharedMemory   │  (block)     │
 │   │                  │   RAM      │                  │              │
 │   │  QSystemSemaphore│◄──kernel───│  QSystemSemaphore│  (lock)      │
 │   └──────────────────┘   object  └──────────────────┘               │
 │                                                                     │
 │   Named Socket:  /tmp/myapp.socket  (Unix)                          │
 │                  \\.\pipe\myapp     (Windows)                       │
 │   Shared Segment: key "MyAppShm"    (both platforms)                │
 │   Semaphore:      key "MyAppSem"    (both platforms)                │
 └─────────────────────────────────────────────────────────────────────┘
```

| Mechanism | API | Data Model | Best For |
|---|---|---|---|
| Named socket | `QLocalServer` / `QLocalSocket` | Byte stream | Commands, events, small messages |
| Shared memory | `QSharedMemory` | Raw memory block | Large buffers, images, video frames |
| System semaphore | `QSystemSemaphore` | Counter / mutex | Guarding shared memory access |

---

## 2. QLocalServer & QLocalSocket – Named Pipes

### 2.1 Connection Flow

```
  Server Process                          Client Process
  ──────────────                          ──────────────
  QLocalServer::listen("MyPipe")
        │
        │   (kernel registers name)
        │
        ▼
  waiting for connections...
                                          QLocalSocket::connectToServer("MyPipe")
                                                │
        ◄───────────────── connect ─────────────┘
        │
  newConnection() signal fires
  QLocalSocket *peer = nextPendingConnection()
        │
        ▼
  read / write  ◄──────── byte stream ──────────► read / write
        │
  peer->disconnectFromServer()
```

### 2.2 Server Implementation

```cpp
// server.h
#pragma once
#include <QObject>
#include <QLocalServer>
#include <QLocalSocket>

class IpcServer : public QObject
{
    Q_OBJECT
public:
    explicit IpcServer(QObject *parent = nullptr);
    bool start(const QString &serverName);

private slots:
    void onNewConnection();
    void onClientData();
    void onClientDisconnected();

private:
    QLocalServer  *m_server;
    QList<QLocalSocket *> m_clients;
};
```

```cpp
// server.cpp
#include "server.h"
#include <QDebug>

IpcServer::IpcServer(QObject *parent)
    : QObject(parent)
    , m_server(new QLocalServer(this))
{
    connect(m_server, &QLocalServer::newConnection,
            this,     &IpcServer::onNewConnection);
}

bool IpcServer::start(const QString &serverName)
{
    // Remove any stale socket file from a previous crash
    QLocalServer::removeServer(serverName);

    if (!m_server->listen(serverName)) {
        qWarning() << "Server failed to start:" << m_server->errorString();
        return false;
    }
    qDebug() << "IPC server listening on:" << serverName;
    return true;
}

void IpcServer::onNewConnection()
{
    while (m_server->hasPendingConnections()) {
        QLocalSocket *client = m_server->nextPendingConnection();
        m_clients.append(client);

        connect(client, &QLocalSocket::readyRead,
                this,   &IpcServer::onClientData);
        connect(client, &QLocalSocket::disconnected,
                this,   &IpcServer::onClientDisconnected);

        qDebug() << "New client connected. Total:" << m_clients.size();

        // Send a greeting
        client->write("HELLO\n");
        client->flush();
    }
}

void IpcServer::onClientData()
{
    auto *client = qobject_cast<QLocalSocket *>(sender());
    if (!client) return;

    while (client->canReadLine()) {
        QByteArray line = client->readLine().trimmed();
        qDebug() << "Received:" << line;

        // Echo back with prefix
        client->write("ACK:" + line + "\n");
        client->flush();
    }
}

void IpcServer::onClientDisconnected()
{
    auto *client = qobject_cast<QLocalSocket *>(sender());
    if (!client) return;

    m_clients.removeOne(client);
    client->deleteLater();
    qDebug() << "Client disconnected. Remaining:" << m_clients.size();
}
```

### 2.3 Client Implementation

```cpp
// client.h
#pragma once
#include <QObject>
#include <QLocalSocket>

class IpcClient : public QObject
{
    Q_OBJECT
public:
    explicit IpcClient(QObject *parent = nullptr);
    void connectToServer(const QString &serverName);
    void sendMessage(const QString &msg);

signals:
    void messageReceived(const QString &msg);
    void connected();
    void disconnected();

private slots:
    void onConnected();
    void onReadyRead();
    void onError(QLocalSocket::LocalSocketError error);

private:
    QLocalSocket *m_socket;
};
```

```cpp
// client.cpp
#include "client.h"
#include <QDebug>

IpcClient::IpcClient(QObject *parent)
    : QObject(parent)
    , m_socket(new QLocalSocket(this))
{
    connect(m_socket, &QLocalSocket::connected,
            this,     &IpcClient::onConnected);
    connect(m_socket, &QLocalSocket::readyRead,
            this,     &IpcClient::onReadyRead);
    connect(m_socket, &QLocalSocket::disconnected,
            this,     &IpcClient::disconnected);
    connect(m_socket, &QLocalSocket::errorOccurred,
            this,     &IpcClient::onError);
}

void IpcClient::connectToServer(const QString &serverName)
{
    m_socket->connectToServer(serverName);
    // For blocking connect in non-GUI code:
    // m_socket->waitForConnected(3000);
}

void IpcClient::sendMessage(const QString &msg)
{
    if (m_socket->state() != QLocalSocket::ConnectedState) {
        qWarning() << "Not connected!";
        return;
    }
    m_socket->write((msg + "\n").toUtf8());
    m_socket->flush();
}

void IpcClient::onConnected()
{
    qDebug() << "Connected to server.";
    emit connected();
}

void IpcClient::onReadyRead()
{
    while (m_socket->canReadLine()) {
        QString line = QString::fromUtf8(m_socket->readLine()).trimmed();
        qDebug() << "Server says:" << line;
        emit messageReceived(line);
    }
}

void IpcClient::onError(QLocalSocket::LocalSocketError error)
{
    qWarning() << "Socket error:" << error << m_socket->errorString();
}
```

### 2.4 Minimal main() wiring both together

```cpp
// main_server.cpp
#include <QCoreApplication>
#include "server.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    IpcServer server;
    if (!server.start("MyAppPipe"))
        return 1;
    return app.exec();
}
```

```cpp
// main_client.cpp
#include <QCoreApplication>
#include <QTimer>
#include "client.h"

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    IpcClient client;

    QObject::connect(&client, &IpcClient::connected, [&client]() {
        client.sendMessage("PING");
        client.sendMessage("Hello IPC World");
    });

    client.connectToServer("MyAppPipe");

    // Auto-quit after 2 seconds for demo
    QTimer::singleShot(2000, &app, &QCoreApplication::quit);
    return app.exec();
}
```

### 2.5 Framing protocol for binary messages

When sending structured data (not line-terminated text) a simple length-prefix framing is robust:

```
 Wire format
 ┌──────────────┬─────────────────────────────────────────────┐
 │  4 bytes     │  N bytes                                    │
 │  (quint32 BE)│  payload                                    │
 │  length = N  │  (JSON, protobuf, raw struct, …)            │
 └──────────────┴─────────────────────────────────────────────┘
```

```cpp
// Sending a framed message
void sendFramed(QLocalSocket *socket, const QByteArray &payload)
{
    QByteArray frame;
    QDataStream ds(&frame, QIODevice::WriteOnly);
    ds.setByteOrder(QDataStream::BigEndian);
    ds << static_cast<quint32>(payload.size());
    frame.append(payload);
    socket->write(frame);
    socket->flush();
}

// Reading framed messages (call from readyRead slot)
void readFramed(QLocalSocket *socket, QByteArray &buffer)
{
    buffer.append(socket->readAll());

    while (true) {
        if (buffer.size() < 4) break;          // need at least the length field

        QDataStream ds(buffer);
        ds.setByteOrder(QDataStream::BigEndian);
        quint32 msgLen = 0;
        ds >> msgLen;

        if (static_cast<quint32>(buffer.size()) < 4 + msgLen) break;  // incomplete

        QByteArray payload = buffer.mid(4, msgLen);
        buffer.remove(0, 4 + msgLen);

        processMessage(payload);               // handle complete message
    }
}
```

---

## 3. QSharedMemory – Zero-Copy Data Sharing

### 3.1 Memory Layout

```
  Physical RAM (one region, mapped into both processes)
  ┌────────────────────────────────────────────────────────────┐
  │  offset 0                                                  │
  │  ┌──────────┬────────────────────────────────────────────┐ │
  │  │ 4 bytes  │  data bytes  (up to size - 4)              │ │
  │  │ dataSize │  e.g. QImage raw pixels, serialised struct │ │
  │  └──────────┴────────────────────────────────────────────┘ │
  │  offset = size()                                           │
  └────────────────────────────────────────────────────────────┘

  Process A virtual address space       Process B virtual address space
  ┌──────────────────────┐              ┌──────────────────────┐
  │  ...                 │              │  ...                 │
  │  shm.data() ────────►│◄── kernel ──►│◄──── shm.data()      │
  │  (mapped page)       │   page table │  (same physical page)│
  │  ...                 │              │  ...                 │
  └──────────────────────┘              └──────────────────────┘
```

### 3.2 Writer Process

```cpp
// shm_writer.cpp
#include <QCoreApplication>
#include <QSharedMemory>
#include <QBuffer>
#include <QDataStream>
#include <QDebug>
#include <QThread>

static const QString SHM_KEY   = "MyAppSharedMem";
static const int     SHM_SIZE  = 64 * 1024;   // 64 KB

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QSharedMemory shm(SHM_KEY);

    // Create the segment (only one process should do this)
    if (!shm.create(SHM_SIZE)) {
        if (shm.error() == QSharedMemory::AlreadyExists) {
            // Attach to an already existing segment
            if (!shm.attach()) {
                qCritical() << "Attach failed:" << shm.errorString();
                return 1;
            }
        } else {
            qCritical() << "Create failed:" << shm.errorString();
            return 1;
        }
    }

    qDebug() << "Shared memory segment size:" << shm.size() << "bytes";

    // Write data – always lock before touching shared memory!
    shm.lock();
    {
        char *dest = static_cast<char *>(shm.data());

        // Simple layout: first 4 bytes = payload length, then payload
        QByteArray payload = QByteArray("Hello from Writer process @ ") +
                             QDateTime::currentDateTime()
                                 .toString(Qt::ISODate).toUtf8();

        quint32 len = static_cast<quint32>(payload.size());
        memcpy(dest,     &len,           sizeof(len));
        memcpy(dest + 4, payload.data(), payload.size());

        qDebug() << "Wrote" << len << "bytes to shared memory.";
    }
    shm.unlock();

    // Keep segment alive while this process runs
    QThread::sleep(10);
    return 0;
}
```

### 3.3 Reader Process

```cpp
// shm_reader.cpp
#include <QCoreApplication>
#include <QSharedMemory>
#include <QDebug>

static const QString SHM_KEY = "MyAppSharedMem";

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QSharedMemory shm(SHM_KEY);

    if (!shm.attach(QSharedMemory::ReadOnly)) {
        qCritical() << "Cannot attach:" << shm.errorString();
        return 1;
    }

    shm.lock();
    {
        const char *src = static_cast<const char *>(shm.constData());

        quint32 len = 0;
        memcpy(&len, src, sizeof(len));

        if (len > 0 && static_cast<int>(len + 4) <= shm.size()) {
            QByteArray payload(src + 4, len);
            qDebug() << "Read from shared memory:" << payload;
        } else {
            qWarning() << "Invalid payload length:" << len;
        }
    }
    shm.unlock();

    shm.detach();
    return 0;
}
```

### 3.4 Sharing a QImage via Shared Memory

```cpp
// Write a QImage into shared memory
bool writeImageToShm(QSharedMemory &shm, const QImage &image)
{
    QBuffer buffer;
    buffer.open(QBuffer::ReadWrite);
    QDataStream out(&buffer);
    out << image;                        // serialise into byte array
    const QByteArray data = buffer.data();

    if (data.size() + 4 > shm.size()) {
        qWarning() << "Image too large for shared memory segment!";
        return false;
    }

    shm.lock();
    char *dest = static_cast<char *>(shm.data());
    quint32 len = static_cast<quint32>(data.size());
    memcpy(dest,     &len,        sizeof(len));
    memcpy(dest + 4, data.data(), data.size());
    shm.unlock();

    return true;
}

// Read a QImage from shared memory
QImage readImageFromShm(QSharedMemory &shm)
{
    QImage image;
    shm.lock();
    {
        const char *src = static_cast<const char *>(shm.constData());
        quint32 len = 0;
        memcpy(&len, src, sizeof(len));

        QByteArray data(src + 4, static_cast<int>(len));
        QBuffer buffer(&data);
        buffer.open(QBuffer::ReadOnly);
        QDataStream in(&buffer);
        in >> image;
    }
    shm.unlock();
    return image;
}
```

---

## 4. QSystemSemaphore – Cross-Process Synchronisation

### 4.1 Semaphore Semantics

```
  Initial value = 1  →  acts as a mutex (binary semaphore)
  Initial value = N  →  counts available resources

  acquire()   decrement; block if counter == 0
  release()   increment; wake a blocked acquire()

  Process A                      Process B
  ─────────                      ─────────
  sem.acquire()   ←── lock ───►  (blocks on acquire)
  ... critical section ...
  sem.release()   ──── unlock ►  (unblocked, enters CS)
                                 ... critical section ...
                                 sem.release()
```

```cpp
// Using QSystemSemaphore as a mutex around shared memory
#include <QSystemSemaphore>
#include <QSharedMemory>
#include <QDebug>

void atomicShmUpdate(const QByteArray &newData)
{
    // Both processes must use the SAME key and the SAME initial value
    QSystemSemaphore sem("MyAppSem", 1, QSystemSemaphore::Open);

    QSharedMemory shm("MyAppSharedMem");
    shm.attach();

    sem.acquire();   // Enter critical section
    {
        char *dest = static_cast<char *>(shm.data());
        quint32 len = static_cast<quint32>(newData.size());
        memcpy(dest,     &len,            sizeof(len));
        memcpy(dest + 4, newData.data(), newData.size());
        qDebug() << "Updated shared memory atomically.";
    }
    sem.release();   // Leave critical section
}
```

> **Note:** `QSharedMemory::lock()` / `unlock()` protects only within a single process (it uses a `QSystemSemaphore` internally). When multiple *processes* access the same segment, create your own `QSystemSemaphore` with a coordinated key.

---

## 5. Combined Pattern: Shared Memory + Semaphore

A producer/consumer pipeline using all three Qt IPC primitives together.

### 5.1 Architecture

```
  ┌────────────────────────────────────────────────────────────────┐
  │  Producer Process                                              │
  │                                                                │
  │  ┌──────────┐  capture frame  ┌────────────────────────────┐   │
  │  │  Camera  │────────────────►│  writeFrame()              │   │
  │  └──────────┘                 │    sem_free.acquire()      │   │
  │                               │    memcpy → SharedMemory   │   │
  │                               │    sem_used.release()      │   │
  │                               └────────────────────────────┘   │
  └─────────────────────────┬──────────────────────────────────────┘
                            │  (kernel shared pages)
  ┌─────────────────────────▼──────────────────────────────────────┐
  │  Consumer Process                                              │
  │                                                                │
  │  ┌────────────────────────────┐  process frame  ┌──────────┐   │
  │  │  readFrame()               │────────────────►│  Display │   │
  │  │    sem_used.acquire()      │                 └──────────┘   │
  │  │    memcpy ← SharedMemory   │                                │
  │  │    sem_free.release()      │                                │
  │  └────────────────────────────┘                                │
  └────────────────────────────────────────────────────────────────┘

  Semaphores:
    sem_free  (initial=1): slots available to write
    sem_used  (initial=0): slots available to read
```

### 5.2 Shared Header (both processes include this)

```cpp
// ipc_common.h
#pragma once
#include <QString>

namespace Ipc {
    inline const QString SHM_KEY      = "MyApp_FrameBuffer";
    inline const QString SEM_FREE_KEY = "MyApp_SemFree";
    inline const QString SEM_USED_KEY = "MyApp_SemUsed";
    inline const int     SHM_SIZE     = 4 * 1024 * 1024;  // 4 MB frame buffer
}
```

### 5.3 Producer

```cpp
// producer.cpp
#include "ipc_common.h"
#include <QCoreApplication>
#include <QSharedMemory>
#include <QSystemSemaphore>
#include <QDebug>
#include <QThread>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    // Create shared memory
    QSharedMemory shm(Ipc::SHM_KEY);
    if (!shm.create(Ipc::SHM_SIZE)) {
        qCritical() << "Producer: shm create failed:" << shm.errorString();
        return 1;
    }

    // sem_free starts at 1 (one slot free to write)
    QSystemSemaphore semFree(Ipc::SEM_FREE_KEY, 1, QSystemSemaphore::Create);
    // sem_used starts at 0 (nothing ready to read yet)
    QSystemSemaphore semUsed(Ipc::SEM_USED_KEY, 0, QSystemSemaphore::Create);

    int frameIndex = 0;
    while (true) {
        // Simulate capturing a frame
        QByteArray frame = QString("FRAME_%1_DATA").arg(frameIndex).toUtf8();
        frame.resize(1920 * 1080 * 3, 'X'); // fake RGB payload

        semFree.acquire();   // wait for a free slot
        {
            char *dest = static_cast<char *>(shm.data());
            quint32 len = static_cast<quint32>(frame.size());
            memcpy(dest,     &len,         sizeof(len));
            memcpy(dest + 4, frame.data(), frame.size());
            qDebug() << "Producer: wrote frame" << frameIndex;
        }
        semUsed.release();   // signal consumer

        ++frameIndex;
        QThread::msleep(33); // ~30 fps
    }
}
```

### 5.4 Consumer

```cpp
// consumer.cpp
#include "ipc_common.h"
#include <QCoreApplication>
#include <QSharedMemory>
#include <QSystemSemaphore>
#include <QDebug>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    QSharedMemory shm(Ipc::SHM_KEY);
    if (!shm.attach()) {
        qCritical() << "Consumer: attach failed:" << shm.errorString();
        return 1;
    }

    // Open existing semaphores (created by producer)
    QSystemSemaphore semFree(Ipc::SEM_FREE_KEY, 0, QSystemSemaphore::Open);
    QSystemSemaphore semUsed(Ipc::SEM_USED_KEY, 0, QSystemSemaphore::Open);

    int processed = 0;
    while (processed < 100) {  // process 100 frames then exit
        semUsed.acquire();     // wait for data to be ready
        {
            const char *src = static_cast<const char *>(shm.constData());
            quint32 len = 0;
            memcpy(&len, src, sizeof(len));
            QByteArray frame(src + 4, static_cast<int>(len));
            qDebug() << "Consumer: processed frame" << processed
                     << "size=" << frame.size();
            // ... render / encode frame ...
        }
        semFree.release();     // signal producer slot is free again
        ++processed;
    }

    shm.detach();
    qDebug() << "Consumer done.";
    return 0;
}
```

---

## 6. Platform Notes & Pitfalls

### 6.1 Platform Differences

```
  Feature                Unix / macOS           Windows
  ─────────────────────  ─────────────────────  ─────────────────────
  Socket file location   /tmp/<name>            \\.\pipe\<name>
  Stale socket cleanup   QLocalServer::         automatic on process
                         removeServer()         exit
  Shared mem backend     POSIX shm_open()       CreateFileMapping()
  Sem backend            POSIX sem_open()       CreateSemaphore()
  Seg visibility         /dev/shm (Linux)       Task Manager
  Max shm size           /proc/sys/kernel/      available VM
                         shmmax (Linux)
```

### 6.2 Common Pitfalls & Solutions

```
  ┌─────────────────────────────────────────────────────────────────────┐
  │  PITFALL                        SOLUTION                            │
  ├─────────────────────────────────────────────────────────────────────┤
  │  Stale socket file after crash  QLocalServer::removeServer(name)    │
  │                                 before listen()                     │
  ├─────────────────────────────────────────────────────────────────────┤
  │  Shared mem segment persists    Call shm.detach() on exit;          │
  │  after crash (Unix)             or use RAII wrapper                 │
  ├─────────────────────────────────────────────────────────────────────┤
  │  Race: reader sees partial      Always use QSystemSemaphore or      │
  │  write                          shm.lock()/unlock() per-process     │
  ├─────────────────────────────────────────────────────────────────────┤
  │  QSharedMemory::lock() not      Use QSystemSemaphore with a         │
  │  cross-process safe             shared key for multi-process guard  │
  ├─────────────────────────────────────────────────────────────────────┤
  │  QLocalSocket readyRead not     Buffer reads; use canReadLine() or  │
  │  delivering complete messages   length-prefix framing               │
  ├─────────────────────────────────────────────────────────────────────┤
  │  Single-instance detection      Try QLocalSocket::connectToServer;  │
  │                                 if it succeeds, another instance    │
  │                                 is running → raise existing window  │
  └─────────────────────────────────────────────────────────────────────┘
```

### 6.3 Single-Instance Application Pattern

```cpp
// singleinstance.cpp  – prevent duplicate app launches
#include <QLocalSocket>
#include <QLocalServer>
#include <QApplication>

class SingleInstance : public QObject
{
    Q_OBJECT
public:
    explicit SingleInstance(const QString &key, QObject *parent = nullptr)
        : QObject(parent), m_key(key), m_server(nullptr)
    {}

    // Returns true if this IS the primary instance
    bool isPrimary()
    {
        QLocalSocket probe;
        probe.connectToServer(m_key);
        if (probe.waitForConnected(200)) {
            // Secondary instance: notify primary and quit
            probe.write("RAISE\n");
            probe.flush();
            probe.waitForBytesWritten(200);
            return false;
        }

        // No server found – become primary
        QLocalServer::removeServer(m_key);
        m_server = new QLocalServer(this);
        m_server->listen(m_key);
        connect(m_server, &QLocalServer::newConnection,
                this,     &SingleInstance::onSecondaryLaunched);
        return true;
    }

signals:
    void secondaryLaunched();   // raise main window

private slots:
    void onSecondaryLaunched()
    {
        while (m_server->hasPendingConnections()) {
            QLocalSocket *s = m_server->nextPendingConnection();
            s->waitForReadyRead(300);
            s->deleteLater();
        }
        emit secondaryLaunched();
    }

private:
    QString       m_key;
    QLocalServer *m_server;
};
```

```cpp
// main.cpp
int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    SingleInstance guard("com.mycompany.myapp");

    if (!guard.isPrimary()) {
        qDebug() << "Another instance is already running. Exiting.";
        return 0;
    }

    MainWindow w;
    QObject::connect(&guard, &SingleInstance::secondaryLaunched,
                     &w,     &MainWindow::raise);
    w.show();
    return app.exec();
}
```

---

## 7. Summary

```
  Qt Local IPC – Decision Guide
  ════════════════════════════════════════════════════════════════
                               QLocalSocket /     QSharedMemory
  Question                     QLocalServer       + QSystemSemaphore
  ───────────────────────────  ─────────────────  ─────────────────
  Data is a stream of events?  ✔ Yes              ✗ Awkward
  Data is a large blob/image?  ✗ Slower (copy)    ✔ Yes (zero-copy)
  Need request / response?     ✔ Easy             ✗ Manual protocol
  Need synchronisation guard?  built-in           QSystemSemaphore
  Cross-platform?              ✔ Yes              ✔ Yes
  Works across network?        ✗ Local only       ✗ Local only
  ════════════════════════════════════════════════════════════════
```

### Key Takeaways

- **QLocalServer / QLocalSocket** model a client-server byte-stream channel over a named pipe or Unix domain socket. Use `QLocalServer::removeServer()` before `listen()` to clean up stale sockets, frame messages with a length prefix for reliable boundary detection, and handle `readyRead` with buffering.

- **QSharedMemory** maps the same physical RAM pages into multiple process address spaces for zero-copy data transfer. Always surround every access with `lock()` / `unlock()` (or a `QSystemSemaphore`) to prevent torn reads. The owning process must keep the `QSharedMemory` object alive; the segment is destroyed when all attached processes detach.

- **QSystemSemaphore** provides a kernel-managed counter visible across process boundaries. A semaphore initialised to 1 acts as a mutex; initialised to N it counts available resource slots. The classic producer/consumer pattern pairs `sem_free` (capacity) and `sem_used` (filled slots) to achieve back-pressure with no busy-waiting.

- **Combining all three** yields a high-performance pipeline suitable for video frames, audio buffers, or any large data that must move between processes at low latency without copying through the kernel socket buffer.

---

*Qt documentation references: [`QLocalServer`](https://doc.qt.io/qt-6/qlocalserver.html), [`QLocalSocket`](https://doc.qt.io/qt-6/qlocalsocket.html), [`QSharedMemory`](https://doc.qt.io/qt-6/qsharedmemory.html), [`QSystemSemaphore`](https://doc.qt.io/qt-6/qsystemsemaphore.html)*