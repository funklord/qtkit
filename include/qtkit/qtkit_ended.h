// qtkit_ended.h -- how the program ended before, as Android has it (project.md,
// *How it ended before*).

#ifndef QTKIT_ENDED_H
#define QTKIT_ENDED_H

#include <QByteArray>
#include <QDateTime>
#include <QList>
#include <QString>

struct qtkit_ended {
	QDateTime at;
	QString how;     // "crash", "hang", "low-memory", "closed", ...
	QString line;    // all Android says of it, for a log
	QByteArray trace; // of a hang, and from Android 12 of a crash; 8 MB at the most
};

// The ends since `since`, oldest first. A program that was killed has written
// nothing of it, and on a phone its log is the only one there is to read: so at
// each start this is written to that, and the last one's time kept for the next.
// Nothing before Android 11, and elsewhere.
QList<qtkit_ended> qtkit_ends_since(const QDateTime &since);

#endif
