#include "plain_checks.h"

#include "check.h"
#include "qtkit/qtkit_announce.h"
#include "qtkit/qtkit_plain.h"

#include <QApplication>
#include <QCalendarWidget>
#include <QHelpEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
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

struct by_place : QWidget {
	bool event(QEvent *event) override
	{
		changes += event->type() == QEvent::ToolTipChange;
		if (event->type() == QEvent::ToolTip) {
			++asked;
			const QHelpEvent *help = static_cast<QHelpEvent *>(event);
			if (help->pos().x() < 33) {
				QToolTip::showText(help->globalPos(), QStringLiteral("the left"), this);
				return true;
			}
			if (help->pos().x() > 66)
				setToolTip(QStringLiteral("<b>ours</b>.txt"));
		}
		return QWidget::event(event);
	}
	int asked = 0, changes = 0;
};

// What a menu tells of its entries: a tip of its own, one that looks like
// markup, and none.
QStringList tips_of_a_menu()
{
	QMenu menu;
	QAction *own = menu.addAction(QStringLiteral("report.pdf")), *marked = menu.addAction(QStringLiteral("other.pdf"));
	QAction *none = menu.addAction(QStringLiteral("&Quit"));
	own->setToolTip(QStringLiteral("/home/reports"));
	marked->setToolTip(name);
	menu.popup(QPoint(50, 50));
	QTest::qWait(20);
	QStringList told;
	for (QAction *each : { own, marked, none })
		told << tip_at(&menu, menu.actionGeometry(each).center());
	return told;
}

void test_field_names(QApplication &application)
{
	qtkit_name_fields(application);
	QWidget form;
	QVBoxLayout column(&form);
	QLineEdit bare, named, labelled;
	QLabel label(QStringLiteral("Port"));
	label.setBuddy(&labelled);
	for (QLineEdit *each : { &bare, &named, &labelled }) {
		each->setPlaceholderText(QStringLiteral("Search"));
		column.addWidget(each);
	}
	named.setAccessibleName(QStringLiteral("Tunes"));
	column.addWidget(&label);
	form.show();
	check(bare.accessibleName() == QLatin1String("Search") && named.accessibleName() == QLatin1String("Tunes") &&
	          labelled.accessibleName().isEmpty(),
	      "a field has its grey words for a name where it has no other");
	bare.setPlaceholderText(QStringLiteral("Find"));
	bare.hide();
	bare.show();
	check(bare.accessibleName() == QLatin1String("Find"), "and the new ones when they change");
}

}

void test_plain(QApplication &application)
{
	test_field_names(application);
	check(qtkit_plain_caption(QStringLiteral("Rock & Roll\tCtrl+Q")) == QLatin1String("Rock && Roll Ctrl+Q"),
	      "a caption keeps its & and makes no shortcut");
	check(tips_of_a_menu() == QStringList({ QString(), QString(), QString() }), "Qt's menu keeps its tips to itself");
	qtkit_show_menu_tips(application);
	check(tips_of_a_menu().constFirst() == QLatin1String("/home/reports") && tips_of_a_menu().constLast().isEmpty(),
	      "a menu shows the tip an entry was given, and none for one without");
	QWidget before;
	before.setToolTip(name);
	before.resize(200, 100);
	before.show();
	QTest::qWait(20);
	check(tip_at(&before, QPoint(5, 5)) == name, "Qt's own tooltip is given a name as the markup it looks like");

	qtkit_show_words_as_written(application);
	const QString written = QStringLiteral("&lt;b&gt;ours&lt;/b&gt;.txt");
	check(tips_of_a_menu().at(1).contains(written) && tips_of_a_menu().constFirst() == QLatin1String("/home/reports") &&
	          tips_of_a_menu().constLast().isEmpty(),
	      "and as written, one that looks like markup");
	const auto asks = [](QMessageBox::Icon icon, Qt::TextFormat format = Qt::AutoText) {
		QMessageBox box(icon, QString(), QStringLiteral("Delete \"<i>junk\"?"), QMessageBox::Yes);
		box.setTextFormat(format);
		box.show();
		return box.textFormat();
	};
	check(asks(QMessageBox::Question) == Qt::PlainText && asks(QMessageBox::Warning) == Qt::PlainText,
	      "a question about a file names the file");
	check(asks(QMessageBox::NoIcon) == Qt::AutoText && asks(QMessageBox::Question, Qt::RichText) == Qt::RichText,
	      "about() has no icon and stays rich, and so does one that asked for it");
	QCalendarWidget calendar;
	calendar.show();
	calendar.setFocus();
	QTest::keyClick(calendar.focusProxy() ? calendar.focusProxy() : &calendar, Qt::Key_1);
	bool typed = false;
	for (const QLabel *label : calendar.findChildren<QLabel *>())
		typed = typed || (label->isVisible() && label->text().contains(QLatin1String("<b>")) && label->textFormat() == Qt::AutoText);
	check(typed, "a date typed over a calendar keeps Qt's bold");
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
	const QString long_one = QStringLiteral("a & b, and so on ").repeated(20);
	guessed->setToolTip(long_one);
	const QString broken = tip_at(guessed, QPoint(2, 2));
	check(Qt::mightBeRichText(broken) && broken.contains(QLatin1String("a &amp; b, and")) && broken == qtkit_plain_tip(long_one),
	      "a long one has its line broken, in the same words");
	guessed->setToolTip(QStringLiteral("a line of its own\n").repeated(20));
	check(!Qt::mightBeRichText(tip_at(guessed, QPoint(2, 2))), "and many short lines are as they were");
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

	// A line of an equaliser says of each part of it what it is, and has words for
	// the rest.
	by_place parts;
	parts.setToolTip(long_one);
	parts.resize(100, 40);
	parts.show();
	QTest::qWait(20);
	check(tip_at(&parts, QPoint(10, 5)) == QLatin1String("the left") && parts.toolTip() == long_one,
	      "a widget's tip by where the pointer is comes before its long one");
	check(tip_at(&parts, QPoint(50, 5)) == qtkit_plain_tip(long_one), "which is shown elsewhere, its line broken");
	check(tip_at(&parts, QPoint(90, 5)).contains(written) && parts.toolTip() == name && parts.changes == 1,
	      "one it sets for the place and leaves to Qt is as written");
	check(parts.asked == 3, "asked once for each");

	QMessageBox box;
	box.setText(QStringLiteral("<b>About</b>"));
	box.show();
	QTest::qWait(20);
	const QLabel *text = box.findChild<QLabel *>(QStringLiteral("qt_msgbox_label"));
	check(text && text->textFormat() == Qt::AutoText, "a message box's text is left to it");
	box.close();
	QToolTip::hideText();
}
