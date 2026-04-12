# 82. RTL Layouts & Mirroring in Qt

- **Core Concepts** — the mirroring pipeline from `QApplication` down to child widgets, and the distinction between layout direction, text direction, and image mirroring.
- **`Qt::LayoutDirection`** — all three enum values, how to set it from locale, and how to query it per-widget or app-wide.
- **Widget Layouts** — how `QHBoxLayout` reverses child order, how `QFormLayout` swaps label/field sides, and why `Qt::AlignLeading`/`AlignTrailing` should be preferred over `AlignLeft`/`AlignRight`. All illustrated with ASCII diagrams.
- **QML `LayoutMirroring`** — `enabled`, `childrenInherit`, anchor auto-flipping, and driving it from C++ via `QApplication::setLayoutDirection()`.
- **Image/Icon mirroring** — `QPixmap::transformed()`, the `mirror:` QML property, a `MirrorableIcon` C++ helper class, and a decision table of which icon types to mirror or not.
- **RTL Text Handling** — `Qt::AlignLeading`, `QString::isRightToLeft()`, and dynamic per-keystroke direction detection in a `QLineEdit`.
- **Custom `paintEvent()`** — three patterns: flip the `QPainter` transform, delegate to `QStyle`, or use logical rectangle helpers.
- **Testing** — CLI locale flags, `--rtl` argument pattern, in-app toggle, and a complete RTL testing checklist.
- **Common Pitfalls** — six concrete anti-patterns with correct alternatives.
- **Full demo** — a self-contained `QWidget` app with a live direction toggle combo box.
- **Summary table** — side-by-side Widget vs QML API reference.


## Table of Contents
1. [Introduction](#introduction)
2. [Core Concepts](#core-concepts)
3. [Qt::LayoutDirection](#qtlayoutdirection)
4. [Setting Layout Direction in Widgets](#setting-layout-direction-in-widgets)
5. [LayoutMirroring in QML](#layoutmirroring-in-qml)
6. [Mirrored Property on Images and Icons](#mirrored-property-on-images-and-icons)
7. [RTL Text Handling](#rtl-text-handling)
8. [Custom Painting with RTL Awareness](#custom-painting-with-rtl-awareness)
9. [Testing RTL in the Simulator / Application](#testing-rtl-in-the-simulator--application)
10. [Common Pitfalls](#common-pitfalls)
11. [Summary](#summary)

---

## Introduction

Right-to-Left (RTL) layout support is essential when building applications for Arabic, Hebrew,
Persian (Farsi), Urdu, or any other language that flows from right to left. Qt provides a
comprehensive, largely automatic RTL mirroring system that handles:

- Widget and layout direction reversal
- Icon and image mirroring
- Text alignment and cursor movement
- QML declarative mirroring via `LayoutMirroring`

Qt's philosophy is: **write your UI once in LTR, and RTL "just works"** — provided you follow
Qt's layout conventions rather than hard-coding pixel positions or directions.

```
LTR Layout (English)           RTL Layout (Arabic/Hebrew)
┌──────────────────────────┐   ┌──────────────────────────┐
│ [Icon] Label      [Btn]  │   │  [Btn]      lebaL [Icon] │
│ [====Progress Bar=====]  │   │  [=====Progress Bar====] │
│ [Input Field         ]   │   │   [         dleIf tupnI] │
│ [Cancel]       [OK]      │   │      [KO]       [lecnaC] │
└──────────────────────────┘   └──────────────────────────┘
         Qt::LeftToRight              Qt::RightToLeft
```

---

## Core Concepts

### Layout Direction vs. Text Direction

These are related but distinct:

| Concept            | Meaning                                                   | Qt API                    |
|--------------------|-----------------------------------------------------------|---------------------------|
| **Layout Direction** | Which side child widgets are placed from                | `Qt::LayoutDirection`     |
| **Text Direction**   | Which way characters in a string flow                   | `Qt::LayoutDirection` + Unicode bidi |
| **Widget Mirroring** | Flip the visual appearance of a widget                  | `QWidget::layoutDirection()` |
| **Image Mirroring**  | Horizontally flip a pixmap or QML image                 | `QImage::mirrored()`, QML `mirror` |

### The Automatic Mirroring Pipeline

```
Application locale / setLayoutDirection()
            │
            ▼
    QApplication (root direction)
            │
            ▼  inherits down
    QWidget / QWindow
            │
            ▼
    QLayout  ──► reverses child order in RTL
            │
            ▼
    Child QWidgets  ──► alignment flags flipped
            │
            ▼
    Custom paintEvent()  ──► you must check layoutDirection()
```

---

## Qt::LayoutDirection

`Qt::LayoutDirection` is an enum with three values:

| Value                      | Meaning                                          |
|----------------------------|--------------------------------------------------|
| `Qt::LeftToRight`          | Standard Western layout (default)                |
| `Qt::RightToLeft`          | Mirrored layout for Arabic, Hebrew, etc.         |
| `Qt::LayoutDirectionAuto`  | Derive from the application's locale/language    |

### Setting the Application-Wide Direction

```cpp
#include <QApplication>
#include <QLocale>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // Option 1: Force RTL explicitly
    app.setLayoutDirection(Qt::RightToLeft);

    // Option 2: Derive from the system locale (recommended for production)
    QLocale locale = QLocale::system();
    Qt::LayoutDirection dir = locale.textDirection() == Qt::RightToLeft
                              ? Qt::RightToLeft
                              : Qt::LeftToRight;
    app.setLayoutDirection(dir);

    // Option 3: Derive from a user-selected language at runtime
    QLocale arabic("ar");
    app.setLayoutDirection(arabic.textDirection()); // Qt::RightToLeft

    return app.exec();
}
```

### Querying the Direction

```cpp
// On any QWidget
Qt::LayoutDirection dir = widget->layoutDirection();
bool isRTL = (dir == Qt::RightToLeft);

// Convenience method (since Qt 4.1)
bool isRTL2 = widget->isRightToLeft();

// On the application
bool appRTL = QApplication::isRightToLeft();
```

---

## Setting Layout Direction in Widgets

### Per-Widget Override

Individual widgets can override the inherited direction:

```cpp
#include <QWidget>
#include <QHBoxLayout>
#include <QPushButton>
#include <QLabel>

// ── Whole-form RTL, one button forced back to LTR ──────────────────────────

QWidget *form = new QWidget;
form->setLayoutDirection(Qt::RightToLeft);  // entire form is RTL

QHBoxLayout *hbox = new QHBoxLayout(form);

QPushButton *btnOk     = new QPushButton("OK");
QPushButton *btnCancel = new QPushButton("Cancel");
QLabel      *lbl       = new QLabel("اسم المستخدم");   // "Username" in Arabic

hbox->addWidget(lbl);
hbox->addWidget(btnOk);
hbox->addWidget(btnCancel);

// Force a single child back to LTR (e.g., a URL input)
QLineEdit *urlEdit = new QLineEdit;
urlEdit->setLayoutDirection(Qt::LeftToRight);  // URLs are always LTR
hbox->addWidget(urlEdit);
```

### How QHBoxLayout Responds to Direction

```
LTR QHBoxLayout:  addWidget(A), addWidget(B), addWidget(C)

  ┌──────────────────────────────────────┐
  │  [  A  ]   [  B  ]   [  C  ]        │
  └──────────────────────────────────────┘
  ← items inserted left → right

RTL QHBoxLayout:  same code, direction flipped

  ┌──────────────────────────────────────┐
  │        [  C  ]   [  B  ]   [  A  ]   │
  └──────────────────────────────────────┘
  ← items inserted right → left (reversed visual order)
```

### QFormLayout in RTL

`QFormLayout` automatically swaps the label and field sides:

```cpp
#include <QFormLayout>
#include <QLineEdit>

QFormLayout *formLayout = new QFormLayout;
formLayout->setLayoutDirection(Qt::RightToLeft);

// LTR:  [Label:]  [______Field______]
// RTL:  [______Field______]  [:lebaL]

formLayout->addRow("الاسم:",    new QLineEdit);   // Name
formLayout->addRow("البريد:",   new QLineEdit);   // Email
formLayout->addRow("الهاتف:",   new QLineEdit);   // Phone
```

```
LTR Form:                      RTL Form:
┌──────────────────────────┐   ┌──────────────────────────┐
│ Name:  [_______________] │   │ [_______________]  :الاسم │
│ Email: [_______________] │   │ [_______________] :البريد │
│ Phone: [_______________] │   │ [_______________] :الهاتف │
└──────────────────────────┘   └──────────────────────────┘
```

### Alignment Flag Mirroring

Qt automatically mirrors `Qt::AlignLeft` ↔ `Qt::AlignRight` when the layout direction is RTL:

```cpp
// In RTL mode these are equivalent — use AlignLeft, Qt handles the flip
QLabel *label = new QLabel("نص");
label->setAlignment(Qt::AlignLeft | Qt::AlignVCenter);
// In RTL, this renders text flush to the RIGHT edge — correct behaviour
```

If you need direction-independent alignment use:

```cpp
label->setAlignment(Qt::AlignLeading | Qt::AlignVCenter);  // "leading" edge
label->setAlignment(Qt::AlignTrailing | Qt::AlignVCenter); // "trailing" edge
```

```
              LTR                       RTL
  AlignLeading  = AlignLeft    AlignLeading  = AlignRight
  AlignTrailing = AlignRight   AlignTrailing = AlignLeft
```

---

## LayoutMirroring in QML

In QML the `LayoutMirroring` attached property drives RTL behaviour. It can be applied to any
`Item` and cascades to children when `childrenInherit: true`.

### Basic LayoutMirroring Usage

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    id: root
    width: 400; height: 300
    visible: true

    // Enable mirroring for the whole window
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true

    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 12

        RowLayout {
            Layout.fillWidth: true

            Image {
                source: "qrc:/icons/user.png"
                // 'mirror' property flips image horizontally in RTL context
                mirror: LayoutMirroring.enabled
                width: 32; height: 32
            }

            Label {
                text: qsTr("User Name")
                Layout.fillWidth: true
            }

            Button {
                text: qsTr("Edit")
            }
        }

        TextField {
            Layout.fillWidth: true
            placeholderText: qsTr("Enter value...")
            // Text direction follows LayoutMirroring automatically
        }

        RowLayout {
            Layout.fillWidth: true
            Button { text: qsTr("Cancel") }
            Item   { Layout.fillWidth: true }
            Button { text: qsTr("OK") }
        }
    }
}
```

### What LayoutMirroring.enabled Does

```
LayoutMirroring.enabled: false   (LTR)
┌────────────────────────────────┐
│ [img] Label              [Btn] │
│ [________TextField___________] │
│ [Cancel]                  [OK] │
└────────────────────────────────┘

LayoutMirroring.enabled: true    (RTL)
┌────────────────────────────────┐
│ [Btn]              lebaL [gmi] │  ← children reversed
│ [___________dleiFtxeT________] │  ← anchors mirrored
│ [KO]                  [lecnaC] │  ← button order flipped
└────────────────────────────────┘
```

### Anchors Are Automatically Mirrored

When `LayoutMirroring.enabled` is `true`, anchor properties are swapped:

| Written in QML     | LTR result             | RTL result (mirrored)  |
|--------------------|------------------------|------------------------|
| `anchors.left`     | attached to left edge  | attached to right edge |
| `anchors.right`    | attached to right edge | attached to left edge  |
| `anchors.leftMargin` | space on left        | space on right         |

```qml
Rectangle {
    id: indicator
    width: 8; height: parent.height
    // In LTR: flush left.  In RTL: automatically becomes flush right.
    anchors.left: parent.left
    color: "steelblue"

    LayoutMirroring.enabled: true   // flip anchors
    // anchors.left now behaves as anchors.right
}
```

### Enabling from C++ for QML

```cpp
// Set the Qt Quick application direction from C++
#include <QGuiApplication>
#include <QQmlApplicationEngine>

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Drive QML LayoutMirroring via Qt.application.layoutDirection
    app.setLayoutDirection(Qt::RightToLeft);

    QQmlApplicationEngine engine;
    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));

    return app.exec();
}
```

```qml
// In QML, read it back like this:
LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
```

---

## Mirrored Property on Images and Icons

Not all icons should be mirrored. Directional icons (arrows, media controls, progress indicators)
must flip; symmetric icons (settings gear, warning triangle) must not.

### QPixmap / QImage Mirroring in C++

```cpp
#include <QPixmap>
#include <QImage>
#include <QIcon>
#include <QPainter>
#include <QWidget>

// ── Mirror a QImage horizontally ──────────────────────────────────────────

QImage original(":/icons/arrow_forward.png");
// mirrored(horizontal, vertical)
QImage flipped = original.mirrored(true, false);

// ── Mirror a QPixmap ──────────────────────────────────────────────────────

QPixmap pix(":/icons/arrow_forward.png");
QPixmap mirroredPix = pix.transformed(QTransform().scale(-1, 1));

// ── Direction-aware helper ─────────────────────────────────────────────────

QPixmap directionalIcon(const QString &path, QWidget *context)
{
    QPixmap pix(path);
    if (context->isRightToLeft()) {
        pix = pix.transformed(QTransform().scale(-1, 1));
    }
    return pix;
}

// Usage
QLabel *iconLabel = new QLabel;
iconLabel->setPixmap(directionalIcon(":/icons/back_arrow.png", iconLabel));
```

### Direction-Aware Icons with QIcon

```cpp
#include <QIcon>
#include <QStyle>
#include <QApplication>

// Qt's standard icons already respect layout direction
QIcon backIcon = QApplication::style()->standardIcon(QStyle::SP_ArrowBack);
// SP_ArrowBack returns ← in LTR, → in RTL automatically

// Build a custom direction-aware icon:
class MirrorableIcon
{
public:
    explicit MirrorableIcon(const QString &ltrPath,
                            const QString &rtlPath = {})
        : m_ltrPath(ltrPath)
        , m_rtlPath(rtlPath.isEmpty() ? ltrPath : rtlPath)
    {}

    QIcon iconFor(Qt::LayoutDirection dir) const
    {
        if (dir == Qt::RightToLeft && m_ltrPath != m_rtlPath) {
            return QIcon(m_rtlPath);           // dedicated RTL asset
        }
        if (dir == Qt::RightToLeft) {
            // Auto-flip the LTR asset
            QPixmap pix(m_ltrPath);
            pix = pix.transformed(QTransform().scale(-1, 1));
            return QIcon(pix);
        }
        return QIcon(m_ltrPath);
    }

private:
    QString m_ltrPath;
    QString m_rtlPath;
};

// Usage:
MirrorableIcon navIcon(":/icons/forward.png");
QPushButton *navBtn = new QPushButton;
navBtn->setIcon(navIcon.iconFor(QApplication::layoutDirection()));
```

### Mirroring in QML

```qml
// QML Image has a built-in `mirror` property
Image {
    source: "qrc:/icons/arrow_forward.png"
    width: 24; height: 24

    // Simple: mirror when RTL is active
    mirror: LayoutMirroring.enabled

    // Or bind explicitly:
    mirror: Qt.application.layoutDirection === Qt.RightToLeft
}

// Icons that should NEVER mirror (symmetric):
Image {
    source: "qrc:/icons/settings.png"
    mirror: false   // always LTR — gears look the same both ways
}

// Icons that ALWAYS mirror (directional arrows, chevrons):
Image {
    source: "qrc:/icons/chevron_left.png"
    mirror: Qt.application.layoutDirection === Qt.RightToLeft
}
```

```
Directional icon decision table:

  Mirror in RTL? YES              Mirror in RTL? NO
  ─────────────────────────────   ──────────────────────────────
  → Forward arrow                 ⚙ Settings / gear
  ← Back arrow                    ▲ Up arrow
  ▷ Play button (media)           ▼ Down arrow
  ◁ Rewind / seek back            ⚠ Warning / error
  ≡ Hamburger (open from right)   ✓ Checkmark
  ☰ Sidebar toggle                ✕ Close / X
  ↵ Enter / confirm               ⊕ Add / plus
  ⤶ Undo / redo                   ⊖ Remove / minus
```

---

## RTL Text Handling

Qt uses the Unicode Bidirectional Algorithm (UBA) for mixed LTR/RTL text automatically.

### Text Alignment

```cpp
#include <QLabel>
#include <QTextOption>
#include <QTextEdit>

// QLabel: alignment auto-follows layout direction for single-line
QLabel *arabicLabel = new QLabel("مرحبا بالعالم"); // "Hello World" in Arabic
// No explicit alignment needed — text aligns to leading (right in RTL)

// For a multi-locale label that may get either language:
QLabel *biLabel = new QLabel;
biLabel->setText(someText);
biLabel->setAlignment(Qt::AlignLeading | Qt::AlignVCenter); // direction-independent

// QTextEdit / QPlainTextEdit: per-paragraph direction
QTextEdit *editor = new QTextEdit;
QTextOption option;
option.setTextDirection(Qt::RightToLeft);
editor->document()->setDefaultTextOption(option);
```

### Detecting Text Direction at Runtime

```cpp
#include <QString>

// Qt can guess the base direction of a string from its content
QString text = "مرحبا";
Qt::LayoutDirection guessed = Qt::mightBeRichText(text)
    ? Qt::LeftToRight
    : (text.isRightToLeft() ? Qt::RightToLeft : Qt::LeftToRight);

// QString::isRightToLeft() checks the dominant script in the string
bool rtl = QString("شكرا").isRightToLeft();   // true  (Arabic)
bool ltr = QString("Thanks").isRightToLeft(); // false (Latin)

// Apply to a QLineEdit dynamically as the user types:
connect(lineEdit, &QLineEdit::textChanged, [lineEdit](const QString &t) {
    if (!t.isEmpty()) {
        lineEdit->setLayoutDirection(t.isRightToLeft()
                                     ? Qt::RightToLeft
                                     : Qt::LeftToRight);
    }
});
```

### Mixing LTR and RTL Text (Bidirectional)

```
Bidirectional text example:

  "The word مرحبا means hello"

  Visual rendering (Unicode bidi algorithm handles this automatically):
  ┌────────────────────────────────────────┐
  │ The word ابحرم means hello             │
  │          ↑↑↑↑↑                         │
  │       reversed Arabic word             │
  └────────────────────────────────────────┘

  Qt renders this correctly in QLabel, QTextEdit,
  QPainter::drawText(), QML Text{} — no extra code needed.
```

---

## Custom Painting with RTL Awareness

When implementing `paintEvent()` or drawing with `QPainter`, Qt does **not** automatically
mirror your custom geometry. You must handle this explicitly.

### Pattern 1: Flip the Painter Transform

```cpp
#include <QWidget>
#include <QPainter>
#include <QPaintEvent>

class DirectionalWidget : public QWidget
{
    Q_OBJECT
protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing);

        if (isRightToLeft()) {
            // Flip painter horizontally around the widget's centre
            painter.translate(width(), 0);
            painter.scale(-1.0, 1.0);
            // All subsequent drawing is now mirrored automatically
        }

        // Draw a progress bar fill from left → right (painter handles flip)
        const int fillW = static_cast<int>(width() * 0.65);
        painter.setBrush(Qt::blue);
        painter.drawRect(0, 10, fillW, height() - 20);

        // Draw an arrow tip on the trailing edge
        QPolygonF arrow;
        arrow << QPointF(fillW,      height() / 2.0)
              << QPointF(fillW - 10, height() / 2.0 - 6)
              << QPointF(fillW - 10, height() / 2.0 + 6);
        painter.setBrush(Qt::darkBlue);
        painter.drawPolygon(arrow);
    }
};
```

```
LTR result:                     RTL result (painter flipped):
┌──────────────────────────┐    ┌──────────────────────────┐
│ [=======▶         ]      │    │      [         ◀=======] │
└──────────────────────────┘    └──────────────────────────┘
```

### Pattern 2: Use QStyle for Direction-Aware Drawing

```cpp
#include <QStyleOption>
#include <QStyle>

void DirectionalWidget::paintEvent(QPaintEvent *event)
{
    QPainter painter(this);

    // QStyle respects layout direction automatically
    QStyleOptionProgressBar opt;
    opt.initFrom(this);               // sets opt.direction from widget
    opt.rect    = rect();
    opt.minimum = 0;
    opt.maximum = 100;
    opt.progress = 65;
    opt.text = "65%";
    opt.textVisible = true;

    // Draws correctly in both LTR and RTL — QStyle handles the flip
    style()->drawControl(QStyle::CE_ProgressBar, &opt, &painter, this);
}
```

### Pattern 3: Logical Rectangle Helpers

```cpp
// Helper: returns a rect anchored to the "leading" side
QRect leadingRect(const QRect &container, int width, int margin = 4)
{
    // This function respects layout direction without the caller knowing
    if (QApplication::isRightToLeft()) {
        return QRect(container.right() - width - margin,
                     container.top(), width, container.height());
    }
    return QRect(container.left() + margin,
                 container.top(), width, container.height());
}

// Helper: returns x coordinate of the "trailing" edge
int trailingX(const QRect &r, int elementWidth, int margin = 4)
{
    if (QApplication::isRightToLeft()) {
        return r.left() + margin;
    }
    return r.right() - elementWidth - margin;
}
```

---

## Testing RTL in the Simulator / Application

### Command-Line Locale Override

```bash
# Linux / macOS: set locale before launching
LANG=ar_SA.UTF-8 ./myapp
LANG=he_IL.UTF-8 ./myapp

# Windows PowerShell
$env:LANG="ar_SA.UTF-8"; .\myapp.exe
```

### In-App Toggle (Development / Debug)

```cpp
// Add a developer menu or shortcut to toggle RTL at runtime
class DevMenu : public QMenu
{
    Q_OBJECT
public:
    explicit DevMenu(QWidget *parent = nullptr) : QMenu("Dev", parent)
    {
        auto *rtlAction = addAction("Toggle RTL");
        rtlAction->setCheckable(true);
        rtlAction->setShortcut(QKeySequence("Ctrl+Shift+R"));

        connect(rtlAction, &QAction::toggled, [](bool checked) {
            qApp->setLayoutDirection(checked ? Qt::RightToLeft
                                             : Qt::LeftToRight);
        });
    }
};
```

### Programmatic Direction Force

```cpp
int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // Check command-line args for --rtl flag
    const QStringList args = QApplication::arguments();
    if (args.contains("--rtl")) {
        app.setLayoutDirection(Qt::RightToLeft);
    } else if (args.contains("--ltr")) {
        app.setLayoutDirection(Qt::LeftToRight);
    }

    // … rest of startup
}
```

```bash
# Run your app in forced RTL from command line:
./myapp --rtl
```

### QML Simulator Toggle

```qml
// A floating debug button in QML to flip direction
Item {
    id: debugOverlay
    anchors.fill: parent
    visible: Qt.application.arguments.indexOf("--debug-ui") !== -1
    z: 9999

    Button {
        anchors.bottom: parent.bottom
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottomMargin: 8
        text: "Toggle RTL"
        onClicked: {
            Qt.application.layoutDirection =
                (Qt.application.layoutDirection === Qt.RightToLeft)
                ? Qt.LeftToRight : Qt.RightToLeft
        }
    }
}
```

### RTL Testing Checklist

```
  [ ] All QHBoxLayout rows visually reversed in RTL
  [ ] All QFormLayout labels swap sides in RTL
  [ ] Directional icons (arrows, chevrons) are mirrored
  [ ] Symmetric icons (warning, close, settings) are NOT mirrored
  [ ] Text in QLabel / QTextEdit aligns to the correct leading edge
  [ ] Custom paintEvent() draws correctly in both directions
  [ ] Scroll bar appears on the LEFT side in RTL
  [ ] Tab bar tab order makes sense in RTL
  [ ] Keyboard navigation (Tab / Shift+Tab) still works logically
  [ ] Tooltips appear on the correct side
  [ ] Context menus open toward the centre of the screen
  [ ] Splitter handles can be dragged in both directions
  [ ] Numbers and punctuation not incorrectly reversed (bidi)
  [ ] Mixed LTR/RTL text (URLs, emails, code) renders correctly
```

---

## Common Pitfalls

### 1. Hard-Coded Left/Right Pixel Offsets

```cpp
// ❌ WRONG: hard-codes LTR assumption
label->move(10, 20);                      // ignores RTL
painter.drawText(5, 20, "text");          // always left-anchored

// ✅ CORRECT: use layouts, or check direction
if (isRightToLeft()) {
    painter.drawText(width() - metrics.horizontalAdvance("text") - 5, 20, "text");
} else {
    painter.drawText(5, 20, "text");
}
```

### 2. AlignLeft Instead of AlignLeading

```cpp
// ❌ WRONG: AlignLeft is always visually left, even in RTL
label->setAlignment(Qt::AlignLeft);

// ✅ CORRECT: AlignLeading follows layout direction
label->setAlignment(Qt::AlignLeading);
```

### 3. Forgetting childrenInherit in QML

```qml
// ❌ WRONG: only the root item is mirrored, children are not
Item {
    LayoutMirroring.enabled: true
    // children still use LTR!
}

// ✅ CORRECT
Item {
    LayoutMirroring.enabled: true
    LayoutMirroring.childrenInherit: true   // ← required
}
```

### 4. Mirroring Symmetric Icons

```qml
// ❌ WRONG: mirrors a warning triangle — looks identical but wastes a transform
Image { source: "warning.png"; mirror: LayoutMirroring.enabled }

// ✅ CORRECT: only mirror directional icons
Image { source: "warning.png"; mirror: false }
Image { source: "forward_arrow.png"; mirror: LayoutMirroring.enabled }
```

### 5. Scroll Bar Position

In RTL mode the vertical scroll bar should appear on the **left** side. Qt's standard scroll
areas handle this automatically. If you implement a custom scroll area:

```cpp
// ✅ Qt scroll area handles this automatically:
QScrollArea *scroll = new QScrollArea;
scroll->setLayoutDirection(Qt::RightToLeft);
// vertical scrollbar moves to left automatically
```

### 6. QGridLayout Column Reversal

`QGridLayout` does **not** reverse columns automatically in RTL — columns retain their logical
indices. You must either use `QHBoxLayout` (which does reverse) or account for this manually:

```cpp
// QGridLayout: column 0 is always column 0 regardless of direction
// Use QHBoxLayout instead, or handle visually with style sheets
```

---

## Full C++ Widget Example

```cpp
// rtl_demo.cpp  —  Demonstrates RTL layout mirroring in a Qt Widgets app
#include <QApplication>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QProgressBar>
#include <QCheckBox>
#include <QComboBox>
#include <QMenuBar>
#include <QMenu>

class DemoWindow : public QWidget
{
    Q_OBJECT
public:
    explicit DemoWindow(QWidget *parent = nullptr)
        : QWidget(parent)
    {
        setWindowTitle("RTL Layout Demo");
        resize(480, 360);

        auto *root = new QVBoxLayout(this);

        // ── Direction toggle ──────────────────────────────────────────────
        auto *toggleRow = new QHBoxLayout;
        auto *dirLabel  = new QLabel("Direction:");
        auto *combo     = new QComboBox;
        combo->addItems({"Left to Right (LTR)", "Right to Left (RTL)"});
        toggleRow->addWidget(dirLabel);
        toggleRow->addWidget(combo);
        root->addLayout(toggleRow);

        connect(combo, &QComboBox::currentIndexChanged, [](int idx) {
            qApp->setLayoutDirection(idx == 1 ? Qt::RightToLeft
                                              : Qt::LeftToRight);
        });

        // ── Form layout ───────────────────────────────────────────────────
        auto *form = new QFormLayout;
        form->addRow("Username / اسم المستخدم:", new QLineEdit);
        form->addRow("Password / كلمة المرور:", new QLineEdit);
        root->addLayout(form);

        // ── Progress bar ──────────────────────────────────────────────────
        auto *progress = new QProgressBar;
        progress->setRange(0, 100);
        progress->setValue(65);
        progress->setFormat("%p% complete");
        root->addWidget(progress);

        // ── Checkbox row ──────────────────────────────────────────────────
        auto *checkRow = new QHBoxLayout;
        checkRow->addWidget(new QCheckBox("Remember me / تذكرني"));
        checkRow->addStretch();
        root->addLayout(checkRow);

        // ── Button row ────────────────────────────────────────────────────
        auto *btnRow = new QHBoxLayout;
        btnRow->addStretch();
        auto *cancelBtn = new QPushButton("Cancel / إلغاء");
        auto *okBtn     = new QPushButton("OK / موافق");
        btnRow->addWidget(cancelBtn);
        btnRow->addWidget(okBtn);
        root->addLayout(btnRow);
    }
};

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // Start in RTL if --rtl flag passed
    if (QApplication::arguments().contains("--rtl"))
        app.setLayoutDirection(Qt::RightToLeft);

    DemoWindow w;
    w.show();
    return app.exec();
}

#include "rtl_demo.moc"
```

```
Output (LTR):                           Output (RTL):
┌──────────────────────────────────┐    ┌──────────────────────────────────┐
│ Direction: [Left to Right (LTR)▼]│    │ Direction: [Left to Right (LTR)▼]│
│                                  │    │                                  │
│ Username: [__________________]   │    │   [__________________] :Username │
│ Password: [__________________]   │    │   [__________________] :Password │
│                                  │    │                                  │
│ [========65%==========       ]   │    │ [       ==========65%========]   │
│                                  │    │                                  │
│ [✓] Remember me                  │    │                  me Remember [✓] │
│                                  │    │                                  │
│                  [Cancel]  [OK]  │    │  [OK]  [Cancel]                  │
└──────────────────────────────────┘    └──────────────────────────────────┘
```

---

## Summary

| Feature | Widget API | QML API |
|---------|-----------|---------|
| Set app direction | `QApplication::setLayoutDirection()` | `Qt.application.layoutDirection` |
| Per-widget direction | `QWidget::setLayoutDirection()` | `LayoutMirroring.enabled` |
| Cascade to children | Inherited automatically | `LayoutMirroring.childrenInherit: true` |
| Check current direction | `QWidget::isRightToLeft()` | `LayoutMirroring.enabled` |
| Mirror image | `QPixmap::transformed(QTransform().scale(-1,1))` | `Image { mirror: true }` |
| Direction-independent align | `Qt::AlignLeading` / `Qt::AlignTrailing` | `anchors.left` auto-flips |
| String direction | `QString::isRightToLeft()` | N/A (QML auto bidi) |
| Custom draw mirroring | Flip `QPainter` transform or check `isRightToLeft()` | Anchors auto-mirror |
| Test quickly | `--rtl` argument or `setLayoutDirection()` in `main()` | Toggle `Qt.application.layoutDirection` |

### Key Takeaways

1. **Set direction at the `QApplication` level** — it propagates to every widget automatically.
2. **Use `Qt::AlignLeading` / `Qt::AlignTrailing`** instead of `AlignLeft` / `AlignRight` in
   direction-independent code.
3. **`QHBoxLayout` and `QFormLayout` reverse automatically** in RTL; `QGridLayout` does not.
4. **Only mirror directional icons** (arrows, play/back controls); symmetric icons must stay fixed.
5. **Custom `paintEvent()` code is your responsibility** — either flip the `QPainter` transform
   or use `QStyle` drawing routines which are RTL-aware.
6. **In QML, always pair** `LayoutMirroring.enabled` **with** `childrenInherit: true`; without it
   only the root item is affected.
7. **Test early and often** using the `--rtl` command-line trick or an in-app toggle, not just
   at the end of development.
8. **Bidirectional text** (mixed Arabic + Latin in the same string) is handled automatically by
   Qt's Unicode bidi implementation — no extra code is required.

---

*Document: 82 — RTL Layouts & Mirroring | Qt Framework Reference Series*