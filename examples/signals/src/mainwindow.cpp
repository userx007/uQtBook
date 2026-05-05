#include "mainwindow.h"

#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QWidget>
#include <QFont>

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent)
    , m_counter(new Counter(10, this))  // limit = 10, parented → auto-deleted
{
    setWindowTitle("Qt6 Signal / Slot Demo");
    setMinimumSize(320, 220);

    buildUi();
    connectSignals();

    // Trigger one fake valueChanged so labels show the initial state
    onValueChanged(m_counter->value());
}

// ── UI construction ──────────────────────────────────────────────────────────
void MainWindow::buildUi()
{
    auto *central = new QWidget(this);
    setCentralWidget(central);

    auto *root = new QVBoxLayout(central);
    root->setSpacing(16);
    root->setContentsMargins(24, 24, 24, 24);

    // Big value display
    m_valueLabel = new QLabel("0", this);
    QFont bigFont = m_valueLabel->font();
    bigFont.setPointSize(48);
    bigFont.setBold(true);
    m_valueLabel->setFont(bigFont);
    m_valueLabel->setAlignment(Qt::AlignCenter);

    // Status line
    m_statusLabel = new QLabel("Use the buttons below", this);
    m_statusLabel->setAlignment(Qt::AlignCenter);

    // Button row
    m_decButton   = new QPushButton("−  Decrement", this);
    m_incButton   = new QPushButton("+  Increment", this);
    m_resetButton = new QPushButton("↺  Reset",     this);

    auto *btnRow = new QHBoxLayout;
    btnRow->addWidget(m_decButton);
    btnRow->addWidget(m_incButton);
    btnRow->addWidget(m_resetButton);

    root->addWidget(m_valueLabel);
    root->addWidget(m_statusLabel);
    root->addLayout(btnRow);
}

// ── Signal / slot wiring ─────────────────────────────────────────────────────
void MainWindow::connectSignals()
{
    // ── Style 1: New-style pointer-to-member (preferred in Qt5/6) ──────────
    //    connect(sender, &Sender::signal, receiver, &Receiver::slot)
    //    ✓ Type-checked at compile time
    //    ✓ Works with overloaded signals (need static_cast when ambiguous)
    connect(m_counter, &Counter::valueChanged, this, &MainWindow::onValueChanged);
    connect(m_counter, &Counter::limitReached, this, &MainWindow::onLimitReached);

    // ── Style 2: Lambda as slot (great for short one-liners) ──────────────
    //    The lambda captures what it needs; 'this' guard keeps it safe.
    connect(m_incButton,   &QPushButton::clicked, this, [this]() {
        m_statusLabel->setStyleSheet("");
        m_counter->increment();
    });

    connect(m_decButton,   &QPushButton::clicked, this, [this]() {
        m_statusLabel->setStyleSheet("");
        m_counter->decrement();
    });

    // ── Style 3: connect button directly to a slot (no lambda needed) ─────
    //    Works when the signal and slot signatures are compatible.
    //    clicked() → reset()   both have no meaningful parameters here.
    connect(m_resetButton, &QPushButton::clicked, m_counter, &Counter::reset);

    // ── BONUS – One signal → multiple slots ───────────────────────────────
    //    Qt allows a single signal to fan out to N slots.
    //    Here, reset also clears our status label.
    connect(m_resetButton, &QPushButton::clicked, this, [this]() {
        m_statusLabel->setText("Counter reset.");
        m_statusLabel->setStyleSheet("");
    });
}

// ── Slot implementations ─────────────────────────────────────────────────────
void MainWindow::onValueChanged(int newValue)
{
    m_valueLabel->setText(QString::number(newValue));
    m_statusLabel->setText(
        QString("Value is now %1  (limit: %2)").arg(newValue).arg(m_counter->limit())
    );
}

void MainWindow::onLimitReached()
{
    m_statusLabel->setText("⚠  Limit reached!");
    m_statusLabel->setStyleSheet("color: red; font-weight: bold;");
}
