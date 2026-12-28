// qtkit_button.h -- a button lit while what it opens is going, and one that
// says what the others do (project.md, *Buttons*).

#ifndef QTKIT_BUTTON_H
#define QTKIT_BUTTON_H

class QAbstractButton;
class QMenu;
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

// Three dots, and `menu` behind them: where a phone's program keeps what has no
// button of its own. The dots are drawn, as a phone has no icon theme and the
// character for them may be missing from its fonts. A finger's size where one
// is what touches it; the menu is a sheet where menus are in the window, and
// the Menu key opens it there if nothing else takes the key. Both stay the
// caller's.
QToolButton *qtkit_overflow_button(QMenu *menu, QWidget *parent = nullptr);

#endif
