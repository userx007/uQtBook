# 06. Qt Event System

- **Event Loop mechanics** — how `QCoreApplication::exec()` works internally, with an ASCII flow diagram showing the wait → dequeue → deliver cycle
- **QEvent class hierarchy** — ASCII tree of all major subclasses (QMouseEvent, QKeyEvent, QPaintEvent, etc.) with type ID values
- **Event handling** — overriding `event()` vs. specialised handlers (`mousePressEvent`, `keyPressEvent`, `paintEvent`, `closeEvent`), with full working examples and an ASCII propagation diagram
- **Event Filters** — `installEventFilter()` with LIFO-order diagram, application-level global filters, and a complete `InputLogger` example
- **postEvent vs. sendEvent** — side-by-side ASCII comparison table covering ownership, threading, synchrony, and return values, plus coalescing behaviour
- **Custom Events** — all 4 steps: `registerEventType()`, subclassing `QEvent`, posting from a worker thread, and handling in the receiver
- **Summary** — a full ASCII quick-reference table of all concepts plus 5 key rules to remember

> **Topics covered:** QEvent subclasses · Event filters (`installEventFilter`) · Posting vs. sending events · Event loop mechanics inside `QCoreApplication::exec()`

---

## Table of Contents

1. [Overview](#overview)
2. [The Event Loop](#the-event-loop)
3. [QEvent and Its Subclasses](#qevent-and-its-subclasses)
4. [Event Handling in QObject / QWidget](#event-handling-in-qobject--qwidget)
5. [Event Filters](#event-filters)
6. [Posting vs. Sending Events](#posting-vs-sending-events)
7. [Custom Events](#custom-events)
8. [Spontaneous vs. Posted vs. Sent Events](#spontaneous-vs-posted-vs-sent-events)
9. [Summary](#summary)

---

## Overview

The Qt Event System is the engine that drives every interactive Qt application.
It is responsible for delivering mouse clicks, key presses, timer ticks, network
notifications, and application-level signals from the operating system to the
correct `QObject`. Understanding it thoroughly is essential for writing correct,
responsive Qt programs.

```
  ┌─────────────────────────────────────────────────────────────────┐
  │                     Qt Application Lifecycle                    │
  │                                                                 │
  │  main()                                                         │
  │   │                                                             │
  │   ├─► QCoreApplication app(argc, argv)                          │
  │   │                                                             │
  │   ├─► ... set up objects, connect signals/slots ...             │
  │   │                                                             │
  │   └─► app.exec()  ◄─────────────────────────────────────────┐   │
  │            │                                                │   │
  │            ▼                                                │   │
  │       ┌──────────────────────────────────────────────────┐  │   │
  │       │              Event Loop (blocked here)           │  │   │
  │       │                                                  │  │   │
  │       │  1. Wait for event (OS / timer / posted queue)   │  │   │
  │       │  2. Dequeue next QEvent                          │  │   │
  │       │  3. Deliver to target QObject                    │──┘   │
  │       │  4. Go to 1  (until quit() is called)            │      │
  │       └──────────────────────────────────────────────────┘      │
  └─────────────────────────────────────────────────────────────────┘
```

---

## The Event Loop

`QCoreApplication::exec()` enters the event loop and does not return until
`QCoreApplication::quit()` (or `exit()`) is called.  
`QApplication` (for GUI) inherits this behaviour and additionally processes
window-system events.

```cpp
// main.cpp  ── minimal application skeleton
#include <QApplication>
#include <QLabel>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);   // (1) Creates the application object

    QLabel label("Hello, Qt Event System!");
    label.show();                   // (2) Schedules a ShowEvent

    return app.exec();              // (3) Enters the event loop; blocks here
                                    //     Returns the exit code set by quit()
}
```

### exec() internals (simplified pseudocode)

```
QCoreApplication::exec()
  ├── QEventLoop loop
  └── loop.exec()
        ├── while (!exit_called)
        │     ├── processEvents()        // drain posted-event queue
        │     ├── sendPostedEvents()     // deliver queued QEvent objects
        │     └── waitForMoreEvents()    // sleep until OS wakes us (epoll/IOCP)
        └── return exit_code
```

Key helpers:

| Function | Description |
|---|---|
| `QCoreApplication::exec()` | Start the main event loop |
| `QCoreApplication::quit()` | Schedule loop exit with code 0 |
| `QCoreApplication::exit(int)` | Schedule loop exit with given code |
| `QCoreApplication::processEvents()` | Manually drain the event queue (use with care) |
| `QEventLoop` | Create a nested/local event loop |

---

## QEvent and Its Subclasses

Every event in Qt is represented by a class derived from `QEvent`.  
`QEvent` carries a `type()` that identifies what happened.

```
  QEvent  (base class)
  │
  ├── QInputEvent
  │     ├── QMouseEvent      (type: MouseButtonPress, MouseMove, …)
  │     ├── QKeyEvent        (type: KeyPress, KeyRelease)
  │     ├── QWheelEvent      (type: Wheel)
  │     └── QTabletEvent
  │
  ├── QPaintEvent            (type: Paint)
  ├── QResizeEvent           (type: Resize)
  ├── QMoveEvent             (type: Move)
  ├── QCloseEvent            (type: Close)
  ├── QTimerEvent            (type: Timer)
  ├── QChildEvent            (type: ChildAdded, ChildRemoved, …)
  ├── QHideEvent / QShowEvent
  ├── QFocusEvent            (type: FocusIn, FocusOut)
  ├── QDragEnterEvent / QDropEvent
  └── ... (many more in Qt docs)
```

### Inspecting a QEvent

```cpp
void MyWidget::handleEvent(QEvent *event)
{
    qDebug() << "Event type integer:" << event->type();

    // Check spontaneous (came from OS) vs. synthetic
    qDebug() << "Spontaneous:" << event->spontaneous();

    // Check if already accepted/ignored
    qDebug() << "Accepted:" << event->isAccepted();
}
```

### Common QEvent::Type values

```cpp
QEvent::None                 //   0  – no event
QEvent::MouseButtonPress     //   2
QEvent::MouseButtonRelease   //   3
QEvent::MouseButtonDblClick  //   4
QEvent::MouseMove            //   5
QEvent::KeyPress             //   6
QEvent::KeyRelease           //   7
QEvent::Wheel                // 031 (hex: 0x1F)
QEvent::Paint                //  12
QEvent::Resize               //  14
QEvent::Close                //  19
QEvent::Timer                //   1
QEvent::ChildAdded           //  68
QEvent::User                 // 1000  ← start of user-defined range
QEvent::MaxUser              // 65535
```

---

## Event Handling in QObject / QWidget

### The virtual event() dispatcher

Every `QObject` has a virtual `event()` method that acts as the central
dispatcher. `QWidget` overrides it to route events to the appropriate
specialised virtual handler.

```
  event(QEvent *e)
    │
    ├─ type == KeyPress    ──► keyPressEvent(QKeyEvent *)
    ├─ type == MouseMove   ──► mouseMoveEvent(QMouseEvent *)
    ├─ type == Paint       ──► paintEvent(QPaintEvent *)
    ├─ type == Resize      ──► resizeEvent(QResizeEvent *)
    ├─ type == Timer       ──► timerEvent(QTimerEvent *)
    ├─ type == Close       ──► closeEvent(QCloseEvent *)
    └─ (all others)        ──► QWidget::event() default handling
```

### Overriding specialised handlers

```cpp
// mywidget.h
#pragma once
#include <QWidget>
#include <QMouseEvent>
#include <QKeyEvent>
#include <QPaintEvent>

class MyWidget : public QWidget
{
    Q_OBJECT
public:
    explicit MyWidget(QWidget *parent = nullptr);

protected:
    // Override individual event handlers
    void mousePressEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event)     override;
    void paintEvent(QPaintEvent *event)      override;
    void closeEvent(QCloseEvent *event)      override;
};
```

```cpp
// mywidget.cpp
#include "mywidget.h"
#include <QPainter>
#include <QDebug>
#include <QCloseEvent>

MyWidget::MyWidget(QWidget *parent) : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus); // needed to receive key events
    resize(400, 300);
}

void MyWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton) {
        qDebug() << "Left click at:" << event->pos();
        event->accept();            // mark as handled; stops propagation
    } else {
        QWidget::mousePressEvent(event); // pass to base class for right-click menu, etc.
    }
}

void MyWidget::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        qDebug() << "Escape pressed – closing";
        close();
        event->accept();
    } else {
        QWidget::keyPressEvent(event); // let Qt handle Tab, arrow keys, etc.
    }
}

void MyWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.fillRect(rect(), Qt::white);
    painter.drawText(rect(), Qt::AlignCenter, "Click or press Escape");
}

void MyWidget::closeEvent(QCloseEvent *event)
{
    qDebug() << "Window closing";
    event->accept();         // allow close; call event->ignore() to cancel it
}
```

### Overriding the central event() dispatcher

Sometimes you need to intercept event types that have no dedicated virtual
handler (e.g. `QEvent::ToolTipChange`, custom events):

```cpp
bool MyWidget::event(QEvent *event)
{
    if (event->type() == QEvent::ToolTipChange) {
        qDebug() << "Tooltip text changed";
        // do something, then fall through
    }

    // IMPORTANT: always call base class for unhandled types
    return QWidget::event(event);
}
```

### Event propagation (parent–child)

```
  Child widget receives QMouseEvent
        │
        ▼
  child->event(e)
        │
        ├── child handles it ──► event->accept()  ──► propagation STOPS
        │
        └── child ignores it ──► event->ignore() ──► delivered to parent widget
                                                       (and so on up the chain)
```

```cpp
// Explicitly ignore to let the parent handle the event
void ChildWidget::mousePressEvent(QMouseEvent *event)
{
    event->ignore();    // parent will receive the same event next
}
```

---

## Event Filters

An event filter lets one `QObject` intercept events destined for *another*
`QObject` — without subclassing the target.  
This is extremely useful for: adding behaviour to third-party widgets, global
keyboard shortcuts, and logging/debugging.

```
  ┌────────────────────────────────────────────────────────────────┐
  │              Event Filter Flow                                 │
  │                                                                │
  │  Event arrives for  targetObject                               │
  │          │                                                     │
  │          ▼                                                     │
  │  filterObject->eventFilter(targetObject, event)                │
  │          │                                                     │
  │          ├── returns true  ──► event CONSUMED (target never    │
  │          │                     sees it)                        │
  │          │                                                     │
  │          └── returns false ──► event passed on to              │
  │                                targetObject->event(event)      │
  └────────────────────────────────────────────────────────────────┘
```

### Installing an event filter

```cpp
// eventfilter_example.cpp
#include <QApplication>
#include <QLineEdit>
#include <QObject>
#include <QEvent>
#include <QKeyEvent>
#include <QDebug>

// ── The filter object ────────────────────────────────────────────
class InputLogger : public QObject
{
    Q_OBJECT
public:
    explicit InputLogger(QObject *parent = nullptr) : QObject(parent) {}

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress) {
            auto *keyEvent = static_cast<QKeyEvent *>(event);
            qDebug() << "[Filter] Key pressed on"
                     << watched->objectName()
                     << "key:" << keyEvent->text();

            // Intercept Enter key globally – consume the event
            if (keyEvent->key() == Qt::Key_Return) {
                qDebug() << "[Filter] Swallowing Return key";
                return true;   // <── event consumed; QLineEdit never sees it
            }
        }

        // Pass all other events through to the target object
        return QObject::eventFilter(watched, event);
    }
};

// ── main ─────────────────────────────────────────────────────────
int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    QLineEdit *edit = new QLineEdit;
    edit->setObjectName("myLineEdit");
    edit->setPlaceholderText("Type here (Enter is intercepted)");
    edit->show();

    InputLogger *logger = new InputLogger(&app);
    edit->installEventFilter(logger);   // <── install the filter

    return app.exec();
}

#include "main.moc"   // needed if Q_OBJECT is used in .cpp
```

### Multiple filters (LIFO order)

```
  installEventFilter(filterA)  // installed first
  installEventFilter(filterB)  // installed second

  Event arrives:
    filterB->eventFilter() called first   ← LIFO
      │
      └── returns false
            │
            ▼
    filterA->eventFilter() called second
              │
              └── returns false
                    │
                    ▼
              target->event()
```

### Application-level event filter

`QCoreApplication` itself is a `QObject`; you can install a filter on it to
watch *every* event in the entire application:

```cpp
class GlobalFilter : public QObject
{
protected:
    bool eventFilter(QObject *obj, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress) {
            auto *ke = static_cast<QKeyEvent *>(event);
            if (ke->modifiers() == Qt::ControlModifier &&
                ke->key()       == Qt::Key_Q)
            {
                qDebug() << "Global Ctrl+Q – quitting";
                QCoreApplication::quit();
                return true;
            }
        }
        return QObject::eventFilter(obj, event);
    }
};

// In main():
GlobalFilter *gf = new GlobalFilter(&app);
app.installEventFilter(gf);    // watches ALL objects
```

### Removing a filter

```cpp
edit->removeEventFilter(logger);
// Always remove before either object is destroyed if lifetimes differ
```

---

## Posting vs. Sending Events

Qt provides two fundamentally different mechanisms to deliver events
programmatically:

```
  ┌─────────────────────────────────────────────────────────────────┐
  │   sendEvent()                  postEvent()                      │
  │                                                                 │
  │  Synchronous                   Asynchronous                     │
  │  ─────────────                 ────────────                     │
  │  Delivered immediately,        Appended to the event queue;     │
  │  before the call returns.      delivered in the next            │
  │                                processEvents() pass.            │
  │                                                                 │
  │  Caller retains ownership      Qt TAKES ownership of the        │
  │  of the QEvent object.         heap-allocated QEvent object     │
  │  (stack allocation OK)         (delete it after delivery).      │
  │                                                                 │
  │  Can be called from any        MUST be called from the thread   │
  │  thread (but target object     that owns the target object      │
  │  is accessed directly).        OR any thread (thread-safe).     │
  │                                                                 │
  │  Returns bool: was the event   Returns void.                    │
  │  accepted?                                                      │
  └─────────────────────────────────────────────────────────────────┘
```

### sendEvent – synchronous delivery

```cpp
#include <QApplication>
#include <QLineEdit>
#include <QKeyEvent>

void simulateTyping(QLineEdit *target, const QString &text)
{
    // Simulate the user typing each character
    for (QChar ch : text) {
        // Stack-allocated: safe because sendEvent is synchronous
        QKeyEvent pressEvent(QEvent::KeyPress,
                             Qt::Key_unknown,
                             Qt::NoModifier,
                             QString(ch));

        QKeyEvent releaseEvent(QEvent::KeyRelease,
                               Qt::Key_unknown,
                               Qt::NoModifier,
                               QString(ch));

        // Delivered immediately inside these calls:
        QCoreApplication::sendEvent(target, &pressEvent);
        QCoreApplication::sendEvent(target, &releaseEvent);
    }
    qDebug() << "After sendEvent, text is:" << target->text();
    // ↑ This line runs AFTER all key events have been processed
}
```

### postEvent – asynchronous delivery

```cpp
#include <QCoreApplication>
#include <QEvent>
#include <QDebug>

void scheduleRefresh(QWidget *widget)
{
    // Must be heap-allocated – Qt deletes it after delivery
    QEvent *refreshEvent = new QEvent(QEvent::UpdateRequest);

    QCoreApplication::postEvent(widget, refreshEvent);
    // refreshEvent will be delivered later, during the next event-loop pass

    qDebug() << "postEvent returned; event not yet delivered";
}
```

### postEvent with priority

```cpp
// Higher priority events are processed first
QCoreApplication::postEvent(obj, new QEvent(QEvent::UpdateRequest),
                             Qt::HighEventPriority);   // default is Qt::NormalEventPriority
```

### Coalescing duplicate posted events

Qt automatically coalesces certain event types in the queue (e.g. multiple
`QEvent::UpdateRequest` for the same widget collapse into one). You can trigger
this for your own events by implementing `QCoreApplication::compressEvent()`.

```
  Posted event queue before processEvents():

  [UpdateRequest(widget1)] [UpdateRequest(widget1)] [KeyPress(widget2)]
         │                        │
         └────────────────────────┘
           coalesced into ONE UpdateRequest(widget1)

  After coalescing:
  [UpdateRequest(widget1)] [KeyPress(widget2)]
```

### sendPostedEvents – flush immediately

```cpp
// Force all pending posted events for a specific object/type to be delivered now
QCoreApplication::sendPostedEvents(myObject, QEvent::UpdateRequest);

// Flush ALL pending posted events for ALL objects:
QCoreApplication::sendPostedEvents();
```

---

## Custom Events

You can define your own event types for inter-object communication. This is
especially useful across threads (where signals require `Qt::QueuedConnection`
overhead, or when you need to carry arbitrary payloads).

### Step 1 – Register a unique type ID

```cpp
// myevents.h
#pragma once
#include <QEvent>
#include <QString>

// Register once at startup (or use a static initialiser)
inline QEvent::Type NetworkDataEventType =
    static_cast<QEvent::Type>(QEvent::registerEventType());
    // registerEventType() allocates an ID in the User range [1000..65535]
```

### Step 2 – Subclass QEvent

```cpp
// myevents.h  (continued)
class NetworkDataEvent : public QEvent
{
public:
    explicit NetworkDataEvent(const QByteArray &data)
        : QEvent(NetworkDataEventType), m_data(data) {}

    QByteArray data() const { return m_data; }

private:
    QByteArray m_data;
};
```

### Step 3 – Post from a worker thread

```cpp
// workerthread.cpp
#include "myevents.h"
#include <QCoreApplication>

void WorkerThread::run()
{
    QByteArray incoming = fetchDataFromNetwork(); // blocking I/O

    // Thread-safe: postEvent can be called from any thread
    QCoreApplication::postEvent(
        m_receiver,                          // target QObject on the main thread
        new NetworkDataEvent(incoming)       // Qt takes ownership
    );
}
```

### Step 4 – Handle in the target object

```cpp
// receiver.cpp
#include "myevents.h"

bool DataReceiver::event(QEvent *event)
{
    if (event->type() == NetworkDataEventType) {
        auto *nde = static_cast<NetworkDataEvent *>(event);
        processData(nde->data());
        return true;   // event handled
    }
    return QObject::event(event);   // pass everything else up
}
```

---

## Spontaneous vs. Posted vs. Sent Events

Qt marks every event with its origin, accessible via `QEvent::spontaneous()`:

```
  ┌──────────────────┬───────────────────┬────────────────────────────┐
  │  Origin          │ spontaneous()     │ Typical examples           │
  ├──────────────────┼───────────────────┼────────────────────────────┤
  │ Operating system │ true              │ Mouse click, key press,    │
  │ (hardware)       │                   │ window expose, timer tick  │
  ├──────────────────┼───────────────────┼────────────────────────────┤
  │ postEvent()      │ false             │ Custom events, UpdateReq,  │
  │                  │                   │ deferred operations        │
  ├──────────────────┼───────────────────┼────────────────────────────┤
  │ sendEvent()      │ false             │ Synthetic key/mouse events,│
  │                  │                   │ test automation            │
  └──────────────────┴───────────────────┴────────────────────────────┘
```

```cpp
void MyWidget::mousePressEvent(QMouseEvent *event)
{
    if (event->spontaneous()) {
        qDebug() << "Real click from user/OS";
    } else {
        qDebug() << "Synthetic click (sent programmatically)";
    }
}
```

---

## Additional Practical Patterns

### Deferred initialisation with a zero-timer

A zero-duration `QTimer` posts an event that runs after the current event-loop
iteration — commonly used to defer work until after the constructor returns:

```cpp
MyWidget::MyWidget(QWidget *parent) : QWidget(parent)
{
    // Run initData() after the event loop starts (not inside constructor)
    QTimer::singleShot(0, this, &MyWidget::initData);
}

void MyWidget::initData()
{
    // Safe: widget is fully constructed and shown
    loadHeavyData();
}
```

### Nested event loops (modal dialogs)

`QDialog::exec()` creates a local `QEventLoop` that blocks the caller but still
processes events. This is how modal dialogs work:

```
  mainWindow shows dialog->exec()
       │
       └──► local QEventLoop::exec()   ◄── processes mouse/key/paint events
                  │                         while dialog is open
                  └── dialog accepted/rejected
                            │
                            ▼
                      QEventLoop::exit()
                            │
                            ▼
                  dialog->exec() returns QDialog::Accepted / Rejected
                            │
                            ▼
                  main event loop resumes
```

```cpp
QDialog dlg(this);
if (dlg.exec() == QDialog::Accepted) {
    applyChanges();   // reached only after dlg's event loop exits
}
```

### Safely stopping a custom event loop

```cpp
QEventLoop loop;
QTimer::singleShot(5000, &loop, &QEventLoop::quit); // timeout after 5 s
loop.exec();     // blocks; returns when quit() is called or timer fires
qDebug() << "Loop finished";
```

---

## Summary

```
  ┌─────────────────────────────────────────────────────────────────────┐
  │                    Qt Event System – Quick Reference                │
  ├─────────────────────┬───────────────────────────────────────────────┤
  │ Concept             │ Key Points                                    │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ QEvent              │ Base class for all events. Carries type(),    │
  │                     │ spontaneous(), isAccepted() flags.            │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ QEvent subclasses   │ QMouseEvent, QKeyEvent, QPaintEvent, etc.     │
  │                     │ Each adds relevant payload (pos, key, rect…). │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ event() dispatcher  │ Central virtual in QObject; override to       │
  │                     │ catch all types or types without a dedicated  │
  │                     │ handler. Always call the base class for       │
  │                     │ unhandled types.                              │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ Specialised         │ keyPressEvent(), mousePressEvent(),           │
  │ handlers            │ paintEvent(), resizeEvent(), closeEvent()…    │
  │                     │ Override these for common UI events.          │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ accept / ignore     │ accept() stops propagation to parent.         │
  │                     │ ignore() passes event up the parent chain.    │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ installEventFilter  │ Intercept another object's events without     │
  │                     │ subclassing it. return true = consume event.  │
  │                     │ Multiple filters: LIFO order.                 │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ sendEvent()         │ Synchronous. Stack QEvent OK. Returns bool.   │
  │                     │ Caller keeps ownership of the event object.   │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ postEvent()         │ Asynchronous. Heap QEvent required.           │
  │                     │ Qt deletes event after delivery.              │
  │                     │ Thread-safe; use across threads.              │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ Custom events       │ QEvent::registerEventType() for unique ID.    │
  │                     │ Subclass QEvent to carry payload.             │
  │                     │ Override event() in receiver to handle them.  │
  ├─────────────────────┼───────────────────────────────────────────────┤
  │ exec() / event loop │ QCoreApplication::exec() is the heart of a    │
  │                     │ Qt app. Blocks until quit(). QEventLoop can   │
  │                     │ create nested loops (modal dialogs).          │
  └─────────────────────┴───────────────────────────────────────────────┘
```

### Key Rules to Remember

1. **Always call the base class** in overridden `event()` and specialised
   handlers for types you do not fully handle, so Qt's default behaviour
   (focus management, shortcuts, etc.) is preserved.

2. **sendEvent → stack allocation is fine; postEvent → always heap.**  
   Qt deletes posted events; it must not try to delete a stack object.

3. **Event filters are removed automatically** when the filter *object* is
   destroyed, but not when the *target* is destroyed — remove manually if
   lifetimes differ to avoid dangling-pointer crashes.

4. **`QCoreApplication::processEvents()` is dangerous** inside business logic;
   prefer `QEventLoop` for controlled nested loops and `QTimer::singleShot(0,…)`
   for deferred work.

5. **Custom events are the safest cross-thread payload mechanism** when you need
   to pass arbitrary data from a worker thread to a GUI object, avoiding the
   complexity of shared memory and mutexes.