#include "page_checks.h"

#include "check.h"
#include "qtkit/qtkit_announce.h"
#include "qtkit/qtkit_button.h"
#include "qtkit/qtkit_find_bar.h"
#include "qtkit/qtkit_focus.h"
#include "qtkit/qtkit_list.h"
#include "qtkit/qtkit_navigation.h"
#include "qtkit/qtkit_notice.h"
#include "qtkit/qtkit_refill.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_style.h"
#include "qtkit/qtkit_wait_bar.h"

#include <memory>
#include <QAccessible>
#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFocusFrame>
#include <QHelpEvent>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMimeData>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QTabBar>
#include <QTabWidget>
#include <QTableWidget>
#include <QTest>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWhatsThis>

#include <cstdio>
#include <functional>

namespace {

QStringList announced;

// Qt has a screen reader's part played by this. An alert counts for nothing,
// as it does on Linux and Android.
void hear(QAccessibleEvent *event)
{
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
	if (event->type() == QAccessible::Announcement)
		announced << static_cast<QAccessibleAnnouncementEvent *>(event)->message();
#else
	if (event->type() == QAccessible::Alert)
		announced << event->accessibleInterface()->text(QAccessible::Name);
#endif
}

void test_announce()
{
	const QAccessible::UpdateHandler before = QAccessible::installUpdateHandler(hear);
	announced.clear();
	{
		QWidget host;
		QVBoxLayout column(&host);
		QLabel *line = new QLabel(QStringLiteral("Ready"));
		qtkit_notice_bar *bar = new qtkit_notice_bar;
		column.addWidget(line);
		column.addWidget(bar);
		qtkit_announce_changes(line);
		qtkit_announce_changes(line);
		line->setAccessibleName(QStringLiteral("Status"));
		host.show();
		QTest::qWait(600);
		check(announced.isEmpty(), "what stood there already is not news");
		bar->say(QStringLiteral("Saved"));
		check(announced == QStringList{ QStringLiteral("Saved") }, "a notice is read out");
		announced.clear();
		for (int part = 1; part <= 5; ++part) {
			line->setText(QStringLiteral("%1 of 5").arg(part));
			QTest::qWait(30);
		}
		check(announced.isEmpty(), "a progress is not read out at each step");
		QTest::qWait(700);
		check(announced == QStringList{ QStringLiteral("5 of 5") }, "but where it stops, and once");
		announced.clear();
		line->setText(QStringLiteral("Trying"));
		QTest::qWait(30);
		line->setText(QStringLiteral("5 of 5"));
		QTest::qWait(700);
		check(announced == QStringList{ QStringLiteral("5 of 5") }, "the same answer to another try is said again");
		announced.clear();
		line->setText(QStringLiteral("<b>No</b> answer"));
		QTest::qWait(700);
		check(announced == QStringList{ QStringLiteral("No answer") }, "a rich text without its marks");
		announced.clear();
		line->hide();
		line->setText(QStringLiteral("unseen"));
		QTest::qWait(600);
		check(announced.isEmpty(), "a line nobody sees says nothing");
	}
	QAccessible::installUpdateHandler(before);
}

void test_notice()
{
	QWidget host;
	QVBoxLayout column(&host);
	qtkit_notice_bar *bar = new qtkit_notice_bar;
	column.addWidget(bar);
	column.addStretch();
	host.resize(360, 500);
	host.show();
	check(bar->isHidden(), "nothing said, nothing shown");
	QStringList log;
	QObject::connect(bar, &qtkit_notice_bar::said, [&](const QString &text) { log << text; });

	QPushButton page(QStringLiteral("on the page"));
	column.addWidget(&page);
	bar->offer(QStringLiteral("Sure?"), { { QStringLiteral("Remove"), [] {} }, { QStringLiteral("Keep"), [] {} } });
	host.activateWindow();
	QTest::qWait(20);
	page.setFocus();
	QStringList round;
	for (int step = 0; step < 3; ++step) {
		QTest::keyClick(host.focusWidget(), Qt::Key_Tab);
		if (const QPushButton *button = qobject_cast<QPushButton *>(host.focusWidget()))
			round << button->text();
	}
	check(round == QStringList{ QStringLiteral("Remove"), QStringLiteral("Keep"), QStringLiteral("Dismiss") },
	      "Tab goes to its actions and then to Dismiss, and not round the page");
	QLineEdit next_one;
	column.addWidget(&next_one);
	next_one.show();
	next_one.setFocus();
	bar->findChild<QPushButton *>(QStringLiteral("notice_action_0"))->setFocus(Qt::MouseFocusReason);
	QTest::keyClick(host.focusWidget(), Qt::Key_Space);
	check(host.focusWidget() == &next_one, "an action pressed, the focus is back where it was");
	bar->offer(QStringLiteral("Gone."), { { QStringLiteral("Undo"), [] {} } });
	next_one.setFocus();
	bar->findChild<QPushButton *>(QStringLiteral("notice_action_0"))->setFocus(Qt::MouseFocusReason);
	QLineEdit elsewhere;
	elsewhere.show();
	elsewhere.activateWindow();
	QTest::qWait(50);
	host.activateWindow();
	QTest::qWait(50);
	QTest::keyClick(host.focusWidget(), Qt::Key_Space);
	check(host.focusWidget() == &next_one, "also with another window used in between");
	page.setParent(nullptr);
	bar->clear();

	bar->say(QStringLiteral("Saved to <b>disk</b>"));
	check(bar->isVisible() && log == QStringList{ QStringLiteral("Saved to <b>disk</b>") }, "said, and told");
	check(bar->findChild<QLabel *>(QStringLiteral("notice_text"))->textFormat() == Qt::PlainText,
	      "as the words it is");
	bar->say_from_refresh(QString());
	check(bar->isVisible(), "a refresh with nothing to say leaves the answer to a person's act");
	bar->say_from_refresh(QStringLiteral("no answer from the server"));
	check(log.size() == 1, "its own words are nobody's act");
	announced.clear();
	const QAccessible::UpdateHandler before = QAccessible::installUpdateHandler(hear);
	bar->say_from_refresh(QStringLiteral("no answer from the server"));
	check(announced.isEmpty(), "said at each poll, it is read out once");
	bar->say_from_refresh(QString());
	check(bar->text() == QLatin1String("Saved to <b>disk</b>") && bar->isVisible() && announced.isEmpty(),
	      "and it clears what it said itself, with the answer it was over back");
	QAccessible::installUpdateHandler(before);
	bar->say_from_refresh(QStringLiteral("no answer from the server"));
	bar->clear();
	check(bar->isHidden(), "Dismiss puts both away");
	bar->say_from_refresh(QStringLiteral("gone again"));
	bar->say_from_refresh(QString());
	check(bar->isHidden(), "and nothing comes back");
	bar->offer(QStringLiteral("Sure?"), { { QStringLiteral("Remove"), [] {} } });
	bar->say_from_refresh(QStringLiteral("no answer from the server"));
	check(bar->offering() && bar->text() == QLatin1String("Sure?"), "a question is not taken away by a refresh");
	bar->clear();
	check(!bar->offering() && bar->text() == QLatin1String("no answer from the server"), "which is said after it");
	bar->say_from_refresh(QString());
	check(bar->isHidden(), "and cleared by the next");

	int first = 0, second = 0;
	const QString question = QStringLiteral(
	    "This removes everything this device holds -- its identity and keys, contacts, messages, "
	    "notes and library files -- and stops the daemon. It cannot be undone.");
	const auto back_up = [&] {
		++first;
		bar->say(QStringLiteral("backed up"));
	};
	bar->offer(question, { { QStringLiteral("Back Up First..."), back_up },
	                       { QStringLiteral("Discard Everything"), [&] { ++second; } } });
	QTest::qWait(50);
	const auto buttons = [&] {
		QList<QPushButton *> shown;
		for (QPushButton *button : bar->findChildren<QPushButton *>())
			if (button->isVisible())
				shown << button;
		return shown;
	};
	bool inside = buttons().size() == 3;
	for (const QPushButton *button : buttons())
		inside = inside && QRect(QPoint(), host.size()).contains(
		                       QRect(button->mapTo(&host, QPoint()), button->size()));
	const QLabel *text = bar->findChild<QLabel *>(QStringLiteral("notice_text"));
	check(inside && host.width() == 360 && text->width() > 360 * 3 / 4 &&
	          text->height() >= text->heightForWidth(text->width()),
	      "two long actions fit a phone, with the question whole");
	bar->findChild<QPushButton *>(QStringLiteral("notice_action_0"))->click();
	check(first == 1 && bar->isVisible() && bar->text() == QLatin1String("backed up") && !bar->offering(),
	      "an action's own answer stands");
	QTest::qWait(20);
	check(buttons().size() == 1, "its buttons gone");
	bar->offer(question, { { QStringLiteral("Discard"), [&] { ++second; } } });
	bar->findChild<QPushButton *>(QStringLiteral("notice_dismiss"))->click();
	check(second == 0 && bar->isHidden(), "Dismiss is No");

	const QPushButton *dismiss = bar->findChild<QPushButton *>(QStringLiteral("notice_dismiss"));
	const auto at = [bar](const QWidget *widget) {
		return QRect(widget->mapTo(bar, QPoint()), widget->size());
	};
	const auto beside = [&] {
		return at(dismiss).left() > at(text).right() && bar->rect().contains(at(dismiss)) &&
		       at(dismiss).center().y() > at(text).top() && at(dismiss).center().y() < at(text).bottom();
	};
	const auto under = [&] { return at(dismiss).top() >= at(text).bottom() && bar->rect().contains(at(dismiss)); };
	host.resize(900, 500);
	bar->offer(QStringLiteral("kitchen let tablet in as a device of yours"), { { QStringLiteral("Show it"), [] {} } });
	(void)QTest::qWaitFor(beside, 3000);
	check(beside() && bar->height() < 2 * dismiss->height(), "a short one in a wide window is one line");
	bar->say(QStringLiteral("one\ntwo"));
	(void)QTest::qWaitFor(under, 3000);
	check(under(), "two lines of text have the buttons under them");
	bar->say(question + question);
	const auto whole = [&] { return under() && text->height() >= text->heightForWidth(text->width()); };
	(void)QTest::qWaitFor(whole, 3000);
	check(whole(), "as has one too long for it");
	bar->say(QStringLiteral("kitchen let tablet in as a device of yours"));
	(void)QTest::qWaitFor(beside, 3000);
	check(beside(), "and a short one after it is one line again");
	const QFont plain = bar->font();
	QFont large = plain;
	large.setPixelSize(40);
	bar->setFont(large);
	(void)QTest::qWaitFor(under, 3000);
	check(under(), "until the font grows past the width");
	bar->setFont(plain);
	(void)QTest::qWaitFor(beside, 3000);
	check(beside(), "and back");
	host.resize(250, 500);
	(void)QTest::qWaitFor([&] { return under() && host.width() == 250; }, 3000);
	check(under() && host.width() == 250, "under it in a window made narrow");
	bar->say(QStringLiteral("Saved"));
	host.resize(400, 500);
	(void)QTest::qWaitFor(beside, 3000);
	const int least = bar->minimumSizeHint().width();
	const bool one_line = beside();
	host.resize(host.minimumSizeHint());
	(void)QTest::qWaitFor(under, 3000);
	check(one_line && under() && bar->width() < text->sizeHint().width() + dismiss->width() && bar->width() >= least,
	      "which one word does not keep wide");
}

void test_find()
{
	QWidget host;
	QVBoxLayout column(&host);
	qtkit_find_bar bar;
	column.addWidget(&bar);
	host.resize(320, 100);
	host.show();
	host.activateWindow();
	QStringList said;
	int closed = 0;
	QObject::connect(&bar, &qtkit_find_bar::search, [&](const QString &text, bool forward, bool anew) {
		said << text + (forward ? ">" : "<") + (anew ? "!" : "");
	});
	QObject::connect(&bar, &qtkit_find_bar::dismissed, [&] { ++closed; });
	check(bar.isHidden(), "a find bar is hidden until it is asked for");
	bar.begin();
	QApplication::processEvents();
	QLineEdit *field = bar.findChild<QLineEdit *>(QStringLiteral("find_field"));
	const QLabel *count = bar.findChild<QLabel *>(QStringLiteral("find_count"));
	check(field->hasFocus() && said.isEmpty(), "then it has the keyboard, and looks for nothing yet");
	QTest::keyClicks(field, QStringLiteral("ab"));
	QTest::qWait(50);
	const int before = count->width();
	bar.set_result(1, 12);
	(void)QTest::qWaitFor([&] { return count->width() != before; }, 300);
	QTest::keyClick(field, Qt::Key_Return);
	QTest::keyClick(field, Qt::Key_Enter, Qt::ShiftModifier);
	bar.findChild<QToolButton *>(QStringLiteral("find_next"))->click();
	bar.findChild<QToolButton *>(QStringLiteral("find_previous"))->click();
	check(said == QStringList({ "a>!", "ab>!", "ab>", "ab<", "ab>", "ab<" }),
	      "each letter looks anew; Return and the buttons go on and back");
	check(count->text() == QLatin1String("1 of 12") && count->width() == before && field->width() > 100,
	      "the count moves nothing, with room for the words on a phone");
	bar.set_result(0, 0);
	check(count->text() == QLatin1String("No matches"), "none is said");
	said.clear();
	bar.offer_case();
	bar.findChild<QToolButton *>(QStringLiteral("find_case"))->click();
	check(said == QStringList{ "ab>!" } && bar.case_matters(), "capitals made to count look anew");
	QTest::keyClick(field, Qt::Key_Escape);
	check(closed == 1 && bar.isHidden(), "Escape closes it");
	said.clear();
	bar.begin();
	check(said == QStringList{ "ab>!" } && field->selectedText() == QLatin1String("ab"),
	      "and the next time the same is looked for, to be typed over");
	field->clear();
	bar.set_result(0, 0);
	check(count->text().isEmpty(), "with nothing typed nothing is said");
}

// Under whatever style the program has, its own as well.
void test_find_by_finger()
{
	QWidget host;
	QVBoxLayout column(&host);
	qtkit_find_bar bar;
	column.addWidget(&bar);
	column.addStretch();
	bar.setStyleSheet(QStringLiteral("QToolButton { padding: 0px }"));
	bar.offer_case();
	host.resize(360, 200);
	host.show();
	bar.begin();
	QApplication::processEvents();
	const auto lowest = [&] {
		int least = 1000;
		for (const QWidget *each : bar.findChildren<QToolButton *>(Qt::FindDirectChildrenOnly))
			least = qMin(least, each->height());
		return qMin(least, bar.findChild<QLineEdit *>(QStringLiteral("find_field"))->height());
	};
	const int by_mouse = lowest();
	qtkit_set_finger(1);
	qtkit_set_touch(true);
	check(QTest::qWaitFor([&] { return lowest() >= qtkit_style::k_target; }, 3000), "a finger finds each part of a find bar");
	check(bar.findChild<QLineEdit *>(QStringLiteral("find_field"))->width() >= 80 && host.width() == 360,
	      "with room for the words on a phone");
	qtkit_set_touch(false);
	qtkit_set_finger(-1);
	check(by_mouse < qtkit_style::k_target && QTest::qWaitFor([&] { return lowest() == by_mouse; }, 3000),
	      "and under a mouse it is as low as it was");
}

void test_wait()
{
	QWidget host;
	QVBoxLayout column(&host);
	qtkit_wait_bar *bar = new qtkit_wait_bar;
	column.addWidget(bar);
	column.addStretch();
	host.show();
	const auto moves = [&] { return bar->isVisible() && bar->minimum() == 0 && bar->maximum() == 0; };
	check(bar->isHidden(), "a wait bar is hidden while nothing is waited for");
	bar->busy();
	QApplication::processEvents();
	check(moves() && bar->height() == bar->fontMetrics().height(), "moving, a line high, with nothing to count");
	bar->counted(3, 12);
	check(bar->isVisible() && bar->maximum() == 12 && bar->value() == 3, "counted where something can be");
	bar->counted(qint64(3) << 32, qint64(4) << 32);
	check(bar->value() * 4 == bar->maximum() * 3, "and past what a bar can hold");
	bar->counted(20, 12);
	check(bar->value() == 12, "more than all is all");
	bar->counted(5, 0);
	check(moves(), "of no known number it moves");
	bar->timed(600);
	check(QTest::qWaitFor([&] { return bar->maximum() == 600 && bar->value() > 0; }, 500), "by the time expected it fills");
	check(QTest::qWaitFor(moves, 3000), "and past that it moves");
	bar->timed(600);
	bar->done();
	QTest::qWait(900);
	check(bar->isHidden(), "done, it stays hidden");
	bar->follow(QStringLiteral("Asking..."));
	const bool asked = moves();
	bar->follow(QStringLiteral("Asked"));
	check(asked && bar->isHidden(), "it follows a status that says it waits");
}

void test_strip()
{
	QWidget host;
	QTabWidget tabs;
	for (const char *name : { "Files", "Library", "Notes", "Transfers", "Stickers", "Objects", "Search",
	                          "Music", "Photos", "Agenda" })
		tabs.addTab(new QWidget, QString::fromLatin1(name));
	QVBoxLayout column(&host);
	column.setContentsMargins(0, 0, 0, 0);
	qtkit_tab_strip *strip = qtkit_tab_strip::in_place_of(&tabs);
	column.addWidget(strip);
	column.addWidget(&tabs);
	host.resize(320, 400);
	host.show();
	QTest::qWait(50);
	QScrollBar *bar = strip->findChild<QScrollArea *>()->horizontalScrollBar();
	check(!tabs.tabBar()->isVisible() && strip->count() == 10 && strip->scrolls() && host.width() == 320,
	      "ten tabs do not set the window's width");
	bool whole = true;
	for (const QToolButton *tab : strip->findChildren<QToolButton *>())
		if (!tab->text().isEmpty())
			whole = whole && tab->width() >= tab->fontMetrics().horizontalAdvance(tab->text());
	check(whole, "and each has its name whole");
	const auto in_sight = [&](int index) {
		for (const QToolButton *tab : strip->findChildren<QToolButton *>())
			if (tab->text() == strip->tab_text(index)) {
				const int left = tab->mapTo(strip, QPoint()).x();
				return left >= 0 && left + tab->width() <= strip->width();
			}
		return false;
	};
	tabs.setCurrentIndex(9);
	check(strip->current_index() == 9 && in_sight(9), "the page's own change is followed, into sight");
	strip->set_current_index(0);
	check(tabs.currentIndex() == 0 && in_sight(0), "and the strip's by the page");
	check(bar->isVisible() && strip->height() >= strip->findChild<QToolButton *>()->height() + bar->height(),
	      "a mouse is shown there is more, under the tabs and not over them");
	const QPointF middle(50, 5);
	QWheelEvent wheel(middle, strip->mapToGlobal(middle), QPoint(), QPoint(0, -120), Qt::NoButton,
	                  Qt::NoModifier, Qt::NoScrollPhase, false);
	QApplication::sendEvent(strip->findChild<QScrollArea *>()->viewport(), &wheel);
	check(bar->value() > 0, "and its wheel goes along");
	const int low = strip->height();

	qtkit_set_finger(1);
	qtkit_set_touch(true);
	QTest::qWait(50);
	{
		const auto drawn = [](const char *words) {
			qtkit_tab_strip one;
			one.add_tab(QLatin1String(words));
			one.resize(200, 48);
			one.show();
			QTest::qWait(20);
			return one.grab().toImage();
		};
		check(drawn("&Cut && Paste") == drawn("Cut && Paste") && drawn("Cut && Paste") != drawn("Cut &&&& Paste"),
		      "a tab's key is not drawn as a letter, for a finger either");
	}
	check(strip->height() >= 48 && !bar->isVisible() && strip->height() > low - bar->sizeHint().height(),
	      "a finger has 48 pixels, and drags instead of a bar");
	qtkit_set_touch(false);
	qtkit_set_finger(0);
	QTest::qWait(50);
	check(strip->height() == low, "and a mouse its line again");
}

void test_bottom()
{
	// In a window, whose layout has it no wider than the window is.
	QWidget host;
	qtkit_bottom_bar &bar = *new qtkit_bottom_bar(&host);
	host.show();
	QPixmap dot(24, 24);
	dot.fill(Qt::red);
	for (int section : { 3, 0, 4 })
		bar.add_section(QIcon(dot), QStringLiteral("Connection %1").arg(section), section);
	int chosen = -1;
	QObject::connect(&bar, &qtkit_bottom_bar::section_chosen, [&](int section) { chosen = section; });
	bar.resize(700, bar.sizeHint().height());
	bar.show();
	check(bar.sizeHint().height() < 48, "under a mouse a line of icon and word");
	bar.set_current_section(4);
	check(bar.current_section() == 4 && chosen == -1, "told a section, it is lit and nothing is chosen");
	bar.button_for(0)->click();
	check(chosen == 0 && bar.current_section() == 0, "pressed, it is chosen by its own number");
	bar.set_current_section(1);
	check(bar.current_section() == -1, "a section with no button lights none");

	const auto beside = [&] { return bar.button_for(0)->toolButtonStyle() == Qt::ToolButtonTextBesideIcon; };
	check(beside() && bar.minimumSizeHint().width() < 200, "the word beside its icon where there is the width");
	bar.resize(240, bar.height());
	QTest::qWait(20);
	check(!beside() && bar.sizeHint().height() >= 64, "under it where the words would be cut");
	bar.resize(700, bar.height());
	check(beside(), "and beside it again");

	qtkit_set_finger(1);
	qtkit_set_touch(true);
	QTest::qWait(20);
	check(bar.sizeHint().height() >= 64 && bar.button_for(0)->minimumSizeHint().width() >= 48,
	      "and for a finger 64 pixels");
	bar.resize(360, 64);
	QTest::qWait(20);
	bar.set_current_section(3);
	QImage lit(bar.size(), QImage::Format_RGB32), unlit(bar.size(), QImage::Format_RGB32);
	bar.render(&lit);
	bar.set_current_section(1);
	bar.render(&unlit);
	check(lit != unlit, "the current one drawn so");
	qtkit_set_touch(false);
	qtkit_set_finger(0);
}

// How `view` looks as the keyboard comes to it by Tab, and before.
bool seen_by_tab(QWidget *view, QWidget &window, QWidget &from)
{
	const auto picture = [&] {
		QApplication::processEvents();
		return view->grab().toImage();
	};
	from.setFocus();
	const QImage without = picture();
	QTest::keyClick(&from, Qt::Key_Tab);
	return window.focusWidget() == view && picture() != without;
}

void test_focus(QApplication &application)
{
	// A theme's, or whoever ran the suite would see another colour.
	const auto tried = [](const char *what, bool wanted) {
		int bare = 0;
		for (int kind = 0; kind < 4; ++kind) {
			QWidget window;
			QVBoxLayout column(&window);
			QLineEdit from;
			column.addWidget(&from);
			QListWidget list;
			QPlainTextEdit text(QStringLiteral("words"));
			QScrollArea page;
			page.setWidget(new QLabel(QStringLiteral("a page")));
			text.setReadOnly(kind == 1);
			if (kind == 3)
				list.addItem(QStringLiteral("one"));
			// A list opened by keys marks no row until something has gone to it.
			qtkit_open_by_keys(&list, [](const QModelIndex &) {});
			QWidget *view = kind == 1 ? static_cast<QWidget *>(&text) : kind == 2 ? static_cast<QWidget *>(&page) : &list;
			column.addWidget(view);
			window.show();
			window.activateWindow();
			QTest::qWait(10);
			const bool seen = seen_by_tab(view, window, from);
			bare += seen != wanted;
			if (!wanted)
				continue;
			const QImage framed = view->grab().toImage();
			QTest::mouseClick(&from, Qt::LeftButton);
			view->setFocus();
			QApplication::processEvents();
			bare += view->grab().toImage() == framed;
		}
		check(bare == 0, what);
	};
	tried("by Qt nothing shows that a list, a read text or a page has the keyboard", false);
	qtkit_show_focus(application);
	tried("ours are framed when come to by Tab, and not by a pointer", true);

	QWidget window;
	QVBoxLayout column(&window);
	QPushButton away(QStringLiteral("Dismiss"));
	QListWidget list;
	column.addWidget(&away);
	column.addWidget(&list);
	QObject::connect(&away, &QPushButton::clicked, &away, &QWidget::hide);
	window.show();
	window.activateWindow();
	QTest::qWait(20);
	const auto framed = [&] { return list.findChild<QFocusFrame *>() != nullptr; };
	QTest::mouseClick(&away, Qt::LeftButton);
	check(window.focusWidget() == &list && !framed(), "nor where a click hid what had the keyboard before");
	away.show();
	away.setFocus();
	QTest::keyClick(&away, Qt::Key_Tab);
	bool stood = framed();
	QDialog dialog(&window);
	QVBoxLayout inside(&dialog);
	QLineEdit asked;
	inside.addWidget(&asked);
	dialog.show();
	dialog.activateWindow();
	QTest::qWait(20);
	const bool meanwhile = framed();
	dialog.close();
	window.activateWindow();
	QTest::qWait(20);
	check(stood && !meanwhile && framed(), "a dialog closed again leaves the frame where it was");

	qtkit_set_in_window(true);
	away.show();
	away.setFocus();
	QTest::keyClick(&away, Qt::Key_Tab);
	const bool before_menu = framed();
	QMenu menu;
	menu.addAction(QStringLiteral("one"));
	qtkit_popup_menu(&menu, &list, QPoint());
	QTest::keyClick(window.focusWidget(), Qt::Key_Escape);
	QTest::qWait(20);
	check(before_menu && framed(), "and after a menu's sheet closed by the keys");
	qtkit_set_in_window(false);
}

void test_tables(QApplication &application)
{
	const auto tabs_past = [](bool by_cell) {
		QWidget window;
		QVBoxLayout column(&window);
		QTableWidget table(2, 2);
		for (int cell = 0; cell < 4; ++cell)
			table.setItem(cell / 2, cell % 2, new QTableWidgetItem(QString::number(cell)));
		if (by_cell)
			table.setProperty("qtkit_tab_by_cell", true);
		QLineEdit after;
		column.addWidget(&table);
		column.addWidget(&after);
		window.show();
		window.activateWindow();
		table.setFocus();
		QTest::qWait(10);
		for (int press = 1; press <= 9; ++press) {
			QTest::keyClick(window.focusWidget(), Qt::Key_Tab);
			if (window.focusWidget() == &after)
				return press;
		}
		return 0;
	};
	// What Tab does in a cell being edited.
	const auto edited_on = [] {
		QTableWidget table(1, 2);
		for (int cell = 0; cell < 2; ++cell)
			table.setItem(0, cell, new QTableWidgetItem);
		table.show();
		table.activateWindow();
		QTest::qWait(20);
		table.setCurrentCell(0, 0);
		table.editItem(table.item(0, 0));
		for (const char *words : { "a", "b" })
			if (QWidget *editor = table.findChild<QLineEdit *>()) {
				QTest::keyClicks(editor, QLatin1String(words));
				QTest::keyClick(editor, Qt::Key_Tab);
				QTest::qWait(10);
			}
		return table.item(0, 0)->text() + QLatin1Char(' ') + table.item(0, 1)->text();
	};
	check(tabs_past(false) == 0, "Tab never gets out of Qt's table");
	std::printf("note: Tab in an edited cell, Qt's: %s\n", qPrintable(edited_on()));
	qtkit_tab_out_of_tables(application);
	check(tabs_past(false) == 1, "and goes past ours");
	check(tabs_past(true) == 0, "but where a table asks for Qt's way");
	check(edited_on() == QLatin1String("a b"), "a cell being edited still hands on to the next");
}

// A list filled anew between a press and its release, and under a menu.
void test_fill_combo()
{
	const auto one = [](const char *name, int number) { return qtkit_combo_item{ QLatin1String(name), number }; };
	QWidget window;
	QVBoxLayout column(&window);
	QComboBox combo;
	column.addWidget(&combo);
	int told = 0;
	QObject::connect(&combo, &QComboBox::currentIndexChanged, [&] { ++told; });
	window.show();
	check(qtkit_fill_combo(&combo, { one("alice", 1), one("bob", 2) }) && combo.currentIndex() == 0 && told == 1,
	      "a combo box is filled, and says so once");
	combo.setCurrentIndex(1);
	told = 0;
	check(!qtkit_fill_combo(&combo, { one("alice", 1), one("bob", 2) }) && told == 0, "the same again is let be");
	check(qtkit_fill_combo(&combo, { one("aaron", 3), one("alice", 1), one("Bob", 2) }) && combo.currentIndex() == 2 &&
	          combo.currentText() == QLatin1String("Bob") && told == 1,
	      "with one more, who was chosen stays so, by the data and not the row");
	combo.setEditable(true);
	combo.lineEdit()->setFocus();
	window.activateWindow();
	QTest::qWait(20);
	combo.lineEdit()->setText(QStringLiteral("wlan9"));
	combo.lineEdit()->setCursorPosition(2);
	check(!qtkit_fill_combo(&combo, { one("alice", 1) }) && combo.lineEdit()->cursorPosition() == 2 &&
	          combo.currentText() == QLatin1String("wlan9"), "and nothing under somebody writing");
	combo.setEditable(false);
	combo.showPopup();
	QTest::qWait(20);
	check(!qtkit_fill_combo(&combo, { one("alice", 1) }) && combo.count() == 3, "nothing is changed under an open list");
	combo.hidePopup();
	QTest::qWait(200);
	told = 0;
	check(qtkit_fill_combo(&combo, { one("alice", 1) }) && combo.currentIndex() == 0 && told == 1,
	      "after it, and one that is gone is the first");
	const auto card = [](const char *name) { return qtkit_combo_item{ QLatin1String(name) }; };
	qtkit_fill_combo(&combo, { card("USB"), card("HDMI"), card("USB") }, 2);
	told = 0;
	check(qtkit_fill_combo(&combo, { card("USB"), card("HDMI"), card("USB"), card("Null") }) &&
	          combo.currentIndex() == 2 && told == 0, "of two of one name the second stays chosen");
	check(qtkit_fill_combo(&combo, { card("Null"), card("USB") }) && combo.currentIndex() == 1,
	      "and the one left is, where it was one of two");
	check(qtkit_fill_combo(&combo, { one("alice", 1) }, -1) && combo.currentIndex() == -1, "or what the program says");
}

void test_refill()
{
	QWidget window;
	QVBoxLayout column(&window);
	QListWidget list;
	column.addWidget(&list);
	int news = 0;
	QStringList clicked;
	const auto fill = [&] {
		list.clear();
		if (++news > 1)
			list.addItem(QStringLiteral("a newcomer"));
		list.addItem(QStringLiteral("bob"));
	};
	QObject::connect(&list, &QListWidget::itemClicked, [&](QListWidgetItem *item) { clicked << item->text(); });
	fill();
	window.show();
	QTest::qWait(20);
	const QPoint bob = list.visualItemRect(list.item(0)).center();
	const auto tap = [&](const std::function<void()> &meanwhile) {
		QTest::mousePress(list.viewport(), Qt::LeftButton, {}, bob);
		meanwhile();
		QTest::mouseRelease(list.viewport(), Qt::LeftButton, {}, bob);
	};
	tap(fill);
	check(clicked.isEmpty() || clicked.last() != QLatin1String("bob"), "a list filled under a press loses the tap");

	news = 0;
	clicked.clear();
	fill();
	qtkit_refill refill(&list, fill);
	refill.ask();
	check(news == 2, "asked with nobody at it, it is filled at once");
	news = 0;
	fill();
	tap([&] {
		refill.ask();
		refill.ask();
	});
	check(clicked == QStringList{ QStringLiteral("bob") } && news == 1, "pressed, the row is the one pressed");
	QTest::qWait(150);
	check(news == 2, "and it is filled after, once");

	QMenu menu;
	menu.addAction(QStringLiteral("Call"));
	menu.popup(window.mapToGlobal(QPoint(5, 5)));
	refill.ask();
	QTest::qWait(150);
	check(news == 2, "nor is it under a row's menu");
	menu.close();
	QTest::qWait(150);
	check(news == 3, "but once that is closed");
	// On Linux the menu opens on the press, and has its release.
	QTest::mousePress(list.viewport(), Qt::RightButton, {}, bob);
	menu.popup(window.mapToGlobal(QPoint(5, 5)));
	refill.ask();
	QTest::mouseRelease(&menu, Qt::RightButton, {}, QPoint(-9, -9));
	menu.close();
	QTest::qWait(150);
	check(news == 4 && !refill.held(), "nor longer where the menu had the press's release");
	QTest::mousePress(list.viewport(), Qt::LeftButton, {}, bob);
	refill.ask();
	list.setDragDropMode(QAbstractItemView::DragDrop);
	const std::unique_ptr<QMimeData> row(list.model()->mimeData({ list.model()->index(0, 0) }));
	QDragEnterEvent over(bob, Qt::CopyAction, row.get(), Qt::NoButton, Qt::NoModifier);
	QApplication::sendEvent(list.viewport(), &over);
	QDropEvent drop(bob, Qt::CopyAction, row.get(), Qt::NoButton, Qt::NoModifier);
	QApplication::sendEvent(list.viewport(), &drop);
	QTest::qWait(150);
	check(news == 5, "nor after a row was dragged, which has it too");
	QTest::mouseRelease(list.viewport(), Qt::LeftButton, {}, bob);
}

void test_buttons()
{
	QPushButton button(QStringLiteral("FX"));
	button.setStyleSheet(QStringLiteral("QPushButton { color: red; }"));
	button.setCheckable(true);
	button.resize(80, 30);
	const auto middle = [&] {
		QImage image(button.size(), QImage::Format_RGB32);
		button.render(&image);
		return image.pixelColor(10, 15);
	};
	const QColor before = middle();
	qtkit_show_active(&button, true);
	qtkit_show_active(&button, true);
	check(qtkit_shown_active(&button) && middle().green() > middle().red() + 40,
	      "a button whose inside is going is green");
	QPushButton twin(QStringLiteral("FX"));
	twin.setStyleSheet(button.property("qtkit_plain_style").toString());
	QToolButton tool, tool_twin;
	tool.setText(QStringLiteral("Mix"));
	tool_twin.setText(QStringLiteral("Mix"));
	qtkit_show_active(&tool, true);
	check(button.sizeHint() == twin.sizeHint() && tool.sizeHint() == tool_twin.sizeHint(), "and as large as it was");
	qtkit_show_active(&button, false);
	check(middle() == before && button.styleSheet().contains(QLatin1String("red")),
	      "and what it was when it stops, its own style sheet back");

	QWidget window;
	QVBoxLayout column(&window);
	QToolButton *help = qtkit_help_button(&window);
	QPushButton *act = new QPushButton(QStringLiteral("x"));
	act->setToolTip(QStringLiteral("Cut & \"paste\""));
	QWidget *silent = new QWidget;
	column.addWidget(help);
	column.addWidget(act);
	column.addWidget(silent);
	window.show();
	QTest::qWait(20);
	help->click();
	check(QWhatsThis::inWhatsThisMode(), "pressed, the next press asks");
	const auto answers = [&](QWidget *widget) {
		QHelpEvent asked(QEvent::QueryWhatsThis, QPoint(2, 2), widget->mapToGlobal(QPoint(2, 2)));
		asked.ignore();
		QApplication::sendEvent(widget, &asked);
		return asked.isAccepted();
	};
	check(answers(act), "a control with a tooltip has an answer");
	check(!answers(silent), "one with nothing to say has none");
	help->click();
	check(!QWhatsThis::inWhatsThisMode(), "pressed again it is over");
	QHelpEvent pressed(QEvent::WhatsThis, QPoint(2, 2), act->mapToGlobal(QPoint(2, 2)));
	QApplication::sendEvent(act, &pressed);
	QTest::qWait(20);
	QWidget *told = nullptr;
	for (QWidget *each : QApplication::topLevelWidgets())
		if (each->inherits("QWhatsThat"))
			told = each;
	QImage ours(told ? told->size() : QSize(), QImage::Format_RGB32);
	if (told)
		told->render(&ours);
	QWhatsThis::hideText();
	QTest::qWait(20);
	QWhatsThis::showText(act->mapToGlobal(QPoint(2, 2)), act->toolTip(), act);
	told = nullptr;
	for (QWidget *each : QApplication::topLevelWidgets())
		if (each->inherits("QWhatsThat") && each->isVisible())
			told = each;
	QImage theirs(told ? told->size() : QSize(1, 1), QImage::Format_RGB32);
	if (told)
		told->render(&theirs);
	QWhatsThis::hideText();
	check(!ours.isNull() && ours.size() == theirs.size(), "in the words of it, and not in HTML's");
}

void test_overflow()
{
	const auto dots = [](QToolButton *button) {
		QImage image(button->size(), QImage::Format_RGB32);
		button->render(&image);
		const auto dark = [&](int y) { return qGray(image.pixel(image.width() / 2, y)); };
		int runs = 0;
		for (int y = 1; y < image.height(); y++)
			runs += dark(y) < 110 && dark(y - 1) >= 110;
		for (int y = 0; y < image.height(); y++) {
			for (int x = image.width() * 3 / 4; x < image.width() - 2; x++) {
				if (qGray(image.pixel(x, y)) < 110)
					return -1;
			}
		}
		return runs;
	};
	const auto ink = [](QWidget *widget) {
		QPalette colours = widget->palette();
		colours.setColor(QPalette::Button, Qt::white);
		colours.setColor(QPalette::Window, Qt::white);
		colours.setColor(QPalette::ButtonText, Qt::black);
		widget->setPalette(colours);
	};
	QMenu menu;
	int about = 0;
	QObject::connect(menu.addAction(QStringLiteral("About")), &QAction::triggered, &menu, [&] { about++; });
	const bool finger = qtkit_finger();
	const bool in_window = qtkit_in_window();
	{
		qtkit_set_finger(0);
		qtkit_set_in_window(false);
		QWidget window;
		ink(&window);
		QToolButton *more = qtkit_overflow_button(&menu, &window);
		window.show();
		QTest::qWait(20);
		more->resize(more->sizeHint());
		check(dots(more) == 3, "three dots, and no arrow of a menu beside them");
		check(more->menu() == &menu && !more->accessibleName().isEmpty() && !more->toolTip().isEmpty(),
		      "a desktop's opens Qt's menu, and has a name");
		QTest::keyClick(&window, Qt::Key_Menu);
		check(!menu.isVisible(), "and leaves the Menu key to the desktop");
	}
	qtkit_set_finger(1);
	qtkit_set_in_window(true);
	{
		QWidget window;
		window.resize(400, 600);
		QTabWidget *tabs = new QTabWidget(&window);
		tabs->setGeometry(0, 0, 400, 600);
		QListWidget *list = new QListWidget;
		tabs->addTab(list, QStringLiteral("One"));
		QToolButton *more = qtkit_overflow_button(&menu);
		tabs->setCornerWidget(more);
		window.show();
		QTest::qWait(50);
		check(more->width() >= 48 && more->height() >= 48 && more->mapTo(&window, more->rect().bottomRight()).x() < 400,
		      "a finger's size beside the tabs, and inside the window");
		more->click();
		QTest::qWait(20);
		check(qtkit_open_sheet() && !menu.isVisible(), "its menu is a sheet on a phone");
		QTest::keyClick(qtkit_open_sheet(), Qt::Key_Escape);
		QTest::qWait(20);
		list->setFocus();
		QTest::keyClick(list, Qt::Key_Menu);
		QTest::qWait(20);
		QListWidget *rows = qtkit_open_sheet() ? qtkit_open_sheet()->findChild<QListWidget *>() : nullptr;
		check(rows && rows->count() == 1, "and the Menu key opens it, where a list has no menu of its own");
		if (rows)
			QTest::mouseClick(rows->viewport(), Qt::LeftButton, {}, rows->visualItemRect(rows->item(0)).center());
		QTest::qWait(20);
		check(about == 1 && !qtkit_open_sheet(), "and its action is done once");
		more->setEnabled(false);
		QTest::keyClick(list, Qt::Key_Menu);
		check(!qtkit_open_sheet(), "which a disabled button's is not");
	}
	qtkit_set_finger(finger);
	qtkit_set_in_window(in_window);
}

}

void test_page()
{
	test_notice();
	test_announce();
	test_find();
	test_find_by_finger();
	test_wait();
	test_strip();
	test_bottom();
	test_buttons();
	test_overflow();
	test_refill();
	test_fill_combo();
	test_focus(*qApp);
	test_tables(*qApp);
}
