#include "field_checks.h"

#include "check.h"
#include "qtkit/qtkit_field.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QCompleter>
#include <QImage>
#include <QInputMethodQueryEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMimeData>
#include <QPushButton>
#include <QTest>
#include <QVBoxLayout>

#ifdef HAVE_QT_PRIVATE
#include <QtGui/private/qinputmethod_p.h>
#include <qpa/qplatforminputcontext.h>
#endif

#include <cstdio>

namespace {

void key(QWidget *to, int code, const QString &text = QString(), Qt::KeyboardModifiers with = Qt::NoModifier)
{
	QKeyEvent press(QEvent::KeyPress, code, with, text);
	QApplication::sendEvent(to, &press);
	QKeyEvent release(QEvent::KeyRelease, code, with, text);
	QApplication::sendEvent(to, &release);
}

void type(QWidget *to, const QString &text)
{
	for (const QChar c : text)
		key(to, c.toUpper().unicode(), c);
}

void test_choice()
{
	const QStringList names{ QStringLiteral("eth0"), QStringLiteral("wlan0") };
	QComboBox own;
	own.setEditable(true);
	own.addItems(names);
	own.setEditText(QString());
	own.show();
	own.activateWindow();
	own.lineEdit()->setFocus();
	QApplication::processEvents();
	type(own.lineEdit(), QStringLiteral("eth"));
	std::printf("note: \"eth\" typed in Qt's own is \"%s\"\n", qPrintable(own.currentText()));
	check(own.currentText() == QLatin1String("eth0"), "Qt's own writes the rest of a name by itself");

	qtkit_choice_edit choice(names);
	choice.show();
	choice.activateWindow();
	choice.lineEdit()->setFocus();
	QApplication::processEvents();
	check(choice.text().isEmpty() && choice.count() == 3, "nothing chosen at first, a blank among them");
	type(choice.lineEdit(), QStringLiteral("eth"));
	check(choice.text() == QLatin1String("eth"), "what is typed is the value");
	choice.completer()->popup()->hide();
	key(choice.lineEdit(), Qt::Key_Return);
	check(choice.count() == 3, "and is not added to the list");
	choice.setCurrentIndex(2);
	check(choice.text() == QLatin1String("wlan0"), "a name chosen is the value");
	choice.setText(QStringLiteral("eth*"));
	choice.set_choices({ QStringLiteral("eth1") });
	check(choice.text() == QLatin1String("eth*") && choice.count() == 2,
	      "new names leave what is typed");
}

void test_line()
{
	QWidget window;
	QVBoxLayout column(&window);
	qtkit_line_box *box = new qtkit_line_box;
	column.addWidget(box);
	column.addStretch();
	window.resize(300, 500);
	window.show();
	box->setFocus();
	QApplication::processEvents();
	int sent = 0, edited = 0;
	QObject::connect(box, &qtkit_line_box::sent, [&] { ++sent; });
	QObject::connect(box, &qtkit_line_box::edited, [&] { ++edited; });

	const int one = box->height();
	const int line = box->fontMetrics().lineSpacing();
	QLineEdit plain;
	check(one < plain.sizeHint().height() + line, "one line is a line's height");
	type(box, QStringLiteral("ab"));
	check(edited == 2 && box->text() == QLatin1String("ab"), "each key is a person's change");
	key(box, Qt::Key_Return, QStringLiteral("\r"));
	check(sent == 1 && box->text() == QLatin1String("ab"), "Return sends, and writes nothing");
	key(box, Qt::Key_Return, QStringLiteral("\r"), Qt::ShiftModifier);
	QApplication::processEvents();
	check(sent == 1 && box->height() == one + line, "Shift+Return is a new line, and the box grows");
	edited = 0;
	box->setText(QStringLiteral("a long line of words ").repeated(40));
	QApplication::processEvents();
	check(edited == 0, "what is set is not a person's");
	check(box->height() == one + 4 * line && box->verticalScrollBarPolicy() == Qt::ScrollBarAsNeeded,
	      "wrapped words count, to five lines and scrolling past them");
	box->setText(QString());
	QApplication::processEvents();
	check(box->height() == one, "and back to one");

	box->setMaxLength(5);
	box->setText(QStringLiteral("12345"));
	QTextCursor cursor = box->textCursor();
	cursor.setPosition(2);
	box->setTextCursor(cursor);
	type(box, QStringLiteral("x"));
	check(box->text() == QLatin1String("12345") && box->textCursor().position() == 2,
	      "past the most a key is not taken, and what was there stays");

	struct open_box : qtkit_line_box {
		using qtkit_line_box::canInsertFromMimeData;
		using qtkit_line_box::insertFromMimeData;
	} takes;
	QMimeData picture;
	picture.setImageData(QImage(2, 2, QImage::Format_RGB32));
	check(!takes.canInsertFromMimeData(&picture), "a picture is refused where nobody wants it");
	int pictures = 0;
	takes.on_other([&](const QMimeData *what) { return what->hasImage() && ++pictures; });
	takes.insertFromMimeData(&picture);
	check(takes.canInsertFromMimeData(&picture) && pictures == 1 && takes.text().isEmpty(),
	      "and handed on where somebody does");
}

void test_words()
{
	qtkit_word_checks days({ QStringLiteral("mon"), QStringLiteral("tue"), QStringLiteral("wed") });
	int edited = 0;
	QObject::connect(&days, &qtkit_word_checks::edited, [&] { ++edited; });
	const QStringList written{ QStringLiteral("wed"), QStringLiteral("sol"), QStringLiteral("mon") };
	days.set_chosen(written);
	check(days.chosen() == written && edited == 0, "words come back as they were set, the unknown one too");
	days.box(QStringLiteral("tue"))->click();
	days.box(QStringLiteral("wed"))->click();
	check(days.chosen() == QStringList({ QStringLiteral("sol"), QStringLiteral("mon"), QStringLiteral("tue") }) &&
	          edited == 2,
	      "one cleared is gone, and one ticked comes after");
	days.set_chosen({});
	check(days.chosen().isEmpty() && !days.box(QStringLiteral("sol")), "and none is none");
}

void test_enter_key()
{
	QWidget window;
	QVBoxLayout column(&window);
	QLineEdit line(QStringLiteral("words"));
	QPushButton send(QStringLiteral("Send"));
	column.addWidget(&line);
	column.addWidget(&send);
	window.show();
	const auto asked = [&](Qt::InputMethodQuery what) {
		QInputMethodQueryEvent query(Qt::ImEnterKeyType | Qt::ImSurroundingText);
		QApplication::sendEvent(&line, &query);
		return query.value(what);
	};
	const int own = asked(Qt::ImEnterKeyType).toInt();
	qtkit_enter_key(&line, Qt::EnterKeySend);
	check(own != Qt::EnterKeySend && asked(Qt::ImEnterKeyType).toInt() == Qt::EnterKeySend,
	      "a phone's Enter says what the field is for");
	check(asked(Qt::ImSurroundingText).toString() == QLatin1String("words"), "and the field answers the rest itself");
}

#ifdef HAVE_QT_PRIVATE
// A phone's keyboard, as far as a word it still holds.
class held_word : public QPlatformInputContext {
public:
	QString word;
	QWidget *field = nullptr;
	bool isValid() const override { return true; }
	void hold(const QString &text)
	{
		word = text;
		QInputMethodEvent composing(word, {});
		QApplication::sendEvent(field, &composing);
	}
	void commit() override
	{
		QInputMethodEvent done;
		done.setCommitString(std::exchange(word, QString()));
		if (!done.commitString().isEmpty())
			QApplication::sendEvent(field, &done);
	}
};

// Before the call and after it: what a button's slot reads of the field.
void test_word_held()
{
	held_word keyboard;
	QInputMethodPrivate::get(QGuiApplication::inputMethod())->testContext = &keyboard;
	QWidget window;
	QVBoxLayout column(&window);
	QLineEdit line;
	QPushButton send(QStringLiteral("Send"));
	send.setFocusPolicy(Qt::NoFocus);
	column.addWidget(&line);
	column.addWidget(&send);
	window.show();
	keyboard.field = &line;
	QString read;
	QObject::connect(&send, &QPushButton::clicked, [&] { read = line.text(); });
	line.setText(QStringLiteral("Hello from "));
	keyboard.hold(QStringLiteral("ana"));
	QTest::mouseClick(&send, Qt::LeftButton);
	check(read == QLatin1String("Hello from "), "Qt has a button read a field without the word still being written");
	qtkit_commit_by_buttons(*qApp);
	QTest::mouseClick(&send, Qt::LeftButton);
	check(read == QLatin1String("Hello from ana"), "with the call it is read whole");
	QInputMethodPrivate::get(QGuiApplication::inputMethod())->testContext = nullptr;
}
#else
void test_word_held() { std::printf("note: no private headers of Qt here; a word still being written is not checked\n"); }
#endif

}

void test_field()
{
	test_word_held();
	test_enter_key();
	test_words();
	test_choice();
	test_line();
}
