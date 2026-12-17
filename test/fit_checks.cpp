#include "fit_checks.h"

#include "check.h"
#include "qtkit/qtkit_fit.h"
#include "qtkit/qtkit_font.h"

#include <QApplication>
#include <QCheckBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHelpEvent>
#include <QImage>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

#include <cstdio>

namespace {

void test_stack()
{
	QStackedWidget own;
	qtkit_page_stack stack;
	for (int height : { 100, 900 }) {
		QWidget *page = new QWidget, *same = new QWidget;
		page->setMinimumSize(80, height);
		same->setMinimumSize(80, height);
		own.addWidget(page);
		stack.addWidget(same);
	}
	check(own.minimumSizeHint().height() == 900, "Qt's asks for the page it does not show");
	check(stack.minimumSizeHint() == QSize(80, 100) && stack.sizeHint().height() == 100,
	      "ours for the one it shows");
	stack.setCurrentIndex(1);
	check(stack.minimumSizeHint().height() == 900, "and the next when it is turned");
}

void test_elided()
{
	const QString path = QStringLiteral("/home/somebody/a/long/way/down/to/the/file.txt");
	QLabel own(path);
	qtkit_elided_label label(path);
	check(own.minimumSizeHint().width() > 150 && label.minimumSizeHint().width() < 50,
	      "a long name does not set how narrow the window can be");
	check(label.sizeHint() == own.sizeHint(), "where there is room it asks for the whole");
	label.resize(own.sizeHint());
	check(label.shown() == path, "and shows it");
	label.resize(120, 20);
	check(label.shown().endsWith(QChar(0x2026)) && label.text() == path, "cut at the end, its text whole");
	label.set_elide(Qt::ElideMiddle);
	check(label.shown().startsWith(QLatin1Char('/')) && label.shown().endsWith(QLatin1Char('t')),
	      "or in the middle");
	QImage image(label.size(), QImage::Format_RGB32);
	image.fill(Qt::white);
	label.render(&image);
	bool ink = false;
	for (int x = 0; x < image.width(); ++x)
		ink = ink || image.pixel(x, image.height() / 2) != image.pixel(0, 0);
	check(ink, "it is drawn");

	label.show();
	QHelpEvent asked(QEvent::ToolTip, QPoint(5, 5), label.mapToGlobal(QPoint(5, 5)));
	QApplication::sendEvent(&label, &asked);
	check(QToolTip::text() == path, "the whole in a tooltip where it is cut");
	QToolTip::hideText();
}

void test_form()
{
	QWidget page;
	QFormLayout *form = new QFormLayout(&page);
	QLineEdit *field = new QLineEdit;
	form->addRow(QStringLiteral("A label of some length"), field);
	qtkit_stack_form(form, &page);
	check(form->rowWrapPolicy() == QFormLayout::DontWrapRows, "not decided before the page has a size");
	page.resize(360, 400);
	page.show();
	QApplication::processEvents();
	QWidget *label = form->labelForField(field);
	check(field->y() >= label->geometry().bottom(), "labels over fields on a phone's width");
	page.resize(600, 400);
	QApplication::processEvents();
	check(field->x() > label->geometry().right(), "and beside them on a dialog's");
}

void test_fonts()
{
	QFont points, pixels;
	points.setPointSizeF(10);
	pixels.setPixelSize(20);
	check(qFuzzyCompare(qtkit_scaled_font(points, 1.5).pointSizeF(), 15.0), "a font in points, scaled");
	check(qtkit_scaled_font(pixels, 0.8).pixelSize() == 16, "and one in pixels, as Android's are");
	check(qtkit_scaled_font(points, 0) == points, "no size asked, no change");
	check(qtkit_fixed_font(pixels).pixelSize() == 20 &&
	          qFuzzyCompare(qtkit_fixed_font(points).pointSizeF(), 10.0),
	      "the fixed font at the text's size");
}

void test_fold()
{
	QWidget page;
	QVBoxLayout column(&page);
	qtkit_fold *fold = new qtkit_fold(QStringLiteral("This host"));
	QLineEdit *inside = new QLineEdit;
	fold->body()->addWidget(inside);
	column.addWidget(fold);
	page.show();
	QApplication::processEvents();
	const int closed = fold->sizeHint().height();
	check(!inside->isVisible() && !fold->is_open(), "a part of a page is closed until asked");
	fold->findChild<QToolButton *>()->click();
	QApplication::processEvents();
	check(inside->isVisible() && fold->is_open() && fold->sizeHint().height() > closed, "its heading opens it");
	fold->set_open(false);
	check(!inside->isVisible(), "and the program closes it");
}

void test_crowding()
{
	QWidget view;
	QVBoxLayout column(&view);
	QLabel *silent = new QLabel;
	QTableWidget *table = new QTableWidget(2, 2);
	table->verticalHeader()->setDefaultSectionSize(40);
	QPushButton *wide = new QPushButton(QStringLiteral("OK"));
	QWidget *box = new QWidget;
	QVBoxLayout *in_box = new QVBoxLayout(box);
	in_box->setContentsMargins(9, 9, 9, 9);
	in_box->addWidget(new QCheckBox(QStringLiteral("x")));
	for (QWidget *each : QWidgetList{ silent, table, wide, box })
		column.addWidget(each);
	const QStringList found = qtkit_not_compact(&view);
	for (const QString &one : found)
		std::printf("note: %s\n", qPrintable(one));
	check(found.size() == 4, "each of four ways to waste a window is found");
	silent->hide();
	table->verticalHeader()->setDefaultSectionSize(table->fontMetrics().height() + 4);
	column.setAlignment(wide, Qt::AlignLeft);
	box->setProperty("qtkit_roomy", true);
	check(qtkit_not_compact(&view).isEmpty(), "and none in a window that wastes nothing, nor what is meant");
	check(!view.isVisible(), "the view left as it was");
}

}

void test_fit()
{
	test_fold();
	test_crowding();
	test_stack();
	test_elided();
	test_form();
	test_fonts();
}
