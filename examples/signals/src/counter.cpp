#include "counter.h"
#include <QDebug>

Counter::Counter(int limit, QObject *parent)
    : QObject(parent), m_limit(limit)
{}

void Counter::increment()
{
    if (m_value >= m_limit) {
        qDebug() << "[Counter] Already at limit, not incrementing.";
        emit limitReached();   // <-- emit: sends the signal to all connected slots
        return;
    }
    ++m_value;
    emit valueChanged(m_value);

    if (m_value == m_limit)
        emit limitReached();
}

void Counter::decrement()
{
    if (m_value <= 0) return;
    --m_value;
    emit valueChanged(m_value);
}

void Counter::reset()
{
    m_value = 0;
    emit valueChanged(m_value);
}
