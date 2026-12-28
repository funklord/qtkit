#include "field_checks.h"

#include "check.h"
#include "qtkit/qtkit_field.h"
#include "qtkit/qtkit_finger.h"
#include "qtkit/qtkit_secret.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_style.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QCheckBox>
#include <QClipboard>
#include <QComboBox>
#include <QCompleter>
#include <QImage>
#include <QInputMethodEvent>
#include <QInputMethodQueryEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QListWidget>
#include <QMimeData>
#include <QPaintEvent>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStyleHints>
#include <QTableWidget>
#include <QTest>
#include <QTextCursor>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#ifdef HAVE_QT_PRIVATE
#include <QtGui/private/qinputmethod_p.h>
#include <qpa/qwindowsysteminterface.h>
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

	// Whole, as the cursor's blink is painted too.
	struct whole_paints : QObject {
		int seen = 0;
		bool eventFilter(QObject *on, QEvent *event) override
		{
			if (event->type() == QEvent::Paint &&
			    static_cast<QPaintEvent *>(event)->rect() == static_cast<QWidget *>(on)->rect())
				++seen;
			return false;
		}
	} painted;
	box->setPlaceholderText(QStringLiteral("Recording, 0:00"));
	QApplication::processEvents();
	box->viewport()->installEventFilter(&painted);
	box->setPlaceholderText(QStringLiteral("Recording, 0:01"));
	QApplication::processEvents();
	check(painted.seen == 1 && box->placeholderText().endsWith(QLatin1String("0:01")),
	      "a hint that changes is painted anew");

	box->setMaxLength(5);
	box->setText(QStringLiteral("12345"));
	QTextCursor cursor = box->textCursor();
	cursor.setPosition(2);
	box->setTextCursor(cursor);
	type(box, QStringLiteral("x"));
	check(box->text() == QLatin1String("12345") && box->textCursor().position() == 2,
	      "past the most a key is not taken, and what was there stays");
	{
		qtkit_line_box undone;
		undone.setMaxLength(5);
		type(&undone, QStringLiteral("abc"));
		undone.moveCursor(QTextCursor::Start);
		type(&undone, QStringLiteral("xyz"));
		check(undone.text() == QLatin1String("xyabc"), "or there is nothing to undo");
		undone.undo();
		check(undone.text() == QLatin1String("abc"), "a key too many leaves what went before to be undone");
		undone.moveCursor(QTextCursor::End);
		QInputMethodEvent words;
		words.setCommitString(QStringLiteral("defg"));
		QApplication::sendEvent(&undone, &words);
		check(undone.text() == QLatin1String("abcde"), "a keyboard's word is taken as far as it goes");
		undone.undo();
		check(undone.text() == QLatin1String("abc"), "and undone");
		QApplication::clipboard()->setText(QStringLiteral("1234"));
		undone.setTextCursor([&] { QTextCursor all(undone.document()); all.setPosition(1, QTextCursor::KeepAnchor); return all; }());
		undone.paste();
		check(undone.text() == QLatin1String("123bc"), "as is what is pasted, in place of what was chosen");
		undone.undo();
		check(undone.text() == QLatin1String("abc"), "and that too");
	}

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

QPointingDevice *touch_screen()
{
	static QPointingDevice *made = QTest::createTouchDevice();
	return made;
}

// Pressed by a finger beside a field: whether the field has the focus while it
// is down, and after. The slot may give it back.
struct focus_kept {
	int clicked = 0;
	bool down = false;
	bool after = false;
};

focus_kept tapped_beside_field(bool give_back, Qt::FocusPolicy policy = Qt::StrongFocus)
{
	focus_kept found;
	// In a page that scrolls, which takes the focus a button does not.
	QScrollArea window;
	QWidget *page = new QWidget;
	QVBoxLayout column(page);
	QLineEdit line;
	QPushButton send(QStringLiteral("Send"));
	send.setFocusPolicy(policy);
	window.setWidget(page);
	window.setWidgetResizable(true);
	column.addWidget(&line);
	column.addWidget(&send);
	QObject::connect(&send, &QPushButton::clicked, [&] {
		++found.clicked;
		if (give_back)
			line.setFocus();
	});
	window.show();
	window.activateWindow();
	line.setFocus();
	const QPoint at = send.rect().center();
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	QTest::touchEvent(&send, touch_screen()).press(1, at, &send);
	QTest::qWait(20);
	found.down = window.focusWidget() == &line;
	QTest::touchEvent(&send, touch_screen()).release(1, at, &send);
	QTest::qWait(20);
	found.after = window.focusWidget() == &line;
	check(send.focusPolicy() == policy && !send.focusProxy(), "the button is as it was");
	return found;
}

// A combo box in the same place: the focus while the finger is down, and
// whether it opens.
focus_kept tapped_combo()
{
	focus_kept found;
	QScrollArea window;
	QWidget *page = new QWidget;
	QVBoxLayout column(page);
	QLineEdit line;
	QComboBox combo;
	combo.addItems({ QStringLiteral("one"), QStringLiteral("two") });
	window.setWidget(page);
	window.setWidgetResizable(true);
	qtkit_scroll_by_finger(&window);
	column.addWidget(&line);
	column.addWidget(&combo);
	window.show();
	window.activateWindow();
	line.setFocus();
	const QPoint at = combo.rect().center();
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	QTest::touchEvent(&combo, touch_screen()).press(1, at, &combo);
	QTest::qWait(20);
	found.down = window.focusWidget() == &line;
	QTest::touchEvent(&combo, touch_screen()).release(1, at, &combo);
	QTest::qWait(50);
	found.clicked = combo.view()->isVisible();
	found.after = window.focusWidget() == &line;
	combo.hidePopup();
	return found;
}

// The last row of a list below a field it is searched by, in a window that grows
// as the field loses the focus: a phone's keyboard going.
focus_kept tapped_last_row()
{
	focus_kept found;
	QWidget window;
	QVBoxLayout column(&window);
	QLineEdit line;
	QListWidget list;
	for (int i = 0; i < 60; ++i)
		list.addItem(QStringLiteral("row %1").arg(i));
	column.addWidget(&line);
	column.addWidget(&list);
	window.resize(300, 300);
	window.show();
	window.activateWindow();
	line.setFocus();
	list.scrollToBottom();
	QObject::connect(&list, &QListWidget::itemClicked, [&](const QListWidgetItem *item) {
		found.clicked += item == list.item(59);
	});
	QObject::connect(qApp, &QApplication::focusChanged, &window, [&](QWidget *old, QWidget *) {
		if (old == &line)
			QTimer::singleShot(10, &window, [&] { window.resize(300, 500); });
	});
	QTest::qWait(QApplication::doubleClickInterval() + 100);
	QWidget *view = list.viewport();
	const Qt::FocusPolicy policy = view->focusPolicy();
	const Qt::FocusPolicy list_policy = list.focusPolicy();
	const QPoint at = list.visualItemRect(list.item(59)).center();
	QTest::touchEvent(view, touch_screen()).press(1, at, view);
	QTest::qWait(50);
	found.down = window.focusWidget() == &line;
	QTest::touchEvent(view, touch_screen()).release(1, at, view);
	QTest::qWait(50);
	found.after = window.focusWidget() == &line;
	check(view->focusPolicy() == policy && view->focusProxy() == &list && list.focusPolicy() == list_policy,
	      "the list is as it was");
	return found;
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
	int put_away = 0;
	void hideInputPanel() override { ++put_away; shown = put_away < stays_until; }
	bool shown = false;
	int stays_until = 0; // asked so often, it goes
	bool isInputPanelVisible() const override { return shown; }
	void commit() override
	{
		QInputMethodEvent done;
		done.setCommitString(std::exchange(word, QString()));
		if (!done.commitString().isEmpty())
			QApplication::sendEvent(field, &done);
	}
};

// How often the keyboard is asked to go later than Qt does by itself, the focus
// gone from a field to a list, or to another field. It goes at the third time of
// asking, or comes up again when it had gone, as for a page.
enum class keys_do { go, linger, come_again };
int put_away_later(bool to_a_field, bool pressed = true, keys_do then = keys_do::go)
{
	held_word keyboard;
	QInputMethodPrivate::get(QGuiApplication::inputMethod())->testContext = &keyboard;
	QWidget window;
	QVBoxLayout column(&window);
	QLineEdit line, other;
	QListWidget list;
	column.addWidget(&line);
	column.addWidget(&other);
	column.addWidget(&list);
	window.show();
	window.activateWindow();
	line.setFocus();
	QTest::qWait(20);
	if (pressed)
		QTest::keyClick(&line, Qt::Key_Shift);
	else
		QTest::qWait(1100);
	if (to_a_field)
		other.setFocus();
	else
		list.setFocus();
	const int at_once = keyboard.put_away;
	if (then == keys_do::linger) {
		keyboard.shown = true;
		keyboard.stays_until = at_once + 3;
	}
	QTest::qWait(then == keys_do::go ? 400 : 900);
	keyboard.shown = keyboard.shown || then == keys_do::come_again;
	if (then == keys_do::come_again)
		QTest::qWait(400);
	QInputMethodPrivate::get(QGuiApplication::inputMethod())->testContext = nullptr;
	return keyboard.put_away - at_once;
}

// What a button's slot reads of a field with a word still being written.
QString read_by_a_button()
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
	QInputMethodPrivate::get(QGuiApplication::inputMethod())->testContext = nullptr;
	return read;
}
#endif

// Before the call and after it.
// Where the cursor of a field is: filled by the program, given the focus, and
// typed in without it.
QList<int> cursors()
{
	QWidget window;
	QVBoxLayout column(&window);
	QLineEdit *other = new QLineEdit, *path = new QLineEdit;
	QSpinBox *number = new QSpinBox;
	column.addWidget(other);
	column.addWidget(path);
	column.addWidget(number);
	path->setText(QStringLiteral("before it is shown"));
	window.show();
	window.activateWindow();
	other->setFocus();
	QTest::qWait(20);
	QList<int> at{ path->cursorPosition() };
	path->setText(QStringLiteral("/a/long/way/down"));
	at << path->cursorPosition();
	path->setFocus(Qt::OtherFocusReason);
	at << path->cursorPosition();
	path->setText(QStringLiteral("with the focus"));
	at << path->cursorPosition();
	other->setFocus();
	path->clear();
	QTest::keyClicks(path, QStringLiteral("typed"));
	at << path->cursorPosition();
	path->setText(QStringLiteral("chosen"));
	path->setCursorPosition(3);
	path->setFocus(Qt::OtherFocusReason);
	at << path->cursorPosition();
	number->setFocus();
	number->clear();
	QTest::keyClicks(number, QStringLiteral("42"));
	at << number->value();
	return at;
}

void test_beginnings()
{
	check(cursors() == QList<int>({ 18, 16, 16, 14, 5, 3, 42 }), "Qt shows the end of what a field is filled with");
	qtkit_show_beginnings(*qApp);
	check(cursors() == QList<int>({ 0, 0, 16, 14, 5, 3, 42 }),
	      "now its beginning, and the cursor is at the end for whoever goes on writing");

	QLineEdit host;
	QComboBox user;
	user.setEditable(true);
	qtkit_plain_typing(&host);
	qtkit_plain_typing(&user);
	const Qt::InputMethodHints plain = Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText;
	check((host.inputMethodHints() & plain) == plain && (user.lineEdit()->inputMethodHints() & plain) == plain,
	      "a host is typed as it is");
}

void test_choices_anew()
{
	qtkit_choice_edit choice({ QStringLiteral("eth0") });
	choice.show();
	QTest::keyClicks(choice.lineEdit(), QStringLiteral("office"));
	choice.lineEdit()->setCursorPosition(3);
	choice.set_choices({ QStringLiteral("eth0") });
	check(choice.lineEdit()->isUndoAvailable() && choice.lineEdit()->cursorPosition() == 3,
	      "the same names given again change nothing for who is typing");
	choice.set_choices({ QStringLiteral("eth0"), QStringLiteral("wlan0") });
	check(choice.text() == QLatin1String("office") && choice.lineEdit()->cursorPosition() == 3 && choice.count() == 3,
	      "and others leave the cursor where it was");
	choice.lineEdit()->setSelection(4, -3);
	choice.set_choices({ QStringLiteral("eth1") });
	check(choice.lineEdit()->selectedText() == QLatin1String("ffi") && choice.lineEdit()->cursorPosition() == 1,
	      "and what is selected");
}

void test_secret()
{
	QClipboard *board = QGuiApplication::clipboard();
	qtkit_copy_secret(QStringLiteral("hunter2"), 50);
	check(board->text() == QLatin1String("hunter2") &&
	          board->mimeData()->data(QStringLiteral("x-kde-passwordManagerHint")) == "secret",
	      "a secret is copied, and marked as one");
	QTest::qWait(150);
	check(board->text().isEmpty(), "and is gone after its time");
	qtkit_copy_secret(QStringLiteral("hunter2"), 200);
	QTest::qWait(100);
	qtkit_copy_secret(QStringLiteral("hunter2"), 1500);
	QTest::qWait(300);
	check(board->text() == QLatin1String("hunter2"), "copied again it has its time again");
	qtkit_copy_secret(QStringLiteral("hunter2"), 50);
	board->setText(QStringLiteral("something else"));
	QTest::qWait(150);
	check(board->text() == QLatin1String("something else"), "but not what was copied since");
#ifdef HAVE_QT_PRIVATE
	const auto become = [](Qt::ApplicationState state) {
		QWindowSystemInterface::handleApplicationStateChanged<QWindowSystemInterface::SynchronousDelivery>(state, true);
	};
	qtkit_set_in_window(true);
	qtkit_copy_secret(QStringLiteral("hunter2"), 50);
	become(Qt::ApplicationInactive);
	QTest::qWait(150);
	become(Qt::ApplicationSuspended);
	QTest::qWait(700);
	check(board->text() == QLatin1String("hunter2"), "on a phone it is not looked for from behind");
	become(Qt::ApplicationActive);
	QTest::qWait(700);
	check(board->text().isEmpty(), "and goes once the program is in front");
	qtkit_set_in_window(false);
#endif

	QWidget window;
	QLineEdit *field = new QLineEdit(&window);
	field->setAccessibleName(QStringLiteral("Password"));
	field->setEchoMode(QLineEdit::Password);
	QToolButton *show = qtkit_show_button(field);
	check(show->accessibleName() == QLatin1String("Show: Password"), "a button to show it says of what");
	show->click();
	check(field->echoMode() == QLineEdit::Normal && field->inputMethodHints().testFlag(Qt::ImhNoPredictiveText) &&
	          field->inputMethodHints().testFlag(Qt::ImhSensitiveData),
	      "shown, a phone's keyboard still learns nothing of it");
	show->click();
	check(field->echoMode() == QLineEdit::Password, "and it is hidden again");
}

// Whether Qt would have a phone's keyboard go, as a field loses the focus.
class told_to_hide : public QLineEdit {
public:
	int hidden = 0, stayed = 0;

protected:
	void focusOutEvent(QFocusEvent *event) override
	{
		++(qApp->autoSipEnabled() ? hidden : stayed);
		QLineEdit::focusOutEvent(event);
	}
};

void test_keyboard_stays()
{
	QWidget window;
	QVBoxLayout column(&window);
	told_to_hide first;
	QLineEdit second, read_only;
	QPushButton button;
	read_only.setReadOnly(true);
	for (QWidget *each : QWidgetList{ &first, &second, &read_only, &button })
		column.addWidget(each);
	window.show();
	window.activateWindow();
	QTest::qWait(20);
	first.setFocus();
	second.setFocus();
	check(first.stayed == 1 && first.hidden == 0 && qApp->autoSipEnabled(), "the keyboard stays from one field to the next");
	for (QWidget *next : QWidgetList{ &read_only, &button }) {
		first.setFocus();
		next->setFocus();
	}
	check(first.stayed == 1 && first.hidden == 2, "and goes where nothing is written");
	QTableWidget table(2, 2);
	table.setItem(0, 0, new QTableWidgetItem(QStringLiteral("cell")));
	column.addWidget(&table);
	table.setCurrentCell(0, 0);
	QTest::qWait(20);
	first.setFocus();
	table.setFocus();
	check(first.stayed == 1 && first.hidden == 3, "as in a table whose cells could be edited");
}

void test_commit_by_buttons()
{
	qtkit_set_finger(1);
	const focus_kept own = tapped_beside_field(false);
	check(own.clicked == 1 && !own.down, "Qt's button takes the focus as the finger lands");
	check(!tapped_combo().down, "and a combo box");
	check(tapped_last_row().clicked == 0, "and a list, whose last rows move from under the finger");
	check(!tapped_beside_field(false, Qt::NoFocus).down, "or the page it is on, where it takes none");
#ifdef HAVE_QT_PRIVATE
	check(put_away_later(false) == 0, "Qt asks a keyboard to go once, and Android may be about to show it");
	check(read_by_a_button() == QLatin1String("Hello from "),
	      "Qt has a button read a field without the word still being written");
#else
	std::printf("note: no private headers of Qt here; a word still being written is not checked\n");
#endif
	qtkit_commit_by_buttons(*qApp);
	const focus_kept later = tapped_beside_field(false);
	check(later.clicked == 1 && later.down && !later.after, "with the call it is as the finger lifts");
	const focus_kept back = tapped_beside_field(true);
	check(back.clicked == 1 && back.down && back.after, "and the field keeps it where the slot gives it back");
	const focus_kept combo = tapped_combo();
	check(combo.clicked == 1 && combo.down && !combo.after, "a combo box opens with the focus moved as the finger lifts");
	const focus_kept row = tapped_last_row();
	check(row.clicked == 1 && row.down && !row.after, "a row is clicked with the focus moved as the finger lifts");
	const focus_kept none = tapped_beside_field(false, Qt::NoFocus);
	check(none.clicked == 1 && none.down && none.after, "one that takes no focus leaves it where it is");
#ifdef HAVE_QT_PRIVATE
	check(read_by_a_button() == QLatin1String("Hello from ana"), "and what is still being written is read");
	check(put_away_later(false) == 1 && put_away_later(true) == 0, "the keyboard is asked again over a list, and stays for a field");
	check(put_away_later(false, true, keys_do::linger) == 3 && put_away_later(true, true, keys_do::linger) == 0,
	      "and for as long as it stays");
	check(put_away_later(false, true, keys_do::come_again) == 1, "but not one that comes for something else later");
	check(put_away_later(false, false) == 0, "and where nobody pressed anything of Qt's, as in a web page, one up is let be");
#endif
	test_keyboard_stays();
	qtkit_set_finger(-1);
}

}

// Ten seconds are waited for, and no less would tell.
void test_caret()
{
	QStyleHints *hints = QGuiApplication::styleHints();
	const int was = hints->cursorFlashTime();
	hints->setCursorFlashTime(1000);
	QWidget window;
	QVBoxLayout column(&window);
	QLineEdit line;
	column.addWidget(&line);
	window.show();
	qtkit_rest_caret(*qApp);
	window.activateWindow();
	line.setFocus();
	QTest::keyClick(&line, Qt::Key_A);
	QTest::qWait(8000);
	const bool blinked = hints->cursorFlashTime() == 1000;
	check(blinked && QTest::qWaitFor([&] { return hints->cursorFlashTime() == 0; }, 5000), "a text's cursor stands when nobody has typed for a while");
	QTest::keyClick(&line, Qt::Key_B);
	check(hints->cursorFlashTime() == 1000, "and blinks again at the next key");
	hints->setCursorFlashTime(was);
}

void test_field()
{
	test_caret();
	test_commit_by_buttons();
	test_beginnings();
	test_choices_anew();
	test_secret();
	test_enter_key();
	test_words();
	test_choice();
	test_line();
}
