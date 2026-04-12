# 86. Dynamic Theming & Dark Mode in Qt


1. **Architecture overview** — ASCII diagram showing how Widgets, QML Views, and Qt Quick Controls all derive from the central `ThemeSingleton`, which in turn drives `QPalette` and the platform OS dark-mode APIs.

2. **System Palette** — Reading `QPalette` roles/groups, building custom dark and light palettes from scratch, and applying them via `QApplication::setPalette()` with the Fusion style.

3. **`QStyle::StandardPixmap`** — Fetching theme-aware icons at runtime and refreshing them after a palette switch using `unpolish/polish/update`.

4. **`ThemeSingleton` (C++)** — A full header + implementation of a `Q_PROPERTY`-based singleton that owns all colour tokens, emits `themeChanged()`, and propagates to `QPalette` automatically.

5. **QML Material theme toggle** — `Material.theme: Material.Dark / Light` driven by the C++ singleton, exposed via `setContextProperty`.

6. **QML colour bindings** — Direct property bindings (`color: themeController.background`) and a `ColorAnimation` `Behavior` for smooth crossfade transitions.

7. **OS dark-mode detection** — `QStyleHints::colorSchemeChanged` (Qt 6.5+) and a Qt 5-compatible palette-lightness heuristic as fallback.

8. **Complete self-contained demo** — A ready-to-compile single-file Widgets app with the full toggle/refresh cycle.

9. **Summary table** — A compact ASCII reference grid of all key APIs and design principles.


> **Topics covered:** System palette (`Qt.application.palette`), `QStyle::StandardPixmap`,
> Material theme toggle, binding colours to a central theme singleton updated at runtime.

---

## Table of Contents

1. [Introduction](#introduction)
2. [Architecture Overview](#architecture-overview)
3. [The System Palette](#the-system-palette)
4. [QStyle and StandardPixmaps](#qstyle-and-standardpixmaps)
5. [Central Theme Singleton](#central-theme-singleton)
6. [Applying Themes at Runtime](#applying-themes-at-runtime)
7. [Qt Quick / QML Material Theme Toggle](#qt-quick--qml-material-theme-toggle)
8. [Binding Colours to the Theme Singleton in QML](#binding-colours-to-the-theme-singleton-in-qml)
9. [Dark Mode Detection (Platform Integration)](#dark-mode-detection-platform-integration)
10. [Complete Working Example](#complete-working-example)
11. [Summary](#summary)

---

## Introduction

Dynamic theming lets your Qt application switch its visual appearance — colours, icons, fonts, and
spacing — at runtime without restarting. Dark Mode support goes one step further and synchronises
the application's look with the host operating system's preferred colour scheme.

Qt provides several complementary mechanisms:

| Mechanism | Layer | Primary Use |
|---|---|---|
| `QPalette` / `QApplication::setPalette()` | Widgets | Colour roles for all widget paint operations |
| `QStyle` / `QStyleFactory` | Widgets | Drawing primitives, standard icons |
| `QStyle::StandardPixmap` | Widgets | Theme-aware icons (close, info, warning, …) |
| `Qt.application.palette` (QML) | Qt Quick | Expose palette to QML bindings |
| `Material.theme` (Qt Quick Controls 2) | Qt Quick | Flip Light ↔ Dark for Material style |
| Custom Theme Singleton | Both | Central source-of-truth, bindable at runtime |

---

## Architecture Overview

```
  ┌──────────────────────────────────────────────────────────────┐
  │                     Application Layer                         │
  │                                                              │
  │   ┌────────────┐     ┌─────────────┐     ┌───────────────┐  │
  │   │  Widgets   │     │  QML Views  │     │  QML Controls │  │
  │   │ (QPalette) │     │ (bindings)  │     │ (Material.*) │  │
  │   └─────┬──────┘     └──────┬──────┘     └───────┬───────┘  │
  │         │                   │                     │          │
  │         └───────────────────┼─────────────────────┘          │
  │                             │                                │
  │               ┌─────────────▼────────────┐                  │
  │               │   ThemeSingleton (C++)    │                  │
  │               │  - isDarkMode : bool      │                  │
  │               │  - accent, bg, fg colours │                  │
  │               │  - themeChanged() signal  │                  │
  │               └─────────────┬────────────┘                  │
  │                             │                                │
  │         ┌───────────────────┼──────────────────┐            │
  │         │                   │                  │            │
  │  ┌──────▼──────┐  ┌─────────▼──────┐  ┌───────▼────────┐  │
  │  │  QPalette   │  │ QApplication   │  │  Platform OS   │  │
  │  │  Builder   │  │  ::setPalette  │  │  Dark Mode API │  │
  │  └────────────┘  └────────────────┘  └────────────────┘  │
  └──────────────────────────────────────────────────────────────┘
```

---

## The System Palette

`QPalette` holds colour roles (e.g. `Window`, `WindowText`, `Button`, `Highlight`) for three colour
groups (Active, Inactive, Disabled). Qt uses these roles internally to paint every widget.

### Palette Colour Groups and Roles

```
  ColorGroup ──────────────────────────────────────────────
  │  Active   (focused window)
  │  Inactive (unfocused window)
  │  Disabled (greyed-out widgets)
  └─────────────────────────────────────────────────────────

  ColorRole ───────────────────────────────────────────────
  │  Window          Base            Highlight
  │  WindowText      AlternateBase   HighlightedText
  │  Button          Text            Link
  │  ButtonText      BrightText      LinkVisited
  │  Mid             Shadow          ToolTipBase
  │  Light           Dark            ToolTipText
  └─────────────────────────────────────────────────────────
```

### Reading the Current System Palette

```cpp
#include <QApplication>
#include <QPalette>
#include <QColor>
#include <QDebug>

void inspectSystemPalette()
{
    const QPalette pal = QApplication::palette();

    QColor windowColor   = pal.color(QPalette::Active, QPalette::Window);
    QColor textColor     = pal.color(QPalette::Active, QPalette::WindowText);
    QColor highlightColor = pal.color(QPalette::Active, QPalette::Highlight);

    qDebug() << "Window background:" << windowColor.name();
    qDebug() << "Window text:"       << textColor.name();
    qDebug() << "Highlight:"         << highlightColor.name();

    // Simple dark-mode heuristic: dark background = dark mode
    bool isDark = windowColor.lightness() < 128;
    qDebug() << "Dark mode inferred:" << isDark;
}
```

### Building and Applying a Custom Dark Palette

```cpp
#include <QApplication>
#include <QPalette>
#include <QColor>

QPalette buildDarkPalette()
{
    QPalette palette;

    // --- Backgrounds ---
    palette.setColor(QPalette::Window,          QColor(0x1E, 0x1E, 0x1E));
    palette.setColor(QPalette::Base,            QColor(0x12, 0x12, 0x12));
    palette.setColor(QPalette::AlternateBase,   QColor(0x2A, 0x2A, 0x2A));
    palette.setColor(QPalette::ToolTipBase,     QColor(0x2A, 0x2A, 0x2A));

    // --- Foregrounds ---
    palette.setColor(QPalette::WindowText,      QColor(0xE0, 0xE0, 0xE0));
    palette.setColor(QPalette::Text,            QColor(0xE0, 0xE0, 0xE0));
    palette.setColor(QPalette::BrightText,      Qt::white);
    palette.setColor(QPalette::ToolTipText,     QColor(0xE0, 0xE0, 0xE0));

    // --- Buttons ---
    palette.setColor(QPalette::Button,          QColor(0x2D, 0x2D, 0x2D));
    palette.setColor(QPalette::ButtonText,      QColor(0xE0, 0xE0, 0xE0));

    // --- Highlights ---
    palette.setColor(QPalette::Highlight,       QColor(0x26, 0x4F, 0x78));
    palette.setColor(QPalette::HighlightedText, Qt::white);

    // --- Shadows / borders ---
    palette.setColor(QPalette::Mid,             QColor(0x55, 0x55, 0x55));
    palette.setColor(QPalette::Dark,            QColor(0x0A, 0x0A, 0x0A));
    palette.setColor(QPalette::Shadow,          Qt::black);

    // --- Disabled group (visually muted) ---
    palette.setColor(QPalette::Disabled, QPalette::WindowText, QColor(0x80, 0x80, 0x80));
    palette.setColor(QPalette::Disabled, QPalette::Text,       QColor(0x80, 0x80, 0x80));
    palette.setColor(QPalette::Disabled, QPalette::ButtonText, QColor(0x80, 0x80, 0x80));

    return palette;
}

QPalette buildLightPalette()
{
    QPalette palette;

    palette.setColor(QPalette::Window,          QColor(0xF0, 0xF0, 0xF0));
    palette.setColor(QPalette::Base,            Qt::white);
    palette.setColor(QPalette::AlternateBase,   QColor(0xE8, 0xE8, 0xE8));
    palette.setColor(QPalette::WindowText,      QColor(0x20, 0x20, 0x20));
    palette.setColor(QPalette::Text,            QColor(0x20, 0x20, 0x20));
    palette.setColor(QPalette::Button,          QColor(0xE0, 0xE0, 0xE0));
    palette.setColor(QPalette::ButtonText,      QColor(0x20, 0x20, 0x20));
    palette.setColor(QPalette::Highlight,       QColor(0x00, 0x78, 0xD4));
    palette.setColor(QPalette::HighlightedText, Qt::white);

    return palette;
}

// Apply at startup or on toggle
void applyTheme(bool dark)
{
    QApplication::setPalette(dark ? buildDarkPalette() : buildLightPalette());

    // Also switch QStyle on Fusion for best colour fidelity
    // (Fusion honours every palette role, unlike native styles)
    QApplication::setStyle("Fusion");
}
```

> **Tip:** The **Fusion** style is palette-driven by design and gives the most consistent results
> when you supply a custom `QPalette`. Native styles (Windows, macOS, Breeze) may partially
> override some roles.

---

## QStyle and StandardPixmaps

`QStyle::StandardPixmap` provides platform-appropriate icons that automatically adapt to the
current style and palette.

### Standard Pixmap Reference (selection)

```
  SP_MessageBoxInformation       SP_MessageBoxWarning
  SP_MessageBoxCritical          SP_MessageBoxQuestion
  SP_DialogOkButton              SP_DialogCancelButton
  SP_DialogCloseButton           SP_DialogApplyButton
  SP_DialogResetButton           SP_DialogHelpButton
  SP_FileDialogNewFolder         SP_FileDialogBack
  SP_DirOpenIcon                 SP_DirClosedIcon
  SP_FileIcon                    SP_TrashIcon
  SP_ArrowUp  SP_ArrowDown       SP_ArrowLeft  SP_ArrowRight
  SP_BrowserReload               SP_BrowserStop
  SP_MediaPlay  SP_MediaPause    SP_MediaStop
  SP_TitleBarCloseButton         SP_TitleBarMaxButton
  SP_TitleBarMinButton           SP_TitleBarNormalButton
```

### Fetching a Theme-Aware Icon at Runtime

```cpp
#include <QApplication>
#include <QStyle>
#include <QIcon>
#include <QLabel>
#include <QPushButton>

// Retrieve a standard icon that matches the current palette/style
QIcon standardIcon(QStyle::StandardPixmap sp, QWidget *widget = nullptr)
{
    return QApplication::style()->standardIcon(sp, nullptr, widget);
}

void setupThemedButtons(QWidget *parent)
{
    // These icons automatically reflect light or dark palette
    QPushButton *okBtn    = new QPushButton(parent);
    QPushButton *warnBtn  = new QPushButton(parent);
    QPushButton *closeBtn = new QPushButton(parent);

    okBtn->setIcon(standardIcon(QStyle::SP_DialogOkButton));
    okBtn->setText("OK");

    warnBtn->setIcon(standardIcon(QStyle::SP_MessageBoxWarning));
    warnBtn->setText("Warn");

    closeBtn->setIcon(standardIcon(QStyle::SP_TitleBarCloseButton));
    closeBtn->setText("Close");
}
```

### Regenerating Icons After a Theme Switch

When the palette changes the style's rendering of `StandardPixmap` may also change (e.g. dark icons
on light backgrounds vs. light icons on dark). Force a repaint on all widgets after a palette update:

```cpp
void refreshAllWidgets()
{
    // Walk every top-level widget and ask it to restyle
    for (QWidget *w : QApplication::topLevelWidgets()) {
        w->style()->unpolish(w);
        w->style()->polish(w);
        w->update();
    }
}
```

---

## Central Theme Singleton

A singleton exposes the theme as Q_PROPERTYs and emits a `themeChanged()` signal so that every
widget and QML binding can react without a direct dependency on `QApplication`.

### ThemeSingleton Header (`themeSingleton.h`)

```cpp
#pragma once
#include <QObject>
#include <QColor>

class ThemeSingleton : public QObject
{
    Q_OBJECT

    Q_PROPERTY(bool   isDark       READ isDark       NOTIFY themeChanged)
    Q_PROPERTY(QColor background   READ background   NOTIFY themeChanged)
    Q_PROPERTY(QColor foreground   READ foreground   NOTIFY themeChanged)
    Q_PROPERTY(QColor accent       READ accent       NOTIFY themeChanged)
    Q_PROPERTY(QColor cardBg       READ cardBg       NOTIFY themeChanged)
    Q_PROPERTY(QColor borderColor  READ borderColor  NOTIFY themeChanged)
    Q_PROPERTY(QColor mutedText    READ mutedText    NOTIFY themeChanged)
    Q_PROPERTY(int    borderRadius READ borderRadius NOTIFY themeChanged)

public:
    static ThemeSingleton *instance();

    bool   isDark()       const { return m_isDark; }
    QColor background()   const { return m_background; }
    QColor foreground()   const { return m_foreground; }
    QColor accent()       const { return m_accent; }
    QColor cardBg()       const { return m_cardBg; }
    QColor borderColor()  const { return m_borderColor; }
    QColor mutedText()    const { return m_mutedText; }
    int    borderRadius() const { return m_borderRadius; }

public slots:
    void setDarkMode(bool dark);
    void toggleTheme();

signals:
    void themeChanged();

private:
    explicit ThemeSingleton(QObject *parent = nullptr);
    void applyCurrentTheme();

    bool   m_isDark        = false;
    QColor m_background;
    QColor m_foreground;
    QColor m_accent;
    QColor m_cardBg;
    QColor m_borderColor;
    QColor m_mutedText;
    int    m_borderRadius  = 6;
};
```

### ThemeSingleton Implementation (`themeSingleton.cpp`)

```cpp
#include "themeSingleton.h"
#include <QApplication>

ThemeSingleton *ThemeSingleton::instance()
{
    static ThemeSingleton inst;
    return &inst;
}

ThemeSingleton::ThemeSingleton(QObject *parent)
    : QObject(parent)
{
    applyCurrentTheme();
}

void ThemeSingleton::toggleTheme()
{
    setDarkMode(!m_isDark);
}

void ThemeSingleton::setDarkMode(bool dark)
{
    if (m_isDark == dark)
        return;
    m_isDark = dark;
    applyCurrentTheme();
    emit themeChanged();
}

void ThemeSingleton::applyCurrentTheme()
{
    if (m_isDark) {
        // ── Dark colour tokens ──────────────────────────
        m_background  = QColor("#1E1E2E");   // deep navy-black
        m_foreground  = QColor("#CDD6F4");   // soft white
        m_accent      = QColor("#89B4FA");   // blue accent
        m_cardBg      = QColor("#2A2A3E");   // slightly lighter panel
        m_borderColor = QColor("#45475A");   // subtle border
        m_mutedText   = QColor("#6C7086");   // dimmed label text
    } else {
        // ── Light colour tokens ─────────────────────────
        m_background  = QColor("#EFF1F5");   // off-white
        m_foreground  = QColor("#4C4F69");   // dark grey text
        m_accent      = QColor("#1E66F5");   // vibrant blue
        m_cardBg      = QColor("#FFFFFF");   // white card
        m_borderColor = QColor("#DCE0E8");   // light border
        m_mutedText   = QColor("#9CA0B0");   // dimmed label text
    }

    // Propagate to Qt's widget system so QPalette-driven widgets update too
    QPalette palette = QApplication::palette();
    palette.setColor(QPalette::Window,       m_background);
    palette.setColor(QPalette::WindowText,   m_foreground);
    palette.setColor(QPalette::Base,         m_cardBg);
    palette.setColor(QPalette::Text,         m_foreground);
    palette.setColor(QPalette::Button,       m_cardBg);
    palette.setColor(QPalette::ButtonText,   m_foreground);
    palette.setColor(QPalette::Highlight,    m_accent);
    palette.setColor(QPalette::HighlightedText, QColor("#FFFFFF"));
    QApplication::setPalette(palette);
}
```

---

## Applying Themes at Runtime

### Connecting a Widget to the Theme Singleton

```cpp
#include <QMainWindow>
#include <QPushButton>
#include <QVBoxLayout>
#include "themeSingleton.h"

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr)
        : QMainWindow(parent)
    {
        auto *central  = new QWidget(this);
        auto *layout   = new QVBoxLayout(central);

        m_toggleBtn = new QPushButton("Switch to Dark Mode", this);
        layout->addWidget(m_toggleBtn);
        setCentralWidget(central);

        // React to theme changes ─────────────────────────
        connect(ThemeSingleton::instance(), &ThemeSingleton::themeChanged,
                this, &MainWindow::onThemeChanged);

        // Toggle the theme on button click
        connect(m_toggleBtn, &QPushButton::clicked,
                ThemeSingleton::instance(), &ThemeSingleton::toggleTheme);
    }

private slots:
    void onThemeChanged()
    {
        ThemeSingleton *theme = ThemeSingleton::instance();

        // Re-style this window using the new colour tokens
        QString bg  = theme->background().name();
        QString fg  = theme->foreground().name();
        QString acc = theme->accent().name();
        QString card = theme->cardBg().name();

        setStyleSheet(QString(
            "QMainWindow, QWidget {"
            "  background-color: %1;"
            "  color: %2; }"
            "QPushButton {"
            "  background-color: %4;"
            "  color: %2;"
            "  border: 1px solid %3;"
            "  border-radius: 6px;"
            "  padding: 6px 14px; }"
            "QPushButton:hover {"
            "  background-color: %3;"
            "  color: #FFFFFF; }"
        ).arg(bg, fg, acc, card));

        m_toggleBtn->setText(
            theme->isDark() ? "Switch to Light Mode" : "Switch to Dark Mode");

        // Refresh standard pixmap icons
        for (QWidget *w : QApplication::topLevelWidgets()) {
            w->style()->unpolish(w);
            w->style()->polish(w);
            w->update();
        }
    }

private:
    QPushButton *m_toggleBtn = nullptr;
};
```

---

## Qt Quick / QML Material Theme Toggle

Qt Quick Controls 2 with the **Material** style exposes a `Material.theme` attached property that
accepts `Material.Light` or `Material.Dark`.

### Visual Representation of Material Theme States

```
  Light Theme                       Dark Theme
  ┌─────────────────────────────┐   ┌─────────────────────────────┐
  │ ████████████████████████    │   │ ░░░░░░░░░░░░░░░░░░░░░░░░░   │
  │ ██ AppBar (Blue)         ██ │   │ ░░ AppBar (Dark Blue)    ░░ │
  │ ████████████████████████    │   │ ░░░░░░░░░░░░░░░░░░░░░░░░░   │
  │                             │   │                             │
  │  [Card: #FFFFFF bg       ]  │   │  [Card: #1E1E1E bg       ]  │
  │  Title text  (dark grey)    │   │  Title text  (light grey)   │
  │  Body text ............     │   │  Body text ............     │
  │                             │   │                             │
  │  [ Primary Button  ]        │   │  [ Primary Button  ]        │
  │                             │   │                             │
  │  Background: #FAFAFA        │   │  Background: #121212        │
  └─────────────────────────────┘   └─────────────────────────────┘
```

### QML — Material Dark/Light Toggle (`main.qml`)

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import QtQuick.Controls.Material 2.15
import QtQuick.Layouts 1.15

ApplicationWindow {
    id: root
    width: 480
    height: 640
    visible: true
    title: "Dynamic Theming Demo"

    // ── Material theme toggled at runtime ─────────────────
    Material.theme:    themeController.isDark ? Material.Dark : Material.Light
    Material.accent:   Material.Blue
    Material.primary:  Material.Indigo

    // ── Layout ────────────────────────────────────────────
    ColumnLayout {
        anchors.fill: parent
        anchors.margins: 24
        spacing: 16

        // Header
        RowLayout {
            Layout.fillWidth: true
            Label {
                text: "Dynamic Theming"
                font.pixelSize: 22
                font.weight: Font.Medium
                Layout.fillWidth: true
            }
            Switch {
                id: darkSwitch
                text: "Dark"
                checked: themeController.isDark
                onToggled: themeController.toggleTheme()
            }
        }

        // Card using the current palette
        Pane {
            Layout.fillWidth: true
            Material.elevation: 2
            ColumnLayout {
                Label { text: "Accent:  " + Material.accentColor }
                Label { text: "Background: " + Material.backgroundColor }
                Label { text: "Foreground: " + Material.foregroundColor }
            }
        }

        // Demonstrate standard controls reacting to theme
        Button {
            text: "Primary Action"
            highlighted: true
            Layout.fillWidth: true
        }
        Button {
            text: "Secondary Action"
            Layout.fillWidth: true
        }
        TextField {
            placeholderText: "Enter text…"
            Layout.fillWidth: true
        }
        ProgressBar {
            value: 0.65
            Layout.fillWidth: true
        }

        Item { Layout.fillHeight: true }
    }
}
```

### Exposing the C++ Singleton to QML

```cpp
// main.cpp
#include <QGuiApplication>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include "themeSingleton.h"

int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    // Set Fusion style for widget layer; Material for QML
    qputenv("QT_QUICK_CONTROLS_STYLE", "Material");

    QQmlApplicationEngine engine;

    // Make the singleton available to all QML files as "themeController"
    engine.rootContext()->setContextProperty(
        "themeController", ThemeSingleton::instance());

    engine.load(QUrl(QStringLiteral("qrc:/main.qml")));
    return app.exec();
}
```

---

## Binding Colours to the Theme Singleton in QML

Once `themeController` is a context property, every colour in QML can bind directly to it. Bindings
automatically re-evaluate whenever `themeChanged()` fires.

### QML Colour Bindings

```qml
import QtQuick 2.15
import QtQuick.Controls 2.15

// A custom card component that reacts to theme changes
Rectangle {
    id: themedCard
    width: 320
    height: 180
    radius: themeController.borderRadius     // bound to C++ property

    // Direct binding to ThemeSingleton properties ─────────
    color:  themeController.cardBg           // QColor → JS color auto-conversion
    border.color: themeController.borderColor
    border.width: 1

    // Drop shadow hint (visual only)
    layer.enabled: true
    layer.effect: null                        // add ShaderEffect drop-shadow here

    Column {
        anchors { left: parent.left; top: parent.top; margins: 16 }
        spacing: 8

        Text {
            text: "Card Title"
            font.pixelSize: 18
            font.weight: Font.Medium
            color: themeController.foreground    // bound
        }
        Text {
            text: "Supporting body text that\nspans two lines."
            font.pixelSize: 14
            color: themeController.mutedText     // bound — dimmer colour
        }
    }

    Row {
        anchors { right: parent.right; bottom: parent.bottom; margins: 12 }
        spacing: 8

        // Accent button
        Rectangle {
            width: 90; height: 34; radius: themeController.borderRadius
            color: themeController.accent

            Text {
                anchors.centerIn: parent
                text: "Action"
                color: "#FFFFFF"
                font.pixelSize: 13
            }
            MouseArea {
                anchors.fill: parent
                onClicked: themeController.toggleTheme()
            }
        }
    }
}
```

### Binding with `Connections` (imperative style for complex logic)

```qml
Connections {
    target: themeController        // watches the C++ object's signals
    function onThemeChanged() {
        // React imperatively when a simple binding is not enough
        canvas.requestPaint()      // repaint a Canvas element
        myAnimation.restart()      // restart a theme-transition animation
        console.log("Theme is now:", themeController.isDark ? "Dark" : "Light")
    }
}
```

### Smooth Theme Transition Animation

```qml
// Wrap the root background in a Behavior for smooth colour crossfade
Rectangle {
    id: rootBackground
    anchors.fill: parent

    color: themeController.background

    Behavior on color {
        ColorAnimation { duration: 300; easing.type: Easing.InOutQuad }
    }
}
```

---

## Dark Mode Detection (Platform Integration)

### Reading the OS Preference (Qt 6.5+)

Qt 6.5 introduced `Qt::ColorScheme` and `QStyleHints::colorScheme`:

```cpp
#include <QGuiApplication>
#include <QStyleHints>
#include <Qt>

void detectAndApplyOsTheme()
{
    // Qt::ColorScheme::Dark / Light / Unknown
    Qt::ColorScheme scheme = QGuiApplication::styleHints()->colorScheme();
    bool dark = (scheme == Qt::ColorScheme::Dark);
    ThemeSingleton::instance()->setDarkMode(dark);
}

// Automatically follow OS changes
void watchOsTheme(QObject *parent)
{
    QObject::connect(
        QGuiApplication::styleHints(), &QStyleHints::colorSchemeChanged,
        parent, [](Qt::ColorScheme scheme) {
            ThemeSingleton::instance()->setDarkMode(
                scheme == Qt::ColorScheme::Dark);
        });
}
```

### Fallback: Palette Heuristic (Qt 5 compatible)

```cpp
bool isSystemDarkMode()
{
    const QColor windowColor =
        QApplication::palette().color(QPalette::Window);
    // Window background luminance < 50 % → dark theme
    return windowColor.lightness() < 128;
}
```

### Windows-Specific Registry Read (Qt 5 / Windows 10)

```cpp
#ifdef Q_OS_WIN
#include <QSettings>

bool isWindowsDarkMode()
{
    QSettings reg(
        R"(HKEY_CURRENT_USER\Software\Microsoft\Windows\CurrentVersion)"
        R"(\Themes\Personalize)",
        QSettings::NativeFormat);
    // Value 0 → dark mode enabled
    return reg.value("AppsUseLightTheme", 1).toInt() == 0;
}
#endif
```

---

## Complete Working Example

The following shows the full flow in one file for a small Widgets application.

### Visual Layout of the Demo Window

```
  ╔═══════════════════════════════════════════════════════╗
  ║  Dynamic Theme Demo                          [─][□][×] ║
  ╠═══════════════════════════════════════════════════════╣
  ║                                                       ║
  ║   ┌───────────────────────────────────────────────┐  ║
  ║   │  Appearance Settings                          │  ║
  ║   │                                               │  ║
  ║   │  Theme:   ● Light   ○ Dark                    │  ║
  ║   │                                               │  ║
  ║   │  Accent colour:  [ Blue ▾ ]                   │  ║
  ║   │                                               │  ║
  ║   └───────────────────────────────────────────────┘  ║
  ║                                                       ║
  ║   ┌───────────────────────────────────────────────┐  ║
  ║   │  Preview                                      │  ║
  ║   │                                               │  ║
  ║   │  [ ✓ OK  ]  [ ⚠ Warn ]  [ ✖ Close ]          │  ║
  ║   │                                               │  ║
  ║   │  ░░░░░░░░░░░░░░░░░░░░░░░░░░ 65 %             │  ║
  ║   │                                               │  ║
  ║   │  List item one      Enabled                   │  ║
  ║   │  List item two      Enabled                   │  ║
  ║   │  List item three    Disabled                  │  ║
  ║   └───────────────────────────────────────────────┘  ║
  ║                                                       ║
  ╚═══════════════════════════════════════════════════════╝
```

### `main.cpp` — Self-Contained Demo

```cpp
#include <QApplication>
#include <QMainWindow>
#include <QWidget>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QRadioButton>
#include <QPushButton>
#include <QProgressBar>
#include <QListWidget>
#include <QLabel>
#include <QComboBox>
#include <QStyle>
#include <QPalette>
#include <QColor>
#include <QButtonGroup>

// ── Minimal inline ThemeSingleton ────────────────────────────────────────────
#include <QObject>

class Theme : public QObject {
    Q_OBJECT
public:
    static Theme *inst() { static Theme t; return &t; }

    bool   dark()        const { return m_dark; }
    QColor background()  const { return m_dark ? QColor("#1E1E2E") : QColor("#EFF1F5"); }
    QColor foreground()  const { return m_dark ? QColor("#CDD6F4") : QColor("#4C4F69"); }
    QColor accent()      const { return m_dark ? QColor("#89B4FA") : QColor("#1E66F5"); }
    QColor cardBg()      const { return m_dark ? QColor("#2A2A3E") : QColor("#FFFFFF"); }

public slots:
    void setDark(bool d) {
        if (m_dark == d) return;
        m_dark = d;
        applyPalette();
        emit changed();
    }
    void toggle() { setDark(!m_dark); }

signals:
    void changed();

private:
    Theme() { applyPalette(); }
    bool m_dark = false;

    void applyPalette() {
        QPalette p;
        p.setColor(QPalette::Window,         background());
        p.setColor(QPalette::WindowText,     foreground());
        p.setColor(QPalette::Base,           cardBg());
        p.setColor(QPalette::Text,           foreground());
        p.setColor(QPalette::Button,         cardBg());
        p.setColor(QPalette::ButtonText,     foreground());
        p.setColor(QPalette::Highlight,      accent());
        p.setColor(QPalette::HighlightedText,QColor("#FFFFFF"));
        QApplication::setPalette(p);
    }
};

// ── Demo main window ─────────────────────────────────────────────────────────
class DemoWindow : public QMainWindow {
    Q_OBJECT
public:
    DemoWindow() {
        setWindowTitle("Dynamic Theme Demo");
        resize(520, 480);

        auto *central = new QWidget;
        auto *root    = new QVBoxLayout(central);
        root->setSpacing(16);
        root->setContentsMargins(20, 20, 20, 20);
        setCentralWidget(central);

        // ── Settings group ──────────────────────────────
        auto *settingsGroup  = new QGroupBox("Appearance Settings");
        auto *settingsLayout = new QVBoxLayout(settingsGroup);

        auto *themeRow    = new QHBoxLayout;
        auto *btnGroup    = new QButtonGroup(this);
        m_lightRb         = new QRadioButton("Light");
        m_darkRb          = new QRadioButton("Dark");
        btnGroup->addButton(m_lightRb);
        btnGroup->addButton(m_darkRb);
        m_lightRb->setChecked(true);
        themeRow->addWidget(new QLabel("Theme:"));
        themeRow->addWidget(m_lightRb);
        themeRow->addWidget(m_darkRb);
        themeRow->addStretch();

        auto *accentRow   = new QHBoxLayout;
        m_accentCombo     = new QComboBox;
        m_accentCombo->addItems({ "Blue", "Purple", "Teal", "Orange" });
        accentRow->addWidget(new QLabel("Accent colour:"));
        accentRow->addWidget(m_accentCombo);
        accentRow->addStretch();

        settingsLayout->addLayout(themeRow);
        settingsLayout->addLayout(accentRow);
        root->addWidget(settingsGroup);

        // ── Preview group ───────────────────────────────
        auto *previewGroup  = new QGroupBox("Preview");
        auto *previewLayout = new QVBoxLayout(previewGroup);

        // Standard-pixmap buttons
        auto *btnRow = new QHBoxLayout;
        m_okBtn    = new QPushButton("OK");
        m_warnBtn  = new QPushButton("Warn");
        m_closeBtn = new QPushButton("Close");
        btnRow->addWidget(m_okBtn);
        btnRow->addWidget(m_warnBtn);
        btnRow->addWidget(m_closeBtn);
        btnRow->addStretch();

        m_progress = new QProgressBar;
        m_progress->setValue(65);

        m_list = new QListWidget;
        m_list->addItem("List item one");
        m_list->addItem("List item two");
        auto *disabledItem = new QListWidgetItem("List item three (disabled)");
        disabledItem->setFlags(disabledItem->flags() & ~Qt::ItemIsEnabled);
        m_list->addItem(disabledItem);

        previewLayout->addLayout(btnRow);
        previewLayout->addWidget(m_progress);
        previewLayout->addWidget(m_list);
        root->addWidget(previewGroup);

        // ── Connections ─────────────────────────────────
        connect(m_darkRb,  &QRadioButton::toggled,
                Theme::inst(), &Theme::setDark);
        connect(Theme::inst(), &Theme::changed,
                this, &DemoWindow::onThemeChanged);

        onThemeChanged();    // initial polish
    }

private slots:
    void onThemeChanged() {
        // Refresh standard-pixmap icons
        auto *style = QApplication::style();
        m_okBtn->setIcon(   style->standardIcon(QStyle::SP_DialogOkButton));
        m_warnBtn->setIcon( style->standardIcon(QStyle::SP_MessageBoxWarning));
        m_closeBtn->setIcon(style->standardIcon(QStyle::SP_DialogCloseButton));

        // Refresh all widgets
        for (QWidget *w : QApplication::topLevelWidgets()) {
            w->style()->unpolish(w);
            w->style()->polish(w);
            w->update();
        }
    }

private:
    QRadioButton *m_lightRb  = nullptr;
    QRadioButton *m_darkRb   = nullptr;
    QComboBox    *m_accentCombo = nullptr;
    QPushButton  *m_okBtn    = nullptr;
    QPushButton  *m_warnBtn  = nullptr;
    QPushButton  *m_closeBtn = nullptr;
    QProgressBar *m_progress = nullptr;
    QListWidget  *m_list     = nullptr;
};

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setStyle("Fusion");   // best palette-driven style

    DemoWindow w;
    w.show();
    return app.exec();
}

#include "main.moc"
```

---

## Summary

```
  ┌─────────────────────────────────────────────────────────────────────────┐
  │                  Dynamic Theming & Dark Mode — Quick Reference          │
  ├─────────────────────────────────────────────────────────────────────────┤
  │ Topic                  │ Key API / Pattern                              │
  ├────────────────────────┼────────────────────────────────────────────────┤
  │ System palette read    │ QApplication::palette()                        │
  │                        │ QPalette::color(group, role)                   │
  ├────────────────────────┼────────────────────────────────────────────────┤
  │ Apply custom palette   │ QApplication::setPalette(palette)              │
  │                        │ QApplication::setStyle("Fusion")               │
  ├────────────────────────┼────────────────────────────────────────────────┤
  │ Standard icons         │ QApplication::style()->                        │
  │                        │   standardIcon(SP_DialogOkButton, …)           │
  ├────────────────────────┼────────────────────────────────────────────────┤
  │ Theme singleton        │ QObject with Q_PROPERTY + themeChanged()       │
  │                        │ signal; setContextProperty() to QML            │
  ├────────────────────────┼────────────────────────────────────────────────┤
  │ QML Material toggle    │ Material.theme: Material.Dark / Light          │
  │                        │ Controlled via bound C++ property              │
  ├────────────────────────┼────────────────────────────────────────────────┤
  │ QML colour binding     │ color: themeController.background              │
  │                        │ Behavior on color { ColorAnimation {} }        │
  ├────────────────────────┼────────────────────────────────────────────────┤
  │ OS dark mode (Qt 6.5+) │ QGuiApplication::styleHints()->colorScheme()   │
  │                        │ QStyleHints::colorSchemeChanged signal         │
  ├────────────────────────┼────────────────────────────────────────────────┤
  │ Refresh widgets        │ style()->unpolish(w); style()->polish(w);      │
  │                        │ w->update();                                   │
  └────────────────────────┴────────────────────────────────────────────────┘

  Key design principles
  ─────────────────────
  ① Single source of truth — ThemeSingleton owns all colour tokens.
  ② Signal-driven — emit themeChanged(); all bindings / slots react.
  ③ Palette-first for widgets — let QPalette drive paint rather than
     hardcoding colours in stylesheets.
  ④ Material.theme for Qt Quick Controls 2 — one property flips the
     entire control set; use attached properties for fine-grained overrides.
  ⑤ Smooth transitions — wrap QML colour properties in ColorAnimation
     Behavior for a professional crossfade effect.
  ⑥ Follow the OS — connect to QStyleHints::colorSchemeChanged (Qt 6.5+)
     so the app respects the user's system preference automatically.
```

---

*Generated for the Qt Dynamic Theming & Dark Mode topic — Qt 5.15 / Qt 6.x compatible.*