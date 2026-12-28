#include "finger_checks.h"

#include "check.h"
#include "qtkit/qtkit_finger.h"
#include "qtkit/qtkit_list.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_style.h"

#include <QAbstractItemView>
#include <QAccessible>
#include <QApplication>
#include <QComboBox>
#include <QDial>
#include <QDialog>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QProxyStyle>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPointingDevice>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QScroller>
#include <QSpinBox>
#include <QStyleOptionSpinBox>
#include <QTabBar>
#include <QTableWidget>
#include <QTest>
#include <QThread>
#include <QTextBrowser>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <functional>

namespace {

QPointingDevice *screen()
{
	static QPointingDevice *made = QTest::createTouchDevice();
	return made;
}

// Put down at `from`, moved to `to` in steps, held for `hold` and lifted.
// Waited for truly: a drag that takes no time scrolls nothing.
void finger(QWidget *on, const QPoint &from, const QPoint &to, int steps, int hold = 20)
{
	// Apart from the one before, or the two are a double click.
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	QTest::touchEvent(on, screen()).press(1, from, on);
	QTest::qWait(20);
	for (int i = 1; i <= steps; ++i) {
		QTest::touchEvent(on, screen()).move(1, from + (to - from) * i / steps, on);
		QTest::qWait(20);
	}
	QTest::qWait(hold);
	QTest::touchEvent(on, screen()).release(1, to, on);
	QTest::qWait(20);
}

void tap(QWidget *on, const QPoint &at, int hold = 20) { finger(on, at, at, 0, hold); }

void at_rest(QAbstractScrollArea *area)
{
	(void)QTest::qWaitFor([&] { return QScroller::scroller(area->viewport())->state() == QScroller::Inactive; },
	                      5000);
}

// A finger the system takes for itself, in the order Qt's own processing
// gives it: the cancel to the window, then a release where the finger was,
// said to come of no finger.
void taken_away(QWidget *from, const QPoint &at)
{
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	QTest::touchEvent(from, screen()).press(1, at, from);
	QTest::qWait(20);
	QTouchEvent cancel(QEvent::TouchCancel, screen());
	QApplication::sendEvent(from->window()->windowHandle(), &cancel);
	const QPoint in_window = from->mapTo(from->window(), at);
	QMouseEvent release(QEvent::MouseButtonRelease, in_window, in_window, from->mapToGlobal(at),
	                    Qt::LeftButton, Qt::NoButton, Qt::NoModifier, Qt::MouseEventNotSynthesized);
	QApplication::sendEvent(from->window()->windowHandle(), &release);
	QTest::qWait(50);
}

struct page {
	QScrollArea area;
	QWidget *inside = new QWidget;
	int pressed = 0;
	int down = 0; // as the buttons said, pressed() less released()

	page()
	{
		QVBoxLayout *column = new QVBoxLayout(inside);
		for (int i = 0; i < 12; ++i) {
			QPushButton *button = new QPushButton(QStringLiteral("Remove"));
			button->setMinimumHeight(110);
			QObject::connect(button, &QPushButton::clicked, inside, [this] { ++pressed; });
			QObject::connect(button, &QPushButton::pressed, inside, [this] { ++down; });
			QObject::connect(button, &QPushButton::released, inside, [this] { --down; });
			column->addWidget(button);
		}
		area.setWidget(inside);
		area.setWidgetResizable(true);
		area.resize(300, 400);
		area.show();
		QTest::qWait(50);
	}
	// The middle of a button that is wholly in sight.
	QPoint on_a_button() const
	{
		for (const QPushButton *button : inside->findChildren<QPushButton *>()) {
			const int y = button->mapTo(&area, button->rect().center()).y();
			if (y > 60 && y < 340)
				return QPoint(100, y);
		}
		return QPoint();
	}
};

void test_scrolling()
{
	{
		page own;
		finger(&own.area, QPoint(100, 330), QPoint(100, 310), 4);
		check(own.area.verticalScrollBar()->value() == 0, "Qt's own page does not move for a finger");
	}
	page some;
	qtkit_scroll_by_finger(&some.area);
	finger(&some.area, QPoint(100, 330), QPoint(100, 220), 11);
	check(some.area.verticalScrollBar()->value() > 0 && some.pressed == 0,
	      "a page goes with the finger, which presses nothing");
	check(some.down == 0, "and the button it was put down on has said it was let go");
	at_rest(&some.area);
	tap(&some.area, some.on_a_button());
	check(some.pressed == 1, "a tap presses");
	taken_away(&some.area, some.on_a_button());
	check(some.pressed == 1 && some.down == 0, "a finger the system takes away does not, and lets go");
	tap(&some.area, some.on_a_button());
	check(some.pressed == 2, "and the next tap does again");
	QTest::mouseClick(some.inside->findChild<QPushButton *>(), Qt::LeftButton);
	check(some.pressed == 3, "a mouse is left alone");
	// The release Qt makes for one taken away may have gone elsewhere.
	QTouchEvent cancel(QEvent::TouchCancel, screen());
	QApplication::sendEvent(some.area.windowHandle(), &cancel);
	QTest::mouseClick(some.inside->findChild<QPushButton *>(), Qt::LeftButton);
	check(some.pressed == 4, "and its first click after a finger taken away is not lost");
}

// A page dragged up slowly by 80 pixels from its middle, and let go of with the
// last place a little back: how far it went on by itself.
int ran_on(bool ours, int step, int turned = 0)
{
	page some;
	QScrollArea &area = some.area;
	if (ours)
		qtkit_scroll_by_finger(&area);
	else
		QScroller::grabGesture(area.viewport(), QScroller::TouchGesture);
	area.verticalScrollBar()->setValue(500);
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	QWidget *on = &area;
	QPoint at(100, 330);
	QTest::touchEvent(on, screen()).press(1, at, on);
	for (int gone = 0; gone < 80; gone += step) {
		QTest::qWait(16);
		at.ry() -= step;
		QTest::touchEvent(on, screen()).move(1, at, on);
	}
	for (int i = 0; i < turned; ++i) {
		QTest::qWait(16);
		at.ry() += step;
		QTest::touchEvent(on, screen()).move(1, at, on);
	}
	// One that is flicked back is lifted as it goes.
	if (!turned)
		QTest::qWait(30);
	const int held = area.verticalScrollBar()->value();
	if (!turned)
		QTest::touchEvent(on, screen()).move(1, at, on);
	QTest::qSleep(2);
	QTest::touchEvent(on, screen()).release(1, at + QPoint(0, turned ? step : 3), on);
	at_rest(&area);
	return area.verticalScrollBar()->value() - held;
}

void test_let_go()
{
	int by_qt = 0;
	for (int attempt = 0; attempt < 4 && by_qt >= -50; ++attempt)
		by_qt = ran_on(false, 2);
	const int by_us = ran_on(true, 2);
	std::printf("note: a slow drag let go of ran on by %d in Qt, %d here\n", by_qt, by_us);
	check(by_qt < -50, "Qt has a page dragged slowly fly back as it is let go of");
	check(qAbs(by_us) <= 5, "here it stays");
	// On a machine so busy that the finger was still for a tenth of a second
	// before the lift, it was no flick: tried again.
	int flicked = 0;
	for (int attempt = 0; attempt < 4 && flicked >= -50; ++attempt)
		flicked = ran_on(true, 8, 8);
	check(flicked < -50, "and flicked back the other way it goes there");
}

void test_branches()
{
	QTreeWidget tree;
	tree.setRootIsDecorated(true);
	QTreeWidgetItem *folder = new QTreeWidgetItem(&tree, { QStringLiteral("a folder") });
	new QTreeWidgetItem(folder, { QStringLiteral("a tune") });
	QTreeWidgetItem *other = new QTreeWidgetItem(&tree, { QStringLiteral("a page") });
	new QTreeWidgetItem(other, { QStringLiteral("a part") });
	tree.resize(300, 400);
	tree.show();
	qtkit_scroll_by_finger(&tree);
	QTest::qWait(20);
	const auto middle = [&](QTreeWidgetItem *row) { return tree.visualItemRect(row).center(); };
	tap(tree.viewport(), middle(folder));
	const bool by_qt = folder->isExpanded();
	int clicks = 0;
	QObject::connect(&tree, &QTreeWidget::itemClicked, [&] { ++clicks; });
	qtkit_open_by_tap(&tree, [&](const QModelIndex &row) { return row.row() == 0; });
	tap(tree.viewport(), middle(folder));
	check(!by_qt && folder->isExpanded() && clicks == 1, "a tap on a branch's row opens it");
	tap(tree.viewport(), middle(folder));
	check(!folder->isExpanded(), "and the next shuts it");
	tap(tree.viewport(), middle(folder));
	QTest::touchEvent(tree.viewport(), screen()).press(1, middle(folder), tree.viewport());
	QTest::touchEvent(tree.viewport(), screen()).release(1, middle(folder), tree.viewport());
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	check(folder->isExpanded() && tree.expandsOnDoubleClick(), "two in a row are one");
	tap(tree.viewport(), middle(other));
	check(!other->isExpanded(), "but not one the program does something else with");
	const int arrow = tree.indentation() / 2;
	tap(tree.viewport(), QPoint(arrow, middle(folder).y()));
	check(!folder->isExpanded(), "the arrow does it as ever");
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	QTest::mouseClick(tree.viewport(), Qt::LeftButton, Qt::NoModifier, middle(folder));
	check(!folder->isExpanded(), "and a mouse's click chooses the row");
}

void test_lists()
{
	qtkit_scroll_lists_by_finger(*qApp);
	QListWidget list;
	for (int i = 0; i < 200; ++i)
		list.addItem(QStringLiteral("row %1").arg(i));
	list.resize(300, 300);
	list.show();
	int clicked = 0;
	QObject::connect(&list, &QListWidget::itemClicked, [&] { ++clicked; });
	QTest::qWait(50);
	check(QScroller::hasScroller(list.viewport()), "a list is scrolled without being asked for");
	finger(list.viewport(), QPoint(50, 200), QPoint(50, 100), 10);
	at_rest(&list);
	const int now = list.row(list.itemAt(QPoint(50, 100)));
	check(list.verticalScrollBar()->value() > 0 && now < 60 && clicked == 0,
	      "as far as the finger goes, not a row for each pixel, and no row clicked");

	for (const bool uniform : { false, true }) {
		qtkit_set_finger(0);
		QTreeWidget tree;
		tree.setUniformRowHeights(uniform);
		for (int i = 0; i < 200; ++i)
			new QTreeWidgetItem(&tree, { QStringLiteral("row %1").arg(i) });
		tree.resize(300, 300);
		tree.show();
		QTest::qWait(50);
		check((tree.verticalScrollMode() == QAbstractItemView::ScrollPerPixel) == uniform,
		      "a tree that asks each row for its height is spared it until a finger comes");
		tree.verticalScrollBar()->setValue(tree.verticalScrollBar()->maximum() / 2);
		const int before = tree.indexOfTopLevelItem(tree.itemAt(QPoint(50, 100)));
		finger(tree.viewport(), QPoint(50, 200), QPoint(50, 100), 10);
		at_rest(&tree);
		const int after = tree.indexOfTopLevelItem(tree.itemAt(QPoint(50, 100)));
		check(before > 80 && after > before && after < before + 60, "and then goes with it from the same row");
		qtkit_set_finger(-1);
	}

	QPlainTextEdit editor, reader;
	reader.setReadOnly(true);
	editor.show();
	reader.show();
	check(!QScroller::hasScroller(editor.viewport()) && QScroller::hasScroller(reader.viewport()),
	      "a text to read is one, an editor is not: a drag there selects");

	QScrollArea outer;
	QWidget *both = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(both);
	QListWidget *inner = new QListWidget;
	for (int i = 0; i < 100; ++i)
		inner->addItem(QStringLiteral("row %1").arg(i));
	inner->setFixedHeight(200);
	column->addWidget(inner);
	QLabel *rest = new QLabel;
	rest->setMinimumHeight(900);
	column->addWidget(rest);
	outer.setWidget(both);
	outer.setWidgetResizable(true);
	outer.resize(300, 400);
	qtkit_scroll_by_finger(&outer);
	outer.show();
	QTest::qWait(50);
	finger(&outer, QPoint(100, 170), QPoint(100, 70), 10);
	at_rest(inner);
	check(inner->verticalScrollBar()->value() >= 60 && outer.verticalScrollBar()->value() < 30,
	      "a list in a page goes with the finger, and the page stays");
	inner->verticalScrollBar()->setValue(inner->verticalScrollBar()->maximum());
	finger(&outer, QPoint(100, 170), QPoint(100, 70), 10);
	at_rest(&outer);
	check(outer.verticalScrollBar()->value() > 30, "the list at its end, the page goes");
}

// Who is told by the scroller of `area` that its state has changed.
int told(QAbstractScrollArea *area)
{
	struct open_object : QObject {
		using QObject::receivers;
	};
	int (QObject::*receivers)(const char *) const = &open_object::receivers;
	return (QScroller::scroller(area->viewport())->*receivers)(SIGNAL(stateChanged(QScroller::State)));
}

void test_twice()
{
	QScrollArea area;
	qtkit_scroll_by_finger(&area);
	const int once = told(&area);
	qtkit_scroll_by_finger(&area);
	check(once > 0 && told(&area) == once, "an area asked for again is not listened to twice");
}

void test_text_to_read()
{
	QTextBrowser text;
	text.setOpenLinks(false);
	QString words = QStringLiteral("<p><a href='there'>abcdefghijklmnopqrstuvwxyz</a></p>");
	for (int i = 0; i < 200; ++i)
		words += QStringLiteral("<p>licence words of line %1</p>").arg(i);
	text.setHtml(words);
	text.resize(300, 400);
	text.show();
	text.activateWindow();
	int opened = 0, touched = 0;
	QObject::connect(&text, &QTextBrowser::anchorClicked, [&] { ++opened; });
	QObject::connect(&text, &QTextBrowser::selectionChanged, [&] { ++touched; });
	QTest::qWait(50);
	QWidget *view = text.viewport();
	const auto chosen = [&] { return text.textCursor().selectedText(); };
	const QPoint link(60, text.cursorRect().center().y());

	finger(view, link, link, 0);
	check(opened == 1, "a link in a text is opened by a tap");
	finger(view, link, link, 0, 900);
	check(opened == 1 && chosen() == QLatin1String("abcdefghijklmnopqrstuvwxyz"), "held, its word is chosen and it is not");
	QTextCursor none = text.textCursor();
	none.clearSelection();
	text.setTextCursor(none);
	QTest::touchEvent(view, screen()).press(1, link, view);
	QThread::msleep(700);
	QTest::touchEvent(view, screen()).release(1, link, view).commit(false);
	QTest::qWait(20);
	check(opened == 1 && chosen() == QLatin1String("abcdefghijklmnopqrstuvwxyz"),
	      "and so where the program saw no more of it than the lift");
	touched = 0;
	finger(view, QPoint(100, 330), QPoint(100, 130), 20);
	at_rest(&text);
	check(text.verticalScrollBar()->value() > 100 && touched == 0, "dragged, the text goes along and nothing is chosen");

	const int before = text.verticalScrollBar()->value();
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	QTest::touchEvent(view, screen()).press(1, QPoint(60, 100), view);
	QTest::qWait(900);
	for (int i = 1; i <= 10; ++i) {
		QTest::touchEvent(view, screen()).move(1, QPoint(60, 100 + i * 10), view);
		QTest::qWait(20);
	}
	QTest::touchEvent(view, screen()).release(1, QPoint(60, 200), view);
	QTest::qWait(50);
	check(chosen().size() > 30 && text.verticalScrollBar()->value() == before, "held and then moved it chooses more, and stays");
	QTest::mousePress(view, Qt::LeftButton, Qt::NoModifier, QPoint(20, 60));
	QTest::mouseMove(view, QPoint(120, 120));
	QTest::mouseRelease(view, Qt::LeftButton, Qt::NoModifier, QPoint(120, 120));
	check(chosen().size() > 5 && text.verticalScrollBar()->value() == before, "a mouse chooses as it is dragged");

	int menus = 0;
	view->setContextMenuPolicy(Qt::DefaultContextMenu);
	text.setContextMenuPolicy(Qt::CustomContextMenu);
	QObject::connect(&text, &QWidget::customContextMenuRequested, [&] { ++menus; });
	qtkit_menu_on_hold(view);
	finger(view, QPoint(60, 100), QPoint(60, 100), 0, 900);
	check(menus == 1, "where a hold is for the menu, it is");
}

// A list of many rows that says what became of it.
struct rows : QListWidget {
	int clicked = 0, chosen = 0;

	explicit rows(int count = 200)
	{
		for (int i = 0; i < count; ++i)
			addItem(QStringLiteral("row %1").arg(i));
		resize(300, 300);
		show();
		setCurrentRow(1);
		QObject::connect(this, &QListWidget::itemClicked, [this] { ++clicked; });
		QObject::connect(this, &QListWidget::itemSelectionChanged, [this] { ++chosen; });
		QObject::connect(this, &QListWidget::currentRowChanged, [this] { ++chosen; });
		QTest::qWait(50);
	}
	int at() const { return verticalScrollBar()->value(); }
	bool untouched() const { return clicked == 0 && chosen == 0 && currentRow() == 1 && selectedItems().size() == 1; }
};

// Down at the first of `way` and through the others, 16 ms to each.
void draw(QWidget *on, const QList<QPoint> &way, int still_first = 0, bool apart = true, bool all_seen = true,
          const std::function<void()> &lifted = {})
{
	if (apart)
		QTest::qWait(QApplication::doubleClickInterval() + 100);
	QTest::touchEvent(on, screen()).press(1, way.first(), on);
	QTest::qWait(16 + still_first);
	for (const QPoint &at : way.mid(1)) {
		if (all_seen)
			QTest::touchEvent(on, screen()).move(1, at, on);
		QTest::qWait(16);
	}
	QTest::touchEvent(on, screen()).release(1, way.last(), on);
	if (lifted)
		lifted();
	QTest::qWait(16);
}

QList<QPoint> line(QPoint from, const QPoint &to, int steps)
{
	QList<QPoint> way;
	for (int i = 0; i <= steps; ++i)
		way << from + (to - from) * i / steps;
	return way;
}

void test_any_drag_scrolls()
{
	for (const int far : { 24, 60 }) {
		rows list;
		// As it lifts: on a busy machine the moves come in bunches, as from a faster
		// finger, and the list runs on a little.
		int at = 0;
		draw(list.viewport(), line(QPoint(100, 250), QPoint(100, 250 - far), far / 2), 0, true, true, [&] { at = list.at(); });
		check(at == far - 8, "a slow finger scrolls as far as it goes, but for the 8 pixels it begins with");
	}
	{
		// A thumb's arc: sideways at first, and then up.
		rows list;
		draw(list.viewport(), line(QPoint(100, 250), QPoint(140, 235), 5) + line(QPoint(140, 225), QPoint(150, 100), 10));
		check(list.at() > 60, "a list goes with a finger that went sideways first");
		check(list.untouched(), "and no row is chosen on the way");
	}
	{
		rows list;
		draw(list.viewport(), line(QPoint(100, 200), QPoint(100, 184), 8));
		check(list.at() >= 4 && list.at() <= 16 && list.untouched(),
		      "a finger that goes a few millimetres scrolls as far, and chooses nothing");
	}
	{
		rows list;
		draw(list.viewport(), line(QPoint(100, 250), QPoint(100, 100), 10), 800);
		check(list.at() > 100 && list.clicked == 0 && list.currentRow() == 1 && list.selectedItems().size() == 1,
		      "a finger that rested on the list first scrolls it, and leaves what was chosen");
	}
	{
		rows list;
		draw(list.viewport(), line(QPoint(100, 250), QPoint(100, 100), 5), 0, true, false);
		QTest::qWait(500);
		check(list.at() > 100 && list.untouched(), "one so quick that only its lift is heard scrolls it too");
	}
	{
		rows list;
		list.setDragEnabled(true);
		draw(list.viewport(), line(QPoint(100, 250), QPoint(100, 100), 10));
		check(list.at() > 100 && list.untouched(), "a list whose rows can be dragged is scrolled by a swipe");
	}
	{
		rows list;
		list.setSelectionMode(QAbstractItemView::ExtendedSelection);
		draw(list.viewport(), line(QPoint(100, 250), QPoint(100, 100), 10));
		check(list.at() > 100 && list.untouched(), "and so one of which several rows can be chosen");
	}
	{
		rows list;
		int opened = 0;
		QObject::connect(&list, &QListWidget::itemDoubleClicked, [&] { ++opened; });
		draw(list.viewport(), { QPoint(50, 100) });
		check(list.clicked == 1 && list.currentRow() > 1, "a tap chooses and clicks");
		QTest::qWait(60);
		draw(list.viewport(), { QPoint(50, 100) }, 0, false);
		check(opened == 1, "and the second of two is a double click");
	}
	{
		QTableWidget table(100, 12);
		table.resize(300, 300);
		table.show();
		QTest::qWait(50);
		draw(table.viewport(), line(QPoint(100, 230), QPoint(140, 220), 5) + line(QPoint(140, 212), QPoint(150, 90), 10));
		check(table.verticalScrollBar()->value() > 60 && table.horizontalScrollBar()->value() == 0,
		      "a table at its left goes up with a finger that went sideways first");
		QScroller::scroller(table.viewport())->stop();
		table.scrollToTop();
		draw(table.viewport(), line(QPoint(60, 60), QPoint(75, 220), 16));
		check(table.verticalScrollBar()->value() == 0 && table.horizontalScrollBar()->value() == 0,
		      "one drawn on down at its top does not drift sideways");
		draw(table.viewport(), line(QPoint(60, 60), QPoint(60, 160), 8) + line(QPoint(60, 150), QPoint(60, 100), 6));
		check(table.verticalScrollBar()->value() > 20, "and turned back, it scrolls from there");
		QScroller::scroller(table.viewport())->stop();
		table.scrollToTop();
		// Slanted, and now and then more across than down.
		QList<QPoint> way{ QPoint(200, 230) };
		for (int i = 0; i < 24; ++i)
			way << way.last() + (i % 3 == 1 ? QPoint(-6, -2) : QPoint(-1, -8));
		draw(table.viewport(), way);
		check(table.verticalScrollBar()->value() > 80 && table.horizontalScrollBar()->value() == 0,
		      "a table drawn upwards does not wander sideways");
		at_rest(&table);
		way = { QPoint(230, 100) };
		for (int i = 0; i < 20; ++i)
			way << way.last() + QPoint(-9, -2);
		const int down = table.verticalScrollBar()->value();
		draw(table.viewport(), way);
		check(table.horizontalScrollBar()->value() > 80 && table.verticalScrollBar()->value() == down,
		      "and goes sideways when that is the way");
	}
}

void test_running_list()
{
	rows list(2000);
	// Set going by its scroller, as a flick on a busy machine is a slow one.
	QScroller *scroller = QScroller::scroller(list.viewport());
	scroller->scrollTo(QPointF(0, 20000), 6000);
	QTest::qWait(700);
	check(scroller->state() == QScroller::Scrolling && list.at() > 0, "a list runs on");
	QTest::touchEvent(list.viewport(), screen()).press(1, QPoint(100, 150), list.viewport());
	QTest::qWait(60);
	const int caught = list.at();
	QTest::qWait(60);
	QTest::touchEvent(list.viewport(), screen()).release(1, QPoint(100, 150), list.viewport());
	QTest::qWait(60);
	check(list.at() == caught, "a finger put on it stops it");
	check(list.untouched(), "and does nothing else: no row clicked, and the one chosen still is");

	// Lifted a little behind where Android had said that it was.
	scroller->scrollTo(QPointF(0, 0), 0);
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	QTest::touchEvent(list.viewport(), screen()).press(1, QPoint(100, 280), list.viewport());
	for (int i = 1; i <= 5; ++i) {
		QTest::qWait(8);
		QTest::touchEvent(list.viewport(), screen()).move(1, QPoint(100, 280 - i * 50), list.viewport());
	}
	QTest::touchEvent(list.viewport(), screen()).release(1, QPoint(100, 63), list.viewport());
	QTest::qWait(300);
	check(scroller->state() == QScroller::Scrolling && list.at() > 260, "a flick runs on, though its lift is behind it");
	scroller->stop();

	// By a finger put down elsewhere than the last was lifted.
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	draw(list.viewport(), line(QPoint(100, 280), QPoint(100, 30), 2), 0, false, false);
	QTest::qWait(40);
	const bool ran = scroller->state() == QScroller::Scrolling;
	draw(list.viewport(), { QPoint(120, 250) }, 0, false);
	QTest::qWait(60);
	check(ran && scroller->state() == QScroller::Inactive && list.untouched(),
	      "and so one put down after a flick, elsewhere than that was lifted");

	// Caught and drawn on slowly: by hand, and not at the speed it had.
	scroller->scrollTo(QPointF(0, 20000), 6000);
	QTest::qWait(700);
	QTest::touchEvent(list.viewport(), screen()).press(1, QPoint(100, 250), list.viewport());
	QTest::qWait(30);
	const int from = list.at();
	for (int i = 1; i <= 25; ++i) {
		QTest::touchEvent(list.viewport(), screen()).move(1, QPoint(100, 250 - i * 2), list.viewport());
		QTest::qWait(16);
	}
	QTest::qWait(120);
	QTest::touchEvent(list.viewport(), screen()).release(1, QPoint(100, 200), list.viewport());
	at_rest(&list);
	std::printf("note: caught and drawn on by 50, the list went %d\n", list.at() - from);
	check(qAbs(list.at() - from - 45) <= 15, "caught and drawn on slowly it goes as far as the finger");
}

// Along the bar at the side of a list, from a part `down` of its height.
void along_bar(QListWidget &list, double down, int by, int still_first = 0)
{
	QScrollBar *bar = list.verticalScrollBar();
	const QPoint from(bar->width() / 2, int(bar->height() * down));
	draw(bar, by ? line(from, from + QPoint(0, by), 10) : QList<QPoint>{ from }, still_first);
	at_rest(&list);
}

void test_bar()
{
	{
		rows list(2000);
		QScrollBar *bar = list.verticalScrollBar();
		const int most = bar->maximum(), page = bar->pageStep();
		along_bar(list, 0.5, 0, 900);
		check(list.at() <= page, "a finger resting on the bar beside its handle does not page on and on");
		bar->setValue(0);
		// The handle's middle is some 25 pixels down, a finger's edge from it.
		along_bar(list, 0.14, 100);
		check(list.at() > most / 4 && list.at() < most / 2 && !bar->isSliderDown(),
		      "a long list goes with the handle of its bar");
		bar->setValue(most / 2);
		along_bar(list, 0.5, 4);
		check(qAbs(list.at() - most / 2) <= page, "a finger put on the handle and hardly moved moves nothing");
		bar->setValue(most / 2);
		along_bar(list, 0.9, -100);
		check(list.at() > most / 2 + 60 && list.at() < most / 2 + 1500,
		      "a finger beside the handle scrolls the list as it does on the rows");
		check(list.untouched(), "and none of it chooses a row");
		QScroller::scroller(list.viewport())->scrollTo(QPointF(0, most), 6000);
		QTest::qWait(700);
		QTest::mousePress(bar, Qt::LeftButton, Qt::NoModifier, QPoint(bar->width() / 2, bar->height() / 2));
		QTest::mouseRelease(bar, Qt::LeftButton, Qt::NoModifier, QPoint(bar->width() / 2, bar->height() / 2));
		const int now = list.at();
		QTest::qWait(100);
		check(list.at() == now, "a mouse on the bar of a running list stops it");
	}
	{
		rows list(30);
		const int all = list.verticalScrollBar()->maximum();
		check(all > 100 && all < 3 * list.verticalScrollBar()->pageStep(), "a list of a few pages");
		along_bar(list, 0.3, -60);
		check(list.at() > 20 && list.at() < 120, "whose handle is no handle to a finger: it scrolls as on the rows");
	}
}

void test_slider()
{
	QScrollArea area;
	QWidget *inside = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(inside);
	QSlider *slider = new QSlider(Qt::Horizontal);
	slider->setMinimumHeight(48);
	slider->setValue(50);
	column->addSpacing(200);
	column->addWidget(slider);
	column->addSpacing(1200);
	area.setWidget(inside);
	area.setWidgetResizable(true);
	area.resize(300, 400);
	qtkit_scroll_by_finger(&area);
	area.show();
	QTest::qWait(50);
	const QPoint handle(slider->width() / 2, slider->height() / 2);
	draw(slider, line(handle, handle - QPoint(0, 100), 10));
	check(area.verticalScrollBar()->value() > 60 && slider->value() == 50,
	      "a page drawn by a slider in it goes, and the slider stays");
	at_rest(&area);
	area.verticalScrollBar()->setValue(0);
	draw(slider, line(handle, handle + QPoint(70, 6), 10));
	check(slider->value() > 60 && area.verticalScrollBar()->value() == 0 && !slider->isSliderDown(),
	      "drawn along itself it goes, and the page stays");
}

// Rows of a list too short to scroll dragged across, the first of them chosen.
void test_short_list()
{
	QListWidget list;
	for (int i = 0; i < 4; ++i)
		list.addItem(QStringLiteral("row %1").arg(i));
	list.resize(300, 300);
	list.show();
	list.setCurrentRow(0);
	int clicked = 0;
	QObject::connect(&list, &QListWidget::itemClicked, [&] { ++clicked; });
	QTest::qWait(50);
	const auto at = [&](int row) { return list.visualItemRect(list.item(row)).center(); };
	finger(list.viewport(), at(1), at(3), 8);
	check(list.currentRow() == 0 && list.selectedItems() == QList{ list.item(0) } && clicked == 0,
	      "a finger drawn over a short list leaves the row that was chosen");
	finger(list.viewport(), at(2), at(2), 0);
	check(list.currentRow() == 2 && clicked == 1, "and a tap chooses");
	list.setSelectionMode(QAbstractItemView::ExtendedSelection);
	QTest::mousePress(list.viewport(), Qt::LeftButton, Qt::NoModifier, at(0));
	QTest::mouseMove(list.viewport(), at(2));
	QTest::mouseRelease(list.viewport(), Qt::LeftButton, Qt::NoModifier, at(2));
	check(list.selectedItems().size() == 3, "a mouse drawn over it chooses them all");
}

void test_header()
{
	QTableWidget table(3, 2);
	table.resize(400, 300);
	table.setColumnWidth(0, 100);
	table.show();
	QTest::qWait(50);
	QWidget *on = table.horizontalHeader()->viewport();
	const QPoint edge(99, on->height() / 2);
	finger(on, edge, edge + QPoint(80, 0), 10);
	check(table.columnWidth(0) > 160, "a finger makes a column wider by its header");

	QTableWidget wide(30, 8);
	wide.resize(300, 300);
	for (int column = 0; column < 8; ++column)
		wide.setColumnWidth(column, 100);
	qtkit_scroll_by_finger(&wide);
	wide.setSortingEnabled(true);
	wide.show();
	QTest::qWait(50);
	on = wide.horizontalHeader()->viewport();
	finger(on, edge, edge - QPoint(50, 0), 10);
	check(qAbs(wide.columnWidth(0) - 50) <= 2 && wide.horizontalScrollBar()->value() == 0,
	      "and narrower, the table standing still that could go along");
	const int sorted = wide.horizontalHeader()->sortIndicatorSection();
	finger(on, QPoint(220, 10), QPoint(100, 10), 10);
	check(wide.horizontalHeader()->sortIndicatorSection() == sorted && wide.horizontalScrollBar()->value() == 0,
	      "nor is it sorted or scrolled by a finger drawn along it");
}

// Each thing on a page that made something of the finger that scrolled it.
void test_page_of_fields()
{
	QScrollArea area;
	QWidget *inside = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(inside);
	QLineEdit *line = new QLineEdit(QStringLiteral("server.example.org"));
	QPlainTextEdit *text = new QPlainTextEdit(QStringLiteral("one line\nand another\nand a third"));
	text->setFixedHeight(80);
	QSpinBox *number = new QSpinBox;
	number->setRange(0, 1000);
	number->setValue(500);
	QLabel *label = new QLabel(QStringLiteral("<a href='x'>a link as wide as this</a>"));
	label->setTextFormat(Qt::RichText);
	QTabBar *tabs = new QTabBar;
	tabs->addTab(QStringLiteral("first"));
	tabs->addTab(QStringLiteral("second"));
	QToolButton *more = new QToolButton;
	QMenu menu;
	menu.addAction(QStringLiteral("one"));
	more->setText(QStringLiteral("more"));
	more->setMenu(&menu);
	more->setPopupMode(QToolButton::InstantPopup);
	QDial *dial = new QDial;
	QWidget *filler = new QWidget;
	filler->setMinimumHeight(1200);
	for (QWidget *each : QWidgetList{ line, text, number, label, tabs, more, dial, filler })
		column->addWidget(each, 0, Qt::AlignLeft);
	area.setWidget(inside);
	area.setWidgetResizable(true);
	area.resize(400, 700);
	qtkit_scroll_by_finger(&area);
	int links = 0, menus = 0;
	QObject::connect(label, &QLabel::linkActivated, [&] { ++links; });
	QObject::connect(&menu, &QMenu::aboutToShow, [&] {
		++menus;
		QTimer::singleShot(0, &menu, &QWidget::close);
	});
	area.show();
	area.activateWindow();
	QTest::qWait(50);
	// Up by a bow, from where `at` is on the page.
	const auto scrolls_from = [&](QWidget *on, const QPoint &at) {
		area.verticalScrollBar()->setValue(0);
		const QPoint from = on->mapTo(&area, at);
		finger(&area, from, from + QPoint(20, -90), 10);
		at_rest(&area);
		return area.verticalScrollBar()->value() > 0;
	};
	bool went = scrolls_from(line, QPoint(50, line->height() / 2));
	check(went && !line->hasSelectedText(), "a page dragged by a field chooses nothing in it");
	QTest::keyClick(line, Qt::Key_1);
	check(line->text().size() == 19, "and the next key writes over nothing");
	went = scrolls_from(text->viewport(), QPoint(50, 10));
	check(went && !text->textCursor().hasSelection(), "nor in a text that is written in");
	QStyleOptionSpinBox option;
	option.initFrom(number);
	option.subControls = QStyle::SC_All;
	const QPoint arrow = number->style()->subControlRect(QStyle::CC_SpinBox, &option, QStyle::SC_SpinBoxDown, number).center();
	went = scrolls_from(number, arrow);
	check(went && number->value() == 500, "nor counts by a spin box's arrow");
	went = scrolls_from(label, QPoint(50, label->height() / 2));
	check(went && links == 0, "nor opens a link");
	went = scrolls_from(tabs, tabs->tabRect(1).center());
	check(went && tabs->currentIndex() == 0, "nor turns to a tab");
	went = scrolls_from(more, more->rect().center());
	check(went && menus == 0, "nor opens a menu");

	area.verticalScrollBar()->setValue(0);
	const auto tapped = [&](QWidget *on, const QPoint &at) { tap(&area, on->mapTo(&area, at)); };
	tapped(number, arrow);
	tapped(label, QPoint(50, label->height() / 2));
	tapped(tabs, tabs->tabRect(1).center());
	tapped(more, more->rect().center());
	QTest::qWait(100);
	check(number->value() == 499 && links == 1 && tabs->currentIndex() == 1 && menus == 1, "a tap does each of them, once");
	const QPoint held = number->mapTo(&area, arrow);
	finger(&area, held, held, 0, 1500);
	check(number->value() < 497, "and an arrow that is held counts on");
	const QPoint side = dial->mapTo(&area, QPoint(8, dial->height() / 2));
	finger(&area, side, side + QPoint(20, -40), 10);
	check(area.verticalScrollBar()->value() == 0 && dial->value() > 0, "a dial is turned, and the page stands still");
}

// A link that asks something first, in a dialog with a combo box.
void test_dialog_from_a_link()
{
	QTextBrowser text;
	text.setOpenLinks(false);
	text.setHtml(QStringLiteral("<a href='x'>abcdefghijklmnopqrstuvwxyz</a>"));
	text.resize(300, 200);
	text.show();
	QTest::qWait(50);
	bool asked = false, by_press = false, by_lift = false;
	QObject::connect(&text, &QTextBrowser::anchorClicked, [&] {
		QDialog dialog;
		QVBoxLayout column(&dialog);
		QComboBox combo;
		combo.addItems({ QStringLiteral("one"), QStringLiteral("two") });
		column.addWidget(&combo);
		QTimer::singleShot(600, &dialog, [&] {
			asked = true;
			const QPoint at = combo.rect().center();
			QTest::touchEvent(&combo, screen()).press(1, at, &combo);
			QTest::qWait(50);
			by_press = combo.view()->isVisible();
			QTest::touchEvent(&combo, screen()).release(1, at, &combo);
			QTest::qWait(50);
			by_lift = combo.view()->isVisible();
			combo.hidePopup();
			dialog.reject();
		});
		dialog.exec();
	});
	const QPoint link(60, text.cursorRect().center().y());
	tap(text.viewport(), link);
	check(asked && !by_press && by_lift, "in a dialog a link opened, a combo box opens as the finger lifts");
}

void test_combo()
{
	QScrollArea area;
	QWidget *inside = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(inside);
	QComboBox *combo = new QComboBox;
	combo->addItems({ QStringLiteral("one"), QStringLiteral("two") });
	column->addSpacing(150);
	column->addWidget(combo);
	column->addSpacing(1200);
	area.setWidget(inside);
	area.setWidgetResizable(true);
	area.resize(300, 400);
	qtkit_scroll_by_finger(&area);
	area.show();
	QTest::qWait(50);
	const QPoint on_it = combo->mapTo(&area, combo->rect().center());
	finger(&area, on_it, on_it - QPoint(0, 100), 10);
	check(area.verticalScrollBar()->value() > 0 && !combo->view()->isVisible(),
	      "a page dragged by its combo box does not open it");
	at_rest(&area);
	area.verticalScrollBar()->setValue(0);
	tap(&area, on_it);
	QTest::qWait(50);
	check(combo->view()->isVisible(), "a tap on it does, and it stays open");
	combo->hidePopup();
}

// What a list's widget is told as it is given a press.
struct press_age : QObject {
	int had = -1;
	bool eventFilter(QObject *, QEvent *event) override
	{
		if (event->type() == QEvent::MouseButtonPress)
			had = qtkit_finger_down_for();
		return false;
	}
};

void test_down_for()
{
	rows list;
	press_age late, soon;
	list.viewport()->installEventFilter(&late);
	tap(list.viewport(), QPoint(50, 100), 700);
	check(late.had >= 450, "a list's late press says how long the finger was down by then");
	QTest::mousePress(list.viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(50, 100));
	check(late.had == 0, "a mouse's was not down before it");
	QTest::mouseRelease(list.viewport(), Qt::LeftButton, Qt::NoModifier, QPoint(50, 100));
	QPushButton button;
	button.resize(100, 100);
	button.show();
	QTest::qWait(50);
	button.installEventFilter(&soon);
	tap(&button, QPoint(50, 50));
	check(soon.had == 0, "nor a finger whose press came at once");
}

void test_hold()
{
	QListWidget list;
	list.addItems({ QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c") });
	list.setContextMenuPolicy(Qt::CustomContextMenu);
	list.resize(300, 300);
	list.show();
	QTest::qWait(50);
	int menus = 0, clicks = 0;
	QPoint where;
	QObject::connect(&list, &QWidget::customContextMenuRequested, [&](const QPoint &at) {
		++menus;
		where = at;
	});
	QObject::connect(&list, &QListWidget::itemClicked, [&] { ++clicks; });
	const QPoint row = list.visualItemRect(list.item(1)).center();
	tap(list.viewport(), row, 700);
	check(menus == 0, "Qt's own asks for no menu of a finger held");
	clicks = 0;
	qtkit_menu_on_hold(list.viewport());
	tap(list.viewport(), row, 700);
	check(menus == 1 && where == row && clicks == 0, "a finger held asks for the menu there, and clicks nothing");
	check(list.currentRow() == 1, "the row under it chosen, for the menu to be about");
	tap(list.viewport(), row);
	check(menus == 1 && clicks == 1, "a tap clicks and asks for none");
	finger(list.viewport(), row, row + QPoint(60, 0), 5, 700);
	check(menus == 1, "nor does a finger that moves");
	QTest::mousePress(list.viewport(), Qt::LeftButton, Qt::NoModifier, row);
	QTest::qWait(700);
	QTest::mouseRelease(list.viewport(), Qt::LeftButton, Qt::NoModifier, row);
	QTest::qWait(20);
	check(menus == 1, "nor a mouse held, which has a button for it");
	// A tap whose release is only heard after the program has been busy.
	for (const bool press : { true, false }) {
		QMouseEvent late(press ? QEvent::MouseButtonPress : QEvent::MouseButtonRelease, row, row,
		                 list.viewport()->mapToGlobal(row), Qt::LeftButton,
		                 press ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier, Qt::MouseEventSynthesizedByQt);
		late.setTimestamp(press ? 100000 : 100090);
		QApplication::sendEvent(list.viewport(), &late);
		QTest::qWait(press ? 700 : 20);
	}
	check(menus == 1, "nor a tap that a busy program hears late");
}

// Of a list that a screen reader chooses in as well, whose choice has no
// button down either.
void test_no_reader()
{
	{
		QListWidget list;
		list.addItems({ QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c") });
		list.resize(300, 300);
		qtkit_scroll_by_finger(&list);
		int read = 0, clicks = 0;
		qtkit_choose_by_screen_reader(&list, [&](const QModelIndex &) { ++read; });
		QObject::connect(&list, &QListWidget::itemClicked, [&] { ++clicks; });
		list.show();
		QTest::qWait(50);
		tap(list.viewport(), list.visualItemRect(list.item(1)).center());
		check(clicks == 1 && read == 0, "a tapped row is clicked, and is no screen reader's choice");
		const QPoint last = list.visualItemRect(list.item(2)).center();
		QTest::qWait(QApplication::doubleClickInterval() + 100);
		QTest::touchEvent(list.viewport(), screen()).press(1, last, list.viewport());
		QTest::qWait(700);
		check(list.currentRow() == 2, "a row held is chosen");
		QTouchEvent cancel(QEvent::TouchCancel, screen());
		QApplication::sendEvent(list.windowHandle(), &cancel);
		const QPoint in_window = list.viewport()->mapTo(&list, last);
		QMouseEvent release(QEvent::MouseButtonRelease, in_window, in_window, list.viewport()->mapToGlobal(last),
		                    Qt::LeftButton, Qt::NoButton, Qt::NoModifier, Qt::MouseEventNotSynthesized);
		QApplication::sendEvent(list.windowHandle(), &release);
		QTest::qWait(50);
		check(list.currentRow() == 1 && read == 0, "and the one before it again, the finger taken away, by no reader");
		list.setCurrentRow(0);
		QTest::qWait(20);
		read = 0;
		QAccessibleInterface *cell = QAccessible::queryAccessibleInterface(&list)->tableInterface()->cellAt(1, 0);
		cell->actionInterface()->doAction(QAccessibleActionInterface::toggleAction());
		QTest::qWait(20);
		check(read == 1, "a reader's choice after them is one");
	}
	// Where one click opens a file, it is an activation as well.
	class at_one_click : public QProxyStyle {
		int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *more) const override
		{
			return hint == SH_ItemView_ActivateItemOnSingleClick ? 1 : QProxyStyle::styleHint(hint, option, widget, more);
		}
	} style;
	qtkit_set_in_window(true);
	for (const bool one_click : { false, true }) {
		for (const bool by_mouse : { false, true }) {
			QWidget window;
			window.resize(360, 640);
			window.show();
			QTest::qWait(50);
			// Gone with its use, as a program's may be: a second choice read
			// its action, and ended the program.
			QMenu *menu = new QMenu(&window);
			menu->setAttribute(Qt::WA_DeleteOnClose);
			int done = 0;
			menu->addAction(QStringLiteral("first"));
			QObject::connect(menu->addAction(QStringLiteral("second")), &QAction::triggered, [&] { ++done; });
			qtkit_popup_menu(menu, &window, QPoint());
			QTest::qWait(50);
			QListWidget *list = qtkit_open_sheet() ? qtkit_open_sheet()->findChild<QListWidget *>() : nullptr;
			check(list != nullptr, "a menu's sheet to tap in");
			if (!list)
				continue;
			if (one_click)
				list->setStyle(&style);
			const QPoint second = list->visualItemRect(list->item(1)).center();
			if (by_mouse)
				QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, second);
			else
				tap(list->viewport(), second);
			QTest::qWait(50);
			check(done == 1, "a row of a menu's sheet does what it says once");
		}
	}
	qtkit_set_in_window(false);
}

void test_two_fingers()
{
	QWidget window;
	QHBoxLayout row(&window);
	QPushButton *left = new QPushButton(QStringLiteral("left"));
	QPushButton *right = new QPushButton(QStringLiteral("right"));
	row.addWidget(left);
	row.addWidget(right);
	window.show();
	QTest::qWait(50);
	const auto both_down = [&] {
		QTest::qWait(QApplication::doubleClickInterval() + 100);
		QTest::touchEvent(&window, screen()).press(1, left->rect().center(), left);
		QTest::qWait(20);
		QTest::touchEvent(&window, screen()).stationary(1).press(2, right->rect().center(), right);
		QTest::qWait(20);
		const bool down = left->isDown() && right->isDown();
		QTest::touchEvent(&window, screen())
		    .release(1, left->rect().center(), left)
		    .release(2, right->rect().center(), right);
		QTest::qWait(20);
		return down;
	};
	check(!both_down(), "Qt's own second finger presses nothing");
	int clicked = 0;
	for (QPushButton *button : { left, right }) {
		QObject::connect(button, &QPushButton::clicked, [&] { ++clicked; });
		qtkit_own_finger(button);
	}
	const bool held = both_down();
	check(held && clicked == 2, "two of them held at once, each by its own finger");
	for (QPushButton *button : { left, right })
		qtkit_own_finger(button, false);
	check(!both_down(), "and as before when it is turned off");
}

void test_caret()
{
	QScrollArea area;
	QWidget *inside = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(inside);
	column->addSpacing(350);
	QLineEdit *field = new QLineEdit;
	column->addWidget(field);
	column->addSpacing(300);
	area.setWidget(inside);
	area.setWidgetResizable(true);
	area.resize(300, 600);
	qtkit_keep_caret_in_sight(&area);
	area.show();
	area.activateWindow();
	field->setFocus();
	QTest::qWait(50);
	area.resize(300, 250);
	QTest::qWait(50);
	const int y = field->mapTo(area.viewport(), QPoint(0, 0)).y();
	check(y >= 0 && y + field->height() <= area.viewport()->height(),
	      "the field typed in is in sight above a keyboard");
	area.verticalScrollBar()->setValue(0);
	area.resize(300, 260);
	QTest::qWait(50);
	check(area.verticalScrollBar()->value() == 0, "and who then scrolls away is left there");
}

// The keyboard's Next, from a field at the top to one that is out of sight.
void test_next_field()
{
	QScrollArea area;
	QWidget *inside = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(inside);
	QLineEdit *first = new QLineEdit, *second = new QLineEdit;
	column->addWidget(first);
	column->addSpacing(900);
	column->addWidget(second);
	column->addSpacing(100);
	area.setWidget(inside);
	area.setWidgetResizable(true);
	area.resize(300, 300);
	area.show();
	area.activateWindow();
	first->setFocus();
	QTest::qWait(20);
	const auto seen = [&](const QLineEdit *field) {
		const int y = field->mapTo(area.viewport(), QPoint()).y();
		return y >= 0 && y + field->height() <= area.viewport()->height();
	};
	second->setFocus();
	QTest::qWait(20);
	check(!seen(second), "a desktop's page stays where it is as a program moves the focus");
	first->setFocus();
	qtkit_set_in_window(true);
	second->setFocus();
	QTest::qWait(20);
	check(seen(second), "a phone's shows the field that is written in next");
	area.verticalScrollBar()->setValue(100);
	QTest::qWait(850);
	check(area.verticalScrollBar()->value() == 100, "and not again over somebody who scrolls away at once");
	first->setFocus();
	second->setFocus();
	QTest::qWait(850);
	area.verticalScrollBar()->setValue(0);
	QTest::qWait(850);
	check(area.verticalScrollBar()->value() == 0, "once, and who then scrolls away is left there");
	qtkit_set_in_window(false);
}

}

void test_finger()
{
	test_scrolling();
	test_let_go();
	test_branches();
	test_lists();
	test_twice();
	test_any_drag_scrolls();
	test_running_list();
	test_bar();
	test_slider();
	test_text_to_read();
	test_short_list();
	test_combo();
	test_header();
	qtkit_keep_field_in_sight(*qApp);
	test_next_field();
	test_page_of_fields();
	test_dialog_from_a_link();
	test_down_for();
	test_hold();
	test_no_reader();
	test_two_fingers();
	test_caret();
}
