# 42. StackView, SwipeView & Navigation in Qt/QML

1. **Overview** — decision table comparing StackView vs SwipeView with an ASCII layout diagram.
2. **StackView** — minimal QML push/pop example, a full `NavigationController` C++ class, all three operations (push/pop/replace) illustrated with ASCII stack diagrams, and custom fade+scale `Transition` blocks.
3. **SwipeView** — basic setup, the canonical SwipeView + TabBar two-way binding pattern with lazy `Loader` trick, and a `PageModel : QAbstractListModel` C++ class to drive pages from data.
4. **Router Pattern** — motivation diagram, a `pragma Singleton` QML router with history stack, and a full production-grade C++ `Router` class with named routes, deep-link URL parsing (`navigateToUrl`), and `QML_SINGLETON` registration.
5. **Combining both** — the nested navigation pattern (SwipeView tabs each owning their own StackView) with a shared header back-button.
6. **Summary** — ASCII decision tree, quick-reference table, and key takeaways.

> **Topic:** Push/pop patterns with StackView, transition customisation, SwipeView for
> tab-based apps, and building a router pattern in QML.

---

## Table of Contents

1. [Overview](#overview)
2. [StackView – Push/Pop Navigation](#1-stackview--pushpop-navigation)
   - 2.1 Basic Concepts
   - 2.2 C++ Integration
   - 2.3 Push / Pop / Replace
   - 2.4 Custom Transitions
3. [SwipeView – Tab-Based Navigation](#2-swipeview--tab-based-navigation)
   - 3.1 Basic Concepts
   - 3.2 Combining SwipeView with TabBar
   - 3.3 C++ Model for SwipeView
4. [Router Pattern in QML](#3-router-pattern-in-qml)
   - 4.1 Why a Router?
   - 4.2 Implementing a QML Router
   - 4.3 C++ Router Backend
5. [Combining StackView and SwipeView](#4-combining-stackview-and-swipeview)
6. [Best Practices & Common Pitfalls](#5-best-practices--common-pitfalls)
7. [Summary](#6-summary)

---

## Overview

Qt Quick Controls 2 ships two primary navigation containers:

```
+--------------------------------------------------+
|  Navigation Containers                           |
|                                                  |
|  StackView          SwipeView                    |
|  +---------+        +---+---+---+                |
|  | Page C  |        | A | B | C |  <-- swipe     |
|  | Page B  |  pop   +---+---+---+                |
|  | Page A  |  --->  Horizontal tabs              |
|  +---------+                                     |
|  Push/Pop stack    Tab-based flat nav            |
+--------------------------------------------------+
```

| Feature          | StackView                    | SwipeView                   |
|------------------|------------------------------|-----------------------------|
| Navigation style | Hierarchical (deep)          | Flat (parallel pages)       |
| Gesture          | Back button / programmatic   | Swipe left/right            |
| History          | Yes (stack of pages)         | No (index-based)            |
| Typical use      | Settings drilldown, wizards  | Home / Feed / Profile tabs  |

Both controls live in `QtQuick.Controls` and work on all Qt-supported platforms (Desktop, Android, iOS, Embedded).

---

## 1. StackView – Push/Pop Navigation

### 1.1 Basic Concepts

```
  STACK (top of stack displayed)
  +-----------------------------+
  |  [3] DetailsPage.qml   <-- | currentItem (visible)
  |  [2] ListPage.qml          |
  |  [1] HomePage.qml      --> | initialItem (bottom)
  +-----------------------------+

  push()  → adds page on top
  pop()   → removes top page
  replace() → swaps top page (no back entry)
```

A `StackView` is anchored to fill its parent. Navigation is done by calling
`push()`, `pop()`, and `replace()` from QML or C++.

**Minimal QML Example:**

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    id: root
    width: 480
    height: 640
    visible: true
    title: "StackView Demo"

    StackView {
        id: stack
        anchors.fill: parent
        initialItem: homePage   // first page on the stack
    }

    Component {
        id: homePage
        HomePage {}             // delegates to a separate QML file
    }
}
```

```qml
// HomePage.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Page {
    title: "Home"
    header: ToolBar {
        Label { text: "Home"; anchors.centerIn: parent }
    }

    Column {
        anchors.centerIn: parent
        spacing: 16

        Button {
            text: "Go to Details"
            onClicked: StackView.view.push("DetailsPage.qml",
                           { itemId: 42 })    // pass properties
        }
    }
}
```

```qml
// DetailsPage.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

Page {
    property int itemId: 0
    title: "Details #" + itemId

    header: ToolBar {
        ToolButton {
            text: "< Back"
            onClicked: StackView.view.pop()
        }
        Label {
            text: "Details"
            anchors.centerIn: parent
        }
    }

    Label {
        anchors.centerIn: parent
        text: "Showing item " + itemId
    }
}
```

---

### 1.2 C++ Integration

Register a C++ class as a data provider and navigate from C++.

```cpp
// navigationcontroller.h
#pragma once
#include <QObject>
#include <QQuickItem>
#include <QQmlEngine>

class NavigationController : public QObject
{
    Q_OBJECT
    QML_ELEMENT                           // Qt 6: makes class available in QML
    Q_PROPERTY(QQuickItem* stackView
               READ stackView
               WRITE setStackView
               NOTIFY stackViewChanged)

public:
    explicit NavigationController(QObject *parent = nullptr);

    QQuickItem* stackView() const;
    void setStackView(QQuickItem *view);

public slots:
    // Called from C++ to push a named route
    void pushPage(const QString &qmlFile,
                  const QVariantMap &properties = {});
    void popPage();
    void replacePage(const QString &qmlFile,
                     const QVariantMap &properties = {});

signals:
    void stackViewChanged();

private:
    QQuickItem *m_stackView = nullptr;
};
```

```cpp
// navigationcontroller.cpp
#include "navigationcontroller.h"
#include <QQmlComponent>
#include <QQmlContext>
#include <QQmlEngine>
#include <QMetaObject>

NavigationController::NavigationController(QObject *parent)
    : QObject(parent) {}

QQuickItem* NavigationController::stackView() const {
    return m_stackView;
}

void NavigationController::setStackView(QQuickItem *view) {
    if (m_stackView == view) return;
    m_stackView = view;
    emit stackViewChanged();
}

void NavigationController::pushPage(const QString &qmlFile,
                                    const QVariantMap &properties)
{
    if (!m_stackView) return;

    // Invoke StackView::push() via QML meta-system
    QMetaObject::invokeMethod(
        m_stackView, "push",
        Q_ARG(QVariant, QVariant(qmlFile)),
        Q_ARG(QVariant, QVariant(properties))
    );
}

void NavigationController::popPage() {
    if (!m_stackView) return;
    QMetaObject::invokeMethod(m_stackView, "pop");
}

void NavigationController::replacePage(const QString &qmlFile,
                                       const QVariantMap &properties)
{
    if (!m_stackView) return;
    QMetaObject::invokeMethod(
        m_stackView, "replace",
        Q_ARG(QVariant, QVariant(qmlFile)),
        Q_ARG(QVariant, QVariant(properties))
    );
}
```

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "navigationcontroller.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    NavigationController navCtrl;
    engine.rootContext()->setContextProperty("navCtrl", &navCtrl);

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

```qml
// main.qml (with C++ controller)
StackView {
    id: stack
    anchors.fill: parent
    initialItem: "HomePage.qml"

    // Wire the C++ controller to this StackView instance
    Component.onCompleted: navCtrl.stackView = stack
}

// Now from anywhere in C++:
// navCtrl.pushPage("DetailsPage.qml", {{"itemId", 99}});
```

---

### 1.3 Push / Pop / Replace

```
  push()         replace()        pop()
  +--------+     +--------+       +--------+
  | Page C |     | Page X | <--   | Page B |
  | Page B |     | Page B |       | Page A |
  | Page A |     | Page A |       +--------+
  +--------+     +--------+       (C removed)
  (C added)      (C -> X, no
                  back entry)
```

**C++ helper for all three operations:**

```cpp
// Calling push with properties map (Qt 6 style)
void NavigationController::pushPage(const QString &qmlFile,
                                    const QVariantMap &properties)
{
    if (!m_stackView) return;
    auto *engine = qmlEngine(m_stackView);
    if (!engine) return;

    QQmlComponent component(engine, QUrl(qmlFile));
    if (component.status() != QQmlComponent::Ready) {
        qWarning() << "Component error:" << component.errorString();
        return;
    }

    // Create object with initial properties
    QObject *obj = component.createWithInitialProperties(
                       properties,
                       qmlContext(m_stackView));

    QMetaObject::invokeMethod(m_stackView, "push",
        Q_ARG(QVariant, QVariant::fromValue(obj)));
}
```

---

### 1.4 Custom Transitions

StackView uses `pushEnter`, `pushExit`, `popEnter`, `popExit`, and `replaceEnter`/`replaceExit` transition properties.

```
  Default slide transition (push):
  Before:              During:              After:
  +--------+          +--------+---+       +--------+
  | Page A |          | Page A | B |       | Page B |
  |        |    -->   |        |-->|  -->  |        |
  +--------+          +--------+---+       +--------+
  Page A stationary   B slides in from right
```

```qml
// Custom fade + scale transition
StackView {
    id: stack
    anchors.fill: parent

    // New page fades+scales in
    pushEnter: Transition {
        NumberAnimation {
            property: "opacity"
            from: 0; to: 1
            duration: 350
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            property: "scale"
            from: 0.85; to: 1.0
            duration: 350
            easing.type: Easing.OutCubic
        }
    }

    // Old page fades+scales out
    pushExit: Transition {
        NumberAnimation {
            property: "opacity"
            from: 1; to: 0
            duration: 350
            easing.type: Easing.OutCubic
        }
        NumberAnimation {
            property: "scale"
            from: 1.0; to: 1.1
            duration: 350
            easing.type: Easing.OutCubic
        }
    }

    // Pop: reverse of push
    popEnter: Transition {
        NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 300 }
        NumberAnimation { property: "scale";   from: 1.1; to: 1.0; duration: 300 }
    }
    popExit: Transition {
        NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 300 }
        NumberAnimation { property: "scale";   from: 1.0; to: 0.85; duration: 300 }
    }
}
```

**C++ helper to change transitions at runtime:**

```cpp
// transitionmanager.h
#pragma once
#include <QObject>
#include <QQuickItem>

class TransitionManager : public QObject
{
    Q_OBJECT
public:
    enum TransitionStyle { Slide, Fade, Zoom, None };
    Q_ENUM(TransitionStyle)

    explicit TransitionManager(QObject *parent = nullptr);

public slots:
    // Apply a named transition style to the StackView
    void applyStyle(QQuickItem *stackView, TransitionStyle style);

private:
    // Build a QML transition string and set it via QQmlProperty
    void setTransitionProperty(QQuickItem *view,
                               const QString &propName,
                               const QString &qmlSnippet);
};
```

---

## 2. SwipeView – Tab-Based Navigation

### 2.1 Basic Concepts

```
  SwipeView layout (3 pages, index=1 active):

  +-------------------------------------+
  |  [HomePage] [FeedPage] [ProfilePage]|
  |             ^^^^^^^^^^^             |
  |             visible page            |
  +-------------------------------------+
  <  swipe left/right  >

  currentIndex: 0         1          2
               Home      Feed     Profile
```

`SwipeView` is a flat container. All pages are created lazily (or eagerly via
`Loader`) and switching between them does **not** push to a history stack.

```qml
// SwipeView basic example
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    width: 480; height: 640
    visible: true

    SwipeView {
        id: swipe
        anchors.fill: parent
        currentIndex: tabBar.currentIndex  // sync with TabBar

        // Pages as inline Components or external QML files
        Item {
            Label {
                anchors.centerIn: parent
                text: "Home Page"
                font.pixelSize: 24
            }
        }

        Item {
            Label {
                anchors.centerIn: parent
                text: "Feed Page"
                font.pixelSize: 24
            }
        }

        Item {
            Label {
                anchors.centerIn: parent
                text: "Profile Page"
                font.pixelSize: 24
            }
        }
    }

    footer: TabBar {
        id: tabBar
        currentIndex: swipe.currentIndex   // two-way binding

        TabButton { text: "Home"    }
        TabButton { text: "Feed"    }
        TabButton { text: "Profile" }
    }
}
```

---

### 2.2 Combining SwipeView with TabBar

```
  Full layout with header, SwipeView, and footer TabBar:

  +-----------------------------+
  | [Header / ToolBar]          |   <- ApplicationWindow header
  +-----------------------------+
  |                             |
  |        SwipeView            |   <- fills remaining space
  |     (current page here)     |
  |                             |
  +-----------------------------+
  | [Home] [Feed] [Profile]     |   <- TabBar footer
  +-----------------------------+
```

```qml
ApplicationWindow {
    width: 480; height: 640
    visible: true
    title: "Tab App"

    header: ToolBar {
        Label {
            text: ["Home", "Feed", "Profile"][tabBar.currentIndex]
            font.pixelSize: 18
            font.bold: true
            anchors.centerIn: parent
        }
    }

    SwipeView {
        id: swipe
        anchors.fill: parent
        currentIndex: tabBar.currentIndex

        Loader { source: "HomePage.qml";    active: SwipeView.isCurrentItem
                                         || SwipeView.isPreviousItem
                                         || SwipeView.isNextItem }
        Loader { source: "FeedPage.qml";    active: SwipeView.isCurrentItem
                                         || SwipeView.isPreviousItem
                                         || SwipeView.isNextItem }
        Loader { source: "ProfilePage.qml"; active: SwipeView.isCurrentItem
                                         || SwipeView.isPreviousItem
                                         || SwipeView.isNextItem }
    }

    footer: TabBar {
        id: tabBar
        currentIndex: swipe.currentIndex

        TabButton {
            text: "Home"
            // Optional icon:
            // icon.source: "qrc:/icons/home.svg"
        }
        TabButton { text: "Feed"    }
        TabButton { text: "Profile" }
    }
}
```

> **Tip:** Using `SwipeView.isCurrentItem || isPreviousItem || isNextItem` pre-loads
> only adjacent pages, balancing performance and swipe fluidity.

---

### 2.3 C++ Model for SwipeView

Drive SwipeView pages from a C++ list model.

```cpp
// pagemodel.h
#pragma once
#include <QAbstractListModel>

struct PageInfo {
    QString title;
    QString source;   // QML file path
    QString icon;     // icon path
};

class PageModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Roles {
        TitleRole = Qt::UserRole + 1,
        SourceRole,
        IconRole
    };

    explicit PageModel(QObject *parent = nullptr);

    int rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void addPage(const QString &title,
                             const QString &source,
                             const QString &icon = {});

private:
    QList<PageInfo> m_pages;
};
```

```cpp
// pagemodel.cpp
#include "pagemodel.h"

PageModel::PageModel(QObject *parent) : QAbstractListModel(parent)
{
    // Populate default pages
    m_pages = {
        { "Home",    "qrc:/HomePage.qml",    "qrc:/icons/home.svg"    },
        { "Feed",    "qrc:/FeedPage.qml",    "qrc:/icons/feed.svg"    },
        { "Profile", "qrc:/ProfilePage.qml", "qrc:/icons/profile.svg" },
    };
}

int PageModel::rowCount(const QModelIndex &parent) const {
    if (parent.isValid()) return 0;
    return m_pages.size();
}

QVariant PageModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_pages.size())
        return {};
    const auto &p = m_pages.at(index.row());
    switch (role) {
        case TitleRole:  return p.title;
        case SourceRole: return p.source;
        case IconRole:   return p.icon;
    }
    return {};
}

QHash<int, QByteArray> PageModel::roleNames() const {
    return {
        { TitleRole,  "pageTitle"  },
        { SourceRole, "pageSource" },
        { IconRole,   "pageIcon"   }
    };
}

void PageModel::addPage(const QString &title,
                        const QString &source,
                        const QString &icon)
{
    beginInsertRows({}, m_pages.size(), m_pages.size());
    m_pages.append({ title, source, icon });
    endInsertRows();
}
```

```qml
// QML side: data-driven SwipeView + TabBar
SwipeView {
    id: swipe
    anchors.fill: parent
    currentIndex: tabBar.currentIndex

    Repeater {
        model: pageModel   // C++ PageModel instance

        Loader {
            source: model.pageSource
            // Only load current + neighbours
            active: SwipeView.isCurrentItem
                 || SwipeView.isPreviousItem
                 || SwipeView.isNextItem
        }
    }
}

footer: TabBar {
    id: tabBar
    currentIndex: swipe.currentIndex

    Repeater {
        model: pageModel
        TabButton {
            text: model.pageTitle
            icon.source: model.pageIcon
        }
    }
}
```

---

## 3. Router Pattern in QML

### 3.1 Why a Router?

When an app grows beyond a simple stack or a fixed tab set, a **router** provides:

```
  Without Router:               With Router:
  +-----------+                 +----------------------------+
  | PageA.qml |  direct refs    |  Router (singleton)        |
  |  push(B)  |  --(breaks)-->  |  navigate("feed", {id:1})  |
  |  push(C)  |  <-(tight)---   |    |                       |
  +-----------+                 |    v                       |
                                |  StackView / SwipeView     |
                                +----------------------------+
  Pages coupled to each other   Pages decoupled via routes
```

Benefits: deep linking, named routes, back-stack management, history, guards.

---

### 3.2 Implementing a QML Router

```qml
// Router.qml  – a singleton
pragma Singleton
import QtQuick 2.15
import QtQuick.Controls 2.15

QtObject {
    id: root

    // The active StackView (set at startup)
    property StackView stackView: null

    // Route table: name -> QML file
    readonly property var routes: ({
        "home":    "qrc:/HomePage.qml",
        "list":    "qrc:/ListPage.qml",
        "details": "qrc:/DetailsPage.qml",
        "profile": "qrc:/ProfilePage.qml",
        "settings":"qrc:/SettingsPage.qml"
    })

    // History for back-navigation
    property var history: []

    // Navigate to a named route
    function navigate(routeName, params) {
        if (!stackView) {
            console.error("Router: no stackView set!")
            return
        }
        var url = routes[routeName]
        if (!url) {
            console.error("Router: unknown route:", routeName)
            return
        }
        history.push({ route: routeName, params: params || {} })
        stackView.push(url, params || {})
    }

    // Go back one step
    function back() {
        if (!stackView) return
        if (stackView.depth > 1) {
            history.pop()
            stackView.pop()
        }
    }

    // Replace current page (no new history entry)
    function replace(routeName, params) {
        if (!stackView) return
        var url = routes[routeName]
        if (!url) return
        // Replace last history entry
        if (history.length > 0)
            history[history.length - 1] = { route: routeName, params: params || {} }
        stackView.replace(url, params || {})
    }

    // Reset to root (pop everything)
    function reset(routeName, params) {
        if (!stackView) return
        history = []
        var url = routes[routeName || "home"]
        stackView.replace(null, url, params || {},
                          StackView.Immediate)
    }

    // Check if we can go back
    function canGoBack() {
        return stackView ? stackView.depth > 1 : false
    }

    // Current route name
    function currentRoute() {
        return history.length > 0
            ? history[history.length - 1].route
            : "home"
    }
}
```

```qml
// main.qml – wire up the router
import QtQuick 2.15
import QtQuick.Controls 2.15
import "." as App          // for singleton access

ApplicationWindow {
    width: 480; height: 640
    visible: true

    StackView {
        id: mainStack
        anchors.fill: parent
        initialItem: "qrc:/HomePage.qml"

        Component.onCompleted: {
            App.Router.stackView = mainStack  // register
        }
    }
}
```

```qml
// Any page – navigate without knowing about other pages
Button {
    text: "View Details"
    onClicked: Router.navigate("details", { itemId: 7, title: "Widget" })
}

Button {
    text: "Back"
    visible: Router.canGoBack()
    onClicked: Router.back()
}
```

---

### 3.3 C++ Router Backend

For production apps, a C++ router offers type safety, testability, and deep-link URL parsing.

```cpp
// router.h
#pragma once
#include <QObject>
#include <QQuickItem>
#include <QVariantMap>
#include <QStack>
#include <QQmlEngine>

struct RouteEntry {
    QString name;
    QVariantMap params;
};

class Router : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QQuickItem* stackView
               READ stackView
               WRITE setStackView
               NOTIFY stackViewChanged)

    Q_PROPERTY(bool canGoBack READ canGoBack NOTIFY historyChanged)
    Q_PROPERTY(QString currentRoute READ currentRoute NOTIFY historyChanged)

public:
    static Router *create(QQmlEngine *, QJSEngine *) {
        return instance();
    }
    static Router *instance();

    QQuickItem* stackView() const;
    void setStackView(QQuickItem *v);
    bool canGoBack() const;
    QString currentRoute() const;

public slots:
    void navigate(const QString &routeName,
                  const QVariantMap &params = {});
    void back();
    void replace(const QString &routeName,
                 const QVariantMap &params = {});
    void reset(const QString &routeName = "home",
               const QVariantMap &params = {});

    // Deep-link: parse "myapp://details?id=5" style URLs
    void navigateToUrl(const QUrl &url);

    // Register a route: name -> QML resource path
    void registerRoute(const QString &name, const QString &qmlPath);

signals:
    void stackViewChanged();
    void historyChanged();
    void navigationError(const QString &message);

private:
    explicit Router(QObject *parent = nullptr);

    void doPush(const QString &qmlPath,
                const QVariantMap &params);

    QQuickItem            *m_stackView = nullptr;
    QHash<QString, QString> m_routes;
    QStack<RouteEntry>      m_history;
};
```

```cpp
// router.cpp
#include "router.h"
#include <QMetaObject>
#include <QQmlComponent>
#include <QQmlContext>
#include <QUrlQuery>
#include <QDebug>

Router *Router::instance() {
    static Router inst;
    return &inst;
}

Router::Router(QObject *parent) : QObject(parent)
{
    // Built-in routes
    m_routes = {
        { "home",     "qrc:/HomePage.qml"     },
        { "list",     "qrc:/ListPage.qml"     },
        { "details",  "qrc:/DetailsPage.qml"  },
        { "profile",  "qrc:/ProfilePage.qml"  },
        { "settings", "qrc:/SettingsPage.qml" }
    };
}

void Router::registerRoute(const QString &name, const QString &qmlPath) {
    m_routes.insert(name, qmlPath);
}

QQuickItem* Router::stackView() const { return m_stackView; }

void Router::setStackView(QQuickItem *v) {
    if (m_stackView == v) return;
    m_stackView = v;
    emit stackViewChanged();
}

bool Router::canGoBack() const {
    return m_stackView
        && m_stackView->property("depth").toInt() > 1;
}

QString Router::currentRoute() const {
    return m_history.isEmpty() ? QString() : m_history.top().name;
}

void Router::navigate(const QString &routeName,
                      const QVariantMap &params)
{
    if (!m_routes.contains(routeName)) {
        emit navigationError("Unknown route: " + routeName);
        return;
    }
    m_history.push({ routeName, params });
    emit historyChanged();
    doPush(m_routes.value(routeName), params);
}

void Router::back() {
    if (!canGoBack()) return;
    m_history.pop();
    emit historyChanged();
    QMetaObject::invokeMethod(m_stackView, "pop");
}

void Router::replace(const QString &routeName,
                     const QVariantMap &params)
{
    if (!m_routes.contains(routeName)) return;
    if (!m_history.isEmpty()) m_history.top() = { routeName, params };
    emit historyChanged();
    QMetaObject::invokeMethod(
        m_stackView, "replace",
        Q_ARG(QVariant, QVariant(m_routes.value(routeName))),
        Q_ARG(QVariant, QVariant(params))
    );
}

void Router::reset(const QString &routeName,
                   const QVariantMap &params)
{
    m_history.clear();
    m_history.push({ routeName, params });
    emit historyChanged();
    // Pop all and replace with root page immediately
    QMetaObject::invokeMethod(
        m_stackView, "replace",
        Q_ARG(QVariant, QVariant()),               // pop all
        Q_ARG(QVariant, QVariant(m_routes.value(routeName))),
        Q_ARG(QVariant, QVariant(params)),
        Q_ARG(QVariant, QVariant("Immediate"))
    );
}

void Router::navigateToUrl(const QUrl &url)
{
    // Parse: myapp://details?id=5&title=Widget
    const QString routeName = url.host();
    QVariantMap params;
    const QUrlQuery query(url.query());
    for (const auto &pair : query.queryItems())
        params.insert(pair.first, pair.second);
    navigate(routeName, params);
}

void Router::doPush(const QString &qmlPath,
                    const QVariantMap &params)
{
    if (!m_stackView) return;
    QMetaObject::invokeMethod(
        m_stackView, "push",
        Q_ARG(QVariant, QVariant(qmlPath)),
        Q_ARG(QVariant, QVariant(params))
    );
}
```

```cpp
// main.cpp – register the singleton
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include "router.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Qt 6: QML_SINGLETON in header handles registration automatically.
    // Qt 5 alternative:
    // qmlRegisterSingletonType<Router>("MyApp", 1, 0, "Router",
    //     [](QQmlEngine*, QJSEngine*) -> QObject* {
    //         return Router::instance();
    //     });

    QQmlApplicationEngine engine;
    engine.load(QUrl("qrc:/main.qml"));
    return app.exec();
}
```

---

## 4. Combining StackView and SwipeView

A common real-world pattern: SwipeView for top-level tabs, with each tab
hosting its own StackView for drilldown navigation.

```
  App Layout:

  +------------------------------------------+
  | ToolBar: [Back?]  [Title]  [Actions]      |
  +------------------------------------------+
  |                                           |
  |   SwipeView (tabs: Home | Explore | Me)   |
  |                                           |
  |   +------------------------------------+  |
  |   | Active Tab's own StackView         |  |
  |   |  [page3]                           |  |
  |   |  [page2]                           |  |
  |   |  [page1 = tab root]                |  |
  |   +------------------------------------+  |
  |                                           |
  +------------------------------------------+
  | TabBar: [Home]  [Explore]  [Me]           |
  +------------------------------------------+
```

```qml
// NestedNavigationApp.qml
ApplicationWindow {
    id: root
    width: 480; height: 640
    visible: true

    // Global back button logic
    header: ToolBar {
        ToolButton {
            id: backButton
            text: "< Back"
            visible: currentStack && currentStack.depth > 1
            onClicked: currentStack.pop()
        }
        Label {
            text: tabBar.currentIndex === 0 ? "Home"
                : tabBar.currentIndex === 1 ? "Explore" : "Me"
            anchors.centerIn: parent
            font.bold: true
        }
    }

    // Helper: get the StackView of the active tab
    property StackView currentStack:
        swipe.currentItem ? swipe.currentItem.stack : null

    SwipeView {
        id: swipe
        anchors.fill: parent
        currentIndex: tabBar.currentIndex

        // Tab 0 – Home with its own stack
        TabStackPage {
            initialPage: "qrc:/HomeRootPage.qml"
        }

        // Tab 1 – Explore with its own stack
        TabStackPage {
            initialPage: "qrc:/ExploreRootPage.qml"
        }

        // Tab 2 – Profile with its own stack
        TabStackPage {
            initialPage: "qrc:/ProfileRootPage.qml"
        }
    }

    footer: TabBar {
        id: tabBar
        currentIndex: swipe.currentIndex
        TabButton { text: "Home"    }
        TabButton { text: "Explore" }
        TabButton { text: "Me"      }
    }
}
```

```qml
// TabStackPage.qml – reusable wrapper that holds a StackView
import QtQuick 2.15
import QtQuick.Controls 2.15

Item {
    property alias initialPage: stack.initialItem
    // Expose the inner stack so parent can query depth
    property alias stack: stack

    StackView {
        id: stack
        anchors.fill: parent
    }
}
```

---

## 5. Best Practices & Common Pitfalls

### Performance

```
  LAZY LOADING pattern with Loader:

  SwipeView
  +-----------+-----------+-----------+
  | Loader[0] | Loader[1] | Loader[2] |
  |  active:  |  active:  |  active:  |
  |  isCurrent| isPrev /  | isNext /  |
  |  || isPrev| isNext /  | isCurrent |
  |  || isNext| isCurrent |           |
  +-----------+-----------+-----------+

  Only 1-3 pages in memory at any time.
```

```qml
// Good: lazy loading in SwipeView
Loader {
    source: "HeavyPage.qml"
    // Load only when close to being visible
    active: SwipeView.isCurrentItem
         || SwipeView.isPreviousItem
         || SwipeView.isNextItem
    // Optional: keep alive after first load
    // active: SwipeView.isCurrentItem  (strict: unload when hidden)
}
```

### Memory Management

```cpp
// Always use StackView.Immediate for large page replacements
// to avoid two pages being in memory during transition
stackView.replace(newPage, {}, StackView.Immediate);

// Prefer component URLs over live component objects for
// pages you push: StackView manages lifetime automatically
stackView.push("qrc:/HeavyPage.qml");   // GOOD – StackView owns it
// vs.
var p = heavyComp.createObject(parent); // BAD – manual lifetime
stackView.push(p);
```

### Common Pitfalls

```
  PITFALL 1: Two-way binding loop
  ---------------------------------
  SwipeView.currentIndex <--> TabBar.currentIndex
  WRONG:
    SwipeView { currentIndex: tabBar.currentIndex }  // one-way OK
    TabBar    { currentIndex: swipe.currentIndex  }  // creates loop!

  CORRECT:
    SwipeView { currentIndex: tabBar.currentIndex }  // TabBar drives SwipeView
    // TabBar updates itself via user interaction; SwipeView follows.
    // OR use Binding { } objects with "when:" guards.


  PITFALL 2: StackView inside inactive SwipeView page
  ----------------------------------------------------
  If a SwipeView page with a StackView is inactive,
  calling push() on its stack still works, but the
  transition won't be visible until the tab is active.
  Prefer navigating via the Router which checks
  the active tab first.


  PITFALL 3: Pop beyond root
  --------------------------
  stackView.pop() when depth == 1 does nothing (safe),
  but checking first gives better UX:
    if (stackView.depth > 1) stackView.pop()
    else Qt.quit()   // or show exit dialog
```

---

## 6. Summary

```
  +---------------------------------------------------------+
  |                  NAVIGATION DECISION TREE               |
  |                                                         |
  |   Need hierarchical drill-down?                         |
  |         YES --> StackView                               |
  |                 - push() / pop() / replace()            |
  |                 - Custom transitions via Transition{}   |
  |                 - C++ via QMetaObject::invokeMethod     |
  |                                                         |
  |   Need flat peer pages (tabs)?                          |
  |         YES --> SwipeView + TabBar                      |
  |                 - currentIndex binding                  |
  |                 - Loader for lazy loading               |
  |                 - C++ model via QAbstractListModel      |
  |                                                         |
  |   Need both / decoupled navigation?                     |
  |         YES --> Router Pattern                          |
  |                 - Singleton (QML or C++)                |
  |                 - Named routes + params                 |
  |                 - Deep link support (URL parsing)       |
  |                                                         |
  |   Complex app with tabs + drilldown?                    |
  |         YES --> SwipeView + per-tab StackView           |
  |                 (NestedNavigation pattern)              |
  +---------------------------------------------------------+
```

| Component    | Key Methods / Properties                     | C++ Hook                        |
|--------------|----------------------------------------------|---------------------------------|
| `StackView`  | `push()`, `pop()`, `replace()`, `depth`      | `QMetaObject::invokeMethod`     |
| `SwipeView`  | `currentIndex`, `count`, `itemAt(i)`         | `QAbstractListModel` for pages  |
| `TabBar`     | `currentIndex`, `TabButton`                  | Bind to SwipeView.currentIndex  |
| Router (QML) | `navigate()`, `back()`, `reset()`            | Singleton via `pragma Singleton`|
| Router (C++) | `navigate()`, `back()`, `navigateToUrl()`    | `QML_SINGLETON` macro           |

**Key Takeaways:**

- `StackView` is ideal for **hierarchical** navigation (master → detail, wizard steps). Always pair with a back button and `depth > 1` guard.
- `SwipeView` excels at **flat, parallel** pages. Synchronise with a `TabBar` via `currentIndex` and use `Loader` with `isCurrentItem / isPreviousItem / isNextItem` for lean memory usage.
- A **Router pattern** decouples pages from each other, enables named routes, deep linking, and history management. A C++ router adds type safety and testability.
- For apps with both paradigms, **nest a StackView inside each SwipeView tab** and expose the active stack to the header's back button.
- Custom `pushEnter`/`pushExit`/`popEnter`/`popExit` `Transition` blocks on `StackView` let you achieve platform-native or branded animations without any additional code.

---

*Generated for Qt 6.x / Qt Quick Controls 2 · C++17 · QML 2.15*