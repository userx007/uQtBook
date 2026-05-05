// ─────────────────────────────────────────────────────────────────────────────
// counter.cpp – Counter slot implementations
//
// Each slot mutates m_value and then emits the appropriate signal(s).
// The emit keyword is optional (expands to nothing) but strongly recommended
// for readability – it marks the exact line where a signal is fired.
// ─────────────────────────────────────────────────────────────────────────────

#include "counter.h"
#include <QDebug>   // qDebug() – Qt's lightweight logging; output goes to stderr
                    // or the IDE's Application Output pane.

// ── Constructor ───────────────────────────────────────────────────────────────
// We pass 'parent' up to QObject so Qt's ownership tree is built correctly.
// m_limit is stored for later use; m_value is already initialised to 0 in the
// header via the in-class initialiser (int m_value = 0).
Counter::Counter(int limit, QObject *parent)
    : QObject(parent)   // MUST call QObject constructor – it sets up the
                        // internal connection list, thread affinity, etc.
    , m_limit(limit)
{}

// ── increment() ───────────────────────────────────────────────────────────────
void Counter::increment()
{
    // Guard: if we are already at the limit, do not go over.
    // We still emit limitReached() so the UI can flash a warning even if the
    // user keeps clicking – the signal is a notification, not a state change.
    if (m_value >= m_limit) {
        qDebug() << "[Counter] Already at limit, not incrementing.";

        // 'emit' is syntactic sugar (a macro that expands to nothing).
        // What actually happens: moc generated a method body for limitReached()
        // that walks the internal connection list and calls every connected slot.
        // Within the same thread this is a SYNCHRONOUS direct call – the slot
        // runs to completion before execution returns here.
        emit limitReached();
        return;
    }

    ++m_value;

    // Pass the new value as a signal argument.  Every slot connected to
    // valueChanged(int) will receive this value as its parameter.
    // There is no queuing here – the connected slots run inline right now.
    emit valueChanged(m_value);

    // Check AFTER emitting valueChanged so the UI updates the number first,
    // then receives the separate limitReached notification. Order matters when
    // multiple slots are connected and display state must be consistent.
    if (m_value == m_limit)
        emit limitReached();
}

// ── decrement() ───────────────────────────────────────────────────────────────
void Counter::decrement()
{
    // Clamp at 0; silently ignore the call rather than emitting.
    // This means the UI does NOT get a valueChanged when already at 0,
    // which is correct – nothing changed.
    if (m_value <= 0) return;

    --m_value;
    emit valueChanged(m_value);
    // Note: no limitReached() here – decrementing can never hit the upper limit.
}

// ── reset() ───────────────────────────────────────────────────────────────────
void Counter::reset()
{
    // Always emit even if m_value is already 0.
    // This ensures any slot that tracks state (e.g. a status label) gets a
    // chance to refresh itself when the user explicitly presses Reset.
    m_value = 0;
    emit valueChanged(m_value);

    // No limitReached() – resetting to 0 is the opposite of hitting the limit.
}
