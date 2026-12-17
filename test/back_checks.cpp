#include "back_checks.h"

#include "check.h"
#include "qtkit/qtkit_back_key.h"

#include <QApplication>
#include <QDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QPointingDevice>
#include <QTest>
#include <QVBoxLayout>
#include <QWindow>

namespace {

bool send(QWidget *window, QEvent::Type type, bool repeat = false)
{
	QKeyEvent event(type, Qt::Key_Back, Qt::NoModifier, QString(), repeat);
	event.ignore();
	QApplication::sendEvent(window->windowHandle(), &event);
	return event.isAccepted();
}

// Whether a whole Back was taken: Qt leaves the program where it was not.
bool back(QWidget *window)
{
	const bool press = send(window, QEvent::KeyPress), release = send(window, QEvent::KeyRelease);
	QApplication::processEvents();
	check(press == release, "a Back is taken whole or not at all");
	return press && release;
}

}

void test_back(QApplication &application)
{
	int steps = 0, leaves = 0;
	bool deeper = false;
	qtkit_back_key *key = new qtkit_back_key(application, [&] {
		++steps;
		const bool was = deeper;
		deeper = false;
		return was;
	});
	QObject::connect(key, &qtkit_back_key::leaving, [&] { ++leaves; });
	QWidget window;
	window.resize(300, 300);
	window.show();
	QTest::qWait(20);

	check(!back(&window) && steps == 1 && leaves == 1, "with nothing open a Back leaves");
	deeper = true;
	check(back(&window) && leaves == 1, "the program's own step back does not");

	steps = 0;
	QMenu menu(&window);
	menu.addAction(QStringLiteral("one"));
	menu.popup(window.mapToGlobal(QPoint(10, 10)));
	QTest::qWait(20);
	check(back(&window) && !menu.isVisible() && steps == 0 && leaves == 1,
	      "a menu is closed, release and all, and nothing behind it hears");

	QDialog dialog(&window);
	dialog.setModal(true);
	int result = -1;
	QObject::connect(&dialog, &QDialog::finished, [&](int how) { result = how; });
	dialog.show();
	QTest::qWait(20);
	check(back(&dialog) && !dialog.isVisible() && result == QDialog::Rejected && leaves == 1,
	      "a dialog is cancelled");

	// Held, and sent twice over.
	dialog.show();
	QTest::qWait(20);
	send(&dialog, QEvent::KeyPress);
	check(send(&window, QEvent::KeyPress, true) && send(&window, QEvent::KeyPress) &&
	          send(&window, QEvent::KeyRelease) && send(&window, QEvent::KeyRelease) && leaves == 1,
	      "held down or come twice, one Back closes one thing");
	check(!back(&window) && leaves == 2, "and the next is another");

	// A swipe from the edge: its finger beside the menu closes it, and
	// Android then takes the finger and says Back.
	QPointingDevice *screen = QTest::createTouchDevice();
	const auto swipe = [&](QEvent::Type ends) {
		menu.popup(window.mapToGlobal(QPoint(10, 10)));
		QTest::qWait(20);
		QTouchEvent begins(QEvent::TouchBegin, screen), over(ends, screen);
		QApplication::sendEvent(window.windowHandle(), &begins);
		menu.close();
		QApplication::sendEvent(window.windowHandle(), &over);
	};
	swipe(QEvent::TouchCancel);
	check(back(&window) && leaves == 2, "a swipe that closed a menu has done its work");
	check(!back(&window) && leaves == 3, "once");
	swipe(QEvent::TouchEnd);
	QTest::qWait(500);
	check(!back(&window) && leaves == 4, "and a tap that closed one takes no Back half a second later");

	dialog.show();
	QTest::qWait(20);
	window.activateWindow();
	QTest::qWait(50);
	check(QGuiApplication::focusWindow() == dialog.windowHandle(),
	      "a tap beside a dialog does not take the keys from it");
	dialog.close();

	// Android's thread busy between a press and its copy.
	steps = 0;
	deeper = true;
	(void)send(&window, QEvent::KeyPress);
	QTest::qWait(600);
	check(send(&window, QEvent::KeyPress) && send(&window, QEvent::KeyRelease) &&
	          send(&window, QEvent::KeyRelease) && steps == 1 && leaves == 4,
	      "a press that comes twice over half a second is one Back");

	// The release heard while its press is still closing something.
	bool inner = false;
	QDialog other(&window);
	other.setModal(true);
	QObject::connect(&other, &QDialog::finished, [&] { inner = send(&window, QEvent::KeyRelease); });
	other.show();
	QTest::qWait(20);
	check(send(&other, QEvent::KeyPress) && inner && steps == 1 && leaves == 4,
	      "a release that comes as the dialog closes is of the same Back");
	deeper = true;
	check(back(&window) && steps == 2 && leaves == 4, "and the next, at once, is another");
	delete key;
}
