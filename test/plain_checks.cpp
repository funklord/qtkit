#include "plain_checks.h"

#include "check.h"
#include "qtkit/qtkit_plain.h"

#include <QApplication>
#include <QHelpEvent>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QTabBar>
#include <QTest>
#include <QToolTip>
#include <QVBoxLayout>

namespace {

const QString name = QStringLiteral("<b>ours</b>.txt");

// The tip shown for `at`, as Qt was given it.
QString tip_at(QWidget *widget, const QPoint &at)
{
	QToolTip::hideText();
	(void)QTest::qWaitFor([] { return !QToolTip::isVisible(); }, 2000);
	QHelpEvent help(QEvent::ToolTip, at, widget->mapToGlobal(at));
	QApplication::sendEvent(widget, &help);
	return QToolTip::isVisible() ? QToolTip::text() : QString();
}

}

void test_plain(QApplication &application)
{
	QWidget before;
	before.setToolTip(name);
	before.resize(200, 100);
	before.show();
	QTest::qWait(20);
	check(tip_at(&before, QPoint(5, 5)) == name, "Qt's own tooltip is given a name as the markup it looks like");

	qtkit_show_words_as_written(application);
	const QString written = QStringLiteral("&lt;b&gt;ours&lt;/b&gt;.txt");
	QWidget window;
	QVBoxLayout column(&window);
	QLabel *guessed = new QLabel(name);
	QLabel *asked = new QLabel(QStringLiteral("<b>ours</b>"));
	asked->setTextFormat(Qt::RichText);
	QListWidget *list = new QListWidget;
	list->addItem(QStringLiteral("a file"));
	list->item(0)->setToolTip(name);
	QTabBar *tabs = new QTabBar;
	tabs->addTab(QStringLiteral("a page"));
	tabs->setTabToolTip(0, name);
	for (QWidget *widget : { static_cast<QWidget *>(guessed), static_cast<QWidget *>(asked),
	                         static_cast<QWidget *>(list), static_cast<QWidget *>(tabs) })
		column.addWidget(widget);
	window.show();
	QTest::qWait(20);
	check(guessed->textFormat() == Qt::PlainText && asked->textFormat() == Qt::RichText,
	      "a label is plain unless it was made rich");
	guessed->setText(QStringLiteral("<i>another</i>"));
	check(guessed->textFormat() == Qt::PlainText, "and stays so with the next name in it");

	const QPoint row = list->visualItemRect(list->item(0)).center();
	check(tip_at(list->viewport(), row).contains(written), "a list item's tooltip is as written");
	check(tip_at(tabs, tabs->tabRect(0).center()).contains(written), "and a tab's");
	guessed->setToolTip(name);
	check(tip_at(guessed, QPoint(2, 2)).contains(written), "and a widget's");
	guessed->setToolTip(QStringLiteral("no markup, 1 < 2"));
	check(tip_at(guessed, QPoint(2, 2)) == QStringLiteral("no markup, 1 < 2"), "one that is plain is left alone");
	qtkit_set_rich_tip(guessed, QStringLiteral("<b>meant</b>"));
	check(tip_at(guessed, QPoint(2, 2)) == QStringLiteral("<b>meant</b>"), "and one that was meant is styled");
	guessed->setToolTip(name);
	check(tip_at(guessed, QPoint(2, 2)).contains(written), "but not the next one set there");

	const QString through = qtkit_plain_tip(name);
	guessed->setToolTip(through);
	list->item(0)->setToolTip(through);
	check(through.contains(written) && tip_at(guessed, QPoint(2, 2)) == through &&
	          tip_at(list->viewport(), row) == through,
	      "one escaped where it was set is not escaped again");
	guessed->setToolTip(QStringLiteral("<p style='white-space:pre-wrap'><img src='x'></p>"));
	check(tip_at(guessed, QPoint(2, 2)).contains(QStringLiteral("&lt;img")), "nor is markup let through in its dress");

	QMessageBox box;
	box.setText(QStringLiteral("<b>About</b>"));
	box.show();
	QTest::qWait(20);
	const QLabel *text = box.findChild<QLabel *>(QStringLiteral("qt_msgbox_label"));
	check(text && text->textFormat() == Qt::AutoText, "a message box's text is left to it");
	box.close();
	QToolTip::hideText();
}
