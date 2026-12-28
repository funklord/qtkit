// qtkit_full_screen.h -- a window over the whole of a screen, another's too,
// and back as it was (project.md, *Full screen*).

#ifndef QTKIT_FULL_SCREEN_H
#define QTKIT_FULL_SCREEN_H

class QScreen;
class QWidget;

// `window` fills `screen`, or the one it is on. What it was before is put back
// as it leaves, by showNormal() or by the desktop's own key: where it stood, how
// large, on which screen, and maximized if it was. Called again with another
// screen it goes there, and still comes back to where it was first.
void qtkit_fill_screen(QWidget *window, QScreen *screen = nullptr);

// While it fills one by the call above. qtkit_keep_window() keeps nothing of
// it meanwhile: a film on the projector is not how the program opens next.
bool qtkit_fills_screen(const QWidget *window);

// A screen that `window` is not on, as a projector for what is shown to a room,
// or null with one alone.
QScreen *qtkit_other_screen(const QWidget *window);

#endif
