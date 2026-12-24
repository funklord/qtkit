// qtkit_once.h -- a mend of the whole application is put on once, however often
// it is asked for: by qtkit_start(), and by the program's own call from before.

#ifndef QTKIT_ONCE_H
#define QTKIT_ONCE_H

#include <QCoreApplication>
#include <QVariant>

inline bool qtkit_once(QCoreApplication &application, const char *mend)
{
	if (application.property(mend).isValid())
		return false;
	application.setProperty(mend, true);
	return true;
}

#endif
