# 26. QAbstractItemModel & Tree Models

- **Core Architecture** — how `QModelIndex` works and which virtual methods must be overridden, with an ASCII diagram of the index mapping
- **TreeItem Node** — a complete, idiomatic `TreeItem` class for owning hierarchical data
- **index() and parent()** — the most critical and tricky part, explained with an ASCII diagram showing their inverse relationship, then fully implemented in C++
- **QTreeView (Qt 6.3+)** — both the classic widget approach and the new QML `TreeView` with `TreeViewDelegate`
- **FlatProxyModel** — a complete `QAbstractProxyModel` subclass that depth-first traverses the tree, collects only leaf nodes, and exposes them as a flat list for `QListView`, with a side-by-side ASCII diagram
- **Editable Tree Model** — the `insertRows`/`removeRows` pattern and the begin/end bracket rule
- **Summary** — a concise recap with a class relationship diagram and a quick-reference table


## Table of Contents
1. [Introduction](#introduction)
2. [Core Architecture](#core-architecture)
3. [Implementing a Custom Tree Model](#implementing-a-custom-tree-model)
4. [parent() and index() Implementation](#parent-and-index-implementation)
5. [Using QTreeView (Qt 6.3+)](#using-qtreeview-qt-63)
6. [Proxy Models: Flattening Trees for QListView](#proxy-models-flattening-trees-for-qlistview)
7. [Advanced: Editable Tree Model](#advanced-editable-tree-model)
8. [Summary](#summary)

---

## Introduction

`QAbstractItemModel` is the foundation of Qt's Model/View architecture. It provides the
abstract interface for item models that can be used with Qt's view classes (`QTreeView`,
`QListView`, `QTableView`). For hierarchical (tree) data, it is the most powerful and
flexible model available.

Unlike `QStandardItemModel` (which is a ready-made general-purpose model), subclassing
`QAbstractItemModel` gives you:

- Full control over data storage and retrieval
- Optimal performance for large or complex data sets
- Custom tree structures (e.g., file systems, XML/JSON documents, scene graphs)
- Fine-grained control over flags, roles, and editing behavior

```
Qt Model/View Architecture Overview
=====================================

  +-----------+        +-----------+        +-----------+
  |           |        |           |        |           |
  |   Model   |<------>|   View    |<------>| Delegate  |
  |           |        |           |        |           |
  +-----------+        +-----------+        +-----------+
       |                    |
       |                    |
  QAbstractItemModel   QTreeView / QListView / QTableView
  QStandardItemModel
  Custom TreeModel
```

---

## Core Architecture

### The QModelIndex

Every item in a model is identified by a `QModelIndex`. It holds three pieces of
information:

- **row** — the item's row within its parent
- **column** — the item's column
- **internal pointer / id** — a raw pointer or integer to identify the item uniquely

```
Tree Structure and QModelIndex Mapping
=========================================

  Root (invalid QModelIndex)
  |
  +-- [row=0, col=0]  "Projects"          <-- parent is invalid (root)
  |     |
  |     +-- [row=0, col=0]  "Alpha"       <-- parent is "Projects"
  |     |
  |     +-- [row=1, col=0]  "Beta"        <-- parent is "Projects"
  |
  +-- [row=1, col=0]  "Archives"          <-- parent is invalid (root)
        |
        +-- [row=0, col=0]  "Old Files"   <-- parent is "Archives"
```

### Key Virtual Methods to Override

| Method          | Purpose                                            |
|-----------------|----------------------------------------------------|
| `rowCount()`    | Number of child rows for a given parent index      |
| `columnCount()` | Number of columns for a given parent index         |
| `data()`        | Returns data for a given index and role            |
| `index()`       | Creates a QModelIndex for a given row/col/parent   |
| `parent()`      | Returns the parent QModelIndex of a given index    |
| `flags()`       | Returns item flags (selectable, editable, etc.)    |
| `headerData()`  | Returns column/row header labels                   |

---

## Implementing a Custom Tree Model

### Step 1: Define the Tree Node

```cpp
// treeitem.h
#pragma once
#include <QVariant>
#include <QVector>

class TreeItem
{
public:
    explicit TreeItem(const QVector<QVariant>& data,
                      TreeItem* parentItem = nullptr);
    ~TreeItem();

    // Child management
    void appendChild(TreeItem* child);
    TreeItem* child(int row);
    int childCount() const;
    int columnCount() const;
    int row() const;          // This item's row within its parent

    // Data access
    QVariant data(int column) const;
    bool setData(int column, const QVariant& value);

    TreeItem* parentItem() const;

private:
    QVector<TreeItem*>  m_childItems;
    QVector<QVariant>   m_itemData;
    TreeItem*           m_parentItem;
};
```

```cpp
// treeitem.cpp
#include "treeitem.h"

TreeItem::TreeItem(const QVector<QVariant>& data, TreeItem* parentItem)
    : m_itemData(data), m_parentItem(parentItem)
{}

TreeItem::~TreeItem()
{
    qDeleteAll(m_childItems);
}

void TreeItem::appendChild(TreeItem* child)
{
    m_childItems.append(child);
}

TreeItem* TreeItem::child(int row)
{
    if (row < 0 || row >= m_childItems.size())
        return nullptr;
    return m_childItems.at(row);
}

int TreeItem::childCount() const  { return m_childItems.count(); }
int TreeItem::columnCount() const { return m_itemData.count(); }
QVariant TreeItem::data(int col)  const { return m_itemData.value(col); }

bool TreeItem::setData(int column, const QVariant& value)
{
    if (column < 0 || column >= m_itemData.size())
        return false;
    m_itemData[column] = value;
    return true;
}

int TreeItem::row() const
{
    if (m_parentItem) {
        // Return this item's position in its parent's child list
        return m_parentItem->m_childItems.indexOf(
                    const_cast<TreeItem*>(this));
    }
    return 0;
}

TreeItem* TreeItem::parentItem() const { return m_parentItem; }
```

### Step 2: Define the Model Class

```cpp
// treemodel.h
#pragma once
#include <QAbstractItemModel>
#include <QModelIndex>
#include <QVariant>

class TreeItem;

class TreeModel : public QAbstractItemModel
{
    Q_OBJECT

public:
    explicit TreeModel(QObject* parent = nullptr);
    ~TreeModel() override;

    // --- Required overrides ---
    QModelIndex index(int row, int column,
                      const QModelIndex& parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex& index) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    // --- Optional but useful ---
    Qt::ItemFlags flags(const QModelIndex& index) const override;
    QVariant headerData(int section, Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex& index, const QVariant& value,
                 int role = Qt::EditRole) override;

    // Helper to populate demo data
    void setupModelData();

private:
    TreeItem* getItem(const QModelIndex& index) const;
    TreeItem* m_rootItem;
};
```

---

## parent() and index() Implementation

These two methods are the heart of any tree model. They must be inverses of each other:
`parent(index(row, col, parent))` must return `parent`.

```
parent() and index() Relationship
=====================================

  index(0, 0, invalid)  --->  "Projects" node
         |
         |  parent()
         v
  invalid QModelIndex   <---  (root has no parent)

  index(0, 0, "Projects" index)  --->  "Alpha" node
                |
                |  parent()
                v
  "Projects" index  <---  (Alpha's parent is Projects)
```

```cpp
// treemodel.cpp
#include "treemodel.h"
#include "treeitem.h"

TreeModel::TreeModel(QObject* parent)
    : QAbstractItemModel(parent)
{
    // Root item holds the header labels; it is never displayed directly
    m_rootItem = new TreeItem({tr("Name"), tr("Type"), tr("Size")});
    setupModelData();
}

TreeModel::~TreeModel()
{
    delete m_rootItem;
}

// -----------------------------------------------------------------
// getItem() — convert QModelIndex -> TreeItem*
// An INVALID index maps to the root item.
// -----------------------------------------------------------------
TreeItem* TreeModel::getItem(const QModelIndex& index) const
{
    if (index.isValid()) {
        // internalPointer() stores the TreeItem* we set in index()
        auto* item = static_cast<TreeItem*>(index.internalPointer());
        if (item)
            return item;
    }
    return m_rootItem;   // invalid index => root
}

// -----------------------------------------------------------------
// index() — create a QModelIndex for a given row/col/parent
// -----------------------------------------------------------------
QModelIndex TreeModel::index(int row, int column,
                              const QModelIndex& parent) const
{
    // Guard: must be a valid cell
    if (!hasIndex(row, column, parent))
        return QModelIndex();

    // Look up parent item; invalid parent means root
    TreeItem* parentItem = getItem(parent);
    TreeItem* childItem  = parentItem->child(row);

    if (childItem)
        // Store the child's pointer so parent() can recover it later
        return createIndex(row, column, childItem);

    return QModelIndex();
}

// -----------------------------------------------------------------
// parent() — return the parent QModelIndex of 'index'
// -----------------------------------------------------------------
QModelIndex TreeModel::parent(const QModelIndex& index) const
{
    if (!index.isValid())
        return QModelIndex();          // root has no parent

    TreeItem* childItem  = getItem(index);
    TreeItem* parentItem = childItem->parentItem();

    if (parentItem == m_rootItem)
        return QModelIndex();          // children of root have invalid parent

    // The parent index uses the parent's own row within its grandparent
    return createIndex(parentItem->row(), 0, parentItem);
}

// -----------------------------------------------------------------
// rowCount() / columnCount()
// -----------------------------------------------------------------
int TreeModel::rowCount(const QModelIndex& parent) const
{
    // Qt convention: only column 0 can have children
    if (parent.column() > 0)
        return 0;

    TreeItem* parentItem = getItem(parent);
    return parentItem->childCount();
}

int TreeModel::columnCount(const QModelIndex& parent) const
{
    Q_UNUSED(parent)
    return m_rootItem->columnCount();   // same column count everywhere
}

// -----------------------------------------------------------------
// data() — supply display (and other role) data
// -----------------------------------------------------------------
QVariant TreeModel::data(const QModelIndex& index, int role) const
{
    if (!index.isValid())
        return QVariant();

    if (role == Qt::DisplayRole || role == Qt::EditRole) {
        TreeItem* item = getItem(index);
        return item->data(index.column());
    }

    // Add Qt::DecorationRole, Qt::ToolTipRole etc. here as needed
    return QVariant();
}

// -----------------------------------------------------------------
// flags() — what can the user do with an item?
// -----------------------------------------------------------------
Qt::ItemFlags TreeModel::flags(const QModelIndex& index) const
{
    if (!index.isValid())
        return Qt::NoItemFlags;

    Qt::ItemFlags f = Qt::ItemIsEnabled | Qt::ItemIsSelectable;

    // Only column 0 (Name) is editable in this example
    if (index.column() == 0)
        f |= Qt::ItemIsEditable;

    return f;
}

// -----------------------------------------------------------------
// headerData() — column header labels
// -----------------------------------------------------------------
QVariant TreeModel::headerData(int section, Qt::Orientation orientation,
                                int role) const
{
    if (orientation == Qt::Horizontal && role == Qt::DisplayRole)
        return m_rootItem->data(section);

    return QVariant();
}

// -----------------------------------------------------------------
// setData() — handle in-place editing
// -----------------------------------------------------------------
bool TreeModel::setData(const QModelIndex& index, const QVariant& value,
                         int role)
{
    if (role != Qt::EditRole)
        return false;

    TreeItem* item = getItem(index);
    bool result = item->setData(index.column(), value);

    if (result)
        emit dataChanged(index, index, {Qt::DisplayRole, Qt::EditRole});

    return result;
}

// -----------------------------------------------------------------
// setupModelData() — build a small demo tree
// -----------------------------------------------------------------
void TreeModel::setupModelData()
{
    //  Name            Type      Size
    //  Projects        folder    -
    //    Alpha         project   12 KB
    //    Beta          project   8 KB
    //  Archives        folder    -
    //    Old Files     folder    -
    //      legacy.txt  file      4 KB

    auto* projects = new TreeItem({"Projects", "folder", "-"}, m_rootItem);
    m_rootItem->appendChild(projects);

    projects->appendChild(
        new TreeItem({"Alpha", "project", "12 KB"}, projects));
    projects->appendChild(
        new TreeItem({"Beta",  "project", "8 KB"},  projects));

    auto* archives = new TreeItem({"Archives", "folder", "-"}, m_rootItem);
    m_rootItem->appendChild(archives);

    auto* oldFiles = new TreeItem({"Old Files", "folder", "-"}, archives);
    archives->appendChild(oldFiles);

    oldFiles->appendChild(
        new TreeItem({"legacy.txt", "file", "4 KB"}, oldFiles));
}
```

---

## Using QTreeView (Qt 6.3+)

Qt 6.3 introduced `QTreeView` improvements and `QML TreeView`. Below we show the classic
`QTreeView` widget approach plus the modern QML `TreeView`.

### Classic QTreeView (Widgets)

```cpp
// main_treeview.cpp
#include <QApplication>
#include <QTreeView>
#include <QHeaderView>
#include "treemodel.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);

    auto* model = new TreeModel();
    auto* view  = new QTreeView();

    view->setModel(model);
    view->setWindowTitle("QAbstractItemModel Tree Demo");

    // Visual tweaks
    view->setAlternatingRowColors(true);
    view->setAnimated(true);
    view->setSortingEnabled(false);        // enable if model supports sort
    view->header()->setStretchLastSection(true);
    view->header()->setSectionResizeMode(0, QHeaderView::ResizeToContents);

    // Expand all top-level items on startup
    view->expandAll();

    // Resize columns to fit content
    for (int col = 0; col < model->columnCount(); ++col)
        view->resizeColumnToContents(col);

    view->setMinimumSize(500, 350);
    view->show();

    return app.exec();
}
```

```
QTreeView Rendered Output (ASCII)
=====================================

  Name          | Type    | Size
  ==============|=========|======
  v Projects    | folder  | -
    > Alpha     | project | 12 KB
    > Beta      | project | 8 KB
  v Archives    | folder  | -
    v Old Files | folder  | -
      legacy.txt| file    | 4 KB
```

### QML TreeView (Qt 6.3+)

Qt 6.3 finally added a proper `TreeView` component to Qt Quick.

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    width: 600
    height: 400
    visible: true
    title: "QML TreeView Demo"

    TreeView {
        id: treeView
        anchors.fill: parent
        model: treeModel          // set from C++ via QQmlContext

        // Each row in the tree
        delegate: TreeViewDelegate {
            indentation: 20

            contentItem: Text {
                text: model.display   // Qt::DisplayRole
                color: "black"
                leftPadding: 4
            }

            // Custom expand/collapse indicator
            indicator: Text {
                text: treeView.isExpanded(row) ? "▼" : "▶"
                visible: hasChildren
                color: "#888"
            }
        }
    }
}
```

```cpp
// Register the model with QML
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "treemodel.h"

int main(int argc, char* argv[])
{
    QGuiApplication app(argc, argv);
    QQmlApplicationEngine engine;

    TreeModel treeModel;
    engine.rootContext()->setContextProperty("treeModel", &treeModel);

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

---

## Proxy Models: Flattening Trees for QListView

Sometimes you want to show a flat (linear) list of all leaf nodes from a tree model —
for example, a search results panel. The solution is a custom `QAbstractProxyModel`.

```
Flattening a Tree into a List
================================

  TREE MODEL                  FLAT PROXY MODEL
  ============                ================

  Root                        Row 0: Alpha       (was Projects > Alpha)
  |-- Projects                Row 1: Beta        (was Projects > Beta)
  |   |-- Alpha               Row 2: legacy.txt  (was Archives > Old Files > legacy.txt)
  |   `-- Beta
  `-- Archives
      `-- Old Files
          `-- legacy.txt

  (Only leaf nodes appear in the flat list)
```

```cpp
// flatproxymodel.h
#pragma once
#include <QAbstractProxyModel>
#include <QModelIndex>
#include <QVector>

// Flattens a tree model: only exposes LEAF nodes (items with no children)
// as a flat list suitable for QListView.
class FlatProxyModel : public QAbstractProxyModel
{
    Q_OBJECT

public:
    explicit FlatProxyModel(QObject* parent = nullptr);

    void setSourceModel(QAbstractItemModel* sourceModel) override;

    // QAbstractItemModel interface
    QModelIndex index(int row, int column,
                      const QModelIndex& parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex&) const override;
    int rowCount(const QModelIndex& parent = QModelIndex()) const override;
    int columnCount(const QModelIndex& parent = QModelIndex()) const override;
    QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;

    // Mapping between proxy and source
    QModelIndex mapToSource(const QModelIndex& proxyIndex) const override;
    QModelIndex mapFromSource(const QModelIndex& sourceIndex) const override;

private:
    void rebuildMapping();
    void collectLeaves(const QModelIndex& parent);

    // Ordered list of source indices that are leaves
    QVector<QModelIndex> m_leaves;
};
```

```cpp
// flatproxymodel.cpp
#include "flatproxymodel.h"

FlatProxyModel::FlatProxyModel(QObject* parent)
    : QAbstractProxyModel(parent)
{}

void FlatProxyModel::setSourceModel(QAbstractItemModel* src)
{
    if (sourceModel()) {
        disconnect(sourceModel(), nullptr, this, nullptr);
    }

    QAbstractProxyModel::setSourceModel(src);

    if (src) {
        // Rebuild whenever the source model changes
        connect(src, &QAbstractItemModel::modelReset,
                this, [this]{ beginResetModel(); rebuildMapping(); endResetModel(); });
        connect(src, &QAbstractItemModel::rowsInserted,
                this, [this]{ beginResetModel(); rebuildMapping(); endResetModel(); });
        connect(src, &QAbstractItemModel::rowsRemoved,
                this, [this]{ beginResetModel(); rebuildMapping(); endResetModel(); });
    }

    beginResetModel();
    rebuildMapping();
    endResetModel();
}

void FlatProxyModel::rebuildMapping()
{
    m_leaves.clear();
    if (sourceModel())
        collectLeaves(QModelIndex());
}

// Depth-first traversal; collect items with no children (leaves)
void FlatProxyModel::collectLeaves(const QModelIndex& parent)
{
    const int rows = sourceModel()->rowCount(parent);
    for (int r = 0; r < rows; ++r) {
        QModelIndex idx = sourceModel()->index(r, 0, parent);
        if (sourceModel()->rowCount(idx) == 0) {
            m_leaves.append(idx);       // Leaf: add to flat list
        } else {
            collectLeaves(idx);         // Branch: recurse
        }
    }
}

// --- Required QAbstractItemModel overrides ---

QModelIndex FlatProxyModel::index(int row, int column,
                                   const QModelIndex& parent) const
{
    if (parent.isValid() || row < 0 || row >= m_leaves.size())
        return QModelIndex();
    return createIndex(row, column);
}

QModelIndex FlatProxyModel::parent(const QModelIndex&) const
{
    return QModelIndex();   // Flat list: no hierarchy
}

int FlatProxyModel::rowCount(const QModelIndex& parent) const
{
    return parent.isValid() ? 0 : m_leaves.size();
}

int FlatProxyModel::columnCount(const QModelIndex& parent) const
{
    Q_UNUSED(parent)
    return sourceModel() ? sourceModel()->columnCount() : 0;
}

QVariant FlatProxyModel::data(const QModelIndex& index, int role) const
{
    return sourceModel()->data(mapToSource(index), role);
}

// --- Mapping ---

QModelIndex FlatProxyModel::mapToSource(const QModelIndex& proxyIndex) const
{
    if (!proxyIndex.isValid() || proxyIndex.row() >= m_leaves.size())
        return QModelIndex();

    // Column may differ (proxy col -> source col, same row)
    return sourceModel()->index(
        m_leaves.at(proxyIndex.row()).row(),
        proxyIndex.column(),
        m_leaves.at(proxyIndex.row()).parent());
}

QModelIndex FlatProxyModel::mapFromSource(const QModelIndex& sourceIndex) const
{
    // Find this source index in our leaves list
    for (int i = 0; i < m_leaves.size(); ++i) {
        if (m_leaves.at(i) == sourceIndex)
            return createIndex(i, sourceIndex.column());
    }
    return QModelIndex();
}
```

### Using the Flat Proxy with QListView

```cpp
// main_flatlist.cpp
#include <QApplication>
#include <QSplitter>
#include <QTreeView>
#include <QListView>
#include "treemodel.h"
#include "flatproxymodel.h"

int main(int argc, char* argv[])
{
    QApplication app(argc, argv);

    auto* model      = new TreeModel();
    auto* proxyModel = new FlatProxyModel();
    proxyModel->setSourceModel(model);

    auto* splitter  = new QSplitter(Qt::Horizontal);

    // Left: full tree
    auto* treeView = new QTreeView();
    treeView->setModel(model);
    treeView->expandAll();
    treeView->setHeaderHidden(false);

    // Right: flat list of leaves only
    auto* listView = new QListView();
    listView->setModel(proxyModel);

    splitter->addWidget(treeView);
    splitter->addWidget(listView);
    splitter->setWindowTitle("Tree + Flat Leaf List");
    splitter->resize(700, 400);
    splitter->show();

    return app.exec();
}
```

```
Side-by-Side: Tree and Flat List Views
==========================================

  [QTreeView]                [QListView]
  +-----------------------+  +------------------+
  | v Projects            |  | Alpha            |
  |     Alpha             |  | Beta             |
  |     Beta              |  | legacy.txt       |
  | v Archives            |  +------------------+
  |   v Old Files         |
  |       legacy.txt      |
  +-----------------------+

  (All leaf nodes appear flat in the list)
```

---

## Advanced: Editable Tree Model

To support drag-and-drop reordering or node insertion, the model must also implement
the insert/remove rows API and the drag-and-drop interface.

```cpp
// In treemodel.h, add:
bool insertRows(int position, int rows,
                const QModelIndex& parent = QModelIndex()) override;
bool removeRows(int position, int rows,
                const QModelIndex& parent = QModelIndex()) override;

Qt::DropActions supportedDropActions() const override;
Qt::DropActions supportedDragActions() const override;
```

```cpp
// treemodel.cpp — insertRows / removeRows

bool TreeModel::insertRows(int position, int rows, const QModelIndex& parent)
{
    TreeItem* parentItem = getItem(parent);

    beginInsertRows(parent, position, position + rows - 1);
    for (int row = 0; row < rows; ++row) {
        QVector<QVariant> data(columnCount(), QVariant("New Item"));
        auto* newItem = new TreeItem(data, parentItem);
        parentItem->appendChild(newItem);  // simplified: always appends
    }
    endInsertRows();

    return true;
}

bool TreeModel::removeRows(int position, int rows, const QModelIndex& parent)
{
    TreeItem* parentItem = getItem(parent);

    beginRemoveRows(parent, position, position + rows - 1);
    for (int row = 0; row < rows; ++row)
        parentItem->removeChild(position);   // implement in TreeItem
    endRemoveRows();

    return true;
}

Qt::DropActions TreeModel::supportedDropActions() const
{
    return Qt::MoveAction | Qt::CopyAction;
}

Qt::DropActions TreeModel::supportedDragActions() const
{
    return Qt::MoveAction;
}
```

### Important: beginInsertRows / beginRemoveRows Pattern

Always wrap structural changes with the appropriate begin/end pair. This ensures
connected views update correctly without crashing.

```
Correct Pattern for Row Insertion
=====================================

  1. Call beginInsertRows(parentIndex, firstRow, lastRow)
       |
  2. Actually modify your data structure
       |
  3. Call endInsertRows()
       |
  4. Views receive rowsInserted() signal and repaint

  Reverse for removal: beginRemoveRows → modify → endRemoveRows
```

---

## Summary

`QAbstractItemModel` and tree models are a central and powerful feature of Qt's
Model/View system. The key takeaways are:

**Architecture:**
`QAbstractItemModel` provides a uniform interface for all model types — flat lists,
tables, and deep hierarchies all implement the same virtual API. The `QModelIndex`
is the glue between model and view: it carries `row`, `column`, and an internal
pointer back to your node object.

**The Critical Pair — index() and parent():**
These two methods must be exact inverses. `index()` takes coordinates plus a parent
and returns a `QModelIndex` whose `internalPointer()` points to your node.
`parent()` walks that pointer back up to the parent node and returns a new
`QModelIndex` for it. Getting this relationship right is the hardest and most
important part of writing a tree model.

**QTreeView (Qt 6.3+):**
Classic widget-based `QTreeView` and the modern QML `TreeView` both consume any
`QAbstractItemModel` directly. The QML `TreeView` (added in Qt 6.3) supports
custom delegates via `TreeViewDelegate` and `isExpanded()` / `toggleExpanded()`
from JavaScript.

**Flattening with Proxy Models:**
`QAbstractProxyModel` lets you present a transformed view of a tree to a
`QListView` without modifying the original model. The `FlatProxyModel` pattern —
collect leaves in a `QVector<QModelIndex>` then implement `mapToSource()` /
`mapFromSource()` — is the canonical way to do this.

**Editing and Structural Mutations:**
Always bracket data changes with `beginInsertRows`/`endInsertRows` (or the
equivalent Remove/Move/Reset variants). Forgetting these calls leads to view
crashes and index invalidation bugs.

```
Key Class Relationships
=========================

  QAbstractItemModel
        ^
        |  subclass
        |
  TreeModel ---------> TreeItem  (owns tree nodes)
        |
        | setSourceModel()
        v
  FlatProxyModel (QAbstractProxyModel)
        |
        | setModel()
        v
  QListView / QTreeView / QTableView
```

### Quick Reference

| Task                             | Method / Class                         |
|----------------------------------|----------------------------------------|
| Create a node index              | `createIndex(row, col, ptr)`           |
| Get node from index              | `index.internalPointer()`              |
| Get root from invalid index      | Check `!index.isValid()`               |
| Notify views of data change      | `emit dataChanged(topLeft, bottomRight)`|
| Notify views of row insertion    | `beginInsertRows()` / `endInsertRows()`|
| Flatten tree to list             | Custom `QAbstractProxyModel`           |
| Built-in sorting/filtering       | `QSortFilterProxyModel`                |
| QML tree (Qt 6.3+)               | `TreeView` + `TreeViewDelegate`        |
```