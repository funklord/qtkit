// qtkit_plain.h -- words shown as they are written (project.md, *Words as
// written*).
//
// Qt reads a label's or a tooltip's text as rich text where it merely looks
// like it, so whoever names a file, a contact or a page styles the line that
// quotes it: "<b>ours</b>.txt" is shown as a bold "ours.txt", and a name may
// take lines of its own or bring a picture.

#ifndef QTKIT_PLAIN_H
#define QTKIT_PLAIN_H

#include <QString>

class QApplication;
class QWidget;

// Called once, in main(), before the first window. From then on rich text is
// what a program asks for and not what Qt guesses:
//
// - a QLabel is plain unless its format was set, to Qt::RichText say, before
//   it was shown;
// - a tooltip of a widget, of a list's item and of a tab is shown as written
//   unless it was given with qtkit_set_rich_tip(). One that has been through
//   qtkit_plain_tip() already is not escaped twice.
//
// A QMessageBox's text goes on as before, since its about() is rich without
// saying so: set its textFormat, or use qtkit_show_message().
void qtkit_show_words_as_written(QApplication &application);

// `html` as the tooltip of `widget`, styled, with the call above.
void qtkit_set_rich_tip(QWidget *widget, const QString &html);

// `text` as a tooltip that shows every character of it and breaks its lines,
// for one put up by hand with QToolTip::showText().
QString qtkit_plain_tip(const QString &text);

#endif
