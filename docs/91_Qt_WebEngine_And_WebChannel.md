# 91. Qt WebEngine & WebChannel

- **Architecture** — ASCII diagrams of the Qt/Chromium process model and IPC boundary
- **Setup** — both qmake `.pro` and CMake configurations
- **QWebEngineView (C++)** — browser widget, local HTML loading, JavaScript execution, script injection, and a custom `QWebEnginePage` subclass for navigation interception and JS console logging
- **WebEngineView (QML)** — complete navigation bar, progress, error handling, and channel wiring in QML
- **QWebChannel** — the full C++ backend (`QObject` with properties, slots, and signals), channel registration, and the complete JavaScript side using `qwebchannel.js`
- **Advanced features** — custom URL scheme handler, request interceptor (ad blocking + header injection), settings configuration, and DevTools attachment
- **Security** — ASCII diagrams of the security boundary and CORS flow, CSP embedding, input validation patterns, CORS workaround via C++ proxy, untrusted-content isolation, and a checklist
- **Summary** — quick-reference calling pattern table and design guidance


> Embedding Chromium with `QWebEngineView` / `WebEngineView` QML,  
> `QWebChannel` for bidirectional JS↔C++ messaging, and security considerations (CORS, CSP).

---

## Table of Contents

1. [Overview](#overview)
2. [Architecture](#architecture)
3. [Setting Up Qt WebEngine](#setting-up-qt-webengine)
4. [QWebEngineView — C++ Widgets](#qwebengineview--c-widgets)
5. [WebEngineView — QML](#webengineview--qml)
6. [QWebChannel — Bidirectional JS↔C++ Messaging](#qwebchannel--bidirectional-jsc-messaging)
7. [JavaScript API — qwebchannel.js](#javascript-api--qwebchanneljs)
8. [Advanced WebEngine Features](#advanced-webengine-features)
9. [Security Considerations](#security-considerations)
10. [Summary](#summary)

---

## Overview

**Qt WebEngine** embeds a full Chromium-based browser engine inside a Qt application.
It replaces the older Qt WebKit module and gives you:

- A fully featured HTML5/CSS3/JavaScript rendering engine
- Hardware-accelerated 2D and 3D graphics (WebGL)
- PDF viewing, audio/video playback
- Developer tools (Chrome DevTools Protocol)

**Qt WebChannel** is a communication bridge that lets JavaScript running inside the web
page call C++ slots and read/write C++ properties — and conversely lets C++ emit signals
that JavaScript listeners receive — all over a secure, asynchronous channel.

```
  ┌───────────────────────────────────────────────────────────┐
  │                    Qt Application                         │
  │                                                           │
  │  ┌─────────────────────┐     ┌──────────────────────┐     │
  │  │  C++ / QML Backend  │     │  QWebEngineView /    │     │
  │  │                     │     │  WebEngineView (QML) │     │
  │  │  QObject subclass   │◄───►│                      │     │
  │  │  (slots, signals,   │     │  ┌────────────────┐  │     │
  │  │   properties)       │     │  │  Chromium Page │  │     │
  │  └────────┬────────────┘     │  │  HTML/JS/CSS   │  │     │
  │           │                  │  └────────────────┘  │     │
  │           │  QWebChannel     └──────────────────────┘     │
  │           └──────────────────────────────────────────────►│
  └───────────────────────────────────────────────────────────┘
```

---

## Architecture

```
  Qt WebEngine Stack
  ══════════════════════════════════════════════════════════
  
  ┌──────────────────────────────────────────────────────┐
  │           Your Application Layer                     │
  │   QWebEngineView   WebEngineView(QML)   QWebChannel  │
  └────────────────────────┬─────────────────────────────┘
                           │
  ┌────────────────────────▼─────────────────────────────┐
  │           Qt WebEngine Module                        │
  │   QWebEnginePage   QWebEngineProfile                 │
  │   QWebEngineSettings   QWebEngineScript              │
  └────────────────────────┬─────────────────────────────┘
                           │
  ┌────────────────────────▼─────────────────────────────┐
  │           Chromium (Content Layer)                   │
  │   Blink (HTML/CSS)   V8 (JavaScript)   Skia (2D)     │
  │   WebGL   Media   Network Stack                      │
  └──────────────────────────────────────────────────────┘


  Process Model
  ══════════════════════════════════════════════════════════

  ┌─────────────────────────────┐
  │  Main Qt Process (GUI)      │
  │  QWebEngineView / Page      │
  │  QWebChannel transport      │
  └──────────┬──────────────────┘
             │  IPC (Mojo / Shared Memory)
  ┌──────────▼──────────────────┐
  │  Renderer Process           │
  │  (sandboxed Chromium)       │
  │  Blink + V8 + WebChannel    │
  └─────────────────────────────┘
```

---

## Setting Up Qt WebEngine

### .pro File (qmake)

```qmake
QT += webenginewidgets webchannel

# Minimum Qt version required
greaterThan(QT_MAJOR_VERSION, 5): QT += webenginewidgets webchannel
```

### CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.16)
project(WebEngineDemo)

find_package(Qt6 REQUIRED COMPONENTS
    Core Widgets WebEngineWidgets WebChannel)

qt_add_executable(WebEngineDemo
    main.cpp
    mainwindow.cpp
    mainwindow.h
    backend.cpp
    backend.h
)

target_link_libraries(WebEngineDemo PRIVATE
    Qt6::Core
    Qt6::Widgets
    Qt6::WebEngineWidgets
    Qt6::WebChannel
)
```

### main.cpp — Initialisation

```cpp
#include <QApplication>
#include <QtWebEngineWidgets>   // Must be included before QApplication on some platforms
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    // Required before QApplication for WebEngine
    QCoreApplication::setAttribute(Qt::AA_ShareOpenGLContexts);

    QApplication app(argc, argv);

    // Optional: configure the default profile
    QWebEngineProfile::defaultProfile()->setHttpCacheType(
        QWebEngineProfile::MemoryHttpCache);

    MainWindow w;
    w.show();
    return app.exec();
}
```

---

## QWebEngineView — C++ Widgets

### Basic Browser Widget

```cpp
// mainwindow.h
#pragma once
#include <QMainWindow>
#include <QWebEngineView>
#include <QWebEnginePage>
#include <QProgressBar>
#include <QLineEdit>
#include <QToolBar>

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    void onLoadProgress(int progress);
    void onLoadFinished(bool ok);
    void onTitleChanged(const QString &title);
    void navigateTo(const QString &url);

private:
    QWebEngineView  *m_view;
    QLineEdit       *m_urlBar;
    QProgressBar    *m_progress;
};
```

```cpp
// mainwindow.cpp
#include "mainwindow.h"
#include <QVBoxLayout>
#include <QUrl>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    // --- Toolbar ---
    auto *toolbar = addToolBar("Navigation");
    m_urlBar = new QLineEdit(this);
    toolbar->addAction("←", this, [this]{ m_view->back(); });
    toolbar->addAction("→", this, [this]{ m_view->forward(); });
    toolbar->addAction("↺", this, [this]{ m_view->reload(); });
    toolbar->addWidget(m_urlBar);
    toolbar->addAction("Go", this, [this]{
        navigateTo(m_urlBar->text());
    });

    // --- WebView ---
    m_view = new QWebEngineView(this);
    setCentralWidget(m_view);

    // --- Progress bar ---
    m_progress = new QProgressBar(statusBar());
    m_progress->setMaximumWidth(200);
    statusBar()->addPermanentWidget(m_progress);

    // --- Connections ---
    connect(m_view, &QWebEngineView::loadProgress,
            this, &MainWindow::onLoadProgress);
    connect(m_view, &QWebEngineView::loadFinished,
            this, &MainWindow::onLoadFinished);
    connect(m_view, &QWebEngineView::titleChanged,
            this, &MainWindow::onTitleChanged);
    connect(m_view, &QWebEngineView::urlChanged, this,
            [this](const QUrl &url){
                m_urlBar->setText(url.toString());
            });

    // Load initial page
    m_view->load(QUrl("https://www.qt.io"));
    resize(1024, 768);
}

void MainWindow::onLoadProgress(int progress)
{
    m_progress->setValue(progress);
    m_progress->setVisible(progress < 100);
}

void MainWindow::onLoadFinished(bool ok)
{
    statusBar()->showMessage(ok ? "Loaded" : "Load failed", 3000);
}

void MainWindow::onTitleChanged(const QString &title)
{
    setWindowTitle(title + " — Qt WebEngine");
}

void MainWindow::navigateTo(const QString &url)
{
    QString normalised = url;
    if (!url.startsWith("http://") && !url.startsWith("https://"))
        normalised.prepend("https://");
    m_view->load(QUrl(normalised));
}
```

### Loading Local HTML and Executing JavaScript

```cpp
// Load HTML from string
void loadCustomPage(QWebEngineView *view)
{
    const QString html = R"(
        <!DOCTYPE html>
        <html>
        <head>
            <meta charset="utf-8">
            <title>Custom Page</title>
            <style>
                body { font-family: Arial; background: #1e1e2e; color: #cdd6f4; }
                h1   { color: #89b4fa; }
            </style>
        </head>
        <body>
            <h1>Hello from Qt WebEngine</h1>
            <p id="msg">Waiting...</p>
        </body>
        </html>
    )";

    // baseUrl establishes the origin for security purposes
    view->setHtml(html, QUrl("qrc:///"));
}

// Execute JavaScript in the page context
void runScript(QWebEngineView *view)
{
    // Asynchronous — result delivered to lambda
    view->page()->runJavaScript(
        R"( document.getElementById('msg').textContent = 'Qt says hello!'; )",
        [](const QVariant &result) {
            qDebug() << "JS returned:" << result;
        }
    );
}

// Inject a persistent script (runs on every page load)
void injectScript(QWebEnginePage *page)
{
    QWebEngineScript script;
    script.setName("MyInjectedScript");
    script.setSourceUrl(QUrl("qrc:///scripts/init.js"));
    script.setInjectionPoint(QWebEngineScript::DocumentReady);
    script.setWorldId(QWebEngineScript::MainWorld);
    script.setRunsOnSubFrames(false);
    page->scripts().insert(script);
}
```

### Custom QWebEnginePage — Intercepting Navigation

```cpp
// customenginepage.h
#pragma once
#include <QWebEnginePage>

class CustomPage : public QWebEnginePage
{
    Q_OBJECT
public:
    explicit CustomPage(QObject *parent = nullptr);

protected:
    // Called before each navigation
    bool acceptNavigationRequest(const QUrl &url,
                                 NavigationType type,
                                 bool isMainFrame) override;

    // Custom JS dialog handling
    void javaScriptAlert(const QUrl &origin,
                         const QString &msg) override;

    void javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level,
                                  const QString &message,
                                  int lineNumber,
                                  const QString &sourceID) override;
};
```

```cpp
// customenginepage.cpp
#include "customenginepage.h"
#include <QDebug>
#include <QMessageBox>

CustomPage::CustomPage(QObject *parent)
    : QWebEnginePage(parent) {}

bool CustomPage::acceptNavigationRequest(const QUrl &url,
                                         NavigationType type,
                                         bool isMainFrame)
{
    // Block navigation to external domains from main frame
    if (isMainFrame && type == NavigationTypeLinkClicked) {
        if (url.host() != "trusted.example.com") {
            qWarning() << "Blocked navigation to:" << url;
            return false;   // deny
        }
    }
    return QWebEnginePage::acceptNavigationRequest(url, type, isMainFrame);
}

void CustomPage::javaScriptAlert(const QUrl &origin, const QString &msg)
{
    QMessageBox::information(view(), "Page says:", msg);
}

void CustomPage::javaScriptConsoleMessage(JavaScriptConsoleMessageLevel level,
                                           const QString &message,
                                           int lineNumber,
                                           const QString &sourceID)
{
    const char *lvl = (level == ErrorMessageLevel) ? "ERR"
                    : (level == WarningMessageLevel) ? "WARN" : "INFO";
    qDebug() << "[JS" << lvl << "]" << sourceID << ":" << lineNumber << message;
}
```

---

## WebEngineView — QML

### Basic QML Setup

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import QtWebEngine 1.15

ApplicationWindow {
    id: root
    visible: true
    width: 1024; height: 768
    title: webView.title || "Qt WebEngine"

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        // --- Navigation bar ---
        RowLayout {
            Layout.fillWidth: true
            Layout.margins: 4

            Button { text: "←"; onClicked: webView.goBack()    }
            Button { text: "→"; onClicked: webView.goForward() }
            Button { text: "↺"; onClicked: webView.reload()    }

            TextField {
                id: urlField
                Layout.fillWidth: true
                text: webView.url
                onAccepted: webView.url = text
            }
        }

        // --- Progress bar ---
        ProgressBar {
            Layout.fillWidth: true
            value: webView.loadProgress / 100.0
            visible: webView.loading
        }

        // --- Web view ---
        WebEngineView {
            id: webView
            Layout.fillWidth: true
            Layout.fillHeight: true

            url: "https://www.qt.io"

            // Intercept new window requests
            onNewWindowRequested: function(request) {
                request.openIn(webView)   // open in same view
            }

            // Certificate error handling
            onCertificateError: function(error) {
                error.defer()
                // show UI to ask user
                certDialog.error = error
                certDialog.open()
            }

            onLoadingChanged: function(loadRequest) {
                if (loadRequest.status === WebEngineLoadingInfo.LoadSucceededStatus)
                    console.log("Loaded:", loadRequest.url)
                else if (loadRequest.status === WebEngineLoadingInfo.LoadFailedStatus)
                    console.warn("Failed:", loadRequest.errorString)
            }
        }
    }

    // Certificate error dialog
    Dialog {
        id: certDialog
        property var error
        title: "Certificate Error"
        Label { text: certDialog.error ? certDialog.error.description : "" }
        standardButtons: Dialog.Yes | Dialog.No
        onAccepted: certDialog.error.acceptCertificate()
        onRejected: certDialog.error.rejectCertificate()
    }
}
```

### QML with WebChannel Integration

```qml
// main_with_channel.qml
import QtQuick 2.15
import QtWebEngine 1.15
import QtWebChannel 1.15

Item {
    WebChannel {
        id: channel
        registeredObjects: [backend]   // C++ object exposed to JS
    }

    WebEngineView {
        anchors.fill: parent
        url: "qrc:///index.html"
        webChannel: channel
    }
}
```

---

## QWebChannel — Bidirectional JS↔C++ Messaging

### Communication Flow

```
  C++ Side                                    JavaScript Side
  ════════                                    ═══════════════

  class Backend : public QObject             var backend;
  {                                           new QWebChannel(
      Q_PROPERTY(...)                             qt.webChannelTransport,
      Q_INVOKABLE void doSomething()              function(channel) {
      signals:                                        backend =
          void dataReady(QString data)                    channel.objects.backend;
  };                                              }
                                              );

  ┌──────────────┐   signal emission   ┌───────────────────┐
  │   Backend    │──────────────────►  │  JS listener      │
  │  (C++ obj)   │                     │  backend.dataReady│
  │              │◄──────────────────  │  .connect(cb)     │
  │  slot called │   JS invocation     │                   │
  └──────────────┘                     └───────────────────┘
         ▲
         │  QWebChannel transport (over page's IPC)
         ▼
  ┌──────────────┐
  │QWebEnginePage│
  └──────────────┘
```

### C++ Backend Object

```cpp
// backend.h
#pragma once
#include <QObject>
#include <QString>
#include <QVariantMap>

class Backend : public QObject
{
    Q_OBJECT

    // Properties are readable and writable from JavaScript
    Q_PROPERTY(QString  userName  READ userName  WRITE setUserName  NOTIFY userNameChanged)
    Q_PROPERTY(int      clickCount READ clickCount                   NOTIFY clickCountChanged)

public:
    explicit Backend(QObject *parent = nullptr);

    // Getters
    QString userName()  const { return m_userName; }
    int     clickCount() const { return m_clickCount; }

    // Setter
    void setUserName(const QString &name);

public slots:
    // Invokable from JavaScript
    Q_INVOKABLE void    sendMessage(const QString &msg);
    Q_INVOKABLE QString getSystemInfo();
    Q_INVOKABLE void    processData(const QVariantMap &data);

    // Async: call jsCallback when done, passing result
    Q_INVOKABLE void fetchData(const QString &query,
                               const QJSValue &jsCallback);

signals:
    void userNameChanged(const QString &name);
    void clickCountChanged(int count);

    // Signals received as events in JavaScript
    void messageReceived(const QString &message);
    void dataReady(const QVariantMap &data);
    void errorOccurred(const QString &errorCode, const QString &details);

private:
    QString m_userName;
    int     m_clickCount = 0;
};
```

```cpp
// backend.cpp
#include "backend.h"
#include <QSysInfo>
#include <QDateTime>
#include <QJsonDocument>

Backend::Backend(QObject *parent) : QObject(parent)
{
    m_userName = "Guest";
}

void Backend::setUserName(const QString &name)
{
    if (m_userName == name) return;
    m_userName = name;
    emit userNameChanged(m_userName);
}

void Backend::sendMessage(const QString &msg)
{
    qDebug() << "JS sent message:" << msg;
    m_clickCount++;
    emit clickCountChanged(m_clickCount);

    // Echo back to JavaScript via signal
    QString reply = QString("Echo [%1]: %2")
                        .arg(QDateTime::currentDateTime()
                                 .toString("hh:mm:ss"),
                             msg);
    emit messageReceived(reply);
}

QString Backend::getSystemInfo()
{
    // Returns a JSON string to JavaScript
    QVariantMap info;
    info["os"]          = QSysInfo::prettyProductName();
    info["arch"]        = QSysInfo::currentCpuArchitecture();
    info["qtVersion"]   = qVersion();
    info["timestamp"]   = QDateTime::currentDateTime().toString(Qt::ISODate);

    return QString::fromUtf8(
        QJsonDocument::fromVariant(info).toJson(QJsonDocument::Compact));
}

void Backend::processData(const QVariantMap &data)
{
    // 'data' is a JS object converted to QVariantMap automatically
    qDebug() << "Received data from JS:" << data;

    QVariantMap result;
    result["status"]    = "ok";
    result["processed"] = data.size();
    result["source"]    = data.value("source", "unknown");
    emit dataReady(result);
}

void Backend::fetchData(const QString &query, const QJSValue &jsCallback)
{
    // Simulate async work, then call back into JS
    // In real code this might use QNetworkAccessManager etc.
    QVariantMap result;
    result["query"]     = query;
    result["result"]    = "Simulated result for: " + query;
    result["count"]     = 42;

    if (jsCallback.isCallable()) {
        // Call the JS function with result as argument
        QJSValue cb = jsCallback;
        cb.call({ cb.engine()->toScriptValue(result) });
    }
}
```

### Registering the Channel

```cpp
// mainwindow.cpp (relevant section)
#include <QWebEngineView>
#include <QWebEnginePage>
#include <QWebChannel>
#include "backend.h"

void MainWindow::setupWebChannel()
{
    auto *channel = new QWebChannel(this);
    auto *backend = new Backend(this);

    // Register under the name "backend" — accessible as
    // channel.objects.backend in JavaScript
    channel->registerObject("backend", backend);

    // Optionally register more objects
    // channel->registerObject("fileService", m_fileService);

    // Attach channel to the page
    m_view->page()->setWebChannel(channel);

    // Load the page AFTER setting the channel so the injected
    // qwebchannel.js transport is available immediately
    m_view->load(QUrl("qrc:///index.html"));
}
```

---

## JavaScript API — qwebchannel.js

The file `qwebchannel.js` is provided by Qt and must be loaded in the HTML page.
You can either serve it from a web server or use the built-in `qrc:///qtwebchannel/qwebchannel.js`.

### HTML Page Using WebChannel

```html
<!-- index.html (stored as a Qt resource) -->
<!DOCTYPE html>
<html>
<head>
    <meta charset="utf-8">
    <title>Qt WebChannel Demo</title>
    <style>
        body      { font-family: Arial; margin: 20px;
                    background: #1e1e2e; color: #cdd6f4; }
        button    { background: #89b4fa; color: #1e1e2e;
                    border: none; padding: 8px 16px;
                    border-radius: 4px; cursor: pointer; }
        #log      { background: #181825; padding: 10px;
                    height: 200px; overflow-y: auto;
                    font-family: monospace; font-size: 13px; }
        .ok   { color: #a6e3a1; }
        .err  { color: #f38ba8; }
        .info { color: #89dceb; }
    </style>
</head>
<body>
    <h2>Qt WebChannel Bridge</h2>

    <p>User: <span id="userName">—</span></p>

    <input  id="msgInput"  type="text"   placeholder="Type a message…">
    <button id="sendBtn"               >Send to C++</button>
    <button id="infoBtn"               >Get System Info</button>
    <button id="fetchBtn"              >Fetch Data (async)</button>

    <br><br>
    <div id="log"></div>

    <!-- Qt's WebChannel transport library -->
    <script src="qrc:///qtwebchannel/qwebchannel.js"></script>
    <script src="app.js"></script>
</body>
</html>
```

```javascript
// app.js
"use strict";

let backend = null;

function log(msg, type = "info") {
    const div = document.getElementById("log");
    const line = document.createElement("div");
    line.className = type;
    line.textContent = `[${new Date().toLocaleTimeString()}] ${msg}`;
    div.appendChild(line);
    div.scrollTop = div.scrollHeight;
}

// ── Initialise WebChannel ─────────────────────────────────────────────────────
//
// qt.webChannelTransport is injected by Qt into the page's JS context
// automatically when a QWebChannel is attached to the page.
//
document.addEventListener("DOMContentLoaded", () => {
    if (typeof qt === "undefined" || !qt.webChannelTransport) {
        log("WebChannel transport not available — running outside Qt?", "err");
        return;
    }

    new QWebChannel(qt.webChannelTransport, (channel) => {

        // Retrieve the registered C++ object
        backend = channel.objects.backend;

        log("WebChannel connected. Objects: " +
            Object.keys(channel.objects).join(", "), "ok");

        // ── Read a C++ property ─────────────────────────────────────────────
        document.getElementById("userName").textContent = backend.userName;

        // ── Watch property changes ──────────────────────────────────────────
        backend.userNameChanged.connect((newName) => {
            document.getElementById("userName").textContent = newName;
            log(`userName changed to: ${newName}`, "info");
        });

        backend.clickCountChanged.connect((count) => {
            log(`Click count is now: ${count}`, "info");
        });

        // ── Listen to C++ signals ───────────────────────────────────────────
        backend.messageReceived.connect((msg) => {
            log(`C++ says: ${msg}`, "ok");
        });

        backend.dataReady.connect((data) => {
            log(`dataReady: ${JSON.stringify(data)}`, "ok");
        });

        backend.errorOccurred.connect((code, details) => {
            log(`ERROR ${code}: ${details}`, "err");
        });

        // ── Wire up UI ──────────────────────────────────────────────────────
        document.getElementById("sendBtn").addEventListener("click", () => {
            const msg = document.getElementById("msgInput").value.trim();
            if (msg) backend.sendMessage(msg);   // call C++ slot
        });

        document.getElementById("infoBtn").addEventListener("click", () => {
            const json = backend.getSystemInfo();   // synchronous return value
            const obj  = JSON.parse(json);
            log(`OS: ${obj.os}  Qt: ${obj.qtVersion}  Arch: ${obj.arch}`, "info");
        });

        document.getElementById("fetchBtn").addEventListener("click", () => {
            // Pass a JS callback for async result
            backend.fetchData("my_query", (result) => {
                log(`Async result: ${JSON.stringify(result)}`, "ok");
            });
        });

        // ── Write a C++ property from JS ────────────────────────────────────
        setTimeout(() => {
            backend.userName = "WebUser";   // triggers NOTIFY signal on C++ side
        }, 1000);
    });
});
```

---

## Advanced WebEngine Features

### Custom URL Scheme Handler

```cpp
// customschemehandler.h
#pragma once
#include <QWebEngineUrlSchemeHandler>
#include <QWebEngineUrlRequestJob>

class AppSchemeHandler : public QWebEngineUrlSchemeHandler
{
    Q_OBJECT
public:
    explicit AppSchemeHandler(QObject *parent = nullptr);

    void requestStarted(QWebEngineUrlRequestJob *job) override;
};
```

```cpp
// customschemehandler.cpp
#include "customschemehandler.h"
#include <QFile>
#include <QMimeDatabase>

AppSchemeHandler::AppSchemeHandler(QObject *parent)
    : QWebEngineUrlSchemeHandler(parent) {}

void AppSchemeHandler::requestStarted(QWebEngineUrlRequestJob *job)
{
    const QUrl url = job->requestUrl();
    // Map  app://local/path  →  :/resources/path  (Qt resources)
    QString resourcePath = ":/" + url.path();

    auto *file = new QFile(resourcePath, job);
    if (!file->open(QIODevice::ReadOnly)) {
        job->fail(QWebEngineUrlRequestJob::UrlNotFound);
        return;
    }

    QMimeDatabase db;
    QMimeType mime = db.mimeTypeForFile(resourcePath);
    job->reply(mime.name().toUtf8(), file);
}
```

```cpp
// Register the scheme BEFORE QApplication is created
void registerSchemes()
{
    QWebEngineUrlScheme scheme("app");
    scheme.setFlags(
        QWebEngineUrlScheme::SecureScheme |
        QWebEngineUrlScheme::LocalScheme  |
        QWebEngineUrlScheme::LocalAccessAllowed);
    QWebEngineUrlScheme::registerScheme(scheme);
}

// Then install the handler on a profile
void installHandler(QWebEngineProfile *profile)
{
    profile->installUrlSchemeHandler("app",
        new AppSchemeHandler(profile));
}
```

### Request Interception

```cpp
// requestinterceptor.h
#pragma once
#include <QWebEngineUrlRequestInterceptor>

class RequestInterceptor : public QWebEngineUrlRequestInterceptor
{
    Q_OBJECT
public:
    explicit RequestInterceptor(QObject *parent = nullptr);
    void interceptRequest(QWebEngineUrlRequestInfo &info) override;
};
```

```cpp
// requestinterceptor.cpp
#include "requestinterceptor.h"
#include <QDebug>

void RequestInterceptor::interceptRequest(QWebEngineUrlRequestInfo &info)
{
    const QUrl url = info.requestUrl();

    // Block tracking/ad domains
    static const QStringList blocked = {
        "doubleclick.net", "googlesyndication.com", "adservice.google.com"
    };
    for (const QString &domain : blocked) {
        if (url.host().contains(domain)) {
            info.block(true);
            return;
        }
    }

    // Add custom request headers
    info.setHttpHeader("X-Custom-Header", "QtApp/1.0");

    // Log requests (debug builds only)
    qDebug() << "REQ" << info.resourceType() << url.toString();
}
```

```cpp
// Install on profile
profile->setUrlRequestInterceptor(new RequestInterceptor(profile));
```

### WebEngine Settings

```cpp
void configureSettings(QWebEnginePage *page)
{
    QWebEngineSettings *s = page->settings();

    // Enable features
    s->setAttribute(QWebEngineSettings::JavascriptEnabled,         true);
    s->setAttribute(QWebEngineSettings::LocalStorageEnabled,       true);
    s->setAttribute(QWebEngineSettings::WebGLEnabled,              true);
    s->setAttribute(QWebEngineSettings::Accelerated2dCanvasEnabled,true);
    s->setAttribute(QWebEngineSettings::ScrollAnimatorEnabled,     true);
    s->setAttribute(QWebEngineSettings::FullScreenSupportEnabled,  true);

    // Disable risky features for embedded use
    s->setAttribute(QWebEngineSettings::PluginsEnabled,            false);
    s->setAttribute(QWebEngineSettings::JavascriptCanOpenWindows,  false);
    s->setAttribute(QWebEngineSettings::AllowRunningInsecureContent,false);
    s->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    s->setAttribute(QWebEngineSettings::LocalContentCanAccessFileUrls,   false);

    // Default font
    s->setFontFamily(QWebEngineSettings::StandardFont, "Arial");
    s->setFontSize(QWebEngineSettings::DefaultFontSize, 16);
}
```

### DevTools and Debugging

```cpp
// Attach DevTools of one view to another "inspector" view
void attachDevTools(QWebEngineView *devView, QWebEnginePage *targetPage)
{
    devView->page()->setInspectedPage(targetPage);
    devView->show();
}

// Or connect to the remote DevTools port
// Launch app with: --remote-debugging-port=9222
// Then open: http://localhost:9222 in Chrome
```

---

## Security Considerations

### Architecture Overview

```
  Security Boundary Map
  ════════════════════════════════════════════════════════════════

   Qt Process (trusted)           Renderer (sandboxed)
  ┌─────────────────────┐        ┌──────────────────────────────┐
  │                     │        │                              │
  │  C++ Backend        │  IPC   │  Web Page Origin             │
  │  (full OS access)   │◄──────►│  (limited to origin rules)   │
  │                     │        │                              │
  │  QWebChannel        │        │  JavaScript                  │
  │  (message filter)   │        │  (cannot escape sandbox)     │
  │                     │        │                              │
  └─────────────────────┘        └──────────────────────────────┘
          │                               │
          │ validate & sanitize           │ CSP prevents
          │ all JS input                  │ unauthorized scripts
          ▼                               ▼
   Accept / Reject                 Allow / Block resources


  CORS Request Flow
  ════════════════════════════════════════════════════════════════

  WebPage (origin A)          Qt App              Remote Server (origin B)
       │                        │                        │
       │── fetch(origin B) ────►│                        │
       │                        │── HTTP Request ────────►│
       │                        │◄── Response + CORS hdrs─│
       │                        │                        │
       │  if Access-Control-    │                        │
       │  Allow-Origin: A  ◄───►│                        │
       │  → JS gets response    │                        │
       │  else → CORS Error     │                        │
```

### Content Security Policy (CSP)

```cpp
// Inject CSP header via a custom scheme handler or
// set it directly in your HTML <meta> tag.

// Option 1: In HTML
const QString html = R"(
    <!DOCTYPE html>
    <html>
    <head>
        <meta http-equiv="Content-Security-Policy"
              content="default-src 'self';
                       script-src  'self' 'nonce-abc123';
                       style-src   'self' 'unsafe-inline';
                       img-src     'self' data: https:;
                       connect-src 'self' https://api.example.com;
                       frame-src   'none';
                       object-src  'none';">
    </head>
    <body>...</body>
    </html>
)";
view->setHtml(html, QUrl("app://local/"));

// Option 2: Via request interceptor — add response header
// (only works for pages served over http/https or custom scheme)
void RequestInterceptor::interceptRequest(QWebEngineUrlRequestInfo &info)
{
    // Headers can only be set on requests, not responses in Qt 6.
    // For response CSP, embed it in the HTML or use a custom scheme handler.
}
```

### Input Validation on the C++ Side

```cpp
// backend.cpp — always validate data coming from JavaScript
void Backend::processData(const QVariantMap &data)
{
    // 1. Validate presence and types
    if (!data.contains("action") || !data["action"].canConvert<QString>()) {
        emit errorOccurred("INVALID_INPUT", "Missing or wrong type for 'action'");
        return;
    }

    QString action = data["action"].toString();

    // 2. Whitelist allowed actions
    static const QStringList allowed = { "save", "load", "reset" };
    if (!allowed.contains(action)) {
        emit errorOccurred("FORBIDDEN_ACTION", action);
        return;
    }

    // 3. Sanitise string fields — never pass raw JS strings to OS calls
    QString payload = data.value("payload").toString()
                          .left(4096)       // length limit
                          .trimmed();

    // 4. Never pass JS data directly to:
    //    - QProcess::start()
    //    - QSqlQuery (use prepared statements)
    //    - QFile paths without canonicalisation
    //    - eval() / runJavaScript() back into the page

    qDebug() << "Safe action:" << action << "payload len:" << payload.size();
    QVariantMap result{ {"status", "ok"}, {"action", action} };
    emit dataReady(result);
}
```

### CORS Configuration

```cpp
// For cross-origin requests originating from the embedded page,
// configure a QNetworkAccessManager with appropriate headers,
// or handle them via a custom proxy scheme.

// A common pattern: let the C++ backend make the real HTTP call
// and return the result to JS via QWebChannel, avoiding CORS entirely.

void Backend::fetchRemoteData(const QString &endpoint,
                               const QJSValue &callback)
{
    auto *manager = new QNetworkAccessManager(this);
    QNetworkRequest req(QUrl(endpoint));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    auto *reply = manager->get(req);
    connect(reply, &QNetworkReply::finished, this, [reply, callback]() mutable {
        if (reply->error() != QNetworkReply::NoError) {
            // return error to JS
            if (callback.isCallable()) {
                QJSValue cb = callback;
                cb.call({ QString("error: " + reply->errorString()) });
            }
        } else {
            QByteArray data = reply->readAll();
            if (callback.isCallable()) {
                QJSValue cb = callback;
                cb.call({ QString::fromUtf8(data) });
            }
        }
        reply->deleteLater();
    });
}
```

### Isolating Untrusted Content

```cpp
// Use an off-the-record (private) profile for untrusted content
void loadUntrustedContent(const QUrl &url, QWidget *parent)
{
    auto *profile  = new QWebEngineProfile(parent);   // off-the-record
    auto *page     = new QWebEnginePage(profile, parent);
    auto *view     = new QWebEngineView(parent);

    // Lock down settings
    auto *s = page->settings();
    s->setAttribute(QWebEngineSettings::JavascriptEnabled,               false);
    s->setAttribute(QWebEngineSettings::LocalStorageEnabled,             false);
    s->setAttribute(QWebEngineSettings::LocalContentCanAccessRemoteUrls, false);
    s->setAttribute(QWebEngineSettings::PluginsEnabled,                  false);

    // Do NOT attach a QWebChannel to this page
    view->setPage(page);
    page->load(url);
    view->show();
}
```

### Security Checklist

```
  ╔══════════════════════════════════════════════════════════════╗
  ║  Qt WebEngine Security Checklist                             ║
  ╠══════════════════════════════════════════════════════════════╣
  ║  [ ] Set a strict Content-Security-Policy in every page      ║
  ║  [ ] Use qrc:/// or custom scheme — avoid file:///           ║
  ║  [ ] Validate & whitelist ALL data received from JS          ║
  ║  [ ] Never pass JS strings to OS calls without sanitising    ║
  ║  [ ] Disable JavaScript for untrusted / third-party pages    ║
  ║  [ ] Don't attach QWebChannel to pages loading remote URLs   ║
  ║  [ ] Use off-the-record profiles for sandboxed content       ║
  ║  [ ] Override acceptNavigationRequest to control navigation  ║
  ║  [ ] Intercept requests to block ads / tracking scripts      ║
  ║  [ ] Let C++ make HTTP calls (avoids CORS in the renderer)   ║
  ║  [ ] Use QWebEngineScript IsolatedWorld for injected scripts ║
  ╚══════════════════════════════════════════════════════════════╝
```

---

## Summary

Qt WebEngine and Qt WebChannel together form a powerful toolkit for hybrid
desktop/web applications. Here is a concise recap of the key points:

**Qt WebEngine** embeds a full Chromium rendering engine. Use `QWebEngineView`
in C++ widget applications or `WebEngineView` in QML. It supports the complete
modern web platform: HTML5, CSS3, WebGL, media, service workers, and the
Chrome DevTools Protocol. The renderer runs in a sandboxed child process,
isolating the web content from the host application.

**QWebChannel** is the IPC bridge between JavaScript and C++. Expose any
`QObject` subclass by calling `channel->registerObject("name", obj)` and
attaching the channel to a `QWebEnginePage`. On the JavaScript side, load
`qwebchannel.js` and construct a `QWebChannel` instance; all registered
C++ objects appear under `channel.objects`. Properties, slots, and signals
are all transparent across the bridge.

**Calling patterns summary:**

```
  JS → C++  : call a Q_INVOKABLE slot   backend.methodName(args)
  C++ → JS  : emit a signal             emit dataReady(result)
  JS reads  : access a Q_PROPERTY       let v = backend.propName
  JS writes : set a Q_PROPERTY          backend.propName = value
  Async     : pass a JS callback        backend.fetchData(q, cb)
```

**Security is the most critical concern.** The web renderer is a large
attack surface. Always validate every piece of data that crosses from
JavaScript into C++. Use Content Security Policy headers, restrict
navigation via `acceptNavigationRequest`, isolate untrusted pages in
their own profiles without a WebChannel, and let C++ make network
requests on behalf of JavaScript to avoid CORS issues entirely.

Qt WebEngine is best suited for applications that need a rich web-based UI
tightly integrated with native OS capabilities — dashboards, configuration
tools, documentation viewers, hybrid mobile-style apps — where the
JavaScript↔C++ bridge of QWebChannel provides a clean, type-safe
communication layer between the two worlds.

---

*Document generated for Qt 6.x — API details may vary slightly for Qt 5.x.*