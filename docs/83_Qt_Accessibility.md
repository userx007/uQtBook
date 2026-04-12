# 83. Qt Accessibility (QAccessible)

**Architecture & Core Concepts** — the three-layer bridge (Qt → AT-SPI2/IAccessible2 → NVDA/Orca/VoiceOver) rendered as ASCII diagrams, with the full accessibility tree model shown structurally.

**`QAccessibleInterface` implementation** — a complete, buildable `RatingWidget` + `AccessibleRatingWidget` example implementing all three mixin interfaces (`ValueInterface`, `ActionInterface`, and the base widget interface) with `interface_cast` wiring.

**All four mixin interfaces** — `QAccessibleTextInterface` (with `attributes()`, `characterRect()`, editable text), `QAccessibleValueInterface`, `QAccessibleActionInterface` (custom action names + key bindings), and `QAccessibleTableInterface`.

**QML `Accessible` attached object** — buttons, sliders, list delegates, and busy indicators with proper role/name/description/action wiring.

**Event system** — every event type (value change, state change, text insert/remove/cursor, table model change, alerts) with the `isActive()` guard pattern.

**Testing** — `QTestAccessibility` unit test, NVDA/Orca inspection flows as ASCII diagrams, and manual checklists for both platforms.

**WCAG 2.1** — all four principles mapped to Qt APIs, plus a self-contained contrast ratio calculator implementing the WCAG relative luminance formula.

**Summary** — a five-layer quick-reference box and a pitfalls table.


> Implementing `QAccessibleInterface` for custom widgets, the `Accessible{}` attached object
> in QML, testing with screen readers (NVDA, Orca), and WCAG compliance.

---

## Table of Contents

1. [Overview and Architecture](#1-overview-and-architecture)
2. [The Accessibility Tree](#2-the-accessibility-tree)
3. [QAccessibleInterface — The Core Contract](#3-qaccessibleinterface--the-core-contract)
4. [Implementing a Custom Accessible Widget](#4-implementing-a-custom-accessible-widget)
5. [Accessible Roles and States](#5-accessible-roles-and-states)
6. [Accessible Text Interface](#6-accessible-text-interface)
7. [Accessible Value Interface](#7-accessible-value-interface)
8. [Accessible Action Interface](#8-accessible-action-interface)
9. [Accessible Table Interface](#9-accessible-table-interface)
10. [Registering Custom Accessible Factories](#10-registering-custom-accessible-factories)
11. [QML: The Accessible Attached Object](#11-qml-the-accessible-attached-object)
12. [Event Notification](#12-event-notification)
13. [Testing with Screen Readers (NVDA, Orca)](#13-testing-with-screen-readers-nvda-orca)
14. [WCAG Compliance in Qt Applications](#14-wcag-compliance-in-qt-applications)
15. [Practical Complete Example](#15-practical-complete-example)
16. [Summary](#16-summary)

---

## 1. Overview and Architecture

Qt Accessibility is the subsystem that exposes application UI elements to **Assistive Technology (AT)**
tools — screen readers, braille displays, voice control software, switch access devices, and magnifiers.
It works by building a logical tree of objects (the *accessibility tree*) that mirrors the visual widget
hierarchy, and bridges it to platform-native accessibility APIs:

```
  ┌─────────────────────────────────────────────────────────────────────┐
  │                        Qt Application                               │
  │                                                                     │
  │   ┌───────────┐    ┌──────────────────┐    ┌─────────────────────┐  │
  │   │  QWidget  │    │ QAccessibleWidget│    │  QAccessible (reg.) │  │
  │   │  (visual) │───>│ (accessibility   │<───│  Factory / Plugin   │  │
  │   │           │    │  interface impl) │    └─────────────────────┘  │
  │   └───────────┘    └────────┬─────────┘                             │
  │                             │                                       │
  └─────────────────────────────┼───────────────────────────────────────┘
                                │
              ┌─────────────────▼───────────────────┐
              │       Qt AT-SPI / IAccessible2      │
              │  (platform bridge — Windows/Linux/  │
              │   macOS/Android)                    │
              └─────────────┬───────────────────────┘
                            │
         ┌──────────────────┼──────────────────┐
         ▼                  ▼                  ▼
   ┌──────────┐      ┌──────────┐      ┌────────────┐
   │  NVDA    │      │  Orca    │      │  VoiceOver │
   │(Windows) │      │ (Linux)  │      │  (macOS)   │
   └──────────┘      └──────────┘      └────────────┘
```

**Key classes:**

| Class / Function                  | Purpose                                                |
|-----------------------------------|--------------------------------------------------------|
| `QAccessible`                     | Namespace: factory registration, event firing          |
| `QAccessibleInterface`            | Abstract interface every accessible object must implement |
| `QAccessibleWidget`               | Default implementation for `QWidget` subclasses        |
| `QAccessibleEvent`                | Carries event data to the AT bridge                    |
| `QAccessibleTextInterface`        | Mixin for text-bearing objects                         |
| `QAccessibleValueInterface`       | Mixin for slider/spinner-type objects                  |
| `QAccessibleActionInterface`      | Mixin for objects with named actions                   |
| `QAccessibleTableInterface`       | Mixin for table/grid objects                           |
| `QAccessible::installFactory()`   | Registers a custom factory function                    |

---

## 2. The Accessibility Tree

Every running Qt application has one accessibility tree rooted at the top-level window.
Each node corresponds to one `QAccessibleInterface`.

```
  Window (role: Window)
  ├── MenuBar (role: MenuBar)
  │   ├── File (role: MenuItem)
  │   └── Help (role: MenuItem)
  ├── ToolBar (role: ToolBar)
  │   ├── Open  (role: Button)
  │   └── Save  (role: Button)
  └── CentralWidget (role: Client)
      ├── Sidebar (role: Tree)
      │   ├── Item 1  (role: TreeItem)
      │   └── Item 2  (role: TreeItem)
      └── Editor (role: EditableText)
          └── [text content, caret, selection]
```

**Navigation model:**

```
  parent()          child(n)
      ▲                 ▼
      │    ◄── ──►      │
  [sibling]  [self]  [child]

  indexOfChild(iface)   → integer index
  childCount()          → number of children
  child(index)          → QAccessibleInterface*
  parent()              → QAccessibleInterface*
```

---

## 3. QAccessibleInterface — The Core Contract

Every custom accessible object must implement these pure virtual methods:

```cpp
// qaccessibleinterface.h (simplified)
class QAccessibleInterface
{
public:
    // --- Identity & hierarchy ---
    virtual bool         isValid()          const = 0;
    virtual QObject     *object()           const = 0;
    virtual QAccessibleInterface *parent()  const = 0;
    virtual QAccessibleInterface *child(int index) const = 0;
    virtual int          childCount()       const = 0;
    virtual int          indexOfChild(const QAccessibleInterface *) const = 0;

    // --- Geometry ---
    virtual QRect        rect()             const = 0;

    // --- Semantics ---
    virtual QString      text(QAccessible::Text t) const = 0;
    virtual QAccessible::Role role()        const = 0;
    virtual QAccessible::State state()      const = 0;

    // --- Optional mixins (return nullptr if unsupported) ---
    virtual void        *interface_cast(QAccessible::InterfaceType t) { return nullptr; }
};
```

`text()` is called with one of:

```
QAccessible::Name         — primary label ("Submit button")
QAccessible::Description  — longer description
QAccessible::Value        — current value ("75%")
QAccessible::Help         — tooltip / hint text
QAccessible::Accelerator  — keyboard shortcut ("Alt+S")
```

---

## 4. Implementing a Custom Accessible Widget

### 4.1 The Widget

```cpp
// ratingwidget.h
#pragma once
#include <QWidget>

/**
 * A star-rating widget: 1–5 stars, keyboard navigable.
 *
 *  Visual:  ★ ★ ★ ☆ ☆   (3 out of 5)
 */
class RatingWidget : public QWidget
{
    Q_OBJECT
    Q_PROPERTY(int rating READ rating WRITE setRating NOTIFY ratingChanged)
public:
    explicit RatingWidget(QWidget *parent = nullptr);

    int  rating() const { return m_rating; }
    void setRating(int r);

    QSize sizeHint() const override;

signals:
    void ratingChanged(int newRating);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *)   override;
    void focusInEvent(QFocusEvent *)  override;
    void focusOutEvent(QFocusEvent *) override;

private:
    int m_rating = 0;        // 0–5
    static constexpr int kStars     = 5;
    static constexpr int kStarSize  = 24;
    static constexpr int kPadding   = 4;
};
```

```cpp
// ratingwidget.cpp
#include "ratingwidget.h"
#include <QPainter>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QAccessibleEvent>

RatingWidget::RatingWidget(QWidget *parent)
    : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
}

void RatingWidget::setRating(int r)
{
    r = qBound(0, r, kStars);
    if (r == m_rating) return;
    m_rating = r;
    update();
    emit ratingChanged(m_rating);

    // Notify the AT bridge that our value changed
    QAccessibleValueChangeEvent ev(this, m_rating);
    QAccessible::updateAccessibility(&ev);
}

QSize RatingWidget::sizeHint() const
{
    return {kStars * (kStarSize + kPadding), kStarSize + kPadding};
}

void RatingWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    for (int i = 0; i < kStars; ++i) {
        QColor c = (i < m_rating) ? Qt::yellow : Qt::lightGray;
        p.setBrush(c);
        p.setPen(Qt::darkGray);
        int x = i * (kStarSize + kPadding) + kPadding / 2;
        // Draw simplified star (polygon omitted for brevity — use QPainterPath in practice)
        p.drawEllipse(x, kPadding / 2, kStarSize, kStarSize);
    }
    // Focus indicator
    if (hasFocus()) {
        p.setPen(QPen(Qt::blue, 2, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawRect(rect().adjusted(1, 1, -1, -1));
    }
}

void RatingWidget::mousePressEvent(QMouseEvent *ev)
{
    int star = ev->pos().x() / (kStarSize + kPadding) + 1;
    setRating(star);
}

void RatingWidget::keyPressEvent(QKeyEvent *ev)
{
    if      (ev->key() == Qt::Key_Right) setRating(m_rating + 1);
    else if (ev->key() == Qt::Key_Left)  setRating(m_rating - 1);
    else if (ev->key() == Qt::Key_Home)  setRating(1);
    else if (ev->key() == Qt::Key_End)   setRating(kStars);
    else QWidget::keyPressEvent(ev);
}

void RatingWidget::focusInEvent(QFocusEvent *ev)
{
    QWidget::focusInEvent(ev);
    QAccessibleEvent fev(this, QAccessible::Focus);
    QAccessible::updateAccessibility(&fev);
}

void RatingWidget::focusOutEvent(QFocusEvent *ev)
{
    QWidget::focusOutEvent(ev);
    update();
}
```

### 4.2 The Accessible Interface

```cpp
// accessibleratingwidget.h
#pragma once
#include <QAccessibleWidget>
#include <QAccessibleValueInterface>
#include <QAccessibleActionInterface>
#include "ratingwidget.h"

class AccessibleRatingWidget
    : public QAccessibleWidget          // handles hierarchy + basic geometry
    , public QAccessibleValueInterface  // exposes currentValue / min / max
    , public QAccessibleActionInterface // exposes "increase" / "decrease"
{
public:
    explicit AccessibleRatingWidget(RatingWidget *w)
        : QAccessibleWidget(w, QAccessible::Slider) {}

    // --- QAccessibleInterface overrides ---
    QString text(QAccessible::Text t) const override;
    QAccessible::State state()        const override;

    // --- interface_cast: tell Qt which mixins we support ---
    void *interface_cast(QAccessible::InterfaceType t) override;

    // --- QAccessibleValueInterface ---
    QVariant currentValue()  const override;
    QVariant maximumValue()  const override;
    QVariant minimumValue()  const override;
    QVariant minimumStepSize() const override { return 1; }
    void setCurrentValue(const QVariant &val) override;

    // --- QAccessibleActionInterface ---
    QStringList actionNames()    const override;
    void        doAction(const QString &name) override;
    QStringList keyBindingsForAction(const QString &name) const override;

private:
    RatingWidget *rating() const
    { return static_cast<RatingWidget*>(object()); }
};
```

```cpp
// accessibleratingwidget.cpp
#include "accessibleratingwidget.h"
#include <QAccessible>

// ── text() ──────────────────────────────────────────────────────────────────
QString AccessibleRatingWidget::text(QAccessible::Text t) const
{
    switch (t) {
    case QAccessible::Name:
        // A label() set via a buddy QLabel will be picked up automatically by
        // QAccessibleWidget::text(Name). We enrich it here if absent.
        {
            QString base = QAccessibleWidget::text(t);
            return base.isEmpty() ? QStringLiteral("Star rating") : base;
        }
    case QAccessible::Description:
        return QStringLiteral("Rate from 1 to 5 stars using arrow keys");
    case QAccessible::Value:
        return QStringLiteral("%1 out of 5 stars").arg(rating()->rating());
    case QAccessible::Help:
        return QStringLiteral("Press Left/Right to adjust the rating");
    default:
        return QAccessibleWidget::text(t);
    }
}

// ── state() ─────────────────────────────────────────────────────────────────
QAccessible::State AccessibleRatingWidget::state() const
{
    QAccessible::State s = QAccessibleWidget::state();
    if (rating()->rating() == 0)
        s.checkStateMixed = false;   // no indeterminate state
    return s;
}

// ── interface_cast() ────────────────────────────────────────────────────────
void *AccessibleRatingWidget::interface_cast(QAccessible::InterfaceType t)
{
    switch (t) {
    case QAccessible::ValueInterface:
        return static_cast<QAccessibleValueInterface*>(this);
    case QAccessible::ActionInterface:
        return static_cast<QAccessibleActionInterface*>(this);
    default:
        return QAccessibleWidget::interface_cast(t);
    }
}

// ── QAccessibleValueInterface ────────────────────────────────────────────────
QVariant AccessibleRatingWidget::currentValue()  const { return rating()->rating(); }
QVariant AccessibleRatingWidget::maximumValue()  const { return 5; }
QVariant AccessibleRatingWidget::minimumValue()  const { return 0; }

void AccessibleRatingWidget::setCurrentValue(const QVariant &val)
{
    rating()->setRating(val.toInt());
}

// ── QAccessibleActionInterface ───────────────────────────────────────────────
QStringList AccessibleRatingWidget::actionNames() const
{
    return {QAccessibleActionInterface::increaseAction(),
            QAccessibleActionInterface::decreaseAction()};
}

void AccessibleRatingWidget::doAction(const QString &name)
{
    if (name == QAccessibleActionInterface::increaseAction())
        rating()->setRating(rating()->rating() + 1);
    else if (name == QAccessibleActionInterface::decreaseAction())
        rating()->setRating(rating()->rating() - 1);
}

QStringList AccessibleRatingWidget::keyBindingsForAction(const QString &name) const
{
    if (name == QAccessibleActionInterface::increaseAction())
        return {QStringLiteral("Right")};
    if (name == QAccessibleActionInterface::decreaseAction())
        return {QStringLiteral("Left")};
    return {};
}
```

---

## 5. Accessible Roles and States

### Roles (most common)

```
QAccessible::Button          — push button
QAccessible::CheckBox        — checkable item
QAccessible::RadioButton     — one-of-N choice
QAccessible::ComboBox        — drop-down selector
QAccessible::EditableText    — single or multi-line editor
QAccessible::Slider          — continuous or stepped value control
QAccessible::SpinBox         — numeric up/down
QAccessible::ProgressBar     — indeterminate or percentage progress
QAccessible::StaticText      — label / read-only text
QAccessible::List            — list container
QAccessible::ListItem        — item within a list
QAccessible::Tree            — tree container
QAccessible::TreeItem        — item within a tree
QAccessible::Table           — tabular grid
QAccessible::ColumnHeader    — header cell above column
QAccessible::RowHeader       — header cell left of row
QAccessible::Dialog          — modal/non-modal dialog
QAccessible::Window          — top-level window
QAccessible::MenuItem        — menu entry
QAccessible::Separator       — visual/logical divider
QAccessible::Graphic         — image / icon
QAccessible::Client          — generic container
```

### State flags (bitfield in `QAccessible::State`)

```
State flag             Meaning
──────────────────     ──────────────────────────────────────────────
disabled               Widget is non-interactive
invisible              Not visible
offscreen              Exists but scrolled/clipped out of view
focusable              Can receive keyboard focus
focused                Currently has keyboard focus
selected               Part of a selection
checked                Boolean ON
pressed                Momentarily pressed (buttons)
expandable             Has children that can be revealed
expanded               Children currently visible
collapsed              Children hidden
readOnly               Visible but not editable
busy                   Async operation in progress
modal                  Blocks input to other windows
animated               Currently playing an animation
hasPopup               Activating opens a popup
passwordEdit           Input is masked (password field)
invalid                Contains validation error
```

```cpp
// Example: dynamic state reflecting widget conditions
QAccessible::State AccessibleMyWidget::state() const
{
    QAccessible::State s = QAccessibleWidget::state();

    s.checked    = m_widget->isChecked();
    s.readOnly   = !m_widget->isEditable();
    s.busy       = m_widget->isLoading();
    s.invalid    = !m_widget->isValid();     // WCAG: aria-invalid equivalent
    s.expandable = m_widget->hasChildren();
    s.expanded   = m_widget->isExpanded();

    return s;
}
```

---

## 6. Accessible Text Interface

Used by any widget that displays editable or read-only text (editors, labels with selection, etc.).

```cpp
// accessibletexteditor.h
#pragma once
#include <QAccessibleWidget>
#include <QAccessibleTextInterface>
#include <QAccessibleEditableTextInterface>

class MyTextEditor;

class AccessibleTextEditor
    : public QAccessibleWidget
    , public QAccessibleTextInterface
    , public QAccessibleEditableTextInterface
{
public:
    explicit AccessibleTextEditor(MyTextEditor *w);

    void *interface_cast(QAccessible::InterfaceType t) override;

    // ── QAccessibleTextInterface ─────────────────────────────────────────────
    // Selection
    void selection(int selectionIndex,
                   int *startOffset, int *endOffset) const override;
    int  selectionCount() const override;
    void addSelection(int startOffset, int endOffset) override;
    void removeSelection(int selectionIndex) override;
    void setSelection(int selectionIndex,
                      int startOffset, int endOffset) override;

    // Cursor
    int  cursorPosition() const override;
    void setCursorPosition(int position) override;

    // Text access
    QString text(int startOffset, int endOffset) const override;
    int     characterCount() const override;

    // Geometry
    QRect characterRect(int offset) const override;

    // Boundary-aware navigation (word, line, sentence, etc.)
    int   offsetAtPoint(const QPoint &point) const override;
    void  scrollToSubstring(int startIndex, int endIndex) override;
    QString attributes(int offset,
                       int *startOffset, int *endOffset) const override;

    // ── QAccessibleEditableTextInterface ────────────────────────────────────
    void insertText(int offset, const QString &text) override;
    void deleteText(int startOffset, int endOffset) override;
    void replaceText(int startOffset, int endOffset,
                     const QString &text) override;

private:
    MyTextEditor *editor() const;
};
```

```cpp
// Partial implementation of the text interface
QString AccessibleTextEditor::text(int start, int end) const
{
    return editor()->toPlainText().mid(start, end - start);
}

int AccessibleTextEditor::characterCount() const
{
    return editor()->toPlainText().length();
}

int AccessibleTextEditor::cursorPosition() const
{
    return editor()->textCursor().position();
}

void AccessibleTextEditor::setCursorPosition(int position)
{
    QTextCursor cur = editor()->textCursor();
    cur.setPosition(position);
    editor()->setTextCursor(cur);
}

QRect AccessibleTextEditor::characterRect(int offset) const
{
    QTextCursor cur(editor()->document());
    cur.setPosition(offset);
    QRect r = editor()->cursorRect(cur);
    r.setWidth(QFontMetrics(editor()->font()).averageCharWidth());
    // Map to global screen coordinates (required by AT bridges)
    return QRect(editor()->mapToGlobal(r.topLeft()), r.size());
}

QString AccessibleTextEditor::attributes(int offset,
                                          int *startOffset,
                                          int *endOffset) const
{
    // Return CSS-like attribute string describing formatting at offset.
    // AT bridges use this for font announcement (bold, italic, size, etc.)
    QTextCursor cur(editor()->document());
    cur.setPosition(offset);
    QTextCharFormat fmt = cur.charFormat();

    // Find the run extents
    cur.select(QTextCursor::WordUnderCursor);
    *startOffset = cur.selectionStart();
    *endOffset   = cur.selectionEnd();

    return QStringLiteral("font-weight:%1;font-style:%2;font-size:%3pt;")
           .arg(fmt.fontWeight())
           .arg(fmt.fontItalic() ? "italic" : "normal")
           .arg(fmt.fontPointSize() > 0 ? fmt.fontPointSize() : 12.0);
}
```

---

## 7. Accessible Value Interface

Use for sliders, progress bars, spin boxes, and any control with a numeric or ordered value.

```cpp
// Minimal value interface for a custom progress ring widget
class AccessibleProgressRing
    : public QAccessibleWidget
    , public QAccessibleValueInterface
{
public:
    AccessibleProgressRing(ProgressRingWidget *w)
        : QAccessibleWidget(w, QAccessible::ProgressBar) {}

    void *interface_cast(QAccessible::InterfaceType t) override {
        if (t == QAccessible::ValueInterface)
            return static_cast<QAccessibleValueInterface*>(this);
        return QAccessibleWidget::interface_cast(t);
    }

    QString text(QAccessible::Text t) const override {
        if (t == QAccessible::Value)
            return QStringLiteral("%1%").arg(ring()->percent());
        return QAccessibleWidget::text(t);
    }

    QVariant currentValue()    const override { return ring()->percent(); }
    QVariant minimumValue()    const override { return 0; }
    QVariant maximumValue()    const override { return 100; }
    QVariant minimumStepSize() const override { return 1; }

    // Read-only: setCurrentValue does nothing
    void setCurrentValue(const QVariant &) override {}

private:
    ProgressRingWidget *ring() const
    { return static_cast<ProgressRingWidget*>(object()); }
};
```

---

## 8. Accessible Action Interface

Exposes named, invokable operations — the AT equivalent of buttons/gestures.

```cpp
class AccessibleColorPicker
    : public QAccessibleWidget
    , public QAccessibleActionInterface
{
public:
    AccessibleColorPicker(ColorPickerWidget *w)
        : QAccessibleWidget(w, QAccessible::Button) {}

    void *interface_cast(QAccessible::InterfaceType t) override {
        if (t == QAccessible::ActionInterface)
            return static_cast<QAccessibleActionInterface*>(this);
        return QAccessibleWidget::interface_cast(t);
    }

    // Ordered list — first entry is the default/primary action
    QStringList actionNames() const override {
        return {
            QAccessibleActionInterface::pressAction(),  // "press"
            QStringLiteral("copyHex"),
            QStringLiteral("resetColor"),
        };
    }

    QString localizedActionName(const QString &name) const override {
        if (name == QStringLiteral("copyHex"))
            return tr("Copy hex colour code");
        if (name == QStringLiteral("resetColor"))
            return tr("Reset to default colour");
        return QAccessibleActionInterface::localizedActionName(name);
    }

    QString localizedActionDescription(const QString &name) const override {
        if (name == QStringLiteral("copyHex"))
            return tr("Copies the current colour as a #RRGGBB string to the clipboard");
        return QAccessibleActionInterface::localizedActionDescription(name);
    }

    void doAction(const QString &name) override {
        auto *cp = static_cast<ColorPickerWidget*>(object());
        if (name == QAccessibleActionInterface::pressAction())
            cp->openDialog();
        else if (name == QStringLiteral("copyHex"))
            cp->copyHexToClipboard();
        else if (name == QStringLiteral("resetColor"))
            cp->resetToDefault();
    }

    QStringList keyBindingsForAction(const QString &name) const override {
        if (name == QAccessibleActionInterface::pressAction())
            return {QStringLiteral("Space"), QStringLiteral("Return")};
        if (name == QStringLiteral("copyHex"))
            return {QStringLiteral("Ctrl+C")};
        return {};
    }
};
```

---

## 9. Accessible Table Interface

For data grids, spreadsheets, or custom table-like widgets.

```cpp
class AccessibleDataGrid
    : public QAccessibleWidget
    , public QAccessibleTableInterface
{
public:
    AccessibleDataGrid(DataGridWidget *w)
        : QAccessibleWidget(w, QAccessible::Table) {}

    void *interface_cast(QAccessible::InterfaceType t) override {
        if (t == QAccessible::TableInterface)
            return static_cast<QAccessibleTableInterface*>(this);
        return QAccessibleWidget::interface_cast(t);
    }

    // ── Dimensions ──────────────────────────────────────────────────────────
    int rowCount()    const override { return grid()->rowCount(); }
    int columnCount() const override { return grid()->columnCount(); }
    int selectedRowCount()    const override { return grid()->selectedRows().size(); }
    int selectedColumnCount() const override { return 0; }

    // ── Cell access ─────────────────────────────────────────────────────────
    QAccessibleInterface *cellAt(int row, int column) const override;
    QAccessibleInterface *caption()    const override { return nullptr; }
    QAccessibleInterface *summary()    const override { return nullptr; }

    // ── Headers ─────────────────────────────────────────────────────────────
    QString rowDescription(int row)       const override;
    QString columnDescription(int col)    const override;

    bool isColumnSelected(int col) const override { return false; }
    bool isRowSelected(int row)    const override;
    bool selectRow(int row)        override;
    bool selectColumn(int col)     override { return false; }
    bool unselectRow(int row)      override;
    bool unselectColumn(int col)   override { return false; }

    QList<QAccessibleInterface*> selectedCells()   const override;
    QList<int>                   selectedRows()    const override;
    QList<int>                   selectedColumns() const override { return {}; }

    void modelChange(QAccessibleTableModelChangeEvent *) override {}

private:
    DataGridWidget *grid() const
    { return static_cast<DataGridWidget*>(object()); }
};
```

---

## 10. Registering Custom Accessible Factories

Qt needs to know how to instantiate your `QAccessibleInterface` for a given `QObject`.
Use `QAccessible::installFactory()` at startup.

```cpp
// accessibilityfactory.cpp
#include <QAccessible>
#include "accessibleratingwidget.h"
#include "ratingwidget.h"
#include "accessibledatagrid.h"
#include "datagridwidget.h"

// Factory function: given a QObject, return the right interface (or nullptr)
static QAccessibleInterface *myAccessibilityFactory(const QString &key,
                                                     QObject        *object)
{
    if (key == QLatin1String("RatingWidget"))
        return new AccessibleRatingWidget(qobject_cast<RatingWidget*>(object));

    if (key == QLatin1String("DataGridWidget"))
        return new AccessibleDataGrid(qobject_cast<DataGridWidget*>(object));

    return nullptr;  // let Qt try its built-in handlers
}

// Call once, before QApplication::exec()
void registerAccessibilityFactories()
{
    QAccessible::installFactory(myAccessibilityFactory);
}
```

```cpp
// main.cpp
#include <QApplication>
#include "accessibilityfactory.h"
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    // QApplication must come first; it registers the platform AT bridge
    QApplication app(argc, argv);
    app.setApplicationName("MyAccessibleApp");

    registerAccessibilityFactories();   // ← register before any widget is shown

    MainWindow w;
    w.show();
    return app.exec();
}
```

---

## 11. QML: The Accessible Attached Object

QML exposes accessibility through the `Accessible` attached property. Every `Item` supports it.

```qml
// Basic button with full accessibility
import QtQuick 2.15
import QtQuick.Controls 2.15

Rectangle {
    id: customButton
    width: 120; height: 40
    color: activeFocus ? "#0057b8" : "#0078d4"
    radius: 4

    property string label: "Submit"
    property bool   busy:  false

    // ── Accessible attached object ──────────────────────────────────────────
    Accessible.role:        Accessible.Button
    Accessible.name:        label
    Accessible.description: busy ? "Submitting, please wait" : "Submit the form"
    Accessible.onPressAction: buttonClicked()   // respond to AT "press" action

    // Keyboard focus
    Keys.onSpacePressed:  buttonClicked()
    Keys.onReturnPressed: buttonClicked()
    activeFocusOnTab: true

    Text {
        anchors.centerIn: parent
        text: customButton.label
        color: "white"
    }

    signal buttonClicked()
}
```

```qml
// Slider with live region announcement
import QtQuick 2.15
import QtQuick.Controls 2.15

Slider {
    id: volumeSlider
    from: 0; to: 100; stepSize: 1; value: 50

    Accessible.role:        Accessible.Slider
    Accessible.name:        "Volume"
    Accessible.description: "Adjusts playback volume from 0 to 100"

    // Report current value to AT on every change
    onValueChanged: {
        Accessible.valueText = Math.round(value) + " percent"
    }
}
```

```qml
// Custom list item
ListView {
    id: fileList
    model: fileModel

    Accessible.role: Accessible.List
    Accessible.name: "Files"

    delegate: Rectangle {
        height: 36
        color: ListView.isCurrentItem ? "#cce4ff" : "transparent"
        activeFocusOnTab: true

        Accessible.role:     Accessible.ListItem
        Accessible.name:     model.fileName
        Accessible.selected: ListView.isCurrentItem
        Accessible.onPressAction: fileList.currentIndex = index

        Text { text: model.fileName; anchors.verticalCenter: parent.verticalCenter; x: 8 }
    }
}
```

```qml
// Progress indicator with busy state
BusyIndicator {
    running: networkRequest.active

    Accessible.role:        Accessible.ProgressBar
    Accessible.name:        "Loading"
    Accessible.description: "Data is being fetched from the server"
    // Accessible.ignored = true  ← use this to hide decorative items entirely
}
```

### QML Accessible Roles

```
Accessible.Button          Accessible.CheckBox
Accessible.RadioButton     Accessible.ComboBox
Accessible.Slider          Accessible.SpinBox
Accessible.EditableText    Accessible.StaticText
Accessible.List            Accessible.ListItem
Accessible.Tree            Accessible.TreeItem
Accessible.Table           Accessible.ColumnHeader
Accessible.RowHeader       Accessible.ProgressBar
Accessible.Dialog          Accessible.Window
Accessible.MenuItem        Accessible.Graphic
Accessible.GroupBox        Accessible.Link
Accessible.PageTab         Accessible.PageTabList
Accessible.Separator       Accessible.ToolBar
```

---

## 12. Event Notification

The AT bridge is driven by **events**. Fire them whenever your widget's state changes.

```cpp
// Central dispatch helper
static void notifyAT(QObject *object, QAccessible::Event event)
{
    if (!QAccessible::isActive()) return;   // No AT running: skip work
    QAccessibleEvent ev(object, event);
    QAccessible::updateAccessibility(&ev);
}

// Value change (sliders, spinboxes, progress bars)
void MyWidget::onValueChanged(double newVal)
{
    m_value = newVal;
    QAccessibleValueChangeEvent ev(this, newVal);
    QAccessible::updateAccessibility(&ev);
}

// State change (checked, expanded, disabled, …)
void MyWidget::onCheckedChanged(bool checked)
{
    m_checked = checked;
    notifyAT(this, QAccessible::StateChanged);
}

// Name/text change (dynamic labels)
void MyWidget::onLabelChanged(const QString &text)
{
    m_label = text;
    notifyAT(this, QAccessible::NameChanged);
}

// Selection change (list, tree, table)
void MyWidget::onSelectionChanged()
{
    notifyAT(this, QAccessible::Selection);
}

// Structure change (rows added/removed in a table)
void MyWidget::onRowsInserted(int first, int last)
{
    if (!QAccessible::isActive()) return;
    QAccessibleTableModelChangeEvent ev(this,
        QAccessibleTableModelChangeEvent::RowsInserted);
    ev.setFirstRow(first);
    ev.setLastRow(last);
    QAccessible::updateAccessibility(&ev);
}

// Text cursor moved inside a text editor
void MyTextEditor::onCursorPositionChanged()
{
    if (!QAccessible::isActive()) return;
    QAccessibleTextCursorEvent ev(this, textCursor().position());
    QAccessible::updateAccessibility(&ev);
}

// Text inserted
void MyTextEditor::onTextInserted(int pos, const QString &text)
{
    if (!QAccessible::isActive()) return;
    QAccessibleTextInsertEvent ev(this, pos, text);
    QAccessible::updateAccessibility(&ev);
}

// Text removed
void MyTextEditor::onTextRemoved(int pos, const QString &text)
{
    if (!QAccessible::isActive()) return;
    QAccessibleTextRemoveEvent ev(this, pos, text);
    QAccessible::updateAccessibility(&ev);
}
```

### Event Reference

```
QAccessible::Focus              — widget received keyboard focus
QAccessible::StateChanged       — a state bit changed
QAccessible::NameChanged        — accessible name changed
QAccessible::DescriptionChanged — accessible description changed
QAccessible::ValueChanged       — (use QAccessibleValueChangeEvent instead)
QAccessible::Selection          — selection changed in list/tree/table
QAccessible::SelectionAdd       — item added to selection
QAccessible::SelectionRemove    — item removed from selection
QAccessible::PopupMenuStart     — menu/popup appeared
QAccessible::PopupMenuEnd       — menu/popup dismissed
QAccessible::MenuStart          — menu traversal began
QAccessible::MenuEnd            — menu traversal ended
QAccessible::ScrollingStart     — scroll began
QAccessible::ScrollingEnd       — scroll ended
QAccessible::ObjectCreated      — new object added to tree
QAccessible::ObjectDestroyed    — object removed from tree
QAccessible::ObjectShow         — object became visible
QAccessible::ObjectHide         — object became hidden
QAccessible::ParentChanged      — parent in the AT tree changed
QAccessible::Alert              — important notification (dialog, toast)
```

---

## 13. Testing with Screen Readers (NVDA, Orca)

### Accessibility Tree Flow (NVDA on Windows)

```
  Qt App (HWND)
      │
      │  IAccessible / IAccessible2 / UIA bridge
      │  (loaded by Qt's "accessible" platform plugin)
      ▼
  NVDA Core
      │
      ├─ NVDAObject (maps each QAccessibleInterface)
      │      ├─ role   → speech rule ("button", "slider", …)
      │      ├─ name   → announced label
      │      ├─ value  → announced value
      │      └─ states → "unavailable", "checked", "expanded" …
      │
      └─ Speech / Braille output
```

### Accessibility Tree Flow (Orca on Linux)

```
  Qt App (X11/Wayland)
      │
      │  AT-SPI2 D-Bus interface
      │  (qt-at-spi plugin, loaded automatically)
      ▼
  at-spi-bus-launcher (D-Bus daemon)
      │
      ▼
  Orca
      ├─ pyatspi2 object
      │      ├─ getRole()        → "PUSH_BUTTON", "SLIDER" …
      │      ├─ getName()        → label
      │      ├─ queryValue()     → current/min/max
      │      └─ queryText()      → text content, cursor pos
      └─ Speech / Magnification output
```

### Manual NVDA Testing Checklist

```
  [ ] Press Tab: focus moves sequentially through all interactive elements
  [ ] Each element announces:  [Name] [Role]  e.g. "Submit  button"
  [ ] Value controls announce: [Name] [Value] [Role]  e.g. "Volume  75%  slider"
  [ ] Arrow keys adjust sliders/spinboxes; new value is read aloud
  [ ] Disabled widgets say "unavailable"; they are skipped in Tab order
  [ ] Dialogs announce the dialog title on open
  [ ] Error states announced ("invalid entry" or similar)
  [ ] Decorative images are hidden (accessible name = "" or ignored)
  [ ] Live regions (status bar, notifications) are read without focus
```

### Manual Orca Testing Checklist

```
  [ ] Caps Lock + F7: list all widgets, verify roles are correct
  [ ] Caps Lock + Tab: read current focus with full detail
  [ ] Flat review (Caps Lock + P/;): navigates by character/word/line
  [ ] AT-SPI2 enabled in Qt: QT_LINUX_ACCESSIBILITY_ALWAYS=1 ./myapp
  [ ] accerciser tool: inspect the AT-SPI tree node by node
```

### Programmatic Testing with `QTestAccessibility`

```cpp
// accessibilitytest.cpp  (add: QT += testlib widgets)
#include <QtTest>
#include <QTestAccessibility>   // Qt Test module
#include "ratingwidget.h"
#include "accessibleratingwidget.h"

class RatingAccessibilityTest : public QObject
{
    Q_OBJECT
private slots:

    void initTestCase() {
        QAccessible::installFactory([](const QString &key, QObject *obj)
            -> QAccessibleInterface* {
            if (key == "RatingWidget")
                return new AccessibleRatingWidget(qobject_cast<RatingWidget*>(obj));
            return nullptr;
        });
    }

    void testRole() {
        RatingWidget w;
        QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(&w);
        QVERIFY(iface);
        QCOMPARE(iface->role(), QAccessible::Slider);
        delete iface;
    }

    void testName() {
        RatingWidget w;
        w.setAccessibleName("Product rating");
        QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(&w);
        QCOMPARE(iface->text(QAccessible::Name), QString("Product rating"));
        delete iface;
    }

    void testValue() {
        RatingWidget w;
        w.setRating(3);
        QAccessibleInterface *iface = QAccessible::queryAccessibleInterface(&w);
        QCOMPARE(iface->text(QAccessible::Value), QString("3 out of 5 stars"));

        auto *vi = qobject_cast<QAccessibleValueInterface*>(
                       iface->interface_cast(QAccessible::ValueInterface));
        QVERIFY(vi);
        QCOMPARE(vi->currentValue().toInt(), 3);
        QCOMPARE(vi->minimumValue().toInt(), 0);
        QCOMPARE(vi->maximumValue().toInt(), 5);
        delete iface;
    }

    void testEvent() {
        QTestAccessibility::clearEvents();
        RatingWidget w;
        w.show();
        w.setRating(4);
        // Expect a ValueChanged event
        QList<QTestAccessibilityEvent> events = QTestAccessibility::events();
        bool found = std::any_of(events.begin(), events.end(),
            [](const QTestAccessibilityEvent &e) {
                return e.event == QAccessible::ValueChanged;
            });
        QVERIFY(found);
        QTestAccessibility::clearEvents();
    }
};

QTEST_MAIN(RatingAccessibilityTest)
#include "accessibilitytest.moc"
```

---

## 14. WCAG Compliance in Qt Applications

WCAG 2.1 defines success criteria organised under four principles:

```
  ┌────────────────────────────────────────────────────────────────────┐
  │  P E R C E I V A B L E                                             │
  │  Information and UI components must be presentable in ways users   │
  │  can perceive.                                                     │
  │                                                                    │
  │  Qt mapping:                                                       │
  │  • 1.1.1 Non-text content → set accessibleName / Accessible.name   │
  │  • 1.3.1 Info & relationships → use correct Accessible.role        │
  │  • 1.4.1 Use of colour → never convey info by colour alone         │
  │  • 1.4.3 Contrast ratio ≥ 4.5:1 (normal text)                      │
  └────────────────────────────────────────────────────────────────────┘
  ┌────────────────────────────────────────────────────────────────────┐
  │  O P E R A B L E                                                   │
  │  UI components must be operable.                                   │
  │                                                                    │
  │  • 2.1.1 Keyboard → everything doable without a mouse              │
  │  • 2.1.2 No keyboard trap → Tab always moves focus out             │
  │  • 2.4.3 Focus order → logical Tab sequence                        │
  │  • 2.4.7 Focus visible → always draw a focus indicator             │
  └────────────────────────────────────────────────────────────────────┘
  ┌────────────────────────────────────────────────────────────────────┐
  │  U N D E R S T A N D A B L E                                       │
  │  Information and UI operation must be understandable.              │
  │                                                                    │
  │  • 3.3.1 Error identification → set state.invalid + description    │
  │  • 3.3.2 Labels or instructions → accessible name on every input   │
  └────────────────────────────────────────────────────────────────────┘
  ┌────────────────────────────────────────────────────────────────────┐
  │  R O B U S T                                                       │
  │  Content must be interpreted by ATs reliably.                      │
  │                                                                    │
  │  • 4.1.2 Name, Role, Value → QAccessibleInterface completely       │
  │           filled in for every custom control                       │
  │  • 4.1.3 Status messages → fire QAccessible::Alert events          │
  └────────────────────────────────────────────────────────────────────┘
```

### Contrast Ratio Checker

```cpp
// wcag_contrast.h — WCAG 1.4.3 relative luminance calculation
#pragma once
#include <QColor>
#include <cmath>

inline double wcagLinearise(double channel)
{
    return (channel <= 0.04045)
           ? channel / 12.92
           : std::pow((channel + 0.055) / 1.055, 2.4);
}

inline double relativeLuminance(const QColor &c)
{
    double r = wcagLinearise(c.redF());
    double g = wcagLinearise(c.greenF());
    double b = wcagLinearise(c.blueF());
    return 0.2126 * r + 0.7152 * g + 0.0722 * b;
}

// Returns ratio in range [1, 21]. WCAG AA requires ≥ 4.5 for normal text.
inline double contrastRatio(const QColor &fg, const QColor &bg)
{
    double l1 = relativeLuminance(fg);
    double l2 = relativeLuminance(bg);
    if (l1 < l2) std::swap(l1, l2);
    return (l1 + 0.05) / (l2 + 0.05);
}

inline bool passesWCAG_AA(const QColor &fg, const QColor &bg,
                           bool largeText = false)
{
    double ratio = contrastRatio(fg, bg);
    return largeText ? ratio >= 3.0 : ratio >= 4.5;
}

inline bool passesWCAG_AAA(const QColor &fg, const QColor &bg,
                            bool largeText = false)
{
    double ratio = contrastRatio(fg, bg);
    return largeText ? ratio >= 4.5 : ratio >= 7.0;
}
```

```cpp
// Usage: enforce contrast at widget paint time
void MyLabel::paintEvent(QPaintEvent *ev)
{
    QColor fg = palette().color(QPalette::WindowText);
    QColor bg = palette().color(QPalette::Window);

    if (!passesWCAG_AA(fg, bg)) {
        qWarning() << "WCAG AA contrast failure:"
                   << contrastRatio(fg, bg)
                   << "for" << objectName();
    }
    QLabel::paintEvent(ev);
}
```

### Live Region / Alert

```cpp
// Announce a transient status message without moving focus
void StatusBar::showMessage(const QString &msg, int durationMs)
{
    m_label->setText(msg);

    if (QAccessible::isActive()) {
        // QAccessible::Alert makes screen readers read the text immediately
        QAccessibleEvent ev(m_label, QAccessible::Alert);
        QAccessible::updateAccessibility(&ev);
    }

    if (durationMs > 0)
        QTimer::singleShot(durationMs, m_label, &QLabel::clear);
}
```

---

## 15. Practical Complete Example

A self-contained toggleable card widget with full accessibility support:

```cpp
// accessiblecard.h
#pragma once
#include <QWidget>
#include <QAccessibleWidget>
#include <QAccessibleActionInterface>

class CardWidget : public QWidget
{
    Q_OBJECT
public:
    explicit CardWidget(const QString &title,
                        const QString &body,
                        QWidget *parent = nullptr);

    bool    isExpanded()  const { return m_expanded; }
    QString title()       const { return m_title;    }

public slots:
    void toggle();

signals:
    void expandedChanged(bool expanded);

protected:
    void paintEvent(QPaintEvent *)  override;
    void mousePressEvent(QMouseEvent *) override;
    void keyPressEvent(QKeyEvent *)  override;
    void focusInEvent(QFocusEvent *) override;

private:
    QString m_title, m_body;
    bool    m_expanded = false;
};

class AccessibleCard
    : public QAccessibleWidget
    , public QAccessibleActionInterface
{
public:
    explicit AccessibleCard(CardWidget *w)
        : QAccessibleWidget(w, QAccessible::Button) {}

    void *interface_cast(QAccessible::InterfaceType t) override {
        if (t == QAccessible::ActionInterface)
            return static_cast<QAccessibleActionInterface*>(this);
        return QAccessibleWidget::interface_cast(t);
    }

    QString text(QAccessible::Text t) const override {
        auto *c = card();
        switch (t) {
        case QAccessible::Name:
            return c->title();
        case QAccessible::Description:
            return c->isExpanded()
                   ? QStringLiteral("Expanded. Press Space to collapse.")
                   : QStringLiteral("Collapsed. Press Space to expand.");
        default:
            return QAccessibleWidget::text(t);
        }
    }

    QAccessible::State state() const override {
        QAccessible::State s = QAccessibleWidget::state();
        s.expandable = true;
        s.expanded   = card()->isExpanded();
        s.collapsed  = !card()->isExpanded();
        return s;
    }

    // Action interface
    QStringList actionNames() const override {
        return {QAccessibleActionInterface::toggleAction()};
    }
    void doAction(const QString &name) override {
        if (name == QAccessibleActionInterface::toggleAction())
            card()->toggle();
    }
    QStringList keyBindingsForAction(const QString &name) const override {
        if (name == QAccessibleActionInterface::toggleAction())
            return {QStringLiteral("Space"), QStringLiteral("Return")};
        return {};
    }

private:
    CardWidget *card() const
    { return static_cast<CardWidget*>(object()); }
};
```

```cpp
// cardwidget.cpp
#include "accessiblecard.h"
#include <QPainter>
#include <QKeyEvent>
#include <QAccessibleEvent>

CardWidget::CardWidget(const QString &title, const QString &body, QWidget *parent)
    : QWidget(parent), m_title(title), m_body(body)
{
    setFocusPolicy(Qt::StrongFocus);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
}

void CardWidget::toggle()
{
    m_expanded = !m_expanded;
    updateGeometry();
    update();
    emit expandedChanged(m_expanded);

    // Notify AT: state has changed
    QAccessibleEvent ev(this, QAccessible::StateChanged);
    QAccessible::updateAccessibility(&ev);
    // Also announce name/description change (description changes with state)
    QAccessibleEvent nev(this, QAccessible::NameChanged);
    QAccessible::updateAccessibility(&nev);
}

void CardWidget::paintEvent(QPaintEvent *)
{
    /*  ASCII sketch of the painted widget:
     *
     *  ┌─────────────────────────────────────────┐
     *  │ ▶ Section Title                         │   ← collapsed
     *  └─────────────────────────────────────────┘
     *
     *  ┌─────────────────────────────────────────┐
     *  │ ▼ Section Title                         │   ← expanded
     *  │   Body text line one                    │
     *  │   Body text line two                    │
     *  └─────────────────────────────────────────┘
     */
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);

    // Card background
    p.setBrush(QColor(0xF5, 0xF5, 0xF5));
    p.setPen(hasFocus() ? QPen(QColor(0, 87, 184), 2)
                        : QPen(QColor(0xCC, 0xCC, 0xCC)));
    p.drawRoundedRect(rect().adjusted(1, 1, -1, -1), 6, 6);

    // Arrow indicator
    p.setPen(Qt::black);
    p.setFont(QFont("Monospace", 10));
    p.drawText(8, 20, m_expanded ? "▼" : "▶");

    // Title
    QFont bold;
    bold.setBold(true);
    p.setFont(bold);
    p.drawText(28, 20, m_title);

    // Body (only when expanded)
    if (m_expanded) {
        p.setFont(QFont());
        p.drawText(rect().adjusted(28, 28, -8, -8), Qt::TextWordWrap, m_body);
    }
}

void CardWidget::mousePressEvent(QMouseEvent *) { toggle(); }

void CardWidget::keyPressEvent(QKeyEvent *ev)
{
    if (ev->key() == Qt::Key_Space || ev->key() == Qt::Key_Return)
        toggle();
    else
        QWidget::keyPressEvent(ev);
}

void CardWidget::focusInEvent(QFocusEvent *ev)
{
    QWidget::focusInEvent(ev);
    update();
    QAccessibleEvent fev(this, QAccessible::Focus);
    QAccessible::updateAccessibility(&fev);
}
```

```cpp
// main.cpp — wiring it all together
#include <QApplication>
#include <QVBoxLayout>
#include <QScrollArea>
#include <QWidget>
#include "accessiblecard.h"

static QAccessibleInterface *cardFactory(const QString &key, QObject *obj)
{
    if (key == QLatin1String("CardWidget"))
        return new AccessibleCard(qobject_cast<CardWidget*>(obj));
    return nullptr;
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QAccessible::installFactory(cardFactory);

    QWidget window;
    window.setWindowTitle("Accessible Cards Demo");

    auto *scroll = new QScrollArea(&window);
    auto *inner  = new QWidget;
    auto *layout = new QVBoxLayout(inner);

    const QStringList titles = {"Introduction", "Features", "Requirements"};
    const QStringList bodies = {
        "This demo illustrates full WCAG-compliant accessible cards in Qt.",
        "• Custom QAccessibleInterface\n• Value, Action, and State interfaces\n"
        "• NVDA and Orca compatible",
        "Qt 5.15+ or Qt 6.x, platform AT plugin enabled."
    };

    for (int i = 0; i < titles.size(); ++i) {
        auto *card = new CardWidget(titles[i], bodies[i], inner);
        layout->addWidget(card);
    }
    layout->addStretch();

    scroll->setWidget(inner);
    scroll->setWidgetResizable(true);

    auto *root = new QVBoxLayout(&window);
    root->addWidget(scroll);
    window.resize(480, 400);
    window.show();

    return app.exec();
}
```

---

## 16. Summary

```
  ┌───────────────────────────────────────────────────────────────────────┐
  │                  Qt Accessibility — Quick Reference                   │
  ├───────────────────────────────────────────────────────────────────────┤
  │  LAYER 1: Roles & Names                                               │
  │  • Assign the correct QAccessible::Role to every custom widget        │
  │  • Always provide a meaningful Name and Description via text()        │
  │  • Use QWidget::setAccessibleName() / setAccessibleDescription()      │
  │    for simple widgets that don't need a full custom interface         │
  │                                                                       │
  │  LAYER 2: State                                                       │
  │  • Override state() to reflect disabled / checked / expanded /        │
  │    focused / invalid accurately at all times                          │
  │  • Fire QAccessible::StateChanged events whenever state bits change   │
  │                                                                       │
  │  LAYER 3: Mixin Interfaces (interface_cast)                           │
  │  • QAccessibleValueInterface   → sliders, progress, spin              │
  │  • QAccessibleTextInterface    → any text content or editor           │
  │  • QAccessibleActionInterface  → named, invokable operations          │
  │  • QAccessibleTableInterface   → grids and data tables                │
  │                                                                       │
  │  LAYER 4: Events                                                      │
  │  • Always call QAccessible::updateAccessibility(&event)               │
  │  • Guard with QAccessible::isActive() to avoid overhead               │
  │  • Text widgets: fire TextInsert / TextRemove / TextCursor events     │
  │  • Tables: fire QAccessibleTableModelChangeEvent on structure changes │
  │                                                                       │
  │  LAYER 5: Registration                                                │
  │  • QAccessible::installFactory() before the first widget is shown     │
  │  • Key must match QObject::metaObject()->className()                  │
  │                                                                       │
  │  QML                                                                  │
  │  • Use Accessible { role: ...; name: ...; description: ... }          │
  │  • Set Accessible.ignored: true on purely decorative items            │
  │  • Connect Accessible.onPressAction to primary interaction handler    │
  │                                                                       │
  │  Testing                                                              │
  │  • QTestAccessibility for unit-level event verification               │
  │  • NVDA (Windows) + accProbe / Inspect.exe for live inspection        │
  │  • Orca (Linux) + accerciser for live AT-SPI2 tree inspection         │
  │  • QT_LINUX_ACCESSIBILITY_ALWAYS=1 forces AT-SPI2 on without Orca     │
  │                                                                       │
  │  WCAG 2.1                                                             │
  │  • 4.1.2: every control needs Name + Role + Value exposed             │
  │  • 1.4.3: contrast ratio ≥ 4.5:1 normal text, 3:1 large text          │
  │  • 2.1.1: all functionality reachable by keyboard alone               │
  │  • 3.3.1: invalid state set AND description explains the error        │
  │  • 4.1.3: status messages sent as QAccessible::Alert events           │
  └───────────────────────────────────────────────────────────────────────┘
```

### Key Pitfalls to Avoid

| Pitfall | Correct Approach |
|---------|-----------------|
| Subclassing `QWidget` but skipping `installFactory` | Always register for every custom widget class |
| Returning `nullptr` from `interface_cast` for implemented mixins | Return `static_cast<QAccessible*Interface*>(this)` |
| Calling `updateAccessibility` from a non-GUI thread | Always dispatch AT events on the main thread |
| Using colour alone to convey error state | Combine colour change with `state.invalid = true` |
| Invisible decorative images without ignoring them | Set `QLabel::setAccessibleName("")` or `Accessible.ignored: true` in QML |
| Hard-coding text labels instead of `tr()` | AT bridges forward names to braille firmware that may need localised text |
| Forgetting focus events | Fire `QAccessible::Focus` in `focusInEvent`; screen readers depend on it |
| Over-announcing with `QAccessible::Alert` | Reserve `Alert` for genuinely important, unexpected status changes |