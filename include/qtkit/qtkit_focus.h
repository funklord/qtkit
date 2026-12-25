// qtkit_focus.h -- where the keyboard is, shown where Qt shows nothing
// (project.md, *Where the keyboard is*).

#ifndef QTKIT_FOCUS_H
#define QTKIT_FOCUS_H

class QApplication;

// A list, tree or table, a text that can only be read and a page that scrolls
// are framed in the highlight's colour while the keyboard has got to them by
// Tab. Of a list Qt marks the current row and nothing where there is none, of
// the other two never anything, so that somebody going round by Tab lost sight
// of where they were at each. Pressing with a pointer or a finger takes the
// frame away. Every one there is or will be; a list in a popup, as a combo
// box's, is left.
void qtkit_show_focus(QApplication &application);

// Tab leaves a table for what comes after it, as it does a list. Qt has it go
// from cell to cell and from the last to the first, so that nothing past a
// table with a row in it could be got to by the keys. The arrows go about in
// it, and Tab in a cell being edited still goes on to the next. Every table
// there will be; one with the property `qtkit_tab_by_cell` set before it is
// shown is as Qt has it.
void qtkit_tab_out_of_tables(QApplication &application);

#endif
