// ─────────────────────────────────────────────────────────────────────────────
// mainwindow.h – the application's single top-level window (the "view")
//
// Responsibilities:
//   • Build and own the widget tree (labels, buttons, layouts)
//   • Establish all signal/slot connections between widgets and Counter
//   • Implement the slots that update the UI when Counter emits signals
//
// What MainWindow does NOT do:
//   • Contain any business logic – all logic lives in Counter
//   • Know how Counter works internally
//
// This clean separation (logic in QObject, display in QWidget) is the
// recommended Qt architecture, often called "model/view" at the micro level.
// ─────────────────────────────────────────────────────────────────────────────

#pragma once
#include <QMainWindow>  // base class for top-level application windows;
                        // provides menu bar, status bar, central widget area
#include "counter.h"    // full include needed because we store Counter* as a member

// ── Forward declarations ──────────────────────────────────────────────────────
// We only use pointers to these types in this header, so a forward declaration
// is sufficient.  This avoids pulling in heavy widget headers (which include
// paint engines, event systems, etc.) into every translation unit that includes
// mainwindow.h.  The full includes live in mainwindow.cpp where they are needed.
class QLabel;
class QPushButton;

class MainWindow : public QMainWindow
{
    // Q_OBJECT is required even though MainWindow declares no signals.
    // The private slots below (onValueChanged, onLimitReached) must be
    // registered in the metaObject so connect() can wire them up.
    Q_OBJECT

public:
    // 'parent = nullptr' → this window has no parent widget → it becomes a
    // top-level OS window.  Passing a parent would embed it as a child widget.
    explicit MainWindow(QWidget *parent = nullptr);

    // ── private slots ─────────────────────────────────────────────────────────
    // These are called BY THE SIGNAL SYSTEM – they are the "receiving end" of
    // connections established in connectSignals().
    //
    // They could be public, but making them private makes the API cleaner:
    // external code should drive Counter (via its public slots), not call these
    // display-update methods directly.
private slots:
    // Connected to Counter::valueChanged(int).
    // 'newValue' arrives directly from the signal – no need to query m_counter.
    void onValueChanged(int newValue);

    // Connected to Counter::limitReached().
    // No parameter – the signal carries no payload.
    void onLimitReached();

private:
    // ── Helper methods ────────────────────────────────────────────────────────
    void buildUi();        // creates and arranges all widgets
    void connectSignals(); // wires all signal/slot connections

    // ── Data members ──────────────────────────────────────────────────────────
    // Counter is allocated on the heap with 'this' as parent, so MainWindow's
    // destructor (provided by QObject) will delete it automatically.
    // No manual delete or smart pointer needed.
    Counter *m_counter;

    // Widget pointers – owned by the Qt parent/child tree (all parented to
    // 'this' or to a layout widget that is parented to 'this').
    // Qt deletes them when MainWindow is destroyed.
    QLabel      *m_valueLabel;   // large number display
    QLabel      *m_statusLabel;  // one-line status text
    QPushButton *m_incButton;
    QPushButton *m_decButton;
    QPushButton *m_resetButton;
};
