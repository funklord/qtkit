#include "sheet_checks.h"

#include "check.h"
#include "qtkit/qtkit_back_key.h"
#include "qtkit/qtkit_field.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_style.h"
#include "qtkit/qtkit_value_guard.h"
#include "qtkit/qtkit_wrapping_label.h"

#include <QAccessible>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDial>
#include <QDialog>
#include <QFormLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMenuBar>
#include <QPlainTextEdit>
#include <QPointer>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QShortcut>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QTest>
#include <QTextBrowser>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>
#include <QWindow>

#include <functional>
#include <utility>

namespace {

QListWidget *list_in(QWidget *window)
{
	QWidget *sheet = qtkit_open_sheet();
	return sheet && sheet->window() == window ? sheet->findChild<QListWidget *>() : nullptr;
}

QStringList rows(const QListWidget *list)
{
	QStringList said;
	for (int at = 0; list && at < list->count(); ++at)
		if (!list->item(at)->text().isEmpty())
			said << list->item(at)->text();
	return said;
}

void click(QListWidget *list, const QString &text)
{
	const QList<QListWidgetItem *> found = list->findItems(text, Qt::MatchExactly);
	check(found.size() == 1, "the row to click is there");
	if (found.isEmpty())
		return;
	QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier,
	                  list->visualItemRect(found.constFirst()).center());
	QApplication::processEvents();
}

// As TalkBack's double tap comes to Qt: the cell's toggle action.
void read_and_choose(QAbstractItemView *list, int row)
{
	QAccessibleInterface *table = QAccessible::queryAccessibleInterface(list);
	QAccessibleInterface *cell = table && table->tableInterface() ? table->tableInterface()->cellAt(row, 0) : nullptr;
	check(cell && cell->actionInterface(), "a row a screen reader can act on");
	if (cell && cell->actionInterface())
		cell->actionInterface()->doAction(QAccessibleActionInterface::toggleAction());
	QApplication::processEvents();
}

// What a screen reader says of the place a finger explores, asked as Qt's
// Android half does.
QString read_at(QAccessibleInterface *window, const QPoint &place)
{
	QAccessibleInterface *found = window;
	while (QAccessibleInterface *in = found->childAt(place.x(), place.y()))
		found = in;
	return found->text(QAccessible::Name);
}

// A finger on a sheet's row finds the row, whatever class the window has.
void test_covered(QWidget *window, QWidget *within, QAccessible::Role role, const char *what)
{
	QVBoxLayout column(within);
	QListWidget behind;
	for (int row = 0; row < 60; ++row)
		behind.addItem(QStringLiteral("behind"));
	column.addWidget(&behind);
	window->resize(360, 640);
	window->show();
	QTest::qWait(50);
	QAccessibleInterface *told = QAccessible::queryAccessibleInterface(window);
	const int children = told->childCount();
	QMenu menu;
	for (const char *text : { "first", "second" })
		menu.addAction(QLatin1String(text));
	qtkit_popup_menu(&menu, within, QPoint());
	QApplication::processEvents();
	QListWidget *list = list_in(window);
	const QPoint second = list->viewport()->mapToGlobal(list->visualItemRect(list->item(1)).center());
	check(read_at(told, second) == QLatin1String("second") && told->childCount() == 1 &&
	          told->indexOfChild(told->child(0)) == 0 && told->role() == role,
	      what);
	qtkit_open_sheet()->close();
	check(read_at(told, second) == QLatin1String("behind"), "at once with the sheet closed, what was behind it");
	QTest::qWait(20);
	check(read_at(told, second) == QLatin1String("behind") && told->childCount() == children,
	      "and all of it with the sheet gone");
	check(QAccessible::queryAccessibleInterface(window) == told, "the window being told of as the same one");
	behind.setParent(nullptr);
}

void test_reader_among_many()
{
	for (const bool rows : { false, true }) {
		QTreeWidget list;
		list.setColumnCount(2);
		for (const char *name : { "a", "b", "c" })
			new QTreeWidgetItem(&list, { QLatin1String(name), QStringLiteral("more") });
		list.setSelectionMode(QAbstractItemView::ExtendedSelection);
		list.setSelectionBehavior(rows ? QAbstractItemView::SelectRows : QAbstractItemView::SelectItems);
		list.show();
		QStringList chosen;
		qtkit_choose_by_screen_reader(&list, [&](const QModelIndex &at) { chosen << at.data().toString(); });
		for (const int row : { 0, 2, 1 })
			read_and_choose(&list, row);
		check(chosen == QStringList({ QStringLiteral("a"), QStringLiteral("c"), QStringLiteral("b") }) &&
		          list.selectionModel()->selectedIndexes().size() == (rows ? 2 : 1) &&
		          list.currentItem() == list.topLevelItem(1),
		      rows ? "each double tap chooses its own row, where many can be selected"
		           : "and where it is cells that are");
		list.selectAll();
		QApplication::processEvents();
		check(chosen.size() == 3, "all of them selected by the program is nobody's choice");
	}
}

// A field to type in or choose from: its names in the window as well.
void test_choice_edit()
{
	QWidget window;
	QVBoxLayout column(&window);
	qtkit_choice_edit *choice = new qtkit_choice_edit({ QStringLiteral("eth0"), QStringLiteral("wlan0") });
	qtkit_combo_box *none = new qtkit_combo_box;
	column.addWidget(choice);
	column.addWidget(none);
	column.addStretch();
	window.resize(360, 640);
	window.show();
	QApplication::processEvents();
	const auto ticked = [&] {
		QStringList said;
		QListWidget *list = list_in(&window);
		for (int at = 0; list && at < list->count(); ++at)
			if (list->item(at)->checkState() == Qt::Checked)
				said << list->item(at)->text();
		return said;
	};
	choice->setText(QStringLiteral("eth*"));
	choice->showPopup();
	QApplication::processEvents();
	check(list_in(&window) && list_in(&window)->count() == 3 && ticked().isEmpty(),
	      "a field's names are in the window, none ticked where another is typed");
	QAccessibleInterface *table = QAccessible::queryAccessibleInterface(list_in(&window));
	check(!table->tableInterface()->cellAt(0, 0)->text(QAccessible::Name).isEmpty(), "a blank one is read out as something");
	click(list_in(&window), QStringLiteral("wlan0"));
	check(choice->text() == QLatin1String("wlan0") && !qtkit_open_sheet(), "one chosen is the value");
	choice->setText(QStringLiteral("typed"));
	choice->showPopup();
	QApplication::processEvents();
	click(list_in(&window), QStringLiteral("wlan0"));
	check(choice->text() == QLatin1String("wlan0"), "and the last one chosen again, over what was typed since");
	choice->showPopup();
	QApplication::processEvents();
	check(ticked() == QStringList{ QStringLiteral("wlan0") }, "which is ticked then");
	qtkit_open_sheet()->close();
	none->showPopup();
	QApplication::processEvents();
	check(!qtkit_open_sheet(), "with nothing to choose from nothing opens");
}

// On an old phone Qt cannot tell a value without ending the program.
void test_values()
{
	const auto told = [](QWidget *control) {
		return QAccessible::queryAccessibleInterface(control)->valueInterface() != nullptr;
	};
	QSlider before;
	check(qtkit_values_told() && told(&before), "Qt tells a control's value");
	qtkit_set_values_told(false);
	QSlider slider;
	QScrollBar bar;
	QDial dial;
	QSpinBox box;
	QDoubleSpinBox fine;
	QProgressBar far;
	slider.setValue(7);
	box.setSuffix(QStringLiteral(" km"));
	box.setValue(12);
	far.setValue(40);
	int silent = 0;
	for (QWidget *each : QWidgetList{ &slider, &bar, &dial, &box, &fine, &far })
		silent += !told(each);
	check(silent == 6, "and none where that ends the program");
	const auto words = [](QWidget *control) {
		return QAccessible::queryAccessibleInterface(control)->text(QAccessible::Value);
	};
	check(words(&slider) == QLatin1String("7") && words(&box) == QLatin1String("12 km") &&
	          words(&far) == QLatin1String("40%") &&
	          QAccessible::queryAccessibleInterface(&bar)->role() == QAccessible::ScrollBar,
	      "there it is in words, and the control is what it was");
	slider.setAccessibleName(QStringLiteral("Volume"));
	check(QAccessible::queryAccessibleInterface(&slider)->text(QAccessible::Description) == QLatin1String("7"),
	      "which describe one that has a name");
	bar.setAccessibleName(QStringLiteral("Page"));
	bar.setToolTip(QStringLiteral("where it is"));
	check(QAccessible::queryAccessibleInterface(&bar)->text(QAccessible::Description) == QLatin1String("where it is"),
	      "but how far a list is scrolled is no words");
	QTreeWidget list;
	check(QAccessible::queryAccessibleInterface(&list)->tableInterface(), "nothing else is told of otherwise");
	qtkit_set_values_told(true);
	QSlider after;
	check(told(&after), "and that can be ended");
}

void ask_menu(QWidget *on)
{
	const QPoint at = on->rect().center();
	QContextMenuEvent event(QContextMenuEvent::Mouse, at, on->mapToGlobal(at));
	QApplication::sendEvent(on, &event);
	QApplication::processEvents();
}

void close_open()
{
	if (QWidget *open = qtkit_open_sheet())
		open->close();
	QApplication::processEvents();
}

// What the program does under an open sheet.
void test_gone_under()
{
	QWidget window;
	window.resize(360, 640);
	window.show();
	QMenu recent;
	recent.addAction(QStringLiteral("one"));
	qtkit_popup_menu(&recent, &window, QPoint());
	QApplication::processEvents();
	recent.clear();
	int taken = 0;
	QObject::connect(recent.addAction(QStringLiteral("two")), &QAction::triggered, [&] { ++taken; });
	click(list_in(&window), QStringLiteral("one"));
	check(taken == 0 && qtkit_open_sheet(), "a row whose action is gone does nothing");
	close_open();

	// Bounded: before this was mended it never came back.
	for (const bool deleted : { true, false }) {
		QDialog *dialog = new QDialog;
		dialog->setAttribute(Qt::WA_DeleteOnClose, deleted);
		dialog->show();
		QMenu menu;
		menu.addAction(QStringLiteral("one"));
		int hides = 0;
		QObject::connect(&menu, &QMenu::aboutToHide, [&] { ++hides; });
		QTimer::singleShot(0, dialog, &QWidget::close);
		QTimer late;
		late.setSingleShot(true);
		QObject::connect(&late, &QTimer::timeout, [] { qFatal("a menu's sheet outlived its window"); });
		late.start(10000);
		check(!qtkit_exec_menu(&menu, dialog, QPoint()) && hides == 1,
		      deleted ? "a menu ends with the window it is in" : "and with one that is put away");
		if (!deleted)
			delete dialog;
	}

	// What it was opened on goes and the window stays, as a view that is made
	// anew does; the menu a child of it, on the stack as the caller had it.
	for (const bool sheets : { true, false }) {
		qtkit_set_in_window(sheets);
		QWidget over;
		QWidget *view = new QWidget(&over);
		over.show();
		int acted = 0;
		QMenu menu(view);
		menu.addAction(QStringLiteral("one"), [&] { ++acted; });
		QTimer::singleShot(20, &over, [&] { delete view; });
		QTimer late;
		late.setSingleShot(true);
		QObject::connect(&late, &QTimer::timeout, [] { qFatal("a menu outlived what it was opened on"); });
		late.start(10000);
		check(!qtkit_exec_menu(&menu, view, QPoint()) && acted == 0 && !menu.parent() && !qtkit_open_sheet() &&
		          !menu.isVisible(),
		      sheets ? "a menu in the window closes with what it was opened on, and is its caller's"
		             : "and so does one of Qt's");

		QWidget *second = new QWidget(&over);
		QMenu shown;
		shown.addAction(QStringLiteral("one"));
		qtkit_popup_menu(&shown, second, QPoint());
		QApplication::processEvents();
		const bool was = sheets ? qtkit_open_sheet() != nullptr : shown.isVisible();
		delete second;
		QApplication::processEvents();
		check(was && !shown.isVisible() && !qtkit_open_sheet(),
		      sheets ? "one not waited for does too" : "and one of Qt's not waited for");
		if (!sheets) {
			// And no other time for that.
			QWidget *third = new QWidget(&over);
			qtkit_popup_menu(&shown, third, QPoint());
			shown.close();
			qtkit_popup_menu(&shown, &over, QPoint());
			delete third;
			QApplication::processEvents();
			check(shown.isVisible(), "but not with what it was opened on before");
			shown.close();
		}
	}
	qtkit_set_in_window(true);
	{
		QWidget over;
		qtkit_combo_box *choice = new qtkit_combo_box(&over);
		choice->addItems({ QStringLiteral("a"), QStringLiteral("b") });
		over.show();
		choice->showPopup();
		QApplication::processEvents();
		const bool was = qtkit_open_sheet() != nullptr;
		delete choice;
		QApplication::processEvents();
		check(was && !qtkit_open_sheet(), "a combo box's list closes with it");
	}

	QTextBrowser text;
	qtkit_menus_in_window(*qApp);
	QString links;
	for (int at = 0; at < 200; ++at)
		links += QStringLiteral("<p><a href='http://x/%1'>link number %1</a></p>").arg(at);
	text.setHtml(links);
	text.resize(400, 600);
	text.show();
	QApplication::processEvents();
	text.verticalScrollBar()->setValue(1500);
	QPoint at(30, 100);
	while (at.y() < 200 && text.anchorAt(at).isEmpty())
		++at.ry();
	QContextMenuEvent event(QContextMenuEvent::Mouse, at, text.viewport()->mapToGlobal(at));
	QApplication::sendEvent(text.viewport(), &event);
	QApplication::processEvents();
	QApplication::clipboard()->clear();
	for (const QString &row : rows(list_in(&text)))
		if (row.contains(QLatin1String("Link")))
			click(list_in(&text), row);
	check(!text.anchorAt(at).isEmpty() && QApplication::clipboard()->text() == text.anchorAt(at),
	      "the link copied from a scrolled text is the one under the finger");
	close_open();

	qtkit_show_message(&window, QStringLiteral("Title"), QStringLiteral("A sentence that has to be read. ").repeated(80));
	QApplication::processEvents();
	QLabel *words = window.findChild<QLabel *>(QStringLiteral("qtkit_sheet_text"));
	QScrollArea *area = window.findChild<QScrollArea *>();
	QPushButton *ok = window.findChild<QPushButton *>(QStringLiteral("qtkit_sheet_ok"));
	check(words->height() >= words->heightForWidth(words->width()) && area->verticalScrollBar()->maximum() > 0 &&
	          ok->height() >= ok->sizeHint().height() && ok->geometry().bottom() < ok->parentWidget()->height(),
	      "a message longer than the sheet is scrolled, over its OK");
	close_open();
	int cut = 0;
	for (int more = 0; more < 10; ++more) {
		qtkit_show_message(&window, QStringLiteral("Title"),
		                   QStringLiteral("<b>name</b> version<br><br>copyright") + QStringLiteral(" and more").repeated(more),
		                   Qt::RichText);
		QApplication::processEvents();
		// Not the window's: those before it are not deleted yet.
		area = qtkit_open_sheet()->findChild<QScrollArea *>();
		cut += area->verticalScrollBar()->maximum() > 0;
		if (more == 9) {
			words = qtkit_open_sheet()->findChild<QLabel *>(QStringLiteral("qtkit_sheet_text"));
			QFont large = words->font();
			large.setPointSizeF(large.pointSizeF() * 2);
			words->setFont(large);
			QTest::qWait(20);
			check(area->verticalScrollBar()->maximum() == 0 && area->height() >= words->heightForWidth(words->width()),
			      "one whose words are made larger has room for them");
		}
		close_open();
	}
	check(cut == 0, "a message of a few lines is shown whole");
}

void test_described()
{
	QWidget window;
	QFormLayout form(&window);
	qtkit_combo_box band, told;
	band.addItem(QStringLiteral("80 MHz"));
	told.setAccessibleDescription(QStringLiteral("its own"));
	form.addRow(QStringLiteral("Channel &width:"), &band);
	form.addRow(QStringLiteral("Other:"), &told);
	window.show();
	check(band.accessibleDescription() == QLatin1String("Channel width"), "a combo box is described by its label");
	check(told.accessibleDescription() == QLatin1String("its own"), "unless the program has said it");
}

// The menus nobody asked Qt for by name.
void test_own_menus()
{
	QWidget window;
	window.resize(400, 600);
	QVBoxLayout column(&window);
	QLineEdit line(QStringLiteral("some words"));
	QPlainTextEdit text(QStringLiteral("more words"));
	QSpinBox number;
	qtkit_choice_edit choice({ QStringLiteral("eth0") });
	QLabel label(QStringLiteral("<b>bold</b> words")), still(QStringLiteral("not to select"));
	label.setTextInteractionFlags(Qt::TextSelectableByMouse);
	QPushButton acting(QStringLiteral("acting"));
	QAction act(QStringLiteral("Act"));
	acting.addAction(&act);
	acting.setContextMenuPolicy(Qt::ActionsContextMenu);
	QLineEdit signalling;
	signalling.setContextMenuPolicy(Qt::CustomContextMenu);
	int asked = 0;
	QObject::connect(&signalling, &QWidget::customContextMenuRequested, [&] { ++asked; });
	for (QWidget *each : std::initializer_list<QWidget *>{ &line, &text, &number, &choice, &label, &still, &acting, &signalling })
		column.addWidget(each);
	window.show();
	window.activateWindow();
	line.setFocus();
	QApplication::processEvents();

	ask_menu(&line);
	check(QApplication::activePopupWidget() && !qtkit_open_sheet(), "a field's own menu is a window");
	while (QWidget *popup = QApplication::activePopupWidget())
		popup->close();

	qtkit_menus_in_window(*qApp);
	QClipboard *board = QApplication::clipboard();
	board->setText(QStringLiteral("before"));
	line.setSelection(5, 5);
	ask_menu(&line);
	check(!QApplication::activePopupWidget() && list_in(&window), "with the call it is a sheet");
	const auto choose = [&](const QString &starting) {
		QListWidget *list = list_in(&window);
		QString whole;
		for (const QString &row : rows(list))
			if (row.startsWith(starting))
				whole = row;
		if (list && !whole.isEmpty())
			click(list, whole);
		return !whole.isEmpty();
	};
	check(choose(QStringLiteral("Copy")) && board->text() == QLatin1String("words"), "and copies what was selected");
	check(line.hasFocus() && line.selectedText() == QLatin1String("words"), "which is as it was, the field written in again");
	ask_menu(text.viewport());
	check(choose(QStringLiteral("Select All")) && text.textCursor().selectedText() == QLatin1String("more words"),
	      "a text's too");
	ask_menu(&number);
	check(list_in(&window) != nullptr, "a number's");
	close_open();
	ask_menu(&choice);
	check(rows(list_in(&window)).filter(QStringLiteral("Paste")).size() == 1, "one that is typed in and chosen from");
	close_open();
	ask_menu(&label);
	check(choose(QStringLiteral("Copy")) && board->text() == QLatin1String("bold words"),
	      "a label's words are copied, without their marks");
	ask_menu(&still);
	check(!qtkit_open_sheet() && !QApplication::activePopupWidget(), "one that cannot be selected offers nothing");
	int acted = 0;
	QObject::connect(&act, &QAction::triggered, [&] { ++acted; });
	ask_menu(&acting);
	check(choose(QStringLiteral("Act")) && acted == 1, "a widget's actions");
	ask_menu(&signalling);
	check(asked == 1 && !qtkit_open_sheet(), "one with a menu by its signal keeps it");
	check(!QApplication::activePopupWidget(), "and none of them was a window");
}

// What a menu, a list and a message each leave behind.
// What a row does is Qt's to see through: a dialog over the window, or the
// window's end.
void test_acts_on_the_window()
{
	QWidget window;
	window.resize(360, 640);
	window.show();
	QMenu menu;
	bool covered = true;
	QObject::connect(menu.addAction(QStringLiteral("Settings")), &QAction::triggered, [&] {
		QDialog dialog(&window);
		QTimer::singleShot(20, &dialog, [&] {
			covered = false;
			for (const QWidget *each : window.findChildren<QWidget *>(QStringLiteral("qtkit_sheet")))
				covered |= each->isVisible();
			dialog.close();
		});
		dialog.exec();
	});
	qtkit_popup_menu(&menu, &window, QPoint());
	QApplication::processEvents();
	click(list_in(&window), QStringLiteral("Settings"));
	check(!covered, "a menu's sheet is gone while a dialog that it opened is up");

	QPointer<QWidget> closing = new QWidget;
	QMenu *file = new QMenu(closing);
	QObject::connect(file->addAction(QStringLiteral("Close")), &QAction::triggered, [&] { delete closing; });
	closing->show();
	qtkit_popup_menu(file, closing, QPoint());
	QApplication::processEvents();
	click(list_in(closing), QStringLiteral("Close"));
	check(!closing, "a menu's row may delete the window it is in");

	closing = new QWidget;
	qtkit_combo_box *combo = new qtkit_combo_box(closing);
	combo->addItems({ QStringLiteral("a"), QStringLiteral("b") });
	QObject::connect(combo, &QComboBox::activated, [&] { delete closing; });
	closing->show();
	combo->showPopup();
	QApplication::processEvents();
	click(list_in(closing), QStringLiteral("b"));
	check(!closing, "and so may a combo box's");

	closing = new QWidget;
	combo = new qtkit_combo_box(closing);
	combo->addItems({ QStringLiteral("a"), QStringLiteral("b") });
	QObject::connect(combo, &QComboBox::activated, [&] { delete closing; });
	closing->show();
	combo->showPopup();
	QApplication::processEvents();
	read_and_choose(list_in(closing), 1);
	check(!closing, "chosen by a screen reader too");
}

void test_after()
{
	QWidget window;
	window.resize(360, 640);
	QVBoxLayout column(&window);
	QLineEdit first, second;
	qtkit_combo_box combo;
	combo.addItems({ QStringLiteral("one"), QStringLiteral("two") });
	combo.setFocusPolicy(Qt::NoFocus);
	QListWidget names;
	names.addItem(QStringLiteral("name"));
	names.item(0)->setFlags(names.item(0)->flags() | Qt::ItemIsEditable);
	names.setCurrentRow(0);
	names.setContextMenuPolicy(Qt::ActionsContextMenu);
	QAction rename(QStringLiteral("Rename"));
	names.addAction(&rename);
	QObject::connect(&rename, &QAction::triggered, [&] { names.editItem(names.item(0)); });
	for (QWidget *each : QWidgetList{ &first, &second, &combo, &names })
		column.addWidget(each);
	window.show();
	window.activateWindow();
	second.setFocus();
	QTest::qWait(20);
	combo.showPopup();
	QApplication::processEvents();
	click(list_in(&window), QStringLiteral("two"));
	check(combo.currentIndex() == 1 && second.hasFocus(), "one chosen from a list, the field before it is written in again");
	qtkit_show_message(&window, QStringLiteral("Title"), QStringLiteral("words"));
	QApplication::processEvents();
	QPushButton *ok = window.findChild<QPushButton *>(QStringLiteral("qtkit_sheet_ok"));
	int elsewhere = 0;
	QShortcut shortcut(QKeySequence(QStringLiteral("Ctrl+J")), &window);
	QObject::connect(&shortcut, &QShortcut::activated, [&] { ++elsewhere; });
	for (int at = 0; at < 4; ++at)
		QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
	QTest::keyClick(QApplication::focusWidget(), Qt::Key_J, Qt::ControlModifier);
	check(ok && qtkit_open_sheet() && qtkit_open_sheet()->isAncestorOf(QApplication::focusWidget()) && elsewhere == 0,
	      "Tab stays in the sheet, and no shortcut of the window works under it");
	QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
	check(!qtkit_open_sheet() && second.hasFocus(), "and Escape closes it, back in the field");
	QTest::keyClick(&second, Qt::Key_J, Qt::ControlModifier);
	check(elsewhere == 1, "where the shortcut works");
	second.clearFocus();
	combo.showPopup();
	QApplication::processEvents();
	close_open();
	check(!window.focusWidget(), "with no focus before there is none after");

	names.setFocus();
	ask_menu(&names);
	click(list_in(&window), QStringLiteral("Rename"));
	QApplication::processEvents();
	check(names.findChild<QLineEdit *>() && names.findChild<QLineEdit *>()->hasFocus(),
	      "a row renamed by its menu is still being written in");

	QMenu menu, deeper(QStringLiteral("More"));
	QStringList said;
	QObject::connect(&menu, &QMenu::aboutToHide, [&] { said << QStringLiteral("menu"); });
	QObject::connect(&deeper, &QMenu::aboutToHide, [&] { said << QStringLiteral("deeper"); });
	menu.addMenu(&deeper);
	QObject::connect(deeper.addAction(QStringLiteral("act")), &QAction::triggered, [&] { said << QStringLiteral("act"); });
	qtkit_popup_menu(&menu, &window, QPoint());
	QApplication::processEvents();
	click(list_in(&window), QStringLiteral("More \u203a"));
	QApplication::processEvents();
	click(list_in(&window), QStringLiteral("act"));
	check(said == QStringList{ QStringLiteral("deeper"), QStringLiteral("menu"), QStringLiteral("act") },
	      "each menu says that it goes, and then the action is done, as in Qt");

	QMenu off;
	off.addAction(QStringLiteral("Undo\tCtrl+Z"))->setEnabled(false);
	qtkit_popup_menu(&off, &window, QPoint());
	QApplication::processEvents();
	check(rows(list_in(&window)) == QStringList{ QStringLiteral("Undo") }, "one that cannot be chosen says its name once");
	close_open();
}

int windows()
{
	int shown = 0;
	for (const QWindow *window : QGuiApplication::topLevelWindows())
		shown += window->isVisible();
	return shown;
}

// Typed in the window: nothing is offered in a list of its own.
void test_typed_choice()
{
	QWidget window;
	QVBoxLayout column(&window);
	qtkit_choice_edit *choice = new qtkit_choice_edit({ QStringLiteral("eth0"), QStringLiteral("eth1") });
	column.addWidget(choice);
	window.show();
	window.activateWindow();
	choice->lineEdit()->setFocus();
	QTest::qWait(20);
	const int before = windows();
	QTest::keyClicks(choice->lineEdit(), QStringLiteral("eth"));
	QTest::qWait(20);
	check(windows() == before && choice->text() == QLatin1String("eth"), "a name typed opens no window");
}

// The keyboard as a margin of the window's own layout, gone while a sheet is up.
void test_margin()
{
	QWidget window;
	QVBoxLayout column(&window);
	qtkit_combo_box *combo = new qtkit_combo_box;
	combo->addItems({ QStringLiteral("a"), QStringLiteral("b") });
	column.addWidget(combo);
	column.addStretch();
	column.setContentsMargins(0, 0, 0, 300);
	window.resize(360, 640);
	window.show();
	QTest::qWait(20);
	combo->showPopup();
	QApplication::processEvents();
	const auto bottom = [&] {
		QListWidget *list = list_in(&window);
		return list ? list->mapTo(&window, QPoint(0, list->height())).y() : -1;
	};
	check(bottom() > 300 && bottom() <= 340, "a sheet stands on the keyboard");
	column.setContentsMargins(0, 0, 0, 0);
	QApplication::processEvents();
	check(bottom() > 600, "and at the bottom as that goes, the window as large as before");
	if (qtkit_open_sheet())
		qtkit_open_sheet()->close();
}

// Does `act` as the platform is about to show the window of `menu`: where
// Android has what is queued handled.
class within_show : public QObject {
public:
	within_show(QMenu *menu, std::function<void()> act) : m_menu(menu), m_act(std::move(act)) { qApp->installEventFilter(this); }

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::Show && watched->isWindowType() && watched == m_menu->windowHandle() && m_act)
			std::exchange(m_act, nullptr)();
		return false;
	}

private:
	QMenu *m_menu;
	std::function<void()> m_act;
};


}

// Without the mend this ends the program, in Qt.
// Entries come and go while the sheet is up.
void test_filled_under()
{
	QWidget window;
	QVBoxLayout column(&window);
	qtkit_combo_box combo;
	column.addWidget(&combo);
	window.resize(360, 640);
	window.show();
	combo.addItem(QStringLiteral("alice"), 1);
	combo.addItem(QStringLiteral("bob"), 2);
	QTest::qWait(20);
	int activated = -1;
	QObject::connect(&combo, &QComboBox::activated, [&](int at) { activated = at; });
	combo.showPopup();
	QApplication::processEvents();
	combo.insertItem(0, QStringLiteral("aaron"), 3);
	click(list_in(&window), QStringLiteral("bob"));
	check(combo.currentIndex() == 2 && activated == 2, "a row of a sheet is who it named, whatever row that is now");
	combo.setCurrentIndex(0);
	activated = -1;
	combo.showPopup();
	QApplication::processEvents();
	combo.removeItem(2);
	click(list_in(&window), QStringLiteral("bob"));
	check(combo.currentIndex() == 0 && activated == -1, "and nobody, where they are gone");
}

// A row within a branch, of a tree that chooses whole rows.
QString read_in_a_tree(bool ours, bool twice = false)
{
	QTreeWidget tree;
	tree.setColumnCount(2);
	tree.setSelectionBehavior(QAbstractItemView::SelectRows);
	QTreeWidgetItem *branch = new QTreeWidgetItem(&tree, { QStringLiteral("branch"), QStringLiteral("x") });
	for (const char *name : { "first", "second" })
		new QTreeWidgetItem(branch, { QLatin1String(name), QStringLiteral("x") });
	branch->setExpanded(true);
	tree.setCurrentItem(branch);
	QString chosen;
	if (ours)
		qtkit_choose_by_screen_reader(&tree, [&](const QModelIndex &row) { chosen += row.data().toString(); });
	tree.show();
	QTest::qWait(20);
	// As a reader that comes while the program runs.
	QAccessible::setActive(true);
	QApplication::processEvents();
	// As for a model given anew.
	if (twice)
		qtkit_choose_by_screen_reader(&tree, [&](const QModelIndex &row) { chosen += row.data().toString(); });
	read_and_choose(&tree, 2);
	QStringList selected;
	for (const QModelIndex &each : tree.selectionModel()->selectedIndexes())
		selected << each.data().toString();
	if (!ours)
		return selected.value(0);
	check(selected == QStringList({ QStringLiteral("second"), QStringLiteral("x") }), "the whole of its row is chosen");
	QTest::mouseClick(tree.viewport(), Qt::LeftButton, Qt::NoModifier, tree.visualItemRect(branch).center());
	QTest::keyClick(&tree, Qt::Key_Down);
	QApplication::processEvents();
	check(tree.selectionModel()->isRowSelected(0, tree.model()->index(0, 0)) &&
	          tree.selectionModel()->selectedIndexes().size() == 2,
	      "and of the next, by a key");
	return chosen;
}

void test_reader_in_a_tree()
{
	check(read_in_a_tree(false) == QLatin1String("first"), "Qt has a reader choose another row of a tree with a branch open");
	check(read_in_a_tree(true) == QLatin1String("second"), "now the one it is on, once, and a key chooses for nobody");
	check(read_in_a_tree(true, true) == QLatin1String("second"), "and so where the call is made again");
	QAccessible::setActive(false);
}

void test_tap_as_a_submenu_opens(QApplication &application)
{
	qtkit_hold_taps_for_menus(application);
	QWidget window;
	window.resize(300, 300);
	window.show();
	QTest::qWait(20);
	QMenu menu(&window);
	QMenu *more = menu.addMenu(QStringLiteral("More"));
	int chosen = 0;
	QAction *deep = more->addAction(QStringLiteral("Deep"), [&] { ++chosen; });
	const auto tap = [&](const QPoint &at) {
		for (const QEvent::Type type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease }) {
			QWindow *on = menu.windowHandle();
			QMouseEvent event(type, on->mapFromGlobal(at), at, Qt::LeftButton,
			                  type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton, Qt::NoModifier);
			QApplication::sendEvent(on, &event);
		}
	};
	const QPoint beside = window.mapToGlobal(QPoint(290, 290));
	menu.popup(window.mapToGlobal(QPoint(0, 0)));
	QTest::qWait(20);
	{
		within_show early(more, [&] { tap(beside); });
		menu.setActiveAction(more->menuAction());
	}
	check(more->isVisible(), "a tap beside a submenu as it comes up waits until it has");
	QTest::qWait(50);
	check(!more->isVisible() && !menu.isVisible() && chosen == 0, "and closes the menus then");

	menu.popup(window.mapToGlobal(QPoint(0, 0)));
	QTest::qWait(20);
	{
		within_show early(more, [&] {
			tap(more->mapToGlobal(more->actionGeometry(deep).center()));
		});
		menu.setActiveAction(more->menuAction());
	}
	QTest::qWait(50);
	check(chosen == 1 && !menu.isVisible(), "one on an entry of it chooses that, once");
}

// One over another, and something that has nothing to do with either.
void test_two_open()
{
	QWidget window;
	window.resize(360, 640);
	QVBoxLayout column(&window);
	QLineEdit field, other;
	column.addWidget(&field);
	column.addWidget(&other);
	window.show();
	window.activateWindow();
	QTest::qWait(20);
	field.setFocus();
	QMenu menu;
	menu.addAction(QStringLiteral("one"));
	const auto stand = [&] {
		QTest::qWait(10);
		int there = 0;
		for (const QWidget *each : window.findChildren<QWidget *>(QStringLiteral("qtkit_sheet")))
			there += each->isVisible();
		return there;
	};
	QPointer<QWidget> picker;
	const auto stack = [&] {
		qtkit_popup_menu(&menu, &field, QPoint());
		picker = qtkit_open_sheet();
		QComboBox *choice = new QComboBox(picker);
		choice->addItem(QStringLiteral("two"));
		choice->show();
		qtkit_combo_sheet(choice);
		return choice;
	};
	stack();
	check(stand() == 2 && qtkit_open_sheet() != picker, "a list over a picker, both there");
	qtkit_show_message(&other, QStringLiteral("News"), QStringLiteral("of something else"));
	check(stand() == 1 && qtkit_open_sheet() && !picker, "a message from elsewhere closes both");
	close_open();
	QComboBox *choice = stack();
	qtkit_show_message(choice, QStringLiteral("News"), QStringLiteral("of the picker"));
	check(stand() == 2 && picker, "one from inside the picker closes the list alone");
	close_open();
	check(stand() == 1 && qtkit_open_sheet() == picker, "and with it gone the picker is known to be open");
	close_open();
	check(stand() == 0 && !qtkit_open_sheet(), "and is closed by the next Back");

	field.setFocus();
	qtkit_popup_menu(&menu, &field, QPoint());
	window.hide();
	QTest::qWait(20);
	window.show();
	window.activateWindow();
	QTest::qWait(20);
	check(window.focusWidget() == &field, "the field has the focus again in a window put away under its menu");
	qtkit_popup_menu(&menu, &field, QPoint());
	field.setEnabled(false);
	close_open();
	check(!field.hasFocus() && (!window.focusWidget() || window.focusWidget()->isEnabled()),
	      "one that can take none is not given it");
	field.setEnabled(true);

	qtkit_show_message(&window, QStringLiteral("What it is about, said at such length that one line has no room for it at all"),
	                   QStringLiteral("text"));
	QTest::qWait(20);
	const QLabel *title = window.findChild<QLabel *>(QStringLiteral("qtkit_sheet_title"));
	check(title && title->height() > 3 * title->fontMetrics().height() / 2 &&
	          title->height() >= title->heightForWidth(title->width()),
	      "a long title is there whole");
	close_open();
}

void test_sheet(QApplication &application)
{
	test_tap_as_a_submenu_opens(application);
	QWidget window;
	QVBoxLayout column(&window);
	QMenuBar bar;
	QToolButton more;
	QComboBox own;
	qtkit_combo_box combo;
	for (QComboBox *each : { &own, static_cast<QComboBox *>(&combo) })
		each->addItems({ QStringLiteral("red"), QStringLiteral("green"), QStringLiteral("blue") });
	for (QWidget *each : QWidgetList{ &bar, &more, &own, &combo })
		column.addWidget(each);
	column.addStretch();
	window.resize(360, 640);
	window.show();
	QTest::qWait(50);
	const int before = windows();

	own.showPopup();
	QApplication::processEvents();
	check(windows() == before + 1, "Qt's own drop-down is a window, or there is nothing to count");
	own.hidePopup();
	check(!qtkit_in_window(), "on a desktop they are Qt's");
	combo.showPopup();
	QApplication::processEvents();
	check(combo.view()->isVisible() && !qtkit_open_sheet(), "and a combo box opens its own list");
	combo.hidePopup();
	QTest::qWait(50);

	qtkit_set_in_window(true);
	test_choice_edit();
	test_typed_choice();
	test_margin();
	test_filled_under();
	test_reader_in_a_tree();
	test_values();
	test_described();
	test_own_menus();
	test_two_open();
	test_acts_on_the_window();
	test_after();
	test_gone_under();
	int activated = -1;
	QObject::connect(&combo, &QComboBox::activated, [&](int at) { activated = at; });
	qobject_cast<QStandardItemModel *>(combo.model())->item(2)->setEnabled(false);
	combo.setCurrentIndex(1);
	combo.showPopup();
	QApplication::processEvents();
	QListWidget *list = list_in(&window);
	check(list && windows() == before && rows(list).size() == 3 && list->item(1)->checkState() == Qt::Checked,
	      "in the window, a combo box lists its rows there, the current one ticked");
	const QRect panel(list->mapTo(&window, QPoint()), list->size());
	check(window.rect().contains(panel) && panel.bottom() > window.height() - 40 && panel.height() < 200,
	      "at the bottom, as tall as its rows");
	click(list, QStringLiteral("blue"));
	check(qtkit_open_sheet() && activated == -1, "a row that cannot be chosen is not");
	click(list, QStringLiteral("red"));
	check(!qtkit_open_sheet() && combo.currentIndex() == 0 && activated == 0, "one that can is, and it closes");

	combo.showPopup();
	QApplication::processEvents();
	read_and_choose(list_in(&window), 1);
	check(!qtkit_open_sheet() && combo.currentIndex() == 1, "a screen reader chooses");
	combo.showPopup();
	QApplication::processEvents();
	activated = -1;
	read_and_choose(list_in(&window), 1);
	check(!qtkit_open_sheet() && activated == 1, "the one that is current as well");

	QMenu menu(QStringLiteral("&Tools"));
	int cuts = 0;
	menu.addAction(QStringLiteral("Cu&t && paste\tCtrl+X"), [&] { ++cuts; });
	menu.addSeparator();
	QAction *off = menu.addAction(QStringLiteral("Off"));
	off->setEnabled(false);
	QAction *gone = menu.addAction(QStringLiteral("Gone"));
	gone->setVisible(false);
	QMenu *deeper = menu.addMenu(QStringLiteral("&More"));
	QAction *tick = deeper->addAction(QStringLiteral("Tick"));
	tick->setCheckable(true);
	tick->setChecked(true);
	qtkit_attach_menu(&more, &menu);
	more.click();
	QApplication::processEvents();
	list = list_in(&window);
	check(windows() == before &&
	          rows(list) == QStringList({ QStringLiteral("Cut & paste"), QStringLiteral("Off"),
	                                      QStringLiteral("More \u203a") }),
	      "a menu's rows, without the marks, the keys or what is hidden");
	click(list, QStringLiteral("More \u203a"));
	check(rows(list) == QStringList({ QStringLiteral("\u2039 Tools"), QStringLiteral("Tick") }) &&
	          list->item(1)->checkState() == Qt::Checked,
	      "a submenu in its place, with the way back");
	click(list, QStringLiteral("\u2039 Tools"));
	check(rows(list).size() == 3, "which goes back");
	click(list, QStringLiteral("Cut & paste"));
	check(cuts == 1 && !qtkit_open_sheet(), "an action chosen is done, once");

	QTimer::singleShot(50, [&] { click(list_in(&window), QStringLiteral("Cut & paste")); });
	check(qtkit_exec_menu(&menu, &window, QPoint()) == menu.actions().constFirst() && cuts == 2,
	      "exec answers with the action");
	QTimer::singleShot(50, [&] {
		QTest::mouseClick(qtkit_open_sheet(), Qt::LeftButton, Qt::NoModifier, QPoint(20, 100));
	});
	check(!qtkit_exec_menu(&menu, &window, QPoint()) && !qtkit_open_sheet(), "and with none for a tap outside");
	// Back's swipe, where Android ends it as a finger lifted.
	qtkit_popup_menu(&menu, &window, QPoint());
	QTest::mousePress(qtkit_open_sheet(), Qt::LeftButton, Qt::NoModifier, QPoint(2, 100));
	QTest::mouseRelease(qtkit_open_sheet(), Qt::LeftButton, Qt::NoModifier, QPoint(150, 100));
	check(qtkit_open_sheet(), "a swipe outside it is no tap, and leaves it for the Back that follows");
	if (qtkit_open_sheet())
		qtkit_open_sheet()->close();

	QMenu held;
	held.addAction(QStringLiteral("&Rename..."))->setEnabled(false);
	QAction *back_up = held.addAction(QStringLiteral("Back up now"));
	back_up->setEnabled(false);
	back_up->setToolTip(QStringLiteral("No other machine of yours is known here, so there is nowhere for a backup to go until one is"));
	held.addAction(QStringLiteral("Show"))->setToolTip(QStringLiteral("Where it is"));
	qtkit_popup_menu(&held, &window, QPoint());
	QApplication::processEvents();
	list = list_in(&window);
	check(rows(list) == QStringList({ QStringLiteral("Rename..."),
	                                  QStringLiteral("Back up now\n") + back_up->toolTip(), QStringLiteral("Show") }),
	      "why a row cannot be chosen is said under it, and nothing under the others");
	const int tall = list->visualItemRect(list->item(1)).height(), line = list->fontMetrics().height();
	check(tall >= list->fontMetrics()
	                  .boundingRect(QRect(0, 0, list->viewport()->width() - 8, 10000), Qt::TextWordWrap,
	                                list->item(1)->text())
	                  .height() &&
	          tall >= 3 * line && list->height() >= tall + 2 * line,
	      "all of it, on as many lines as it takes");
	qtkit_open_sheet()->close();

	QMenu untitled;
	untitled.addMenu(QStringLiteral("More"))->addAction(QStringLiteral("Deep"));
	qtkit_popup_menu(&untitled, &window, QPoint());
	click(list_in(&window), QStringLiteral("More \u203a"));
	check(rows(list_in(&window)) == QStringList({ QStringLiteral("\u2039 Menu"), QStringLiteral("Deep") }),
	      "the way back to a menu with no title has a word to be read out");
	qtkit_open_sheet()->close();

	bar.addMenu(&menu);
	qtkit_route_menu_bar(&bar);
	QApplication::processEvents();
	QTest::mouseClick(&bar, Qt::LeftButton, Qt::NoModifier, bar.actionGeometry(menu.menuAction()).center());
	check(windows() == before && rows(list_in(&window)).size() == 3, "a menu bar's the same way");
	{
		int leaves = 0;
		qtkit_back_key key(application);
		QObject::connect(&key, &qtkit_back_key::leaving, [&] { ++leaves; });
		for (const QEvent::Type type : { QEvent::KeyPress, QEvent::KeyRelease }) {
			QKeyEvent back(type, Qt::Key_Back, Qt::NoModifier);
			QApplication::sendEvent(window.windowHandle(), &back);
		}
		check(!qtkit_open_sheet() && leaves == 0, "Back closes the sheet and stays in the program");
	}

	qtkit_set_finger(1);
	combo.showPopup();
	QApplication::processEvents();
	check(list_in(&window)->sizeHintForRow(0) >= 48, "a finger's rows are 48 pixels");
	qtkit_set_finger(0);
	qtkit_open_sheet()->close();

	const QString said = QStringLiteral("a <b>name</b> somebody chose, in a text of several lines ").repeated(4);
	qtkit_show_message(&window, QStringLiteral("Title"), said);
	QApplication::processEvents();
	QLabel *text = qtkit_open_sheet()->findChild<QLabel *>(QStringLiteral("qtkit_sheet_text"));
	check(windows() == before && text->text() == said && text->textFormat() == Qt::PlainText &&
	          text->height() >= text->heightForWidth(text->width()),
	      "a message there too, whole and as the words it is");
	qtkit_open_sheet()->findChild<QPushButton *>(QStringLiteral("qtkit_sheet_ok"))->click();
	check(!qtkit_open_sheet(), "until OK");

	qtkit_wrapping_label *host = new qtkit_wrapping_label(QStringLiteral("a key"));
	host->offer_copy();
	column.addWidget(host);
	QApplication::processEvents();
	QContextMenuEvent asked(QContextMenuEvent::Mouse, QPoint(2, 2), host->mapToGlobal(QPoint(2, 2)));
	QApplication::sendEvent(host, &asked);
	QApplication::processEvents();
	check(windows() == before && rows(list_in(&window)) == QStringList{ QStringLiteral("Copy") },
	      "a label's Copy makes no window either");
	qtkit_open_sheet()->close();
	{
		QWidget plain;
		test_covered(&plain, &plain, QAccessible::Client, "a finger on a sheet's row reads the row");
		QDialog dialog;
		test_covered(&dialog, &dialog, QAccessible::Dialog, "over a dialog as well");
		QMainWindow main;
		QWidget *inside = new QWidget;
		main.setCentralWidget(inside);
		test_covered(&main, inside, QAccessible::Window, "and over a main window");
	}
	qtkit_set_in_window(false);
	test_reader_among_many();

	QLineEdit find;
	find.setAccessibleName(QStringLiteral("Find a sticker"));
	find.setClearButtonEnabled(true);
	qtkit_name_clear_button(&find);
	check(find.findChild<QToolButton *>()->accessibleName() == QLatin1String("Clear: Find a sticker"),
	      "a clear button says what it clears");
}
