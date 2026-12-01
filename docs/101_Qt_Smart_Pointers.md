# 101. Qt Smart Pointers (Quick Guide)

Qt provides its own smart pointers alongside (and sometimes instead of) the standard library ones. Here's a practical breakdown. (For the detailed reference with patterns and thread-safety tables, see [Qt6 Smart Pointers Reference](102_Qt6_Smart_Pointers_Reference.md).)

---

## Observing QObjects Safely

### `QPointer<T>` — weak observer for `QObject`s
Automatically nullified when the pointed-to `QObject` is destroyed. Does **not** own the object.

```cpp
QPointer<QPushButton> btn = new QPushButton("Click me");
btn->show();

delete btn.data(); // or btn gets destroyed elsewhere
if (btn.isNull())  // safe check — no dangling pointer
    qDebug() << "Button gone";
```

Use when you hold a non-owning reference to a `QObject` and need to detect its destruction.

---

## Shared Ownership

### `QSharedPointer<T>` — like `std::shared_ptr`
Reference-counted, thread-safe ref count, owns the object.

```cpp
auto config = QSharedPointer<Config>::create(args);
QSharedPointer<Config> copy = config; // ref count = 2
// Deleted when last QSharedPointer goes out of scope
```

### `QWeakPointer<T>` — like `std::weak_ptr`
Non-owning observer of a `QSharedPointer`. Must be promoted before use.

```cpp
QWeakPointer<Config> weak = config;

if (auto locked = weak.toStrongRef()) {
    locked->doSomething(); // safe
}
```

---

## Exclusive Ownership

### `QScopedPointer<T>` — like a simpler `std::unique_ptr`
Owns the object, non-copyable, non-movable (unlike `unique_ptr`).

```cpp
QScopedPointer<QFile> file(new QFile("data.txt"));
// Automatically deleted at scope exit
// Cannot be moved — use std::unique_ptr if you need transfer
```

### `QScopedArrayPointer<T>` — scoped owner of a heap array
Like `QScopedPointer` but calls `delete[]`.

```cpp
QScopedArrayPointer<char> buf(new char[1024]);
buf[0] = 'A'; // supports operator[]
```

---

## Shared Data / Copy-on-Write

### `QSharedDataPointer<T>` + `QSharedData`
Implements **implicit sharing** (Qt's copy-on-write idiom). `T` must inherit `QSharedData`.

```cpp
struct MyDataPrivate : QSharedData {
    QString name;
    int value = 0;
};

class MyData {
    QSharedDataPointer<MyDataPrivate> d;
public:
    MyData() : d(new MyDataPrivate) {}
    void setName(const QString &n) { d->name = n; } // detaches on write
    QString name() const { return d->name; }
};

MyData a;
MyData b = a; // shallow copy — shares data
b.setName("x"); // detaches here, a is unaffected
```

### `QExplicitlySharedDataPointer<T>`
Like `QSharedDataPointer` but does **not** auto-detach on non-const access — you call `detach()` manually for more control.

---

## Quick Comparison

| Pointer | Ownership | `QObject`? | Std equivalent |
|---|---|---|---|
| `QPointer` | None (observer) | Required | `std::weak_ptr` (roughly) |
| `QSharedPointer` | Shared | Optional | `std::shared_ptr` |
| `QWeakPointer` | None | Optional | `std::weak_ptr` |
| `QScopedPointer` | Exclusive | Optional | `std::unique_ptr` (no move) |
| `QSharedDataPointer` | CoW shared | No (`QSharedData`) | — |

---

## Practical Advice

- **Prefer `std::unique_ptr` / `std::shared_ptr`** for non-`QObject` types — they compose better with modern C++ and STL.
- **Use `QPointer`** whenever you store a raw `QObject*` that you don't own (e.g. child widgets) and need null-safety.
- **Use `QSharedDataPointer`** when implementing Qt-style value types with implicit sharing (like Qt does internally for `QString`, `QList`, etc.).
- **Avoid `QScopedPointer`** for new code; `std::unique_ptr` is strictly more capable.
- `QSharedPointer` and `std::shared_ptr` are **not interchangeable** — don't mix them for the same object.