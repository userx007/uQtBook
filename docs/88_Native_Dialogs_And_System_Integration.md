# 88. Native Dialogs & System Integration

- **QFileDialog** — static convenience functions for open/save/directory, plus instantiated form with custom embedded widgets and the `DontUseNativeDialog` option.
- **QColorDialog** — static `getColor()` and a non-modal instantiated variant for real-time preview.
- **QMessageBox** — all four severity levels, custom button roles, and detailed expandable text.
- **Native vs. Qt-Rendered** — a feature matrix, runtime control via options/attributes, and a decision guide for when to choose each.
- **QML `Qt.labs.platform`** — `FileDialog`, `FolderDialog`, `ColorDialog`, and `MessageDialog` in declarative QML, including property/signal reference.
- **QSystemTrayIcon** — full lifecycle pattern, balloon notifications, activation event handling, dynamic icon animation, and a QML bridge example.


## Table of Contents

1. [Introduction](#introduction)
2. [QFileDialog](#qfiledialog)
3. [QColorDialog](#qcolordialog)
4. [QMessageBox](#qmessagebox)
5. [Native vs. Qt-Rendered Dialogs](#native-vs-qt-rendered-dialogs)
6. [QML: Lab.platform FileDialog](#qml-labplatform-filedialog)
7. [System Tray: QSystemTrayIcon](#system-tray-qsystemtrayicon)
8. [Summary](#summary)

---

## Introduction

Qt provides a rich set of dialog classes that bridge the gap between portable C++ GUI code and the native look-and-feel of each operating system. On Windows, macOS, and Linux (with certain desktop environments), Qt can delegate dialogs to the platform's own dialog infrastructure — giving users a familiar experience — while still offering a consistent, Qt-rendered fallback wherever native dialogs are unavailable or undesirable.

This document covers the three most important standard dialogs (`QFileDialog`, `QColorDialog`, `QMessageBox`), explains how to switch between native and Qt-rendered modes, shows the equivalent QML API through `Qt.labs.platform`, and finishes with `QSystemTrayIcon` for taskbar/tray integration.

---

## QFileDialog

`QFileDialog` lets users select files or directories for opening or saving. It lives in `<QFileDialog>`.

### Convenience Static Methods (native by default)

```cpp
#include <QApplication>
#include <QFileDialog>
#include <QDebug>

// --- Open a single file ---
QString filePath = QFileDialog::getOpenFileName(
    nullptr,                          // parent widget
    "Open Document",                  // caption
    QDir::homePath(),                 // starting directory
    "Text Files (*.txt);;All Files (*)"  // filter string
);

if (!filePath.isEmpty())
    qDebug() << "Selected:" << filePath;

// --- Open multiple files ---
QStringList files = QFileDialog::getOpenFileNames(
    nullptr,
    "Select Images",
    QDir::homePath(),
    "Images (*.png *.jpg *.bmp)"
);

for (const QString &f : files)
    qDebug() << f;

// --- Save dialog ---
QString savePath = QFileDialog::getSaveFileName(
    nullptr,
    "Save As",
    QDir::homePath() + "/untitled.txt",
    "Text Files (*.txt)"
);

// --- Select a directory ---
QString dir = QFileDialog::getExistingDirectory(
    nullptr,
    "Choose Folder",
    QDir::homePath(),
    QFileDialog::ShowDirsOnly | QFileDialog::DontResolveSymlinks
);
```

### Instantiating QFileDialog for Advanced Control

```cpp
#include <QFileDialog>
#include <QCheckBox>

QFileDialog dialog(this, "Open Config File");
dialog.setFileMode(QFileDialog::ExistingFile);
dialog.setNameFilter("Config files (*.ini *.cfg);;All (*)");
dialog.setViewMode(QFileDialog::Detail);
dialog.setDirectory(QStandardPaths::writableLocation(
    QStandardPaths::ConfigLocation));

// Force Qt-rendered dialog (disables native)
dialog.setOption(QFileDialog::DontUseNativeDialog, true);

// Add a custom widget to the dialog layout
QCheckBox *readOnly = new QCheckBox("Open as read-only", &dialog);
dialog.layout()->addWidget(readOnly);

if (dialog.exec() == QDialog::Accepted) {
    QStringList chosen = dialog.selectedFiles();
    bool ro = readOnly->isChecked();
    qDebug() << "File:" << chosen.first() << "ReadOnly:" << ro;
}
```

### File Dialog Layout (ASCII)

```
+----------------------------------------------------------+
|  Open Document                               [ X ]       |
+----------------------------------------------------------+
|  [ Back ] [ Forward ] [ Up ]   [  Path Bar...         ] |
+------------------+---------------------------------------+
|  > Documents     |  Name           Size    Modified      |
|  > Downloads     |  +-----------+  4 KB    2024-01-10    |
|  > Desktop       |  | report.txt|  12 KB   2024-01-09    |
|  > Pictures      |  +-----------+                        |
|                  |  notes.txt    2 KB    2024-01-08      |
|                  |  todo.txt     1 KB    2024-01-07      |
+------------------+---------------------------------------+
|  File name:  [ report.txt                             ]  |
|  File type:  [ Text Files (*.txt)              v     ]   |
+----------------------------------------------------------+
|              [  Cancel  ]          [  Open  ]            |
+----------------------------------------------------------+
```

---

## QColorDialog

`QColorDialog` provides a dialog for selecting a color. It lives in `<QColorDialog>`.

### Static Convenience

```cpp
#include <QColorDialog>
#include <QColor>

// Show modal dialog, returns chosen color (invalid if cancelled)
QColor color = QColorDialog::getColor(
    Qt::blue,                 // initial color
    this,                     // parent
    "Pick Background Color",  // title
    QColorDialog::ShowAlphaChannel  // options
);

if (color.isValid()) {
    qDebug() << "RGBA:"
             << color.red() << color.green()
             << color.blue() << color.alpha();
    // Apply to widget, painter, etc.
    QPalette pal = someWidget->palette();
    pal.setColor(QPalette::Window, color);
    someWidget->setPalette(pal);
    someWidget->setAutoFillBackground(true);
}
```

### Instantiated for Non-Modal Use

```cpp
#include <QColorDialog>

// Non-modal: live color preview
QColorDialog *picker = new QColorDialog(Qt::red, this);
picker->setOption(QColorDialog::NoButtons);      // hide OK/Cancel
picker->setOption(QColorDialog::ShowAlphaChannel);

connect(picker, &QColorDialog::currentColorChanged,
        this, [this](const QColor &c) {
    // Called in real-time as user moves the color wheel
    previewWidget->setBackgroundColor(c);
});

picker->show();   // non-modal
```

### Color Dialog Layout (ASCII)

```
+----------------------------------------------+
|  Pick Background Color              [ X ]    |
+----------------------------------------------+
|  Basic colors:                               |
|  [R][O][Y][G][B][I][V][W]                    |
|  [...more swatches...]                        |
|                                              |
|  Custom colors:                              |
|  [ ][ ][ ][ ][ ][ ][ ][ ]  [Add to Custom]  |
+----------------------------------------------+
|  [  Color gradient / wheel picker  ]         |
|                           [Hue slider  ]     |
|                           [Alpha slider]     |
+----------------------------------------------+
|  Hue: [280]  Sat: [200]  Val: [220]          |
|  R:   [100]  G:   [ 50]  B:   [180]  A:[255] |
|  HTML: #6432B4                               |
+----------------------------------------------+
|              [ Cancel ]    [  OK  ]          |
+----------------------------------------------+
```

---

## QMessageBox

`QMessageBox` displays informational, warning, question, or critical messages to the user.

### Static Convenience Functions

```cpp
#include <QMessageBox>

// --- Information ---
QMessageBox::information(this, "Done", "File saved successfully.");

// --- Warning ---
QMessageBox::warning(this, "Disk Space",
    "Less than 500 MB remaining.");

// --- Critical error ---
QMessageBox::critical(this, "Error",
    "Could not open the database.");

// --- Question with custom buttons ---
int result = QMessageBox::question(
    this,
    "Unsaved Changes",
    "Save changes before closing?",
    QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
    QMessageBox::Save  // default button
);

switch (result) {
    case QMessageBox::Save:    saveDocument(); break;
    case QMessageBox::Discard: break;
    case QMessageBox::Cancel:  return;  // abort close
}
```

### Instantiated for Fine-Grained Control

```cpp
#include <QMessageBox>
#include <QPushButton>

QMessageBox msgBox(this);
msgBox.setWindowTitle("Confirm Delete");
msgBox.setText("Delete selected items?");
msgBox.setInformativeText("This action cannot be undone.");
msgBox.setDetailedText("Items:\n  - report.txt\n  - notes.txt");
msgBox.setIcon(QMessageBox::Warning);

QPushButton *deleteBtn =
    msgBox.addButton("Delete", QMessageBox::DestructiveRole);
QPushButton *cancelBtn =
    msgBox.addButton(QMessageBox::Cancel);

msgBox.setDefaultButton(cancelBtn);
msgBox.setEscapeButton(cancelBtn);

msgBox.exec();

if (msgBox.clickedButton() == deleteBtn) {
    performDeletion();
}
```

### MessageBox Layout (ASCII)

```
+--------------------------------------------------+
|  Confirm Delete                       [ X ]      |
+--------------------------------------------------+
|                                                  |
|   /!\   Delete selected items?                   |
|                                                  |
|        This action cannot be undone.             |
|                                                  |
|        [ v Show Details... ]                     |
|                                                  |
+--------------------------------------------------+
|           [ Cancel ]       [ Delete ]            |
+--------------------------------------------------+
```

---

## Native vs. Qt-Rendered Dialogs

### How Qt Decides

Qt selects a native dialog when:
- The platform plugin supports it (e.g., `xcb` on Linux with portal support, `windows`, `cocoa`).
- The `DontUseNativeDialog` option is **not** set.
- No unsupported customization (e.g., custom embedded widgets) forces the Qt fallback.

```
  Qt Application
       |
       v
  QFileDialog::getOpenFileName()
       |
       +-- [Native available?] --> YES --> Platform Plugin (Win32 / Cocoa / Portal)
       |                                        |
       +-- NO --------------------------------->+
                                                |
                                        System File Picker UI
                                        (looks like OS native)
```

### Controlling Native Mode

```cpp
// --- Per-dialog option ---
QFileDialog dlg(this, "Choose File");
dlg.setOption(QFileDialog::DontUseNativeDialog, true);  // force Qt-rendered
dlg.exec();

// --- Application-wide via attribute ---
// Must be set before QApplication is constructed, or before first dialog use:
QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
// OR: set environment variable before launching:
//   QT_USE_NATIVE_DIALOGS=0 ./myapp

// --- Detecting at runtime ---
if (dlg.testOption(QFileDialog::DontUseNativeDialog))
    qDebug() << "Qt-rendered mode active";
```

### Feature Matrix (ASCII)

```
Feature                    | Native  | Qt-Rendered
---------------------------+---------+------------
OS look & feel             |  YES    |  NO
Custom embedded widgets    |  NO     |  YES
Thumbnail previews (macOS) |  YES    |  depends
Network/virtual filesystems|  YES    |  YES
Fine layout control        |  NO     |  YES
Consistent cross-platform  |  NO     |  YES
```

### Practical Rule of Thumb

Use **native** (the default) when:
- You want the OS look and do not need to embed extra widgets.
- You target a single platform or do not care about visual consistency.

Use **Qt-rendered** when:
- You need to add extra controls inside the dialog.
- You require identical appearance across all platforms.
- You embed the dialog in a custom widget hierarchy.

---

## QML: Lab.platform FileDialog

The `Qt.labs.platform` module exposes thin wrappers around native platform APIs directly in QML. It is experimental but widely used and included in Qt 5.8+.

### QML Import and Basic File Dialog

```qml
// main.qml
import QtQuick 2.15
import QtQuick.Controls 2.15
import Qt.labs.platform 1.1  // experimental but stable enough for production

ApplicationWindow {
    id: root
    width: 600; height: 400
    visible: true
    title: "Native Dialog Demo"

    // ----- File dialog -----
    FileDialog {
        id: openDialog
        title: "Open Image"
        folder: StandardPaths.standardLocations(
                    StandardPaths.PicturesLocation)[0]
        nameFilters: ["Images (*.png *.jpg *.bmp)", "All files (*)"]
        fileMode: FileDialog.OpenFiles  // multi-selection

        onAccepted: {
            for (var i = 0; i < files.length; i++)
                console.log("Selected:", files[i])
        }
        onRejected: console.log("Cancelled")
    }

    // ----- Folder dialog -----
    FolderDialog {
        id: folderDialog
        title: "Choose Output Folder"
        folder: StandardPaths.standardLocations(
                    StandardPaths.DocumentsLocation)[0]
        onAccepted: console.log("Folder:", folder)
    }

    Column {
        anchors.centerIn: parent
        spacing: 12

        Button {
            text: "Open File(s)..."
            onClicked: openDialog.open()
        }
        Button {
            text: "Choose Folder..."
            onClicked: folderDialog.open()
        }
        Button {
            text: "Pick Color..."
            onClicked: colorDialog.open()
        }
        Button {
            text: "Message Box..."
            onClicked: msgDialog.open()
        }
    }

    // ----- Color dialog -----
    ColorDialog {
        id: colorDialog
        title: "Select Accent Color"
        color: "steelblue"
        onAccepted: root.color = color
    }

    // ----- Message dialog -----
    MessageDialog {
        id: msgDialog
        title: "Quit?"
        text: "Do you really want to quit?"
        buttons: MessageDialog.Yes | MessageDialog.No
        onYesClicked: Qt.quit()
    }
}
```

### QML Dialog Hierarchy (ASCII)

```
Qt.labs.platform module
     |
     +-- FileDialog       (wraps native open/save file pickers)
     |      FileMode: OpenFile | OpenFiles | SaveFile
     |
     +-- FolderDialog     (wraps native directory picker)
     |
     +-- ColorDialog      (wraps native color picker)
     |
     +-- FontDialog       (wraps native font picker)
     |
     +-- MessageDialog    (wraps native alert/confirm dialogs)
            Buttons: Ok | Cancel | Yes | No | Save | Discard | ...
```

### Key Properties Reference

```
FileDialog properties:
  .title          : string   - Dialog window title
  .folder         : url      - Starting directory
  .currentFolder  : url      - Current directory during browsing
  .file           : url      - Single selected file (OpenFile mode)
  .files          : list<url>- Selected files (OpenFiles mode)
  .nameFilters    : list<str>- Filter strings e.g. "Images (*.png)"
  .fileMode       : enum     - OpenFile | OpenFiles | SaveFile
  .acceptLabel    : string   - OK button label override
  .rejectLabel    : string   - Cancel button label override

Signals:
  .accepted()     - User confirmed selection
  .rejected()     - User cancelled
```

---

## System Tray: QSystemTrayIcon

`QSystemTrayIcon` lets your application place an icon in the OS taskbar notification area (Windows), menu bar (macOS), or system tray (Linux). It lives in `<QSystemTrayIcon>`.

### System Tray Area (ASCII)

```
Windows Taskbar:
+----------------------------------------------------------+
|  [Start]  [AppA] [AppB] [AppC]     ...   [^][Tray icon] |
+----------------------------------------------------------+
                                               ^
                                               Your app icon lives here

macOS Menu Bar:
+----------------------------------------------------------+
| [Apple] [App] [File] [Edit] ...    [Icon][Icon][Vol][Bat]|
+----------------------------------------------------------+
                                              ^
                                              Your app icon lives here
```

### Minimal Setup

```cpp
#include <QApplication>
#include <QSystemTrayIcon>
#include <QMenu>
#include <QAction>
#include <QIcon>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setQuitOnLastWindowClosed(false);  // keep running after window closes

    if (!QSystemTrayIcon::isSystemTrayAvailable()) {
        qWarning("No system tray available on this platform.");
        return 1;
    }

    // Build context menu
    QMenu *trayMenu = new QMenu();

    QAction *showAction = trayMenu->addAction("Show Window");
    QAction *aboutAction = trayMenu->addAction("About");
    trayMenu->addSeparator();
    QAction *quitAction = trayMenu->addAction("Quit");

    // Create tray icon
    QSystemTrayIcon trayIcon;
    trayIcon.setIcon(QIcon(":/icons/app.png"));
    trayIcon.setToolTip("My Application");
    trayIcon.setContextMenu(trayMenu);
    trayIcon.show();

    // Respond to menu actions
    QObject::connect(showAction, &QAction::triggered, [&]() {
        // Show/raise main window
    });

    QObject::connect(quitAction, &QAction::triggered, &app, &QCoreApplication::quit);

    return app.exec();
}
```

### Balloon / Notification Messages

```cpp
// Show a system notification balloon (Windows/Linux)
// macOS uses the Notification Center automatically
trayIcon.showMessage(
    "Download Complete",                    // title
    "report.pdf has been saved.",           // message body
    QSystemTrayIcon::Information,           // icon type: NoIcon | Information | Warning | Critical
    4000                                    // duration in milliseconds
);

// Respond to the balloon being clicked
QObject::connect(&trayIcon, &QSystemTrayIcon::messageClicked, []() {
    qDebug() << "User clicked the notification balloon";
});
```

### Handling Activation Events

```cpp
QObject::connect(
    &trayIcon, &QSystemTrayIcon::activated,
    [&](QSystemTrayIcon::ActivationReason reason) {
        switch (reason) {
            case QSystemTrayIcon::Trigger:         // single left click
                mainWindow.setVisible(!mainWindow.isVisible());
                break;
            case QSystemTrayIcon::DoubleClick:     // double click
                mainWindow.show();
                mainWindow.raise();
                mainWindow.activateWindow();
                break;
            case QSystemTrayIcon::MiddleClick:     // middle click
                trayIcon.showMessage("Status", "Everything is running fine.");
                break;
            case QSystemTrayIcon::Context:         // right click (context menu shown)
                break;
            default:
                break;
        }
    }
);
```

### Dynamic Icon and Tooltip Updates

```cpp
// Animate the tray icon (e.g., for progress or alerts)
QTimer *animTimer = new QTimer();
int frame = 0;
QObject::connect(animTimer, &QTimer::timeout, [&]() {
    trayIcon.setIcon(QIcon(
        QString(":/icons/frame_%1.png").arg(frame % 4)
    ));
    ++frame;
});
animTimer->start(200);  // update every 200ms

// Update tooltip dynamically
trayIcon.setToolTip(QString("My App — CPU: %1%").arg(cpuUsage));
```

### Full Tray Application Pattern (ASCII)

```
Application Lifecycle with System Tray:

  [App starts]
       |
       v
  Create QSystemTrayIcon
  Create QMenu with actions
  app.setQuitOnLastWindowClosed(false)
       |
       v
  User closes main window
       |
       +---> Window hides / minimizes to tray
       |
       v
  App still running (event loop active)
       |
       +---> Tray icon left-click  --> toggle window visibility
       |
       +---> Tray icon right-click --> context menu
       |         |
       |         +-- "Show"   --> mainWindow.show()
       |         +-- "About"  --> QMessageBox::about(...)
       |         +-- "Quit"   --> app.quit()
       |
       +---> showMessage() called  --> balloon notification
                 |
                 +-- messageClicked() signal --> user action
```

### Tray + QML Integration

```cpp
// In C++ main.cpp: expose QSystemTrayIcon to QML
#include <QQmlContext>
#include <QSystemTrayIcon>
#include <QMenu>

QSystemTrayIcon tray;
tray.setIcon(QIcon(":/icons/app.png"));
tray.setToolTip("QML App");

QMenu *menu = new QMenu();
menu->addAction("Quit", &app, &QCoreApplication::quit);
tray.setContextMenu(menu);
tray.show();

QQmlApplicationEngine engine;
engine.rootContext()->setContextProperty("trayIcon", &tray);
engine.load(QUrl("qrc:/main.qml"));
```

```qml
// In QML, call C++-exposed tray methods
Button {
    text: "Notify"
    onClicked: trayIcon.showMessage(
        "Hello", "Notification from QML",
        SystemTrayIcon.Information, 3000
    )
}
```

---

## Summary

Qt's native dialog and system integration facilities enable you to build applications that feel at home on every platform while remaining a single, portable codebase.

**QFileDialog** is the workhorse for file and directory selection. Its static convenience functions (`getOpenFileName`, `getSaveFileName`, etc.) delegate to native OS pickers by default, while the instantiated form allows embedding custom widgets and full layout control when the `DontUseNativeDialog` option is set.

**QColorDialog** provides color selection with HSV/RGB sliders and alpha channel support. Like `QFileDialog`, it offers both a static `getColor()` shortcut and an instantiated, non-modal variant useful for real-time preview.

**QMessageBox** is the go-to for user notifications, confirmations, and error reporting. Standardized static shortcuts handle the common cases, while direct instantiation allows custom buttons, roles (`DestructiveRole`, `ActionRole`), and detailed expandable text.

The **native vs. Qt-rendered** decision is controlled per-dialog via `DontUseNativeDialog` or application-wide via `Qt::AA_DontUseNativeDialogs`. Native dialogs integrate seamlessly with the OS (sandbox file access, OS theming, IME) while Qt-rendered dialogs allow full customization and cross-platform consistency.

In **QML**, `Qt.labs.platform` exposes `FileDialog`, `FolderDialog`, `ColorDialog`, `FontDialog`, and `MessageDialog` as declarative objects that wrap the same native OS APIs, making it trivial to build modern fluid UIs that still leverage system dialogs.

**QSystemTrayIcon** rounds out system integration by placing a persistent application icon in the OS notification area or menu bar. It supports context menus, tooltip updates, dynamic icon animation, balloon/notification messages, and rich activation event handling — enabling a professional "background service" UX pattern where the main window can be hidden while the application continues to run.

Together these APIs cover the most important touch-points between a Qt application and the host operating system's user interface conventions.

---

*Document generated for Qt 5.15 / Qt 6.x — C++17 — April 2026*