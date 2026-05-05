// ─────────────────────────────────────────────────────────────────────────────
// main.cpp – application entry point
//
// Responsibilities (intentionally minimal):
//   1. Create the QApplication object  → owns the event loop
//   2. Create and show the top-level window
//   3. Hand control to the event loop  → returns when the window closes
// ─────────────────────────────────────────────────────────────────────────────

#include <QApplication>   // QApplication: must exist before any QWidget
#include "mainwindow.h"

int main(int argc, char *argv[])
{
    // QApplication must be the very first Qt object created on the stack.
    // It initialises the platform plugin (xcb on Linux, Cocoa on macOS, …),
    // processes command-line arguments Qt understands (--style, --platform, …),
    // and sets up the event loop that drives signal delivery.
    //
    // Rule of thumb: one QApplication per process, lives in main().
    // Use QCoreApplication instead if you need no GUI (headless/server apps).
    QApplication app(argc, argv);

    // Create our top-level window. Because we do not pass a parent, Qt
    // treats it as a top-level widget: it gets its own OS window handle.
    // The window is NOT visible yet – show() below makes it appear.
    MainWindow w;

    // Make the window visible. Qt defers actual painting until the event
    // loop runs, so the window may flash briefly before the first paint.
    w.show();

    // app.exec() enters the Qt event loop:
    //   • Processes OS events (mouse clicks, key presses, timers, …)
    //   • Dispatches signals to connected slots
    //   • Returns when the last top-level window is closed (default behaviour)
    //     or when QApplication::quit() is called explicitly.
    //
    // The return value propagates to the OS as the process exit code.
    // A clean exit returns 0.
    return app.exec();
}
