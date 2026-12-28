#include "style_checks.h"

#include "check.h"
#include "qtkit/qtkit_contrast.h"
#include "qtkit/qtkit_style.h"
#include "qtkit/qtkit_theme.h"

#include <QApplication>
#include <QCheckBox>
#include <QCalendarWidget>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollBar>
#include <QSet>
#include <QSlider>
#include <QSpinBox>
#include <QSplitter>
#include <QStyleFactory>
#include <QStyleOptionButton>
#include <QStyleOptionSpinBox>
#include <QStyleOptionViewItem>
#include <QTabBar>
#include <QTableWidget>
#include <QTest>
#include <QTreeWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include <cmath>
#include <cstdio>
#include <memory>
#include <utility>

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

// The contrast, at its middle, of a push button that is on and one that is not.
double told_apart(const QStyle *style, const QPalette &palette)
{
	const auto middle = [&](QStyle::State state) {
		QImage image(60, 30, QImage::Format_RGB32);
		image.fill(palette.color(QPalette::Window));
		QPainter painter(&image);
		QStyleOptionButton option;
		option.palette = palette;
		option.rect = image.rect();
		option.state = QStyle::State_Enabled | state;
		style->drawPrimitive(QStyle::PE_PanelButtonCommand, &option, &painter);
		painter.end();
		const double grey = image.pixelColor(30, 15).lightnessF();
		return std::pow(grey, 2.2) + 0.05;
	};
	const double on = middle(QStyle::State_On), off = middle(QStyle::State_Raised);
	return qMax(on, off) / qMin(on, off);
}

void test_contrast()
{
	check(qRound(qtkit_contrast(Qt::black, Qt::white)) == 21 && qtkit_contrast(Qt::red, Qt::red) == 1,
	      "a contrast is WCAG's");
	const QColor yellow(230, 210, 40);
	const QColor on_white = qtkit_readable(yellow, Qt::white), on_black = qtkit_readable(QColor(20, 20, 90), Qt::black);
	check(qtkit_contrast(on_white, Qt::white) >= 4.5 && qAbs(on_white.hslHue() - yellow.hslHue()) < 8 &&
	          qtkit_contrast(on_black, Qt::black) >= 4.5 && on_black.blue() > on_black.red(),
	      "a colour nobody could read is moved until they can, and is still that colour");
	check(qtkit_readable(Qt::darkRed, Qt::white) == QColor(Qt::darkRed), "and one they can is left");
	const QColor faint(0, 0, 0, 60);
	check(qtkit_contrast(qtkit_readable(faint, Qt::white), Qt::white) >= 4.5 && qtkit_readable(faint, Qt::white).alpha() == 255,
	      "a see-through one counts as what is seen of it");
	QPalette dark(QColor(40, 40, 40));
	for (const QPalette &palette : { QApplication::style()->standardPalette(), dark }) {
		const QColor ground = palette.color(QPalette::Base), words = palette.color(QPalette::Text), dim = qtkit_dim(palette);
		check(qtkit_contrast(dim, ground) >= 4.5 && qtkit_contrast(dim, ground) < qtkit_contrast(words, ground),
		      "words that matter less are fainter than the rest, and can be read");
	}
}

// What is pressed inside a control, by pressing it.
void test_parts()
{
	QWidget window;
	QVBoxLayout column(&window);
	QSpinBox number, narrow, far;
	narrow.setFixedWidth(80);
	narrow.setRange(0, 10000);
	far.setRange(0, 65535);
	QComboBox choice;
	choice.setEditable(true);
	choice.addItems({ QStringLiteral("one"), QStringLiteral("two") });
	QToolButton more;
	more.setPopupMode(QToolButton::MenuButtonPopup);
	QLineEdit search;
	search.setClearButtonEnabled(true);
	search.setText(QStringLiteral("a word"));
	QSplitter panes;
	panes.addWidget(new QListWidget);
	panes.addWidget(new QListWidget);
	QTreeWidget sorted;
	sorted.setSortingEnabled(true);
	QTreeWidget named;
	named.header()->setSectionsClickable(false);
	for (QWidget *each : QWidgetList{ &number, &narrow, &far, &choice, &more, &search, &panes, &sorted, &named })
		column.addWidget(each);
	column.setAlignment(&far, Qt::AlignLeft);
	const int mouse_handle = panes.handleWidth();
	const int mouse_header = sorted.header()->sizeHint().height();
	for (const Qt::LayoutDirection way : { Qt::LeftToRight, Qt::RightToLeft }) {
		window.setLayoutDirection(way);
		window.resize(360, 900);
		window.show();
		qtkit_set_touch(true);
		QTest::qWait(20);
		number.setValue(50);
		const auto from_end = [&](const QWidget &of, int far_in) {
			return QPoint(way == Qt::LeftToRight ? of.width() - far_in : far_in, of.height() / 2);
		};
		// The far edge of each, and its corners up and down.
		for (const int in : { 3, 44 }) {
			for (const int down : { 3, number.height() - 4 })
				QTest::mouseClick(&number, Qt::LeftButton, Qt::NoModifier, QPoint(from_end(number, in).x(), down));
		}
		check(number.value() == 54, "a number field's plus is 48 wide and as tall as the field");
		for (const int in : { 52, 92 })
			QTest::mouseClick(&number, Qt::LeftButton, Qt::NoModifier, from_end(number, in));
		check(number.value() == 52, "and its minus is beside it, nearer the number");
		const QLineEdit *written = number.findChild<QLineEdit *>();
		check(written->width() > 200 && (way == Qt::LeftToRight ? written->geometry().right() < number.width() - 96
		                                                        : written->geometry().left() >= 96),
		      "the number is not under them");
		far.setValue(65535);
		const QLineEdit *port = far.findChild<QLineEdit *>();
		check(far.width() >= 96 + port->fontMetrics().horizontalAdvance(QStringLiteral("65535")) &&
		          port->width() >= port->fontMetrics().horizontalAdvance(QStringLiteral("65535")),
		      "one as wide as it asks to be has room for its number");
		check(narrow.findChild<QLineEdit *>()->width() >= narrow.fontMetrics().horizontalAdvance(QStringLiteral("10000")),
		      "and one a program made narrow keeps its number, with less to press");
		QTest::mouseClick(&choice, Qt::LeftButton, Qt::NoModifier, from_end(choice, 44));
		const bool opened = choice.view()->isVisible();
		choice.hidePopup();
		check(opened && choice.lineEdit()->width() < choice.width() - 48, "the arrow of a list to write in is 48 wide");
		more.resize(more.sizeHint());
		check(more.sizeHint().width() >= 48 + 10, "and of a button with a menu beside what it does");
		QToolButton *empty = search.findChild<QToolButton *>();
		check(empty->width() >= 48 && empty->height() >= 40, "a field is emptied by a finger");
		QTest::mouseClick(&search, Qt::LeftButton, Qt::NoModifier, QPoint(0, 0));
		QTest::mouseClick(empty, Qt::LeftButton, Qt::NoModifier, QPoint(3, 3));
		check(search.text().isEmpty(), "beside its cross too");
		search.setText(QStringLiteral("a word"));
		check(panes.handleWidth() == qtkit_style::k_handle, "what is between two panes can be taken hold of");
		check(sorted.header()->height() >= 48 && named.header()->height() < 40,
		      "a heading that sorts is 48 tall, and one that names is not");
		qtkit_set_touch(false);
		QTest::qWait(20);
		check(panes.handleWidth() == mouse_handle && sorted.header()->sizeHint().height() == mouse_header &&
		          written->width() > number.width() - 60 && empty->width() < 30,
		      "and each is a mouse's again");
	}
	qtkit_set_touch(true);
	{
		// As a program's page has them: a row of its own for each kind.
		QToolButton icon, sign, worded, sized, turned;
		icon.setIcon(QApplication::style()->standardIcon(QStyle::SP_ArrowBack));
		sign.setText(QStringLiteral("\u00d7"));
		worded.setText(QStringLiteral("fx"));
		sized.setIcon(icon.icon());
		sized.setMinimumWidth(36);
		turned.setArrowType(Qt::DownArrow);
		QPushButton flat;
		flat.setIcon(icon.icon());
		check(icon.sizeHint().width() >= 48 && sign.sizeHint().width() >= 48 && turned.sizeHint().width() >= 48 &&
		          flat.sizeHint().width() >= 48,
		      "a button of an icon or a sign alone is as wide as a finger");
		check(worded.sizeHint().width() < 48 && sized.sizeHint().width() < 48, "but no word, nor one its program made narrow");
		QDateTimeEdit day;
		day.setCalendarPopup(true);
		day.setDisplayFormat(QStringLiteral("yyyy-MM-dd hh:mm"));
		day.resize(day.sizeHint());
		day.show();
		const QLineEdit *date = day.findChild<QLineEdit *>();
		check(date->width() >= date->fontMetrics().horizontalAdvance(day.text()) + 4, "a date as wide as it asks to be is not cut");
		QSpinBox speed;
		speed.setRange(0, 10000000);
		speed.setSuffix(QStringLiteral(" kbit/s"));
		speed.setValue(1000000);
		speed.setFixedWidth(150);
		speed.show();
		const QLineEdit *said = speed.findChild<QLineEdit *>();
		check(said->width() >= said->fontMetrics().horizontalAdvance(speed.text()) + 4,
		      "nor a number with its unit in a width its program gave it");
		QSpinBox framed;
		framed.setStyleSheet(QStringLiteral("QSpinBox { border: 1px solid red }"));
		framed.resize(300, 48);
		framed.show();
		framed.setValue(50);
		QTest::qWait(20);
		// Whichever way the parts lie, both can be hit past the line.
		QSet<int> reached;
		for (const int down : { 12, 24, 36 })
			for (int at = framed.findChild<QLineEdit *>()->geometry().right() + 3; at < 299; at += 6) {
				framed.setValue(50);
				QTest::mouseClick(&framed, Qt::LeftButton, Qt::NoModifier, QPoint(at, down));
				reached << framed.value();
			}
		check(reached.contains(49) && reached.contains(51), "with a style sheet's border both its steps can be pressed");
		QTableWidget rows(1, 2);
		QListWidget list;
		qtkit_set_touch(false);
		const int high = rows.minimumSizeHint().height(), wide = list.minimumSizeHint().width();
		qtkit_set_touch(true);
		// The bar beside it is broader, and no more than that.
		check(rows.minimumSizeHint().height() <= high + 8 && list.minimumSizeHint().width() <= wide + 8,
		      "a list can be as low and as narrow as under a mouse");
	}
	QCalendarWidget month;
	month.resize(month.sizeHint());
	month.show();
	if (QToolButton *year = month.findChild<QToolButton *>(QStringLiteral("qt_calendar_yearbutton")))
		year->click();
	const QWidget *typed = month.findChild<QWidget *>(QStringLiteral("qt_calendar_yearedit")),
	              *next = month.findChild<QWidget *>(QStringLiteral("qt_calendar_nextmonth"));
	check(typed && next && typed->isVisible() && !typed->geometry().intersects(next->geometry()),
	      "a year typed in it leaves the next month to be pressed");
	int turns = 0;
	for (const QToolButton *turn : month.findChildren<QToolButton *>())
		turns += turn->objectName().endsWith(QLatin1String("month")) && turn->sizeHint().width() >= 48 && turn->sizeHint().height() >= 48;
	check(turns == 2, "the months of a calendar are turned by a finger");
	QTabBar closable;
	closable.setTabsClosable(true);
	closable.addTab(QStringLiteral("one"));
	const QWidget *close = closable.tabButton(0, QTabBar::RightSide);
	{
		// What is made anew by a widget that hears of it, and what Qt sizes once.
		class remaker : public QWidget {
		public:
			QList<QWidget *> rows;
			void remake()
			{
				qDeleteAll(std::exchange(rows, {}));
				for (int each = 0; each < 20; ++each)
					rows << new QLabel(this);
			}
			void changeEvent(QEvent *event) override
			{
				if (event->type() == QEvent::StyleChange)
					remake();
			}
		} list;
		list.remake();
		QComboBox written;
		written.setEditable(true);
		written.setFixedSize(200, 48);
		written.show();
		QTest::qWait(20);
		const QImage before = written.grab().toImage();
		qtkit_set_touch(false);
		const bool small = close->width() < 30 && closable.sizeHint().height() < 40;
		written.grab();
		qtkit_set_touch(true);
		check(small && close->width() >= 48, "a tab's cross that was there follows the switch");
		check(written.grab().toImage() == before, "and a list to write in is drawn as it is pressed");
	}
	check(close && close->width() >= 48 && close->height() >= 38 && closable.sizeHint().height() <= 50,
	      "a tab's cross is as wide as a finger, and the tab no taller for it");
	// Held down it is seen, and one that can go no further is grey.
	QStyleOptionSpinBox option;
	option.initFrom(&number);
	option.direction = Qt::LeftToRight;
	option.rect = QRect(0, 0, 200, 48);
	option.palette = QApplication::palette();
	option.state |= QStyle::State_Enabled;
	option.subControls = QStyle::SC_All;
	const auto drawn = [&](QAbstractSpinBox::StepEnabled steps, QStyle::SubControls held) {
		option.stepEnabled = steps;
		option.activeSubControls = held;
		option.state.setFlag(QStyle::State_Sunken, held != QStyle::SC_None);
		QImage image(200, 48, QImage::Format_RGB32);
		image.fill(Qt::white);
		QPainter painter(&image);
		QApplication::style()->drawComplexControl(QStyle::CC_SpinBox, &option, &painter, nullptr);
		painter.end();
		return image;
	};
	const QAbstractSpinBox::StepEnabled both = QAbstractSpinBox::StepUpEnabled | QAbstractSpinBox::StepDownEnabled;
	const QImage at_rest = drawn(both, QStyle::SC_None), at_end = drawn(QAbstractSpinBox::StepDownEnabled, QStyle::SC_None),
	             held = drawn(both, QStyle::SC_SpinBoxUp);
	const QRect plus(152, 0, 48, 48), minus(104, 0, 48, 48);
	check(at_rest.copy(plus) != at_end.copy(plus) && at_rest.copy(minus) == at_end.copy(minus),
	      "the plus of a number that is as high as it goes is grey");
	check(at_rest.copy(plus) != held.copy(plus) && at_rest.copy(minus) == held.copy(minus), "one held down is seen to be");
	qtkit_set_touch(false);
}

void test_touch(QApplication &application)
{
	QWidget window;
	QVBoxLayout column(&window);
	QPushButton button(QStringLiteral("press"));
	QLineEdit line;
	QSlider slider(Qt::Horizontal);
	QListWidget list;
	list.addItem(QStringLiteral("row"));
	for (QWidget *each : QWidgetList{ &button, &line, &slider, &list })
		column.addWidget(each);
	window.show();
	const int plain = button.sizeHint().height();
	qtkit_set_touch(true);
	check(!qtkit_touch() && button.sizeHint().height() == plain && plain < 40,
	      "a phone's layout under a mouse keeps a mouse's sizes");
	qtkit_set_touch(false);

	qtkit_set_finger(1);
	check(button.sizeHint().height() == plain, "a touchscreen alone does not make everything taller");
	qtkit_set_touch(true);
	QApplication::processEvents();
	check(button.sizeHint().height() >= 48 && line.sizeHint().height() >= 48 &&
	          slider.sizeHint().height() >= 48 && list.sizeHintForRow(0) >= 48 && row_height() >= 48,
	      "asked for with a finger, what it presses is 48 pixels tall, in an open window too");
	QScrollBar bar(Qt::Vertical);
	check(bar.sizeHint().width() == 20 && application.style()->pixelMetric(QStyle::PM_ScrollBarSliderMin, nullptr, &bar) >= 48,
	      "a scroll bar is broader, and the handle of a long list can be taken hold of");
	QListWidget chores;
	chores.addItem(QStringLiteral("a chore"));
	chores.item(0)->setCheckState(Qt::Unchecked);
	chores.resize(300, 200);
	chores.show();
	QApplication::processEvents();
	const QRect chore = chores.visualItemRect(chores.item(0));
	const auto tapped = [&](const QPoint &at) {
		QTest::mouseClick(chores.viewport(), Qt::LeftButton, Qt::NoModifier, at);
		return chores.item(0)->checkState() == Qt::Checked;
	};
	check(tapped(chore.topLeft() + QPoint(44, 3)) && !tapped(chore.bottomLeft() + QPoint(2, -3)),
	      "a row's tick box is ticked by a finger beside it");
	check(!tapped(chore.center()), "and not by one on its words");
	const QImage row = chores.viewport()->grab(chore).toImage();
	check(row.pixel(44, 3) == row.pixel(chore.width() - 4, 3), "whose box is drawn no larger");
	QTabBar tabs;
	for (int page = 0; page < 30; ++page)
		tabs.addTab(QStringLiteral("page %1").arg(page));
	tabs.resize(300, tabs.sizeHint().height());
	tabs.show();
	QApplication::processEvents();
	int arrows = 0;
	for (const QToolButton *arrow : tabs.findChildren<QToolButton *>())
		arrows += arrow->isVisible() && arrow->width() >= 48 && arrow->height() >= 48;
	check(arrows == 2, "the arrows of a row of tabs can be hit");
	QSpinBox number;
	QComboBox choice;
	choice.setEditable(true);
	std::printf("note: for a finger a spin box is %d tall and an editable combo box %d\n",
	            number.sizeHint().height(), choice.sizeHint().height());
	check(number.sizeHint().height() == 48 && choice.sizeHint().height() == 48,
	      "a box with a line in it is one target and not two");
	QStyleOptionMenuItem item;
	item.menuItemType = QStyleOptionMenuItem::Separator;
	check(application.style()->sizeFromContents(QStyle::CT_MenuItem, &item, QSize(60, 4)).height() < 20,
	      "a menu's line between items is not");
	const auto focused = [&](QStyle::State state) {
		QImage image(60, 50, QImage::Format_RGB32);
		image.fill(Qt::white);
		QPainter painter(&image);
		QStyleOptionButton option;
		option.palette = application.palette();
		option.rect = image.rect();
		option.state = QStyle::State_Enabled | QStyle::State_Raised | state;
		application.style()->drawControl(QStyle::CE_PushButton, &option, &painter);
		check(option.state.testFlag(QStyle::State_HasFocus) == state.testFlag(QStyle::State_HasFocus),
		      "the option is handed back as it came");
		painter.end();
		return image;
	};
	check(focused(QStyle::State_HasFocus | QStyle::State_KeyboardFocusChange) == focused(QStyle::State_None),
	      "what was tapped is not left framed");
	qtkit_set_touch(false);
	check(button.sizeHint().height() == plain, "and a mouse's again when it is turned off");
	check(focused(QStyle::State_HasFocus | QStyle::State_KeyboardFocusChange) != focused(QStyle::State_None),
	      "where the frame is back, for the keys");
	test_parts();
	qtkit_set_finger(0);
}

// How far from its ground a menu entry's words come, at their farthest.
int entry_stands_out(const QStyle *style, QPalette palette, bool enabled)
{
	QImage image(120, 24, QImage::Format_RGB32);
	const QColor ground = palette.color(QPalette::Window);
	image.fill(ground);
	QPainter painter(&image);
	QStyleOptionMenuItem entry;
	entry.palette = palette;
	entry.palette.setCurrentColorGroup(enabled ? QPalette::Active : QPalette::Disabled);
	entry.state = enabled ? QStyle::State_Enabled : QStyle::State_None;
	entry.menuItemType = QStyleOptionMenuItem::Normal;
	entry.text = QStringLiteral("Disconnect");
	entry.rect = image.rect();
	style->drawControl(QStyle::CE_MenuItem, &entry, &painter);
	painter.end();
	int far = 0;
	for (int y = 2; y < image.height() - 2; ++y)
		for (int x = 2; x < image.width() - 2; ++x)
			far = qMax(far, qAbs(image.pixelColor(x, y).lightness() - ground.lightness()));
	return far;
}

void test_palettes()
{
	QPalette ghostly = qtkit_dark_palette();
	ghostly.setColor(QPalette::Disabled, QPalette::Light, Qt::white);
	const QStyle *drawn = QApplication::style();
	const int on = entry_stands_out(drawn, qtkit_dark_palette(), true);
	const int off = entry_stands_out(drawn, qtkit_dark_palette(), false);
	const int ghost = entry_stands_out(drawn, ghostly, false);
	std::printf("note: a menu entry's words from their ground: %d, disabled %d, %d with a white ghost\n", on,
	            off, ghost);
	const int dim = qtkit_dark_palette().color(QPalette::Disabled, QPalette::Text).lightness() -
	                qtkit_dark_palette().color(QPalette::Window).lightness();
	// Qt 6.12 draws the words once.
	if (ghost <= dim + 2)
		std::printf("note: Qt %s draws no ghost, and nothing here keeps it away\n", qVersion());
	check((ghost > dim + 20 || QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)) && off <= dim + 2 && off < on,
	      "a disabled entry is the dim one, with no brighter ghost under it");

	// Android's own pair: near black on a deep blue, 2.6 to 1.
	QPalette palette;
	palette.setColor(QPalette::Highlight, QColor(0x49, 0x5d, 0x92));
	palette.setColor(QPalette::HighlightedText, QColor(0x1a, 0x1b, 0x21));
	check(qtkit_contrast(Qt::white, qtkit_dark_palette().color(QPalette::Highlight)) >= 4.5,
	      "a chosen row's words read in our own dark palette");
	qtkit_style::mend_highlighted_text(palette);
	check(palette.color(QPalette::HighlightedText) == Qt::white, "a chosen row's words read");
	const QColor kept(0xee, 0xee, 0xff);
	palette.setColor(QPalette::Highlight, QColor(0x30, 0x40, 0x80));
	palette.setColor(QPalette::HighlightedText, kept);
	qtkit_style::mend_highlighted_text(palette);
	check(palette.color(QPalette::HighlightedText) == kept, "and one that reads is left");

	// As Qt's plugin hands over Android's: disabled words of the others' colour.
	QPalette same;
	for (QPalette::ColorGroup group : { QPalette::Active, QPalette::Inactive, QPalette::Disabled }) {
		same.setColor(group, QPalette::Text, QColor(26, 27, 33));
		same.setColor(group, QPalette::Base, Qt::white);
		same.setColor(group, QPalette::ButtonText, QColor(26, 27, 33));
		same.setColor(group, QPalette::Button, QColor(230, 230, 240));
	}
	const auto darkest = [&](bool enabled) {
		QListWidget one;
		one.setPalette(same);
		one.setFrameShape(QFrame::NoFrame);
		QListWidgetItem *row = new QListWidgetItem(QStringLiteral("Back up ay now"), &one);
		row->setFlags(enabled ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::ItemIsSelectable);
		one.resize(200, 40);
		const QImage drawn = one.grab().toImage();
		int least = 255;
		for (int y = 0; y < drawn.height(); ++y)
			for (int x = 0; x < drawn.width(); ++x)
				least = qMin(least, qGray(drawn.pixel(x, y)));
		return least;
	};
	check(darkest(false) > darkest(true) + 60, "a disabled row looks it, where the platform has one colour for both");
	qtkit_style::mend_disabled_text(same);
	check(same.color(QPalette::Disabled, QPalette::ButtonText).lightness() > 100 &&
	          same.color(QPalette::Active, QPalette::ButtonText) == QColor(26, 27, 33),
	      "and so a palette's words");
	QPalette apart = qtkit_dark_palette();
	const QPalette before = apart;
	qtkit_style::mend_disabled_text(apart);
	check(apart == before, "one that tells them apart is left");

	QPalette dark = qtkit_dark_palette();
	const QColor ours = dark.color(QPalette::PlaceholderText);
	qtkit_style::mend_placeholder(dark);
	check(dark.color(QPalette::PlaceholderText) == ours, "a hint that can be read is left");
	dark.setColor(QPalette::PlaceholderText, QColor(0x28, 0x28, 0x2c));
	qtkit_style::mend_placeholder(dark);
	check(dark.color(QPalette::PlaceholderText).alpha() == 128 &&
	          dark.color(QPalette::PlaceholderText).lightness() > 200,
	      "one lost on its ground is half the text's colour");
}

// A program's own proxy, which has no name.
class own_style : public QProxyStyle {};

}

// A button held down, on every grey there is.
void test_held()
{
	int hard = 0, same = 0;
	for (int grey = 0; grey < 256; ++grey) {
		QToolButton button;
		button.setPalette(QPalette(QColor(grey, grey, grey)));
		button.setCheckable(true);
		button.resize(60, 40);
		const QColor up = button.grab().toImage().pixelColor(8, 20);
		button.setChecked(true);
		const QColor down = button.grab().toImage().pixelColor(8, 20);
		const QColor words = button.palette().color(QPalette::ButtonText);
		hard += qtkit_contrast(words, down) < qMin(4.0, qtkit_contrast(words, up) - 0.2);
		same += qtkit_contrast(up, down) < 1.3;
	}
	check(hard == 0, "a held button's words can be read on any grey");
	check(same == 0, "and it is seen to be held");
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
	const QString sheet = QStringLiteral("QLabel#none { color: red; }");
	application.setStyleSheet(sheet);
	check(qtkit_style::install(application) && page().edge() == qtkit_style::k_gap && application.styleSheet() == sheet,
	      "put under a style sheet that was there before");
	application.setStyleSheet(QString());
	application.setStyle(QStringLiteral("Fusion"));
	{
		// As Android gives it: a line's hint a little darker than its text.
		QPalette of_a_line = application.palette();
		of_a_line.setColor(QPalette::Text, QColor(33, 33, 33));
		of_a_line.setColor(QPalette::PlaceholderText, Qt::black);
		QApplication::setPalette(of_a_line, "QLineEdit");
		const auto alike = [] {
			QLineEdit line;
			line.ensurePolished(); // it has its class's from then on
			const QPalette its = line.palette();
			return its.color(QPalette::PlaceholderText).alpha() == 255;
		};
		const bool as_it_was = alike();
		qtkit_style::install(application);
		const bool mended = !alike();
		QApplication::setPalette(of_a_line, "QLineEdit");
		check(as_it_was && mended && !alike(), "a line's hint is told from what is written, given before the style or after");
		application.setPalette(application.style()->standardPalette());
		application.setStyle(QStringLiteral("Fusion"));
	}
	const QPalette before = application.palette();
	check(qtkit_style::install(application), "put over a style with a name");
	QStyle *installed = application.style();
	check(qtkit_style::install(application) && qtkit_style::install(application, "fusion") &&
	          application.style() == installed,
	      "and not a second time");
	check(application.palette() == before && application.palette().resolveMask() == before.resolveMask(),
	      "the palette is as it was, and no more the program's choice than it was");
	{
		const QPalette by_qt = std::unique_ptr<QStyle>(QStyleFactory::create("Fusion"))->standardPalette();
		QPalette polished = by_qt, red = by_qt;
		red.setColor(QPalette::Highlight, Qt::red);
		installed->polish(polished);
		installed->polish(red);
		QPalette dark = by_qt;
		dark.setColor(QPalette::HighlightedText, QColor(240, 240, 240));
		installed->polish(dark);
		check(qtkit_contrast(QColor(240, 240, 240), dark.color(QPalette::Highlight)) >= 4.5, "nor is Qt's dark palette's left");
		check(qtkit_contrast(Qt::white, by_qt.color(QPalette::Highlight)) < 4.0 &&
		          qtkit_contrast(Qt::white, polished.color(QPalette::Highlight)) >= 4.5 &&
		          installed->standardPalette().color(QPalette::Highlight) == polished.color(QPalette::Highlight) &&
		          red.color(QPalette::Highlight) == Qt::red,
		      "Qt's own blue is made to read under white, and any other left");
	}
	{
		QCheckBox box(QStringLiteral("Pin"));
		QRadioButton one(QStringLiteral("One"));
		const auto square = [&](const QAbstractButton &button, QStyle::PixelMetric metric) {
			QStyleOptionButton option;
			option.initFrom(&button);
			return installed->pixelMetric(metric, &option, &button);
		};
		const int usual = square(box, QStyle::PM_IndicatorWidth);
		const int by_qt = std::unique_ptr<QStyle>(QStyleFactory::create("Fusion"))->pixelMetric(QStyle::PM_IndicatorWidth);
		QFont twice = box.font();
		twice.setPointSizeF(twice.pointSizeF() * 2);
		box.setFont(twice);
		one.setFont(twice);
		check(usual <= by_qt + 1 && square(box, QStyle::PM_IndicatorHeight) >= box.fontMetrics().height() * 3 / 4 &&
		          square(one, QStyle::PM_ExclusiveIndicatorWidth) >= one.fontMetrics().height() * 3 / 4,
		      "a check box's square grows with its text");
	}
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

	for (const bool dark : { true, false }) {
		const QPalette palette = dark ? qtkit_dark_palette() : application.style()->standardPalette();
		std::printf("note: a button on against one off, %s: Fusion %.2f to 1, qtkit %.2f\n",
		            dark ? "dark" : "light", told_apart(fusion, palette),
		            told_apart(application.style(), palette));
		check(told_apart(fusion, palette) < 1.5 && told_apart(application.style(), palette) >= 1.5,
		      "a button that is on is seen to be");
	}
	{
		QPixmap icon(16, 16);
		icon.fill(QColor(0, 0, 160));
		QStyleOption on_light;
		on_light.palette = QPalette(QColor(0xf0, 0xf0, 0xf0));
		const auto grey = [&](const QStyle *style) {
			return style->generatedIconPixmap(QIcon::Disabled, icon, &on_light).toImage().pixelColor(8, 8);
		};
		const QColor theirs = grey(fusion), ours = grey(application.style());
		check(ours.red() == ours.blue() && ours.red() < theirs.red() && ours.red() > qGray(0, 0, 160),
		      "a disabled icon is grey, and less faded than Qt's");
	}
	delete fusion;
	test_contrast();
	test_touch(application);
	test_palettes();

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
	test_held();
	qtkit_set_finger(-1);
	application.setStyleSheet(QStringLiteral("QLabel#none { color: red; }"));
	check(qtkit_style::install(application, QStringLiteral("Fusion")) && qtkit_style::install(application),
	      "it is known to be there under a style sheet of the application's");
	application.setStyleSheet(QString());
}
