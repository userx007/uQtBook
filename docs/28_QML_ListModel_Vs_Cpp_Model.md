# 28. QML ListModel vs. C++ Model


- **Overview** — ASCII architecture diagram showing the two model layers feeding QML views
- **QML ListModel** — inline static data, runtime CRUD via JS API, and `WorkerScript` for off-thread processing, all with full QML examples
- **Performance ceiling** — ASCII diagram of `ListModel`'s internal JS heap layout, a complexity comparison table, and a concrete benchmark QML snippet that reveals the 800–2500 ms UI-thread block for 10k items
- **C++ QAbstractListModel** — the full `ContactModel` example (header + implementation) covering `rowCount`, `data`, `roleNames`, `beginInsertRows`, `dataChanged`, and bulk reset
- **Roles** — ASCII diagram showing role resolution from QML property name → integer key → `data()` call; plus an editable model with `setData()` and `flags()`
- **QSortFilterProxyModel** — ASCII proxy chain diagram, a custom `ContactProxyModel` with text + group filtering and locale-aware sorting, and the matching QML search UI
- **Migration strategy** — a phased roadmap diagram, a step-by-step checklist in ASCII box art, and a before/after code pair showing how matching `roleNames()` keys to former `ListElement` property names means **zero QML delegate changes**
- **Async loading** — ASCII thread diagram + full `AsyncProductModel` using `QtConcurrent::run()` and `QFutureWatcher`, with a QML loading spinner view
- **Decision guide** — ASCII flowchart + comparison table covering items count, memory, testability, type safety, and sorting/filtering
- **Summary** — concise prose with the canonical migration rule


> **Topic:** When to use declarative `ListModel` for simple/prototype data, its performance ceiling,
> and migration strategies to C++ backed models.

---

## Table of Contents

1. [Overview](#overview)
2. [QML ListModel — Declarative Approach](#qml-listmodel--declarative-approach)
3. [Performance Ceiling of ListModel](#performance-ceiling-of-listmodel)
4. [C++ Backend Models](#c-backend-models)
5. [QAbstractListModel — The Foundation](#qabstractlistmodel--the-foundation)
6. [Roles and Role Names](#roles-and-role-names)
7. [Sorting and Filtering with QSortFilterProxyModel](#sorting-and-filtering-with-qsortfilterproxymodel)
8. [Migration Strategy: ListModel → C++ Model](#migration-strategy-listmodel--c-model)
9. [Advanced: Async Data Loading in C++ Models](#advanced-async-data-loading-in-c-models)
10. [Decision Guide](#decision-guide)
11. [Summary](#summary)

---

## Overview

Qt's QML engine provides two fundamentally different ways to supply list data to views such as
`ListView`, `GridView`, and `Repeater`:

```
  ┌─────────────────────────────────────────────────────────────┐
  │                     QML View Layer                          │
  │   ┌──────────────┐   ┌──────────────┐   ┌──────────────┐   │
  │   │  ListView    │   │  GridView    │   │  Repeater    │   │
  │   └──────┬───────┘   └──────┬───────┘   └──────┬───────┘   │
  └──────────┼─────────────────┼─────────────────┼────────────┘
             │    model prop.  │                 │
   ┌─────────▼─────────────────▼─────────────────▼──────────┐
   │                    Model Layer                          │
   │                                                         │
   │   ┌─────────────────┐       ┌────────────────────────┐  │
   │   │  QML ListModel  │  OR   │   C++ QAbstractModel   │  │
   │   │  (declarative)  │       │   (QAbstractListModel) │  │
   │   └─────────────────┘       └────────────────────────┘  │
   └─────────────────────────────────────────────────────────┘
```

The choice between these two approaches has significant implications for **scalability**,
**performance**, **testability**, and **maintainability**.

---

## QML ListModel — Declarative Approach

`ListModel` is a dynamic list defined entirely in QML. It is ideal for:

- Rapid prototyping and UI mocking
- Static or near-static data sets (e.g. navigation menus, settings options)
- Small data sets (typically fewer than a few hundred items)
- Situations where a C++ backend is not yet available

### 2.1 Inline Static Data

```qml
// contacts.qml  — fully declarative, no C++ required
import QtQuick 2.15
import QtQuick.Controls 2.15

ListView {
    width: 400
    height: 600

    model: ListModel {
        id: contactsModel

        ListElement { name: "Alice Müller";  phone: "+49 201 123456"; group: "Work"    }
        ListElement { name: "Bob Schmidt";   phone: "+49 30 654321";  group: "Friends" }
        ListElement { name: "Carol Wagner";  phone: "+49 89 987654";  group: "Family"  }
    }

    delegate: ItemDelegate {
        width: ListView.view.width
        text: name + " · " + phone
    }
}
```

### 2.2 Dynamic Manipulation at Runtime

`ListModel` exposes a JavaScript API for full CRUD operations at runtime:

```qml
// dynamic_list.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    visible: true
    width: 480
    height: 640
    title: "Dynamic ListModel Demo"

    ListModel {
        id: taskModel
        ListElement { task: "Buy groceries"; done: false }
        ListElement { task: "Read Qt docs";  done: false }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12
        spacing: 8

        ListView {
            id: taskList
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: taskModel
            clip: true

            delegate: RowLayout {
                width: ListView.view.width
                CheckBox {
                    checked: model.done
                    onToggled: taskModel.setProperty(index, "done", checked)
                }
                Label { text: model.task; Layout.fillWidth: true }
                Button {
                    text: "✕"
                    onClicked: taskModel.remove(index)   // O(n) re-index!
                }
            }
        }

        RowLayout {
            TextField {
                id: inputField
                Layout.fillWidth: true
                placeholderText: "New task…"
            }
            Button {
                text: "Add"
                onClicked: {
                    if (inputField.text.length > 0) {
                        // append() always triggers dataChanged for the new row only
                        taskModel.append({ task: inputField.text, done: false })
                        inputField.clear()
                    }
                }
            }
        }
    }
}
```

### 2.3 ListModel JavaScript Workers (WorkerScript)

For heavier off-thread processing with `ListModel`, Qt provides `WorkerScript`:

```qml
// worker_list.qml
import QtQuick 2.15

ListModel { id: myModel }

WorkerScript {
    id: worker
    source: "dataworker.js"

    onMessage: function(msg) {
        // msg.items populated by the worker thread
        if (msg.action === "loaded") {
            myModel.clear()
            // WorkerScript uses a thread-safe ListModel copy
        }
    }
}

// Trigger load
Component.onCompleted: worker.sendMessage({ action: "load", url: "data.json" })
```

```javascript
// dataworker.js  — runs in a separate thread
WorkerScript.onMessage = function(msg) {
    if (msg.action === "load") {
        // Simulate async fetch; in real use: XMLHttpRequest
        var items = [
            { name: "Item A", value: 1 },
            { name: "Item B", value: 2 }
        ]
        // Pass data back; ListModel is automatically synced
        WorkerScript.sendMessage({ action: "loaded", items: items })
    }
}
```

---

## Performance Ceiling of ListModel

### 3.1 Internal Storage Architecture

```
  ListModel Internal Layout (QML Engine)
  ──────────────────────────────────────
  ┌────────────────────────────────────┐
  │  QV4::ArrayObject  (JS Heap)       │
  │  ┌──────┬──────┬──────┬──────┐    │
  │  │ [0]  │ [1]  │ [2]  │ [3]  │    │  ← each element is a JS object
  │  └──────┴──────┴──────┴──────┘    │
  │     │                             │
  │     ▼  QV4::Object {              │
  │        "name"  → QV4::String      │
  │        "phone" → QV4::String      │
  │        "done"  → QV4::Boolean     │
  │     }                             │
  └────────────────────────────────────┘

  Every property access crosses the C++/JS boundary!
```

### 3.2 Concrete Bottlenecks

| Operation        | ListModel Complexity | C++ QAbstractListModel |
|------------------|----------------------|------------------------|
| `append()`       | O(1) amortized       | O(1)                   |
| `remove(index)`  | O(n) — re-indexing   | O(1) with move support |
| `get(index)`     | JS object alloc      | Direct C++ struct      |
| Property read    | JS boundary crossing | Qt meta-object call    |
| Bulk insert 10k  | ~2–5 s (blocked UI)  | <50 ms (emits ranges)  |
| Sort 10k items   | Manual JS loop       | `std::sort` + proxy    |
| Filter           | Manual JS loop       | `QSortFilterProxyModel`|

### 3.3 Measuring the Boundary — Benchmark Example

```cpp
// benchmark_main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QElapsedTimer>
#include <QDebug>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Benchmark: how long does it take to build a 10,000 item
    // ListModel via JS vs. a C++ model?
    QElapsedTimer timer;
    timer.start();

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/benchmark.qml")));

    qDebug() << "Engine loaded in" << timer.elapsed() << "ms";
    return app.exec();
}
```

```qml
// benchmark.qml — forces ListModel to append 10,000 items on startup
import QtQuick 2.15

Item {
    ListModel { id: bigModel }

    Component.onCompleted: {
        var t = Date.now()
        for (var i = 0; i < 10000; i++) {
            bigModel.append({ index: i, label: "Item " + i, value: Math.random() })
        }
        console.log("ListModel 10k append took:", Date.now() - t, "ms")
        // Typical result on desktop: 800–2500 ms (blocks the UI thread!)
    }
}
```

---

## C++ Backend Models

C++ models expose data through Qt's model/view framework. They bypass the JS engine entirely for
data storage and deliver items to QML through a well-defined role mechanism.

```
  C++ Model / QML Integration Architecture
  ─────────────────────────────────────────

  ┌──────────────────────────────────────────────────────────┐
  │                    QML Engine                            │
  │  ListView { model: cppModel }                            │
  │      │                                                   │
  │      │  data(index, role)     ◄── called per visible     │
  │      │  roleNames()           ◄── called once on attach  │
  │      │  rowCount()            ◄── called on layout       │
  └──────┼───────────────────────────────────────────────────┘
         │  Qt Meta-Object bridge (no JS heap allocation)
  ┌──────▼───────────────────────────────────────────────────┐
  │          QAbstractListModel subclass (C++)               │
  │                                                          │
  │   QVector<MyData> m_data;   ← plain C++ storage         │
  │                                                          │
  │   int rowCount() override                                │
  │   QVariant data(index, role) override                    │
  │   QHash<int,QByteArray> roleNames() override             │
  └──────────────────────────────────────────────────────────┘
```

---

## QAbstractListModel — The Foundation

### 5.1 Minimal Model: ContactModel

```cpp
// contact.h
#pragma once
#include <QString>

struct Contact {
    QString name;
    QString phone;
    QString group;
};
```

```cpp
// contactmodel.h
#pragma once
#include <QAbstractListModel>
#include <QVector>
#include "contact.h"

class ContactModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(int count READ rowCount NOTIFY countChanged)

public:
    // Custom roles (must start above Qt::UserRole)
    enum ContactRole {
        NameRole  = Qt::UserRole + 1,
        PhoneRole,
        GroupRole
    };
    Q_ENUM(ContactRole)

    explicit ContactModel(QObject *parent = nullptr);

    // --- QAbstractListModel interface (must override) ---
    int      rowCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int, QByteArray> roleNames() const override;

    // --- Mutation API exposed to QML ---
    Q_INVOKABLE void addContact(const QString &name,
                                const QString &phone,
                                const QString &group);
    Q_INVOKABLE void removeContact(int row);
    Q_INVOKABLE void updatePhone(int row, const QString &newPhone);

    // Efficient bulk load from C++ (no per-item signals)
    void setContacts(const QVector<Contact> &contacts);

signals:
    void countChanged();

private:
    QVector<Contact> m_contacts;
};
```

```cpp
// contactmodel.cpp
#include "contactmodel.h"

ContactModel::ContactModel(QObject *parent)
    : QAbstractListModel(parent)
{}

int ContactModel::rowCount(const QModelIndex &parent) const
{
    if (parent.isValid())    // flat list: root items only
        return 0;
    return m_contacts.size();
}

QVariant ContactModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_contacts.size())
        return {};

    const Contact &c = m_contacts.at(index.row());
    switch (role) {
    case NameRole:  return c.name;
    case PhoneRole: return c.phone;
    case GroupRole: return c.group;
    default:        return {};
    }
}

QHash<int, QByteArray> ContactModel::roleNames() const
{
    // Keys here become property names in QML delegates
    return {
        { NameRole,  "name"  },
        { PhoneRole, "phone" },
        { GroupRole, "group" }
    };
}

// ── Mutations ──────────────────────────────────────────────────────────────

void ContactModel::addContact(const QString &name,
                              const QString &phone,
                              const QString &group)
{
    const int row = m_contacts.size();
    beginInsertRows(QModelIndex(), row, row);  // ← MUST bracket mutations
    m_contacts.append({ name, phone, group });
    endInsertRows();                           // ← triggers ListView update
    emit countChanged();
}

void ContactModel::removeContact(int row)
{
    if (row < 0 || row >= m_contacts.size())
        return;
    beginRemoveRows(QModelIndex(), row, row);
    m_contacts.removeAt(row);
    endRemoveRows();
    emit countChanged();
}

void ContactModel::updatePhone(int row, const QString &newPhone)
{
    if (row < 0 || row >= m_contacts.size())
        return;
    m_contacts[row].phone = newPhone;
    // dataChanged() only invalidates the affected cell — very efficient
    const QModelIndex idx = index(row, 0);
    emit dataChanged(idx, idx, { PhoneRole });
}

void ContactModel::setContacts(const QVector<Contact> &contacts)
{
    // Bulk reset: single beginResetModel / endResetModel pair
    beginResetModel();
    m_contacts = contacts;
    endResetModel();
    emit countChanged();
}
```

### 5.2 Registering with QML and Using the Model

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "contactmodel.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Option A: register as a type (instantiable from QML)
    qmlRegisterType<ContactModel>("com.example", 1, 0, "ContactModel");

    // Option B: expose a pre-populated instance via context property
    ContactModel globalContacts;
    globalContacts.setContacts({
        { "Alice Müller",  "+49 201 123456", "Work"    },
        { "Bob Schmidt",   "+49 30 654321",  "Friends" },
        { "Carol Wagner",  "+49 89 987654",  "Family"  },
    });

    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("contactsModel", &globalContacts);
    engine.load(QUrl(QStringLiteral("qrc:/contacts.qml")));
    return app.exec();
}
```

```qml
// contacts.qml — consuming the C++ model
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15
import com.example 1.0            // if using Option A

ApplicationWindow {
    visible: true
    width: 480; height: 640
    title: "Contacts (" + contactsModel.count + ")"

    ListView {
        anchors.fill: parent
        model: contactsModel          // ← the C++ model via context property

        delegate: ItemDelegate {
            width: ListView.view.width
            contentItem: ColumnLayout {
                spacing: 2
                Label { text: model.name;  font.bold: true }   // role "name"
                Label { text: model.phone; font.pixelSize: 12; color: "#666" }
            }
            onClicked: contactsModel.removeContact(index)
        }
    }
}
```

---

## Roles and Role Names

Roles are the contract between the C++ model and the QML delegate. Understanding them is essential
for correct integration.

```
  Role Resolution (per delegate instantiation)
  ─────────────────────────────────────────────

  QML delegate: { text: model.name }
                         │
                         │  QML engine looks up "name"
                         ▼
             roleNames() → { NameRole: "name" }
                         │
                         │  resolves to integer key NameRole
                         ▼
           data(index, NameRole) → QVariant("Alice Müller")
                         │
                         ▼
                  text: "Alice Müller"
```

### 6.1 Editable Model with setData()

```cpp
// editablemodel.h  (extends ContactModel concept)
bool setData(const QModelIndex &index,
             const QVariant &value,
             int role) override;

Qt::ItemFlags flags(const QModelIndex &index) const override;
```

```cpp
// editablemodel.cpp
Qt::ItemFlags EditableModel::flags(const QModelIndex &index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable;
}

bool EditableModel::setData(const QModelIndex &index,
                            const QVariant &value,
                            int role)
{
    if (!index.isValid() || index.row() >= m_contacts.size())
        return false;

    Contact &c = m_contacts[index.row()];
    bool changed = false;

    switch (role) {
    case NameRole:
        if (c.name != value.toString()) {
            c.name = value.toString();
            changed = true;
        }
        break;
    case PhoneRole:
        if (c.phone != value.toString()) {
            c.phone = value.toString();
            changed = true;
        }
        break;
    default:
        return false;
    }

    if (changed)
        emit dataChanged(index, index, { role });

    return changed;
}
```

---

## Sorting and Filtering with QSortFilterProxyModel

A `QSortFilterProxyModel` wraps any source model and provides sorting and filtering without
copying or modifying the underlying data.

```
  Proxy Model Chain
  ─────────────────

  ┌─────────────┐     ┌──────────────────────┐     ┌───────────┐
  │ ContactModel│────►│ QSortFilterProxyModel│────►│ ListView  │
  │ (source)    │     │ (sort + filter)       │     │ (QML)     │
  └─────────────┘     └──────────────────────┘     └───────────┘
        ▲                        │
        │                        │  mapToSource(proxyIndex)
        └────────────────────────┘  for mutations
```

### 7.1 Custom Proxy

```cpp
// contactproxymodel.h
#pragma once
#include <QSortFilterProxyModel>

class ContactProxyModel : public QSortFilterProxyModel
{
    Q_OBJECT
    Q_PROPERTY(QString filterText READ filterText
               WRITE setFilterText NOTIFY filterTextChanged)
    Q_PROPERTY(QString groupFilter READ groupFilter
               WRITE setGroupFilter NOTIFY groupFilterChanged)

public:
    explicit ContactProxyModel(QObject *parent = nullptr);

    QString filterText()  const { return m_filterText;  }
    QString groupFilter() const { return m_groupFilter; }

    void setFilterText(const QString &text);
    void setGroupFilter(const QString &group);

signals:
    void filterTextChanged();
    void groupFilterChanged();

protected:
    bool filterAcceptsRow(int sourceRow,
                          const QModelIndex &sourceParent) const override;
    bool lessThan(const QModelIndex &left,
                  const QModelIndex &right) const override;

private:
    QString m_filterText;
    QString m_groupFilter;
};
```

```cpp
// contactproxymodel.cpp
#include "contactproxymodel.h"
#include "contactmodel.h"

ContactProxyModel::ContactProxyModel(QObject *parent)
    : QSortFilterProxyModel(parent)
{
    setDynamicSortFilter(true);
    sort(0, Qt::AscendingOrder);  // sort on column 0 by default
}

void ContactProxyModel::setFilterText(const QString &text)
{
    if (m_filterText == text) return;
    m_filterText = text;
    invalidateFilter();
    emit filterTextChanged();
}

void ContactProxyModel::setGroupFilter(const QString &group)
{
    if (m_groupFilter == group) return;
    m_groupFilter = group;
    invalidateFilter();
    emit groupFilterChanged();
}

bool ContactProxyModel::filterAcceptsRow(int sourceRow,
                                         const QModelIndex &sourceParent) const
{
    const QModelIndex nameIdx = sourceModel()->index(sourceRow, 0, sourceParent);
    const QString name  = sourceModel()->data(nameIdx, ContactModel::NameRole).toString();
    const QString group = sourceModel()->data(nameIdx, ContactModel::GroupRole).toString();

    bool textOk  = m_filterText.isEmpty()  ||
                   name.contains(m_filterText, Qt::CaseInsensitive);
    bool groupOk = m_groupFilter.isEmpty() ||
                   group == m_groupFilter;

    return textOk && groupOk;
}

bool ContactProxyModel::lessThan(const QModelIndex &left,
                                 const QModelIndex &right) const
{
    const QString lName = sourceModel()->data(left,  ContactModel::NameRole).toString();
    const QString rName = sourceModel()->data(right, ContactModel::NameRole).toString();
    return lName.localeAwareCompare(rName) < 0;
}
```

```qml
// filtered_contacts.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    visible: true; width: 480; height: 640
    title: "Filtered Contacts"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 8

        TextField {
            Layout.fillWidth: true
            placeholderText: "Search name…"
            onTextChanged: proxyModel.filterText = text  // 'proxyModel' via context
        }

        ComboBox {
            Layout.fillWidth: true
            model: ["All", "Work", "Friends", "Family"]
            onCurrentTextChanged: {
                proxyModel.groupFilter = (currentText === "All") ? "" : currentText
            }
        }

        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            model: proxyModel
            clip: true
            delegate: ItemDelegate {
                width: ListView.view.width
                text: model.name + "  [" + model.group + "]"
            }
        }
    }
}
```

---

## Migration Strategy: ListModel → C++ Model

When a prototype outgrows `ListModel`, the migration can be done incrementally without rewriting
the entire QML layer.

```
  Migration Roadmap
  ─────────────────

  Phase 1          Phase 2            Phase 3
  ──────────       ──────────────     ────────────────────
  ListModel   ──►  ListModel +    ──►  QAbstractListModel
  (pure QML)       JS worker           (full C++ backend)
                   (off-thread)

  Risk:  Low        Medium              Low (if phased)
  Gain:  0          moderate            Full
```

### 8.1 Step-by-Step Migration Checklist

```
  ┌──────────────────────────────────────────────────────────┐
  │  Migration Checklist                                     │
  │                                                          │
  │  [ ] 1. Audit all ListModel roles (property names)       │
  │  [ ] 2. Create matching C++ struct/class fields          │
  │  [ ] 3. Implement QAbstractListModel subclass            │
  │  [ ] 4. Match roleNames() keys to ListModel prop names   │
  │  [ ] 5. Replace ListModel JS mutations with Q_INVOKABLE  │
  │  [ ] 6. Register model type or expose via context prop   │
  │  [ ] 7. Update QML: remove ListModel, add C++ model ref  │
  │  [ ] 8. Wrap with QSortFilterProxyModel if needed        │
  │  [ ] 9. Add unit tests for C++ model                     │
  │  [✓] Done!                                               │
  └──────────────────────────────────────────────────────────┘
```

### 8.2 Before: QML ListModel (prototype)

```qml
// BEFORE: everything in QML — fine for prototypes
ListModel {
    id: productModel
    ListElement { productId: 1; name: "Widget A"; price: 9.99;  inStock: true  }
    ListElement { productId: 2; name: "Widget B"; price: 14.99; inStock: false }
}

ListView {
    model: productModel
    delegate: ItemDelegate {
        text: name + " — €" + price + (inStock ? "" : " [OUT]")
        onClicked: productModel.remove(index)
    }
}
```

### 8.3 After: C++ Model (production)

```cpp
// product.h  — mirrors the ListElement fields exactly
#pragma once
#include <QString>

struct Product {
    int     productId;
    QString name;
    double  price;
    bool    inStock;
};
```

```cpp
// productmodel.h
#pragma once
#include <QAbstractListModel>
#include <QVector>
#include "product.h"

class ProductModel : public QAbstractListModel
{
    Q_OBJECT
public:
    enum ProductRole {
        ProductIdRole = Qt::UserRole + 1,
        NameRole,           // ← same string "name"  as ListElement role
        PriceRole,          // ← same string "price"
        InStockRole         // ← same string "inStock"
    };

    explicit ProductModel(QObject *parent = nullptr);

    int      rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    Q_INVOKABLE void removeProduct(int row);
    void loadProducts(const QVector<Product> &products);

private:
    QVector<Product> m_products;
};
```

```cpp
// productmodel.cpp
#include "productmodel.h"

ProductModel::ProductModel(QObject *parent) : QAbstractListModel(parent) {}

int ProductModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_products.size();
}

QVariant ProductModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_products.size())
        return {};
    const Product &p = m_products.at(index.row());
    switch (role) {
    case ProductIdRole: return p.productId;
    case NameRole:      return p.name;
    case PriceRole:     return p.price;
    case InStockRole:   return p.inStock;
    default:            return {};
    }
}

QHash<int, QByteArray> ProductModel::roleNames() const
{
    // Key: must match former ListElement property names!
    return {
        { ProductIdRole, "productId" },
        { NameRole,      "name"      },
        { PriceRole,     "price"     },
        { InStockRole,   "inStock"   },
    };
}

void ProductModel::removeProduct(int row)
{
    if (row < 0 || row >= m_products.size()) return;
    beginRemoveRows({}, row, row);
    m_products.removeAt(row);
    endRemoveRows();
}

void ProductModel::loadProducts(const QVector<Product> &products)
{
    beginResetModel();
    m_products = products;
    endResetModel();
}
```

```qml
// AFTER: QML side is almost identical — only "model:" source changes
ListView {
    model: productModel          // ← C++ model via context property
    delegate: ItemDelegate {
        // role names "name", "price", "inStock" unchanged → zero QML edits!
        text: name + " — €" + price + (inStock ? "" : " [OUT]")
        onClicked: productModel.removeProduct(index)
    }
}
```

---

## Advanced: Async Data Loading in C++ Models

For network or database data, loading must be asynchronous to avoid blocking the UI thread.

```
  Async Loading Architecture
  ──────────────────────────

  UI Thread                       Worker Thread
  ─────────────────────           ─────────────────────
  ProductModel::load()
        │
        │  QtConcurrent::run()
        ├──────────────────────►  fetchFromDatabase()
        │                              │
        │   (UI free to render)        │  query SQL / REST
        │                              │
        │  ◄── signal: loaded() ───────┘
        │
  beginResetModel()
  m_products = results
  endResetModel()
```

```cpp
// asyncproductmodel.h
#pragma once
#include <QAbstractListModel>
#include <QFutureWatcher>
#include <QVector>
#include "product.h"

class AsyncProductModel : public QAbstractListModel
{
    Q_OBJECT
    Q_PROPERTY(bool loading READ isLoading NOTIFY loadingChanged)

public:
    explicit AsyncProductModel(QObject *parent = nullptr);

    int      rowCount(const QModelIndex &parent = {}) const override;
    QVariant data(const QModelIndex &index, int role) const override;
    QHash<int, QByteArray> roleNames() const override;

    bool isLoading() const { return m_loading; }

    Q_INVOKABLE void loadAsync();  // call from QML Button

signals:
    void loadingChanged();

private slots:
    void onDataReady();

private:
    static QVector<Product> fetchProducts();   // runs on worker thread

    QVector<Product>              m_products;
    QFutureWatcher<QVector<Product>> m_watcher;
    bool                          m_loading = false;
};
```

```cpp
// asyncproductmodel.cpp
#include "asyncproductmodel.h"
#include <QtConcurrent/QtConcurrent>
#include <QThread>

AsyncProductModel::AsyncProductModel(QObject *parent)
    : QAbstractListModel(parent)
{
    // Wire up the watcher: fires on UI thread when worker finishes
    connect(&m_watcher, &QFutureWatcher<QVector<Product>>::finished,
            this, &AsyncProductModel::onDataReady);
}

void AsyncProductModel::loadAsync()
{
    if (m_loading) return;
    m_loading = true;
    emit loadingChanged();

    // fetchProducts() runs on Qt's thread pool (not UI thread)
    m_watcher.setFuture(QtConcurrent::run(&AsyncProductModel::fetchProducts));
}

void AsyncProductModel::onDataReady()
{
    const QVector<Product> results = m_watcher.result();
    beginResetModel();
    m_products = results;
    endResetModel();

    m_loading = false;
    emit loadingChanged();
}

// Simulates a slow I/O call (replace with real DB/REST logic)
QVector<Product> AsyncProductModel::fetchProducts()
{
    QThread::sleep(2);   // simulate network latency
    return {
        { 1, "Widget A", 9.99,  true  },
        { 2, "Widget B", 14.99, false },
        { 3, "Widget C", 4.49,  true  },
    };
}

int AsyncProductModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_products.size();
}

QVariant AsyncProductModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() || index.row() >= m_products.size()) return {};
    const Product &p = m_products.at(index.row());
    switch (role) {
    case Qt::UserRole + 1: return p.name;
    case Qt::UserRole + 2: return p.price;
    case Qt::UserRole + 3: return p.inStock;
    default: return {};
    }
}

QHash<int, QByteArray> AsyncProductModel::roleNames() const
{
    return { { Qt::UserRole+1, "name" }, { Qt::UserRole+2, "price" },
             { Qt::UserRole+3, "inStock" } };
}
```

```qml
// async_view.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    visible: true; width: 400; height: 500

    BusyIndicator {
        anchors.centerIn: parent
        running: asyncModel.loading    // 'asyncModel' via context property
        visible: running
    }

    ListView {
        anchors.fill: parent
        model: asyncModel
        visible: !asyncModel.loading
        delegate: ItemDelegate {
            width: ListView.view.width
            text: model.name + " — €" + model.price
        }
    }

    footer: Button {
        width: parent.width
        text: asyncModel.loading ? "Loading…" : "Reload"
        enabled: !asyncModel.loading
        onClicked: asyncModel.loadAsync()
    }

    Component.onCompleted: asyncModel.loadAsync()
}
```

---

## Decision Guide

```
  ┌─────────────────────────────────────────────────────────────┐
  │            When to use which model?                         │
  │                                                             │
  │  Start here: How many items? How dynamic is the data?       │
  │                                                             │
  │            < 200 items                  > 200 items         │
  │           ┌──────────────┐             ┌──────────────┐     │
  │           │              │             │              │     │
  │    Static │  ListModel   │   Dynamic   │  C++ Model   │     │
  │    or     │  (QML only)  │   or from   │  (QABL)      │     │
  │    proto  │              │   network/  │              │     │
  │           └──────────────┘   DB/file   └──────────────┘     │
  │                                                             │
  │  Need sorting/filtering?  ──────────────► QSortFilterProxy  │
  │  Need async load?         ──────────────► QtConcurrent      │
  │  Need undo/redo?          ──────────────► Custom C++ stack  │
  │  Need unit tests?         ──────────────► C++ model always  │
  │  Prototype/demo only?     ──────────────► ListModel fine    │
  └─────────────────────────────────────────────────────────────┘
```

| Factor                    | ListModel      | C++ QAbstractListModel  |
|---------------------------|----------------|-------------------------|
| Setup time                | Seconds        | Minutes–Hours           |
| Data from C++/network     | Awkward        | Natural                 |
| Items > 500               | Degraded       | Excellent               |
| Unit testable             | Hard           | Easy (no QML needed)    |
| Type safety               | None (JS)      | Full C++ types          |
| Sorting / filtering       | Manual JS      | QSortFilterProxyModel   |
| Async loading             | WorkerScript   | QtConcurrent            |
| Memory (10k items)        | ~50 MB (JS)    | ~2–5 MB (C++ structs)   |
| QML delegate compatibility| 100%           | 100%                    |

---

## Summary

**QML `ListModel`** is an excellent choice during prototyping and for small, mostly-static data
sets. It allows the entire UI to be developed in QML without any C++ involvement, which speeds up
initial iteration. However, `ListModel` stores every element as a JavaScript object on the QML
engine's heap. This means all property accesses cross the C++/JS boundary, bulk inserts block the
UI thread, and sorting/filtering require manual JavaScript loops — all of which become untenable
beyond a few hundred rows.

**C++ `QAbstractListModel`** is the production-grade solution. By overriding `rowCount()`,
`data()`, and `roleNames()`, a C++ class exposes typed data directly to QML views through Qt's
meta-object system — with no JS heap allocations per row. The `beginInsertRows()` /
`endInsertRows()` and `dataChanged()` signals allow surgical, fine-grained view updates rather than
full redraws. Wrapping with `QSortFilterProxyModel` adds sorting and filtering at near-zero cost.
Async loading via `QtConcurrent::run()` and `QFutureWatcher` keeps the UI thread free during data
retrieval.

**Migration between the two is low-risk** when planned carefully: match `roleNames()` keys to the
former `ListElement` property names, and the QML delegate layer requires zero changes. The C++
model is also trivially unit-testable without any QML at all, improving long-term maintainability.

The canonical decision rule: **start with `ListModel` to prove the UI concept; switch to a C++
model as soon as data comes from an external source, exceeds a few hundred rows, or requires
sorting, filtering, or automated testing.**

---

*Part of the Qt/QML Deep Dive Series — Topic 28 of N*