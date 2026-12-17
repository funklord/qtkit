// qtkit_back_key.h -- a phone's Back closes what is open and nothing else
// (project.md, *Back*).
//
// Qt does nothing with the key in a Widgets program: a dialog ignores it,
// and a Back nobody took sends the program away with the dialog still up. A
// menu closes at the press, and its release then does the same.

#ifndef QTKIT_BACK_KEY_H
#define QTKIT_BACK_KEY_H

#include <QDeadlineTimer>
#include <QElapsedTimer>
#include <QObject>

#include <functional>
#include <memory>

class QApplication;

// One for the application, made after it. A Back closes, the first there
// is: an open menu or drop-down, qtkit_sheet.h's as well; a dialog, as its Cancel does; what `step`
// finds to go back from; and with none of them the program is left, as any
// is. Escape is not taken, which Qt gives to dialogs by itself.
class qtkit_back_key : public QObject {
	Q_OBJECT

public:
	// The program's own way back -- a page, a folder, an open conversation --
	// asked once for each Back with nothing over the window. True where it
	// went back.
	explicit qtkit_back_key(QApplication &application, std::function<bool()> step = {});
	~qtkit_back_key() override;

#ifdef Q_OS_ANDROID
	// Has Android give Back to `java_class` ("se/vibes/hull/BackKey") and it
	// to this, rather than to Qt, which keeps Android's thread waiting for
	// the answer and stops for good where a drop-down is being opened: more
	// often than not, where Back came within 0.2 s of the tap. The
	// class is the program's, with a static take(Context) and a static
	// native void pressed(). False where it could not be had, and Qt has
	// Back as before.
	bool take_from_android(const char *java_class);
#endif

signals:
	// Back, and nothing to go back from. What leaves the program comes after.
	void leaving();

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	struct dropped_keys;
	friend struct dropped_keys;

	// Whether Back is ours, of one pressed or let go of.
	bool taken(bool press, bool repeat);
	bool went_back();
	void watch_touch(const QObject *window, const QEvent *event);
	void keep_focus();

	std::function<bool()> m_step;
	// The press under way was ours, and since when it is held.
	bool m_ours = false;
	bool m_down = false;
	QElapsedTimer m_since;
	bool m_touching = false;
	// Until when a Back is the one whose finger closed a menu on its way.
	QDeadlineTimer m_swiped;
	bool m_taken = false;
	std::unique_ptr<dropped_keys> m_dropped;
};

#endif
