// ─────────────────────────────────────────────────────────────────────────────
// counter.h – pure-logic QObject, zero GUI dependency
//
// Counter is the "model" in this mini-application.  It owns the integer value,
// enforces the upper limit, and announces every change via signals.
//
// KEY DESIGN DECISION: Counter knows nothing about QLabel, QPushButton, or any
// widget.  The GUI layer connects to Counter's signals; Counter never calls
// back into the GUI.  This makes Counter independently testable and reusable.
// ─────────────────────────────────────────────────────────────────────────────

#pragma once           // non-standard but universally supported include guard
#include <QObject>     // base class for all Qt objects that use signals/slots

// ── Why inherit QObject? ──────────────────────────────────────────────────────
// QObject provides:
//   • The signal/slot mechanism (via the moc-generated vtable)
//   • The parent/child ownership tree (automatic memory management)
//   • QObject::connect() / disconnect()
//   • Runtime type information via metaObject()
//
// Cost: QObject is non-copyable and non-movable.  This is intentional –
// copying an object with live signal connections would be ambiguous.
// Always allocate QObjects on the heap and manage them via parent or smart ptr.
class Counter : public QObject
{
    // ── Q_OBJECT macro ────────────────────────────────────────────────────────
    // Must appear in the PRIVATE section of every class that uses signals or
    // slots.  It is replaced by moc with:
    //   • staticMetaObject  – compile-time introspection table
    //   • metaObject()      – runtime access to the table
    //   • qt_metacall()     – dispatcher that routes incoming signal calls
    //   • qt_static_metacall() – used by QMetaObject::invokeMethod
    //
    // If you forget Q_OBJECT:
    //   • signals and slots compile fine (they look like normal methods)
    //   • connect() silently does NOTHING at runtime (no warning by default)
    //   • Your app appears to work but events are never delivered – very subtle bug.
    Q_OBJECT

public:
    // ── Constructor ───────────────────────────────────────────────────────────
    // 'explicit' prevents the compiler from using this constructor for implicit
    // conversions (e.g. Counter c = 10; would be a silent bug without it).
    //
    // 'parent' follows the Qt ownership convention:
    //   If a parent is given, the parent's destructor will delete this object.
    //   We pass 'this' (the MainWindow) as parent in mainwindow.cpp, so Counter
    //   is automatically destroyed when MainWindow is destroyed – no manual
    //   delete required.
    explicit Counter(int limit = 10, QObject *parent = nullptr);

    // ── Accessors (const, non-slot) ───────────────────────────────────────────
    // Plain getters; not slots because nothing needs to connect TO them.
    // Defined inline here for brevity – no separate .cpp entry needed.
    int value() const { return m_value; }
    int limit() const { return m_limit; }

    // ── public slots ──────────────────────────────────────────────────────────
    // The 'slots' keyword (actually a macro that expands to nothing) tells moc
    // to register these methods in the metaObject so they can be:
    //   (a) connected to a signal via QObject::connect()
    //   (b) called via QMetaObject::invokeMethod() (useful for cross-thread calls)
    //   (c) called normally as regular C++ member functions
    //
    // There is NO performance difference between calling a slot directly vs
    // via a signal – the signal/slot dispatch is just a function call within
    // the same thread (DirectConnection, the default for same-thread objects).
public slots:
    void increment(); // +1, clamps at limit, emits valueChanged + limitReached
    void decrement(); // -1, clamps at 0, emits valueChanged
    void reset();     //  0, always emits valueChanged

    // ── signals ───────────────────────────────────────────────────────────────
    // Signals are DECLARED here but NEVER implemented by you.
    // moc generates the implementation in moc_counter.cpp.  The generated body
    // simply iterates the connection list and calls each connected slot.
    //
    // Rules:
    //   • Return type must be void.
    //   • Can have any number of parameters (passed verbatim to all slots).
    //   • Never call a signal directly from outside the class – use emit.
    //   • A slot connected to a signal must accept a COMPATIBLE signature:
    //       signal(int)  →  slot(int)   ✓  exact match
    //       signal(int)  →  slot()      ✓  slot may ignore trailing params
    //       signal()     →  slot(int)   ✗  compile error (missing argument)
signals:
    // Emitted after every successful increment, decrement, or reset.
    // 'newValue' carries the updated counter value to every connected slot,
    // so slots do not need to call counter.value() separately.
    void valueChanged(int newValue);

    // Emitted when the value reaches the configured limit.
    // No payload needed – the receiver can query limit() if required.
    void limitReached();

private:
    int m_value = 0; // current counter value; starts at 0
    int m_limit;     // upper bound set in the constructor
};
