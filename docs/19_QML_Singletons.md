# 19. QML Singletons

- **What & Why** — when to reach for a singleton versus a regular instantiated type
- **Architecture diagram** — shows the engine, QML files, and C++ layer all at once
- **Method A** — `pragma Singleton` in `.qml`, the required `qmldir` entry, readonly and mutable patterns
- **Method B** — `QML_SINGLETON` macro on a C++ class, the static `create()` factory, `CMakeLists.txt` integration, and how to retrieve the instance back from C++
- **Method C** — legacy `qmlRegisterSingletonType` / `qmlRegisterSingletonInstance` for Qt < 5.15
- **Settings pattern** — C++ singleton backed by `QSettings` with load/save/reset
- **Service pattern** — a `NetworkService` singleton with `QNetworkAccessManager`, signals, and `Connections` on the QML side
- **Full combined example** — compact but complete `AppConfig` class
- **Pitfalls** — missing `qmldir`, manual instantiation, null factory, ownership, and premature access
- **Summary table** — quick-reference for which approach fits which use case


> **Topic:** `pragma Singleton` in `.qml` files, `QML_SINGLETON` on C++ types, and patterns for
> app-wide settings / service objects.

---

## Table of Contents

1. [What is a QML Singleton?](#1-what-is-a-qml-singleton)
2. [Architecture Overview](#2-architecture-overview)
3. [Method A — Pure QML Singletons (`pragma Singleton`)](#3-method-a--pure-qml-singletons-pragma-singleton)
4. [Method B — C++ Singletons with `QML_SINGLETON`](#4-method-b--c-singletons-with-qml_singleton)
5. [Method C — Manual Registration (Qt < 5.15 / Legacy)](#5-method-c--manual-registration-qt--515--legacy)
6. [App-Wide Settings Pattern](#6-app-wide-settings-pattern)
7. [App-Wide Service Object Pattern](#7-app-wide-service-object-pattern)
8. [Combining C++ Singleton with QSettings](#8-combining-c-singleton-with-qsettings)
9. [Common Pitfalls](#9-common-pitfalls)
10. [Summary](#10-summary)

---

## 1. What is a QML Singleton?

A **QML Singleton** is a type that is instantiated exactly once for the lifetime of the QML engine.
Every QML file that imports it receives a reference to the **same object** — there is no way to
create a second instance from QML.

Singletons are the idiomatic Qt/QML solution for:

- App-wide **configuration / settings** (theme colours, font sizes, locale)
- Shared **service objects** (network manager, database handle, authentication state)
- **Global constants** (enumerations, magic strings, version numbers)
- Cross-component **communication hubs** (event buses)

There are two primary approaches:

| Approach | Where defined | Mutable state | Suitable for |
|---|---|---|---|
| `pragma Singleton` | `.qml` file | Yes (QML properties) | Pure-QML settings / constants |
| `QML_SINGLETON` macro | C++ class | Yes (Q_PROPERTY) | Business logic, native APIs |

---

## 2. Architecture Overview

```
  ┌─────────────────────────────────────────────────────────┐
  │                     QML Engine                          │
  │                                                         │
  │   ┌──────────────┐      ┌──────────────────────────┐    │
  │   │  Screen.qml  │      │    Settings.qml          │    │
  │   │              │─────▶│  (pragma Singleton)      │    │
  │   │  MainMenu.qml│      │  property color accent   │    │
  │   │              │─────▶│  property int fontSize   │    │
  │   │  Dialog.qml  │      └──────────────────────────┘    │
  │   │              │─────▶  same instance every time      │
  │   └──────────────┘                                      │
  │                                                         │
  │   ┌──────────────┐      ┌──────────────────────────┐    │
  │   │  Page.qml    │      │  AppController (C++)     │    │
  │   │              │─────▶│  QML_SINGLETON           │    │
  │   │  Header.qml  │      │  Q_PROPERTY userName     │    │
  │   │              │─────▶│  Q_INVOKABLE void login()│    │
  │   └──────────────┘      └──────────────────────────┘    │
  │                                    ▲                    │
  └────────────────────────────────────│────────────────────┘
                                       │ registered once
                                 ┌─────┴──────┐
                                 │  main.cpp  │
                                 └────────────┘
```

---

## 3. Method A — Pure QML Singletons (`pragma Singleton`)

### 3.1 Declaring the singleton

Create a new `.qml` file. The **first line** must be `pragma Singleton`, followed by an `import`
and a single root `QtObject` (or any QML type).

```qml
// AppTheme.qml
pragma Singleton

import QtQuick 2.15

QtObject {
    readonly property color primary:    "#2196F3"
    readonly property color secondary:  "#FF5722"
    readonly property color background: "#FAFAFA"
    readonly property color surface:    "#FFFFFF"
    readonly property color onPrimary:  "#FFFFFF"

    readonly property int fontSizeSmall:  11
    readonly property int fontSizeNormal: 14
    readonly property int fontSizeLarge:  20
    readonly property int fontSizeHuge:   28

    readonly property int radiusSmall:  4
    readonly property int radiusNormal: 8
    readonly property int radiusLarge:  16
}
```

### 3.2 Registering in `qmldir`

Every QML singleton **must** be listed in the module's `qmldir` file with the `singleton` keyword:

```
# qmldir  (place next to AppTheme.qml, or in the module folder)
module MyApp

singleton AppTheme 1.0 AppTheme.qml
```

```
  File system layout
  ──────────────────
  src/
  └── qml/
      ├── qmldir          ← declares the module
      ├── AppTheme.qml    ← pragma Singleton
      ├── MainWindow.qml
      └── ...
```

### 3.3 Consuming the singleton

```qml
// MainWindow.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import MyApp 1.0          // imports the module that owns AppTheme

ApplicationWindow {
    width:  800
    height: 600
    color:  AppTheme.background   // direct access — no id needed

    Text {
        text:  "Hello"
        color: AppTheme.primary
        font.pixelSize: AppTheme.fontSizeLarge
    }

    Rectangle {
        color:  AppTheme.surface
        radius: AppTheme.radiusNormal
        width:  200; height: 60

        Text {
            text:  "Button"
            color: AppTheme.onPrimary
        }
    }
}
```

### 3.4 Mutable QML singleton (writable properties)

`pragma Singleton` objects can hold writable properties, making them suitable as a simple
global state store:

```qml
// AppState.qml
pragma Singleton

import QtQuick 2.15

QtObject {
    property bool  isLoggedIn: false
    property string userName:  ""
    property int   unreadCount: 0

    function logout() {
        isLoggedIn  = false
        userName    = ""
        unreadCount = 0
    }
}
```

```qml
// LoginForm.qml
import MyApp 1.0

Item {
    Button {
        text: "Login"
        onClicked: {
            AppState.isLoggedIn  = true
            AppState.userName    = usernameField.text
        }
    }
}
```

```qml
// Header.qml
import MyApp 1.0

Text {
    // Automatically updates when AppState.userName changes
    text: AppState.isLoggedIn
          ? "Welcome, " + AppState.userName
          : "Please log in"
}
```

---

## 4. Method B — C++ Singletons with `QML_SINGLETON`

`QML_SINGLETON` (introduced in Qt 5.15 / Qt 6) is the modern macro-based registration.
It works together with `QML_ELEMENT` or `QML_NAMED_ELEMENT`.

### 4.1 Minimal C++ singleton header

```cpp
// appsettings.h
#pragma once

#include <QObject>
#include <QColor>
#include <QtQml/qqmlregistration.h>   // QML_ELEMENT, QML_SINGLETON

class AppSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT                        // expose type to QML
    QML_SINGLETON                      // make it a singleton

    // Theme properties
    Q_PROPERTY(QColor  primaryColor   READ primaryColor   NOTIFY primaryColorChanged)
    Q_PROPERTY(QColor  backgroundColor READ backgroundColor NOTIFY backgroundColorChanged)
    Q_PROPERTY(int     fontSize       READ fontSize       NOTIFY fontSizeChanged)

    // Runtime state
    Q_PROPERTY(QString language       READ language       WRITE setLanguage NOTIFY languageChanged)
    Q_PROPERTY(bool    darkMode       READ darkMode       WRITE setDarkMode NOTIFY darkModeChanged)

public:
    // Qt 6 style: engine calls this static factory
    static AppSettings *create(QQmlEngine *engine, QJSEngine *scriptEngine);

    // Accessors
    QColor  primaryColor()    const { return m_primaryColor; }
    QColor  backgroundColor() const { return m_backgroundColor; }
    int     fontSize()        const { return m_fontSize; }
    QString language()        const { return m_language; }
    bool    darkMode()        const { return m_darkMode; }

public slots:
    void setLanguage(const QString &lang);
    void setDarkMode(bool dark);

signals:
    void primaryColorChanged();
    void backgroundColorChanged();
    void fontSizeChanged();
    void languageChanged();
    void darkModeChanged();

private:
    explicit AppSettings(QObject *parent = nullptr);

    QColor  m_primaryColor    { "#2196F3" };
    QColor  m_backgroundColor { "#FAFAFA" };
    int     m_fontSize        { 14 };
    QString m_language        { "en" };
    bool    m_darkMode        { false };
};
```

### 4.2 C++ singleton implementation

```cpp
// appsettings.cpp
#include "appsettings.h"
#include <QDebug>

// The static factory — called once by the QML engine
AppSettings *AppSettings::create(QQmlEngine *engine, QJSEngine *scriptEngine)
{
    Q_UNUSED(engine)
    Q_UNUSED(scriptEngine)

    // Ownership is transferred to the QML engine
    return new AppSettings();
}

AppSettings::AppSettings(QObject *parent)
    : QObject(parent)
{
    qDebug() << "AppSettings singleton created";
}

void AppSettings::setLanguage(const QString &lang)
{
    if (m_language == lang) return;
    m_language = lang;
    emit languageChanged();
}

void AppSettings::setDarkMode(bool dark)
{
    if (m_darkMode == dark) return;
    m_darkMode = dark;

    // Update derived colours
    m_backgroundColor = dark ? QColor("#121212") : QColor("#FAFAFA");
    m_primaryColor    = dark ? QColor("#BB86FC") : QColor("#2196F3");

    emit darkModeChanged();
    emit backgroundColorChanged();
    emit primaryColorChanged();
}
```

### 4.3 Registering via `CMakeLists.txt`

With Qt 6 and `qt_add_qml_module`, the `QML_ELEMENT` + `QML_SINGLETON` macros do the work
automatically:

```cmake
# CMakeLists.txt (Qt 6)
qt_add_qml_module(myapp
    URI MyApp
    VERSION 1.0
    QML_FILES
        MainWindow.qml
        LoginPage.qml
    SOURCES
        appsettings.h
        appsettings.cpp
        appcontroller.h
        appcontroller.cpp
)
```

### 4.4 Using the C++ singleton in QML

```qml
// MainWindow.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import MyApp 1.0

ApplicationWindow {
    // AppSettings is available as a singleton type — access via type name
    width:  800
    height: 600
    color:  AppSettings.backgroundColor

    Column {
        spacing: 16
        padding: 24

        Text {
            text:           "Current Language: " + AppSettings.language
            color:          AppSettings.primaryColor
            font.pixelSize: AppSettings.fontSize
        }

        Switch {
            text:    "Dark Mode"
            checked: AppSettings.darkMode
            // Writing to a WRITE-enabled Q_PROPERTY works directly
            onToggled: AppSettings.darkMode = checked
        }

        ComboBox {
            model: ["en", "de", "fr", "ja"]
            onActivated: AppSettings.setLanguage(currentText)
        }
    }
}
```

### 4.5 Accessing the C++ singleton from other C++ code

```cpp
// somecontroller.cpp
#include "appsettings.h"
#include <QQmlEngine>

void SomeController::doSomething(QQmlEngine *engine)
{
    // Retrieve the singleton instance the engine already holds
    AppSettings *settings = engine->singletonInstance<AppSettings *>(
        qmlTypeId<AppSettings>()
    );

    if (settings) {
        qDebug() << "Language:" << settings->language();
        settings->setDarkMode(true);
    }
}
```

---

## 5. Method C — Manual Registration (Qt < 5.15 / Legacy)

Before `QML_SINGLETON` existed, singletons were registered with `qmlRegisterSingletonType`.

### 5.1 C++ class (no macros needed)

```cpp
// legacysettings.h
#pragma once
#include <QObject>

class LegacySettings : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY themeChanged)

public:
    explicit LegacySettings(QObject *parent = nullptr);

    QString theme() const { return m_theme; }
    void setTheme(const QString &t);

signals:
    void themeChanged();

private:
    QString m_theme { "light" };
};
```

### 5.2 Registration in `main.cpp`

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QtQml>
#include "legacysettings.h"

// Factory function — must return a heap-allocated QObject*
static QObject *legacySettingsProvider(QQmlEngine *engine, QJSEngine *scriptEngine)
{
    Q_UNUSED(engine)
    Q_UNUSED(scriptEngine)
    return new LegacySettings();
}

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Register before the engine loads any QML
    qmlRegisterSingletonType<LegacySettings>(
        "MyApp",            // URI
        1, 0,               // major, minor version
        "LegacySettings",   // QML type name
        legacySettingsProvider
    );

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

### 5.3 Registering a pre-existing C++ instance

If you already have the instance and want to hand it to QML:

```cpp
// main.cpp  (alternative: existing instance)
LegacySettings *mySettings = new LegacySettings(&app); // owned by app

qmlRegisterSingletonInstance("MyApp", 1, 0, "LegacySettings", mySettings);
// Qt 5.14+: qmlRegisterSingletonInstance is the preferred API
```

---

## 6. App-Wide Settings Pattern

A common production pattern combines a QML singleton with `QSettings` for persistence.

```
  ┌────────────────────────────────────────────────┐
  │             AppSettings (C++ Singleton)        │
  │                                                │
  │  ┌──────────────┐       ┌──────────────────┐   │
  │  │  Q_PROPERTYs │◀─────▶│   QSettings      │   │
  │  │  (in-memory) │       │ (disk / registry)│   │
  │  └──────────────┘       └──────────────────┘   │
  │         ▲                                      │
  │         │ NOTIFY signals                       │
  │         ▼                                      │
  │  ┌──────────────────────────────────────────┐  │
  │  │           QML Bindings                   │  │
  │  │  color: AppSettings.accentColor          │  │
  │  └──────────────────────────────────────────┘  │
  └────────────────────────────────────────────────┘
```

```cpp
// persistentsettings.h
#pragma once
#include <QObject>
#include <QColor>
#include <QSettings>
#include <QtQml/qqmlregistration.h>

class PersistentSettings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QColor  accentColor READ accentColor  WRITE setAccentColor
               NOTIFY accentColorChanged)
    Q_PROPERTY(bool    darkMode    READ darkMode      WRITE setDarkMode
               NOTIFY darkModeChanged)
    Q_PROPERTY(int     fontSize    READ fontSize      WRITE setFontSize
               NOTIFY fontSizeChanged)

public:
    static PersistentSettings *create(QQmlEngine *, QJSEngine *)
    { return new PersistentSettings(); }

    QColor accentColor() const { return m_accentColor; }
    bool   darkMode()    const { return m_darkMode; }
    int    fontSize()    const { return m_fontSize; }

    void setAccentColor(const QColor &c);
    void setDarkMode(bool dark);
    void setFontSize(int size);

    Q_INVOKABLE void save();    // explicit save
    Q_INVOKABLE void reset();   // restore defaults

signals:
    void accentColorChanged();
    void darkModeChanged();
    void fontSizeChanged();

private:
    explicit PersistentSettings(QObject *parent = nullptr);
    void load();

    QSettings m_store { "MyCompany", "MyApp" };
    QColor    m_accentColor { "#2196F3" };
    bool      m_darkMode    { false };
    int       m_fontSize    { 14 };
};
```

```cpp
// persistentsettings.cpp
#include "persistentsettings.h"

PersistentSettings::PersistentSettings(QObject *parent)
    : QObject(parent)
{
    load();
}

void PersistentSettings::load()
{
    m_accentColor = m_store.value("theme/accentColor", "#2196F3").toString();
    m_darkMode    = m_store.value("theme/darkMode",    false).toBool();
    m_fontSize    = m_store.value("ui/fontSize",       14).toInt();
}

void PersistentSettings::save()
{
    m_store.setValue("theme/accentColor", m_accentColor.name());
    m_store.setValue("theme/darkMode",    m_darkMode);
    m_store.setValue("ui/fontSize",       m_fontSize);
    m_store.sync();
}

void PersistentSettings::reset()
{
    setAccentColor(QColor("#2196F3"));
    setDarkMode(false);
    setFontSize(14);
    save();
}

void PersistentSettings::setAccentColor(const QColor &c)
{
    if (m_accentColor == c) return;
    m_accentColor = c;
    emit accentColorChanged();
}

void PersistentSettings::setDarkMode(bool dark)
{
    if (m_darkMode == dark) return;
    m_darkMode = dark;
    emit darkModeChanged();
}

void PersistentSettings::setFontSize(int size)
{
    if (m_fontSize == size) return;
    m_fontSize = size;
    emit fontSizeChanged();
}
```

```qml
// SettingsPage.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import MyApp 1.0

Page {
    title: "Settings"

    Column {
        spacing: 20
        padding: 24

        // Dark mode toggle — two-way binding via onToggled
        Switch {
            text:     "Dark mode"
            checked:  PersistentSettings.darkMode
            onToggled: PersistentSettings.darkMode = checked
        }

        // Font size slider
        Slider {
            from:    10;  to: 24;  stepSize: 1
            value:   PersistentSettings.fontSize
            onMoved: PersistentSettings.fontSize = value
        }

        // Explicit save
        Button {
            text:      "Save Settings"
            onClicked: PersistentSettings.save()
        }

        Button {
            text:      "Reset Defaults"
            onClicked: PersistentSettings.reset()
        }
    }
}
```

---

## 7. App-Wide Service Object Pattern

Service singletons encapsulate business logic (networking, auth, database).

```
  ┌──────────────────────────────────────────────────────┐
  │                  NetworkService (C++)                │
  │                                                      │
  │  QML_ELEMENT + QML_SINGLETON                         │
  │                                                      │
  │  Properties:                                         │
  │    isOnline: bool          ← QNetworkAccessManager   │
  │    isBusy:   bool          ← pending requests        │
  │    lastError: string       ← most recent error       │
  │                                                      │
  │  Invokables:                                         │
  │    fetchUser(id)           ← GET /api/users/{id}     │
  │    postData(endpoint, obj) ← POST request            │
  │                                                      │
  │  Signals:                                            │
  │    userFetched(obj)                                  │
  │    requestFailed(code, msg)                          │
  └──────────────────────────────────────────────────────┘
```

```cpp
// networkservice.h
#pragma once
#include <QObject>
#include <QNetworkAccessManager>
#include <QJsonObject>
#include <QtQml/qqmlregistration.h>

class NetworkService : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(bool    isOnline  READ isOnline  NOTIFY isOnlineChanged)
    Q_PROPERTY(bool    isBusy    READ isBusy    NOTIFY isBusyChanged)
    Q_PROPERTY(QString lastError READ lastError NOTIFY lastErrorChanged)

public:
    static NetworkService *create(QQmlEngine *, QJSEngine *)
    { return new NetworkService(); }

    bool    isOnline()  const { return m_isOnline; }
    bool    isBusy()    const { return m_isBusy; }
    QString lastError() const { return m_lastError; }

    Q_INVOKABLE void fetchUser(int userId);
    Q_INVOKABLE void postData(const QString &endpoint, const QJsonObject &payload);

signals:
    void isOnlineChanged();
    void isBusyChanged();
    void lastErrorChanged();
    void userFetched(const QJsonObject &user);
    void requestFailed(int statusCode, const QString &message);

private:
    explicit NetworkService(QObject *parent = nullptr);
    void setBusy(bool busy);
    void setError(const QString &error);

    QNetworkAccessManager m_nam;
    bool    m_isOnline  { true };
    bool    m_isBusy    { false };
    QString m_lastError;
};
```

```cpp
// networkservice.cpp
#include "networkservice.h"
#include <QNetworkRequest>
#include <QNetworkReply>
#include <QJsonDocument>
#include <QUrl>

NetworkService::NetworkService(QObject *parent)
    : QObject(parent)
{
    // Monitor connectivity changes
    connect(&m_nam, &QNetworkAccessManager::onlineStateChanged,
            this, [this](bool online) {
        if (m_isOnline != online) {
            m_isOnline = online;
            emit isOnlineChanged();
        }
    });
}

void NetworkService::fetchUser(int userId)
{
    setBusy(true);
    QNetworkRequest req(QUrl(QString("https://api.example.com/users/%1").arg(userId)));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");

    QNetworkReply *reply = m_nam.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        setBusy(false);
        reply->deleteLater();

        if (reply->error() != QNetworkReply::NoError) {
            setError(reply->errorString());
            emit requestFailed(reply->attribute(
                QNetworkRequest::HttpStatusCodeAttribute).toInt(),
                reply->errorString());
            return;
        }

        QJsonObject user = QJsonDocument::fromJson(reply->readAll()).object();
        emit userFetched(user);
    });
}

void NetworkService::setBusy(bool busy)
{
    if (m_isBusy == busy) return;
    m_isBusy = busy;
    emit isBusyChanged();
}

void NetworkService::setError(const QString &error)
{
    m_lastError = error;
    emit lastErrorChanged();
}
```

```qml
// UserProfile.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import MyApp 1.0

Item {
    property int userId: 42

    Component.onCompleted: NetworkService.fetchUser(userId)

    // React to results via Connections
    Connections {
        target: NetworkService
        function onUserFetched(user) {
            nameLabel.text  = user.name
            emailLabel.text = user.email
        }
        function onRequestFailed(code, msg) {
            errorLabel.text = "Error " + code + ": " + msg
        }
    }

    // Show spinner when service is busy
    BusyIndicator {
        visible: NetworkService.isBusy
        anchors.centerIn: parent
    }

    Column {
        visible: !NetworkService.isBusy
        Label { id: nameLabel  }
        Label { id: emailLabel }
        Label { id: errorLabel; color: "red" }
    }
}
```

---

## 8. Combining C++ Singleton with QSettings

Here is a complete, production-style pattern integrating C++ singleton with persistence, accessed
from QML:

```
  main.cpp                         QML Engine
  ──────────                       ──────────
  qt_add_qml_module ──────────────▶ AppConfig type registered
        │
        ▼
  AppConfig::create()              AppConfig (single instance)
        │                               │
        ├── load() ──▶ QSettings        ├── Q_PROPERTY theme
        │              (on disk)        ├── Q_PROPERTY locale
        │                               └── Q_INVOKABLE save()
        └── emits signals                      │
                    ▲                           ▼
                    └──── QML bindings react ──── disk
```

```cpp
// appconfig.h  (condensed full example)
#pragma once
#include <QObject>
#include <QSettings>
#include <QtQml/qqmlregistration.h>

class AppConfig : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString theme  READ theme  WRITE setTheme  NOTIFY themeChanged)
    Q_PROPERTY(QString locale READ locale WRITE setLocale NOTIFY localeChanged)
    Q_PROPERTY(int     zoom   READ zoom   WRITE setZoom   NOTIFY zoomChanged)

public:
    static AppConfig *create(QQmlEngine *, QJSEngine *)
    { return new AppConfig(); }

    QString theme()  const { return m_theme; }
    QString locale() const { return m_locale; }
    int     zoom()   const { return m_zoom; }

    void setTheme (const QString &v) { if(m_theme  != v){ m_theme  = v; emit themeChanged();  persist(); } }
    void setLocale(const QString &v) { if(m_locale != v){ m_locale = v; emit localeChanged(); persist(); } }
    void setZoom  (int v)            { if(m_zoom   != v){ m_zoom   = v; emit zoomChanged();   persist(); } }

    Q_INVOKABLE void save()  { persist(); }
    Q_INVOKABLE void reset() { m_theme="light"; m_locale="en"; m_zoom=100;
                               emit themeChanged(); emit localeChanged(); emit zoomChanged();
                               persist(); }
signals:
    void themeChanged();
    void localeChanged();
    void zoomChanged();

private:
    explicit AppConfig(QObject *p = nullptr) : QObject(p) {
        QSettings s("MyOrg","MyApp");
        m_theme  = s.value("theme",  "light").toString();
        m_locale = s.value("locale", "en"   ).toString();
        m_zoom   = s.value("zoom",   100    ).toInt();
    }
    void persist() {
        QSettings s("MyOrg","MyApp");
        s.setValue("theme",  m_theme);
        s.setValue("locale", m_locale);
        s.setValue("zoom",   m_zoom);
    }
    QString m_theme  { "light" };
    QString m_locale { "en" };
    int     m_zoom   { 100 };
};
```

---

## 9. Common Pitfalls

### 9.1 Missing `qmldir` entry

```
  Without qmldir entry:              With qmldir entry:
  ─────────────────────              ─────────────────
  import MyApp 1.0                   import MyApp 1.0
  AppTheme.background  ← ERROR       AppTheme.background  ← OK
  (treated as regular type,          (engine knows it's
   new instance created)              a singleton)
```

**Fix:** always list singleton types with the `singleton` keyword in `qmldir`.

### 9.2 Creating the singleton manually in QML

```qml
// WRONG — defeats the singleton pattern
AppTheme { id: theme }  // creates a SECOND instance

// CORRECT — access via type name, no instantiation
color: AppTheme.primary
```

### 9.3 Returning `nullptr` from the factory

```cpp
// WRONG
static AppSettings *create(QQmlEngine *, QJSEngine *)
{
    return nullptr;  // crashes or produces silent errors
}

// CORRECT
static AppSettings *create(QQmlEngine *, QJSEngine *)
{
    return new AppSettings();  // must always return valid pointer
}
```

### 9.4 Ownership confusion

```cpp
// WRONG: taking ownership yourself while engine also owns it
AppSettings *s = new AppSettings(this);  // parent set → app takes ownership
return s;                                // engine also tries to delete → double-free

// CORRECT: no parent, engine owns it
return new AppSettings();                // nullptr parent — engine is the owner
```

### 9.5 Accessing singleton too early in C++

```cpp
// WRONG: engine not yet initialised
AppSettings *s = engine.singletonInstance<AppSettings*>(qmlTypeId<AppSettings>());
// s is nullptr — singleton not yet created

// CORRECT: access after engine has loaded QML
engine.load(QUrl("qrc:/main.qml"));
AppSettings *s = engine.singletonInstance<AppSettings*>(qmlTypeId<AppSettings>());
```

---

## 10. Summary

```
  ┌──────────────────────────────────────────────────────────────────────┐
  │                     QML Singletons — Quick Reference                 │
  ├────────────────────┬─────────────────────────────────────────────────┤
  │ Use Case           │ Recommended Approach                            │
  ├────────────────────┼─────────────────────────────────────────────────┤
  │ Theme / colours    │ pragma Singleton  .qml  (pure QML)              │
  │ Global constants   │ pragma Singleton  .qml  (pure QML)              │
  │ UI-only state      │ pragma Singleton  .qml  (writable properties)   │
  │ App settings+disk  │ QML_SINGLETON C++ class + QSettings             │
  │ Network / DB       │ QML_SINGLETON C++ service class                 │
  │ Auth / session     │ QML_SINGLETON C++ class                         │
  │ Legacy (Qt < 5.14) │ qmlRegisterSingletonType() in main.cpp          │
  └────────────────────┴─────────────────────────────────────────────────┘

  Key rules
  ─────────
  1. pragma Singleton MUST be the first line of a .qml file.
  2. Every QML singleton file MUST have a "singleton" entry in qmldir.
  3. Never instantiate a singleton with { } in QML — access by type name only.
  4. C++ factory (create()) MUST return a valid non-null pointer.
  5. C++ singleton must have no parent (QML engine owns the lifetime).
  6. Register types BEFORE loading any QML (before engine.load()).
  7. To read a C++ singleton from C++, use engine.singletonInstance<T>()
     AFTER QML has been loaded.
```

QML Singletons are the primary Qt mechanism for shared, reactive, app-wide state. Pure-QML
singletons (`pragma Singleton`) are ideal for constants and lightweight theme objects, while
C++ singletons (`QML_SINGLETON`) are the right choice for anything that needs persistence,
platform APIs, or complex business logic. Both approaches integrate seamlessly with QML's
property binding system, so any change to a singleton property automatically propagates to
every bound component in the UI.