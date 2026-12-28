// qtkit_surface_guard.h -- a second window while a screen reader is on or the
// keyboard is, without Qt on Android ending the program (project.md, *A second window*).

#ifndef QTKIT_SURFACE_GUARD_H
#define QTKIT_SURFACE_GUARD_H

class QApplication;

// Called once, in main(), after the application is made and before its first
// window: every menu, drop-down and dialog of the program is safe from then
// on, as it is, and what is in them and in the window behind can be read.
// Nothing is done, and nothing costs, while no accessibility service runs and
// no field has or just had the focus; with a field, a tenth of a second or more
// for each window opened, and with a service as much again after it closes.
// Off Android it does nothing.
void qtkit_guard_surfaces(QApplication &application);

#endif
