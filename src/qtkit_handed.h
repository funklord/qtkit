// qtkit_handed.h -- the parts of qtkit_opened.cpp that need no Android, for
// the suite.

#ifndef QTKIT_HANDED_H
#define QTKIT_HANDED_H

#include "qtkit/qtkit_opened.h"

// One hand-over, for whoever hears them, now or later. From any thread; waits
// for none.
void qtkit_hand_over(const qtkit_opened &given);

// Whether a path, its links followed, is in the storage that apps share, and
// not in what is `package`'s own there.
bool qtkit_path_is_shared(const QString &path, const QString &package);

// A name another app gave, as a file here may have it.
QString qtkit_name_without_folder(QString name);

#endif
