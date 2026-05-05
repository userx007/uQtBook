#include <QApplication>
#include "mainwindow.h"

// QApplication owns the event loop.
// The event loop is what makes signal delivery asynchronous across threads
// (within the same thread, direct connections call the slot inline).
int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    MainWindow w;
    w.show();
    return app.exec();   // enters the event loop
}
