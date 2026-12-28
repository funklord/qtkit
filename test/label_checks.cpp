#include "label_checks.h"

#include "check.h"
#include "qtkit/qtkit_wrapping_check.h"
#include "qtkit/qtkit_wrapping_label.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QStyleOptionButton>
#include <QTest>
#include <QTextEdit>
#include <QVBoxLayout>

#include <cstdio>

namespace {

const QString sentence = QStringLiteral(
    "What would happen if you pressed OK: the array is read by the tool the "
    "maker ships, where it is installed, and by the kernel's own report where "
    "it is not, which says less about a disk that is failing.");
const QString key = QStringLiteral(
    "ssh-ed25519/AAAAC3NzaC1lZDI1NTE5AAAAIGf2f3J8pTn0dXKqvVJ4xZy1mQe7uW5bR9sLhC6aPoUi");

// How many pixels a label is short of, in a window as narrow as `width` and
// as low as its layout lets it be.
int short_of(QLabel *label, int width)
{
	QWidget window;
	QVBoxLayout column(&window);
	column.addWidget(new QPushButton(QStringLiteral("above")));
	column.addWidget(label);
	column.addWidget(new QPushButton(QStringLiteral("below")));
	window.show();
	// More than once, as a person dragging the edge does: the least height
	// is known only after the width is.
	for (int turn = 0; turn < 3; ++turn) {
		window.resize(width, 1);
		QApplication::processEvents();
	}
	return label->heightForWidth(label->width()) - label->height();
}

// The last row of a label with anything drawn in it.
int last_ink(QLabel &label)
{
	QImage image(label.size(), QImage::Format_RGB32);
	image.fill(Qt::white);
	label.render(&image);
	const QRgb ground = image.pixel(0, 0);
	for (int y = image.height() - 1; y >= 0; --y)
		for (int x = 0; x < image.width(); ++x)
			if (image.pixel(x, y) != ground)
				return y;
	return -1;
}

void test_height()
{
	QLabel *plain = new QLabel(sentence);
	plain->setWordWrap(true);
	check(plain->sizePolicy().hasHeightForWidth(),
	      "QLabel says its height depends on its width by itself, and that is not enough");
	const int lost = short_of(plain, 220);
	std::printf("note: in a 220 pixel window QLabel is %d pixels short of its text\n", lost);
	check(lost > 0, "QLabel's own height is short, or there is nothing to mend");
	check(short_of(new qtkit_wrapping_label(sentence), 220) <= 0, "the label has its text's height");
	check(short_of(new qtkit_wrapping_label(key), 220) <= 0, "and where it breaks a word");

	qtkit_wrapping_label fresh(sentence);
	QLabel own(sentence);
	own.setWordWrap(true);
	check(fresh.sizeHint() == own.sizeHint() && fresh.minimumSizeHint() == own.minimumSizeHint(),
	      "before it is laid out it answers as QLabel, or a dialog opens taller than the screen");
}

// QLabel notes that its height goes by its width only as its text changes, and
// a size policy set after that forgets it.
void test_policy_after_text()
{
	QWidget window;
	QVBoxLayout column(&window);
	qtkit_wrapping_label *line = new qtkit_wrapping_label(QStringLiteral("some words of a status line ").repeated(6));
	line->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Minimum);
	column.addWidget(line);
	column.addWidget(new QTextEdit, 1);
	check(column.hasHeightForWidth(), "a layout is told a wrapping label goes by its width, whatever its policy");
	window.resize(200, 400);
	window.show();
	QApplication::processEvents();
	check(line->height() >= line->heightForWidth(line->width()) &&
	          line->heightForWidth(line->width()) > 2 * line->fontMetrics().height(),
	      "and it has the height of all its lines");
}

void test_long_word()
{
	QLabel own(key);
	own.setWordWrap(true);
	qtkit_wrapping_label label(key);
	check(own.minimumSizeHint().width() > 400 && label.minimumSizeHint().width() < 250,
	      "a key is not the window's least width");
	label.resize(200, label.heightForWidth(200));
	const int line = label.fontMetrics().height();
	check(label.height() >= 2 * line && last_ink(label) > label.height() - line,
	      "it is drawn to the last line it asked for");

	label.setText(sentence);
	own.setText(sentence);
	check(label.heightForWidth(200) == own.heightForWidth(200) &&
	          label.minimumSizeHint().width() == own.minimumSizeHint().width(),
	      "words that fit are QLabel's to lay out");
	label.setText(QStringLiteral("<b>") + key + QStringLiteral("</b>"));
	own.setText(label.text());
	check(label.heightForWidth(200) == own.heightForWidth(200), "and so is rich text");

	// What it keeps of one layout is not said of another.
	bool same = true;
	const auto as_new = [&](int width) {
		qtkit_wrapping_label fresh(label.text());
		fresh.setFont(label.font());
		same = same && fresh.heightForWidth(width) == label.heightForWidth(width) &&
		       fresh.minimumSizeHint().width() == label.minimumSizeHint().width();
	};
	for (const QString &text : { key, sentence, key + key, sentence + key }) {
		label.setText(text);
		for (const int width : { 200, 90, 300, 40, 120, 200 })
			as_new(width);
		QFont larger = label.font();
		larger.setPointSizeF(larger.pointSizeF() + 5);
		label.setFont(larger);
		as_new(200);
	}
	check(same, "asked again, of another width, text or font, it answers as a new one does");
	label.setFont(QFont());

	label.setText(key);
	label.offer_copy();
	label.offer_copy();
	check(label.actions().size() == 1, "one Copy, asked for twice");
	label.actions().constFirst()->trigger();
	check(QApplication::clipboard()->text() == key, "copied whole, nothing put in to break at");
}

template <class own_button, class button> void test_check(const char *of)
{
	std::printf("note: %s\n", of);
	const QString words = QStringLiteral("Arm a &confirm window; the change is undone unless confirmed");
	own_button own(words);
	button one(words);
	check(one.sizeHint() == own.sizeHint(), "with room it is one line, as Qt has it");
	check(own.minimumSizeHint().width() == own.sizeHint().width() && one.minimumSizeHint().width() < 200,
	      "Qt's is as wide as its sentence, and this is not");
	QWidget window;
	QVBoxLayout column(&window);
	button *narrow = new button(words);
	column.addWidget(narrow);
	column.addWidget(new QPushButton(QStringLiteral("below")));
	window.show();
	for (int turn = 0; turn < 3; ++turn) {
		window.resize(200, 1);
		QApplication::processEvents();
	}
	const int line = narrow->fontMetrics().height();
	check(window.width() == 200 && narrow->height() >= 3 * line && narrow->height() >= narrow->heightForWidth(narrow->width()),
	      "in a narrow window it has the lines it takes, at the window's least height too");
	check(narrow->text() == words, "its text as it was given");
	QImage drawn(narrow->size(), QImage::Format_RGB32);
	narrow->render(&drawn);
	const bool ground = drawn.pixelColor(drawn.width() - 1, 0).lightness() < 128;
	const auto ink = [&](int from, int to) {
		for (int y = from; y < to; ++y)
			for (int x = 40; x < drawn.width(); ++x)
				if ((drawn.pixelColor(x, y).lightness() < 128) != ground)
					return true;
		return false;
	};
	check(ink(0, line) && ink(drawn.height() - line, drawn.height()), "drawn from the first line to the last");
	QTest::mouseClick(narrow, Qt::LeftButton, Qt::NoModifier, QPoint(60, narrow->height() - line / 2));
	check(narrow->isChecked(), "and pressed by its last line");
	window.resize(900, 200);
	QApplication::processEvents();
	check(narrow->heightForWidth(narrow->width()) == own.sizeHint().height(), "one line again with room");
}

void test_silent()
{
	QWidget window;
	QVBoxLayout column(&window);
	column.setSpacing(0);
	qtkit_wrapping_label answer;
	QPushButton below;
	column.addWidget(&answer);
	column.addWidget(&below);
	window.resize(300, window.sizeHint().height());
	window.show();
	QApplication::processEvents();
	check(answer.height() == 0, "with nothing to say it is no gap in the page");
	answer.setText(sentence);
	for (int turn = 0; turn < 3; ++turn)
		QApplication::processEvents();
	check(answer.height() >= answer.heightForWidth(answer.width()) && answer.height() > 0,
	      "and has its room when it speaks");
}

void test_notes()
{
	QWidget window;
	QFormLayout *form = new QFormLayout(&window);
	QSpinBox *minutes = new QSpinBox;
	QComboBox *look = new QComboBox;
	QLineEdit *name = new QLineEdit;
	QLabel *about_minutes = qtkit_note(sentence);
	QLabel *about_look = qtkit_note(sentence);
	form->addRow(qtkit_note(QStringLiteral("about the page")));
	form->addRow(QStringLiteral("&Minutes"), minutes);
	form->addRow(about_minutes);
	form->addRow(QStringLiteral("Look"), look);
	form->addRow(QString(), name);
	form->addRow(about_look);
	qtkit_attach_notes(form);
	check(form->rowCount() == 4, "each note is in its control's row, the page's own apart");
	window.show();
	window.resize(400, 600);
	QApplication::processEvents();
	const auto bottom = [&](QWidget *w) { return w->mapTo(&window, QPoint(0, w->height())).y(); };
	const auto top = [&](QWidget *w) { return w->mapTo(&window, QPoint(0, 0)).y(); };
	const int near = top(about_minutes) - bottom(minutes), far = top(look) - bottom(about_minutes);
	check(near >= 0 && near < far, "the note is nearer its own control than the next");
	check(about_minutes->height() >= about_minutes->heightForWidth(about_minutes->width()),
	      "and has its height in the pair");
	check(minutes->accessibleName() == QLatin1String("Minutes"), "the control keeps its name");

	about_minutes->hide();
	minutes->hide();
	QApplication::processEvents();
	check(minutes->parentWidget()->isHidden(), "a pair of two hidden is hidden");
	minutes->show();
	QApplication::processEvents();
	check(!minutes->parentWidget()->isHidden(), "and shown again with either");

	QWidget page;
	QVBoxLayout *column = new QVBoxLayout(&page);
	QPushButton *first = new QPushButton(QStringLiteral("first"));
	column->addWidget(first);
	column->addWidget(qtkit_note(sentence));
	column->addWidget(new QPushButton(QStringLiteral("second")));
	qtkit_attach_notes(column);
	check(column->count() == 2 && first->parentWidget() != &page, "a column's the same way");

	QWidget rows;
	rows.resize(400, 500);
	QVBoxLayout *down = new QVBoxLayout(&rows);
	QHBoxLayout *row = new QHBoxLayout;
	QLineEdit *path = new QLineEdit;
	QPushButton *browse = new QPushButton(QStringLiteral("Browse"));
	row->addWidget(path);
	row->addWidget(browse);
	down->addLayout(row);
	QLabel *about_path = qtkit_note(sentence);
	down->addWidget(about_path);
	QPlainTextEdit *words = new QPlainTextEdit;
	down->addWidget(words, 1);
	down->addWidget(qtkit_note(sentence));
	QPushButton *right = new QPushButton(QStringLiteral("right"));
	down->addWidget(right, 0, Qt::AlignRight);
	down->addWidget(qtkit_note(sentence));
	qtkit_attach_notes(down);
	rows.show();
	QTest::qWait(20);
	check(words->height() > 200, "a text that had the room has it with a note");
	check(right->mapTo(&rows, QPoint(right->width(), 0)).x() > 350, "and a button at the right stays there");
	about_path->hide();
	QTest::qWait(20);
	check(path->isVisible() && browse->isVisible(), "a note hidden leaves its field and button");
	path->hide();
	browse->hide();
	QTest::qWait(20);
	check(path->parentWidget()->isHidden(), "until they are hidden too");
}

// Where what is drawn begins and ends, across.
QPair<int, int> inked(const QImage &drawn)
{
	const QRgb ground = drawn.pixel(0, 0);
	int first = drawn.width(), last = -1;
	for (int y = 0; y < drawn.height(); ++y)
		for (int x = 0; x < drawn.width(); ++x)
			if (drawn.pixel(x, y) != ground) {
				first = qMin(first, x);
				last = qMax(last, x);
			}
	return { first, last };
}

// A word broken is laid out by us, and any other by QLabel: on the same side.
void test_side()
{
	const QString shalom = QString::fromUtf8("\u05e9\u05dc\u05d5\u05dd \u05e2\u05d5\u05dc\u05dd");
	for (const Qt::LayoutDirection window : { Qt::LeftToRight, Qt::RightToLeft }) {
		qtkit_wrapping_label hebrew, english;
		for (qtkit_wrapping_label *each : { &hebrew, &english }) {
			each->setLayoutDirection(window);
			each->setAlignment(Qt::AlignTop | Qt::AlignLeft);
		}
		// Broken with what is short on a line of its own, first.
		hebrew.setText(shalom + QLatin1Char('\n') + shalom + QString(60, QChar(0x05d0)));
		english.setText(QStringLiteral("path\n/") + QString(60, QLatin1Char('k')));
		const auto top_line = [](QWidget *of) {
			of->resize(200, of->heightForWidth(200));
			return inked(of->grab(QRect(0, 0, 200, of->fontMetrics().height() - 2)).toImage());
		};
		const auto [hebrew_from, hebrew_to] = top_line(&hebrew);
		const auto [english_from, english_to] = top_line(&english);
		check(hebrew_from > 60 && hebrew_to > 180, "Hebrew with a word to break stands at the right");
		check(english_from < 20 && english_to < 140, "and English at the left, in either window");
	}
	qtkit_wrapping_label framed(QStringLiteral("key ") + QString(80, QLatin1Char('k')));
	QLabel as_qt(QStringLiteral("key k"));
	for (QLabel *each : QList<QLabel *>{ &framed, &as_qt }) {
		each->setFrameShape(QFrame::Box);
		each->setAlignment(Qt::AlignTop | Qt::AlignLeft);
		each->resize(200, 100);
	}
	const auto first_row = [](QLabel *of) {
		const QImage drawn = of->grab().toImage();
		for (int y = 4; y < drawn.height() - 4; ++y)
			for (int x = 4; x < 20; ++x)
				if (drawn.pixel(x, y) != drawn.pixel(100, 90))
					return y;
		return -1;
	};
	check(first_row(&framed) == first_row(&as_qt) && first_row(&framed) > 0, "in a frame it is as far down as Qt's");
}

// Broken by adding up its parts, which is not quite how wide a line is.
void test_check_lines()
{
	const QString long_one = QStringLiteral("Arm a confirm && window; the change is &undone unless it is confirmed, AVAVA To. "
	                                        "within the time that is given to it, whatever that may be");
	int over = 0, loose = 0;
	for (int width = 120; width < 420; width += 7) {
		qtkit_wrapping_check box(long_one);
		box.resize(width, box.heightForWidth(width));
		box.show();
		struct open_box : qtkit_wrapping_check {
			using qtkit_wrapping_check::initStyleOption;
		};
		QStyleOptionButton option;
		(box.*(&open_box::initStyleOption))(&option);
		const int room = box.style()->subElementRect(QStyle::SE_CheckBoxContents, &option, &box).width();
		const QStringList lines = option.text.split(QLatin1Char('\n'));
		const auto wide = [&](const QString &text) { return option.fontMetrics.size(Qt::TextShowMnemonic, text).width(); };
		for (int at = 0; at < lines.size(); ++at) {
			over += wide(lines.at(at)) > room;
			if (at + 1 < lines.size())
				loose += wide(lines.at(at) + QLatin1Char(' ') + lines.at(at + 1).section(QLatin1Char(' '), 0, 0)) < room - 8;
		}
	}
	check(over == 0, "no line of a check box is wider than its room");
	check(loose == 0, "nor broken where the next word had room");
	qtkit_wrapping_check box(QStringLiteral("a short one"));
	const int short_one = box.heightForWidth(150);
	box.setText(long_one);
	check(box.heightForWidth(150) > 3 * short_one, "one told something else is as high as that is");
	const int before = box.heightForWidth(150);
	QFont larger = box.font();
	larger.setPointSizeF(larger.pointSizeF() * 2);
	box.setFont(larger);
	check(box.heightForWidth(150) > 3 * before / 2, "and in a larger font higher");
}

}

void test_labels()
{
	test_check<QCheckBox, qtkit_wrapping_check>("a check box");
	test_check<QRadioButton, qtkit_wrapping_radio>("a radio button");
	test_height();
	test_policy_after_text();
	test_long_word();
	test_silent();
	test_notes();
	test_side();
	test_check_lines();
}
