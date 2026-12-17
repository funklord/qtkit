#include "style_checks.h"

#include "check.h"
#include "qtkit/qtkit_style.h"
#include "qtkit/qtkit_theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QPainter>
#include <QPushButton>
#include <QStyleFactory>
#include <QStyleOptionButton>
#include <QStyleOptionViewItem>
#include <QTableWidget>
#include <QVBoxLayout>

#include <cstdio>

namespace {

// A page as a program has one, saying no margins of its own.
struct page {
	QWidget window;
	QVBoxLayout *column = new QVBoxLayout(&window);
	QPushButton *first = new QPushButton(QStringLiteral("first"));
	QPushButton *second = new QPushButton(QStringLiteral("second"));

	page()
	{
		column->addWidget(first);
		column->addWidget(second);
		window.resize(window.sizeHint());
		column->activate();
	}
	int edge() const { return first->y(); }
	int between() const { return second->y() - first->geometry().bottom() - 1; }
};

int row_height()
{
	QTableWidget table(3, 1);
	return table.rowHeight(1);
}

// How far the brightest pixel of an unticked indicator stands above the
// ground it is drawn on.
int outline(const QStyle *style, QStyle::PrimitiveElement element, bool enabled = true)
{
	const QPalette palette = qtkit_dark_palette();
	QImage image(20, 20, QImage::Format_RGB32);
	image.fill(palette.color(QPalette::Base));
	QPainter painter(&image);
	QStyleOptionViewItem item;
	QStyleOptionButton button;
	QStyleOption *option = &button;
	if (element == QStyle::PE_IndicatorItemViewItemCheck)
		option = &item;
	option->palette = palette;
	option->rect = QRect(3, 3, 13, 13);
	option->state = QStyle::State_Off | (enabled ? QStyle::State_Enabled : QStyle::State_None);
	style->drawPrimitive(element, option, &painter);
	painter.end();
	int brightest = 0;
	for (int y = 0; y < image.height(); ++y)
		for (int x = 0; x < image.width(); ++x)
			brightest = qMax(brightest, image.pixelColor(x, y).lightness());
	return brightest - palette.color(QPalette::Base).lightness();
}

// A program's own proxy, which has no name.
class own_style : public QProxyStyle {};

}

void test_style(QApplication &application)
{
	qtkit_set_finger(0);
	check(!qtkit_finger(), "no finger, as a test says");
	application.setStyle(QStringLiteral("Fusion"));
	{
		const page plain;
		// What is mended, or the checks below would hold with nothing done.
		check(plain.edge() > qtkit_style::k_gap && plain.between() > qtkit_style::k_gap,
		      "Qt's own gaps are wider than ours");
		check(row_height() == 30, "Qt's own table row is 30 pixels");
	}

	application.setStyle(new own_style);
	QStyle *theirs = application.style();
	check(!qtkit_style::install(application) && application.style() == theirs,
	      "a program's own style is left alone, and said to be");

	application.setStyle(QStringLiteral("Fusion"));
	const QPalette before = application.palette();
	check(qtkit_style::install(application), "put over a style with a name");
	QStyle *installed = application.style();
	check(qtkit_style::install(application) && qtkit_style::install(application, "fusion") &&
	          application.style() == installed,
	      "and not a second time");
	check(application.palette() == before &&
	          application.palette().resolveMask() == before.resolveMask(),
	      "the palette is as it was, and no more the program's choice than it was");
	{
		const page compact;
		check(compact.edge() == 4 && compact.between() == 4, "4 pixels round and between, under a mouse");
		QWidget window;
		QVBoxLayout column(&window);
		column.setContentsMargins(11, 12, 13, 14);
		column.setSpacing(7);
		check(column.contentsMargins() == QMargins(11, 12, 13, 14) && column.spacing() == 7,
		      "a layout that says its own keeps it");
	}
	{
		QTableWidget table(3, 1);
		const int text = table.fontMetrics().height();
		check(table.rowHeight(1) >= text && table.rowHeight(1) < 30,
		      "a table's row is its text's height");
		table.show();
		QFont large = table.font();
		large.setPixelSize(40);
		table.setFont(large);
		table.insertRow(3);
		std::printf("note: %d px of text, rows made before %d and after %d\n",
		            QFontMetrics(large).height(), table.rowHeight(1), table.rowHeight(3));
		check(table.rowHeight(3) >= QFontMetrics(large).height(),
		      "and grows with the table's font");
		table.verticalHeader()->setDefaultSectionSize(80);
		table.insertRow(4);
		std::printf("note: told 80: before %d, after %d\n", table.rowHeight(1), table.rowHeight(4));
		check(table.rowHeight(4) == 80, "a table that says its own keeps it");
	}

	qtkit_set_finger(1);
	{
		const page touched;
		check(qtkit_finger() && touched.edge() > 4 && touched.between() > 4 && row_height() == 30,
		      "with a finger, gaps and rows are Qt's own");
	}
	qtkit_set_finger(0);

	QStyle *fusion = QStyleFactory::create(QStringLiteral("Fusion"));
	for (const auto element : {QStyle::PE_IndicatorCheckBox, QStyle::PE_IndicatorItemViewItemCheck,
	                           QStyle::PE_IndicatorRadioButton}) {
		std::printf("note: an unticked box on the dark palette: Fusion %d, qtkit %d, disabled %d\n",
		            outline(fusion, element), outline(application.style(), element),
		            outline(application.style(), element, false));
		check(outline(application.style(), element) > 60 &&
		          outline(application.style(), element) > 2 * outline(fusion, element),
		      "an unticked box can be seen on a dark ground");
		check(outline(application.style(), element, false) < outline(application.style(), element),
		      "one that cannot be changed is dimmer");
	}
	delete fusion;

	// Under the theme, which sets a style of its own when it turns dark.
	application.setStyle(QStringLiteral("Windows"));
	{
		qtkit_theme theme(application, qtkit_choice::light);
		check(page().edge() == 4 && row_height() < 30, "the theme puts it on a light desktop");
		check(dynamic_cast<qtkit_style *>(application.style()) &&
		          static_cast<QProxyStyle *>(application.style())->baseStyle()->name() == "windows",
		      "over the style that was there");
		QWidget window;
		QVBoxLayout column(&window);
		QTableWidget table(3, 1);
		const int light_row = table.rowHeight(1);
		theme.set_choice(qtkit_choice::dark);
		check(page().edge() == 4 && row_height() < 30, "and keeps it when the desktop turns dark");
		check(column.contentsMargins().top() == 4 && table.rowHeight(1) < 30 &&
		          table.rowHeight(1) <= light_row + 2,
		      "in a window already open as well");
		check(static_cast<QProxyStyle *>(application.style())->baseStyle()->name() == "fusion" &&
		          outline(application.style(), QStyle::PE_IndicatorItemViewItemCheck) > 60,
		      "over Fusion then, its boxes to be seen");
		theme.set_choice(qtkit_choice::light);
		check(page().edge() == 4, "and when it turns light again");
	}
	qtkit_set_finger(-1);
}
