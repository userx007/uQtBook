#pragma once
#include <QMainWindow>
#include "counter.h"

// Forward-declare Qt widgets we use (avoids heavy includes in headers)
class QLabel;
class QPushButton;

// -----------------------------------------------------------
// MainWindow wires together:
//   Button clicks  -->  Counter slots   (button → logic)
//   Counter signals --> UI updates      (logic  → display)
//
// This separation keeps business logic (Counter) independent
// of the GUI – a core Qt design pattern.
// -----------------------------------------------------------
class MainWindow : public QMainWindow
{
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);

private slots:
    // Called when Counter emits valueChanged(int)
    void onValueChanged(int newValue);

    // Called when Counter emits limitReached()
    void onLimitReached();

private:
    void buildUi();
    void connectSignals();

    Counter     *m_counter;

    QLabel      *m_valueLabel;
    QLabel      *m_statusLabel;
    QPushButton *m_incButton;
    QPushButton *m_decButton;
    QPushButton *m_resetButton;
};
