# 94. QML Dependency Injection & Architectures (MVC, MVVM)

**Architecture diagrams** show the full layer stack (View → ViewModel → Service → Repository), MVC role mapping, MVVM layering, and dependency direction arrows — all in ASCII.

**Code examples walk through:**
- A complete `QAbstractListModel` (the "M" in MVC) with role names and `Q_INVOKABLE` mutations
- A full MVVM `TaskViewModel` using `QML_ELEMENT`, `Q_PROPERTY`, async `QtConcurrent`, and exception-to-error-state translation
- `CMakeLists.txt` setup for `qt_add_qml_module`
- **Constructor injection** — the preferred pattern, wired in `main.cpp` bottom-up
- **Property injection** — for optional/QML-instantiated ViewModels, with a trade-off comparison table
- A lightweight **Service Locator** as an alternative
- Interface-driven `ITaskRepository` with both a `SqliteTaskRepository` (production) and `InMemoryTaskRepository` (tests)
- A full **Qt Test** unit test that exercises the service layer with zero QML engine involvement

**The summary table** consolidates all key concepts (MVC, MVVM, `QML_ELEMENT`, both injection styles, separation of concerns, testability) for quick reference.


> Implementing MVVM with C++ ViewModels exposed as `QML_ELEMENT`, constructor injection vs.
> property injection, and separating UI logic from business logic.

---

## Table of Contents

1. [Introduction](#introduction)
2. [Architectural Overview](#architectural-overview)
3. [MVC in Qt/QML Context](#mvc-in-qtqml-context)
4. [MVVM Pattern in Qt/QML](#mvvm-pattern-in-qtqml)
5. [Exposing C++ ViewModels as QML_ELEMENT](#exposing-c-viewmodels-as-qml_element)
6. [Dependency Injection Strategies](#dependency-injection-strategies)
   - [Constructor Injection](#constructor-injection)
   - [Property Injection](#property-injection)
   - [Service Locator Pattern](#service-locator-pattern)
7. [Separating UI Logic from Business Logic](#separating-ui-logic-from-business-logic)
8. [Advanced: Repository Pattern with DI](#advanced-repository-pattern-with-di)
9. [Anti-Patterns to Avoid](#anti-patterns-to-avoid)
10. [Summary](#summary)

---

## Introduction

As Qt/QML applications grow in complexity, ad-hoc coupling between the UI layer and business
logic becomes a maintenance burden. Adopting a formal architecture — **MVC** (Model-View-Controller)
or **MVVM** (Model-View-ViewModel) — together with **Dependency Injection (DI)** addresses this
by enforcing clear boundaries between concerns.

In the Qt/QML ecosystem:

- **QML** acts as the **View** layer — declarative, event-driven UI.
- **C++ classes** act as **ViewModels** or **Controllers**, bridging QML to the domain.
- **Business logic / data access** lives in pure C++ classes with no Qt UI dependencies.
- **Dependency Injection** wires these layers together without hard-coded dependencies.

Qt 6 introduced `QML_ELEMENT` and `QML_NAMED_ELEMENT` macros that make registering C++ types
into QML seamless, eliminating the older `qmlRegisterType()` boilerplate.

---

## Architectural Overview

```
+---------------------------------------------------------------+
|                     APPLICATION LAYERS                        |
+===============================================================+
|                                                               |
|   +-------------------+       +-------------------------+     |
|   |    QML / View     |       |   Resources / Assets    |     |
|   |  (*.qml files)    |       |   (images, translations)|     |
|   +--------+----------+       +-------------------------+     |
|            |  bindings / signals                              |
|            v                                                  |
|   +-------------------+                                       |
|   |    ViewModel      |  <-- C++ QObject, QML_ELEMENT         |
|   |  (C++ / Q_PROPERTY|       exposes state + commands        |
|   |   Q_INVOKABLE)    |                                       |
|   +--------+----------+                                       |
|            |  calls / observes                                |
|            v                                                  |
|   +-------------------+                                       |
|   |  Business Logic   |  <-- Pure C++, no Qt UI deps          |
|   |  (Services,       |       testable in isolation           |
|   |   Use Cases)      |                                       |
|   +--------+----------+                                       |
|            |  reads / writes                                  |
|            v                                                  |
|   +-------------------+                                       |
|   |  Data / Model     |  <-- Repository, DB, Network          |
|   |  (Repositories,   |       pure C++ structs / classes      |
|   |   DTOs)           |                                       |
|   +-------------------+                                       |
|                                                               |
+---------------------------------------------------------------+
```

The **Dependency Injection** container (or manual wiring in `main.cpp`) assembles all layers,
passing concrete implementations down through constructors or properties.

---

## MVC in Qt/QML Context

Qt's own model/view framework (QAbstractItemModel, QListView, etc.) is an MVC variant. When
combined with QML, the roles shift slightly:

```
  MVC ROLES IN Qt/QML
  ════════════════════

  ┌──────────┐     data roles      ┌───────────────────┐
  │  Model   │ ──────────────────► │  QML View         │
  │          │                     │  (ListView,       │
  │ QAbstract│ ◄────────────────── │   Repeater, etc.) │
  │ ItemModel│  index / data()     └────────┬──────────┘
  └────┬─────┘                              │ user interaction
       │ CRUD                               ▼
       │                           ┌────────────────────┐
       ▼                           │   Controller       │
  ┌──────────┐                     │ (C++ QObject /     │
  │ Database │                     │  Q_INVOKABLE       │
  │ / Network│ ◄─────────────────► │  methods, or QML   │
  └──────────┘    queries          │  JS handlers)      │
                                   └────────────────────┘
```

### Example: QAbstractListModel as the "M" in MVC

```cpp
// taskmodel.h
#pragma once
#include <QAbstractListModel>
#include <QList>

struct Task {
    int     id;
    QString title;
    bool    done;
};

class TaskModel : public QAbstractListModel
{
    Q_OBJECT
    QML_ELEMENT                         // Register into QML module

public:
    enum Roles {
        IdRole    = Qt::UserRole + 1,
        TitleRole,
        DoneRole
    };

    explicit TaskModel(QObject *parent = nullptr);

    // QAbstractListModel interface
    int      rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void addTask(const QString &title);
    Q_INVOKABLE void toggleDone(int row);

private:
    QList<Task> m_tasks;
    int         m_nextId = 1;
};
```

```cpp
// taskmodel.cpp
#include "taskmodel.h"

TaskModel::TaskModel(QObject *parent) : QAbstractListModel(parent) {}

int TaskModel::rowCount(const QModelIndex &parent) const {
    return parent.isValid() ? 0 : m_tasks.size();
}

QVariant TaskModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || index.row() >= m_tasks.size())
        return {};
    const Task &t = m_tasks.at(index.row());
    switch (role) {
    case IdRole:    return t.id;
    case TitleRole: return t.title;
    case DoneRole:  return t.done;
    default:        return {};
    }
}

QHash<int, QByteArray> TaskModel::roleNames() const {
    return {
        { IdRole,    "taskId"    },
        { TitleRole, "title"     },
        { DoneRole,  "done"      }
    };
}

void TaskModel::addTask(const QString &title) {
    beginInsertRows({}, m_tasks.size(), m_tasks.size());
    m_tasks.append({ m_nextId++, title, false });
    endInsertRows();
}

void TaskModel::toggleDone(int row) {
    if (row < 0 || row >= m_tasks.size()) return;
    m_tasks[row].done = !m_tasks[row].done;
    const QModelIndex idx = index(row);
    emit dataChanged(idx, idx, { DoneRole });
}
```

```qml
// TaskListView.qml  (View — no logic, pure presentation)
import QtQuick
import QtQuick.Controls
import MyApp 1.0          // TaskModel registered via QML_ELEMENT

ListView {
    id: root
    model: TaskModel {}   // instantiated directly — see DI section for better approach

    delegate: CheckDelegate {
        text:    model.title
        checked: model.done
        onToggled: root.model.toggleDone(index)
    }

    footer: TextField {
        placeholderText: "New task…"
        onAccepted: {
            root.model.addTask(text)
            text = ""
        }
    }
}
```

---

## MVVM Pattern in Qt/QML

MVVM goes further than MVC by adding a **ViewModel** that holds all *presentation state* —
loading flags, error messages, selected items — freeing the View from any logic.

```
  MVVM LAYERING
  ══════════════════════════════════════════════════════════

  ┌────────────────────────────────────────┐
  │              QML VIEW                  │
  │  - Declarative bindings only           │
  │  - No business logic                   │
  │  - Reads: vm.isLoading, vm.tasks       │
  │  - Writes: vm.searchText = ...         │
  │  - Commands: vm.loadTasks()            │
  └──────────────┬─────────────────────────┘
                 │  Q_PROPERTY bindings
                 │  Q_INVOKABLE commands
                 ▼
  ┌────────────────────────────────────────┐
  │           C++ VIEWMODEL                │
  │  Q_PROPERTY bool isLoading             │
  │  Q_PROPERTY QString errorMessage       │
  │  Q_PROPERTY QVariantList tasks         │
  │  Q_INVOKABLE void loadTasks()          │
  │  Q_INVOKABLE void deleteTask(int id)   │
  │  - Holds: TaskService* (injected)      │
  │  - Translates service results to       │
  │    bindable properties                 │
  └──────────────┬─────────────────────────┘
                 │  calls service interface
                 ▼
  ┌────────────────────────────────────────┐
  │         BUSINESS LOGIC SERVICE         │
  │  class ITaskService (interface)        │
  │  class TaskService : ITaskService      │
  │  - Pure C++, no QObject required       │
  │  - Testable without Qt                 │
  └──────────────┬─────────────────────────┘
                 │  reads/writes repository
                 ▼
  ┌────────────────────────────────────────┐
  │          REPOSITORY / DATA             │
  │  class ITaskRepository (interface)     │
  │  class SqliteTaskRepository            │
  │  class InMemoryTaskRepository (tests)  │
  └────────────────────────────────────────┘
```

---

## Exposing C++ ViewModels as QML_ELEMENT

Qt 6 allows C++ types to self-register into a QML module via macros in the class body, declared
in `CMakeLists.txt` with `qt_add_qml_module`.

### CMakeLists.txt setup

```cmake
qt_add_executable(myapp main.cpp)

qt_add_qml_module(myapp
    URI MyApp
    VERSION 1.0
    QML_FILES
        Main.qml
        TaskListView.qml
    SOURCES
        taskviewmodel.h  taskviewmodel.cpp
        taskmodel.h      taskmodel.cpp
        taskservice.h    taskservice.cpp
)
```

### ViewModel header

```cpp
// taskviewmodel.h
#pragma once
#include <QObject>
#include <QVariantList>
#include <QtQml/qqml.h>
#include "itaskservice.h"

class TaskViewModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT                             // auto-registered as "TaskViewModel" in QML

    // Presentation state — all bindable from QML
    Q_PROPERTY(bool         isLoading    READ isLoading    NOTIFY isLoadingChanged)
    Q_PROPERTY(QString      errorMessage READ errorMessage NOTIFY errorMessageChanged)
    Q_PROPERTY(QVariantList tasks        READ tasks        NOTIFY tasksChanged)
    Q_PROPERTY(QString      searchText   READ searchText   WRITE setSearchText
                                                          NOTIFY searchTextChanged)

public:
    // Constructor injection (preferred)
    explicit TaskViewModel(ITaskService *service, QObject *parent = nullptr);

    bool         isLoading()    const { return m_loading; }
    QString      errorMessage() const { return m_error;   }
    QVariantList tasks()        const { return m_tasks;   }
    QString      searchText()   const { return m_search;  }

    void setSearchText(const QString &text);

public slots:
    Q_INVOKABLE void loadTasks();
    Q_INVOKABLE void addTask(const QString &title);
    Q_INVOKABLE void deleteTask(int id);

signals:
    void isLoadingChanged();
    void errorMessageChanged();
    void tasksChanged();
    void searchTextChanged();

private:
    void setLoading(bool v);
    void setError(const QString &msg);

    ITaskService *m_service;       // injected — never owned
    bool          m_loading = false;
    QString       m_error;
    QVariantList  m_tasks;
    QString       m_search;
};
```

### ViewModel implementation

```cpp
// taskviewmodel.cpp
#include "taskviewmodel.h"
#include <QtConcurrent/QtConcurrent>

TaskViewModel::TaskViewModel(ITaskService *service, QObject *parent)
    : QObject(parent), m_service(service)
{
    Q_ASSERT(service != nullptr);   // fail loudly if DI is misconfigured
}

void TaskViewModel::setSearchText(const QString &text) {
    if (m_search == text) return;
    m_search = text;
    emit searchTextChanged();
    loadTasks();           // re-query on every keystroke
}

void TaskViewModel::loadTasks() {
    setLoading(true);
    setError({});

    // Run service call off the UI thread
    auto *watcher = new QFutureWatcher<QList<TaskDto>>(this);
    connect(watcher, &QFutureWatcher<QList<TaskDto>>::finished, this,
            [this, watcher] {
        watcher->deleteLater();
        const auto result = watcher->result();
        m_tasks.clear();
        for (const auto &dto : result) {
            m_tasks.append(QVariantMap{
                { "id",    dto.id    },
                { "title", dto.title },
                { "done",  dto.done  }
            });
        }
        emit tasksChanged();
        setLoading(false);
    });

    watcher->setFuture(
        QtConcurrent::run([this] {
            return m_service->fetchTasks(m_search);
        })
    );
}

void TaskViewModel::addTask(const QString &title) {
    if (title.trimmed().isEmpty()) {
        setError("Title must not be empty.");
        return;
    }
    m_service->createTask(title.trimmed());
    loadTasks();
}

void TaskViewModel::deleteTask(int id) {
    m_service->deleteTask(id);
    loadTasks();
}

// ── private helpers ────────────────────────────────────────────────────────
void TaskViewModel::setLoading(bool v) {
    if (m_loading == v) return;
    m_loading = v;
    emit isLoadingChanged();
}

void TaskViewModel::setError(const QString &msg) {
    if (m_error == msg) return;
    m_error = msg;
    emit errorMessageChanged();
}
```

### QML View — zero logic, pure data binding

```qml
// TaskListView.qml
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts

// ViewModel is passed in as a required property (constructor-style DI in QML)
Item {
    id: root

    required property var vm          // TaskViewModel* injected by parent

    ColumnLayout {
        anchors.fill: parent
        spacing: 8

        // Search bar — two-way binding to vm.searchText
        TextField {
            Layout.fillWidth: true
            placeholderText: "Search tasks…"
            text: root.vm.searchText
            onTextEdited: root.vm.searchText = text
        }

        // Error banner — only visible when there is an error
        Label {
            visible: root.vm.errorMessage !== ""
            text:    root.vm.errorMessage
            color:   "red"
        }

        // Loading indicator
        BusyIndicator {
            visible: root.vm.isLoading
            Layout.alignment: Qt.AlignHCenter
        }

        // Task list — bound to vm.tasks (QVariantList)
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: root.vm.tasks

            delegate: SwipeDelegate {
                width:   ListView.view.width
                text:    modelData.title
                checked: modelData.done

                // Delete on swipe
                swipe.right: Label {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    text:  "Delete"
                    color: "white"
                    padding: 12

                    background: Rectangle { color: "red" }

                    MouseArea {
                        anchors.fill: parent
                        onClicked: root.vm.deleteTask(modelData.id)
                    }
                }
            }
        }

        // Add-task row
        RowLayout {
            Layout.fillWidth: true

            TextField {
                id: newTaskField
                Layout.fillWidth: true
                placeholderText: "New task title…"
            }

            Button {
                text: "Add"
                onClicked: {
                    root.vm.addTask(newTaskField.text)
                    newTaskField.text = ""
                }
            }
        }
    }

    Component.onCompleted: root.vm.loadTasks()
}
```

---

## Dependency Injection Strategies

### Constructor Injection

The preferred approach: dependencies are passed via the constructor, making them **mandatory
and explicit**. The class cannot be instantiated without its dependencies.

```cpp
// ─── Interfaces ─────────────────────────────────────────────────────────────

// itaskrepository.h
#pragma once
#include <QList>
#include "taskdto.h"

class ITaskRepository {
public:
    virtual ~ITaskRepository() = default;
    virtual QList<TaskDto> findAll(const QString &filter = {}) = 0;
    virtual void           save(const TaskDto &task) = 0;
    virtual void           remove(int id) = 0;
};

// itaskservice.h
#pragma once
#include <QList>
#include "taskdto.h"

class ITaskService {
public:
    virtual ~ITaskService() = default;
    virtual QList<TaskDto> fetchTasks(const QString &filter = {}) = 0;
    virtual void           createTask(const QString &title) = 0;
    virtual void           deleteTask(int id) = 0;
};
```

```cpp
// ─── Concrete service (injected with repository) ─────────────────────────────

// taskservice.h
#pragma once
#include "itaskservice.h"
#include "itaskrepository.h"

class TaskService : public ITaskService {
public:
    // Constructor injection: repository is mandatory
    explicit TaskService(ITaskRepository *repo) : m_repo(repo) {}

    QList<TaskDto> fetchTasks(const QString &filter) override {
        return m_repo->findAll(filter);
    }

    void createTask(const QString &title) override {
        TaskDto dto{ .id = 0, .title = title, .done = false };
        m_repo->save(dto);
    }

    void deleteTask(int id) override {
        m_repo->remove(id);
    }

private:
    ITaskRepository *m_repo;   // not owned — lifetime managed externally
};
```

```cpp
// ─── Manual DI wiring in main.cpp ────────────────────────────────────────────
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>

#include "sqlitetaskrepository.h"
#include "taskservice.h"
#include "taskviewmodel.h"

int main(int argc, char *argv[]) {
    QGuiApplication app(argc, argv);

    // Build the dependency graph bottom-up
    SqliteTaskRepository repo("tasks.db");   // concrete repository
    TaskService          service(&repo);     // inject repository into service
    TaskViewModel        vm(&service);       // inject service into ViewModel

    QQmlApplicationEngine engine;

    // Expose the already-constructed ViewModel to QML
    engine.rootContext()->setContextProperty("taskVm", &vm);

    engine.loadFromModule("MyApp", "Main");
    return app.exec();
}
```

```qml
// Main.qml — receives the ViewModel via context property
import QtQuick
import QtQuick.Controls
import MyApp 1.0

ApplicationWindow {
    visible: true
    width: 480; height: 720
    title: "Tasks"

    TaskListView {
        anchors.fill: parent
        vm: taskVm          // injected from C++ context property
    }
}
```

### Property Injection

Used when the dependency is **optional** or when the type needs to be instantiated
declaratively in QML (e.g., in a `Component` or `Loader`).

```cpp
// taskviewmodel.h  (property injection variant)
class TaskViewModel : public QObject
{
    Q_OBJECT
    QML_ELEMENT

    // Dependency exposed as a WRITE-only Q_PROPERTY so QML can inject it
    Q_PROPERTY(QObject* service READ service WRITE setService NOTIFY serviceChanged)

public:
    explicit TaskViewModel(QObject *parent = nullptr) : QObject(parent) {}

    QObject* service() const { return m_service; }

    void setService(QObject *svc) {
        if (m_service == svc) return;
        m_service = qobject_cast<ITaskService*>(svc);
        Q_ASSERT_X(m_service, "TaskViewModel::setService",
                   "Provided object does not implement ITaskService");
        emit serviceChanged();
        loadTasks();
    }

signals:
    void serviceChanged();

    // … same Q_PROPERTY / Q_INVOKABLE members as before …

private:
    ITaskService *m_service = nullptr;
};
```

```qml
// PropertyInjection.qml — ViewModel created in QML, service injected as property
import MyApp 1.0

TaskListView {
    vm: TaskViewModel {
        // Property injection: assign the service declared elsewhere
        service: appTaskService    // context property or id reference
    }
}
```

**Trade-off comparison:**

```
  CONSTRUCTOR vs PROPERTY INJECTION
  ════════════════════════════════════════════════════════════

  Criterion            Constructor Injection   Property Injection
  ──────────────────   ──────────────────────  ──────────────────
  Dependency mandatory ✔ YES (compile-time)    ✘ Optional / late
  Testability          ✔ Very easy to mock      ✔ Easy to mock
  QML instantiation    ✘ Needs context prop    ✔ Can use in QML
  Nullability risk     ✔ None (asserted)       ⚠  Must guard null
  Recommended for      Services, Repositories  Optional plugins,
                       (always required)        UI-owned helpers
```

### Service Locator Pattern

A global registry that resolves dependencies by type. Less preferred than true DI
(hides dependencies), but useful for large apps or plugin architectures.

```cpp
// servicelocator.h
#pragma once
#include <QObject>
#include <typeindex>
#include <unordered_map>

class ServiceLocator {
public:
    static ServiceLocator &instance() {
        static ServiceLocator loc;
        return loc;
    }

    template<typename T>
    void registerService(T *service) {
        m_services[std::type_index(typeid(T))] = service;
    }

    template<typename T>
    T* resolve() {
        auto it = m_services.find(std::type_index(typeid(T)));
        Q_ASSERT_X(it != m_services.end(),
                   "ServiceLocator::resolve",
                   "Service not registered");
        return static_cast<T*>(it->second);
    }

private:
    std::unordered_map<std::type_index, void*> m_services;
};
```

```cpp
// Registration in main.cpp
ServiceLocator::instance().registerService<ITaskService>(&service);
ServiceLocator::instance().registerService<ITaskRepository>(&repo);

// Resolution anywhere in C++ (avoid in ViewModels — prefer constructor injection)
auto *svc = ServiceLocator::instance().resolve<ITaskService>();
```

---

## Separating UI Logic from Business Logic

The key discipline is to keep each layer knowing **only about the layer below it**.

```
  DEPENDENCY DIRECTION (arrows = "depends on")
  ═══════════════════════════════════════════════

        QML View
            │
            ▼
        ViewModel  ──►  ITaskService  (interface only)
                              │
                              ▼
                        TaskService  ──►  ITaskRepository (interface only)
                                               │
                                               ▼
                                        SqliteRepository
                                        (or MockRepository for tests)
```

### Business Logic: pure C++ service, no Qt UI dependency

```cpp
// taskdto.h  — plain data, no QObject
#pragma once
#include <QString>

struct TaskDto {
    int     id    = 0;
    QString title;
    bool    done  = false;
};
```

```cpp
// taskservice.cpp — business rules, no QObject, no signals
#include "taskservice.h"
#include <stdexcept>

QList<TaskDto> TaskService::fetchTasks(const QString &filter) {
    auto all = m_repo->findAll(filter);

    // Business rule: done tasks appear at the bottom
    std::stable_sort(all.begin(), all.end(), [](const TaskDto &a, const TaskDto &b) {
        return !a.done && b.done;
    });
    return all;
}

void TaskService::createTask(const QString &title) {
    // Business validation — service, not ViewModel, owns these rules
    if (title.trimmed().isEmpty())
        throw std::invalid_argument("Task title must not be empty.");
    if (title.length() > 200)
        throw std::invalid_argument("Task title exceeds 200 characters.");

    m_repo->save({ .id = 0, .title = title.trimmed(), .done = false });
}
```

### ViewModel translates C++ exceptions into bindable error state

```cpp
// In TaskViewModel — the ViewModel catches exceptions so QML never sees them
void TaskViewModel::addTask(const QString &title) {
    try {
        m_service->createTask(title);
        loadTasks();
        setError({});
    } catch (const std::exception &ex) {
        setError(QString::fromStdString(ex.what()));
    }
}
```

---

## Advanced: Repository Pattern with DI

A Repository abstracts data storage so the rest of the app doesn't care whether data comes
from SQLite, a REST API, or an in-memory store (great for unit tests).

```cpp
// sqlitetaskrepository.h
#pragma once
#include "itaskrepository.h"
#include <QSqlDatabase>

class SqliteTaskRepository : public ITaskRepository {
public:
    explicit SqliteTaskRepository(const QString &dbPath);

    QList<TaskDto> findAll(const QString &filter) override;
    void           save(const TaskDto &task) override;
    void           remove(int id) override;

private:
    QSqlDatabase m_db;
    void         initSchema();
};
```

```cpp
// inmemorytaskrepository.h  — used in unit tests, zero I/O
#pragma once
#include "itaskrepository.h"
#include <QList>

class InMemoryTaskRepository : public ITaskRepository {
public:
    QList<TaskDto> findAll(const QString &filter) override {
        if (filter.isEmpty()) return m_store;
        QList<TaskDto> out;
        for (const auto &t : m_store)
            if (t.title.contains(filter, Qt::CaseInsensitive))
                out.append(t);
        return out;
    }

    void save(const TaskDto &task) override {
        // Update if id exists, else insert with auto-increment id
        for (auto &t : m_store) {
            if (t.id == task.id) { t = task; return; }
        }
        TaskDto copy = task;
        copy.id = ++m_nextId;
        m_store.append(copy);
    }

    void remove(int id) override {
        m_store.removeIf([id](const TaskDto &t){ return t.id == id; });
    }

private:
    QList<TaskDto> m_store;
    int            m_nextId = 0;
};
```

### Unit test with injected mock repository

```cpp
// test_taskservice.cpp  (Qt Test)
#include <QtTest/QtTest>
#include "taskservice.h"
#include "inmemorytaskrepository.h"

class TestTaskService : public QObject {
    Q_OBJECT

private slots:
    void createTask_storesItem() {
        InMemoryTaskRepository repo;
        TaskService            service(&repo);   // constructor injection

        service.createTask("Write unit tests");

        const auto tasks = service.fetchTasks();
        QCOMPARE(tasks.size(), 1);
        QCOMPARE(tasks.first().title, "Write unit tests");
        QVERIFY(!tasks.first().done);
    }

    void createTask_emptyTitle_throws() {
        InMemoryTaskRepository repo;
        TaskService            service(&repo);

        QVERIFY_THROWS_EXCEPTION(std::invalid_argument,
                                 service.createTask("   "));
    }

    void fetchTasks_doneLast() {
        InMemoryTaskRepository repo;
        repo.save({ .id=0, .title="Done task",    .done=true  });
        repo.save({ .id=0, .title="Pending task", .done=false });

        TaskService service(&repo);
        const auto tasks = service.fetchTasks();

        QCOMPARE(tasks.first().title, "Pending task"); // pending before done
    }
};

QTEST_MAIN(TestTaskService)
#include "test_taskservice.moc"
```

---

## Anti-Patterns to Avoid

```
  COMMON ANTI-PATTERNS
  ══════════════════════════════════════════════════════════════

  ✘ Anti-Pattern                    ✔ Preferred Alternative
  ────────────────────────────────  ────────────────────────────────────────

  Singleton service locator         Constructor injection; explicit graph
  everywhere in C++                 wired in main.cpp

  Business logic in QML JS          Move to C++ ViewModel or Service layer

  Direct QSql calls in ViewModel    Repository interface; SQL in Repository

  God ViewModel (100+ properties)   Split into focused sub-ViewModels

  Hard-coded "new ConcreteService"  Depend on interface; inject concrete
  inside ViewModel constructor      type from outside

  Circular dependencies             Apply Dependency Inversion Principle;
  (A depends on B, B on A)          introduce an interface / event bus

  QML directly accessing model      ViewModel translates model → bindable
  internals (row/column indices)     QVariantList / Q_PROPERTY

  Using Q_GLOBAL_STATIC as DI       Fine for app-wide singletons, but
  container                         breaks testability — avoid in services
```

---

## Summary

```
  ┌──────────────────────────────────────────────────────────────────┐
  │                  CHAPTER 94 — QUICK REFERENCE                    │
  ├──────────────────────────┬───────────────────────────────────────┤
  │  Concept                 │  Key Points                           │
  ├──────────────────────────┼───────────────────────────────────────┤
  │  MVC in Qt/QML           │  QAbstractItemModel = Model           │
  │                          │  QML ListView / Delegate = View       │
  │                          │  Q_INVOKABLE / signals = Controller   │
  ├──────────────────────────┼───────────────────────────────────────┤
  │  MVVM                    │  ViewModel: Q_PROPERTY + Q_INVOKABLE  │
  │                          │  View: QML bindings only, no logic    │
  │                          │  Model: pure C++ DTOs + Repository    │
  ├──────────────────────────┼───────────────────────────────────────┤
  │  QML_ELEMENT             │  Registers C++ type into QML module   │
  │                          │  without qmlRegisterType() boilerplate│
  │                          │  Declared in qt_add_qml_module()      │
  ├──────────────────────────┼───────────────────────────────────────┤
  │  Constructor Injection   │  Pass dependency via constructor      │
  │                          │  Mandatory, explicit, testable        │
  │                          │  Preferred for services/repos         │
  ├──────────────────────────┼───────────────────────────────────────┤
  │  Property Injection      │  Set via Q_PROPERTY WRITE setter      │
  │                          │  Allows QML-side instantiation        │
  │                          │  Must guard against nullptr           │
  ├──────────────────────────┼───────────────────────────────────────┤
  │  Separation of Concerns  │  Business rules → Service layer       │
  │                          │  Data access → Repository             │
  │                          │  Presentation state → ViewModel       │
  │                          │  Visual layout → QML only             │
  ├──────────────────────────┼───────────────────────────────────────┤
  │  Testability             │  Interfaces + InMemoryRepository      │
  │                          │  enable pure C++ Qt Test suites       │
  │                          │  No QML engine needed for unit tests  │
  └──────────────────────────┴───────────────────────────────────────┘
```

By consistently applying MVVM with constructor injection, using `QML_ELEMENT` for clean
module integration, and isolating business logic in interface-driven services, Qt/QML
applications remain maintainable, testable, and scalable as they grow.