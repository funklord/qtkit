// qtkit_opened.h -- what another Android app hands over to this one, by "Open
// with" or by sharing (project.md, *Handed over*).
//
//     qtkit_on_opened(&window, [&](const qtkit_opened &given) {
//         for (const qtkit_opened_file &file : given.files)
//             window.open(file.address, file.name);
//         ...
//     });
//
// On a desktop nothing comes: there a file is a word of the command line, and
// one opened while the program runs is a later copy's, which
// qtkit_single_instance hands to the first.
//
// Any app may hand over anything, so a file or a link is a suggestion and not
// the person's word. Which kinds come is the manifest's to say (README.md).

#ifndef QTKIT_OPENED_H
#define QTKIT_OPENED_H

#include <QList>
#include <QString>

#include <functional>

class QObject;

struct qtkit_opened_file {
	// Its path where it has one that can be read, which stays the same however
	// it is handed over; else its content: address, for qtkit_open_picked().
	// The right to read an address ends with the program's activity and is not
	// there at the next start: what is wanted later is copied now, and of
	// several each is opened before the first is copied.
	QString address;
	QString name; // what the person knows it as, with no directory in it
	QString type; // its MIME type as told, or nothing
};

struct qtkit_opened {
	QString text; // shared
	QString link; // to be opened, and no file: https:, magnet:, ssh:
	QList<qtkit_opened_file> files;
};

// `hear` has each hand-over once, on the application's thread, for as long as
// `context` is there: those too that came before this was called, the one that
// started the program among them. The last to ask is the one that hears.
void qtkit_on_opened(QObject *context, std::function<void(const qtkit_opened &)> hear);

#endif
