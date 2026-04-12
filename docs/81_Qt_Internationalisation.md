# 81. Qt Internationalisation (tr(), lupdate, lrelease)

**Marking strings** — `tr()` inside `QObject` subclasses, `QCoreApplication::translate()` for plain classes, `QT_TR_NOOP` / `QT_TRANSLATE_NOOP` for static storage arrays, and `qsTr()` for QML. Translator hint comments (`//: …`) are shown throughout.

**Context & disambiguation** — how Qt groups strings by class name as context, and how the second argument to `tr()` resolves ambiguity when the same English word needs different translations within one class.

**Plural forms** — `%n` placeholder with `tr("%n file(s)", "", count)`, the generated `.ts` numerusform structure, and a table showing how plural rule complexity varies from Japanese (1 form) to Arabic (6 forms).

**Tool chain** — `lupdate` command-line options, the full `.ts` XML anatomy (finished / unfinished / obsolete states), Qt Linguist layout in ASCII, `lrelease` usage and output statistics, and embedding `.qm` files via `.qrc`.

**Runtime loading** — `QTranslator` with a locale fallback chain (`de_AT → de_DE → de`), command-line language selection, and the `QEvent::LanguageChange` / `retranslateUi()` pattern for dynamic switching without a restart.

**Best practices** — `%1` placeholders instead of string concatenation (word order), `QLocale` for numbers/dates/currencies, RTL layout mirroring, and the Qt pseudo-locale trick for finding untranslated strings in testing.


> Wrapping strings with `tr()` and `qsTr()`, extracting with `lupdate`, translating in Qt Linguist,
> loading `.qm` files at runtime, and plural forms.

---

## Table of Contents

1. [Overview](#1-overview)
2. [The i18n Pipeline](#2-the-i18n-pipeline)
3. [Wrapping Strings with tr()](#3-wrapping-strings-with-tr)
4. [Context and Disambiguation](#4-context-and-disambiguation)
5. [Plural Forms](#5-plural-forms)
6. [Extracting Strings with lupdate](#6-extracting-strings-with-lupdate)
7. [Qt Linguist – Translating .ts Files](#7-qt-linguist--translating-ts-files)
8. [Compiling Translations with lrelease](#8-compiling-translations-with-lrelease)
9. [Loading .qm Files at Runtime](#9-loading-qm-files-at-runtime)
10. [Dynamic Language Switching](#10-dynamic-language-switching)
11. [QML and qsTr()](#11-qml-and-qstr)
12. [Project Setup (.pro / CMake)](#12-project-setup-pro--cmake)
13. [Best Practices and Common Pitfalls](#13-best-practices-and-common-pitfalls)
14. [Summary](#14-summary)

---

## 1. Overview

**Internationalisation** (i18n) is the process of designing software so it can be adapted to
different languages and regions without engineering changes. **Localisation** (l10n) is the
adaptation itself — providing translated strings, locale-specific number formats, date formats,
currency symbols, and right-to-left (RTL) layout where required.

Qt provides a complete, mature i18n framework:

```
  Source code           Translation tools          Runtime
  ┌──────────────┐      ┌────────────┐             ┌───────────────────┐
  │  C++  / QML  │─────▶│  lupdate   │────────────▶│  Qt Linguist      │
  │  tr("Hello") │      │ (extract)  │  .ts file   │  (human translate)│
  └──────────────┘      └────────────┘             └────────┬──────────┘
                                                            │  .ts file
                                                     ┌──────▼──────────┐
                                                     │   lrelease      │
                                                     │  (compile)      │
                                                     └──────┬──────────┘
                                                            │  .qm file
                                                     ┌──────▼──────────┐
                                                     │  QTranslator    │
                                                     │  (load at run.) │
                                                     └─────────────────┘
```

Key components:

| Component          | Role                                                        |
|--------------------|-------------------------------------------------------------|
| `tr()`             | Marks a string as translatable in C++                       |
| `qsTr()`           | Marks a string as translatable in QML                       |
| `lupdate`          | Scans source files and creates/updates `.ts` XML files      |
| Qt Linguist        | GUI tool for human translators to fill in translations      |
| `lrelease`         | Compiles `.ts` → binary `.qm` files                         |
| `QTranslator`      | Loads `.qm` files and installs them in the application      |
| `QLocale`          | Provides locale-sensitive number, date, and currency format |

---

## 2. The i18n Pipeline

```
  Developer writes code            Translator works
  ─────────────────────            ────────────────
  tr("Open File")           ──▶   "Datei öffnen"  (de)
  tr("Save")                ──▶   "Speichern"     (de)
  tr("Exit")                ──▶   "Beenden"       (de)

  ┌─────────────────────────────────────────────────────────────┐
  │  STEP 1  Developer wraps all user-visible strings in tr()   │
  │  STEP 2  Run lupdate  →  generates myapp_de.ts              │
  │  STEP 3  Translator opens .ts in Qt Linguist, fills in      │
  │          German translations, marks them "Finished"         │
  │  STEP 4  Run lrelease →  generates myapp_de.qm              │
  │  STEP 5  App loads myapp_de.qm via QTranslator at startup   │
  │  STEP 6  All tr() calls now return German strings           │
  └─────────────────────────────────────────────────────────────┘
```

---

## 3. Wrapping Strings with tr()

### 3.1 Basic Usage

Every user-visible string in a `QObject`-derived class should be wrapped with `tr()`:

```cpp
// main_window.cpp
#include <QMainWindow>
#include <QMenuBar>
#include <QMenu>
#include <QAction>
#include <QLabel>
#include <QStatusBar>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    setWindowTitle(tr("My Application"));          // translatable

    // Menu bar
    QMenu *fileMenu = menuBar()->addMenu(tr("&File"));
    fileMenu->addAction(tr("&Open..."));
    fileMenu->addAction(tr("&Save"));
    fileMenu->addSeparator();
    fileMenu->addAction(tr("E&xit"));

    QMenu *helpMenu = menuBar()->addMenu(tr("&Help"));
    helpMenu->addAction(tr("&About"));

    // Status bar
    statusBar()->showMessage(tr("Ready"));
}
```

### 3.2 tr() Mechanics

`tr()` is a static method inherited from `QObject`. Its full signature is:

```cpp
static QString QObject::tr(const char *sourceText,
                            const char *disambiguation = nullptr,
                            int         n              = -1);
```

- **sourceText** — the literal string to translate (must be a string literal, not a variable)
- **disambiguation** — optional hint for the translator when the same word is used differently
- **n** — for plural forms (see Section 5)

```cpp
// ✅ Correct — literal string, always extractable by lupdate
setWindowTitle(tr("Settings"));

// ❌ Wrong — runtime variable cannot be extracted
const char *title = "Settings";
setWindowTitle(tr(title));   // lupdate cannot see this
```

### 3.3 tr() Outside a QObject

When you need to translate strings in a non-QObject class, use `QCoreApplication::translate()`:

```cpp
#include <QCoreApplication>

struct FileFilter {
    static QString allFilesFilter() {
        // Second argument is the context (usually the class name)
        return QCoreApplication::translate("FileFilter", "All Files (*.*)");
    }

    static QString imageFilter() {
        return QCoreApplication::translate("FileFilter", "Images (*.png *.jpg *.bmp)");
    }
};
```

### 3.4 Marking Strings Without Translating — QT_TR_NOOP

Sometimes you need to store translatable strings in static arrays or constexpr variables.
Use `QT_TR_NOOP` to mark them so `lupdate` can extract them, then call `tr()` when you need
the translated value:

```cpp
#include <QObject>
#include <QString>
#include <QStringList>

class ColorNames : public QObject
{
    Q_OBJECT
public:
    // QT_TR_NOOP marks strings for lupdate but returns the literal unchanged
    static const char * const names[];

    QStringList translatedNames() const
    {
        QStringList result;
        for (int i = 0; names[i] != nullptr; ++i)
            result << tr(names[i]);   // actual translation happens here
        return result;
    }
};

// In .cpp — lupdate will find all three strings
const char * const ColorNames::names[] = {
    QT_TR_NOOP("Red"),
    QT_TR_NOOP("Green"),
    QT_TR_NOOP("Blue"),
    nullptr
};
```

For use in free functions or global scope, the macro `QT_TRANSLATE_NOOP` takes an explicit context:

```cpp
// Global lookup table — context must match the class that will call tr()
static const char * const statusMessages[] = {
    QT_TRANSLATE_NOOP("NetworkManager", "Connecting…"),
    QT_TRANSLATE_NOOP("NetworkManager", "Connected"),
    QT_TRANSLATE_NOOP("NetworkManager", "Disconnected"),
    QT_TRANSLATE_NOOP("NetworkManager", "Error")
};
```

---

## 4. Context and Disambiguation

### 4.1 Translation Context

Qt groups translated strings by **context** — typically the class name. This means the same
English word can have different translations in different classes:

```
  Context: MainWindow         Context: SettingsDialog
  ─────────────────────────   ─────────────────────────
  tr("Cancel")                tr("Cancel")
       │                            │
       ▼  (German)                  ▼  (German)
  "Abbrechen"                 "Abbrechen"     ← same here, but could differ
```

```cpp
// Two classes, same source text, potentially different translations
class PrintDialog : public QDialog {
    Q_OBJECT
    void setup() {
        // Context = "PrintDialog"
        QPushButton *ok = new QPushButton(tr("Print"));
    }
};

class ExportDialog : public QDialog {
    Q_OBJECT
    void setup() {
        // Context = "ExportDialog" — translator can give a different word
        QPushButton *ok = new QPushButton(tr("Print"));
    }
};
```

### 4.2 Disambiguation Comments

When two identical source strings in the **same class** need different translations, add a
disambiguation string (the second argument to `tr()`). The comment is visible to the translator
in Qt Linguist:

```cpp
class ShapeEditor : public QWidget
{
    Q_OBJECT
public:
    void buildToolbar()
    {
        // Both say "Zoom" but refer to different axes.
        // The disambiguation appears in Linguist as a translator comment.
        m_zoomXBtn->setText(tr("Zoom", "Horizontal zoom button"));
        m_zoomYBtn->setText(tr("Zoom", "Vertical zoom button"));

        // "Back" for navigation vs "Back" as in back-face of a 3D shape
        m_navBack->setToolTip(tr("Back", "Navigate to previous page"));
        m_faceBack->setToolTip(tr("Back", "Select back face of mesh"));
    }
};
```

### 4.3 Translator Comments with QTRANSLATE_NOOP / QT_TR_NOOP_UTF8

Use `/*: … */` comment immediately before `tr()` in source to embed translator notes:

```cpp
void NetworkStatus::updateLabel(int code)
{
    QString msg;
    switch (code) {
    case 200:
        //: HTTP status displayed in the status bar. Keep it short.
        msg = tr("OK");
        break;
    case 404:
        //: HTTP error; the resource was not found on the server.
        msg = tr("Not Found");
        break;
    case 500:
        //: Server-side error; the translator should convey urgency.
        msg = tr("Internal Server Error");
        break;
    }
    m_label->setText(msg);
}
```

The `//: comment` (or `/*: comment */`) syntax is recognised by `lupdate` and stored in the
`.ts` file as `<translatorcomment>`.

---

## 5. Plural Forms

Natural language plural rules differ wildly between languages. English has two forms
(1 item / N items). Russian has four. Arabic has six.

### 5.1 Basic Plural with %n

```cpp
// n == 1  →  "1 file found"
// n == 5  →  "5 files found"
int count = getFileCount();
QString msg = tr("%n file(s) found", "", count);
label->setText(msg);
```

The `.ts` file stores two entries for English:

```xml
<translation type="unfinished">
    <numerusform>%n file found</numerusform>      <!-- singular -->
    <numerusform>%n files found</numerusform>     <!-- plural   -->
</translation>
```

A German translator would fill in:

```xml
<translation>
    <numerusform>%n Datei gefunden</numerusform>    <!-- 1 Datei  -->
    <numerusform>%n Dateien gefunden</numerusform>  <!-- N Dateien -->
</translation>
```

### 5.2 Extended Plural Example

```cpp
#include <QCoreApplication>
#include <QLabel>
#include <QString>

class TaskPanel : public QWidget
{
    Q_OBJECT
public:
    void setTaskCount(int total, int done)
    {
        // Plural for remaining tasks
        int remaining = total - done;

        QString taskStr   = tr("%n task remaining", "", remaining);
        QString doneStr   = tr("%n task completed", "", done);

        //: Summary shown at bottom of the task panel.
        //: %1 = remaining count phrase, %2 = completed count phrase.
        QString summary = tr("%1 — %2")
                          .arg(taskStr)
                          .arg(doneStr);

        m_summaryLabel->setText(summary);
    }

private:
    QLabel *m_summaryLabel{nullptr};
};
```

### 5.3 Plural Forms by Language

```
  Language       Forms  Example rule
  ─────────────────────────────────────────────────────────
  English        2      n==1 → singular; else plural
  German         2      n==1 → singular; else plural
  French         2      n==0 or 1 → singular; else plural
  Russian        4      ends-in-1 (not 11); ends-in-2..4
                        (not 12..14); else; 11..14
  Arabic         6      n==0; n==1; n==2; 3..10; 11..99; else
  Japanese       1      (no plural distinction)
  Polish         4      n==1; n%10 in {2,3,4} not {12,13,14};
                        n%10 in {0,1,5..9}; else
  ─────────────────────────────────────────────────────────

  Qt Linguist shows the correct number of numerusform
  fields automatically based on the target locale.
```

---

## 6. Extracting Strings with lupdate

`lupdate` scans C++, QML, and UI files and writes/updates `.ts` (Translation Source) XML files.

### 6.1 Command Syntax

```bash
# From a .pro project file
lupdate myapp.pro -ts translations/myapp_de.ts translations/myapp_fr.ts

# Scan specific source directories
lupdate src/ -ts translations/myapp_de.ts

# Scan and create if missing, update if present
lupdate -recursive src/ -ts translations/myapp_de.ts translations/myapp_ja.ts

# Verbose output
lupdate -verbose myapp.pro -ts translations/myapp_de.ts

# Mark obsolete strings (don't remove, just tag them)
lupdate -no-obsolete myapp.pro -ts translations/myapp_de.ts
```

### 6.2 .ts File Structure

A `.ts` file is plain XML. Understanding its structure helps when scripting translation workflows:

```xml
<?xml version="1.0" encoding="utf-8"?>
<!DOCTYPE TS>
<TS version="2.1" language="de_DE">

  <!-- One <context> block per class/context name -->
  <context>
    <name>MainWindow</name>

    <message>
      <location filename="../src/mainwindow.cpp" line="24"/>
      <source>My Application</source>
      <translation>Meine Anwendung</translation>
    </message>

    <message>
      <location filename="../src/mainwindow.cpp" line="27"/>
      <source>&amp;File</source>
      <translation>&amp;Datei</translation>
    </message>

    <!-- Plural form entry -->
    <message numerus="yes">
      <location filename="../src/mainwindow.cpp" line="55"/>
      <source>%n file(s) found</source>
      <translation>
        <numerusform>%n Datei gefunden</numerusform>
        <numerusform>%n Dateien gefunden</numerusform>
      </translation>
    </message>

    <!-- Untranslated entry -->
    <message>
      <location filename="../src/mainwindow.cpp" line="60"/>
      <source>Export…</source>
      <translation type="unfinished"></translation>
    </message>

    <!-- Obsolete entry (source string no longer exists) -->
    <message>
      <source>Old Menu Item</source>
      <translation type="obsolete">Alter Menüeintrag</translation>
    </message>

  </context>

</TS>
```

### 6.3 lupdate States

```
  String state in .ts file
  ─────────────────────────────────────────────────────────────────
  (no type attribute)      → "Finished"  — translation accepted
  type="unfinished"        → Not yet translated or needs review
  type="obsolete"          → Source string no longer in code
  type="vanished"          → Was obsolete, may be pruned by -no-obsolete
  ─────────────────────────────────────────────────────────────────

  Workflow:
  ┌──────────────────────────────────────────────────────────────┐
  │  lupdate runs → new strings appear as "unfinished"           │
  │  Translator opens Linguist, fills in text, marks "Finished"  │
  │  lrelease only compiles "Finished" strings into the .qm      │
  │  Unfinished strings → fall back to source language           │
  └──────────────────────────────────────────────────────────────┘
```

---

## 7. Qt Linguist – Translating .ts Files

Qt Linguist is a desktop GUI application bundled with Qt tools. It provides a structured
environment for translators who may not be programmers.

### 7.1 Linguist Layout (ASCII)

```
  ┌─────────────────────────────────────────────────────────────────────┐
  │  Qt Linguist  —  myapp_de.ts                                        │
  ├──────────────────────┬──────────────────────────────────────────────┤
  │  Context List        │  Source Text                                 │
  │  ──────────────────  │  ─────────────────────────────────────────── │
  │  MainWindow     [8]  │  My Application                              │
  │  SettingsDlg    [3]  │                                              │
  │  NetworkMgr     [5]  │  Translation (German)                        │
  │                      │  ┌────────────────────────────────────────┐  │
  │                      │  │ Meine Anwendung                        │  │
  │                      │  └────────────────────────────────────────┘  │
  │                      │                                              │
  │                      │  Translator Comment                          │
  │                      │  (none)                                      │
  ├──────────────────────┼──────────────────────────────────────────────┤
  │  Message List        │  Phrases & Guesses          Warnings         │
  │  ──────────────────  │  ─────────────────          ──────────────── │
  │  + My Application    │  "application" → "Anwendung"   Accel. '&A'   │
  │  + &File             │  "file" → "Datei"            not used        │
  │  ? &Open...          │                                              │
  │  ? &Save             │                                              │
  │  + E&xit             │                                              │
  │  ? %n file(s) found  │                                              │
  └──────────────────────┴──────────────────────────────────────────────┘
  ✔ = Finished    ? = Unfinished    ✗ = Warnings
```

### 7.2 Keyboard Shortcuts in Linguist

| Action                     | Shortcut        |
|----------------------------|-----------------|
| Accept translation & next  | `Ctrl+Return`   |
| Next unfinished            | `Ctrl+L`        |
| Previous unfinished        | `Ctrl+Shift+L`  |
| Copy source to translation | `Ctrl+B`        |
| Mark as done               | `Ctrl+Return`   |
| Open .ts file              | `Ctrl+O`        |
| Save                       | `Ctrl+S`        |
| Release (run lrelease)     | `Ctrl+Shift+R`  |

---

## 8. Compiling Translations with lrelease

`lrelease` reads finished `.ts` files and produces compact binary `.qm` files.

```bash
# Release all translations listed in the .pro file
lrelease myapp.pro

# Release a specific .ts file
lrelease translations/myapp_de.ts -qm translations/myapp_de.qm

# Compress output (default is on)
lrelease -compress translations/myapp_de.ts

# Show statistics
lrelease -verbose translations/myapp_de.ts
```

### 8.1 lrelease Output

```
  $ lrelease -verbose translations/myapp_de.ts

  Updating 'translations/myapp_de.qm'...
      Generated 42 translation(s) (42 finished and 0 unfinished)
      Ignored 3 untranslated source text(s)

  File size:
    .ts  source : 14,820 bytes  (XML, human-readable)
    .qm  binary :  2,104 bytes  (compressed binary, runtime-only)
```

### 8.2 Embedding .qm Files in Resources

Embed `.qm` files in the Qt resource system so they ship inside the executable:

```xml
<!-- translations.qrc -->
<RCC>
  <qresource prefix="/i18n">
    <file>translations/myapp_de.qm</file>
    <file>translations/myapp_fr.qm</file>
    <file>translations/myapp_ja.qm</file>
  </qresource>
</RCC>
```

---

## 9. Loading .qm Files at Runtime

### 9.1 Basic Loading

```cpp
// main.cpp
#include <QApplication>
#include <QTranslator>
#include <QLocale>
#include <QLibraryInfo>
#include <QString>
#include <QDebug>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    // ── 1. Qt's own built-in strings (dialogs, buttons, etc.) ──────────────
    QTranslator qtTranslator;
    const QString qtLang = QLocale::system().name();          // e.g. "de_DE"

    // Qt 6: translations in QLibraryInfo::path(QLibraryInfo::TranslationsPath)
    if (qtTranslator.load("qt_" + qtLang,
                          QLibraryInfo::path(QLibraryInfo::TranslationsPath))) {
        app.installTranslator(&qtTranslator);
    }

    // ── 2. Application translations ────────────────────────────────────────
    QTranslator appTranslator;

    // Try exact locale first (de_DE), then language only (de)
    QString locale = QLocale::system().name();           // "de_DE"
    QString lang   = locale.left(2);                     // "de"

    bool loaded = appTranslator.load(":/i18n/myapp_" + locale) ||
                  appTranslator.load(":/i18n/myapp_" + lang);

    if (loaded) {
        app.installTranslator(&appTranslator);
        qDebug() << "Loaded translation for" << locale;
    } else {
        qDebug() << "No translation found for" << locale << "— using English";
    }

    // ── 3. Show main window ────────────────────────────────────────────────
    MainWindow w;
    w.show();
    return app.exec();
}
```

### 9.2 Language Selection from Command Line

```cpp
// Allow: ./myapp --lang de
#include <QCommandLineParser>
#include <QCommandLineOption>

static QString parseLanguage(const QApplication &app)
{
    QCommandLineParser parser;
    parser.addOption(QCommandLineOption(
        QStringList{"l", "lang"},
        "Set display language (e.g. de, fr, ja)",
        "language"));
    parser.process(app);

    if (parser.isSet("lang"))
        return parser.value("lang");

    return QLocale::system().name();
}

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QString lang = parseLanguage(app);

    QTranslator translator;
    if (translator.load(":/i18n/myapp_" + lang))
        app.installTranslator(&translator);

    MainWindow w;
    w.show();
    return app.exec();
}
```

### 9.3 Providing a Fallback Chain

```cpp
// Try: de_AT → de_DE → de → (English fallback)
bool loadTranslation(QTranslator &translator, const QLocale &locale)
{
    // Qt tries the locale variants automatically when using QLocale overload
    return translator.load(locale, "myapp", "_", ":/i18n");
    //                      ^locale  ^prefix  ^sep  ^dir
    // Qt will try: myapp_de_AT.qm, myapp_de.qm in that order
}
```

---

## 10. Dynamic Language Switching

Switching language at runtime (without restarting) requires reinstalling the translator and
notifying all widgets to retranslate. Qt provides the `QEvent::LanguageChange` event for this.

### 10.1 Application-level Switch

```cpp
// languageswitcher.h
#pragma once
#include <QObject>
#include <QString>
#include <QTranslator>

class LanguageSwitcher : public QObject
{
    Q_OBJECT
public:
    explicit LanguageSwitcher(QObject *parent = nullptr);
    void switchLanguage(const QString &lang);

signals:
    void languageChanged();

private:
    QTranslator m_translator;
    QString     m_currentLang;
};
```

```cpp
// languageswitcher.cpp
#include "languageswitcher.h"
#include <QApplication>
#include <QDebug>

LanguageSwitcher::LanguageSwitcher(QObject *parent)
    : QObject(parent) {}

void LanguageSwitcher::switchLanguage(const QString &lang)
{
    if (lang == m_currentLang)
        return;

    // Remove old translator
    if (!m_currentLang.isEmpty())
        qApp->removeTranslator(&m_translator);

    if (lang == "en") {
        // English is the source language — no translator needed
        m_currentLang = lang;
        emit languageChanged();
        return;
    }

    if (m_translator.load(":/i18n/myapp_" + lang)) {
        qApp->installTranslator(&m_translator);
        m_currentLang = lang;
        qDebug() << "Switched to" << lang;
        emit languageChanged();
    } else {
        qWarning() << "Translation not found for" << lang;
    }
}
```

### 10.2 Widget Handling LanguageChange

Every widget that displays translatable strings should override `changeEvent()`:

```cpp
// mainwindow.h
#pragma once
#include <QMainWindow>
#include <QEvent>

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);

protected:
    void changeEvent(QEvent *event) override;

private:
    void retranslateUi();   // Re-set all translatable strings

    QMenu   *m_fileMenu  {nullptr};
    QMenu   *m_helpMenu  {nullptr};
    QAction *m_openAct   {nullptr};
    QAction *m_saveAct   {nullptr};
    QAction *m_exitAct   {nullptr};
    QAction *m_aboutAct  {nullptr};
};
```

```cpp
// mainwindow.cpp
#include "mainwindow.h"
#include <QMenuBar>
#include <QStatusBar>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
{
    // Create actions/menus once — strings set in retranslateUi()
    m_fileMenu = menuBar()->addMenu({});
    m_openAct  = m_fileMenu->addAction({});
    m_saveAct  = m_fileMenu->addAction({});
    m_fileMenu->addSeparator();
    m_exitAct  = m_fileMenu->addAction({});

    m_helpMenu  = menuBar()->addMenu({});
    m_aboutAct  = m_helpMenu->addAction({});

    retranslateUi();   // set initial strings
}

void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslateUi();   // re-apply all translations
    }
    QMainWindow::changeEvent(event);
}

void MainWindow::retranslateUi()
{
    setWindowTitle(tr("My Application"));

    m_fileMenu->setTitle(tr("&File"));
    m_openAct ->setText (tr("&Open…"));
    m_saveAct ->setText (tr("&Save"));
    m_exitAct ->setText (tr("E&xit"));

    m_helpMenu ->setTitle(tr("&Help"));
    m_aboutAct ->setText (tr("&About"));

    statusBar()->showMessage(tr("Ready"));
}
```

### 10.3 Language Selector Dialog (complete example)

```cpp
// langselectordialog.cpp
#include "langselectordialog.h"
#include "languageswitcher.h"
#include <QDialogButtonBox>
#include <QComboBox>
#include <QFormLayout>
#include <QLabel>

struct LangEntry {
    const char *code;
    const char *nativeName;
};

static const LangEntry s_languages[] = {
    { "en", "English"    },
    { "de", "Deutsch"    },
    { "fr", "Français"   },
    { "ja", "日本語"     },
    { "ar", "العربية"   },
    { nullptr, nullptr   }
};

LangSelectorDialog::LangSelectorDialog(LanguageSwitcher *switcher, QWidget *parent)
    : QDialog(parent), m_switcher(switcher)
{
    auto *layout = new QFormLayout(this);
    m_combo      = new QComboBox(this);

    for (int i = 0; s_languages[i].code; ++i)
        m_combo->addItem(QString::fromUtf8(s_languages[i].nativeName),
                         QString::fromLatin1(s_languages[i].code));

    layout->addRow(tr("Language:"), m_combo);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok |
                                         QDialogButtonBox::Cancel);
    layout->addRow(buttons);

    connect(buttons, &QDialogButtonBox::accepted, this, [this]() {
        QString lang = m_combo->currentData().toString();
        m_switcher->switchLanguage(lang);
        accept();
    });
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    setWindowTitle(tr("Select Language"));
}
```

---

## 11. QML and qsTr()

In QML files, use `qsTr()` for translatable strings. `lupdate` supports QML natively.

### 11.1 Basic qsTr() Usage

```qml
// MainView.qml
import QtQuick 2.15
import QtQuick.Controls 2.15

ApplicationWindow {
    title: qsTr("My Application")            // translatable window title
    width: 800
    height: 600

    menuBar: MenuBar {
        Menu {
            title: qsTr("&File")             // menu title
            MenuItem { text: qsTr("&Open…") }
            MenuItem { text: qsTr("&Save")  }
            MenuSeparator {}
            MenuItem { text: qsTr("E&xit") }
        }
    }

    Column {
        anchors.centerIn: parent
        spacing: 12

        Label {
            //: Main greeting shown on the home screen
            text: qsTr("Welcome to My Application!")
        }

        Button {
            text: qsTr("Get Started")
        }
    }
}
```

### 11.2 Plural Forms in QML

```qml
// Use qsTr() with %n for plurals in QML
Label {
    property int fileCount: 5
    // %n is replaced by the integer; singular/plural chosen automatically
    text: qsTr("%n file selected", "", fileCount)
}
```

### 11.3 Loading QML Translations

```cpp
// main.cpp — load QML translations the same way as C++ ones
int main(int argc, char *argv[])
{
    QGuiApplication app(argc, argv);

    QTranslator translator;
    translator.load(QLocale::system(), "myapp", "_", ":/i18n");
    app.installTranslator(&translator);

    QQmlApplicationEngine engine;
    engine.load(QUrl("qrc:/main.qml"));

    return app.exec();
}
```

### 11.4 Retranslation in QML

When the language changes at runtime, QML components need to be notified. Emit a signal from C++
that QML listens to, or use `Qt.callLater()` with a property binding trick:

```cpp
// In LanguageSwitcher, after installing translator:
// Qt 5.10+: QQmlEngine::retranslate() refreshes all qsTr() bindings
void LanguageSwitcher::switchLanguage(const QString &lang)
{
    // ... load translator ...
    qApp->installTranslator(&m_translator);

    // Force QML engine to reevaluate all qsTr() expressions
    if (m_engine)
        m_engine->retranslate();   // Qt 5.10+
}
```

---

## 12. Project Setup (.pro / CMake)

### 12.1 qmake (.pro file)

```pro
# myapp.pro
QT += core gui widgets

SOURCES += \
    src/main.cpp \
    src/mainwindow.cpp \
    src/languageswitcher.cpp

HEADERS += \
    src/mainwindow.h \
    src/languageswitcher.h

FORMS += \
    src/mainwindow.ui

# List all .ts files here — lupdate and lrelease use this list
TRANSLATIONS += \
    translations/myapp_de.ts \
    translations/myapp_fr.ts \
    translations/myapp_ja.ts \
    translations/myapp_ar.ts

# Embed compiled .qm files into the resource system
RESOURCES += translations.qrc

# Qt 5.15+: automatically run lrelease as part of the build
CONFIG += lrelease embed_translations
```

### 12.2 CMake (Qt 6 style)

```cmake
# CMakeLists.txt
cmake_minimum_required(VERSION 3.21)
project(myapp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets LinguistTools)

qt_add_executable(myapp
    src/main.cpp
    src/mainwindow.cpp
    src/languageswitcher.cpp
)

target_link_libraries(myapp PRIVATE Qt6::Core Qt6::Gui Qt6::Widgets)

# Declare translations — Qt 6 handles lupdate/lrelease integration
qt_add_translations(myapp
    TS_FILES
        translations/myapp_de.ts
        translations/myapp_fr.ts
        translations/myapp_ja.ts
    RESOURCE_PREFIX "/i18n"      # accessible as :/i18n/myapp_de.qm
)
```

Running `cmake --build . --target update_translations` runs `lupdate`.
A normal build compiles `.ts` → `.qm` automatically.

---

## 13. Best Practices and Common Pitfalls

### 13.1 Do's

```cpp
// ✅ Use tr() for every user-visible string
setWindowTitle(tr("Document Editor"));

// ✅ Use %1, %2 placeholders — NOT string concatenation
// Wrong:  tr("Hello ") + userName   (untranslatable word order)
// Right:
label->setText(tr("Hello, %1!").arg(userName));

// ✅ Include keyboard accelerators in the source string
action->setText(tr("&Open"));   // translator can relocate the &

// ✅ Provide context comments for ambiguous words
btn->setText(tr("Back", "Navigate to previous view"));

// ✅ Use QLocale for numbers, dates, currencies — not tr()
QString formatted = QLocale().toString(12345.67, 'f', 2);
// Produces "12.345,67" in de_DE, "12,345.67" in en_US
```

### 13.2 Don'ts

```cpp
// ❌ Never split sentences across tr() calls
// Wrong:
label->setText(tr("Found ") + QString::number(n) + tr(" files"));
// Right:
label->setText(tr("Found %n file(s)", "", n));

// ❌ Never tr() non-UI strings (internal keys, log messages, format strings)
QSettings settings;
settings.setValue("window/geometry", saveGeometry());  // key is NOT tr()
qDebug() << "Error code:" << code;                     // log is NOT tr()

// ❌ Never concatenate translated strings to form sentences
// Wrong: word order differs between languages
tr("Delete") + " " + fileName + " " + tr("permanently?")
// Right: use a single tr() with placeholders
tr("Permanently delete '%1'?").arg(fileName)

// ❌ Never use QString::number() in place of %n for plurals
label->setText(tr("%1 item(s)").arg(n));    // wrong — not plural-aware
label->setText(tr("%n item(s)", "", n));    // correct
```

### 13.3 Locale-Sensitive Formatting

```cpp
#include <QLocale>
#include <QDateTime>
#include <QDate>

void LocaleDemo::display()
{
    QLocale locale(QLocale::system());

    double  price  = 1234567.89;
    int     count  = 42000;
    QDate   today  = QDate::currentDate();

    // Number formatting — locale-sensitive
    qDebug() << locale.toString(price, 'f', 2);
    // en_US → "1,234,567.89"    de_DE → "1.234.567,89"

    // Integer formatting
    qDebug() << locale.toString(count);
    // en_US → "42,000"          de_DE → "42.000"

    // Date formatting
    qDebug() << locale.toString(today, QLocale::LongFormat);
    // en_US → "Wednesday, April 12, 2026"
    // de_DE → "Mittwoch, 12. April 2026"

    // Percentage
    qDebug() << locale.toString(0.753, 'f', 1) + locale.percent();
    // en_US → "75.3%"           ar_EG → "٧٥٫٣٪"
}
```

### 13.4 Right-to-Left (RTL) Layout

```cpp
// Qt automatically mirrors layouts for RTL languages when locale is set.
// You can also force it for testing:
QGuiApplication::setLayoutDirection(Qt::RightToLeft);

// In widgets, respect the layout direction:
void MyWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    Qt::Alignment align = layoutDirection() == Qt::RightToLeft
                          ? Qt::AlignRight
                          : Qt::AlignLeft;
    p.drawText(rect(), align | Qt::AlignVCenter, tr("Label text"));
}
```

### 13.5 Testing Without a Translator

Qt ships a pseudo-locale that doubles all characters and wraps strings in brackets —
useful for spotting untranslated strings and testing layout expansion:

```bash
# Run app with the Qt pseudo-locale
# On Linux/macOS:
LANGUAGE=en_x_test ./myapp

# Or set locale in code for testing:
QLocale::setDefault(QLocale(QLocale::English, QLocale::UnitedStates));
```

```
  Original:   "Save File"
  Pseudo:     "[ŠàvéFilé]"     ← wrapped + accented characters

  This immediately reveals:
  ✔ Untranslated strings (they stay in normal ASCII)
  ✔ Layout truncation (translated strings are often 30–40% longer)
  ✔ Hard-coded colours that ignore locale conventions
```

---

## 14. Summary

```
  ┌──────────────────────────────────────────────────────────────────────┐
  │                Qt Internationalisation — Key Points                  │
  ├──────────────────────────────────────────────────────────────────────┤
  │                                                                      │
  │  MARKING STRINGS                                                     │
  │  • tr("text")              — C++ inside QObject subclass             │
  │  • QCoreApplication::      — C++ outside QObject                     │
  │      translate("Ctx","text")                                         │
  │  • QT_TR_NOOP("text")      — static storage; tr() called later       │
  │  • qsTr("text")            — QML files                               │
  │  • //: comment             — translator hint (extracted by lupdate)  │
  │                                                                      │
  │  DISAMBIGUATION & PLURALS                                            │
  │  • tr("word","hint")       — same string, different meaning          │
  │  • tr("%n item(s)","",n)   — plural-aware; locale-correct            │
  │                                                                      │
  │  TOOL CHAIN                                                          │
  │  lupdate  ──▶  .ts (XML)  ──▶  Qt Linguist  ──▶  lrelease            │
  │  (extract)     (source)        (human edit)       (compile)          │
  │                                                    ▼                 │
  │                                                   .qm  (binary)      │
  │                                                    ▼                 │
  │                                              QTranslator::load()     │
  │                                              QApplication::          │
  │                                                installTranslator()   │
  │                                                                      │
  │  RUNTIME                                                             │
  │  • Load .qm before creating widgets                                  │
  │  • Multiple QTranslators can be installed simultaneously             │
  │  • Override changeEvent(LanguageChange) to update strings            │
  │  • QQmlEngine::retranslate() refreshes QML bindings                  │
  │                                                                      │
  │  BEST PRACTICES                                                      │
  │  • Never split sentences — use %1 placeholders                       │
  │  • Use QLocale for numbers, dates, currencies                        │
  │  • Test with Qt pseudo-locale to find untranslated strings           │
  │  • Embed .qm in Qt resources for self-contained deployment           │
  │  • qt_add_translations() (CMake) / CONFIG+=lrelease (.pro)           │
  │    automates the build step                                          │
  │                                                                      │
  └──────────────────────────────────────────────────────────────────────┘
```

### Quick Reference Card

| Task                          | API / Command                                       |
|-------------------------------|-----------------------------------------------------|
| Mark C++ string               | `tr("Hello")`                                       |
| Mark QML string               | `qsTr("Hello")`                                     |
| Mark static string            | `QT_TR_NOOP("Hello")`                               |
| Plural form                   | `tr("%n item(s)", "", count)`                       |
| Translator comment            | `//: This comment appears in Linguist`              |
| Disambiguation                | `tr("Open", "verb — open a file")`                  |
| Extract strings               | `lupdate myapp.pro -ts myapp_de.ts`                 |
| Compile translations          | `lrelease myapp.pro` or `lrelease myapp_de.ts`      |
| Load at runtime               | `QTranslator t; t.load(…); qApp->installTranslator(&t)` |
| Locale-sensitive number       | `QLocale().toString(number, 'f', 2)`                |
| Force RTL (testing)           | `QGuiApplication::setLayoutDirection(Qt::RightToLeft)` |
| Retranslate QML               | `engine->retranslate()`                             |
| Handle language change event  | `changeEvent(QEvent::LanguageChange)`               |