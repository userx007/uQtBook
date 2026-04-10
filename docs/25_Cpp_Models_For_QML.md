# 25. C++ Models for QML — `QAbstractListModel`

- **Architecture Overview** — ASCII diagram showing the C++/QML boundary, role mapping, and signal flow
- **The Three Mandatory Overrides** — `roleNames()`, `rowCount()`, and `data()` each explained with annotated code and ASCII diagrams showing how the view queries the model
- **Exposing to QML** — both `setContextProperty` and `qmlRegisterType` approaches, with a matching QML `ListView` delegate
- **Batch Inserts** — `beginInsertRows` / `endInsertRows` with before/after ASCII diagrams, including mid-list insertion
- **Partial Refresh** — `dataChanged()` with a range diagram showing only the affected cells repainting
- **Batch Removal** — `beginRemoveRows` / `endRemoveRows` with example
- **Full Working Example** — a complete Task Manager (`TaskModel.h/.cpp`, `main.cpp`, `main.qml`) showing all concepts together, including `setData()` for QML writeback and `Q_INVOKABLE` methods
- **Signal & Notification Flow** — ASCII timeline tracing an "Add" click and a CheckBox toggle from QML all the way through the C++ model and back to the view
- **Common Pitfalls** — six annotated ❌/✅ pairs covering the most frequent mistakes
- **Summary Table** — quick-reference for all key methods and signals


> **Topic:** Implementing `QAbstractListModel` with `roleNames()`, `data()`, `rowCount()`;
> batch updates with `beginInsertRows()` / `endInsertRows()`; and `dataChanged()` for partial refresh.

---

## Table of Contents

1. [Introduction](#introduction)
2. [Architecture Overview](#architecture-overview)
3. [The Minimal Model — Step by Step](#the-minimal-model--step-by-step)
   - [roleNames()](#rolenames)
   - [rowCount()](#rowcount)
   - [data()](#data)
4. [Exposing the Model to QML](#exposing-the-model-to-qml)
5. [Batch Inserts — beginInsertRows / endInsertRows](#batch-inserts--begininsertrows--endinsertrows)
6. [Partial Refresh — dataChanged()](#partial-refresh--datachanged)
7. [Batch Removal — beginRemoveRows / endRemoveRows](#batch-removal--beginremoverows--endremoverows)
8. [Full Working Example](#full-working-example)
9. [Common Pitfalls](#common-pitfalls)
10. [Summary](#summary)

---

## Introduction

Qt's Model/View architecture separates *data* from *presentation*.
`QAbstractListModel` is the base class for one-dimensional (list) models that feed data
into QML views such as `ListView`, `Repeater`, `ComboBox`, and `GridView`.

Why use a C++ model instead of a plain JavaScript array in QML?

- **Performance** — large or frequently updated datasets are handled natively.
- **Business logic** — filtering, sorting, and data manipulation stay in C++.
- **Testability** — pure C++ classes are easily unit-tested.
- **Type safety** — roles are strongly typed enums, not arbitrary strings.

---

## Architecture Overview

```
  C++ Side                              QML Side
  ──────────────────────────────────    ──────────────────────────────────
  ┌──────────────────────────────┐      ┌──────────────────────────────┐
  │   YourModel                  │      │   ListView {                 │
  │   : QAbstractListModel       │      │     model: yourModel         │
  │                              │      │     delegate: Item {         │
  │  ┌──────────────────────┐    │      │       Text { text: name }    │
  │  │  QVector<DataItem>   │    │      │       Text { text: value }   │
  │  │  [ item0 ]           │◄───┼──────┤     }                        │
  │  │  [ item1 ]           │    │      │   }                          │
  │  │  [ item2 ]           │    │      └──────────────────────────────┘
  │  └──────────────────────┘    │
  │                              │      Role names bridge C++ enums
  │  roleNames() ──► { name,     │      to QML property names:
  │                    value }   │
  │  rowCount()  ──► n items     │      "name"  ←──► NameRole
  │  data(index, role)           │      "value" ←──► ValueRole
  └──────────────────────────────┘
           │  emit signals
           │
           ▼
  ┌────────────────────────┐
  │  dataChanged()         │  ← partial row update
  │  beginInsertRows()     │  ← before batch insert
  │  endInsertRows()       │  ← after  batch insert
  │  beginRemoveRows()     │  ← before batch remove
  │  endRemoveRows()       │  ← after  batch remove
  └────────────────────────┘
```

---

## The Minimal Model — Step by Step

### Data Structure

```cpp
// dataitem.h
#pragma once
#include <QString>

struct DataItem {
    QString name;
    int     value;
};
```

### Class Declaration

```cpp
// taskmodel.h
#pragma once
#include <QAbstractListModel>
#include <QVector>
#include "dataitem.h"

class TaskModel : public QAbstractListModel
{
    Q_OBJECT

public:
    // Custom roles — must start at Qt::UserRole
    enum Roles {
        NameRole  = Qt::UserRole + 1,
        ValueRole = Qt::UserRole + 2
    };

    explicit TaskModel(QObject *parent = nullptr);

    // --- The three mandatory overrides ---
    int      rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data    (const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    // --- Mutation helpers (public API for C++) ---
    void appendItems(const QVector<DataItem> &items);
    void updateItem (int row, const DataItem &item);
    void removeItems(int row, int count);

private:
    QVector<DataItem> m_data;
};
```

---

### roleNames()

`roleNames()` maps integer role IDs to the **string property names** used inside QML
delegate expressions.

```cpp
// taskmodel.cpp  — roleNames()
QHash<int, QByteArray> TaskModel::roleNames() const
{
    QHash<int, QByteArray> roles;
    roles[NameRole]  = "name";   // QML: model.name  or  name
    roles[ValueRole] = "value";  // QML: model.value or  value
    return roles;
}
```

```
  C++ enum                    QML property
  ─────────────────────────   ──────────────────────────────
  NameRole  (Qt::UserRole+1)  ←──►  "name"
  ValueRole (Qt::UserRole+2)  ←──►  "value"

  Inside delegate:
    Text { text: name  }   ← shorthand, works in delegate scope
    Text { text: model.name }  ← explicit, always safe
```

---

### rowCount()

Returns the number of rows.  Always guard against a valid parent index — a list model
has no tree children.

```cpp
int TaskModel::rowCount(const QModelIndex &parent) const
{
    // For a list model, only the root (invalid parent) has children.
    if (parent.isValid())
        return 0;

    return m_data.size();
}
```

---

### data()

`data()` is called by the view for every visible cell.  It receives a model index and
a role, and returns the matching `QVariant`.

```cpp
QVariant TaskModel::data(const QModelIndex &index, int role) const
{
    // 1. Validate index
    if (!index.isValid() || index.row() < 0 || index.row() >= m_data.size())
        return {};

    const DataItem &item = m_data.at(index.row());

    // 2. Return field matching the requested role
    switch (role) {
    case NameRole:  return item.name;
    case ValueRole: return item.value;
    default:        return {};
    }
}
```

```
  View asks:  data( index(2,0), NameRole )

  m_data:
  ┌───┬──────────┬───────┐
  │ 0 │ "Alpha"  │   10  │
  │ 1 │ "Beta"   │   20  │
  │ 2 │ "Gamma"  │   30  │  ◄── row 2
  └───┴──────────┴───────┘

  Returns: QVariant("Gamma")
```

---

## Exposing the Model to QML

### Option A — `setContextProperty` (quick, global)

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "taskmodel.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    TaskModel model;
    engine.rootContext()->setContextProperty("taskModel", &model);

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

### Option B — `qmlRegisterType` (reusable, instantiable in QML)

```cpp
// Register before engine.load()
qmlRegisterType<TaskModel>("com.example", 1, 0, "TaskModel");
```

```qml
// main.qml — using Option B
import com.example 1.0

TaskModel { id: taskModel }

ListView {
    model: taskModel
    delegate: Text { text: name + ": " + value }
}
```

### QML ListView using a context property (Option A)

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true
    width: 400; height: 600
    title: "C++ Model Demo"

    ListView {
        anchors.fill: parent
        model: taskModel          // injected via setContextProperty

        delegate: Rectangle {
            width: ListView.view.width
            height: 48
            color: index % 2 === 0 ? "#f0f0f0" : "#ffffff"

            Row {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: 12
                spacing: 16

                Text { text: name;            font.bold: true  }
                Text { text: "(" + value + ")" }
            }
        }
    }
}
```

---

## Batch Inserts — `beginInsertRows` / `endInsertRows`

The view **must** be notified *before* and *after* inserting rows.  The pair
`beginInsertRows()` / `endInsertRows()` brackets every mutation that adds rows.

```
  Timeline of a batch append (rows 3..5 added to a 3-item model):

  before:   [ 0 ][ 1 ][ 2 ]
                              ← beginInsertRows(QModelIndex(), 3, 5)
  inserting:[ 0 ][ 1 ][ 2 ][ 3 ][ 4 ][ 5 ]
                              ← endInsertRows()
  after:    [ 0 ][ 1 ][ 2 ][ 3 ][ 4 ][ 5 ]

  The view gets ONE layout update — not six.
```

### Implementation

```cpp
void TaskModel::appendItems(const QVector<DataItem> &items)
{
    if (items.isEmpty())
        return;

    const int first = m_data.size();          // index of first new row
    const int last  = first + items.size() - 1; // index of last  new row

    // --- Tell the view rows are about to appear ---
    beginInsertRows(QModelIndex(), first, last);

    // --- Mutate internal data ---
    m_data.append(items);                     // or use reserve + push_back

    // --- Notify view that insertion is done ---
    endInsertRows();
}
```

### Inserting in the middle

```cpp
void TaskModel::insertItemAt(int row, const DataItem &item)
{
    // Clamp to valid range [0 .. m_data.size()]
    row = qBound(0, row, m_data.size());

    beginInsertRows(QModelIndex(), row, row);
    m_data.insert(row, item);
    endInsertRows();
}
```

```
  Insert at row 1 into a 3-item list:

  Before:   [ Alpha ][ Beta ][ Gamma ]
                                       ← beginInsertRows( parent, 1, 1 )
  After:    [ Alpha ][ NEW  ][ Beta  ][ Gamma ]
                                       ← endInsertRows()
```

---

## Partial Refresh — `dataChanged()`

When the *value* of one or more existing rows changes (but the row count stays the same),
emit `dataChanged()` with the affected index range and optionally the list of changed roles.

```cpp
void TaskModel::updateItem(int row, const DataItem &item)
{
    if (row < 0 || row >= m_data.size())
        return;

    m_data[row] = item;

    // Create top-left and bottom-right index for the affected range
    const QModelIndex topLeft     = index(row,   0);
    const QModelIndex bottomRight = index(row,   0); // same row = single row

    // Optionally list which roles changed (omit = all roles refreshed)
    emit dataChanged(topLeft, bottomRight, { NameRole, ValueRole });
}
```

### Updating a range of rows at once

```cpp
void TaskModel::bulkUpdateValues(int firstRow, int lastRow, int newValue)
{
    for (int r = firstRow; r <= lastRow; ++r)
        m_data[r].value = newValue;

    // ONE signal covers the entire range
    emit dataChanged(index(firstRow, 0),
                     index(lastRow,  0),
                     { ValueRole });
}
```

```
  dataChanged() range signal:

  m_data:   [ Alpha/10 ][ Beta/20 ][ Gamma/30 ][ Delta/40 ]
                          ^────────────────^
                        topLeft          bottomRight
                         row=1             row=2

  emit dataChanged( index(1,0), index(2,0), {ValueRole} )

  View re-queries:
    data( index(1,0), ValueRole ) → 99
    data( index(2,0), ValueRole ) → 99
  Only those two cells repaint — nothing else is touched.
```

---

## Batch Removal — `beginRemoveRows` / `endRemoveRows`

Mirrors the insert pattern.

```cpp
void TaskModel::removeItems(int row, int count)
{
    if (row < 0 || count <= 0 || row + count > m_data.size())
        return;

    const int last = row + count - 1;

    beginRemoveRows(QModelIndex(), row, last);
    m_data.remove(row, count);
    endRemoveRows();
}
```

```
  Remove rows 1..2 from a 4-item list:

  Before:  [ Alpha ][ Beta ][ Gamma ][ Delta ]
                      ^───────^
                      row=1   row=2 (last)
                                              ← beginRemoveRows(parent, 1, 2)
  After:   [ Alpha ][ Delta ]
                                              ← endRemoveRows()
```

---

## Full Working Example

### taskmodel.h

```cpp
#pragma once
#include <QAbstractListModel>
#include <QVector>
#include <QString>

struct Task {
    QString title;
    bool    done;
    int     priority;  // 1=low, 2=medium, 3=high
};

class TaskModel : public QAbstractListModel
{
    Q_OBJECT

public:
    enum Roles {
        TitleRole    = Qt::UserRole + 1,
        DoneRole     = Qt::UserRole + 2,
        PriorityRole = Qt::UserRole + 3
    };

    explicit TaskModel(QObject *parent = nullptr);

    int      rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data    (const QModelIndex &index,  int role)       const override;
    bool     setData (const QModelIndex &index,  const QVariant &value, int role) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QHash<int, QByteArray> roleNames() const override;

    // Public API
    Q_INVOKABLE void addTask   (const QString &title, int priority);
    Q_INVOKABLE void removeTask(int row);
    Q_INVOKABLE void toggleDone(int row);
    void loadInitialData();

private:
    QVector<Task> m_tasks;
};
```

### taskmodel.cpp

```cpp
#include "taskmodel.h"

TaskModel::TaskModel(QObject *parent)
    : QAbstractListModel(parent)
{}

// ─── mandatory overrides ────────────────────────────────────────────────────

QHash<int, QByteArray> TaskModel::roleNames() const
{
    return {
        { TitleRole,    "title"    },
        { DoneRole,     "done"     },
        { PriorityRole, "priority" }
    };
}

int TaskModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid()) return 0;
    return m_tasks.size();
}

QVariant TaskModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_tasks.size())
        return {};

    const Task &t = m_tasks.at(index.row());
    switch (role) {
    case TitleRole:    return t.title;
    case DoneRole:     return t.done;
    case PriorityRole: return t.priority;
    default:           return {};
    }
}

// setData allows QML to write back (e.g. CheckBox toggling "done")
bool TaskModel::setData(const QModelIndex &index,
                        const QVariant    &value,
                        int                role)
{
    if (!index.isValid() || index.row() >= m_tasks.size())
        return false;

    Task &t = m_tasks[index.row()];
    if (role == DoneRole) {
        t.done = value.toBool();
        emit dataChanged(index, index, { DoneRole });
        return true;
    }
    return false;
}

Qt::ItemFlags TaskModel::flags(const QModelIndex &index) const
{
    if (!index.isValid()) return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable;
}

// ─── public API ─────────────────────────────────────────────────────────────

void TaskModel::addTask(const QString &title, int priority)
{
    const int pos = m_tasks.size();
    beginInsertRows(QModelIndex(), pos, pos);
    m_tasks.append({ title, false, priority });
    endInsertRows();
}

void TaskModel::removeTask(int row)
{
    if (row < 0 || row >= m_tasks.size()) return;
    beginRemoveRows(QModelIndex(), row, row);
    m_tasks.remove(row);
    endRemoveRows();
}

void TaskModel::toggleDone(int row)
{
    if (row < 0 || row >= m_tasks.size()) return;
    m_tasks[row].done = !m_tasks[row].done;
    const QModelIndex idx = index(row, 0);
    emit dataChanged(idx, idx, { DoneRole });
}

void TaskModel::loadInitialData()
{
    // Batch-insert several items in one go
    const QVector<Task> seed = {
        { "Design UI mockup",      false, 3 },
        { "Implement C++ model",   false, 3 },
        { "Write unit tests",      false, 2 },
        { "Update documentation",  false, 1 },
        { "Review pull requests",  false, 2 }
    };

    beginInsertRows(QModelIndex(), 0, seed.size() - 1);
    m_tasks = seed;
    endInsertRows();
}
```

### main.cpp

```cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "taskmodel.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    TaskModel taskModel;
    taskModel.loadInitialData();

    engine.rootContext()->setContextProperty("taskModel", &taskModel);
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));

    return app.exec();
}
```

### main.qml

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    visible: true; width: 480; height: 640
    title: "Task Manager"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8

        // ── Add task row ────────────────────────────────────────────
        RowLayout {
            Layout.fillWidth: true
            TextField {
                id: titleField
                Layout.fillWidth: true
                placeholderText: "New task…"
            }
            SpinBox { id: prioBox; from: 1; to: 3; value: 2 }
            Button {
                text: "Add"
                onClicked: {
                    taskModel.addTask(titleField.text, prioBox.value)
                    titleField.clear()
                }
            }
        }

        // ── Task list ────────────────────────────────────────────────
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: taskModel
            clip: true

            delegate: Rectangle {
                width: ListView.view.width
                height: 44
                color: done ? "#d4edda" : (index % 2 === 0 ? "#f8f8f8" : "#ffffff")

                RowLayout {
                    anchors.fill: parent
                    anchors.margins: 8

                    CheckBox {
                        checked: done
                        onToggled: taskModel.toggleDone(index)
                    }
                    Text {
                        Layout.fillWidth: true
                        text: title
                        font.strikeout: done
                        color: done ? "#6c757d" : "black"
                    }
                    Text {
                        text: ["", "LOW", "MED", "HIGH"][priority]
                        color: ["", "#28a745", "#fd7e14", "#dc3545"][priority]
                        font.bold: true
                    }
                    Button {
                        text: "✕"
                        onClicked: taskModel.removeTask(index)
                    }
                }
            }
        }
    }
}
```

---

## Signal & Notification Flow Diagram

```
  User clicks "Add" in QML
       │
       ▼
  taskModel.addTask("Buy milk", 1)   [Q_INVOKABLE — crosses QML/C++ boundary]
       │
       ▼
  beginInsertRows(QModelIndex(), 5, 5)
       │  ── view is now "locked", preparing for new row
       ▼
  m_tasks.append({ "Buy milk", false, 1 })
       │
       ▼
  endInsertRows()
       │  ── view receives rowsInserted(parent, 5, 5)
       ▼
  ListView creates delegate for row 5
       │  calls data(index(5,0), TitleRole)    → "Buy milk"
       │  calls data(index(5,0), DoneRole)     → false
       │  calls data(index(5,0), PriorityRole) → 1
       ▼
  New row appears on screen

  ─────────────────────────────────────────────────────────────────

  User clicks CheckBox (row 2)
       │
       ▼
  taskModel.toggleDone(2)
       │
       ▼
  m_tasks[2].done = true
       │
       ▼
  emit dataChanged( index(2,0), index(2,0), { DoneRole } )
       │  ── only row 2, only the "done" role
       ▼
  Delegate for row 2 re-reads:
       │  data(index(2,0), DoneRole) → true
       ▼
  CheckBox checked, text gets strikeout — nothing else repaints
```

---

## Common Pitfalls

### 1. Forgetting `beginInsertRows` / `endInsertRows`

```cpp
// ❌ WRONG — view never knows rows were added
m_data.append(item);

// ✅ CORRECT
beginInsertRows(QModelIndex(), m_data.size(), m_data.size());
m_data.append(item);
endInsertRows();
```

### 2. Mutating data without emitting `dataChanged`

```cpp
// ❌ WRONG — internal state changes, view shows stale data
m_data[row].title = "New title";

// ✅ CORRECT
m_data[row].title = "New title";
const QModelIndex idx = index(row, 0);
emit dataChanged(idx, idx, { TitleRole });
```

### 3. Using `reset()` for every update

```cpp
// ❌ INEFFICIENT — resets entire view, loses scroll position, selection, animations
beginResetModel();
m_data = newData;
endResetModel();

// ✅ BETTER — use targeted signals; reserve reset for wholesale data replacement
```

### 4. Roles starting below `Qt::UserRole`

```cpp
// ❌ WRONG — conflicts with Qt built-in roles (DisplayRole=0, EditRole=2, ...)
enum Roles { NameRole = 0 };

// ✅ CORRECT — always offset from Qt::UserRole
enum Roles { NameRole = Qt::UserRole + 1 };
```

### 5. Not guarding `rowCount` against a valid parent

```cpp
// ❌ Missing guard — may confuse tree-aware consumers
int rowCount(const QModelIndex &) const override { return m_data.size(); }

// ✅ Correct
int rowCount(const QModelIndex &parent) const override {
    if (parent.isValid()) return 0;
    return m_data.size();
}
```

### 6. Crossing beginInsert and direct append order

```cpp
// ❌ WRONG order — begin must come before the mutation
m_data.append(item);                          // mutate first  ← WRONG
beginInsertRows(QModelIndex(), pos, pos);     // notify after  ← WRONG
endInsertRows();

// ✅ CORRECT order
beginInsertRows(QModelIndex(), pos, pos);     // notify first
m_data.append(item);                          // then mutate
endInsertRows();                              // then close
```

---

## Summary

| Concept | Key Method / Signal | Purpose |
|---|---|---|
| **Role mapping** | `roleNames()` | Maps `int` role IDs to QML property name strings |
| **Row count** | `rowCount()` | Returns current item count; return 0 for valid parents |
| **Data access** | `data(index, role)` | Returns `QVariant` for a given row and role |
| **Writeback** | `setData(index, value, role)` | Lets QML delegates write back to the model |
| **Batch insert** | `beginInsertRows()` + `endInsertRows()` | Wraps any row-addition mutation |
| **Batch remove** | `beginRemoveRows()` + `endRemoveRows()` | Wraps any row-removal mutation |
| **Partial refresh** | `emit dataChanged(topLeft, bottomRight, roles)` | Refreshes a cell range without resetting the whole view |
| **Full reset** | `beginResetModel()` + `endResetModel()` | Last resort for wholesale replacement of data |
| **QML exposure** | `setContextProperty()` or `qmlRegisterType()` | Makes the model accessible in QML |
| **Invokable methods** | `Q_INVOKABLE` | Allows QML to call C++ model methods directly |

### Key Takeaways

- Always implement all **three mandatory virtual methods**: `roleNames()`, `rowCount()`, and `data()`.
- Every structural mutation (insert, remove, move) **must be bracketed** by the corresponding `begin` / `end` pair — emitting these signals out of order or not at all causes view corruption.
- Use `dataChanged()` for **in-place value updates** — it is far more efficient than a full model reset because only the affected cells are repainted.
- Keep the **role enum starting at `Qt::UserRole + 1`** to avoid clashing with Qt's own reserved roles.
- Prefer `Q_INVOKABLE` methods over exposing raw `QVector` to QML — it keeps mutation logic in C++ and ensures notification signals are always emitted correctly.
- `setData()` + `Qt::ItemIsEditable` flag enables **two-way binding** — QML delegates can write values back to the model (e.g., a `CheckBox` toggling a boolean role).