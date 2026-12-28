#include "back_checks.h"

#include "check.h"
#include "qtkit/qtkit_back_key.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_find_bar.h"

#include <QApplication>
#include <QDialog>
#include <QKeyEvent>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QPointingDevice>
#include <QTest>
#include <QVBoxLayout>
#include <QScreen>
#include <QWindow>

#include <functional>
#include <utility>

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

	qtkit_find_bar bar(&window);
	int dismissed = 0;
	QObject::connect(&bar, &qtkit_find_bar::dismissed, [&] { ++dismissed; });
	bar.begin();
	window.activateWindow();
	QTest::qWait(20);
	check(back(&window) && bar.isHidden() && dismissed == 1 && leaves == 1, "a find bar is closed, and the program stays");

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

	{
		const int before = steps;
		QDialog loose(&window);
		loose.show();
		loose.activateWindow();
		QTest::qWait(20);
		check(back(&loose) && !loose.isVisible() && loose.result() == QDialog::Rejected && steps == before && leaves == 1,
		      "one that is not modal is too, and not the page behind it");
		loose.show();
		window.activateWindow();
		QTest::qWait(20);
		deeper = true;
		check(back(&window) && loose.isVisible() && steps == before + 1, "but not while the window behind is in use");
		const int turned = steps;
		QDialog further(&loose);
		further.show();
		window.activateWindow();
		QTest::qWait(20);
		qtkit_set_in_window(true);
		check(back(&window) && !further.isVisible() && loose.isVisible() && back(&window) && !loose.isVisible() &&
		          steps == turned && leaves == 1,
		      "on a phone it is then as well, the last opened first");
		qtkit_set_in_window(false);
		loose.close();
		window.activateWindow();
		QTest::qWait(20);
	}
	{
		QMessageBox box(QMessageBox::Question, QStringLiteral("Close it?"), QStringLiteral("There is more."),
		                QMessageBox::NoButton, &window);
		QPushButton *keep = box.addButton(QStringLiteral("Keep Open"), QMessageBox::RejectRole);
		QPushButton *other = box.addButton(QStringLiteral("Close"), QMessageBox::DestructiveRole);
		box.setEscapeButton(keep);
		int clicks = 0;
		QObject::connect(keep, &QPushButton::clicked, [&] { ++clicks; });
		box.open();
		QTest::qWait(20);
		check(back(&box) && !box.isVisible() && clicks == 1 && box.clickedButton() == keep && leaves == 1,
		      "a question is answered with its escape button");
		// Two that are neither Cancel nor a way out: Escape does nothing.
		QMessageBox must(QMessageBox::Question, QStringLiteral("Which?"), QStringLiteral("One of them."),
		                 QMessageBox::NoButton, &window);
		must.addButton(QStringLiteral("This"), QMessageBox::AcceptRole);
		must.addButton(QStringLiteral("That"), QMessageBox::AcceptRole);
		must.open();
		QTest::qWait(20);
		check(back(&must) && must.isVisible() && leaves == 1, "and one that has none stays, as for Escape");
		must.done(0);
		(void)other;
	}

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
	const QPoint edge = window.screen()->geometry().topLeft() + QPoint(2, 100);
	const auto swipe = [&](QEvent::Type ends, const QPoint &from, int across) {
		menu.popup(window.mapToGlobal(QPoint(10, 10)));
		QTest::qWait(20);
		const auto at = [](QEventPoint::State state, const QPoint &where) {
			return QList<QEventPoint>{ QEventPoint(1, state, where, where) };
		};
		QTouchEvent begins(QEvent::TouchBegin, screen, Qt::NoModifier, at(QEventPoint::Pressed, from));
		QTouchEvent over(ends, screen, Qt::NoModifier, at(QEventPoint::Released, from + QPoint(across, 0)));
		QApplication::sendEvent(window.windowHandle(), &begins);
		menu.close();
		QApplication::sendEvent(window.windowHandle(), &over);
	};
	swipe(QEvent::TouchCancel, edge, 200);
	check(back(&window) && leaves == 2, "a swipe that closed a menu has done its work");
	// Of a swipe that begins behind a dialog the cancel comes alone.
	QTouchEvent alone(QEvent::TouchCancel, screen);
	QApplication::sendEvent(window.windowHandle(), &alone);
	check(!back(&window) && leaves == 3, "once, and the next is another");
	swipe(QEvent::TouchEnd, edge, 200);
	QTest::qWait(600);
	check(back(&window) && leaves == 3, "and where Android says the finger lifted, however late the Back is");
	swipe(QEvent::TouchEnd, edge, 3);
	check(!back(&window) && leaves == 4, "a tap that closed one takes no Back, at the edge");
	swipe(QEvent::TouchEnd, edge + QPoint(150, 0), 100);
	check(!back(&window) && leaves == 5, "nor does a finger from anywhere else");
	// The Back heard while the menu is still closing.
	class in_between : public QObject {
	public:
		std::function<void()> act;

	protected:
		bool eventFilter(QObject *watched, QEvent *event) override
		{
			if (watched->isWindowType() && event->type() == QEvent::Hide && act)
				std::exchange(act, nullptr)();
			return false;
		}
	} early;
	bool taken = false;
	early.act = [&] {
		QTouchEvent over(QEvent::TouchCancel, screen);
		QApplication::sendEvent(window.windowHandle(), &over);
		taken = back(&window);
	};
	application.installEventFilter(&early);
	swipe(QEvent::TouchCancel, edge, 200);
	application.removeEventFilter(&early);
	check(taken && leaves == 5, "nor is a Back another that comes before the menu has gone");
	QTest::qWait(1600);
	leaves = 4;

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
