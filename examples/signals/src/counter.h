#pragma once
#include <QObject>

// -----------------------------------------------------------
// Counter: a plain non-visual QObject that demonstrates
//          signals and slots without any GUI involvement.
//
//  Signals it emits:
//    valueChanged(int)  – whenever the counter value changes
//    limitReached()     – when value hits the configured limit
//
//  Slots it exposes (can be connected TO from outside):
//    increment()
//    decrement()
//    reset()
// -----------------------------------------------------------
class Counter : public QObject
{
    Q_OBJECT   // <-- required macro for any class using signals/slots

public:
    explicit Counter(int limit = 10, QObject *parent = nullptr);

    int value() const { return m_value; }
    int limit() const { return m_limit; }

public slots:          // slots: callable like normal methods AND connectable
    void increment();
    void decrement();
    void reset();

signals:               // signals: declared here, implemented by moc
    void valueChanged(int newValue);
    void limitReached();

private:
    int m_value = 0;
    int m_limit;
};
