// qtkit_file_list.h -- files listed without one of them opened (project.md,
// *Files listed*).

#ifndef QTKIT_FILE_LIST_H
#define QTKIT_FILE_LIST_H

class QAbstractFileIconProvider;
class QApplication;

// Qt's own file dialog, which is what a desktop without one gets, reads the
// start of every file it lists whose name does not say what it is, for its icon
// and its type. That is slow in a folder that is large or far away; and closing
// a file ends every POSIX lock the program holds on it, so that looking into the
// folder with its own SQLite database took the database's locks away. From this
// call on the dialog goes by the names. Called once, in main(). An icon provider
// that the program gives a dialog is the one it has.
void qtkit_list_files_by_name(QApplication &application);

// What it goes by, for a QFileSystemModel of the program's own. Asked for on the
// main thread, and there for good.
QAbstractFileIconProvider *qtkit_icons_by_name();

#endif
