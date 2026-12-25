// qtkit_secret.h -- a password or a key that is copied, and one that is shown
// as it is typed (project.md, *Secrets*).

#ifndef QTKIT_SECRET_H
#define QTKIT_SECRET_H

#include <QString>

class QLineEdit;
class QToolButton;

// `text` on the clipboard for `ms` and no longer, unless something else has
// been copied since. Marked as a secret, for the programs that keep a history
// of what was copied, Klipper, KeePassXC and their like, and for Android, which
// else shows it on the screen as it is copied. Android lets nobody look at the
// clipboard from behind, so there it goes as the program is next in front.
void qtkit_copy_secret(const QString &text, int ms = 30000);

// A button that shows what is in the password field `field` for as long as it
// is pressed in, to go beside it. A phone's keyboard, which learns the words of
// a field that is not a password's, is still told that this one is.
QToolButton *qtkit_show_button(QLineEdit *field);

#endif
