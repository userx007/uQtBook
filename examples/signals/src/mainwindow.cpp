// ─────────────────────────────────────────────────────────────────────────────
// mainwindow.cpp – UI construction + all signal/slot wiring
// ─────────────────────────────────────────────────────────────────────────────

#include "mainwindow.h"

// Widget/layout includes kept in the .cpp, not the header, to minimise
// the amount of Qt internals compiled into every file that includes mainwindow.h.
#include <QVBoxLayout>    // vertical stacking layout
#include <QHBoxLayout>    // horizontal stacking layout
#include <QLabel>         // non-interactive text / image display
#include <QPushButton>    // clickable button; emits clicked() signal
#include <QWidget>        // base class for all visible UI elements
#include <QFont>          // font descriptor (family, size, weight, …)

// ── Constructor ───────────────────────────────────────────────────────────────
MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)   // pass parent up so Qt's ownership tree is correct

    // Allocate Counter on the heap.  Passing 'this' as parent means:
    //   • Counter is registered as a child of this MainWindow in QObject's tree
    //   • When ~MainWindow() runs, Qt automatically calls delete m_counter
    //   • We never need to write "delete m_counter" ourselves
    //
    // The limit of 10 means the counter stops at 10 and emits limitReached().
    , m_counter(new Counter(10, this))
{
    setWindowTitle("Qt6 Signal / Slot Demo");

    // setMinimumSize prevents the user from resizing the window so small
    // that the labels or buttons are clipped.
    setMinimumSize(320, 220);

    // Separate construction from wiring:
    // - buildUi() creates widgets,
    // - connectSignals() links them.
    // Keeping these apart makes both easier to read and modify independently.
    buildUi();
    connectSignals();

    // Prime the UI so labels show "0 / limit 10" immediately on launch
    // rather than showing the placeholder text from buildUi().
    // We call the slot directly (normal function call) – no signal needed here.
    onValueChanged(m_counter->value());
}

// ─────────────────────────────────────────────────────────────────────────────
// buildUi() – create and arrange widgets
//
// Widget ownership via parent/child:
//   central widget → owned by QMainWindow (via setCentralWidget)
//   layouts        → owned by the widget they are set on
//   child widgets  → owned by the widget passed as 'parent' in their constructor
//
// Because of this tree, we only ever need to delete the QMainWindow itself
// (which happens automatically when the window closes); everything else
// cascades down.
// ─────────────────────────────────────────────────────────────────────────────
void MainWindow::buildUi()
{
    // QMainWindow requires a "central widget" – a single widget that fills
    // the window's main area (below menu bar, above status bar).
    // We use a plain QWidget as a container for our layout.
    auto *central = new QWidget(this);
    setCentralWidget(central);

    // QVBoxLayout stacks its children top-to-bottom.
    // Passing 'central' here both parents the layout to the widget AND sets
    // it as the widget's layout manager in one step.
    auto *root = new QVBoxLayout(central);
    root->setSpacing(16);                    // pixels between each child widget
    root->setContentsMargins(24, 24, 24, 24); // left, top, right, bottom padding

    // ── Value label (large number in the centre) ──────────────────────────────
    m_valueLabel = new QLabel("0", this);

    // Modify a copy of the existing font rather than hard-coding a family name.
    // This respects the user's system font preference and only changes the size.
    QFont bigFont = m_valueLabel->font();
    bigFont.setPointSize(48);
    bigFont.setBold(true);
    m_valueLabel->setFont(bigFont);

    // Qt::AlignCenter = AlignHCenter | AlignVCenter; centres text in the label.
    m_valueLabel->setAlignment(Qt::AlignCenter);

    // ── Status label (one-liner below the number) ─────────────────────────────
    m_statusLabel = new QLabel("Use the buttons below", this);
    m_statusLabel->setAlignment(Qt::AlignCenter);

    // ── Button row ────────────────────────────────────────────────────────────
    m_decButton   = new QPushButton("−  Decrement", this);
    m_incButton   = new QPushButton("+  Increment", this);
    m_resetButton = new QPushButton("↺  Reset",     this);

    // QHBoxLayout places its children side-by-side left-to-right.
    // No parent passed here; we add it to 'root' below and Qt re-parents it.
    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(m_decButton);
    btnRow->addWidget(m_incButton);
    btnRow->addWidget(m_resetButton);

    // Assemble the vertical stack: number → status → button row
    root->addWidget(m_valueLabel);
    root->addWidget(m_statusLabel);
    root->addLayout(btnRow);   // addLayout embeds a child layout inside 'root'
}

// ─────────────────────────────────────────────────────────────────────────────
// connectSignals() – establish all signal/slot connections
//
// QObject::connect() signature (new-style, Qt5+):
//   connect(sender,   &SenderClass::signal,
//           receiver, &ReceiverClass::slot);
//
// The connection is stored in the sender's internal list.
// When the signal is emitted, Qt walks that list and calls each slot.
// Connections are thread-safe: if sender and receiver live in different threads,
// Qt automatically queues the call as an event (QueuedConnection).
// ─────────────────────────────────────────────────────────────────────────────
void MainWindow::connectSignals()
{
    // =========================================================================
    // CONNECTION STYLE 1 – pointer-to-member function (recommended in Qt5/6)
    //
    // connect(sender, &SenderClass::signalName,
    //         receiver, &ReceiverClass::slotName);
    //
    // Advantages over the old SIGNAL()/SLOT() macro style:
    //   ✓ Checked at COMPILE TIME: typos or mismatched signatures are errors,
    //     not silent runtime failures.
    //   ✓ Compatible with overloaded signals (use static_cast<> to disambiguate).
    //   ✓ Slightly faster: no string lookup at runtime.
    // =========================================================================

    // When Counter::valueChanged(int) fires, call MainWindow::onValueChanged(int).
    // The int parameter is passed automatically from the signal to the slot.
    connect(m_counter, &Counter::valueChanged,
            this,      &MainWindow::onValueChanged);

    // When Counter::limitReached() fires, call MainWindow::onLimitReached().
    // Both signal and slot take no parameters – signatures match exactly.
    connect(m_counter, &Counter::limitReached,
            this,      &MainWindow::onLimitReached);

    // =========================================================================
    // CONNECTION STYLE 2 – lambda as the slot
    //
    // connect(sender, &SenderClass::signalName,
    //         contextObject, [capture](params) { body; });
    //
    // The context object (3rd argument) is crucial:
    //   • It determines the thread in which the lambda runs.
    //   • It ties the connection's lifetime to the context: if 'this' is
    //     destroyed, Qt automatically disconnects the lambda so it is never
    //     called on a dangling pointer.
    //   • Without a context object the connection would outlive 'this',
    //     causing a crash when the signal fires after the window is gone.
    //
    // Use lambdas for short actions that don't deserve a named slot method.
    // =========================================================================

    // Clicking the increment button:
    //   1. Clears any error styling on the status label (was red if at limit)
    //   2. Tells Counter to increment – Counter then emits valueChanged(),
    //      which cascades to onValueChanged() via the connection above.
    connect(m_incButton, &QPushButton::clicked, this, [this]() {
        m_statusLabel->setStyleSheet(""); // clear red "limit reached" style
        m_counter->increment();
    });

    connect(m_decButton, &QPushButton::clicked, this, [this]() {
        m_statusLabel->setStyleSheet(""); // clear styling before decrementing
        m_counter->decrement();
    });

    // =========================================================================
    // CONNECTION STYLE 3 – direct signal-to-slot, no lambda, no wrapper
    //
    // connect(sender, &SenderClass::signalName,
    //         receiver, &ReceiverClass::slotName);
    //
    // This is the same syntax as Style 1.  The distinction worth noting:
    // QPushButton::clicked() carries a bool 'checked' parameter, but
    // Counter::reset() takes no parameters.  Qt allows this because a slot
    // may have FEWER parameters than the signal – the extra ones are dropped.
    //   clicked(bool checked) → reset()    ✓  'checked' is silently discarded
    //   clicked(bool checked) → slot(int)  ✗  type mismatch, compile error
    // =========================================================================

    connect(m_resetButton, &QPushButton::clicked,
            m_counter,     &Counter::reset);

    // =========================================================================
    // BONUS – One signal connected to MULTIPLE slots
    //
    // The same QPushButton::clicked signal is connected AGAIN to a second slot
    // (a lambda this time).  Qt maintains a list of connections per signal;
    // each connect() call appends to that list.
    //
    // Both slots run when the button is clicked:
    //   1st connection above  → Counter::reset()         (updates the model)
    //   2nd connection below  → lambda                   (updates status label)
    //
    // Execution order is guaranteed to match the order connections were made.
    // =========================================================================

    connect(m_resetButton, &QPushButton::clicked, this, [this]() {
        // Counter::reset() will emit valueChanged(0), which calls onValueChanged()
        // and overwrites this text – but onLimitReached's red styling is already
        // gone because we clear it here first (same execution turn, before paint).
        m_statusLabel->setText("Counter reset.");
        m_statusLabel->setStyleSheet(""); // remove red colouring if limit was hit
    });
}

// ─────────────────────────────────────────────────────────────────────────────
// Slot implementations
//
// These are ordinary C++ methods.  The only thing that makes them "slots" is
// their registration in the metaObject (via 'private slots:' in the header).
// They can also be called directly as regular member functions.
// ─────────────────────────────────────────────────────────────────────────────

// Called by the signal/slot system when Counter emits valueChanged(int).
// 'newValue' is passed directly from the emit site in counter.cpp.
void MainWindow::onValueChanged(int newValue)
{
    // QString::number converts int → QString for display in QLabel.
    m_valueLabel->setText(QString::number(newValue));

    // QString::arg() is Qt's type-safe string formatting.
    // %1, %2 are placeholders replaced in order by each .arg() call.
    m_statusLabel->setText(
        QString("Value is now %1  (limit: %2)")
            .arg(newValue)
            .arg(m_counter->limit())
    );
}

// Called when Counter emits limitReached() – no parameter.
void MainWindow::onLimitReached()
{
    m_statusLabel->setText("⚠  Limit reached!");

    // setStyleSheet applies inline CSS to this widget only.
    // Using CSS here is quick for prototyping; production code would use
    // QPalette or a QSS stylesheet file for theme consistency.
    m_statusLabel->setStyleSheet("color: red; font-weight: bold;");
}
