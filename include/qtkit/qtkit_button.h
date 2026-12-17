// qtkit_button.h -- a button lit while what it opens is going, and one that
// says what the others do (project.md, *Buttons*).

#ifndef QTKIT_BUTTON_H
#define QTKIT_BUTTON_H

class QAbstractButton;
class QToolButton;
class QWidget;

// Green while something inside what `button` opens is active, in sight or
// not; on as well, the highlight round it. It may be called as often as
// wanted, and draws on a change alone.
void qtkit_show_active(QAbstractButton *button, bool active);
bool qtkit_shown_active(const QAbstractButton *button);

// "?": pressed, the next control clicked or tapped says what it does --
// its tooltip, or its name where it has none -- instead of doing it. A
// finger has no hover, and a phone no other way to a tooltip.
QToolButton *qtkit_help_button(QWidget *parent);

#endif
