Now let me create the markdown document:The document covers all four topic areas in depth across 10 sections:

- **QUICK_TEST_MAIN** — the minimal one-liner C++ entry point, plus `QUICK_TEST_MAIN_WITH_SETUP` for registering C++ types and context properties before tests run.
- **TestCase{}** — structure, lifecycle hooks (`initTestCase`, `cleanup`, etc.), test discovery rules, and data-driven testing with `_data` tables.
- **verify() / compare()** — all assertion variants including `tryCompare` for polling async state and `fuzzyCompare` for floating-point.
- **wait()** — fixed-delay `wait(ms)`, `waitForRendering`, `tryVerify`, and the `SignalSpy.wait` pattern for signal-driven async flows.
- **mouseClick() / keyClick()** — full signatures, coordinate diagrams, drag gestures, right-click menus, text typing, Tab navigation, and `keySequence` for platform-aware shortcuts.
- **Advanced patterns** — `findChild`, `createTemporaryObject`, `SignalSpy`, `skip`/`expectFail`, and a complete end-to-end integration test tying everything together.
- **Summary table** in ASCII showing all features at a glance.

# 67. Testing QML with QQuickTest

---

## Table of Contents

1. [Introduction](#introduction)
2. [Project Setup](#project-setup)
3. [QUICK_TEST_MAIN – The C++ Entry Point](#quick_test_main)
4. [TestCase{} in QML](#testcase-in-qml)
5. [verify() and compare()](#verify-and-compare)
6. [Asynchronous Testing with wait()](#wait)
7. [Simulating Mouse Events with mouseClick()](#mouseclick)
8. [Simulating Keyboard Events with keyClick()](#keyclick)
9. [Advanced Patterns](#advanced-patterns)
10. [Summary](#summary)

---

## 1. Introduction

**QQuickTest** is Qt's dedicated unit-testing framework for QML user interfaces. It builds on top of QTestLib (the standard Qt C++ test framework) and allows developers to write tests directly in QML, exercising live QML components in a real `QQuickWindow` without needing to spin up a full application manually.

Key characteristics:

- Tests are written as QML files using the `TestCase` type from `QtTest`.
- The C++ side is minimal — usually a single macro call: `QUICK_TEST_MAIN`.
- Test functions follow a naming convention: any function whose name starts with `test_` is automatically discovered and executed.
- The framework provides rich assertion helpers (`verify`, `compare`), async support (`wait`, `waitForRendering`), and UI event simulation (`mouseClick`, `keyClick`, etc.).

```
  +------------------+        +----------------------+
  |  C++ main.cpp    |        |  tst_MyComponent.qml |
  |                  |        |                      |
  |  QUICK_TEST_MAIN |------->|  import QtTest       |
  |  ("mytest")      |        |  TestCase { ... }    |
  +------------------+        +----------------------+
         |                              |
         v                              v
  +----------------------------------------------+
  |          QQuickTest Runtime                  |
  |  - Discovers test*.qml files                 |
  |  - Creates QQuickView / QQuickWindow         |
  |  - Runs each test_*() function               |
  |  - Reports pass/fail via QTestLib output     |
  +----------------------------------------------+
```

---

## 2. Project Setup

### 2.1 CMakeLists.txt

```cmake
cmake_minimum_required(VERSION 3.16)
project(QmlTestExample LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Quick QuickTest)

qt_add_executable(tst_qmlexample
    main.cpp
)

target_link_libraries(tst_qmlexample
    PRIVATE
        Qt6::Quick
        Qt6::QuickTest
)

# Copy QML test files next to the executable
qt_add_resources(tst_qmlexample "tests"
    PREFIX "/"
    FILES
        tst_Counter.qml
        tst_LoginForm.qml
)
```

### 2.2 Directory Layout

```
my_project/
├── CMakeLists.txt
├── main.cpp                  <-- QUICK_TEST_MAIN lives here
├── Counter.qml               <-- Component under test
├── LoginForm.qml             <-- Another component
├── tst_Counter.qml           <-- Tests for Counter
└── tst_LoginForm.qml         <-- Tests for LoginForm
```

---

## 3. QUICK_TEST_MAIN – The C++ Entry Point

`QUICK_TEST_MAIN` is a convenience macro that replaces a hand-written `main()` function. It:

1. Initialises a `QGuiApplication`.
2. Discovers all `.qml` files whose names start with `tst_` in the given search path.
3. Runs every `TestCase` found in those files.
4. Returns the combined exit code to the OS.

### 3.1 Minimal main.cpp

```cpp
// main.cpp
#include <QtQuickTest/quicktest.h>

// Signature: QUICK_TEST_MAIN(name)
// "name" is used as the test suite name in output.
QUICK_TEST_MAIN(myapp)
```

That is literally all the C++ required for a basic QML test suite.

### 3.2 QUICK_TEST_MAIN_WITH_SETUP

When you need to register C++ types, set context properties, or load plugins before the tests run, use the extended form:

```cpp
// main.cpp
#include <QtQuickTest/quicktest.h>
#include <QQmlEngine>
#include <QQmlContext>
#include "CounterModel.h"

// A helper class whose slots are called at engine-setup time
class Setup : public QObject
{
    Q_OBJECT
public:
    // Called once before the QML engine loads test files
    Q_INVOKABLE void qmlEngineAvailable(QQmlEngine *engine)
    {
        // Register a C++ type so QML tests can use it
        qmlRegisterType<CounterModel>("MyApp", 1, 0, "CounterModel");

        // Inject a context property visible to all test files
        engine->rootContext()->setContextProperty(
            "appVersion", QStringLiteral("2.0-test"));
    }
};

QUICK_TEST_MAIN_WITH_SETUP(myapp, Setup)
```

### 3.3 Controlling the Search Path

By default, `QUICK_TEST_MAIN` searches the current working directory. Override it at runtime:

```bash
# Run tests, looking for tst_*.qml in ./tests/
./tst_myapp -input ./tests/
```

Or set it in code:

```cpp
// main.cpp
#include <QtQuickTest/quicktest.h>

int main(int argc, char *argv[])
{
    // Third argument overrides the QML source directory
    return quick_test_main(argc, argv, "myapp", QUICK_TEST_SOURCE_DIR);
}
```

`QUICK_TEST_SOURCE_DIR` is a CMake-generated define pointing to the source tree at build time, so tests always find their QML files regardless of working directory.

---

## 4. TestCase{} in QML

`TestCase` is the root element of every QML test file. It holds:

- **name** – a human-readable label shown in test output.
- **when** – an expression that must be true before any test runs (used to wait for async initialisation).
- Test functions named `test_*`.
- Optional lifecycle hooks: `initTestCase()`, `cleanupTestCase()`, `init()`, `cleanup()`.

### 4.1 Skeleton Test File

```qml
// tst_Counter.qml
import QtQuick
import QtTest

TestCase {
    name: "CounterTests"

    // Component under test, created inline
    Counter {
        id: counter
    }

    // ── Lifecycle hooks ──────────────────────────────────────────────────────
    function initTestCase() {
        // Runs ONCE before all test functions
        console.log("Starting CounterTests suite")
    }

    function cleanupTestCase() {
        // Runs ONCE after all test functions
        console.log("Finished CounterTests suite")
    }

    function init() {
        // Runs before EACH test function
        counter.reset()
    }

    function cleanup() {
        // Runs after EACH test function
    }

    // ── Test functions (discovered automatically) ────────────────────────────
    function test_initialValue() {
        compare(counter.value, 0)
    }

    function test_increment() {
        counter.increment()
        compare(counter.value, 1)
    }

    function test_notNegative() {
        counter.decrement()   // tries to go below 0
        verify(counter.value >= 0, "Counter should not go negative")
    }
}
```

### 4.2 Test Discovery Rules

```
  TestCase file: tst_Foo.qml
  ┌────────────────────────────────────────────┐
  │  function test_alpha()   --> DISCOVERED    │
  │  function test_beta()    --> DISCOVERED    │
  │  function helper()       --> skipped       │
  │  function _private()     --> skipped       │
  │  function initTestCase() --> lifecycle     │
  └────────────────────────────────────────────┘
```

Only functions whose names begin with `test_` are collected as test cases.

### 4.3 Data-Driven Tests

Append `_data` to a test function name to provide a table of inputs:

```qml
TestCase {
    name: "MathTests"

    function test_addition_data() {
        return [
            { tag: "zero",     a: 0,  b: 0,  result: 0  },
            { tag: "positive", a: 3,  b: 4,  result: 7  },
            { tag: "negative", a: -1, b: -2, result: -3 },
        ]
    }

    // Called once per row; current row is in the 'data' parameter
    function test_addition(data) {
        compare(data.a + data.b, data.result)
    }
}
```

Output:

```
PASS   : MathTests::test_addition(zero)
PASS   : MathTests::test_addition(positive)
PASS   : MathTests::test_addition(negative)
```

---

## 5. verify() and compare()

These are the two most fundamental assertion functions.

### 5.1 verify(expression [, message])

Fails the test if `expression` is falsy. Analogous to `QVERIFY` in C++.

```qml
TestCase {
    name: "VerifyExamples"

    function test_booleanConditions() {
        var x = 42
        verify(x > 0)                          // passes
        verify(x !== null, "x must not be null") // passes with message

        var list = [1, 2, 3]
        verify(list.length > 0, "list should not be empty")
    }

    function test_objectExists() {
        var obj = Qt.createQmlObject('import QtQuick; Rectangle {}',
                                     testCase, "dynamic")
        verify(obj !== null, "Dynamic object creation failed")
        obj.destroy()
    }
}
```

### 5.2 compare(actual, expected [, message])

Fails the test if `actual !== expected` (deep equality for objects/arrays). Analogous to `QCOMPARE` in C++. Prints both values on failure.

```qml
TestCase {
    name: "CompareExamples"

    Counter { id: counter }

    function init() { counter.reset() }

    function test_valueAfterIncrements() {
        counter.increment()
        counter.increment()
        counter.increment()
        compare(counter.value, 3)               // exact integer match
    }

    function test_stringFormatting() {
        compare(counter.displayText, "Count: 3") // string match
    }

    function test_colorProperty() {
        compare(counter.activeColor, Qt.rgba(1, 0, 0, 1)) // color comparison
    }

    function test_objectProperty() {
        var expected = { x: 10, y: 20 }
        compare(counter.position, expected)     // deep object equality
    }
}
```

### 5.3 tryCompare(object, property, expected [, timeout])

Polls `object[property]` until it equals `expected` or the `timeout` (ms) expires. Extremely useful for testing animated or asynchronous state changes:

```qml
TestCase {
    name: "AnimatedCounter"

    AnimatedCounter { id: ac }

    function test_animatesTo100() {
        ac.animateTo(100)
        // Wait up to 2 seconds for the animation to complete
        tryCompare(ac, "value", 100, 2000)
    }
}
```

### 5.4 fuzzyCompare(actual, expected, delta)

For floating-point values where exact equality is unreliable:

```qml
function test_floatResult() {
    var result = calculateArea(3.0, 4.0)
    fuzzyCompare(result, 12.0, 0.001)
}
```

### 5.5 Assertion Quick Reference

```
  verify(expr)           -->  expr must be truthy
  compare(a, b)          -->  a === b  (deep equal)
  tryCompare(o,p,v,ms)   -->  polls until o.p === v
  fuzzyCompare(a,b,d)    -->  |a - b| <= d
  fail(msg)              -->  unconditionally fail
  skip(msg)              -->  skip this test
  expectFail(tag, msg)   -->  mark next check as expected failure
```

---

## 6. Asynchronous Testing with wait()

QML UIs are event-driven. State changes often happen asynchronously — after timers fire, animations complete, or network replies arrive. The `wait()` family of functions handles this.

### 6.1 wait(ms)

Pauses the test for a fixed number of milliseconds, processing events in the meantime:

```qml
TestCase {
    name: "TimerTest"

    Timer {
        id: timer
        interval: 200
        property bool fired: false
        onTriggered: fired = true
    }

    function test_timerFires() {
        timer.start()
        verify(!timer.fired)   // not fired yet

        wait(300)              // wait 300 ms, pumping the event loop

        verify(timer.fired, "Timer should have fired by now")
    }
}
```

### 6.2 waitForRendering(item [, timeout])

Blocks until the scene graph has completed at least one render pass for `item`. Use this after triggering visual changes to ensure the GPU has processed them:

```qml
function test_colorChange() {
    myRect.color = "blue"
    waitForRendering(myRect)    // ensure the new color is on screen
    // now take a screenshot or inspect rendered state
}
```

### 6.3 waitForCondition / tryVerify

`tryVerify` polls an expression until it becomes true:

```qml
function test_asyncOperation() {
    myModel.fetchData()
    // Keep checking every 50 ms for up to 3000 ms
    tryVerify(function() { return myModel.isLoaded }, 3000)
    compare(myModel.count, 5)
}
```

### 6.4 Async Signal Testing Pattern

```qml
TestCase {
    name: "SignalTest"

    SignalSpy {
        id: spy
        target: myObject
        signalName: "dataChanged"
    }

    function test_signalEmitted() {
        spy.clear()
        myObject.triggerChange()

        // Wait for signal, fail if not received within 1 s
        spy.wait(1000)

        compare(spy.count, 1)
    }
}
```

```
  Signal Timeline:

  t=0ms   test starts, spy.clear()
  t=0ms   myObject.triggerChange() called
    |
    |   [event loop runs]
    |
  t=~50ms  dataChanged signal fires
    |
  spy.wait() returns
  spy.count == 1  --> PASS
```

---

## 7. Simulating Mouse Events with mouseClick()

QQuickTest provides a full suite of mouse simulation functions that synthesise real input events processed through the normal Qt event pipeline.

### 7.1 Function Signatures

```
mouseClick(item, x, y [, button, modifiers, delay])
mouseDoubleClick(item, x, y [, button, modifiers, delay])
mousePress(item, x, y [, button, modifiers, delay])
mouseRelease(item, x, y [, button, modifiers, delay])
mouseMove(item, x, y [, delay, buttons])
mouseWheel(item, x, y, xDelta, yDelta [, button, modifiers, delay])
```

- `item` – the QML item to receive the event.
- `x`, `y` – position in item-local coordinates.
- `button` – `Qt.LeftButton`, `Qt.RightButton`, `Qt.MiddleButton`.
- `modifiers` – `Qt.ShiftModifier`, `Qt.ControlModifier`, etc.
- `delay` – milliseconds to wait before sending the event.

### 7.2 Basic Button Click

```qml
// Counter.qml (component under test)
import QtQuick
import QtQuick.Controls

Item {
    id: root
    property int value: 0

    Button {
        id: incrementBtn
        objectName: "incrementBtn"
        text: "+1"
        onClicked: root.value++
    }
}
```

```qml
// tst_Counter.qml
import QtQuick
import QtTest

TestCase {
    name: "CounterMouseTests"
    when: windowShown        // wait until the window is visible

    Counter {
        id: counter
        width: 300
        height: 100
    }

    function test_clickIncrements() {
        var btn = findChild(counter, "incrementBtn")
        verify(btn, "incrementBtn must exist")

        compare(counter.value, 0)
        mouseClick(btn)                  // click at centre of button
        compare(counter.value, 1)
        mouseClick(btn)
        compare(counter.value, 2)
    }

    function test_clickWithCoordinates() {
        // Click at an exact position within the button
        mouseClick(counter, 15, 15, Qt.LeftButton)
        compare(counter.value, 3)
    }
}
```

### 7.3 Drag Gesture

```qml
TestCase {
    name: "SliderDragTest"
    when: windowShown

    Slider {
        id: slider
        width: 200
        height: 40
        from: 0; to: 100
    }

    function test_dragSlider() {
        // Simulate a press-move-release drag from left to right
        mousePress(slider,  10, 20)
        mouseMove (slider,  60, 20, 10)   // 10 ms delay between moves
        mouseMove (slider, 110, 20, 10)
        mouseMove (slider, 160, 20, 10)
        mouseRelease(slider, 160, 20)

        verify(slider.value > 50, "Slider should be past midpoint after drag")
    }
}
```

### 7.4 Right-Click Context Menu

```qml
TestCase {
    name: "ContextMenuTest"
    when: windowShown

    ContextMenuArea {
        id: area
        width: 200; height: 200
    }

    SignalSpy {
        id: menuSpy
        target: area
        signalName: "contextMenuRequested"
    }

    function test_rightClickOpensMenu() {
        menuSpy.clear()
        mouseClick(area, 100, 100, Qt.RightButton)
        compare(menuSpy.count, 1)
    }
}
```

### 7.5 Mouse Event Coordinate Diagram

```
  Item (200 x 100 px)
  ┌─────────────────────────────────────────────┐
  │(0,0)                                (200,0) │
  │                                             │
  │         mouseClick(item, 100, 50)           │
  │                    +  <-- click point       │
  │                                             │
  │(0,100)                             (200,100)│
  └─────────────────────────────────────────────┘
  Coordinates are in item-local space.
  Negative values or values beyond the item bounds
  are allowed and will fall outside the item.
```

---

## 8. Simulating Keyboard Events with keyClick()

### 8.1 Function Signatures

```
keyClick(key [, modifiers, delay])
keyPress(key [, modifiers, delay])
keyRelease(key [, modifiers, delay])
keySequence(sequence)    // Qt 6.5+
```

- `key` – a `Qt.Key_*` constant or a single character string.
- `modifiers` – `Qt.ShiftModifier`, `Qt.ControlModifier`, etc.
- `delay` – ms to wait before sending.

The events go to the item that currently has **keyboard focus** in the active window.

### 8.2 Text Input Testing

```qml
// tst_LoginForm.qml
import QtQuick
import QtTest

TestCase {
    name: "LoginFormKeyboardTests"
    when: windowShown

    LoginForm {
        id: form
        width: 400; height: 200
    }

    function test_typeUsername() {
        var field = findChild(form, "usernameField")
        verify(field)

        // Give the field focus, then type
        field.forceActiveFocus()
        keyClick(Qt.Key_A)         // 'a'
        keyClick(Qt.Key_L)         // 'l'
        keyClick(Qt.Key_I)         // 'i'
        keyClick(Qt.Key_C)         // 'c'
        keyClick(Qt.Key_E)         // 'e'

        compare(field.text, "alice")
    }

    function test_typeWithShift() {
        var field = findChild(form, "usernameField")
        field.forceActiveFocus()
        field.clear()

        // Type upper-case 'A' using Shift modifier
        keyClick(Qt.Key_A, Qt.ShiftModifier)
        compare(field.text, "A")
    }

    function test_submitWithEnter() {
        var field    = findChild(form, "passwordField")
        var spy      = createTemporaryObject(signalSpyComp, form,
                           { target: form, signalName: "submitted" })
        field.forceActiveFocus()
        keyClick(Qt.Key_Return)
        compare(spy.count, 1)
    }

    function test_clearWithCtrlA_Delete() {
        var field = findChild(form, "usernameField")
        field.forceActiveFocus()
        field.text = "hello world"

        keyClick(Qt.Key_A, Qt.ControlModifier)  // Ctrl+A to select all
        keyClick(Qt.Key_Delete)                  // Delete selection

        compare(field.text, "")
    }
}
```

### 8.3 Navigation Keys

```qml
function test_tabNavigation() {
    var first  = findChild(form, "usernameField")
    var second = findChild(form, "passwordField")

    first.forceActiveFocus()
    verify(first.activeFocus)

    keyClick(Qt.Key_Tab)             // move focus to next item

    verify(second.activeFocus,
           "Password field should have focus after Tab")
}
```

### 8.4 keySequence – Shortcut Testing (Qt 6.5+)

```qml
function test_undoShortcut() {
    editor.forceActiveFocus()
    editor.text = "hello"

    keySequence(StandardKey.Undo)   // platform-aware Ctrl+Z / Cmd+Z

    compare(editor.text, "")
}
```

### 8.5 Keyboard Flow Diagram

```
  Test calls keyClick(Qt.Key_H)
          |
          v
  QTest::keyClick() synthesises
  QKeyEvent(Press) + QKeyEvent(Release)
          |
          v
  Qt event loop delivers to
  the focused QQuickItem
          |
          v
  Item's Keys.onPressed / TextInput
  handler updates model/property
          |
          v
  Test reads updated property
  and asserts with compare()
```

---

## 9. Advanced Patterns

### 9.1 findChild() – Locating Nested Items

```qml
TestCase {
    name: "FindChildDemo"
    when: windowShown

    MyComplexWidget { id: widget; width: 400; height: 300 }

    function test_innerButton() {
        // Find by objectName (must be set on the target item)
        var btn = findChild(widget, "saveButton")
        verify(btn !== null, "saveButton must exist in the tree")
        mouseClick(btn)
    }
}
```

The target component must expose the item via `objectName`:

```qml
// MyComplexWidget.qml
Button {
    id: saveButton
    objectName: "saveButton"   // <-- required for findChild()
    text: "Save"
}
```

### 9.2 createTemporaryObject() – Dynamic Component Creation

Objects created with `createTemporaryObject` are automatically destroyed at the end of the test function, preventing leaks:

```qml
Component {
    id: rectComp
    Rectangle { width: 100; height: 100; color: "red" }
}

function test_dynamicRect() {
    var rect = createTemporaryObject(rectComp, testCase,
                   { color: "blue", width: 50 })
    verify(rect)
    compare(rect.color, Qt.color("blue"))
    // rect is destroyed automatically when this function returns
}
```

### 9.3 SignalSpy – Counting Signal Emissions

```qml
TestCase {
    name: "SignalSpyDemo"

    MyModel { id: model }

    SignalSpy {
        id: changedSpy
        target: model
        signalName: "countChanged"
    }

    function init() { changedSpy.clear() }

    function test_signalCount() {
        model.add("item1")
        model.add("item2")
        model.remove("item1")

        // Signal must have been emitted exactly 3 times
        compare(changedSpy.count, 3)
    }

    function test_signalArguments() {
        model.add("hello")
        compare(changedSpy.signalArguments[0][0], 1)  // new count is 1
    }
}
```

### 9.4 Skipping and Expected Failures

```qml
function test_featureNotYetImplemented() {
    skip("Feature X is not implemented yet")
}

function test_knownBug() {
    expectFail("", "Bug #1234: counter wraps at 255")
    compare(counter.value, 256)  // this compare will FAIL, which is expected
}
```

### 9.5 Complete Integration Test Example

```cpp
// main.cpp
#include <QtQuickTest/quicktest.h>
#include <QQmlEngine>
#include "UserDatabase.h"

class TestSetup : public QObject
{
    Q_OBJECT
public:
    Q_INVOKABLE void qmlEngineAvailable(QQmlEngine *engine)
    {
        qmlRegisterType<UserDatabase>("MyApp", 1, 0, "UserDatabase");
        engine->rootContext()->setContextProperty("testMode", true);
    }
};

QUICK_TEST_MAIN_WITH_SETUP(integration, TestSetup)
```

```qml
// tst_UserForm.qml
import QtQuick
import QtQuick.Controls
import QtTest
import MyApp  // C++ type registered in Setup

TestCase {
    name: "UserFormIntegration"
    when: windowShown

    UserDatabase { id: db }

    UserForm {
        id: form
        width: 500; height: 400
        database: db
    }

    function test_fullRegistrationFlow() {
        // 1. Type username
        var nameField = findChild(form, "nameField")
        nameField.forceActiveFocus()
        keyClick(Qt.Key_J); keyClick(Qt.Key_A);
        keyClick(Qt.Key_N); keyClick(Qt.Key_E)
        compare(nameField.text, "jane")

        // 2. Tab to password, type it
        keyClick(Qt.Key_Tab)
        keyClick(Qt.Key_S); keyClick(Qt.Key_E);
        keyClick(Qt.Key_C); keyClick(Qt.Key_R);
        keyClick(Qt.Key_E); keyClick(Qt.Key_T)

        // 3. Click Register
        var regBtn = findChild(form, "registerButton")
        mouseClick(regBtn)

        // 4. Wait for async DB write
        tryCompare(form, "status", "registered", 2000)
        verify(db.userExists("jane"))
    }
}
```

---

## 10. Summary

QQuickTest provides a streamlined, QML-native approach to testing Qt Quick user interfaces. The table below summarises the key building blocks covered in this document:

```
  ┌──────────────────────────┬────────────────────────────────────────────────┐
  │  Feature                 │  Purpose                                       │
  ├──────────────────────────┼────────────────────────────────────────────────┤
  │  QUICK_TEST_MAIN         │  C++ entry point; discovers & runs tst_*.qml   │
  │  QUICK_TEST_MAIN_WITH_   │  Same, but runs a Setup class first to         │
  │  SETUP                   │  register types / set context properties       │
  ├──────────────────────────┼────────────────────────────────────────────────┤
  │  TestCase {}             │  Root QML element; groups related tests        │
  │  test_*() functions      │  Auto-discovered test cases                    │
  │  initTestCase /          │  Suite-level setup and teardown hooks          │
  │  cleanupTestCase         │                                                │
  │  init / cleanup          │  Per-test setup and teardown hooks             │
  ├──────────────────────────┼────────────────────────────────────────────────┤
  │  verify(expr)            │  Assert a boolean condition                    │
  │  compare(a, b)           │  Assert equality (deep, type-aware)            │
  │  tryCompare(o, p, v, ms) │  Poll until property equals value              │
  │  fuzzyCompare(a, b, d)   │  Floating-point approximate equality           │
  ├──────────────────────────┼────────────────────────────────────────────────┤
  │  wait(ms)                │  Pause test, pump event loop                   │
  │  waitForRendering(item)  │  Wait for scene graph render pass              │
  │  tryVerify(fn, ms)       │  Poll until expression is truthy               │
  ├──────────────────────────┼────────────────────────────────────────────────┤
  │  mouseClick(item, x, y)  │  Simulate left-button click                    │
  │  mousePress / Release    │  Low-level press and release events            │
  │  mouseMove               │  Simulate pointer movement (drag gestures)     │
  │  mouseWheel              │  Simulate scroll-wheel events                  │
  ├──────────────────────────┼────────────────────────────────────────────────┤
  │  keyClick(key)           │  Simulate a key press+release                  │
  │  keyPress / keyRelease   │  Low-level key events                          │
  │  keySequence(seq)        │  Platform-aware shortcut simulation (Qt 6.5+)  │
  ├──────────────────────────┼────────────────────────────────────────────────┤
  │  findChild(item, name)   │  Locate nested item by objectName              │
  │  createTemporaryObject   │  Instantiate component; auto-cleaned up        │
  │  SignalSpy               │  Count and inspect signal emissions            │
  │  skip(msg)               │  Conditionally skip a test                     │
  │  expectFail(tag, msg)    │  Mark next assertion as an expected failure    │
  └──────────────────────────┴────────────────────────────────────────────────┘
```

### Key Takeaways

**Simplicity**: `QUICK_TEST_MAIN` reduces the C++ boilerplate to one line. All test logic lives in QML alongside the components it tests.

**Realism**: Events simulated by `mouseClick` and `keyClick` travel through the real Qt event pipeline, ensuring the same code paths as production use are exercised.

**Asynchrony**: `tryCompare`, `tryVerify`, `wait`, and `SignalSpy.wait` make it straightforward to test time-dependent and signal-driven behaviour without fragile fixed delays.

**Isolation**: `init`/`cleanup` hooks and `createTemporaryObject` keep tests independent, preventing state leakage between test functions.

**Integration**: `QUICK_TEST_MAIN_WITH_SETUP` bridges the C++ and QML worlds, allowing complex setups (database connections, C++ models, plugin registration) while keeping the tests themselves readable QML.

---

*Document generated for Qt 6.x — QQuickTest API is available in the `QtTest` module.*