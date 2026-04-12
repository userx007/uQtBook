Now I'll create the detailed markdown document about SQLite with Qt SQL:The document covers the full topic across 10 sections:

1. **Introduction** — module overview, `.pro`/`CMake` setup
2. **Architecture Overview** — ASCII layer diagram showing how `QSqlDatabase` sits between your code and the SQLite file, plus a connection lifecycle diagram
3. **Opening SQLite Databases** — single & named connections, `QSQLITE_OPEN_READONLY`, PRAGMAs (WAL, foreign keys, cache), and schema initialization
4. **QSqlQuery** — SELECT with `next()`/`value()`, INSERT/UPDATE/DELETE, and transactions with a flow diagram
5. **Prepared Statements** — named (`:name`) and positional (`?`) placeholders, `execBatch()` for bulk inserts, and an ASCII illustration of why string interpolation is dangerous
6. **QSqlTableModel** — setup, connecting to `QTableView`, insert/edit/delete, custom `data()` override
7. **QSqlRelationalTableModel** — FK → display string resolution, `QSqlRelationalDelegate` for combo-box editing, `relationModel()` access
8. **QML Integration** — `setContextProperty()`, custom `roleNames()` for named role access, `Q_INVOKABLE` refresh/filter methods, and a QML `ListView` delegate example
9. **Error Handling** — a reusable `safeExec()` helper and `QSqlError::type()` decision tree
10. **Summary** — ASCII reference table of all topics + key takeaways

# 65. SQLite with Qt SQL (`QSqlDatabase`)

---

## Table of Contents

1. [Introduction](#introduction)
2. [Architecture Overview](#architecture-overview)
3. [Opening SQLite Databases](#opening-sqlite-databases)
4. [QSqlQuery — Direct SQL Execution](#qsqlquery)
5. [Prepared Statements & SQL Injection Prevention](#prepared-statements)
6. [QSqlTableModel — Table-Level Model](#qsqltablemodel)
7. [QSqlRelationalTableModel — Relational Model](#qsqlrelationaltablemodel)
8. [Exposing SQL Models to QML](#exposing-sql-models-to-qml)
9. [Error Handling](#error-handling)
10. [Summary](#summary)

---

## 1. Introduction <a name="introduction"></a>

Qt's SQL module (`QtSql`) provides a database-agnostic API that sits above multiple database drivers. **SQLite** is the most commonly used backend in Qt applications — it is file-based, zero-configuration, and ships with Qt as a built-in plugin (`QSQLITE`).

Key classes at a glance:

```
QtSql Module
├── QSqlDatabase        — Connection management
├── QSqlQuery           — Low-level SQL execution
├── QSqlRecord          — Row of data
├── QSqlError           — Error info
├── QSqlTableModel      — Editable model for a single table
├── QSqlRelationalTableModel — Model with foreign-key resolution
└── QSqlQueryModel      — Read-only model for arbitrary SELECT
```

Add to your `.pro` file or `CMakeLists.txt`:

```pro
# qmake
QT += sql
```

```cmake
# CMake
find_package(Qt6 REQUIRED COMPONENTS Sql)
target_link_libraries(MyApp PRIVATE Qt6::Sql)
```

---

## 2. Architecture Overview <a name="architecture-overview"></a>

```
+---------------------------------------------------------------+
|                      Application Layer                        |
|  +-----------------+  +------------------+  +--------------+  |
|  | QSqlTableModel  |  | QSqlQueryModel   |  | QSqlQuery    |  |
|  +-----------------+  +------------------+  +--------------+  |
|          |                    |                    |          |
|          +--------------------+--------------------+          |
|                               |                               |
|                    +---------------------+                    |
|                    |    QSqlDatabase     |                    |
|                    | (Connection Handle) |                    |
|                    +---------------------+                    |
|                               |                               |
|                    +---------------------+                    |
|                    |  QSQLITE Driver     |                    |
|                    | (Qt built-in plugin)|                    |
|                    +---------------------+                    |
|                               |                               |
|                    +---------------------+                    |
|                    |   SQLite Engine     |                    |
|                    |  (libsqlite3)       |                    |
|                    +---------------------+                    |
|                               |                               |
|                    +---------------------+                    |
|                    |  .sqlite / .db File |                    |
|                    |  (on disk or :memory:) |                 |
|                    +---------------------+                    |
+---------------------------------------------------------------+
```

### Connection Lifecycle

```
  open()          exec()/query()        close()
    |                   |                  |
[CLOSED] ---------> [OPEN] ----------> [CLOSED]
    ^                   |
    |           transaction()
    |           commit() / rollback()
    +------------------------------------------+
```

---

## 3. Opening SQLite Databases <a name="opening-sqlite-databases"></a>

### 3.1 Basic Connection

```cpp
// database_manager.h
#pragma once
#include <QSqlDatabase>
#include <QSqlError>
#include <QString>
#include <QDebug>

class DatabaseManager
{
public:
    // Opens (or creates) an SQLite database at the given path.
    // Pass ":memory:" for an in-memory database.
    static bool open(const QString &path,
                     const QString &connectionName = QSqlDatabase::defaultConnection)
    {
        QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE", connectionName);
        db.setDatabaseName(path);

        if (!db.open()) {
            qWarning() << "Cannot open database:" << db.lastError().text();
            return false;
        }

        qDebug() << "Database opened:" << path;
        return true;
    }

    // Closes and removes the named connection.
    static void close(const QString &connectionName = QSqlDatabase::defaultConnection)
    {
        {
            // QSqlDatabase must go out of scope before removeDatabase()
            QSqlDatabase db = QSqlDatabase::database(connectionName);
            db.close();
        }
        QSqlDatabase::removeDatabase(connectionName);
    }
};
```

### 3.2 Multiple Named Connections

```cpp
// Multiple simultaneous databases — useful for read/write split
// or accessing two separate files in the same application.

void setupConnections()
{
    // Primary database (read-write)
    {
        QSqlDatabase rw = QSqlDatabase::addDatabase("QSQLITE", "rw_conn");
        rw.setDatabaseName("/data/app.db");
        rw.open();
    }

    // Secondary database (read-only analytics)
    {
        QSqlDatabase ro = QSqlDatabase::addDatabase("QSQLITE", "ro_conn");
        ro.setDatabaseName("/data/analytics.db");
        ro.setConnectOptions("QSQLITE_OPEN_READONLY");
        ro.open();
    }
}

// Retrieve a named connection anywhere in the code:
QSqlDatabase db = QSqlDatabase::database("rw_conn");
```

### 3.3 Pragmas & Performance Tuning

```cpp
// Apply SQLite PRAGMAs immediately after open().
void applyPragmas(QSqlDatabase &db)
{
    QSqlQuery q(db);

    // WAL mode — better concurrent read performance
    q.exec("PRAGMA journal_mode=WAL");

    // Synchronous NORMAL — faster writes, safe enough for most apps
    q.exec("PRAGMA synchronous=NORMAL");

    // Foreign key enforcement (OFF by default in SQLite!)
    q.exec("PRAGMA foreign_keys=ON");

    // Page cache size (negative = kilobytes)
    q.exec("PRAGMA cache_size=-8000");   // ~8 MB cache
}
```

### 3.4 Schema Initialization

```cpp
bool createSchema(QSqlDatabase &db)
{
    QSqlQuery q(db);

    // Create tables only if they do not yet exist.
    const QStringList ddl = {
        R"(
        CREATE TABLE IF NOT EXISTS authors (
            id      INTEGER PRIMARY KEY AUTOINCREMENT,
            name    TEXT    NOT NULL,
            country TEXT
        ))",
        R"(
        CREATE TABLE IF NOT EXISTS books (
            id        INTEGER PRIMARY KEY AUTOINCREMENT,
            title     TEXT    NOT NULL,
            author_id INTEGER NOT NULL REFERENCES authors(id),
            year      INTEGER,
            price     REAL
        ))",
        R"(
        CREATE INDEX IF NOT EXISTS idx_books_author
            ON books(author_id)
        )"
    };

    for (const QString &stmt : ddl) {
        if (!q.exec(stmt)) {
            qWarning() << "DDL error:" << q.lastError().text();
            return false;
        }
    }
    return true;
}
```

---

## 4. `QSqlQuery` — Direct SQL Execution <a name="qsqlquery"></a>

`QSqlQuery` is the foundation. It executes arbitrary SQL and iterates over result sets.

### 4.1 Simple SELECT

```cpp
void listAuthors(QSqlDatabase &db)
{
    QSqlQuery q(db);
    q.exec("SELECT id, name, country FROM authors ORDER BY name");

    //  Result set navigation:
    //
    //  +--------+          next()         +--------+
    //  | Before |  --------------------> | Row 0  |
    //  | First  |                         +--------+
    //  +--------+                              |  next()
    //                                     +--------+
    //                                     | Row 1  |
    //                                     +--------+
    //                                          |  next() -> false (end)

    while (q.next()) {
        int    id      = q.value(0).toInt();
        QString name   = q.value(1).toString();
        QString country = q.value("country").toString();  // by column name

        qDebug() << id << name << country;
    }
}
```

### 4.2 INSERT / UPDATE / DELETE + `numRowsAffected`

```cpp
bool insertAuthor(QSqlDatabase &db, const QString &name, const QString &country)
{
    QSqlQuery q(db);
    q.exec(QString("INSERT INTO authors(name, country) VALUES('%1','%2')")
           .arg(name).arg(country));
    // ^^^  DO NOT do this in production — string interpolation = SQL injection!
    //      See Section 5 for prepared statements.

    qDebug() << "Rows inserted:" << q.numRowsAffected();
    qDebug() << "Last inserted rowid:" << q.lastInsertId();
    return q.lastError().type() == QSqlError::NoError;
}
```

### 4.3 Transactions

```cpp
void transferOwnership(QSqlDatabase &db, int bookId, int newAuthorId)
{
    db.transaction();

    QSqlQuery q(db);
    q.exec(QString("UPDATE books SET author_id=%1 WHERE id=%2")
           .arg(newAuthorId).arg(bookId));

    if (q.lastError().type() != QSqlError::NoError) {
        db.rollback();
        qWarning() << "Transfer failed, rolled back.";
        return;
    }

    db.commit();
    qDebug() << "Transfer committed.";
}
```

```
Transaction flow:
  db.transaction()
        |
   [Execute SQL statements]
        |
   +---------+          +-----------+
   | success |          |  failure  |
   +---------+          +-----------+
        |                    |
   db.commit()         db.rollback()
        |                    |
  [Changes saved]    [Changes discarded]
```

---

## 5. Prepared Statements & SQL Injection Prevention <a name="prepared-statements"></a>

**Prepared statements** (also called parameterised queries) separate SQL structure from data values. The database driver compiles the statement once, and data is bound as typed parameters — user input can never alter the SQL structure.

### 5.1 Named Placeholders (`:name`)

```cpp
bool insertBook(QSqlDatabase &db,
                const QString &title,
                int            authorId,
                int            year,
                double         price)
{
    QSqlQuery q(db);

    // Prepare once — the driver compiles the statement
    q.prepare(
        "INSERT INTO books (title, author_id, year, price) "
        "VALUES (:title, :author_id, :year, :price)"
    );

    // Bind values — no string interpolation, no injection risk
    q.bindValue(":title",     title);
    q.bindValue(":author_id", authorId);
    q.bindValue(":year",      year);
    q.bindValue(":price",     price);

    if (!q.exec()) {
        qWarning() << "Insert failed:" << q.lastError().text();
        return false;
    }
    return true;
}
```

### 5.2 Positional Placeholders (`?`)

```cpp
bool updateBook(QSqlDatabase &db, int bookId, const QString &newTitle, double newPrice)
{
    QSqlQuery q(db);
    q.prepare("UPDATE books SET title = ?, price = ? WHERE id = ?");

    q.addBindValue(newTitle);
    q.addBindValue(newPrice);
    q.addBindValue(bookId);

    return q.exec();
}
```

### 5.3 Batch Execution

```cpp
// Insert many rows efficiently with a single prepare + batch exec.
void bulkInsertAuthors(QSqlDatabase &db,
                       const QStringList &names,
                       const QStringList &countries)
{
    QSqlQuery q(db);
    q.prepare("INSERT INTO authors(name, country) VALUES(?, ?)");

    // QVariantList — one entry per row
    QVariantList nameList, countryList;
    for (int i = 0; i < names.size(); ++i) {
        nameList    << names.at(i);
        countryList << countries.at(i);
    }

    q.addBindValue(nameList);
    q.addBindValue(countryList);

    db.transaction();
    if (!q.execBatch()) {
        qWarning() << "Batch insert failed:" << q.lastError().text();
        db.rollback();
    } else {
        db.commit();
        qDebug() << "Batch inserted" << names.size() << "authors.";
    }
}
```

### 5.4 Why String Interpolation is Dangerous

```
  Malicious input:  name = "'; DROP TABLE authors; --"

  Interpolated SQL:
    INSERT INTO authors(name) VALUES(''; DROP TABLE authors; --')
                                     ^^^^^^^^^^^^^^^^^^^^^^^^^^
                                     Second statement executes!

  Prepared statement (safe):
    INSERT INTO authors(name) VALUES(?)
    Bound value: "'; DROP TABLE authors; --"
                  ^^^^^^^^^^^^^^^^^^^^^^^^^^
                  Treated as a literal string, never parsed as SQL.
```

---

## 6. `QSqlTableModel` — Table-Level Model <a name="qsqltablemodel"></a>

`QSqlTableModel` implements the `QAbstractTableModel` interface for a **single database table**. It can be connected directly to `QTableView` for display and editing without writing SQL manually.

### 6.1 Basic Setup

```cpp
// bookstablemodel.h
#pragma once
#include <QSqlTableModel>

class BooksTableModel : public QSqlTableModel
{
    Q_OBJECT
public:
    explicit BooksTableModel(QObject *parent = nullptr,
                              QSqlDatabase db = QSqlDatabase())
        : QSqlTableModel(parent, db)
    {
        setTable("books");

        // OnManualSubmit: changes only saved when submitAll() called
        // OnRowChange:   saves on moving to next row
        // OnFieldChange: saves on every field edit
        setEditStrategy(QSqlTableModel::OnManualSubmit);

        setHeaderData(0, Qt::Horizontal, "ID");
        setHeaderData(1, Qt::Horizontal, "Title");
        setHeaderData(2, Qt::Horizontal, "Author ID");
        setHeaderData(3, Qt::Horizontal, "Year");
        setHeaderData(4, Qt::Horizontal, "Price");

        select();  // Fetch the first page of data
    }
};
```

### 6.2 Connecting to a View

```cpp
// mainwindow.cpp
void MainWindow::setupBooksView()
{
    auto *model = new BooksTableModel(this, QSqlDatabase::database());

    // Optional filter (appended to WHERE clause)
    model->setFilter("year >= 2000");

    // Sort by title ascending
    model->setSort(1, Qt::AscendingOrder);
    model->select();

    ui->tableView->setModel(model);
    ui->tableView->hideColumn(0);           // Hide the id column
    ui->tableView->resizeColumnsToContents();
}
```

### 6.3 Insert, Edit, Delete

```cpp
// Insert a new row
void MainWindow::onAddBook()
{
    int row = model->rowCount();
    model->insertRow(row);

    QModelIndex idx = model->index(row, 1);   // title column
    model->setData(idx, "New Book Title");

    idx = model->index(row, 3);               // year column
    model->setData(idx, 2024);

    // With OnManualSubmit, nothing hits the DB until:
    if (!model->submitAll()) {
        qWarning() << model->lastError().text();
        model->revertAll();
    }
}

// Delete selected row
void MainWindow::onDeleteBook()
{
    QModelIndex idx = ui->tableView->currentIndex();
    if (idx.isValid()) {
        model->removeRow(idx.row());
        model->submitAll();
    }
}
```

### 6.4 Custom SQL Column Display

```cpp
// Override data() to format Price with currency symbol
QVariant BooksTableModel::data(const QModelIndex &index, int role) const
{
    QVariant raw = QSqlTableModel::data(index, role);

    if (role == Qt::DisplayRole && index.column() == 4) {
        // column 4 = price
        return QString("€ %1").arg(raw.toDouble(), 0, 'f', 2);
    }
    return raw;
}
```

---

## 7. `QSqlRelationalTableModel` — Relational Model <a name="qsqlrelationaltablemodel"></a>

`QSqlRelationalTableModel` extends `QSqlTableModel` by replacing foreign-key integer values with human-readable data from the referenced table. It also provides a delegate that renders a combo-box for FK columns in edit mode.

```
  books table                       authors table
  +-----------+------------+        +----+------------------+
  | author_id |   title    |        | id |       name       |
  +-----------+------------+        +----+------------------+
  |     1     | Dune       |   -->  |  1 | Frank Herbert    |
  |     2     | Foundation |   -->  |  2 | Isaac Asimov     |
  +-----------+------------+        +----+------------------+

  After setRelation():
  +--------------------------+------------+
  |       author_name        |   title    |
  +--------------------------+------------+
  | Frank Herbert            | Dune       |
  | Isaac Asimov             | Foundation |
  +--------------------------+------------+
```

### 7.1 Setup

```cpp
// booksrelationalmodel.cpp
#include <QSqlRelationalTableModel>
#include <QSqlRelation>
#include <QSqlRelationalDelegate>

void MainWindow::setupRelationalModel()
{
    auto *model = new QSqlRelationalTableModel(this, QSqlDatabase::database());

    model->setTable("books");
    model->setEditStrategy(QSqlRelationalTableModel::OnManualSubmit);

    // Column 2 = author_id → look up "name" in the "authors" table
    //   QSqlRelation(referenced_table, referenced_key_column, display_column)
    model->setRelation(2, QSqlRelation("authors", "id", "name"));

    model->setHeaderData(0, Qt::Horizontal, "ID");
    model->setHeaderData(1, Qt::Horizontal, "Title");
    model->setHeaderData(2, Qt::Horizontal, "Author");
    model->setHeaderData(3, Qt::Horizontal, "Year");
    model->setHeaderData(4, Qt::Horizontal, "Price (€)");

    model->select();

    ui->tableView->setModel(model);

    // QSqlRelationalDelegate renders a QComboBox for FK columns
    ui->tableView->setItemDelegate(new QSqlRelationalDelegate(ui->tableView));
    ui->tableView->hideColumn(0);
    ui->tableView->resizeColumnsToContents();
}
```

### 7.2 Accessing the Relation Model (for ComboBox Population)

```cpp
// Retrieve the sub-model for the "author" relation column (index 2)
QSqlTableModel *authorsModel = relationalModel->relationModel(2);

// Populate a standalone combo box from it
for (int i = 0; i < authorsModel->rowCount(); ++i) {
    QString name = authorsModel->data(authorsModel->index(i, 1)).toString();
    ui->authorCombo->addItem(name);
}
```

---

## 8. Exposing SQL Models to QML <a name="exposing-sql-models-to-qml"></a>

Qt Quick (QML) can consume any `QAbstractItemModel` subclass — including `QSqlTableModel` and `QSqlRelationalTableModel` — as long as you:
1. Register the model with the QML engine, **or**
2. Set it as a context property on the root context.

### 8.1 Architecture

```
  C++ Side                          QML Side
  +--------------------------+      +---------------------------+
  | QSqlRelationalTableModel |      | ListView / TableView      |
  |  .setTable("books")      | <--> |   model: booksModel       |
  |  .select()               |      |   delegate: ItemDelegate  |
  +--------------------------+      +---------------------------+
            ^
            | setContextProperty("booksModel", model)
            |
  +--------------------+
  | QQmlApplicationEngine |
  +--------------------+
```

### 8.2 C++ — Expose Model as Context Property

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QSqlDatabase>
#include <QSqlRelationalTableModel>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // 1. Open database
    QSqlDatabase db = QSqlDatabase::addDatabase("QSQLITE");
    db.setDatabaseName("library.db");
    db.open();

    // (createSchema + seed data omitted for brevity)

    // 2. Build the model
    auto *booksModel = new QSqlRelationalTableModel(nullptr, db);
    booksModel->setTable("books");
    booksModel->setRelation(2, QSqlRelation("authors", "id", "name"));
    booksModel->setHeaderData(1, Qt::Horizontal, "Title");
    booksModel->setHeaderData(2, Qt::Horizontal, "Author");
    booksModel->setHeaderData(3, Qt::Horizontal, "Year");
    booksModel->select();

    // 3. Expose to QML
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty("booksModel", booksModel);
    engine.load(QUrl("qrc:/main.qml"));

    return app.exec();
}
```

### 8.3 Custom Roles for Convenient QML Access

By default `QSqlTableModel` only exposes `Qt::DisplayRole`. Override `roleNames()` to add named roles usable in QML delegates:

```cpp
// sqlrolemodel.h
#pragma once
#include <QSqlTableModel>

class BooksRoleModel : public QSqlTableModel
{
    Q_OBJECT
public:
    enum Roles {
        TitleRole   = Qt::UserRole + 1,
        AuthorRole,
        YearRole,
        PriceRole
    };
    Q_ENUM(Roles)

    explicit BooksRoleModel(QObject *parent = nullptr,
                            QSqlDatabase db = QSqlDatabase())
        : QSqlTableModel(parent, db)
    {
        setTable("books");
        select();
    }

    QHash<int, QByteArray> roleNames() const override
    {
        QHash<int, QByteArray> roles;
        roles[TitleRole]  = "title";
        roles[AuthorRole] = "authorId";
        roles[YearRole]   = "year";
        roles[PriceRole]  = "price";
        return roles;
    }

    QVariant data(const QModelIndex &index, int role) const override
    {
        if (!index.isValid())
            return {};

        // Map custom roles to table columns
        // columns: 0=id, 1=title, 2=author_id, 3=year, 4=price
        switch (role) {
        case TitleRole:   return QSqlTableModel::data(this->index(index.row(), 1), Qt::DisplayRole);
        case AuthorRole:  return QSqlTableModel::data(this->index(index.row(), 2), Qt::DisplayRole);
        case YearRole:    return QSqlTableModel::data(this->index(index.row(), 3), Qt::DisplayRole);
        case PriceRole:   return QSqlTableModel::data(this->index(index.row(), 4), Qt::DisplayRole);
        default:          return QSqlTableModel::data(index, role);
        }
    }
};
```

### 8.4 QML — ListView Consuming the Model

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    visible: true
    width: 640
    height: 480
    title: "Library"

    ListView {
        anchors.fill: parent
        model: booksModel        // injected via setContextProperty

        delegate: Rectangle {
            width: ListView.view.width
            height: 60
            color: index % 2 === 0 ? "#f0f4f8" : "#ffffff"

            RowLayout {
                anchors { fill: parent; margins: 8 }

                Column {
                    Layout.fillWidth: true
                    Text {
                        text: model.title        // custom role
                        font.bold: true
                        font.pixelSize: 15
                    }
                    Text {
                        text: model.authorId + "  ·  " + model.year
                        color: "#666"
                        font.pixelSize: 12
                    }
                }

                Text {
                    text: "€ " + parseFloat(model.price).toFixed(2)
                    font.pixelSize: 14
                    color: "#2a7ae2"
                }
            }
        }
    }
}
```

### 8.5 Triggering Refresh from QML

```cpp
// Expose a Q_INVOKABLE so QML can force a model refresh
class BooksRoleModel : public QSqlTableModel
{
    Q_OBJECT
    // ...
public:
    Q_INVOKABLE void refresh() { select(); }
    Q_INVOKABLE void filterByYear(int year) {
        setFilter(year > 0 ? QString("year >= %1").arg(year) : QString());
        select();
    }
};
```

```qml
Button {
    text: "Refresh"
    onClicked: booksModel.refresh()
}

SpinBox {
    from: 1900; to: 2100; value: 2000
    onValueChanged: booksModel.filterByYear(value)
}
```

---

## 9. Error Handling <a name="error-handling"></a>

```cpp
// Comprehensive error handling pattern
bool safeExec(QSqlQuery &q, const QString &context = {})
{
    if (!q.exec()) {
        QSqlError err = q.lastError();
        qCritical().noquote()
            << QString("[SQL ERROR] %1\n"
                       "  Type:    %2\n"
                       "  Driver:  %3\n"
                       "  DB:      %4\n"
                       "  Query:   %5")
               .arg(context)
               .arg(err.type())       // NoError/ConnectionError/StatementError/etc.
               .arg(err.driverText())
               .arg(err.databaseText())
               .arg(q.lastQuery());
        return false;
    }
    return true;
}

// Error type decision tree:
//
//   QSqlError::type()
//   ├── NoError          → success
//   ├── ConnectionError  → database unreachable; try reconnect
//   ├── StatementError   → bad SQL syntax or constraint violation
//   ├── TransactionError → begin/commit/rollback failed
//   └── UnknownError     → driver-specific; inspect databaseText()
```

---

## 10. Summary <a name="summary"></a>

```
+---------------------------------------------------------------+
|                  Qt SQL + SQLite — Summary                    |
+-------------------+-------------------------------------------+
| Topic             | Key Points                                |
+-------------------+-------------------------------------------+
| QSqlDatabase      | addDatabase("QSQLITE") + setDatabaseName  |
|                   | Named connections for multiple databases  |
|                   | Always removeDatabase() after close()     |
+-------------------+-------------------------------------------+
| QSqlQuery         | Low-level: exec(), next(), value()        |
|                   | Transactions: transaction/commit/rollback |
|                   | Batch inserts via execBatch()             |
+-------------------+-------------------------------------------+
| Prepared          | ALWAYS use prepare() + bindValue()        |
| Statements        | Prevents SQL injection completely         |
|                   | Named (:name) positional (?) placeholders |
+-------------------+-------------------------------------------+
| QSqlTableModel    | No SQL needed for CRUD on one table       |
|                   | Three edit strategies (Manual/Row/Field)  |
|                   | Filter + Sort via setFilter/setSort       |
+-------------------+-------------------------------------------+
| QSqlRelational-   | Resolves FK integer → display string      |
| TableModel        | Use QSqlRelationalDelegate for combo-box  |
|                   | relationModel() for sub-model access      |
+-------------------+-------------------------------------------+
| QML Integration   | setContextProperty() exposes model to QML |
|                   | Override roleNames() for named role access|
|                   | Q_INVOKABLE methods callable from QML     |
+-------------------+-------------------------------------------+
| Error Handling    | Check lastError() after every exec()      |
|                   | Use QSqlError::type() to classify errors  |
+-------------------+-------------------------------------------+
```

### Key Takeaways

- **Always use prepared statements** (`prepare()` + `bindValue()`) for any query that incorporates user input. String interpolation with `QString::arg()` is a security risk.
- **`QSqlTableModel`** is the sweet spot for simple CRUD screens: pair it with `QTableView` and you get full editing with almost no code.
- **`QSqlRelationalTableModel`** resolves foreign keys transparently — add `QSqlRelationalDelegate` to make FK columns editable via combo-box.
- **QML integration** requires overriding `roleNames()` to give model columns semantic names; expose the model via `setContextProperty()` and optionally add `Q_INVOKABLE` methods for filtering/refreshing.
- **Enable `PRAGMA foreign_keys=ON`** after every new connection — SQLite disables FK enforcement by default.
- **WAL journal mode** (`PRAGMA journal_mode=WAL`) significantly improves read/write concurrency in multi-threaded applications.
- **Name your connections** whenever you use more than one database, and always call `QSqlDatabase::removeDatabase()` after closing to avoid Qt's connection-leak warnings.

---

*Qt documentation references: `QSqlDatabase`, `QSqlQuery`, `QSqlTableModel`, `QSqlRelationalTableModel`, `QSqlError`, `QSqlRelation`, `QSqlRelationalDelegate`.*