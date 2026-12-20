#include "list_checks.h"

#include "check.h"
#include "qtkit/qtkit_list.h"

#include <QApplication>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QScrollBar>
#include <QTableWidget>
#include <QTest>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <cstdio>

namespace {

void mouse(QWidget *on, QEvent::Type type, const QPoint &at)
{
	const bool down = type != QEvent::MouseButtonRelease;
	QMouseEvent event(type, at, on->mapToGlobal(at),
	                  type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
	                  down ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
	QApplication::sendEvent(on, &event);
}

// Takes hold of the right edge of `section` and moves it.
void drag(QHeaderView *header, int section, int by)
{
	const QPoint edge(header->sectionViewportPosition(section) + header->sectionSize(section) - 2,
	                  header->height() / 2);
	mouse(header->viewport(), QEvent::MouseMove, edge);
	mouse(header->viewport(), QEvent::MouseButtonPress, edge);
	mouse(header->viewport(), QEvent::MouseMove, edge + QPoint(by / 2, 0));
	mouse(header->viewport(), QEvent::MouseMove, edge + QPoint(by, 0));
	mouse(header->viewport(), QEvent::MouseButtonRelease, edge + QPoint(by, 0));
}

int across(const QHeaderView *header)
{
	return header->length();
}

void test_filling()
{
	QTreeWidget tree;
	qtkit_fill_column(&tree, 1);
	tree.setHeaderLabels({ QStringLiteral("a"), QStringLiteral("title"), QStringLiteral("c") });
	tree.resize(600, 200);
	tree.show();
	QApplication::processEvents();
	QHeaderView *header = tree.header();
	check(across(header) == tree.viewport()->width(), "the columns fill the view, made after the call");
	tree.resize(800, 200);
	QApplication::processEvents();
	check(across(header) == tree.viewport()->width(), "and when it is widened");

	const int before = header->sectionSize(0), filled = header->sectionSize(1);
	drag(header, 0, 40);
	check(header->sectionSize(0) == before + 40 && header->sectionSize(1) == filled - 40,
	      "a neighbour dragged takes from the filling one");
	header->resizeSection(1, 111);
	tree.resize(801, 200);
	QApplication::processEvents();
	check(across(header) == tree.viewport()->width(), "a program's own resize is not a person's choice");
	const int mine = header->sectionSize(1);
	drag(header, 1, 60);
	tree.resize(900, 200);
	QApplication::processEvents();
	check(header->sectionSize(1) == mine + 60, "dragged itself, the width is the person's from then on");

	QTableWidget table(2, 3);
	qtkit_fill_column(&table, 0);
	table.resize(500, 200);
	table.show();
	QApplication::processEvents();
	check(across(table.horizontalHeader()) == table.viewport()->width(), "a table's the same way");
}

void test_narrowing()
{
	QTreeWidget tree;
	tree.setHeaderLabels({ QStringLiteral("name"), QStringLiteral("key"), QStringLiteral("seen"),
	                       QStringLiteral("internal") });
	tree.setColumnHidden(3, true);
	qtkit_narrow_columns(&tree, { 2 }, 400);
	tree.resize(300, 200);
	tree.show();
	QApplication::processEvents();
	check(!tree.isColumnHidden(0) && tree.isColumnHidden(1) && !tree.isColumnHidden(2),
	      "a narrow tree keeps its first column and those it is told");
	tree.resize(500, 200);
	QApplication::processEvents();
	check(!tree.isColumnHidden(1) && tree.isColumnHidden(3),
	      "a wide one has them back, and not the one the program hid");
}

void test_wrapping()
{
	const QString line = QStringLiteral("a sentence of some length that a column of this width "
	                                    "has no room for on a line of its own");
	const auto row_height = [&](bool wrapping, int width, int column) {
		QTreeWidget tree;
		tree.setColumnCount(2);
		tree.setWordWrap(true);
		tree.header()->setStretchLastSection(false);
		if (wrapping)
			qtkit_wrap_columns(&tree, { column });
		QTreeWidgetItem *top = new QTreeWidgetItem(&tree);
		top->setText(column, line);
		tree.resize(600, 300);
		tree.show();
		QApplication::processEvents();
		tree.header()->resizeSection(column, width);
		QApplication::processEvents();
		return tree.visualItemRect(top).height();
	};
	const int one = row_height(false, 120, 1);
	check(one < 2 * QFontMetrics(QApplication::font()).height(),
	      "Qt gives wrapped text one line's height, or there is nothing to mend");
	std::printf("note: a row of one line is %d, wrapped at 120 px %d, at 560 %d\n", one,
	            row_height(true, 120, 1), row_height(true, 560, 1));
	check(row_height(true, 120, 1) > 3 * one, "wrapped text has its height");
	check(row_height(true, 560, 1) <= 2 * one, "and less of it in a wider column, dragged there");
	check(row_height(true, 120, 0) >= row_height(true, 120, 1),
	      "in the first column it is the width beside the branch that counts");
}

void test_place()
{
	QTreeWidget tree;
	tree.setColumnCount(2);
	tree.setSelectionMode(QAbstractItemView::ExtendedSelection);
	const auto fill = [&](int from) {
		tree.clear();
		for (int group = 0; group < 3; ++group) {
			QTreeWidgetItem *head = new QTreeWidgetItem(&tree, { QStringLiteral("group%1").arg(group) });
			for (int i = from; i < 60; ++i)
				new QTreeWidgetItem(head, { QStringLiteral("g%1 row%2").arg(group).arg(i) });
		}
	};
	tree.resize(300, 200);
	tree.show();
	fill(0);
	tree.topLevelItem(1)->setExpanded(true);
	QApplication::processEvents();
	tree.setCurrentItem(tree.topLevelItem(1)->child(5));
	tree.topLevelItem(1)->child(7)->setSelected(true);
	tree.verticalScrollBar()->setValue(40);
	const int down = tree.verticalScrollBar()->value();
	check(down > 0, "scrolled, or nothing is kept");
	{
		const qtkit_keep_place place(&tree);
		fill(6);
	}
	check(tree.verticalScrollBar()->value() == down, "the view is where it was scrolled");
	check(tree.topLevelItem(1)->isExpanded() && !tree.topLevelItem(0)->isExpanded(),
	      "the branch that was open is open");
	const QList<QTreeWidgetItem *> chosen = tree.selectedItems();
	check(chosen.size() == 1 && chosen.constFirst()->text(0) == QLatin1String("g1 row7"),
	      "the row chosen is chosen where it now is, and the one gone is not");

	QPlainTextEdit log;
	log.resize(200, 100);
	log.show();
	const QString lines = QStringLiteral("line\n").repeated(200);
	log.setPlainText(lines);
	QApplication::processEvents();
	log.verticalScrollBar()->setValue(50);
	{
		const qtkit_keep_place place(&log);
		log.setPlainText(lines);
	}
	check(log.verticalScrollBar()->value() == 50, "a text's place is kept too");
}

void test_clicks()
{
	for (const bool by_name : { false, true }) {
		QTreeWidget tree;
		const auto fill = [&] {
			tree.clear();
			for (int i = 0; i < 5; ++i)
				new QTreeWidgetItem(&tree, { QStringLiteral("row %1").arg(i) });
		};
		fill();
		tree.resize(300, 200);
		tree.show();
		QApplication::processEvents();
		if (by_name)
			qtkit_click_by_name(&tree);
		int clicks = 0, doubles = 0;
		QString which;
		QObject::connect(&tree, &QAbstractItemView::clicked, [&] { ++clicks; });
		QObject::connect(&tree, &QAbstractItemView::doubleClicked, [&](const QModelIndex &index) {
			++doubles;
			which = index.data().toString();
		});
		const QPoint at = tree.visualItemRect(tree.topLevelItem(2)).center();
		const auto twice = [&](bool remade) {
			clicks = doubles = 0;
			mouse(tree.viewport(), QEvent::MouseButtonPress, at);
			if (remade)
				fill();
			mouse(tree.viewport(), QEvent::MouseButtonRelease, at);
			QApplication::processEvents();
			if (remade)
				fill();
			mouse(tree.viewport(), QEvent::MouseButtonDblClick, at);
			mouse(tree.viewport(), QEvent::MouseButtonRelease, at);
			QApplication::processEvents();
		};
		twice(false);
		check(clicks == 1 && doubles == 1, "a double click is one click and one double");
		twice(true);
		if (by_name)
			check(doubles == 1 && which == QLatin1String("row 2") && clicks >= 1,
			      "on a list remade meanwhile as well, by the row's name");
		else
			check(doubles == 0, "which Qt's own loses on a list remade meanwhile");
	}
}

void test_keys()
{
	for (const bool helped : { false, true }) {
		QWidget window;
		QVBoxLayout column(&window);
		QLineEdit before;
		QListWidget list;
		list.addItems({ "a", "b", "c" });
		list.item(2)->setFlags(Qt::NoItemFlags);
		column.addWidget(&before);
		column.addWidget(&list);
		QStringList opened, asked;
		int told = 0;
		QObject::connect(&list, &QListWidget::currentRowChanged, [&] { ++told; });
		if (helped)
			qtkit_open_by_keys(&list, [&](const QModelIndex &at) { opened << at.data().toString(); },
			                   [&](const QModelIndex &at, const QPoint &) { asked << at.data().toString(); });
		window.show();
		window.activateWindow();
		before.setFocus();
		QApplication::processEvents();
		list.setFocus(Qt::TabFocusReason);
		QApplication::processEvents();
		if (!helped) {
			check(list.currentRow() == 0, "Qt marks a list's first row as it gets the keyboard");
			continue;
		}
		check(list.hasFocus() && list.currentRow() == -1 && told == 0, "helped, none is until somebody goes to one");
		QTest::keyClick(&list, Qt::Key_Return);
		check(opened.isEmpty(), "and there is none to open");
		QTest::keyClick(&list, Qt::Key_Down);
		check(list.currentRow() == 0, "the first arrow goes to the first");
		QTest::keyClick(&list, Qt::Key_Down);
		for (const int key : { Qt::Key_Return, Qt::Key_Enter, Qt::Key_Space, Qt::Key_Select })
			QTest::keyClick(&list, Qt::Key(key));
		check(opened == QStringList({ "b", "b", "b", "b" }), "each of the four keys opens the row gone to");
		QKeyEvent held(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, QString(), true);
		QApplication::sendEvent(&list, &held);
		check(opened.size() == 4, "once, however long it is held");
		QTest::keyClick(&list, Qt::Key_Menu);
		QTest::keyClick(&list, Qt::Key_F10, Qt::ShiftModifier);
		QTest::keyClick(&list, Qt::Key_F10);
		check(asked == QStringList({ "b", "b" }), "Menu and Shift+F10 ask for its menu");
		list.setCurrentRow(2);
		QTest::keyClick(&list, Qt::Key_Return);
		check(opened.size() == 4, "a row that is off is not opened");
	}
}

}

void test_list()
{
	test_keys();
	test_clicks();
	test_filling();
	test_narrowing();
	test_wrapping();
	test_place();
}
