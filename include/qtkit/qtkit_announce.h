// qtkit_announce.h -- what a window says of itself, said to a screen reader
// too (project.md, *Read out*).

#ifndef QTKIT_ANNOUNCE_H
#define QTKIT_ANNOUNCE_H

#include <QString>

class QLabel;
class QObject;

// Said once, now, by whichever screen reader is running: what has just
// happened, as somebody who sees the window sees it. `of` is what it is said
// of. Not QAccessible::Alert, which Qt passes on to none of them.
void qtkit_announce(QObject *of, const QString &words);

// A line a program answers on: its words are said as they change, once they
// have stood still, so that of a progress only where it stops is heard. A line
// nobody can see says nothing.
void qtkit_announce_changes(QLabel *line);

#endif
