# 96. Qt Quick TableView & Large Datasets

- **Architecture overview** — ASCII diagram showing the virtualisation stack from QML delegates down to the data backend
- **QAbstractTableModel** — complete `largetablemodel.h` / `.cpp` with custom roles, `setData`, `flags`, and a `fetchNextPage` API
- **Exposing to QML** — `qmlRegisterType` wiring in `main.cpp`
- **Basic TableView QML** — full `Main.qml` with delegate, scroll bars, and row striping
- **HorizontalHeaderView + column resizing** — drag-handle delegate using `DragHandler` + `columnWidthProvider`
- **Row/column spanning** — model roles + `TableView.rowSpan` / `TableView.columnSpan` attached properties, with an ASCII layout diagram
- **Virtualisation strategies** — three patterns: `canFetchMore`/`fetchMore` lazy pages, a windowed SQL model skeleton, and background-thread population with `QueuedConnection`
- **Selection, sorting, filtering** — `ItemSelectionModel`, `SelectionRectangle`, and `QSortFilterProxyModel`
- **Performance checklist** — ASCII checklist box of the key settings
- **Summary table** — compact reference of every major concept

---

## Table of Contents

1. [Introduction](#introduction)
2. [Architecture Overview](#architecture-overview)
3. [QAbstractTableModel – The Foundation](#qabstracttablemodel--the-foundation)
4. [Exposing the Model to QML](#exposing-the-model-to-qml)
5. [Basic TableView in QML](#basic-tableview-in-qml)
6. [HorizontalHeaderView – Column Resizing](#horizontalheaderview--column-resizing)
7. [Row and Column Spanning](#row-and-column-spanning)
8. [Virtualisation for Millions of Rows](#virtualisation-for-millions-of-rows)
9. [Selection, Sorting, and Filtering](#selection-sorting-and-filtering)
10. [Performance Tuning Checklist](#performance-tuning-checklist)
11. [Summary](#summary)

---

## Introduction

`TableView` (introduced in Qt 5.12, significantly enhanced in Qt 6) is the Qt Quick component
for displaying two-dimensional tabular data. Unlike the legacy `TableView` that shipped inside
`QtQuick.Controls 1`, the modern `TableView` lives in plain `QtQuick` and is designed from the
ground up around **virtualisation**: only the cells currently visible (plus a small buffer) are
instantiated, regardless of how many millions of rows the underlying model holds.

Key capabilities covered in this chapter:

- Providing data through `QAbstractTableModel` (C++ side)
- Column resizing via `HorizontalHeaderView`
- Row/column spanning with `TableView.rowSpan` / `TableView.columnSpan`
- Virtualisation strategies for very large datasets
- Lazy loading, pagination, and incremental fetch patterns

---

## Architecture Overview

```
┌─────────────────────────────────────────────────────────────────┐
│                        QML / Qt Quick Layer                     │
│                                                                 │
│   ┌───────────────────┐        ┌──────────────────────────┐     │
│   │  HorizontalHeader │        │       TableView          │     │
│   │      View         │◄──────►│  (visible cells only)    │     │
│   │  (column resize)  │  sync  │                          │     │
│   └───────────────────┘        └──────────┬───────────────┘     │
│                                           │ model property      │
└───────────────────────────────────────────┼─────────────────────┘
                                            │
                          ┌─────────────────▼──────────────────┐
                          │     QAbstractTableModel (C++)      │
                          │  rowCount / columnCount / data()   │
                          │  roleNames / headerData            │
                          └─────────────────┬──────────────────┘
                                            │
                          ┌─────────────────▼──────────────────┐
                          │        Data Backend                │
                          │  (SQLite / REST / in-memory array) │
                          └────────────────────────────────────┘

Virtualisation window (what TableView actually creates):

  Full dataset  ──►  [ row 0 .. row 9 999 999 ]
  Visible rows  ──►  [ row 412 .. row 430 ]   ← only these delegates exist
  Buffer rows   ──►  [ row 408 .. row 434 ]   ← cacheBuffer adds a few more
```

---

## QAbstractTableModel – The Foundation

Sub-class `QAbstractTableModel` and implement the four pure-virtual methods. The model shown
below stores its data in a flat `QVector` (one `QVector<QVariant>` per logical column).

### Header: `largetablemodel.h`

```cpp
#pragma once
#include <QAbstractTableModel>
#include <QVector>
#include <QVariant>

class LargeTableModel : public QAbstractTableModel
{
    Q_OBJECT
    Q_PROPERTY(int rowCount    READ rowCount    NOTIFY rowCountChanged)
    Q_PROPERTY(int columnCount READ columnCount NOTIFY columnCountChanged)

public:
    // Custom roles
    enum Roles {
        ValueRole = Qt::UserRole + 1,
        FlagRole,
        TimestampRole
    };
    Q_ENUM(Roles)

    explicit LargeTableModel(QObject *parent = nullptr);

    // ── Mandatory overrides ─────────────────────────────────────────
    int rowCount   (const QModelIndex &parent = {}) const override;
    int columnCount(const QModelIndex &parent = {}) const override;
    QVariant data  (const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QHash<int,QByteArray> roleNames() const override;

    // ── Optional overrides ──────────────────────────────────────────
    QVariant headerData(int section,
                        Qt::Orientation orientation,
                        int role = Qt::DisplayRole) const override;
    bool setData(const QModelIndex &index,
                 const QVariant   &value,
                 int               role = Qt::EditRole) override;
    Qt::ItemFlags flags(const QModelIndex &index) const override;

    // ── Public API ──────────────────────────────────────────────────
    Q_INVOKABLE void appendRow(const QVector<QVariant> &rowData);
    Q_INVOKABLE void fetchNextPage();   // for lazy-loading demo

signals:
    void rowCountChanged();
    void columnCountChanged();

private:
    static constexpr int kColumns = 6;

    // Flat storage: row-major order
    // Cell at (r,c) → m_data[r * kColumns + c]
    QVector<QVariant> m_data;
    int               m_rows = 0;

    QStringList m_columnHeaders;
};
```

### Implementation: `largetablemodel.cpp`

```cpp
#include "largetablemodel.h"
#include <QDateTime>
#include <QRandomGenerator>

LargeTableModel::LargeTableModel(QObject *parent)
    : QAbstractTableModel(parent)
{
    m_columnHeaders = { "ID", "Name", "Value", "Flag", "Timestamp", "Notes" };
}

// ── Mandatory overrides ────────────────────────────────────────────────────

int LargeTableModel::rowCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : m_rows;   // flat table: no tree children
}

int LargeTableModel::columnCount(const QModelIndex &parent) const
{
    return parent.isValid() ? 0 : kColumns;
}

QVariant LargeTableModel::data(const QModelIndex &index, int role) const
{
    if (!index.isValid() ||
        index.row()    >= m_rows   ||
        index.column() >= kColumns)
        return {};

    const int flatIdx = index.row() * kColumns + index.column();

    switch (role) {
    case Qt::DisplayRole:
    case ValueRole:
        return m_data.value(flatIdx);

    case FlagRole:
        // Derive a boolean from the raw value for demo purposes
        return m_data.value(flatIdx).toInt() % 2 == 0;

    case TimestampRole:
        return QDateTime::currentSecsSinceEpoch(); // simplified

    default:
        return {};
    }
}

QHash<int,QByteArray> LargeTableModel::roleNames() const
{
    return {
        { Qt::DisplayRole, "display"   },
        { ValueRole,       "value"     },
        { FlagRole,        "flag"      },
        { TimestampRole,   "timestamp" },
    };
}

// ── Optional overrides ─────────────────────────────────────────────────────

QVariant LargeTableModel::headerData(int section,
                                      Qt::Orientation orientation,
                                      int role) const
{
    if (role != Qt::DisplayRole) return {};

    if (orientation == Qt::Horizontal)
        return (section < m_columnHeaders.size())
               ? m_columnHeaders.at(section)
               : QVariant{};

    return section + 1;   // row numbers for vertical header
}

bool LargeTableModel::setData(const QModelIndex &index,
                               const QVariant   &value,
                               int               role)
{
    if (!index.isValid() || role != Qt::EditRole) return false;

    const int flatIdx = index.row() * kColumns + index.column();
    if (flatIdx >= m_data.size()) return false;

    m_data[flatIdx] = value;
    emit dataChanged(index, index, { role });
    return true;
}

Qt::ItemFlags LargeTableModel::flags(const QModelIndex &index) const
{
    if (!index.isValid()) return Qt::NoItemFlags;
    return Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable;
}

// ── Public API ─────────────────────────────────────────────────────────────

void LargeTableModel::appendRow(const QVector<QVariant> &rowData)
{
    Q_ASSERT(rowData.size() == kColumns);

    beginInsertRows({}, m_rows, m_rows);
    m_data.append(rowData);
    ++m_rows;
    endInsertRows();

    emit rowCountChanged();
}

// Simulates fetching the next 10 000 rows from a backend
void LargeTableModel::fetchNextPage()
{
    constexpr int kPageSize = 10'000;
    const int firstNew = m_rows;

    beginInsertRows({}, firstNew, firstNew + kPageSize - 1);

    m_data.reserve(m_data.size() + kPageSize * kColumns);

    for (int r = 0; r < kPageSize; ++r) {
        const int id = firstNew + r;
        m_data << id                                         // ID
               << QStringLiteral("Row_%1").arg(id)           // Name
               << QRandomGenerator::global()->bounded(10000) // Value
               << (id % 3)                                   // Flag
               << QDateTime::currentSecsSinceEpoch()         // Timestamp
               << QStringLiteral("note-%1").arg(id);         // Notes
    }

    m_rows += kPageSize;
    endInsertRows();
    emit rowCountChanged();
}
```

---

## Exposing the Model to QML

Register the type (or use `qmlRegisterType`) and set it as a context property, or use
`Q_OBJECT` + `qmlRegisterSingletonType`. The simplest approach:

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "largetablemodel.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Register for type-safe use from QML
    qmlRegisterType<LargeTableModel>("com.example", 1, 0, "LargeTableModel");

    QQmlApplicationEngine engine;
    engine.load(QUrl(u"qrc:/Main.qml"_qs));
    return app.exec();
}
```

---

## Basic TableView in QML

```qml
// Main.qml
import QtQuick
import QtQuick.Controls
import com.example 1.0

ApplicationWindow {
    id: root
    width: 1024
    height: 600
    visible: true
    title: "Qt Quick TableView – Large Dataset Demo"

    // ── Model (instantiated in QML for simplicity) ──────────────────
    LargeTableModel {
        id: tableModel
        Component.onCompleted: fetchNextPage()   // load first 10k rows
    }

    // ── Layout ───────────────────────────────────────────────────────
    Column {
        anchors.fill: parent

        // Header row
        HorizontalHeaderView {
            id: header
            syncView: tableView        // must reference the TableView
            width: tableView.width
            height: 32

            delegate: Rectangle {
                color: "#2c3e50"
                border.color: "#34495e"

                Text {
                    anchors.centerIn: parent
                    text: model.display          // headerData() display role
                    color: "white"
                    font.bold: true
                    elide: Text.ElideRight
                    width: parent.width - 8
                }
            }
        }

        // The table itself
        TableView {
            id: tableView
            width: parent.width
            height: parent.height - header.height

            model: tableModel

            // ── Virtualisation settings ────────────────────────────
            reuseItems: true          // recycle delegates on scroll
            cacheBuffer: 200          // pixels of extra buffer rows

            // ── Column widths ──────────────────────────────────────
            columnWidthProvider: function(column) {
                return [60, 160, 90, 60, 140, 200][column] ?? 100
            }

            // ── Row heights ────────────────────────────────────────
            rowHeightProvider: function() { return 28 }

            // ── Delegate ───────────────────────────────────────────
            delegate: Rectangle {
                id: cell
                implicitWidth:  60
                implicitHeight: 28
                color: row % 2 === 0 ? "#f0f4f8" : "#ffffff"
                border.color: "#dce1e7"

                required property var    display   // Qt::DisplayRole
                required property bool   flag       // FlagRole
                required property int    row
                required property int    column

                Text {
                    anchors {
                        verticalCenter: parent.verticalCenter
                        left: parent.left
                        leftMargin: 6
                        right: parent.right
                        rightMargin: 6
                    }
                    text: cell.display ?? ""
                    elide: Text.ElideRight
                    font.pixelSize: 12
                }

                // Highlight flagged cells
                Rectangle {
                    visible: cell.column === 3 && cell.flag
                    anchors.fill: parent
                    color: "#d5f5e3"
                    opacity: 0.6
                }
            }

            ScrollBar.vertical:   ScrollBar { policy: ScrollBar.AlwaysOn }
            ScrollBar.horizontal: ScrollBar { policy: ScrollBar.AsNeeded }
        }
    }

    // ── Load more button ─────────────────────────────────────────────
    Button {
        anchors { bottom: parent.bottom; horizontalCenter: parent.horizontalCenter }
        text: "Load next 10 000 rows (current: %1)".arg(tableModel.rowCount)
        onClicked: tableModel.fetchNextPage()
    }
}
```

---

## HorizontalHeaderView – Column Resizing

Qt's `HorizontalHeaderView` synchronises column positions and widths with a `TableView` via
the `syncView` property. To make columns **user-resizable**, we store explicit widths in a
JavaScript array and update the model when the user drags the resize handle.

```
  ┌──────────────┬──────────────┬──────────────┐
  │     ID  ◄►   │    Name  ◄►  │   Value  ◄►  │
  │  (drag handle on right edge to resize)     │
  └──────────────┴──────────────┴──────────────┘
       ▲                ▲
       │                │
  HorizontalHeaderView  │
       │                │
       └── syncView ────► TableView
```

```qml
// ResizableHeader.qml  (used as HorizontalHeaderView's delegate)
import QtQuick
import QtQuick.Controls

Rectangle {
    id: headerCell
    color: "#2c3e50"
    border.color: "#1a252f"

    required property int column

    Text {
        id: label
        anchors {
            verticalCenter: parent.verticalCenter
            left: parent.left; leftMargin: 8
            right: resizeHandle.left; rightMargin: 4
        }
        text: model.display
        color: "white"
        font.bold: true
        elide: Text.ElideRight
    }

    // ── Resize handle ────────────────────────────────────────────────
    Rectangle {
        id: resizeHandle
        width: 6
        height: parent.height
        anchors.right: parent.right
        color: "transparent"

        HoverHandler { cursorShape: Qt.SizeHorCursor }

        DragHandler {
            id: drag
            target: null
            xAxis.enabled: true
            yAxis.enabled: false

            onActiveChanged: {
                if (!active) return
                // centroid.position.x gives the drag delta in local coords
            }

            // Update stored column width while dragging
            property real startX: 0
            property real startWidth: 0

            onActiveTranslationChanged: {
                const newW = Math.max(40, startWidth + activeTranslation.x)
                columnWidths[headerCell.column] = newW
                tableView.forceLayout()               // refresh layout
            }

            Component.onCompleted: {
                startX     = 0
                startWidth = tableView.columnWidthProvider(headerCell.column)
            }
        }
    }
}
```

In the parent `TableView`, wire the provider to the array:

```qml
// Dynamic column widths driven by the array
property var columnWidths: [60, 160, 90, 60, 140, 200]

TableView {
    id: tableView
    columnWidthProvider: function(col) {
        return columnWidths[col] ?? 100
    }
    // ...
}
```

---

## Row and Column Spanning

`TableView` supports spanning: a single delegate can occupy multiple rows and/or columns.
Spanning is declared **on the delegate** using the attached properties
`TableView.rowSpan` and `TableView.columnSpan`.

The model must communicate span information; a clean approach uses two extra roles.

### Model additions

```cpp
// In the header, add roles:
enum Roles {
    ValueRole = Qt::UserRole + 1,
    FlagRole,
    TimestampRole,
    RowSpanRole,      // NEW
    ColumnSpanRole    // NEW
};

// In roleNames():
{ RowSpanRole,    "rowSpan"    },
{ ColumnSpanRole, "columnSpan" },

// In data():
case RowSpanRole:
    // Make every 20th row header span all columns
    return (index.row() % 20 == 0 && index.column() == 0) ? 1 : 1;
    // (non-trivial spans shown in QML below)

case ColumnSpanRole:
    return (index.row() % 20 == 0 && index.column() == 0) ? kColumns : 1;
```

### QML delegate with spanning

```qml
// SpanningDelegate.qml
Rectangle {
    id: spanCell

    // Attached spanning properties (Qt 6.4+)
    TableView.rowSpan:    model.rowSpan    ?? 1
    TableView.columnSpan: model.columnSpan ?? 1

    required property int  row
    required property int  column
    required property var  display
    required property int  rowSpan
    required property int  columnSpan

    color: (rowSpan > 1 || columnSpan > 1) ? "#2980b9" : (row % 2 ? "#fff" : "#f4f8fb")
    border.color: "#c8d6e5"

    Text {
        anchors.centerIn: parent
        text: spanCell.display ?? ""
        color: (spanCell.rowSpan > 1 || spanCell.columnSpan > 1) ? "white" : "black"
        font.bold: spanCell.columnSpan > 1
        font.pixelSize: 12
        elide: Text.ElideRight
    }
}
```

Spanning layout diagram:

```
 Col:  0          1         2         3         4         5
       ┌──────────────────────────────────────────────────┐
Row 0  │         GROUP HEADER  (columnSpan = 6)           │
       ├──────────┬─────────┬─────────┬────┬─────────┬────┤
Row 1  │  1       │ Row_1   │  4821   │ 1  │ 17…     │    │
       ├──────────┼─────────┼─────────┼────┼─────────┼────┤
Row 2  │  2       │ Row_2   │  7332   │ 0  │ 17…     │    │
       ├──────────┼─────────┼─────────┴────┴─────────┴────┤
Row 3  │  3       │ Row_3   │     columnSpan=4 cell       │
       └──────────┴─────────┴─────────────────────────────┘
```

---

## Virtualisation for Millions of Rows

`TableView` is already virtualised by design: only delegates for visible rows are alive.
The following strategies push performance further for datasets in the millions.

### Strategy 1 – Lazy incremental fetch

The model fetches rows in pages; a `fetchMore` / `canFetchMore` contract tells the view when
more data is available.

```cpp
// In largetablemodel.h, add:
bool canFetchMore(const QModelIndex &parent) const override;
void fetchMore   (const QModelIndex &parent) override;

// largetablemodel.cpp:
static constexpr int kTotalRows = 10'000'000;

bool LargeTableModel::canFetchMore(const QModelIndex &parent) const
{
    return !parent.isValid() && m_rows < kTotalRows;
}

void LargeTableModel::fetchMore(const QModelIndex &parent)
{
    if (parent.isValid()) return;

    const int remaining = kTotalRows - m_rows;
    const int toFetch   = qMin(500, remaining);   // fetch 500 at a time

    beginInsertRows({}, m_rows, m_rows + toFetch - 1);
    for (int i = 0; i < toFetch * kColumns; ++i)
        m_data.append(QRandomGenerator::global()->bounded(99999));
    m_rows += toFetch;
    endInsertRows();
    emit rowCountChanged();
}
```

`TableView` calls `fetchMore` automatically when the user scrolls near the end.

### Strategy 2 – SQLite backend with windowed query

For truly massive datasets (tens of millions of rows), keep data in SQLite and query only
the visible window.

```cpp
// SqlWindowedModel.h  (sketch)
class SqlWindowedModel : public QAbstractTableModel
{
public:
    void setWindow(int firstRow, int windowSize);

    int rowCount   (const QModelIndex &) const override { return m_windowSize; }
    int columnCount(const QModelIndex &) const override { return m_colCount;   }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (role != Qt::DisplayRole) return {};
        // The cache holds `m_windowSize` rows fetched via:
        //   SELECT * FROM data LIMIT :size OFFSET :first
        return m_cache.value(index.row() * m_colCount + index.column());
    }

    // Called when TableView scrolls far enough to need new data
    void setWindow(int firstRow, int windowSize)
    {
        beginResetModel();
        m_firstRow   = firstRow;
        m_windowSize = windowSize;
        refetchCache();   // runs the SQL query
        endResetModel();
    }

private:
    void refetchCache();
    QVector<QVariant> m_cache;
    int m_firstRow   = 0;
    int m_windowSize = 200;
    int m_colCount   = 6;
};
```

### Strategy 3 – Background thread population with `beginInsertRows` on the UI thread

```cpp
// Populate m_data from a worker thread; marshal notifications to the UI thread

void LargeTableModel::populateAsync()
{
    QThread *worker = QThread::create([this] {
        QVector<QVariant> batch;
        batch.reserve(1000 * kColumns);

        for (int r = 0; r < 1'000'000; ++r) {
            batch << r
                  << QStringLiteral("R%1").arg(r)
                  << QRandomGenerator::global()->bounded(9999)
                  << (r % 2)
                  << QDateTime::currentSecsSinceEpoch()
                  << QString{};

            if (batch.size() == 1000 * kColumns) {
                // Must emit on the main thread
                QMetaObject::invokeMethod(this, [this, b = std::move(batch)]() mutable {
                    const int first = m_rows;
                    beginInsertRows({}, first, first + 999);
                    m_data.append(b);
                    m_rows += 1000;
                    endInsertRows();
                    emit rowCountChanged();
                }, Qt::QueuedConnection);
                batch.clear();
                batch.reserve(1000 * kColumns);
            }
        }
    });
    worker->start();
}
```

### Virtualisation memory footprint – comparison

```
 Dataset size   │ Delegates alive │  Memory (delegates) │  Model memory
 ───────────────┼─────────────────┼─────────────────────┼──────────────
     10 000 rows│   ~30 rows×6 col│  ~180 QML objects   │  ~3 MB
  1 000 000 rows│   ~30 rows×6 col│  ~180 QML objects   │  ~300 MB (*)
 10 000 000 rows│   ~30 rows×6 col│  ~180 QML objects   │  windowed SQL
                │                 │                     │  → const mem
 ───────────────┼─────────────────┼─────────────────────┴──────────────
 (*) Use windowed SQL or virtual storage for >1M rows
```

---

## Selection, Sorting, and Filtering

### Selection (Qt 6.4+)

```qml
TableView {
    id: tv
    selectionModel: ItemSelectionModel { model: tableModel }

    delegate: Rectangle {
        required property bool selected   // injected by selectionModel
        color: selected ? "#3498db" : (row % 2 ? "#fff" : "#f4f8fb")
        // ...
    }
    SelectionRectangle { target: tv }
}
```

### Sorting via QSortFilterProxyModel

```cpp
// main.cpp
auto *proxy = new QSortFilterProxyModel(&engine);
proxy->setSourceModel(&rawModel);
proxy->setSortRole(Qt::DisplayRole);
proxy->setFilterKeyColumn(1);             // filter on "Name" column
proxy->setFilterCaseSensitivity(Qt::CaseInsensitive);
engine.rootContext()->setContextProperty("tableModel", proxy);
```

```qml
// In QML, trigger sort when user clicks a header cell
HorizontalHeaderView {
    delegate: Rectangle {
        // ...
        TapHandler {
            onTapped: tableModel.sort(column, Qt.AscendingOrder)
        }
    }
}
```

---

## Performance Tuning Checklist

```
  ┌─────────────────────────────────────────────────────────────────┐
  │             TableView Performance Checklist                     │
  ├──┬──────────────────────────────────────────────────────────────┤
  │✓ │ reuseItems: true   – recycles delegates; avoids GC pressure  │
  │✓ │ cacheBuffer: 200   – pixels of pre-rendered rows             │
  │✓ │ columnWidthProvider returning fixed values (no layout calc)  │
  │✓ │ rowHeightProvider  returning fixed values                    │
  │✓ │ Delegate uses required property (avoids slow binding engine) │
  │✓ │ No Loader inside delegate for the common cell case           │
  │✓ │ Use canFetchMore/fetchMore for lazy page loading             │
  │✓ │ For >500k rows: windowed SQL model                           │
  │✓ │ Avoid Layout.* anchors inside high-frequency delegates       │
  │✓ │ Profile with QML Profiler – watch for "GC" and "bind" events │
  └──┴──────────────────────────────────────────────────────────────┘
```

---

## Summary

| Topic | Key Points |
|---|---|
| **QAbstractTableModel** | Sub-class, implement `rowCount`, `columnCount`, `data`, `roleNames`; signal `dataChanged` / `beginInsertRows` correctly |
| **Exposing to QML** | `qmlRegisterType` or `setContextProperty`; proxy model for sort/filter |
| **TableView basics** | `model`, `delegate` with `required property`, `columnWidthProvider`, `rowHeightProvider` |
| **HorizontalHeaderView** | `syncView: tableView`; custom delegate with drag handle for interactive column resize |
| **Spanning** | `TableView.rowSpan` / `TableView.columnSpan` attached properties on the delegate; model provides span data via custom roles |
| **Virtualisation** | `reuseItems: true` recycles delegates; `cacheBuffer` pre-warms off-screen rows; only O(visible) objects exist regardless of dataset size |
| **Lazy loading** | Override `canFetchMore` / `fetchMore`; TableView triggers automatically on scroll |
| **Millions of rows** | Windowed SQL query model (`LIMIT … OFFSET …`); background thread population with `QueuedConnection` notifications |
| **Selection** | `ItemSelectionModel` + `SelectionRectangle`; `required property bool selected` in delegate |
| **Sorting / Filtering** | `QSortFilterProxyModel` wrapping the source model; trigger `sort()` from header tap |

Qt Quick `TableView` gives you a production-ready, GPU-accelerated table that scales from a few
dozen rows to many millions, provided the model tier is designed to supply only the data that the
view actually needs at any given moment. The virtualisation architecture means that render
performance is governed by **visible cell count**, not dataset size, making it an excellent choice
for dashboards, data grids, and log viewers alike.