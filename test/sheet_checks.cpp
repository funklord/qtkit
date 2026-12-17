#include "sheet_checks.h"

#include "check.h"
#include "qtkit/qtkit_back_key.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_style.h"
#include "qtkit/qtkit_wrapping_label.h"

#include <QAccessible>
#include <QAction>
#include <QApplication>
#include <QContextMenuEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMenuBar>
#include <QPushButton>
#include <QStandardItemModel>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWindow>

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
void read_and_choose(QListWidget *list, int row)
{
	QAccessibleInterface *table = QAccessible::queryAccessibleInterface(list);
	QAccessibleInterface *cell = table && table->tableInterface() ? table->tableInterface()->cellAt(row, 0) : nullptr;
	check(cell && cell->actionInterface(), "a row a screen reader can act on");
	if (cell && cell->actionInterface())
		cell->actionInterface()->doAction(QAccessibleActionInterface::toggleAction());
	QApplication::processEvents();
}

int windows()
{
	int shown = 0;
	for (const QWindow *window : QGuiApplication::topLevelWindows())
		shown += window->isVisible();
	return shown;
}

}

void test_sheet(QApplication &application)
{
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
	qtkit_set_in_window(false);

	QLineEdit find;
	find.setAccessibleName(QStringLiteral("Find a sticker"));
	find.setClearButtonEnabled(true);
	qtkit_name_clear_button(&find);
	check(find.findChild<QToolButton *>()->accessibleName() == QLatin1String("Clear: Find a sticker"),
	      "a clear button says what it clears");
}
