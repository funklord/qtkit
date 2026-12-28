#include "list_checks.h"

#include "check.h"
#include "qtkit/qtkit_contrast.h"
#include "qtkit/qtkit_list.h"
#include "qtkit/qtkit_refill.h"
#include "qtkit/qtkit_style.h"

#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QDialog>
#include <QDialogButtonBox>
#include <QHeaderView>
#include <QImage>
#include <QInputMethodQueryEvent>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QTimer>
#include <QListWidget>
#include <QMenu>
#include <QMouseEvent>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollBar>
#include <QStandardItemModel>
#include <QTableWidget>
#include <QTest>
#include <QTreeWidget>
#include <QVBoxLayout>

#include <algorithm>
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

	QTreeWidget menued;
	menued.setHeaderLabels({ QStringLiteral("a"), QStringLiteral("title") });
	qtkit_fill_column(&menued, 1);
	menued.resize(400, 200);
	menued.show();
	QApplication::processEvents();
	QTest::mousePress(menued.header()->viewport(), Qt::RightButton, {}, QPoint(20, 5));
	menued.header()->resizeSection(1, 90);
	menued.resize(500, 200);
	QApplication::processEvents();
	check(across(menued.header()) == menued.viewport()->width(),
	      "a right press, whose menu takes the release, is no hold on a column");
	// Let go of elsewhere: QTest has it down in every check after this.
	QTest::mouseRelease(&menued, Qt::RightButton);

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

	QTreeWidget filled;
	filled.setHeaderLabels({ QStringLiteral("name"), QStringLiteral("key"), QStringLiteral("notes") });
	qtkit_fill_column(&filled, 2);
	qtkit_narrow_columns(&filled, { 1 }, 400);
	filled.resize(500, 200);
	filled.show();
	QTest::qWait(50);
	const int first = filled.columnWidth(0);
	filled.resize(300, 200);
	QTest::qWait(50);
	check(filled.columnWidth(0) + filled.columnWidth(1) == filled.viewport()->width() &&
	          filled.horizontalScrollBar()->maximum() == 0,
	      "with the column that fills hidden the first has its room, and there is nowhere to scroll to");
	filled.resize(500, 200);
	QTest::qWait(50);
	check(filled.columnWidth(0) == first && filled.header()->length() == filled.viewport()->width(),
	      "and gives it back");
	filled.resize(300, 200);
	QTest::qWait(50);
	filled.setColumnWidth(0, 170);
	filled.resize(500, 200);
	QTest::qWait(50);
	check(filled.columnWidth(0) == 170, "but for a width that the program gave it meanwhile");
	filled.header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
	filled.resize(300, 200);
	QTest::qWait(50);
	filled.resize(500, 200);
	QTest::qWait(50);
	check(filled.columnWidth(0) == 170, "also beside a column that Qt fits to its words");
	qtkit_fill_column(&filled, 2);
	filled.resize(300, 200);
	QTest::qWait(50);
	filled.resize(500, 200);
	QTest::qWait(50);
	check(filled.columnWidth(0) == 170 && filled.header()->length() == filled.viewport()->width(),
	      "and where the program asked for it twice");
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

	tree.setCurrentItem(tree.topLevelItem(1)->child(5));
	tree.topLevelItem(1)->setExpanded(false);
	QApplication::processEvents();
	check(tree.currentItem()->parent() && !tree.topLevelItem(1)->isExpanded(),
	      "a branch is folded over the current row, or there is nothing to keep");
	{
		const qtkit_keep_place place(&tree);
		fill(6);
	}
	QApplication::processEvents();
	check(!tree.topLevelItem(1)->isExpanded() && tree.currentItem() && tree.currentItem()->text(0) == QLatin1String("g1 row11"),
	      "it stays folded, with the row current in it");
	check(tree.hasAutoScroll(), "and the keys take the view along as before");

	{
		QTreeWidget twins;
		const auto grow = [&] {
			twins.clear();
			for (const char *name : { "one", "two" }) {
				QTreeWidgetItem *top = new QTreeWidgetItem(&twins, { QString::fromLatin1(name) });
				for (const char *same : { "src", "test" })
					new QTreeWidgetItem(new QTreeWidgetItem(top, { QString::fromLatin1(same) }), { QStringLiteral("file") });
			}
		};
		grow();
		twins.show();
		twins.topLevelItem(1)->child(0)->setExpanded(true);
		{
			const qtkit_keep_place place(&twins);
			grow();
		}
		check(!twins.topLevelItem(0)->child(0)->isExpanded() && twins.topLevelItem(1)->child(0)->isExpanded(),
		      "of two branches of one name, the one that was open is");
		const auto file = [&](int top) { return twins.topLevelItem(top)->child(0)->child(0); };
		twins.setCurrentItem(file(1));
		{
			const qtkit_keep_place place(&twins);
			grow();
		}
		check(twins.selectedItems() == QList<QTreeWidgetItem *>{ file(1) } && twins.currentItem() == file(1),
		      "and of two rows of one name, the one that was chosen");
		{
			const qtkit_keep_place place(&twins);
			grow();
			delete file(1);
		}
		check(twins.selectedItems().isEmpty(), "which is not the other once it is gone");
		file(0)->setText(0, QStringLiteral("alone"));
		twins.setCurrentItem(file(0));
		{
			const qtkit_keep_place place(&twins);
			grow();
			file(0)->setText(0, QStringLiteral("alone"));
			QTreeWidgetItem *moved = file(0);
			twins.topLevelItem(0)->child(0)->removeChild(moved);
			twins.topLevelItem(1)->child(1)->addChild(moved);
		}
		check(twins.selectedItems().size() == 1 && twins.selectedItems().constFirst()->text(0) == QLatin1String("alone"),
		      "and one moved to another branch is chosen there");
	}
	{
		QListWidget same;
		same.setSelectionMode(QAbstractItemView::ExtendedSelection);
		const auto fill = [&](const QStringList &names) {
			same.clear();
			same.addItems(names);
		};
		const auto chosen = [&] {
			QList<int> rows;
			for (const QModelIndex &at : same.selectionModel()->selectedIndexes())
				rows << at.row();
			std::sort(rows.begin(), rows.end());
			return rows;
		};
		const QStringList names{ "alice", "bob", "bob", "bob" };
		fill(names);
		same.setCurrentRow(2);
		{
			const qtkit_keep_place place(&same);
			fill(names);
		}
		check(chosen() == QList<int>{ 2 } && same.currentRow() == 2, "of rows of one name in one place, the one that was chosen");
		same.item(3)->setSelected(true);
		{
			const qtkit_keep_place place(&same);
			fill(QStringList{ "zoe" } + names);
		}
		check(chosen() == QList<int>{ 3, 4 }, "and both of two, wherever they are now");
		{
			const qtkit_keep_place place(&same);
			fill({ "alice", "bob" });
		}
		check(chosen().isEmpty(), "with fewer of them nobody can tell which, and none is");
		for (const QString &name : { QString(), QStringLiteral("disk") }) {
			QTreeWidget headings;
			const auto put = [&](int many) {
				headings.clear();
				for (int i = 0; i < many; ++i)
					new QTreeWidgetItem(new QTreeWidgetItem(&headings, { name }), { QStringLiteral("part") });
			};
			put(3);
			headings.topLevelItem(0)->setExpanded(true);
			{
				const qtkit_keep_place place(&headings);
				put(2);
			}
			check(!headings.topLevelItem(1)->isExpanded(), "nor is one of them opened as the first of them was");
		}
		QTreeWidget twins;
		const auto grow = [&] {
			twins.clear();
			for (int i = 0; i < 3; ++i)
				new QTreeWidgetItem(new QTreeWidgetItem(&twins, { QStringLiteral("disk") }), { QStringLiteral("part") });
		};
		grow();
		twins.show();
		twins.topLevelItem(2)->setExpanded(true);
		twins.setCurrentItem(twins.topLevelItem(2)->child(0));
		{
			const qtkit_keep_place place(&twins);
			grow();
		}
		check(!twins.topLevelItem(0)->isExpanded() && twins.topLevelItem(2)->isExpanded() &&
		          twins.currentItem() == twins.topLevelItem(2)->child(0),
		      "and so with branches, and what is in them");
	}

	{
		QTableWidget cells(3, 3);
		const auto fill = [&] {
			cells.setRowCount(0);
			cells.setRowCount(3);
			for (int cell = 0; cell < 9; ++cell)
				cells.setItem(cell / 3, cell % 3, new QTableWidgetItem(QString::number(cell)));
		};
		fill();
		cells.setCurrentCell(1, 2);
		cells.item(2, 1)->setSelected(true);
		{
			const qtkit_keep_place place(&cells);
			fill();
		}
		check(cells.currentRow() == 1 && cells.currentColumn() == 2, "the cell somebody has come to by the keys is kept");
		check(cells.selectedItems().size() == 2 && cells.item(1, 2)->isSelected() && cells.item(2, 1)->isSelected(),
		      "and the cells chosen, where cells are");
	}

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

void test_empty()
{
	QListWidget list;
	list.resize(300, 200);
	list.show();
	qtkit_say_when_empty(&list, QStringLiteral("No hosts yet"));
	const QLabel *words = list.findChild<QLabel *>(QStringLiteral("qtkit_empty_words"));
	const auto shown = [&] {
		QTest::qWait(40);
		return words && words->isVisible();
	};
	check(shown() && words->text() == QLatin1String("No hosts yet") && words->size() == list.viewport()->size(),
	      "an empty list says why");
	list.addItems({ "one", "two" });
	check(!shown(), "and nothing over a row");
	list.item(0)->setHidden(true);
	list.item(1)->setHidden(true);
	qtkit_say_when_empty(&list, QStringLiteral("No host has that in it"));
	check(shown() && list.findChildren<QLabel *>(QStringLiteral("qtkit_empty_words")).size() == 1,
	      "with every row hidden by a filter it says so");
	list.item(1)->setHidden(false);
	check(!shown(), "until one is found");
	list.clear();
	check(shown(), "cleared, it says it again");
	qtkit_say_when_empty(&list, QString());
	check(!shown(), "and with no words, nothing");

	QStandardItemModel model(1, 1), none;
	QTreeView *tree = new QTreeView;
	tree->setModel(&none);
	tree->resize(300, 200);
	tree->show();
	qtkit_say_when_empty(tree, QStringLiteral("Nothing"));
	words = tree->findChild<QLabel *>(QStringLiteral("qtkit_empty_words"));
	check(shown(), "a tree the same");
	tree->setModel(&model);
	check(!shown(), "and by the model it is given later");
	delete tree;

	QListView dark;
	dark.setStyleSheet(QStringLiteral("QListView { background: #202020; color: #e0e0e0; }"));
	dark.resize(300, 200);
	qtkit_say_when_empty(&dark, QStringLiteral("WWWW WWWW"));
	dark.show();
	QTest::qWait(40);
	const QImage drawn = dark.viewport()->grab().toImage();
	double most = 0;
	for (int y = 0; y < drawn.height(); ++y)
		for (int x = 0; x < drawn.width(); ++x)
			most = qMax(most, qtkit_contrast(drawn.pixelColor(x, y), QColor(0x20, 0x20, 0x20)));
	check(most >= 4.4, "on a style sheet's ground it can be read");
}

void test_sorted_by_value()
{
	QTreeWidget tree;
	tree.setColumnCount(2);
	tree.setSortingEnabled(true);
	const QList<QPair<QString, QVariant>> prices = { { QStringLiteral("900"), 900 },
		{ QStringLiteral("none"), {} }, { QStringLiteral("1 200"), 1200 }, { QStringLiteral("35"), 35 } };
	for (const auto &[words, value] : prices) {
		qtkit_sorted_item *item = new qtkit_sorted_item(&tree, { words, words });
		if (value.isValid())
			item->set_value(1, value);
	}
	const auto sorted = [&](int column, Qt::SortOrder order) {
		tree.sortByColumn(column, order);
		QStringList all;
		for (int row = 0; row < tree.topLevelItemCount(); ++row)
			all << tree.topLevelItem(row)->text(0);
		return all.join(QLatin1Char('/'));
	};
	check(sorted(1, Qt::AscendingOrder) == QLatin1String("35/900/1 200/none") &&
	          sorted(1, Qt::DescendingOrder) == QLatin1String("1 200/900/35/none"),
	      "rows sort by what they are worth, one worth nothing last");
	check(sorted(0, Qt::AscendingOrder) == QLatin1String("1 200/35/900/none"), "and by their words where none was given");
}

void test_many_chosen()
{
	QTableWidget table(1500, 5);
	for (int row = 0; row < table.rowCount(); ++row)
		for (int column = 0; column < table.columnCount(); ++column)
			table.setItem(row, column, new QTableWidgetItem(QString::number(row)));
	table.selectAll();
	int told = 0;
	QObject::connect(table.selectionModel(), &QItemSelectionModel::selectionChanged, [&] { ++told; });
	{
		const qtkit_keep_place place(&table);
		table.clearSelection();
		told = 0;
	}
	check(told == 1 && table.selectionModel()->selectedIndexes().size() == 7500, "many cells are chosen again at once");

	// Filled where it stands, and not cleared first.
	QTableWidget still(0, 2);
	still.setSelectionBehavior(QAbstractItemView::SelectRows);
	const auto fill = [&](const QString &names) {
		still.setRowCount(names.size());
		for (int row = 0; row < names.size(); ++row)
			for (int column = 0; column < 2; ++column)
				still.setItem(row, column, new QTableWidgetItem(QString(names.at(row))));
	};
	const auto after = [&](const QString &before, int choose, const QString &now) {
		fill(before);
		still.selectRow(choose);
		{
			const qtkit_keep_place place(&still);
			fill(now);
		}
		QString chosen;
		for (const QModelIndex &row : still.selectionModel()->selectedRows())
			chosen += row.data().toString();
		return chosen + QLatin1Char('/') + still.currentIndex().data().toString();
	};
	check(after(QStringLiteral("abc"), 1, QStringLiteral("xabc")) == QLatin1String("b/b"),
	      "in a table filled in place the row chosen is followed, and the one at its number let go of");
	check(after(QStringLiteral("abc"), 1, QStringLiteral("ac")) == QLatin1String("/") &&
	          after(QStringLiteral("abc"), 2, QStringLiteral("ab")) == QLatin1String("/"),
	      "one taken away leaves no other chosen in its place");
	fill(QStringLiteral("abc"));
	still.selectRow(1);
	int changes = 0;
	QObject::connect(still.selectionModel(), &QItemSelectionModel::selectionChanged, [&] { ++changes; });
	{
		const qtkit_keep_place place(&still);
		fill(QStringLiteral("abc"));
	}
	check(changes == 0 && still.currentRow() == 1, "and where nothing moved nothing is said");
}

// What a program does within a call of ours takes away what called it.
void test_taken_away()
{
	{
		QTreeWidget tree;
		tree.setColumnCount(3);
		qtkit_fill_column(&tree, 1);
		qtkit_narrow_columns(&tree, { 1 }, 400);
		tree.setHeader(new QHeaderView(Qt::Horizontal));
		tree.resize(300, 200);
		tree.show();
		tree.resize(500, 200);
		QTest::qWait(10);
		check(tree.header()->count() == 3, "a list given another header goes on");
	}
	const QString said = QStringLiteral("what the program holds, longer than a string keeps in itself");
	QStringList heard;
	QWidget window;
	const auto page_of = [&] {
		QTreeWidget *tree = new QTreeWidget(&window);
		new QTreeWidgetItem(tree, { QStringLiteral("row") });
		tree->setCurrentItem(tree->topLevelItem(0));
		return tree;
	};
	window.show();
	QTreeWidget *tree = page_of();
	tree->show();
	qtkit_open_by_keys(tree, [&heard, tree, said](const QModelIndex &) {
		delete tree;
		heard << said;
	});
	QKeyEvent pressed(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier);
	QApplication::sendEvent(tree, &pressed);
	tree = page_of();
	tree->show();
	qtkit_refill *refill = new qtkit_refill(tree, [&heard, tree, said] {
		delete tree;
		heard << said;
	});
	refill->ask();
	check(heard == QStringList({ said, said }), "and one taken away by what it called does the rest");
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
		{
			// A program that is busy hears it all at once.
			clicks = doubles = 0;
			for (const QEvent::Type type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease, QEvent::MouseButtonDblClick,
			                                 QEvent::MouseButtonRelease })
				mouse(tree.viewport(), type, at);
			QApplication::processEvents();
			check(clicks == 1 && doubles == 1, "a double click heard all at once is told once");
			QTreeWidgetItem *branch = tree.topLevelItem(1);
			new QTreeWidgetItem(branch, { QStringLiteral("under it") });
			QApplication::processEvents();
			clicks = 0;
			const QRect row = tree.visualItemRect(branch);
			const QPoint arrow(row.left() - tree.indentation() / 2, row.center().y());
			mouse(tree.viewport(), QEvent::MouseButtonPress, arrow);
			mouse(tree.viewport(), QEvent::MouseButtonRelease, arrow);
			QApplication::processEvents();
			check(branch->isExpanded() && clicks == 0, "a branch opened by its arrow is not clicked");
			branch->setExpanded(false);
		}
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

bool asks_keyboard(QWidget *of)
{
	QInputMethodQueryEvent asked(Qt::ImEnabled);
	QApplication::sendEvent(of, &asked);
	return asked.value(Qt::ImEnabled).toBool();
}

// Before anything has made the program's lists still, and after.
// Tried by the keys alone, in a dialog whose OK Return would press.
void test_find_by_keys()
{
	QDialog dialog;
	QVBoxLayout column(&dialog);
	QLineEdit find, other;
	QTreeWidget tree;
	QDialogButtonBox buttons(QDialogButtonBox::Ok);
	int accepted = 0;
	QObject::connect(&buttons, &QDialogButtonBox::accepted, [&] { ++accepted; });
	for (QWidget *widget : std::initializer_list<QWidget *>{ &find, &other, &tree, &buttons })
		column.addWidget(widget);
	// A day, as a heading, and what was on it.
	for (const char *day : { "today", "before" }) {
		QTreeWidgetItem *heading = new QTreeWidgetItem(&tree, { QString::fromLatin1(day) });
		heading->setFlags(Qt::ItemIsEnabled);
		for (const char *row : { "one", "two" })
			new QTreeWidgetItem(heading, { QString::fromLatin1(row) });
		heading->setExpanded(true);
	}
	buttons.button(QDialogButtonBox::Ok)->setDefault(true);
	dialog.show();
	dialog.activateWindow();
	QTreeWidgetItem *today = tree.topLevelItem(0), *before = tree.topLevelItem(1);

	other.setFocus();
	QTest::keyClick(&other, Qt::Key_Down);
	check(dialog.focusWidget() == &other, "by Qt, Down in a field does nothing");
	QTest::keyClick(&other, Qt::Key_Return);
	check(accepted == 1, "and Return is the dialog's OK");

	QStringList opened;
	qtkit_find_by_keys(&find, &tree, [&](const QModelIndex &row) { opened << row.data().toString(); });
	find.setFocus();
	QTest::keyClick(&find, Qt::Key_Return);
	check(accepted == 1 && opened == QStringList{ QStringLiteral("one") }, "Return opens the first found, and is no OK");
	QTest::keyClick(&find, Qt::Key_Down);
	check(dialog.focusWidget() == &tree && tree.currentItem() == today->child(0), "Down goes into it, past the heading");
	QTest::keyClick(&tree, Qt::Key_Down);
	find.setFocus();
	QTest::keyClick(&find, Qt::Key_Down);
	check(tree.currentItem() == today->child(1), "and to the row chosen, where one is");
	// The search has left out the first day, with the row that was chosen.
	today->setHidden(true);
	find.setFocus();
	QTest::keyClick(&find, Qt::Key_Down);
	check(tree.currentItem() == before->child(0), "or the first there is, where that one is gone");
	before->setHidden(true);
	find.setFocus();
	QTest::keyClick(&find, Qt::Key_Down);
	QTest::keyClick(&find, Qt::Key_Return);
	check(dialog.focusWidget() == &find && opened.size() == 1 && accepted == 1, "nothing found, nothing is done");
}

void test_stillness()
{
	QTreeWidget tree;
	tree.setColumnCount(2);
	for (int i = 0; i < 40; ++i)
		new QTreeWidgetItem(&tree, { QStringLiteral("row %1").arg(i), QStringLiteral("more") });
	tree.setEditTriggers(QAbstractItemView::NoEditTriggers);
	tree.topLevelItem(3)->setFlags(tree.topLevelItem(3)->flags() | Qt::ItemIsEditable);
	tree.setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
	tree.header()->setStretchLastSection(false);
	tree.resize(200, 200);
	tree.show();
	tree.header()->resizeSection(0, 600);
	tree.activateWindow();
	QApplication::processEvents();
	QScrollBar *across = tree.horizontalScrollBar();
	// What is waited for is a double click's time and 100 ms.
	const int usual = QApplication::doubleClickInterval();
	QApplication::setDoubleClickInterval(50);
	const auto tap = [&] {
		across->setValue(300);
		const QPoint at(100, tree.visualItemRect(tree.topLevelItem(3)).center().y());
		mouse(tree.viewport(), QEvent::MouseButtonPress, at);
		mouse(tree.viewport(), QEvent::MouseButtonRelease, at);
		QTest::qWait(400);
		return across->value();
	};
	check(tap() == 0 && tree.currentItem() == tree.topLevelItem(3), "Qt scrolls a tree sideways after a tap on a row");
	check(asks_keyboard(&tree), "and has it ask for a keyboard where nothing can be edited");

	qtkit_still_lists(*qApp);
	tree.setCurrentItem(nullptr);
	check(tap() == 300 && tree.currentItem() == tree.topLevelItem(3), "with the call it stays, and the row is chosen");
	check(tree.hasAutoScroll(), "it scrolls by itself again after that");
	tree.setFocus();
	QTest::keyClick(&tree, Qt::Key_End);
	check(tree.verticalScrollBar()->value() > 0, "as the keys have it do");
	tree.setCurrentItem(tree.topLevelItem(3));
	check(!asks_keyboard(&tree), "it asks for no keyboard");
	QTableWidget table(2, 2);
	table.setItem(0, 0, new QTableWidgetItem(QStringLiteral("cell")));
	table.show();
	table.setCurrentCell(0, 0);
	check(table.editTriggers() & QAbstractItemView::AnyKeyPressed, "a table is edited by any key as Qt has it");
	const bool touch = qtkit_touch();
	qtkit_set_touch(false);
	check(asks_keyboard(&table), "one edited by any key still does on a desk");
	qtkit_set_finger(1);
	qtkit_set_touch(true);
	check(!asks_keyboard(&table), "and by touch does not");
	qtkit_set_finger(-1);
	QLineEdit field;
	field.show();
	check(asks_keyboard(&field), "a field does");
	qtkit_set_touch(touch);
	QApplication::setDoubleClickInterval(usual);
}

void ask_menu(QWidget *on, const QPoint &at)
{
	QContextMenuEvent event(QContextMenuEvent::Mouse, at, on->mapToGlobal(at));
	QApplication::sendEvent(on, &event);
	QApplication::processEvents();
}

class widget_asked : public QWidget {
public:
	int asked = 0;

protected:
	void contextMenuEvent(QContextMenuEvent *event) override
	{
		++asked;
		event->ignore();
	}
};

class tree_with_menu : public QTreeWidget {
public:
	int asked = 0;

protected:
	void contextMenuEvent(QContextMenuEvent *event) override
	{
		++asked;
		event->accept();
	}
};

struct listed : QDialog {
	listed() : column(this)
	{
		list.addItem(QStringLiteral("row"));
		column.addWidget(&list);
		show();
	}
	// How many rows a right click's menu has.
	qsizetype offered()
	{
		ask_menu(list.viewport(), list.visualItemRect(list.item(0)).center());
		QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
		const qsizetype rows = menu ? menu->actions().size() : 0;
		if (menu)
			menu->close();
		return rows;
	}
	QVBoxLayout column;
	QListWidget list;
};

struct listed_with_menu : listed {
	void contextMenuEvent(QContextMenuEvent *event) override
	{
		QMenu menu;
		menu.addAction(QStringLiteral("one"));
		menu.addAction(QStringLiteral("two"));
		QTimer::singleShot(0, &menu, [&] {
			++shown;
			menu.close();
		});
		menu.exec(event->globalPos());
	}
	int shown = 0;
};

// Opened by what its owner's menu was asked for, as Settings is.
struct opener : QWidget {
	void contextMenuEvent(QContextMenuEvent *) override
	{
		listed one;
		QTimer::singleShot(0, &one, [&] {
			offered = one.offered();
			one.close();
		});
		one.exec();
	}
	qsizetype offered = -1;
};

void test_copying_in_dialogs()
{
	check(listed().offered() == 1, "a list in a dialog has its Copy");
	listed_with_menu own;
	check(own.offered() == 0 && own.shown == 1, "but where the dialog has a menu that is all");
	opener around;
	QVBoxLayout in(&around);
	QListWidget *bare = new QListWidget;
	in.addWidget(bare);
	around.show();
	ask_menu(bare->viewport(), QPoint(5, 5));
	check(around.offered == 1, "and in one opened by a menu's row");
}

void test_copying()
{
	QTreeWidget tree;
	tree.setColumnCount(3);
	tree.setSelectionMode(QAbstractItemView::ExtendedSelection);
	for (const char *branch : { "a", "b" }) {
		QTreeWidgetItem *top = new QTreeWidgetItem(&tree, { QLatin1String(branch), "1", "x" });
		new QTreeWidgetItem(top, { QLatin1String(branch) + QStringLiteral(" in"), "2", "y" });
	}
	tree.expandAll();
	tree.show();
	tree.topLevelItem(1)->child(0)->setSelected(true);
	tree.topLevelItem(0)->child(0)->setSelected(true);
	tree.topLevelItem(1)->setSelected(true);
	QClipboard *board = QApplication::clipboard();
	board->setText(QStringLiteral("before"));
	QTest::keyClick(&tree, Qt::Key_C, Qt::ControlModifier);
	const bool one_cell = board->text() != QLatin1String("a in\t2\ty\nb\t1\tx\nb in\t2\ty");
	check(one_cell, "Qt's Ctrl+C leaves rows behind");

	qtkit_copy_from_lists(*qApp);
	QTest::keyClick(&tree, Qt::Key_C, Qt::ControlModifier);
	check(board->text() == QLatin1String("a in\t2\ty\nb\t1\tx\nb in\t2\ty"),
	      "with the call every chosen row is copied, in order, each under its branch");
	tree.header()->moveSection(2, 0);
	tree.setColumnHidden(1, true);
	check(qtkit_chosen_text(&tree).startsWith(QLatin1String("y\ta in\n")), "the columns as they are shown");
	tree.header()->moveSection(0, 2);
	tree.setColumnHidden(1, false);

	ask_menu(tree.viewport(), tree.visualItemRect(tree.topLevelItem(0)->child(0)).center());
	QMenu *menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
	check(menu && menu->actions().size() == 1, "a right click offers it");
	board->clear();
	if (menu) {
		menu->actions().constFirst()->trigger();
		menu->close();
	}
	check(board->text().count(QLatin1Char('\n')) == 2, "and does it");
	tree.clearSelection();
	tree.setSelectionMode(QAbstractItemView::NoSelection);
	ask_menu(tree.viewport(), tree.visualItemRect(tree.topLevelItem(1)).center());
	menu = qobject_cast<QMenu *>(QApplication::activePopupWidget());
	if (menu) {
		menu->actions().constFirst()->trigger();
		menu->close();
	}
	check(board->text() == QLatin1String("b\t1\tx"), "where nothing can be chosen, the row pointed at");

	tree_with_menu own;
	own.addTopLevelItem(new QTreeWidgetItem(QStringList{ "row" }));
	own.show();
	ask_menu(own.viewport(), own.visualItemRect(own.topLevelItem(0)).center());
	check(own.asked == 1 && !QApplication::activePopupWidget(), "a list with a menu by its own handler keeps it");
	QTreeWidget signalled;
	signalled.addTopLevelItem(new QTreeWidgetItem(QStringList{ "row" }));
	signalled.setContextMenuPolicy(Qt::CustomContextMenu);
	int asked = 0;
	QObject::connect(&signalled, &QWidget::customContextMenuRequested, [&] { ++asked; });
	signalled.show();
	ask_menu(signalled.viewport(), signalled.visualItemRect(signalled.topLevelItem(0)).center());
	check(asked == 1 && !QApplication::activePopupWidget(), "and one by its signal");

	QTableWidget table(2, 2);
	for (int cell = 0; cell < 4; ++cell)
		table.setItem(cell / 2, cell % 2, new QTableWidgetItem(QString::number(cell)));
	table.verticalHeader()->moveSection(1, 0);
	table.selectAll();
	check(qtkit_chosen_text(&table) == QLatin1String("2\t3\n0\t1"), "a table's rows as they were dragged");
	table.setRowHidden(0, true);
	check(qtkit_chosen_text(&table) == QLatin1String("2\t3"), "and none that a filter has hidden");
	table.setRowHidden(0, false);
	table.clearSelection();
	table.item(1, 0)->setSelected(true);
	table.item(0, 1)->setSelected(true);
	check(qtkit_chosen_text(&table) == QLatin1String("2\t\n\t1"), "cells chosen askew keep their columns");

	widget_asked around;
	QVBoxLayout in(&around);
	QListWidget *bare = new QListWidget;
	in.addWidget(bare);
	around.show();
	ask_menu(bare->viewport(), QPoint(5, 5));
	check(around.asked == 1, "what a view stands in is asked for a menu once");
	test_copying_in_dialogs();
}

}

void test_list()
{
	test_stillness();
	test_copying();
	test_keys();
	test_find_by_keys();
	test_empty();
	test_many_chosen();
	test_sorted_by_value();
	test_taken_away();
	test_clicks();
	test_filling();
	test_narrowing();
	test_wrapping();
	test_place();
}
