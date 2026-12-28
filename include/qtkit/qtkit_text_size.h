// qtkit_text_size.h -- the text as large as the phone's owner set it
// (project.md, *The size of the text*).
//
// Android's "Font size" is for whoever cannot read the usual one, and Qt does
// not follow it: every other program's text grows and a Qt program's stays.

#ifndef QTKIT_TEXT_SIZE_H
#define QTKIT_TEXT_SIZE_H

#include <QtGlobal>

class QApplication;
class QWidget;

// What the owner chose: 1 is the usual size, and the answer where there is no
// such choice. A desktop's is its fonts' own size.
qreal qtkit_system_text_scale();

// Follows it, now and each time the program comes back to the front, which is
// where a person comes from who has changed it. Called in main() before the
// first window, and after whatever else sets the application's font. With
// `follow` false, for a program that lets its user choose, the text goes back
// to its usual size.
void qtkit_follow_text_size(QApplication &application, bool follow = true);

// Every font the program has, `scale` times its usual size -- of that and not
// of now, so that scales do not multiply, nor with the one that is in Qt's
// fonts already where the program was first started at a large size: the
// application's, each class's own, and that of each widget given one, so a
// title stays larger than what it heads. What a list's item or a document
// was given is its own, and stays. In a program that follows the system's it
// stands until that is changed.
void qtkit_set_text_scale(qreal scale);
qreal qtkit_text_scale();

// `widget`'s font is a fact and no part of the interface, such as a sample of
// a font at the size chosen for it: left as it is.
void qtkit_keep_font_size(QWidget *widget, bool keep = true);

#endif
