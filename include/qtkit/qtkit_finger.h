// qtkit_finger.h -- what a finger does that a mouse does otherwise: it
// drags to scroll, holds for a menu, and there may be several (project.md,
// *Fingers*). Whether there is one, and controls large enough for it, are
// qtkit_style.h's.
//
// A mouse is not affected by any of it, so a computer with a touchscreen
// has both, and nothing here needs to be asked for by platform.

#ifndef QTKIT_FINGER_H
#define QTKIT_FINGER_H

class QAbstractScrollArea;
class QApplication;
class QScrollArea;
class QWidget;

// `area` scrolls as a finger drags it, and the finger then presses nothing:
// Qt goes on making a mouse of it, and what it was put down on -- a page's
// Remove, a list's row -- moves along under it and is clicked as it lifts.
//
// It begins after 8 pixels, whatever the finger did before: rested, or gone
// sideways where the area cannot. It keeps to that way until the lift. Of two
// areas, one in the other, the inner goes first and the outer when that is at
// its end. Put on an area that runs on, a finger stops it and taps nothing.
// Past either end nothing moves, and what is dragged slowly stays where it is
// let go of.
//
// The rows of a list are pressed as the finger lifts, a tap, or once it has been
// still for half a second: for the menu then, or, where rows can be dragged, to
// drag them. So are a tab, a spin box's arrow and a button that opens a menu. A
// slider in the area goes along itself and scrolls it across; on a list's header
// and on a dial nothing scrolls.
// On its bar a finger drags the handle where there are four pages or more, and
// elsewhere scrolls as on the content. Asked for again it changes nothing.
void qtkit_scroll_by_finger(QAbstractScrollArea *area);

// The same for every list, tree, table and read-only text of the program,
// as each is first shown, and those to come. A finger held still on a text
// chooses the word and, moved, more of them; a list too short to scroll keeps
// the row that was chosen as a finger is drawn over it. A page of
// controls is asked for by name, above. A tree of thousands of rows wants
// setUniformRowHeights(true) for it: on a phone each change of its rows asks
// every one for its height else.
void qtkit_scroll_lists_by_finger(QApplication &application);

// Whether a finger's press or release is being given to a widget by the above,
// for who would tell a finger from a key or a screen reader. A list has its press
// as the finger lifts, and QGuiApplication::mouseButtons() has no button by then.
bool qtkit_finger_acts();

// How long the finger had been down, in milliseconds, as a widget is given its
// press: half a second in a list, where it was held. For who counts a hold of
// their own from the press. 0 in a press that came at once, and of a mouse.
int qtkit_finger_down_for();

// A finger held still on `widget` for half a second and lifted asks for its
// menu, as a right click does and by the same event: Qt asks nothing, and a
// phone has no right button. For a list, its viewport().
void qtkit_menu_on_hold(QWidget *widget);

// `widget` pressed by a finger of its own, whatever the others do. Qt makes
// a mouse of the first finger down and of no other, so with one button held
// nothing else can be worked. Not for what is in an area scrolled by a
// finger, which then cannot be begun on it.
void qtkit_own_finger(QWidget *widget, bool on = true);

// As `area` is made lower, the caret of the field being typed in is scrolled
// into sight: a phone's keyboard takes the lower half of the window, and a
// field there was typed in unseen.
void qtkit_keep_caret_in_sight(QScrollArea *area);

// On a phone, where qtkit_in_window() is on, the field that is given the focus
// is scrolled into sight above the keyboard, in every QScrollArea there is: the
// keyboard's Next went to one half under the edge, or out of sight, and it was
// written in there. As the focus moves and as the keyboard comes, and not
// while a finger is down or after.
void qtkit_keep_field_in_sight(QApplication &application);

#endif
