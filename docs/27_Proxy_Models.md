# 27. Proxy Models (QSortFilterProxyModel)

- **Architecture Overview** — ASCII diagram showing source → proxy → view data flow, including chained proxy index mapping
- **Basic Usage** — `QSortFilterProxyModel` with `setFilterFixedString()` connected to a live search box
- **Custom `filterAcceptsRow()`** — a full `MultiColumnFilterProxy` example filtering by name, price range, in-stock boolean, and date simultaneously
- **Custom `filterAcceptsColumn()`** — hiding specific columns without altering the source model
- **Chaining Proxy Models** — two custom proxies (category filter + text search) stacked before a sort proxy, with ASCII diagrams showing how rows are progressively narrowed
- **Index Mapping** — `mapToSource()` / `mapFromSource()` usage across single and chained proxies
- **QML Exposure** — full `Backend` class with `Q_PROPERTY`, `Q_INVOKABLE` methods, and a QML `ListView` consuming named roles directly from the proxy
- **Performance Patterns** — debounce timer, early-exit ordering in `filterAcceptsRow()`, and a comparison table of strategies
- **Summary** — concise bullet-point recap of all key concepts


## Table of Contents

1. [Introduction](#introduction)
2. [Architecture Overview](#architecture-overview)
3. [Basic QSortFilterProxyModel Usage](#basic-qsortfilterproxymodel-usage)
4. [Custom filterAcceptsRow()](#custom-filteracceptsrow)
5. [Custom filterAcceptsColumn()](#custom-filteracceptscolumn)
6. [Chaining Proxy Models](#chaining-proxy-models)
7. [Dynamic Filtering and Sorting](#dynamic-filtering-and-sorting)
8. [Exposing Proxy Models to QML](#exposing-proxy-models-to-qml)
9. [Performance Considerations](#performance-considerations)
10. [Summary](#summary)

---

## Introduction

Proxy models in Qt provide a powerful mechanism to **transform, filter, and sort** data from a source model without modifying the underlying data. `QSortFilterProxyModel` is the primary proxy model class offered by Qt, sitting between a source model and a view.

The key design principles:

- The **source model** owns the data.
- The **proxy model** presents a transformed view of that data.
- The **view** renders what the proxy exposes.
- Multiple proxies can be **chained** for layered transformations.

This separation of concerns keeps data logic clean and reusable, and is a cornerstone of Qt's Model/View architecture.

---

## Architecture Overview

```
+------------------+       +------------------------+       +------------------+
|   Source Model   |       |   QSortFilterProxy     |       |      View        |
|                  | ----> |                        | ----> |                  |
| QStandardItem-   |       | - filterAcceptsRow()   |       | QTableView       |
| Model /          |       | - filterAcceptsColumn()|       | QListView        |
| QAbstractItem-   |       | - lessThan()           |       | QTreeView        |
| Model            |       | - sort()               |       |                  |
+------------------+       +------------------------+       +------------------+
      ^                              |
      |                              | (index mapping)
      |                    source <-> proxy
      |                    mapToSource()
      |                    mapFromSource()
      +------------------------------+

Chained Proxy Example:
+----------+     +------------------+     +------------------+     +-------+
|  Source  | --> | FilterProxyModel | --> | SortProxyModel   | --> | View  |
|  Model   |     | (custom filter)  |     | (custom sort)    |     |       |
+----------+     +------------------+     +------------------+     +-------+

Index Space Mapping:
  Source row 0  --> FilterProxy row 0  --> SortProxy row 2
  Source row 1  --> [filtered out]
  Source row 2  --> FilterProxy row 1  --> SortProxy row 0
  Source row 3  --> FilterProxy row 2  --> SortProxy row 1
```

---

## Basic QSortFilterProxyModel Usage

The simplest usage requires only connecting a source model and setting filter/sort parameters.

### Example: Simple Text Filter on a QStandardItemModel

```cpp
// main.cpp
#include <QApplication>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QListView>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>
#include <QWidget>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // 1. Create the source model and populate it
    QStandardItemModel sourceModel;
    QStringList fruits = {"Apple", "Apricot", "Banana", "Blueberry",
                          "Cherry", "Cranberry", "Date", "Fig",
                          "Grape", "Grapefruit", "Kiwi", "Lemon"};
    for (const QString &fruit : fruits) {
        sourceModel.appendRow(new QStandardItem(fruit));
    }

    // 2. Create and configure the proxy model
    QSortFilterProxyModel proxy;
    proxy.setSourceModel(&sourceModel);
    proxy.setFilterCaseSensitivity(Qt::CaseInsensitive);
    proxy.setSortCaseSensitivity(Qt::CaseInsensitive);

    // 3. Optionally set the column to filter on (default is 0)
    proxy.setFilterKeyColumn(0);

    // 4. Set up the view to display the proxy
    QListView view;
    view.setModel(&proxy);

    // 5. Wire up a search field
    QLineEdit searchBox;
    searchBox.setPlaceholderText("Filter fruits...");

    QObject::connect(&searchBox, &QLineEdit::textChanged,
                     &proxy, &QSortFilterProxyModel::setFilterFixedString);

    // Layout
    QWidget window;
    QVBoxLayout *layout = new QVBoxLayout(&window);
    layout->addWidget(&searchBox);
    layout->addWidget(&view);
    window.setWindowTitle("Basic Proxy Filter");
    window.resize(300, 400);
    window.show();

    return app.exec();
}
```

```
Runtime behaviour (typing "gr"):

Source Model          Proxy (filtered)       View
+------------+        +-------------+        +-------------+
| Apple      |        | Grape       |        | Grape       |
| Apricot    |  --->  | Grapefruit  |  --->  | Grapefruit  |
| Banana     |        +-------------+        +-------------+
| Blueberry  |
| Cherry     |
| Cranberry  |
| Date       |
| Fig        |
| Grape      | <-- passes filter
| Grapefruit | <-- passes filter
| Kiwi       |
| Lemon      |
+------------+
```

### Sorting

Enable interactive column sorting on a `QTableView`:

```cpp
QTableView tableView;
tableView.setModel(&proxy);
tableView.setSortingEnabled(true);   // Clicking headers triggers proxy sort
proxy.sort(0, Qt::AscendingOrder);   // Initial sort: column 0, ascending
```

---

## Custom filterAcceptsRow()

Override `filterAcceptsRow()` to implement logic that the built-in string filter cannot handle — multi-column conditions, type-based rules, date ranges, or any custom predicate.

### Class Declaration

```cpp
// multicolumnfilterproxy.h
#pragma once

#include <QSortFilterProxyModel>
#include <QDate>

class MultiColumnFilterProxy : public QSortFilterProxyModel
{
    Q_OBJECT

public:
    explicit MultiColumnFilterProxy(QObject *parent = nullptr);

    void setMinPrice(double price);
    void setMaxPrice(double price);
    void setNameFilter(const QString &name);
    void setInStockOnly(bool inStockOnly);
    void setMinDate(const QDate &date);

protected:
    // The key override
    bool filterAcceptsRow(int sourceRow,
                          const QModelIndex &sourceParent) const override;

    // Optional: override column visibility
    bool filterAcceptsColumn(int sourceColumn,
                             const QModelIndex &sourceParent) const override;

    // Optional: override comparison for sorting
    bool lessThan(const QModelIndex &left,
                  const QModelIndex &right) const override;

private:
    double  m_minPrice   = 0.0;
    double  m_maxPrice   = 1e9;
    QString m_nameFilter;
    bool    m_inStockOnly = false;
    QDate   m_minDate;
};
```

### Implementation

```cpp
// multicolumnfilterproxy.cpp
#include "multicolumnfilterproxy.h"
#include <QDate>

// Column indices in the source model
enum Column {
    COL_NAME     = 0,
    COL_PRICE    = 1,
    COL_IN_STOCK = 2,
    COL_DATE     = 3
};

MultiColumnFilterProxy::MultiColumnFilterProxy(QObject *parent)
    : QSortFilterProxyModel(parent)
{}

void MultiColumnFilterProxy::setMinPrice(double price) {
    m_minPrice = price;
    invalidateFilter();   // <-- IMPORTANT: triggers re-evaluation
}

void MultiColumnFilterProxy::setMaxPrice(double price) {
    m_maxPrice = price;
    invalidateFilter();
}

void MultiColumnFilterProxy::setNameFilter(const QString &name) {
    m_nameFilter = name;
    invalidateFilter();
}

void MultiColumnFilterProxy::setInStockOnly(bool inStockOnly) {
    m_inStockOnly = inStockOnly;
    invalidateFilter();
}

void MultiColumnFilterProxy::setMinDate(const QDate &date) {
    m_minDate = date;
    invalidateFilter();
}

// -----------------------------------------------------------------------
// The heart of the proxy: return true to SHOW the row, false to HIDE it.
// -----------------------------------------------------------------------
bool MultiColumnFilterProxy::filterAcceptsRow(
        int sourceRow, const QModelIndex &sourceParent) const
{
    auto idx = [&](int col) {
        return sourceModel()->index(sourceRow, col, sourceParent);
    };

    // --- 1. Name filter (case-insensitive substring) ---
    if (!m_nameFilter.isEmpty()) {
        QString name = sourceModel()->data(idx(COL_NAME)).toString();
        if (!name.contains(m_nameFilter, Qt::CaseInsensitive))
            return false;
    }

    // --- 2. Price range filter ---
    double price = sourceModel()->data(idx(COL_PRICE)).toDouble();
    if (price < m_minPrice || price > m_maxPrice)
        return false;

    // --- 3. In-stock filter ---
    if (m_inStockOnly) {
        bool inStock = sourceModel()->data(idx(COL_IN_STOCK)).toBool();
        if (!inStock)
            return false;
    }

    // --- 4. Date filter ---
    if (m_minDate.isValid()) {
        QDate rowDate = sourceModel()->data(idx(COL_DATE)).toDate();
        if (rowDate < m_minDate)
            return false;
    }

    return true;  // All conditions passed — show the row
}

// -----------------------------------------------------------------------
// Custom sort: sort prices numerically, dates chronologically, etc.
// -----------------------------------------------------------------------
bool MultiColumnFilterProxy::lessThan(
        const QModelIndex &left, const QModelIndex &right) const
{
    if (left.column() == COL_PRICE) {
        double l = sourceModel()->data(left).toDouble();
        double r = sourceModel()->data(right).toDouble();
        return l < r;
    }
    if (left.column() == COL_DATE) {
        QDate l = sourceModel()->data(left).toDate();
        QDate r = sourceModel()->data(right).toDate();
        return l < r;
    }
    // Fallback to base class (string comparison)
    return QSortFilterProxyModel::lessThan(left, right);
}
```

### Usage

```cpp
// In your widget or main:
auto *proxy = new MultiColumnFilterProxy(this);
proxy->setSourceModel(productModel);

tableView->setModel(proxy);
tableView->setSortingEnabled(true);

// Connect UI controls to the proxy setters
connect(nameEdit,   &QLineEdit::textChanged,
        proxy,      &MultiColumnFilterProxy::setNameFilter);

connect(inStockBox, &QCheckBox::toggled,
        proxy,      &MultiColumnFilterProxy::setInStockOnly);

connect(minSpin,    QOverload<double>::of(&QDoubleSpinBox::valueChanged),
        proxy,      &MultiColumnFilterProxy::setMinPrice);
```

---

## Custom filterAcceptsColumn()

Hide specific columns without changing the source model:

```cpp
bool MultiColumnFilterProxy::filterAcceptsColumn(
        int sourceColumn, const QModelIndex &/*sourceParent*/) const
{
    // Hide the internal ID column (column 4) from the view
    static const QSet<int> hiddenColumns = {4, 7};
    return !hiddenColumns.contains(sourceColumn);
}
```

---

## Chaining Proxy Models

Multiple proxies can be stacked. Each takes the previous proxy as its source model.

```
Source Data → FilterProxy → SearchProxy → SortProxy → View
```

### Example: Filter by Category, then by Search Text, then Sort

```cpp
// chainingexample.h
#pragma once

#include <QSortFilterProxyModel>

// Proxy 1: filter by category
class CategoryFilterProxy : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    explicit CategoryFilterProxy(QObject *parent = nullptr)
        : QSortFilterProxyModel(parent) {}

    void setCategory(const QString &cat) {
        m_category = cat;
        invalidateFilter();
    }

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override {
        if (m_category.isEmpty()) return true;
        QModelIndex idx = sourceModel()->index(row, COL_CATEGORY, parent);
        return sourceModel()->data(idx).toString() == m_category;
    }

private:
    QString m_category;
    static constexpr int COL_CATEGORY = 2;
};

// Proxy 2: full-text search across name and description columns
class SearchProxy : public QSortFilterProxyModel
{
    Q_OBJECT
public:
    explicit SearchProxy(QObject *parent = nullptr)
        : QSortFilterProxyModel(parent) {}

    void setSearchText(const QString &text) {
        m_search = text;
        invalidateFilter();
    }

protected:
    bool filterAcceptsRow(int row, const QModelIndex &parent) const override {
        if (m_search.isEmpty()) return true;
        auto src = sourceModel();
        // Search across name (col 0) and description (col 1)
        for (int col : {0, 1}) {
            QString val = src->data(src->index(row, col, parent)).toString();
            if (val.contains(m_search, Qt::CaseInsensitive))
                return true;
        }
        return false;
    }

private:
    QString m_search;
};
```

### Wiring Chained Proxies

```cpp
// In the widget constructor:

// Source model (e.g. loaded from database or file)
m_sourceModel = new QStandardItemModel(this);
populateModel(m_sourceModel);

// Layer 1: category filter on top of source
m_categoryProxy = new CategoryFilterProxy(this);
m_categoryProxy->setSourceModel(m_sourceModel);

// Layer 2: text search on top of category filter
m_searchProxy = new SearchProxy(this);
m_searchProxy->setSourceModel(m_categoryProxy);   // <-- chains here

// Layer 3: sortable proxy on top of search
m_sortProxy = new QSortFilterProxyModel(this);
m_sortProxy->setSourceModel(m_searchProxy);       // <-- chains here
m_sortProxy->sort(0, Qt::AscendingOrder);

// View uses the final proxy
m_tableView->setModel(m_sortProxy);
m_tableView->setSortingEnabled(true);

// Connect controls
connect(m_categoryCombo, &QComboBox::currentTextChanged,
        m_categoryProxy, &CategoryFilterProxy::setCategory);

connect(m_searchEdit, &QLineEdit::textChanged,
        m_searchProxy, &SearchProxy::setSearchText);
```

```
Chained Model State Example (12 products):

Source (12 rows)
  +----+-------------+----------+--------+
  | ID | Name        | Category | Price  |
  +----+-------------+----------+--------+
  |  1 | Widget Pro  | Tools    | 29.99  |
  |  2 | Gadget Plus | Gadgets  | 49.99  |
  |  3 | Widget Lite | Tools    |  9.99  |
  |  4 | Super Gizmo | Gadgets  | 99.99  |
  | .. | ...         | ...      | ...    |
  +----+-------------+----------+--------+

After CategoryFilterProxy (category = "Tools"):
  +----+-------------+----------+--------+
  |  1 | Widget Pro  | Tools    | 29.99  |
  |  3 | Widget Lite | Tools    |  9.99  |
  | .. | (tools..)   | Tools    | ...    |
  +----+-------------+----------+--------+

After SearchProxy (search = "Pro"):
  +----+-------------+----------+--------+
  |  1 | Widget Pro  | Tools    | 29.99  |
  +----+-------------+----------+--------+

After SortProxy (sort by Price asc):
  (same 1 row, sorted within the result set)
```

---

## Dynamic Filtering and Sorting

### Invalidating Efficiently

Calling `invalidateFilter()` re-evaluates only the filter. `invalidate()` re-evaluates both filter and sort — slower. Prefer `invalidateFilter()` unless sort order depends on the same changed data.

```cpp
void MyProxy::setThreshold(int value) {
    m_threshold = value;
    invalidateFilter();  // Only re-run filterAcceptsRow()
}

void MyProxy::setSortRole(int role) {
    m_customSortRole = role;
    invalidate();       // Re-run both filter AND sort
}
```

### Index Mapping Between Source and Proxy

When you have a `QModelIndex` from one layer, use the mapping functions to cross layers:

```cpp
// Source index → proxy index (to select the row in the view)
QModelIndex sourceIdx  = m_sourceModel->index(3, 0);
QModelIndex proxyIdx   = m_proxy->mapFromSource(sourceIdx);
if (proxyIdx.isValid()) {
    m_view->selectionModel()->setCurrentIndex(
        proxyIdx, QItemSelectionModel::Select | QItemSelectionModel::Rows);
}

// Proxy index → source index (to get the real data row)
QModelIndex selected   = m_view->currentIndex();
QModelIndex sourceReal = m_proxy->mapToSource(selected);
int sourceRow          = sourceReal.row();
```

### Chained mapping: proxy → proxy → source

```cpp
// When proxies are chained: view uses m_sortProxy which is on m_searchProxy
// which is on m_categoryProxy which is on m_sourceModel.

QModelIndex viewIdx       = m_tableView->currentIndex();
QModelIndex afterSort     = m_sortProxy->mapToSource(viewIdx);
QModelIndex afterSearch   = m_searchProxy->mapToSource(afterSort);
QModelIndex afterCategory = m_categoryProxy->mapToSource(afterSearch);
// afterCategory is now a valid index in m_sourceModel
int realRow = afterCategory.row();
```

---

## Exposing Proxy Models to QML

Proxy models can be registered and exposed to QML via `Q_PROPERTY` or `setContextProperty`, allowing QML views to consume them directly.

### C++ Side: Registering the Proxy

```cpp
// backend.h
#pragma once
#include <QObject>
#include <QSortFilterProxyModel>
#include <QStandardItemModel>

class Backend : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QSortFilterProxyModel* model READ model CONSTANT)
    Q_PROPERTY(int count READ count NOTIFY countChanged)

public:
    explicit Backend(QObject *parent = nullptr);

    QSortFilterProxyModel *model() const { return m_proxy; }
    int count() const { return m_proxy->rowCount(); }

    Q_INVOKABLE void setFilter(const QString &text);
    Q_INVOKABLE void setSortAscending(bool ascending);
    Q_INVOKABLE QVariantMap itemAt(int proxyRow) const;

signals:
    void countChanged();

private:
    QStandardItemModel    *m_source;
    QSortFilterProxyModel *m_proxy;
};
```

```cpp
// backend.cpp
#include "backend.h"

Backend::Backend(QObject *parent)
    : QObject(parent)
    , m_source(new QStandardItemModel(this))
    , m_proxy(new QSortFilterProxyModel(this))
{
    // Define roles so QML can access data by name
    m_source->setItemRoleNames({
        {Qt::DisplayRole,    "display"},
        {Qt::UserRole + 1,   "name"},
        {Qt::UserRole + 2,   "price"},
        {Qt::UserRole + 3,   "category"}
    });

    // Populate source
    auto addItem = [&](const QString &name, double price, const QString &cat) {
        auto *item = new QStandardItem(name);
        item->setData(name,  Qt::UserRole + 1);
        item->setData(price, Qt::UserRole + 2);
        item->setData(cat,   Qt::UserRole + 3);
        m_source->appendRow(item);
    };

    addItem("Widget Pro",  29.99, "Tools");
    addItem("Gadget Plus", 49.99, "Gadgets");
    addItem("Widget Lite",  9.99, "Tools");
    addItem("Super Gizmo", 99.99, "Gadgets");

    m_proxy->setSourceModel(m_source);
    m_proxy->setFilterRole(Qt::UserRole + 1);        // filter on 'name'
    m_proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);

    // Emit countChanged whenever the proxy's layout changes
    connect(m_proxy, &QSortFilterProxyModel::rowsInserted,
            this, &Backend::countChanged);
    connect(m_proxy, &QSortFilterProxyModel::rowsRemoved,
            this, &Backend::countChanged);
    connect(m_proxy, &QSortFilterProxyModel::modelReset,
            this, &Backend::countChanged);
}

void Backend::setFilter(const QString &text) {
    m_proxy->setFilterFixedString(text);
    emit countChanged();
}

void Backend::setSortAscending(bool ascending) {
    m_proxy->sort(0, ascending ? Qt::AscendingOrder : Qt::DescendingOrder);
}

QVariantMap Backend::itemAt(int proxyRow) const {
    QModelIndex idx = m_proxy->index(proxyRow, 0);
    return {
        {"name",     m_proxy->data(idx, Qt::UserRole + 1)},
        {"price",    m_proxy->data(idx, Qt::UserRole + 2)},
        {"category", m_proxy->data(idx, Qt::UserRole + 3)}
    };
}
```

### Registering with QML Engine

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "backend.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    Backend backend;

    QQmlApplicationEngine engine;
    // Expose the backend object to QML
    engine.rootContext()->setContextProperty("backend", &backend);

    engine.load(QUrl("qrc:/main.qml"));
    return app.exec();
}
```

### QML Side: Consuming the Proxy

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    visible: true
    width: 480
    height: 640
    title: "Proxy Model in QML"

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 8
        spacing: 8

        // --- Filter bar ---
        RowLayout {
            TextField {
                id: searchField
                Layout.fillWidth: true
                placeholderText: "Search..."
                onTextChanged: backend.setFilter(text)
            }

            Button {
                text: "A→Z"
                checkable: true
                onCheckedChanged: backend.setSortAscending(!checked)
            }
        }

        // --- Result count ---
        Label {
            text: "Showing " + backend.count + " items"
            font.italic: true
        }

        // --- ListView bound to the proxy model ---
        ListView {
            Layout.fillWidth: true
            Layout.fillHeight: true
            clip: true

            // Directly use the proxy model exposed via Q_PROPERTY
            model: backend.model

            delegate: ItemDelegate {
                width: ListView.view.width
                contentItem: RowLayout {
                    Label {
                        // 'name' role maps to Qt::UserRole+1
                        text: model.name
                        font.bold: true
                        Layout.fillWidth: true
                    }
                    Label {
                        text: "$" + model.price.toFixed(2)
                        color: "#2a7"
                    }
                    Label {
                        text: model.category
                        color: "#888"
                        font.pixelSize: 11
                    }
                }
            }
        }
    }
}
```

---

## Performance Considerations

| Scenario | Recommendation |
|----------|---------------|
| Large datasets (>10k rows) | Override `filterAcceptsRow()` to exit early on first failing condition |
| Frequent filter updates (typing) | Debounce with a `QTimer` (150–300 ms) |
| Expensive data retrieval | Cache computed values in `lessThan()` and `filterAcceptsRow()` |
| Deep proxy chains | Limit to 2–3 proxies; each layer adds indirection overhead |
| Read-only views | Use `Qt::ItemIsEnabled` role checks to avoid unnecessary edits |

### Debounce Pattern

```cpp
// In your widget:
m_filterTimer = new QTimer(this);
m_filterTimer->setSingleShot(true);
m_filterTimer->setInterval(250);  // 250ms debounce

connect(m_searchEdit, &QLineEdit::textChanged,
        m_filterTimer, QOverload<>::of(&QTimer::start));

connect(m_filterTimer, &QTimer::timeout, this, [this]() {
    m_proxy->setNameFilter(m_searchEdit->text());
});
```

### Early-Exit in filterAcceptsRow()

```cpp
bool MyProxy::filterAcceptsRow(int row, const QModelIndex &parent) const
{
    // Put the cheapest / most selective checks FIRST
    // so expensive checks are only reached when necessary

    // 1. Cheap: boolean flag check
    if (m_activeOnly) {
        bool active = sourceModel()->data(
            sourceModel()->index(row, COL_ACTIVE, parent)).toBool();
        if (!active) return false;   // Early exit
    }

    // 2. Medium: string comparison
    if (!m_nameFilter.isEmpty()) {
        QString name = sourceModel()->data(
            sourceModel()->index(row, COL_NAME, parent)).toString();
        if (!name.contains(m_nameFilter, Qt::CaseInsensitive))
            return false;            // Early exit
    }

    // 3. Expensive: deserialize complex object only if needed
    QVariant raw = sourceModel()->data(
        sourceModel()->index(row, COL_METADATA, parent), Qt::UserRole);
    MyMetadata meta = raw.value<MyMetadata>();
    return meta.isValid() && meta.score() >= m_minScore;
}
```

---

## Summary

`QSortFilterProxyModel` is a flexible intermediary that adapts any `QAbstractItemModel` for display — without touching the underlying data. Here are the key takeaways:

**Core Mechanics**
- Always call `setSourceModel()` before using the proxy.
- `invalidateFilter()` re-runs `filterAcceptsRow()` / `filterAcceptsColumn()`.
- `invalidate()` re-runs both filter **and** sort — use sparingly.
- Use `mapToSource()` / `mapFromSource()` whenever you need to cross the proxy boundary.

**Filtering**
- Built-in: `setFilterFixedString()`, `setFilterRegularExpression()`, `setFilterKeyColumn()`.
- Custom: override `filterAcceptsRow()` for multi-column, typed, or range-based logic.
- Order conditions from cheapest/most-selective to most expensive for speed.

**Sorting**
- Enable on views with `setSortingEnabled(true)`.
- Override `lessThan()` for type-aware comparison (numbers, dates, custom types).

**Chaining**
- Pass one proxy's pointer as the `sourceModel` of the next proxy.
- Each layer has its own index space; use `mapToSource()` iteratively to reach the real source row.
- Keep chains shallow (2–3 layers) to avoid performance penalties.

**QML Integration**
- Expose the proxy via `Q_PROPERTY` or `setContextProperty`.
- Assign `model.roleName` directly in delegates — the proxy transparently forwards roles from the source.
- Provide `Q_INVOKABLE` slots for filter/sort control from QML.

**Performance**
- Debounce rapid filter changes with a `QTimer`.
- Cache expensive computations used inside `filterAcceptsRow()` or `lessThan()`.
- For very large datasets, consider `QAbstractProxyModel` as a base for fully custom index mapping.

Proxy models exemplify Qt's Model/View philosophy: **separate what you store from how you display it**, and transform that display non-destructively.