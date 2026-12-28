// qtkit_single_instance.h -- one copy of a program to a desktop, and a second
// launch that brings it forward (project.md, *One copy of a program*).
//
//     qtkit_single_instance one(QStringLiteral("dirigent-gui"));
//     if (one.claim({ file }) == qtkit_single_instance::outcome::another)
//         return 0;
//     main_window window;
//     one.on_asked([&](const QStringList &words) {
//         qtkit_bring_forward(&window);
//         ...
//     });
//
// For what a person sees twice: two icons in the panel, two windows. Not for
// files that two writers would ruin: a copy in a container or on another
// display is not seen from here, and a lock in the files' own directory is
// what keeps those.

#ifndef QTKIT_SINGLE_INSTANCE_H
#define QTKIT_SINGLE_INSTANCE_H

#include <QByteArray>
#include <QList>
#include <QObject>
#include <QStringList>

#include <functional>

class QSocketNotifier;
class QWidget;

class qtkit_single_instance : public QObject {
public:
	// `program` names it among this user's programs on this display.
	explicit qtkit_single_instance(const QString &program, QObject *parent = nullptr);
	~qtkit_single_instance() override;

	enum class outcome {
		first,   // this one, and a later one will ask it
		another, // there is one, and it has been asked: end here
		alone,   // nothing could be claimed: go on, and say nothing
	};
	// Claims the name, or hands `words` to the copy that has it: files or
	// addresses to open, or none for its window alone. With `ask` false that
	// copy is only looked for, as at a login, where none wants a window.
	outcome claim(const QStringList &words = {}, bool ask = true);

	// Whether `another` took the words, which claim() waits some seconds to
	// hear. False where it has stopped answering, and somebody may want to be
	// told that nothing will open.
	bool handed_over() const { return m_handed_over; }

	// What to do with a later copy's words, those included that came before
	// this was called, while the window was being made.
	void on_asked(std::function<void(const QStringList &)> asked);

private:
	bool listen_on(const QByteArray &name);
	void answer();

	QByteArray m_name;
	int m_held = -1;
	bool m_handed_over = false;
	QSocketNotifier *m_waiting = nullptr;
	std::function<void(const QStringList &)> m_asked;
	QList<QStringList> m_early;
};

// `window` shown, out of the panel's corner and over the others, as large as
// it was: showNormal() would make a maximised one small.
void qtkit_bring_forward(QWidget *window);

#endif
