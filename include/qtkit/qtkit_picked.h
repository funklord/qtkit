// qtkit_picked.h -- a file a person picked, opened (project.md, *A picked
// file*).

#ifndef QTKIT_PICKED_H
#define QTKIT_PICKED_H

#include <QIODevice>
#include <QString>

class QFile;

// Opens `file` as QFile::open() does, and where that fails for what Android's
// own dialog gave, a content:// name, through Android. Qt writes such a name
// anew before it opens it, and one with brackets then names nothing it was
// let at: "notes (1).txt", as Android calls the second of a name, could not be
// read and was saved with nothing in it. For every name out of a QFileDialog,
// read or written; elsewhere than on Android it is QFile::open(). Read until
// read() gives 0: a file in a cloud has no size, and atEnd() is true of it
// before its first byte.
bool qtkit_open_picked(QFile &file, QIODevice::OpenMode mode);

// What the person knows a picked file as: its provider's name for it, which is
// not in its address, and a path's last part. For showing and for a copy's
// name; the address is what opens it.
QString qtkit_picked_name(const QString &picked);

#endif
