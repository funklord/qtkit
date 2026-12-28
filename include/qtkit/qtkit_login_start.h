// qtkit_login_start.h -- whether a program starts with its person's login
// (project.md, *Starting at the login*).
//
// The choice is kept where the desktop keeps it, one file in
// ~/.config/autostart, and nowhere else: a copy in the program's own settings
// is the one that goes stale when the desktop's dialog turns it off.

#ifndef QTKIT_LOGIN_START_H
#define QTKIT_LOGIN_START_H

#include <QString>
#include <QStringList>

struct qtkit_login_entry {
	// The file's name without .desktop, such as "se.vibes.dirigent".
	QString id;
	// What the desktop's list of such programs shows.
	QString name, comment, icon;
	// Those of a start at the login: none wants a window then.
	QStringList arguments;
};

QString qtkit_login_start_path(const QString &id);

// Not there is no, as is one the desktop's own dialog has turned off.
bool qtkit_starts_with_login(const QString &id);

// Whether anybody has chosen yet, here or in the desktop's dialog, for a
// program that offers it once.
bool qtkit_login_start_answered(const QString &id);

// This program, at each login from now on or no more. It is named as it was
// started: by its name where that finds it, which outlives an update, and by
// its place where it is not installed. A no is written down as the desktop's
// dialog writes one, so that it is an answer. False where the file could not be
// written, with the reason in `why`.
bool qtkit_start_with_login(const qtkit_login_entry &entry, bool on, QString *why = nullptr);

// `argument` as an Exec= line has it, for an entry of a program's own.
QString qtkit_exec_argument(const QString &argument);

#endif
