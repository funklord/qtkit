// qtkit_sheet.h -- menus, drop-down lists and messages drawn inside the
// window, where a window of their own ends the program (project.md, *In the
// window*).
//
// Qt 6.12 on Android aborts a Widgets program that makes a second window
// while an accessibility service is running. TalkBack is one, so those it
// ends it for are those who have the screen read to them. Nothing here makes
// one: the menu is the model, and a sheet at the bottom of the window lists
// it. qtkit_surface_guard.h stops the abort for every other window, dialogs
// above all; a menu is better here even so, since Qt's stays open after a
// double tap has chosen from it. On a desktop they are Qt's.

#ifndef QTKIT_SHEET_H
#define QTKIT_SHEET_H

#include <QComboBox>
#include <QPoint>
#include <QString>

#include <functional>

class QAbstractItemView;
class QAction;
class QApplication;
class QLineEdit;
class QMenu;
class QMenuBar;
class QModelIndex;
class QToolButton;

// Whether they are: on Android, and where a test asks. Said before the
// widgets are made, a menu button being one or the other from the start.
bool qtkit_in_window();
void qtkit_set_in_window(bool on);

// `menu` shown at `global`, or in `context`'s window. It closes, with nothing
// chosen, if `context` goes while it is open.
void qtkit_popup_menu(QMenu *menu, QWidget *context, const QPoint &global);
// As QMenu::exec(): the action chosen, which has been triggered, or null. A menu
// may be on the caller's stack and have a parent: if that goes meanwhile, the
// menu is left to the caller, as one made by new then is too.
QAction *qtkit_exec_menu(QMenu *menu, QWidget *context, const QPoint &global);
// A tap or a click that comes while one of Qt's menus is being shown is given
// to it once it is. On Android showing a window has what is queued handled
// within it: a tap that closed the menus as a submenu came up left Qt with a
// null pointer to the submenu it was opening, and the program ended (beerssh,
// 2026-12-24). Called once, in main().
void qtkit_hold_taps_for_menus(QApplication &application);
// The menus Qt opens by itself, in the window too: a field's Cut, Copy and
// Paste, a text's, a label's Copy, and Qt::ActionsContextMenu. And no
// tooltips. Called once, in main(). A widget with a menu of its own by its
// event handler, of a class that has one of Qt's, sets another policy than
// Qt::DefaultContextMenu or is passed over; on a desktop nothing changes.
void qtkit_menus_in_window(QApplication &application);
// In place of QToolButton::setMenu().
void qtkit_attach_menu(QToolButton *button, QMenu *menu);
// A menu bar's menus, on an unfolded phone with a desktop's layout.
void qtkit_route_menu_bar(QMenuBar *bar);
// A title, a text and OK. Not waited for. Rich text only where it is all
// the program's own.
void qtkit_show_message(QWidget *context, const QString &title, const QString &text,
                        Qt::TextFormat format = Qt::PlainText);

// A combo box that opens as a sheet. A class, and not an event filter over
// Qt's: a screen reader opens one by its showPopup(). There it is described
// by the label it is the buddy of, as a form's rows are, unless the program
// has described it: Android is told its value alone.
class qtkit_combo_box : public QComboBox {
	Q_OBJECT

public:
	using QComboBox::QComboBox;
	void showPopup() override;

protected:
	void showEvent(QShowEvent *event) override;

private:
	QString m_described;
};
// The same for a combo box of somebody else's, from its own showPopup() or a
// hook there: false where it is to show its own list.
bool qtkit_combo_sheet(QComboBox *combo);

// What is open over a window, for Back to close first; qtkit_back_key asks.
// An overlay of the program's own says here that it is, each time it is shown:
// a sheet opened from inside it leaves it open, and a screen reader is told of
// nothing behind it where it is the window's own child.
QWidget *qtkit_open_sheet();
void qtkit_note_open_sheet(QWidget *overlay);

// A row chosen by a screen reader, made current and then given to `act`. Its
// double tap only selects, so a list that acts on a click could be read and
// not chosen from. It is left the only row selected, but where the list's
// selection is QAbstractItemView::MultiSelection. A mouse, a finger and the keys do not come here. Made
// again if the view is given another model.
void qtkit_choose_by_screen_reader(QAbstractItemView *view,
                                   std::function<void(const QModelIndex &)> act = {});
// A field's clear button named for the field: Qt's has no name, and two of
// them in a window read as two buttons saying nothing. After
// setClearButtonEnabled() and the field's own name.
void qtkit_name_clear_button(QLineEdit *field);

#endif
