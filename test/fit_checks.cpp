#include "fit_checks.h"

#include "check.h"
#include "qtkit/qtkit_fit.h"
#include "qtkit/qtkit_full_screen.h"
#include "qtkit/qtkit_font.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_wrapping_check.h"

#include <QApplication>
#include <QCheckBox>
#include <QDialog>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QHash>
#include <QHelpEvent>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProxyStyle>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QTableWidget>
#include <QTabWidget>
#include <QTest>
#include <QTextEdit>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

#include <functional>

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

void test_stack_at_its_least()
{
	qtkit_page_stack stack;
	QWidget *page = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(page);
	QLabel *words = new QLabel(QStringLiteral("many words here ").repeated(10));
	words->setWordWrap(true);
	column->addWidget(words);
	column->addWidget(new QPlainTextEdit);
	stack.addWidget(page);
	stack.resize(200, 600);
	stack.show();
	QApplication::processEvents();
	check(stack.minimumSizeHint().height() == column->totalMinimumHeightForWidth(200) &&
	          stack.minimumSizeHint().height() < stack.sizeHint().height(),
	      "a page with a text to write in may be lower than it would like");
	check(stack.minimumSizeHint().height() > words->heightForWidth(180), "and not so low that its words are cut");
}

void test_stack_in_a_layout()
{
	QWidget window;
	QVBoxLayout column(&window);
	column.setContentsMargins(0, 0, 0, 0);
	qtkit_page_stack *stack = new qtkit_page_stack;
	for (int times : { 1, 100 }) {
		QLabel *page = new QLabel(QStringLiteral("many words here ").repeated(times));
		page->setWordWrap(true);
		stack->addWidget(page);
	}
	column.addWidget(stack);
	column.addStretch(1);
	window.resize(300, 900);
	window.show();
	QApplication::processEvents();
	const auto fits = [&] {
		return stack->height() == stack->currentWidget()->heightForWidth(stack->width());
	};
	check(fits() && window.minimumSizeHint().height() < 100, "in a layout too, not as tall as a page of words it hides");
	stack->setCurrentIndex(1);
	QApplication::processEvents();
	check(fits() && stack->height() > 100, "and as tall as the words it shows");
	const int before = stack->height();
	window.resize(450, 900);
	QApplication::processEvents();
	check(fits() && stack->height() < before, "at the width it has");
}

// A page as high as its words want, that counts being asked.
class counted_page : public QWidget {
public:
	explicit counted_page(int area) : m_area(area)
	{
		QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Preferred);
		policy.setHeightForWidth(true);
		setSizePolicy(policy);
	}
	QSize sizeHint() const override { return QSize(200, m_area / 200); }
	QSize minimumSizeHint() const override { return QSize(50, 10); }
	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int width) const override
	{
		++asked;
		return m_area / qMax(1, width);
	}
	mutable int asked = 0;

private:
	int m_area;
};

// The height the tabs ask for with the first page in front, and how often the
// hidden one was asked in it and in a window of theirs made narrower.
template <class tabs_class>
void ask_tabs(int &height, int &hidden, int &turned)
{
	QWidget window;
	QVBoxLayout column(&window);
	tabs_class *tabs = new tabs_class;
	counted_page *front = new counted_page(20000), *behind = new counted_page(60000);
	tabs->addTab(front, QStringLiteral("One"));
	tabs->addTab(behind, QStringLiteral("Two"));
	column.addWidget(tabs);
	column.addStretch();
	window.resize(300, 500);
	window.show();
	QTest::qWait(20);
	behind->asked = 0;
	window.resize(260, 500);
	QTest::qWait(20);
	height = tabs->heightForWidth(240);
	hidden = behind->asked;
	tabs->setCurrentIndex(1);
	QTest::qWait(20);
	turned = tabs->heightForWidth(240);
}

void test_tabs()
{
	int height = 0, hidden = 0, turned = 0, own_height = 0, own_hidden = 0, own_turned = 0;
	ask_tabs<QTabWidget>(own_height, own_hidden, own_turned);
	ask_tabs<qtkit_tabs>(height, hidden, turned);
	check(own_hidden > 0 && own_height == own_turned, "Qt's tabs ask a hidden page, and are as high as it");
	check(hidden == 0 && height < own_height, "ours ask the one in front");
	check(qAbs(turned - own_turned) <= 2, "and are as high as Qt's once the larger is in front");
}

void test_form_area()
{
	// Taller than Qt's area asks for, and still within the two thirds of the
	// screen that Qt opens a window at by itself.
	const auto fill = [](QWidget *form) {
		const int most = QScrollArea().fontMetrics().height() * 24;
		QFormLayout *rows = new QFormLayout(form);
		while (form->sizeHint().height() <= most)
			rows->addRow(QStringLiteral("field"), new QLineEdit);
		return form;
	};
	QScrollArea own;
	own.setWidgetResizable(true);
	own.setWidget(fill(new QWidget));
	const int tall = own.widget()->sizeHint().height();
	check(own.sizeHint().height() < tall, "Qt's area asks for less than its form");
	QDialog dialog;
	QVBoxLayout column(&dialog);
	qtkit_form_area area(fill(new QWidget));
	column.addWidget(&area);
	dialog.show();
	QApplication::processEvents();
	check(!area.horizontalScrollBar()->isVisible() && !area.verticalScrollBar()->isVisible() &&
	          area.widget()->height() >= tall,
	      "a dialog round ours opens with all of it to see");
	const int before = area.sizeHint().height();
	static_cast<QFormLayout *>(area.widget()->layout())->addRow(QStringLiteral("one more"), new QLineEdit);
	QApplication::processEvents();
	check(column.sizeHint().height() > before + 10, "a row added is asked for as well");
	area.widget()->setMinimumHeight(20000);
	check(area.sizeHint().height() <= area.screen()->availableGeometry().height() * 9 / 10,
	      "and never more than the screen has");
	QWidget *under = new QWidget;
	QVBoxLayout *rest = new QVBoxLayout(under);
	QLabel *note = new QLabel(QStringLiteral("a note of many words, which goes on ").repeated(20));
	note->setWordWrap(true);
	rest->addWidget(note);
	rest->addWidget(new QPushButton(QStringLiteral("Save")));
	column.addWidget(under);
	QApplication::processEvents();
	check(dialog.sizeHint().height() <= area.screen()->availableGeometry().height() * 9 / 10,
	      "nor the dialog, with a note and buttons under it");
	QDialog both;
	QVBoxLayout halves(&both);
	qtkit_form_area upper(fill(new QWidget)), lower(fill(new QWidget));
	halves.addWidget(&upper);
	halves.addWidget(&lower);
	both.show();
	QApplication::processEvents();
	check(both.sizeHint().height() <= both.screen()->availableGeometry().height(), "two forms in one dialog ask of each other once");
}

void test_placing()
{
	const QRect room = QGuiApplication::primaryScreen()->availableGeometry();
	QWidget window;
	window.resize(300, 200);
	qtkit_place_window(&window, room.bottomRight() - QPoint(20, 20));
	check(room.contains(window.frameGeometry()) && window.frameGeometry().bottomRight() == room.bottomRight(),
	      "a window put at the corner lies against it and not over it");
	qtkit_place_window(&window, room.topLeft() + QPoint(40, 50));
	check(window.pos() == room.topLeft() + QPoint(40, 50), "where there is room it is where it was put");
	window.show();
	window.move(room.right() - 300, 50);
	window.resize(500, 200);
	QApplication::processEvents();
	qtkit_keep_on_screen(&window);
	check(room.contains(window.frameGeometry()), "one that grew over the edge comes back");
	window.resize(room.width() + 200, 200);
	QApplication::processEvents();
	qtkit_keep_on_screen(&window);
	check(window.pos().x() == room.left(), "and one wider than the screen shows its left");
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

	const auto fill = [](QWidget *into, int rows, const QString &note) {
		QFormLayout *all = new QFormLayout(into);
		for (int row = 0; row < rows; ++row)
			all->addRow(QStringLiteral("Name:"), new QLineEdit);
		if (!note.isEmpty())
			all->addRow(QString(), new qtkit_wrapping_check(note));
		qtkit_stack_form(all, into);
		return into;
	};
	QDialog small;
	QVBoxLayout column(&small);
	qtkit_form_area *area = new qtkit_form_area(fill(new QWidget, 3, QString()));
	column.addWidget(area);
	small.show();
	small.activateWindow();
	QTest::qWait(50);
	check(area->verticalScrollBar()->maximum() == 0, "a dialog too narrow for labels at the side opens high enough for them over the fields");
	check(qobject_cast<QLineEdit *>(small.focusWidget()), "and its first field has the focus, not what scrolls it");
	small.windowHandle()->resize(700, 400);
	QTest::qWait(50);
	small.hide();
	QTest::qWait(50);
	small.show();
	QTest::qWait(50);
	check(area->verticalScrollBar()->maximum() == 0, "and as high the next time");

	QDialog noted;
	QVBoxLayout under(&noted);
	QLabel *note = new QLabel(QString(90, QLatin1Char('x')));
	under.addWidget(note);
	qtkit_form_area *wide = new qtkit_form_area(fill(new QWidget, 6, QString()));
	under.addWidget(wide);
	noted.show();
	QTest::qWait(50);
	check(wide->height() <= wide->widget()->sizeHint().height() + 4, "no higher than it needs where a note makes it wide enough");

	QWidget tabbed;
	QHBoxLayout beside(&tabbed);
	QTabWidget *side = new QTabWidget;
	side->setFixedWidth(320);
	qtkit_form_area *pane = new qtkit_form_area(fill(new QWidget, 3, QString()));
	side->addTab(pane, QStringLiteral("form"));
	QLabel *words = new QLabel(QStringLiteral("x"));
	side->addTab(words, QStringLiteral("words"));
	beside.addWidget(side);
	beside.addWidget(new QTextEdit, 1);
	tabbed.resize(900, 600);
	tabbed.show();
	QTest::qWait(50);
	side->setCurrentIndex(1);
	QTest::qWait(50);
	words->setText(QStringLiteral("two\nlines"));
	QTest::qWait(50);
	side->setCurrentIndex(0);
	QTest::qWait(50);
	check(pane->widget()->findChild<QFormLayout *>()->rowWrapPolicy() == QFormLayout::WrapAllRows,
	      "a form in a narrow tab has its labels over the fields after another tab");

	QDialog read_only;
	QVBoxLayout off(&read_only);
	QWidget *greyed = fill(new QWidget, 30, QString());
	for (QLineEdit *each : greyed->findChildren<QLineEdit *>())
		each->setEnabled(false);
	qtkit_form_area *read = new qtkit_form_area(greyed);
	off.addWidget(read);
	read_only.resize(300, 300);
	read_only.show();
	QTest::qWait(50);
	check(read->focusPolicy() & Qt::TabFocus, "one with every field off is still scrolled by keys");

	QDialog other;
	QVBoxLayout rest(&other);
	QWidget *long_page = fill(new QWidget, 8, QStringLiteral("a sentence of some length that wraps ").repeated(3));
	rest.addWidget(new qtkit_form_area(long_page));
	other.resize(533, 300);
	other.show();
	QTest::qWait(50);
	other.resize(330, 500);
	QTest::qWait(50);
	const QCheckBox *box = long_page->findChild<QCheckBox *>();
	check(box->height() >= box->heightForWidth(box->width()), "a text that wraps is whole after the labels went over the fields");
	QLineEdit *last = long_page->findChildren<QLineEdit *>().constLast();
	last->setFocus();
	other.resize(330, 200);
	QTest::qWait(50);
	check(last->visibleRegion().boundingRect().height() == last->height(), "the field written in is in sight in a window made lower");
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

// The size a window of `size` opens at.
QSize opened(const QSize &size, const QSize &least = QSize(), const char *property = nullptr)
{
	QWidget window;
	if (property)
		window.setProperty(property, true);
	window.setMinimumSize(least);
	window.resize(size);
	window.show();
	QTest::qWait(10);
	return window.size();
}

void test_opening()
{
	const QSize screen = QGuiApplication::primaryScreen()->availableGeometry().size();
	const QSize large = screen + QSize(200, 200), small(300, 200);
	check(opened(large) == large, "Qt opens a window past the screen's edge");
	qtkit_fit_windows_to_screen(*qApp);
	const QSize now = opened(large);
	check(now.width() < screen.width() && now.height() <= screen.height() - 40 && now.height() > screen.height() * 3 / 4,
	      "now it fits, with room for a title bar");
	check(opened(small) == small, "a small one is as it was");
	check(opened(large, large) == large && opened(large, {}, "qtkit_own_size") == large,
	      "and one that can be no smaller, or says so");
}

// Closed and opened again, by way of what the program keeps.
void test_kept_window()
{
	QHash<QString, QByteArray> kept;
	int saves = 0;
	QSize left;
	QList<int> split;
	int panes = 2;
	bool large = false;
	const auto open = [&](const std::function<void(QWidget *, QSplitter *)> &change, int wait = 700) {
		QWidget window;
		window.resize(400, 300);
		QVBoxLayout column(&window);
		QSplitter *splitter = new QSplitter;
		splitter->setObjectName(QStringLiteral("sides"));
		splitter->addWidget(new QLabel(QStringLiteral("one")));
		splitter->addWidget(new QLabel(QStringLiteral("two")));
		if (panes == 3)
			splitter->addWidget(new QLabel(QStringLiteral("three")));
		column.addWidget(splitter);
		qtkit_keep_window(&window, [&](const QString &name) { return kept.value(name); },
		                  [&](const QString &name, const QByteArray &bytes) {
			++saves;
			kept.insert(name, bytes);
		});
		window.show();
		QTest::qWait(wait);
		large = window.isMaximized();
		left = window.size();
		split = splitter->sizes();
		change(&window, splitter);
		window.close();
	};
	open([](QWidget *, QSplitter *) {});
	check(saves == 0, "a window that was only looked at keeps nothing");
	open([&](QWidget *window, QSplitter *splitter) {
		window->resize(520, 340);
		QTest::qWait(10);
		class open_splitter : public QSplitter {
		public:
			using QSplitter::moveSplitter;
		};
		(splitter->*(&open_splitter::moveSplitter))(100, 1);
	});
	check(saves == 2 && kept.size() == 2, "one made larger is kept as it closes, and its splitter");
	open([](QWidget *, QSplitter *) {});
	check(left == QSize(520, 340) && qAbs(split.value(0) - 100) < 10 && saves == 2, "and opens as it was left");
	int handle = 0;
	open([&](QWidget *, QSplitter *splitter) {
		class broad : public QProxyStyle {
			int pixelMetric(PixelMetric metric, const QStyleOption *option, const QWidget *widget) const override
			{
				return metric == PM_SplitterWidth ? 31 : QProxyStyle::pixelMetric(metric, option, widget);
			}
		} style;
		splitter->setStyle(&style);
		handle = splitter->handleWidth();
		splitter->setStyle(nullptr);
	});
	check(handle == 31, "its splitter as broad as the style has it now");
	panes = 3;
	open([](QWidget *, QSplitter *) {});
	check(split.size() == 3 && split.at(2) > 20, "a pane that is new since then is there to see");
	open([](QWidget *window, QSplitter *) { window->showMaximized(); }, 0);
	open([](QWidget *, QSplitter *) {});
	check(large, "one maximized as soon as it was there is so the next time");
}

void test_make_way()
{
	const QSize screen = QGuiApplication::primaryScreen()->availableGeometry().size();
	QWidget window;
	QVBoxLayout column(&window);
	column.setContentsMargins(0, 0, 0, 0);
	QLabel heading(QStringLiteral("a heading"));
	QPushButton footer(QStringLiteral("Save"));
	QWidget bar; // before what is in it, which it would free
	QLineEdit find, name;
	QVBoxLayout in_bar(&bar);
	in_bar.addWidget(&find);
	for (QWidget *each : QWidgetList{ &heading, &bar, &name, &footer })
		column.addWidget(each);
	for (QWidget *each : QWidgetList{ &heading, &bar })
		qtkit_make_way(each);
	const auto keyboard = [&](bool up) {
		window.resize(400, up ? screen.height() / 2 : screen.height());
		QTest::qWait(10);
	};
	keyboard(false);
	window.show();
	window.activateWindow();
	name.setFocus();
	QTest::qWait(20);
	keyboard(true);
	check(heading.isVisible(), "a low window of a desktop keeps what is round a form");
	qtkit_set_in_window(true);
	keyboard(false);
	check(heading.isVisible() && bar.isVisible(), "and so does a phone's with no keyboard");
	keyboard(true);
	check(!heading.isVisible() && !bar.isVisible() && footer.isVisible() && window.focusWidget() == &name,
	      "with it up what can be done without makes way");
	keyboard(false);
	check(heading.isVisible() && bar.isVisible(), "and is back as it goes");
	find.setFocus();
	keyboard(true);
	check(!heading.isVisible() && bar.isVisible(), "but not what is written in");
	keyboard(false);
	footer.setFocus();
	keyboard(true);
	check(heading.isVisible(), "nor in half a screen where nothing is");
	name.setFocus();
	QTest::qWait(10);
	check(!heading.isVisible(), "before a field is gone to");
	keyboard(false);
	// As since Qt 6.9: the window as high, and the keyboard's part kept clear of.
	window.setContentsMargins(0, 0, 0, screen.height() / 2);
	QTest::qWait(10);
	check(!heading.isVisible() && window.height() == screen.height(), "with the keyboard's room as a margin of the window too");
	window.setContentsMargins(0, 0, 0, 0);
	QTest::qWait(10);
	check(heading.isVisible(), "and back");
	// Android's half of a screen, with no keyboard.
	window.resize(380, screen.height() / 2);
	QTest::qWait(10);
	check(heading.isVisible(), "a window that is as low with no keyboard keeps it");
	window.resize(380, screen.height() / 4);
	QTest::qWait(10);
	check(!heading.isVisible(), "and not with one");
	keyboard(false);
	qtkit_set_in_window(false);
}

void test_dialogs()
{
	const QSize screen = QGuiApplication::primaryScreen()->availableGeometry().size();
	const auto fills = [](const QSize &page, const char *property = nullptr) {
		QDialog dialog;
		if (property)
			dialog.setProperty(property, true);
		QVBoxLayout column(&dialog);
		QWidget form;
		form.setMinimumSize(page);
		column.addWidget(&form);
		dialog.show();
		QTest::qWait(10);
		return dialog.isMaximized();
	};
	const QSize wide(screen.width() * 3 / 4, 100), high(100, screen.height() * 3 / 4), small(200, 100);
	check(!fills(wide) && !fills(high), "Qt leaves a dialog its own size");
	qtkit_fill_screen_by_dialogs(*qApp);
	check(!fills(wide) && !fills(high), "and so do we with windows to put them in");
	qtkit_set_in_window(true);
	check(fills(wide) && fills(high), "on a phone one that asks for most of the screen gets it all");
	{
		QDialog given;
		given.setWindowTitle(QStringLiteral("a title"));
		QVBoxLayout column(&given);
		QLabel first(QStringLiteral("first"));
		first.setMinimumSize(wide);
		column.addWidget(&first);
		given.show();
		QTest::qWait(20);
		const auto heading = [&] { return given.findChild<QWidget *>(QStringLiteral("qtkit_heading")); };
		const bool had = heading();
		QMenuBar *bar = new QMenuBar;
		bar->addMenu(QStringLiteral("File"));
		column.setMenuBar(bar);
		QTest::qWait(20);
		check(had && !heading(), "and its heading is not over a menu bar it is given later");

		QWidget window;
		window.resize(400, 600);
		QDialog *page = new QDialog(&window, Qt::Widget);
		page->setWindowTitle(QStringLiteral("a page"));
		QVBoxLayout *inside = new QVBoxLayout(page);
		QLabel *words = new QLabel(QStringLiteral("words"));
		inside->addWidget(words);
		page->resize(window.size());
		QWidget *over = qtkit_give_heading(page);
		window.show();
		page->show();
		QTest::qWait(20);
		QToolButton *arrow = over ? over->findChild<QToolButton *>(QStringLiteral("qtkit_heading_back")) : nullptr;
		check(arrow && over->isVisible() && over->height() <= words->mapTo(page, QPoint()).y() && !qtkit_give_heading(page),
		      "a dialog that is a page can be given one");
		if (arrow)
			arrow->click();
		check(arrow && !page->isVisible(), "which closes it");
	}
	{
		QDialog titled;
		titled.setWindowTitle(QStringLiteral("network: <b>home</b>"));
		QFormLayout form(&titled);
		QLineEdit first;
		first.setMinimumSize(wide);
		form.addRow(QStringLiteral("Name"), &first);
		titled.show();
		QTest::qWait(20);
		QToolButton *back = titled.findChild<QToolButton *>(QStringLiteral("qtkit_heading_back"));
		const QLabel *title = titled.findChild<QLabel *>(QStringLiteral("qtkit_heading_title"));
		check(back && title && title->isVisible() && title->text() == titled.windowTitle() &&
		          title->mapTo(&titled, QPoint(0, title->height())).y() <= first.mapTo(&titled, QPoint()).y() &&
		          titled.focusWidget() != back,
		      "with its title over it, as nothing draws one there, and the focus in its form");
		titled.setWindowTitle(QStringLiteral("another"));
		check(title && title->text() == QLatin1String("another"), "which follows it");
		titled.hide();
		titled.show();
		check(titled.findChildren<QToolButton *>(QStringLiteral("qtkit_heading_back")).size() == 1, "once");
		int left = 0;
		QObject::connect(&titled, &QDialog::rejected, [&] { ++left; });
		if (back)
			back->click();
		check(left == 1 && !titled.isVisible(), "and the arrow closes it");
	}
	{
		QDialog desktop;
		desktop.setMinimumSize(screen.width() + 200, 100);
		QVBoxLayout column(&desktop);
		QLabel words(QStringLiteral("words"));
		column.addWidget(&words);
		desktop.show();
		QTest::qWait(10);
		check(desktop.isMaximized() && desktop.width() <= screen.width(), "one made for a desktop is no wider than the phone");
	}
	check(!fills(small) && !fills(wide, "qtkit_own_size"), "but not a small one, nor one that keeps its size");
	QMessageBox box(QMessageBox::Question, QString(), QStringLiteral("Forget the network \"%1\" and what was typed to join it?")
	                .arg(QString(screen.width() / 10, QLatin1Char('n'))), QMessageBox::Yes | QMessageBox::No);
	box.show();
	QTest::qWait(10);
	check(!box.isMaximized(), "nor a message box, which sees to that itself");
	box.close();
	qtkit_set_in_window(false);
}

}

void test_fit()
{
	test_opening();
	test_kept_window();
	test_make_way();
	test_dialogs();
	test_fold();
	test_crowding();
	test_stack();
	test_stack_at_its_least();
	test_stack_in_a_layout();
	test_tabs();
	test_form_area();
	test_placing();
	test_elided();
	test_form();
	test_fonts();
}

void test_full_screen()
{
	const QList<QScreen *> screens = QGuiApplication::screens();
	check(screens.size() == 2, "there are two screens");
	if (screens.size() != 2)
		return;
	QScreen *home = screens[0], *other = screens[1];
	const QRect place(60, 80, 420, 300);
	QWidget window;
	window.setGeometry(place);
	window.show();
	QTest::qWait(50);
	check(qtkit_other_screen(&window) == other && !qtkit_fills_screen(&window), "the other screen is known");
	qtkit_fill_screen(&window, other);
	QTest::qWait(50);
	check(window.isFullScreen() && window.screen() == other && window.geometry() == other->geometry() &&
	      qtkit_fills_screen(&window), "a window fills the screen it is sent to");
	window.showNormal();
	QTest::qWait(200);
	check(!window.isFullScreen() && window.screen() == home && window.geometry() == place && !qtkit_fills_screen(&window),
	      "and is back where it was, as large as it was");
	window.showMaximized();
	QTest::qWait(50);
	qtkit_fill_screen(&window, other);
	QTest::qWait(50);
	qtkit_fill_screen(&window, home);
	QTest::qWait(50);
	check(window.isFullScreen() && window.screen() == home, "from the one to the other");
	window.showNormal();
	QTest::qWait(600);
	check(window.isMaximized() && window.screen() == home, "one that was maximized is so again");
	qtkit_fill_screen(&window);
	QTest::qWait(50);
	window.showNormal();
	QTest::qWait(600);
	check(window.isMaximized(), "also from its own screen");

	// What is shown on the projector is not how the program opens next.
	QHash<QString, QByteArray> kept;
	QWidget film;
	film.setGeometry(place);
	qtkit_keep_window(&film, [&](const QString &name) { return kept.value(name); },
	                  [&](const QString &name, const QByteArray &value) { kept[name] = value; });
	film.show();
	QTest::qWait(600);
	film.resize(400, 280);
	QTest::qWait(600);
	const QByteArray before = kept.value(QStringLiteral("window"));
	qtkit_fill_screen(&film, other);
	QTest::qWait(700);
	film.close();
	check(!before.isEmpty() && kept.value(QStringLiteral("window")) == before, "a film on another screen is not kept as the window's place");
}
