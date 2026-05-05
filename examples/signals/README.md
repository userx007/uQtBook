# Qt6 Signal / Slot Demo

A minimal, heavily-commented Qt6 project for learning the signal/slot mechanism.

## What's in the box

```
qt6_signals_demo/
├── CMakeLists.txt
└── src/
    ├── main.cpp          – entry point, QApplication + event loop
    ├── counter.h/.cpp    – plain QObject: owns signals + slots, zero GUI
    └── mainwindow.h/.cpp – GUI that connects to Counter via 3 connection styles
```

## Concepts demonstrated

| Concept | Where |
|---|---|
| `Q_OBJECT` macro | `counter.h` |
| Declaring `signals:` | `counter.h` |
| Declaring `public slots:` | `counter.h` |
| `emit signal(...)` | `counter.cpp` |
| New-style `connect()` (type-safe) | `mainwindow.cpp` |
| Lambda as slot | `mainwindow.cpp` |
| One signal → multiple slots | `mainwindow.cpp` |
| `CMAKE_AUTOMOC` (runs moc automatically) | `CMakeLists.txt` |

## Build & Run

### Prerequisites
- Qt 6.x (≥ 6.2)
- CMake ≥ 3.16
- A C++17 compiler (GCC, Clang, MSVC)

### Linux / macOS
```bash
cd qt6_signals_demo
cmake -B build -DCMAKE_PREFIX_PATH=/path/to/Qt6
cmake --build build
./build/qt6_signals_demo
```

### Windows (Qt installed via online installer)
```powershell
cmake -B build -DCMAKE_PREFIX_PATH="C:/Qt/6.x.x/msvc2019_64"
cmake --build build --config Release
.\build\Release\qt6_signals_demo.exe
```

> **Tip:** If Qt6 is on your `PATH` (e.g. from `qtchooser` or a system package),
> you can omit `-DCMAKE_PREFIX_PATH`.

## Key Signal/Slot rules to remember

1. **`Q_OBJECT`** must appear in every class that uses signals or slots.
2. **`CMAKE_AUTOMOC ON`** tells CMake to run `moc` automatically — no manual steps.
3. Signals are **declared** in the `signals:` section; `moc` generates their bodies.
4. Emit a signal with `emit signalName(args)` — it's just a function call under the hood.
5. **Connection styles** (all equivalent at runtime):
   - `connect(src, &Src::sig, dst, &Dst::slot)` — preferred, compile-time type check
   - `connect(src, &Src::sig, dst, [](){ ... })` — lambda, great for short callbacks
   - Old-style `SIGNAL()`/`SLOT()` macros still work but give no compile-time checking
6. One signal can connect to **many** slots; many signals can connect to **one** slot.


---

```
┌─────────────────────────────────────────────────────────────────────┐
│                        CMakeLists.txt                               │
│   CMAKE_AUTOMOC ON · find_package(Qt6 Widgets) · qt_add_executable  │
└───────────────────────────────┬─────────────────────────────────────┘
                                │ runs moc (generates signal bodies)
                                ▼
┌─────────────────────────────────────────────────────────────────────┐
│                           main.cpp                                  │
│                  QApplication  ·  app.exec()                        │
└───────────────────────────────┬─────────────────────────────────────┘
                                │ creates
                                ▼
          ┌─────────────────────────────────────────────────────┐
          │                   MainWindow                        │
          │            (QMainWindow subclass)                   │
          │                                                     │
          │  slots:  onValueChanged(int)                        │
          │          onLimitReached()                           │
          │                                                     │
          │  widgets: QLabel · QPushButton x3                   │
          └──────────────────────┬──────────────────────────────┘
                                 │ owns (parent = this)
                                 ▼
          ┌─────────────────────────────────────────────────────┐
          │                    Counter                          │
          │               (QObject subclass)                    │
          │                                                     │
          │  signals:  valueChanged(int)                        │
          │            limitReached()                           │
          │                                                     │
          │  slots:    increment()  decrement()  reset()        │
          └─────────────────────────────────────────────────────┘


  QObject::connect() calls established in MainWindow constructor
  ─────────────────────────────────────────────────────────────

  user clicks button
       │
       ▼
  QPushButton::clicked ──────────────────────────► Counter::increment()
  QPushButton::clicked ──────────────────────────► Counter::decrement()
  QPushButton::clicked ──────────────────────────► Counter::reset()

  counter state changes
       │
       ▼
  Counter::valueChanged(int) ────────────────────► MainWindow::onValueChanged(int)
  Counter::limitReached()    ────────────────────► MainWindow::onLimitReached()

  ─────────────────────────────────────────────────────────────
  ── solid ──►   ownership / creates
  ── ──────►     signal → slot  (runtime connect())
```

Data flow in plain terms:

```
  [ Button click ]
        │
        │  signal (clicked)
        ▼
  [ Counter ]  ← pure logic, no GUI
        │
        │  signal (valueChanged / limitReached)
        ▼
  [ MainWindow ]  ← pure display, no logic
        │
        │  updates
        ▼
  [ QLabel on screen ]
```

The key insight is the **direction reversal**: input travels *into* Counter, feedback travels *back out* to the UI — Counter never touches any widget directly.