// qtkit_field.cpp -- see include/qtkit/qtkit_field.h.

#include "qtkit/qtkit_field.h"
#include "qtkit_once.h"

#include "qtkit/qtkit_flow_layout.h"
#include "qtkit/qtkit_style.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QCheckBox>
#include <QCompleter>
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QInputMethod>
#include <QInputMethodQueryEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QMimeData>
#include <QMouseEvent>
#include <QPointer>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QStyleHints>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QTimer>
#include <QWindow>

#include <limits>
#include <utility>

#ifdef Q_OS_ANDROID
#include <QFuture>
#include <QJniObject>
#include <QVariant>
#endif

namespace {

Q_LOGGING_CATEGORY(field_log, "qtkit.field", QtInfoMsg)

}

qtkit_choice_edit::qtkit_choice_edit(const QStringList &choices, QWidget *parent) : qtkit_combo_box(parent)
{
	setEditable(true);
	// What is typed is the value, and not one more to offer.
	setInsertPolicy(QComboBox::NoInsert);
	// Offered in a list. Qt's own completes in the line: "eth" typed was
	// "eth0" by the time it was read.
	// That list is a window, which a phone is not to have: the names are a
	// sheet there, and as one types nothing is offered.
	if (qtkit_in_window())
		setCompleter(nullptr);
	else
		completer()->setCompletionMode(QCompleter::PopupCompletion);
	set_choices(choices);
}

void qtkit_choice_edit::set_choices(const QStringList &choices)
{
	QStringList had;
	for (int at = 1; at < count(); ++at)
		had << itemText(at);
	// Filled again it loses its Undo and the word a phone is still writing.
	if (count() > 0 && had == choices)
		return;
	const QString typed = currentText();
	const int cursor = lineEdit()->cursorPosition(), from = lineEdit()->selectionStart(),
	          chosen = int(lineEdit()->selectedText().size());
	const QSignalBlocker quiet(this);
	clear();
	// A blank first, for a value that may be none.
	addItem(QString());
	addItems(choices);
	setCurrentIndex(qMax(0, findText(typed, Qt::MatchExactly | Qt::MatchCaseSensitive)));
	setEditText(typed);
	if (from < 0)
		lineEdit()->setCursorPosition(cursor);
	else if (cursor == from)
		lineEdit()->setSelection(from + chosen, -chosen);
	else
		lineEdit()->setSelection(from, chosen);
}

void qtkit_choice_edit::setPlaceholderText(const QString &text)
{
	lineEdit()->setPlaceholderText(text);
}

qtkit_line_box::qtkit_line_box(QWidget *parent) : QPlainTextEdit(parent)
{
	setTabChangesFocus(true);
	setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	// A phone gives a field of several lines a Return, and no Send.
	setInputMethodHints(inputMethodHints() & ~Qt::ImhMultiLine);
	connect(document(), &QTextDocument::contentsChange, this,
	        [this](int at, int, int added) { m_added_to = at + added; });
	connect(this, &QPlainTextEdit::textChanged, this, &qtkit_line_box::changed);
	m_tall = tall();
}

void qtkit_line_box::setText(const QString &text)
{
	m_setting = true;
	setPlainText(text);
	moveCursor(QTextCursor::End);
	m_setting = false;
}

void qtkit_line_box::setPlaceholderText(const QString &text)
{
	QPlainTextEdit::setPlaceholderText(text);
	viewport()->update();
}

void qtkit_line_box::setMaxLength(int most)
{
	m_most = most;
	m_added_to = document()->characterCount() - 1;
	m_setting = true;
	changed();
	m_setting = false;
}

void qtkit_line_box::set_rows(int rows)
{
	m_rows = qMax(1, rows);
	grow();
}

QSize qtkit_line_box::sizeHint() const
{
	return QSize(QPlainTextEdit::sizeHint().width(), tall());
}

QSize qtkit_line_box::minimumSizeHint() const
{
	return QSize(fontMetrics().averageCharWidth() * 8, tall());
}

void qtkit_line_box::keyPressEvent(QKeyEvent *event)
{
	const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
	if (enter && !(event->modifiers() & Qt::ShiftModifier)) {
		event->accept();
		Q_EMIT sent();
		return;
	}
	// Cut off afterwards it is one more step to undo, which puts it back to be
	// cut off again: nothing before it could be undone.
	const QString text = event->text();
	const bool writes = enter || (!text.isEmpty() && (text.at(0).isPrint() || text.at(0).isHighSurrogate() ||
	                                                  text.at(0) == QLatin1Char('\t')));
	if (writes && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) && !isReadOnly() &&
	    room() < qMax(qsizetype(1), text.size())) {
		event->accept();
		return;
	}
	QPlainTextEdit::keyPressEvent(event);
}

bool qtkit_line_box::canInsertFromMimeData(const QMimeData *what) const
{
	return (m_other && (what->hasImage() || what->hasUrls())) ||
	       QPlainTextEdit::canInsertFromMimeData(what);
}

void qtkit_line_box::insertFromMimeData(const QMimeData *what)
{
	if (m_other && m_other(what))
		return;
	const QString text = what->text();
	if (text.size() <= room()) {
		QPlainTextEdit::insertFromMimeData(what);
		return;
	}
	QMimeData some;
	some.setText(cut_to(text, room()));
	QPlainTextEdit::insertFromMimeData(&some);
}

void qtkit_line_box::inputMethodEvent(QInputMethodEvent *event)
{
	const QString text = event->commitString();
	const int room_for = room() + event->replacementLength();
	if (text.size() <= room_for) {
		QPlainTextEdit::inputMethodEvent(event);
		return;
	}
	QInputMethodEvent some(event->preeditString(), event->attributes());
	some.setCommitString(cut_to(text, room_for), event->replacementStart(), event->replacementLength());
	QPlainTextEdit::inputMethodEvent(&some);
	event->setAccepted(some.isAccepted());
}

// How many characters may go in now, in place of what is selected.
int qtkit_line_box::room() const
{
	if (m_most <= 0)
		return std::numeric_limits<int>::max() / 2;
	const QTextCursor cursor = textCursor();
	return qMax(0, m_most - (document()->characterCount() - 1) + cursor.selectionEnd() - cursor.selectionStart());
}

QString qtkit_line_box::cut_to(const QString &text, int size) const
{
	// Not half of a character outside the 16-bit ones.
	if (size > 0 && size < text.size() && text.at(size).isLowSurrogate())
		--size;
	qCDebug(field_log, "%d characters past the most of %d not taken", int(text.size()) - size, m_most);
	return text.left(size);
}

void qtkit_line_box::resizeEvent(QResizeEvent *event)
{
	QPlainTextEdit::resizeEvent(event);
	grow();
}

void qtkit_line_box::changeEvent(QEvent *event)
{
	QPlainTextEdit::changeEvent(event);
	if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
		grow();
}

int qtkit_line_box::lines() const
{
	int lines = 0;
	for (QTextBlock block = document()->begin(); block.isValid() && lines <= m_rows; block = block.next())
		lines += qMax(1, block.layout() ? block.layout()->lineCount() : 1);
	return qMax(1, lines);
}

int qtkit_line_box::tall() const
{
	return qMin(lines(), m_rows) * fontMetrics().lineSpacing() + 2 * int(document()->documentMargin()) +
	       2 * frameWidth() + 2;
}

void qtkit_line_box::grow()
{
	setVerticalScrollBarPolicy(lines() > m_rows ? Qt::ScrollBarAsNeeded : Qt::ScrollBarAlwaysOff);
	const int now = tall();
	if (now == m_tall)
		return;
	m_tall = now;
	updateGeometry();
}

void qtkit_line_box::changed()
{
	const int over = document()->characterCount() - 1 - m_most;
	if (m_most > 0 && over > 0) {
		// Off the end of what was just put in, as QLineEdit refuses it,
		// rather than off the end of the text, which was there first.
		const int to = qBound(over, m_added_to, document()->characterCount() - 1);
		int from = to - over;
		// Not half of a character outside the 16-bit ones.
		if (from > 0 && document()->characterAt(from).isLowSurrogate())
			--from;
		const QSignalBlocker quiet(this);
		QTextCursor cut(document());
		cut.setPosition(from);
		cut.setPosition(to, QTextCursor::KeepAnchor);
		cut.removeSelectedText();
		qCDebug(field_log, "%d characters past the most of %d not taken", over, m_most);
	}
	grow();
	if (!m_setting)
		Q_EMIT edited();
}

qtkit_word_checks::qtkit_word_checks(const QStringList &words, QWidget *parent)
    : QWidget(parent), m_words(words)
{
	qtkit_flow_layout *row = new qtkit_flow_layout(this, 0);
	for (const QString &word : words) {
		QCheckBox *made = new QCheckBox(word, this);
		row->addWidget(made);
		m_boxes << made;
		connect(made, &QCheckBox::clicked, this, &qtkit_word_checks::edited);
	}
}

QStringList qtkit_word_checks::chosen() const
{
	QStringList chosen;
	for (const QString &word : m_set)
		if (const QCheckBox *of = box(word); !of || of->isChecked())
			chosen << word;
	for (qsizetype at = 0; at < m_boxes.size(); ++at)
		if (m_boxes.at(at)->isChecked() && !chosen.contains(m_words.at(at)))
			chosen << m_words.at(at);
	return chosen;
}

void qtkit_word_checks::set_chosen(const QStringList &chosen)
{
	m_set = chosen;
	for (qsizetype at = 0; at < m_boxes.size(); ++at)
		m_boxes.at(at)->setChecked(chosen.contains(m_words.at(at)));
}

QCheckBox *qtkit_word_checks::box(const QString &word) const
{
	return m_boxes.value(m_words.indexOf(word), nullptr);
}

namespace {

class enter_key_filter : public QObject {
public:
	enter_key_filter(QWidget *field, Qt::EnterKeyType key) : QObject(field), m_key(key)
	{
		field->installEventFilter(this);
	}

protected:
	bool eventFilter(QObject *field, QEvent *event) override
	{
		if (event->type() != QEvent::InputMethodQuery || m_asking)
			return false;
		QInputMethodQueryEvent *query = static_cast<QInputMethodQueryEvent *>(event);
		if (!(query->queries() & Qt::ImEnterKeyType))
			return false;
		// The field's own answers to all of it, and then this one.
		m_asking = true;
		QCoreApplication::sendEvent(field, event);
		m_asking = false;
		query->setValue(Qt::ImEnterKeyType, QVariant::fromValue(m_key));
		return true;
	}

private:
	Qt::EnterKeyType m_key;
	bool m_asking = false;
};

}

void qtkit_enter_key(QWidget *field, Qt::EnterKeyType key)
{
	new enter_key_filter(field, key);
}

namespace {

// By the press, which comes before any button says that it was clicked. Qt
// does it as the focus moves, and a button on a phone does not take that.
class word_committer : public QObject {
public:
	explicit word_committer(QApplication *application) : QObject(application)
	{
		m_put_away.setInterval(k_put_away_ms);
		connect(&m_put_away, &QTimer::timeout, this, &word_committer::look);
		m_bring.setInterval(k_bring_ms);
		connect(&m_bring, &QTimer::timeout, this, &word_committer::look_for_it);
		connect(application, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) { focus_went(now); });
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		const QEvent::Type type = event->type();
		if (type == QEvent::KeyPress)
			m_worked.start();
		if (type == QEvent::FocusOut && watched->isWidgetType())
			stay_up(static_cast<QWidget *>(watched));
		else if (type == QEvent::FocusIn && m_held) {
			let_go_again();
			if (m_was_up) {
				QTimer::singleShot(0, this, [] {
					if (takes_text())
						QGuiApplication::inputMethod()->show();
				});
			}
		}
		if (type != QEvent::MouseButtonPress && type != QEvent::TouchBegin && type != QEvent::MouseButtonRelease)
			return false;
		m_worked.start();
		// The window has the press before Qt gives the focus by it, and what
		// is pressed after; and the release before the click it makes. What
		// takes touches, as a list does, has the focus by the touch already.
		if (watched->isWindowType()) {
			if (type != QEvent::MouseButtonRelease)
				stand_in(static_cast<QWindow *>(watched), static_cast<QPointerEvent *>(event)->point(0).globalPosition());
			else if (type == QEvent::MouseButtonRelease)
				focus_now(static_cast<QMouseEvent *>(event));
			return false;
		}
		if (type != QEvent::MouseButtonRelease && watched == m_standing)
			stand_down();
		if (type != QEvent::MouseButtonRelease && qobject_cast<QAbstractButton *>(watched))
			QGuiApplication::inputMethod()->commit();
		return false;
	}

private:
	// Android shows a keyboard 15 ms after Qt has asked, and one put away in
	// between came all the same: it stood over a list of people to tick, and the
	// button below it, tapped, only sent it away. Qt asks once, as the focus goes.
	// Only where a press or a key of Qt's own sent the focus on. One in a web
	// page, which is Android's, brings the keyboard up for the page, and Qt's
	// asking puts away whichever is up.
	static constexpr int k_put_away_ms = 200;
	static constexpr int k_by_that_ms = 1000;
	static constexpr int k_late_ms = 2000;
	static constexpr int k_looks_gone = 3;
	// Between two fields the keyboard stays. Qt has it hidden and shown at
	// once, and Android did not always keep up: it was gone, or was back over a
	// window that had not been made lower for it, in one move of three.
	// By now the application has the next one as the one with the focus. It is
	// asked to show itself all the same: that alone tells Android what the next
	// one is for, and a password was else written by the keys, the suggestions
	// and the Enter key of the field before it.
	void stay_up(const QWidget *left)
	{
		QWidget *next = QApplication::focusWidget();
		if (!qApp->autoSipEnabled() || !next || next == left || !left->testAttribute(Qt::WA_InputMethodEnabled) ||
		    !next->testAttribute(Qt::WA_InputMethodEnabled))
			return;
		// A table has the attribute for a cell that could be edited, and is
		// written in only where one is.
		QInputMethodQueryEvent writes(Qt::ImEnabled);
		QCoreApplication::sendEvent(next, &writes);
		if (!writes.value(Qt::ImEnabled).toBool() || qobject_cast<QAbstractItemView *>(next))
			return;
		qCDebug(field_log, "the focus goes from one text to another, and the keyboard is left where it is");
		m_held = true;
		m_was_up = QGuiApplication::inputMethod()->isVisible();
		qApp->setAutoSipEnabled(false);
		// Where the next one is gone before it has heard of it.
		QTimer::singleShot(0, this, &word_committer::let_go_again);
	}
	void let_go_again()
	{
		if (std::exchange(m_held, false))
			qApp->setAutoSipEnabled(true);
	}
	static bool takes_text() { return QInputMethod::queryFocusObject(Qt::ImEnabled, QVariant()).toBool(); }
	// For as long as it stays: on a slow phone Android called it hidden already
	// while it was being shown, and went on to show it. Not once it has gone, as
	// a page may ask for it after that.
	void look()
	{
		if (takes_text() || m_gone >= k_looks_gone || m_left.elapsed() > k_late_ms) {
			m_put_away.stop();
			return;
		}
#ifdef Q_OS_ANDROID
		// Of Android itself. Refused as above, Qt's hide() waits for the end of
		// an animation that there is none of, and Qt says that the keyboard is
		// gone from then on (QtInputDelegate.java, 6.12).
		if (QNativeInterface::QAndroidApplication::sdkVersion() >= 30) {
			QNativeInterface::QAndroidApplication::runOnAndroidMainThread([] { return QVariant(hide_if_up()); })
			    .then(this, [this](const QVariant &up) { looked(up.toBool()); });
			return;
		}
#endif
		QInputMethod *keyboard = QGuiApplication::inputMethod();
		const bool up = keyboard->isVisible(), first = !std::exchange(m_asked, true);
		if (up || first)
			keyboard->hide();
		looked(up);
	}
	void looked(bool up)
	{
		m_gone = up ? 0 : m_gone + 1;
		if (up)
			qCDebug(field_log, "the focus left the text for what takes none %lld ms ago; the keyboard was up yet and is asked to go",
			        m_left.elapsed());
	}
	// And the other way: the Done of a last field has Qt put the keyboard away,
	// and where the program then goes on to another field it is asked for at
	// once. Of the two Android did the first alone, a time in two. Asked for
	// again, unless somebody has done something since, as Back over it.
	static constexpr int k_bring_ms = 600;
	static constexpr int k_brings = 3;
	void look_for_it()
	{
		if (!takes_text() || ++m_brought > k_brings || !m_worked.isValid() || m_worked.elapsed() < m_came.elapsed()) {
			m_bring.stop();
			return;
		}
#ifdef Q_OS_ANDROID
		QNativeInterface::QAndroidApplication::runOnAndroidMainThread([] { return QVariant(is_up()); })
		    .then(this, [this](const QVariant &up) {
			// Up once is enough: gone after that, somebody put it away.
			if (up.toBool())
				m_bring.stop();
			if (!m_bring.isActive() || !takes_text())
				return;
			qCDebug(field_log, "the text has had the focus for %lld ms and there is no keyboard; it is asked for again",
			        m_came.elapsed());
			QGuiApplication::inputMethod()->show();
		});
#endif
	}
#ifdef Q_OS_ANDROID
	static bool is_up()
	{
		const QJniObject host = QJniObject(QNativeInterface::QAndroidApplication::context())
		                            .callObjectMethod("getWindow", "()Landroid/view/Window;");
		const QJniObject insets = host.isValid() ? host.callObjectMethod("getDecorView", "()Landroid/view/View;")
		                                               .callObjectMethod("getRootWindowInsets", "()Landroid/view/WindowInsets;")
		                                         : QJniObject();
		return !insets.isValid() ||
		       insets.callMethod<jboolean>("isVisible", "(I)Z",
		                                   QJniObject::callStaticMethod<jint>("android/view/WindowInsets$Type", "ime"));
	}
	static bool hide_if_up()
	{
		const QJniObject host = QJniObject(QNativeInterface::QAndroidApplication::context())
		                            .callObjectMethod("getWindow", "()Landroid/view/Window;");
		const QJniObject insets = host.isValid() ? host.callObjectMethod("getDecorView", "()Landroid/view/View;")
		                                               .callObjectMethod("getRootWindowInsets", "()Landroid/view/WindowInsets;")
		                                         : QJniObject();
		if (!insets.isValid())
			return false;
		const jint keyboard = QJniObject::callStaticMethod<jint>("android/view/WindowInsets$Type", "ime");
		if (!insets.callMethod<jboolean>("isVisible", "(I)Z", keyboard))
			return false;
		host.callObjectMethod("getInsetsController", "()Landroid/view/WindowInsetsController;")
		    .callMethod<void>("hide", "(I)V", keyboard);
		return true;
	}
#endif
	void focus_went(const QWidget *now)
	{
		// To another window's, or nobody's for a moment, it says nothing yet.
		if (!now)
			return;
		const bool was = std::exchange(m_text_had, takes_text());
		if (m_text_had) {
			m_put_away.stop();
#ifdef Q_OS_ANDROID
			// Below 11 it is Qt's to say whether it is up, and Qt asks otherwise.
			if (was && m_worked.isValid() && m_worked.elapsed() < k_by_that_ms &&
			    QNativeInterface::QAndroidApplication::sdkVersion() >= 30) {
				m_brought = 0;
				m_came.start();
				m_bring.start();
			}
#endif
		} else if (was && m_worked.isValid() && m_worked.elapsed() < k_by_that_ms) {
			m_gone = 0;
			m_asked = false;
			m_left.start();
			m_put_away.start();
		}
	}

	// A button pressed takes the focus from the field, which puts a phone's
	// keyboard away: the form moves down into its room under the finger, and
	// the release is beside the button. One that takes none leaves it to the
	// page it is on, and the keyboard goes as well. So for as long as Qt gives
	// the focus by this press, the button is the field. And so with a combo
	// box, which opens as the finger lifts, and a list, whose last rows come
	// down as it grows.
	void stand_in(const QWindow *window, const QPointF &at)
	{
		stand_down();
		m_pressed = nullptr;
		QWidget *field = QApplication::focusWidget();
		if (!qtkit_finger() || !field || !field->testAttribute(Qt::WA_InputMethodEnabled))
			return;
		QWidget *button = QApplication::widgetAt(at.toPoint());
		if (!button)
			return;
		const QComboBox *combo = qobject_cast<QComboBox *>(button);
		// Its viewport has the press, and the focus by way of the viewport.
		QAbstractItemView *list = qobject_cast<QAbstractItemView *>(button->parentWidget());
		if (list && (list->viewport() != button || list->isAncestorOf(field)))
			return;
		if (!list && !qobject_cast<QAbstractButton *>(button) && (!combo || combo->isEditable()))
			return;
		if (!button->isEnabled() || button->focusProxy() != list || button->window() != field->window() ||
		    button->window()->windowHandle() != window || !(field->focusPolicy() & Qt::ClickFocus))
			return;
		m_standing = button;
		m_proxy = list;
		m_policy = button->focusPolicy();
		if ((list ? list->focusPolicy() : m_policy) & Qt::ClickFocus)
			m_pressed = button;
		m_from = at;
		change(button, Qt::StrongFocus, field);
		// Where the press is somebody's who lets it go no further.
		QTimer::singleShot(0, this, [this] { stand_down(); });
	}
	void stand_down()
	{
		if (QWidget *button = std::exchange(m_standing, nullptr))
			change(button, m_policy, m_proxy);
	}
	// A policy is given on to the proxy there is: the list's would be left at
	// its viewport's, which is none.
	static void change(QWidget *button, Qt::FocusPolicy policy, QWidget *proxy)
	{
		button->setFocusProxy(nullptr);
		button->setFocusPolicy(policy);
		button->setFocusProxy(proxy);
	}

	// Before the click, so that what its slot does with the focus stands. A
	// finger that has scrolled the page has let go of the button.
	void focus_now(const QMouseEvent *release)
	{
		QWidget *pressed = std::exchange(m_pressed, nullptr);
		if (!pressed || !pressed->rect().contains(pressed->mapFromGlobal(release->globalPosition()).toPoint()))
			return;
		const QAbstractButton *button = qobject_cast<QAbstractButton *>(pressed);
		if (button ? button->isDown()
		           : (release->globalPosition() - m_from).manhattanLength() < QApplication::startDragDistance())
			pressed->setFocus(Qt::MouseFocusReason);
	}

	QPointer<QWidget> m_standing;
	QPointer<QWidget> m_proxy;
	QPointer<QWidget> m_pressed;
	QPointF m_from;
	QTimer m_put_away;
	QTimer m_bring;
	QElapsedTimer m_worked;
	QElapsedTimer m_left;
	QElapsedTimer m_came;
	int m_brought = 0;
	int m_gone = 0; // looks in a row that found it gone
	bool m_asked = false;
	bool m_held = false; // Qt's own hiding, for one change of the focus
	bool m_was_up = false;
	bool m_text_had = false;
	Qt::FocusPolicy m_policy = Qt::NoFocus;
};

}

void qtkit_commit_by_buttons(QApplication &application)
{
	if (qtkit_once(application, "qtkit_commit_by_buttons"))
		application.installEventFilter(new word_committer(&application));
}

namespace {

class beginning_shower : public QObject {
public:
	explicit beginning_shower(QLineEdit *field) : QObject(field), m_field(field)
	{
		field->installEventFilter(this);
		// Told before textChanged(), and only of what was typed.
		connect(field, &QLineEdit::textEdited, this, [this] { m_typed = true; });
		connect(field, &QLineEdit::textChanged, this, [this] {
			if (!std::exchange(m_typed, false))
				show_beginning();
		});
		show_beginning();
	}

protected:
	bool eventFilter(QObject *, QEvent *event) override
	{
		if (event->type() != QEvent::FocusIn || !std::exchange(m_moved, false))
			return false;
		// A press puts the cursor where it was made, in the words as they stand.
		if (static_cast<QFocusEvent *>(event)->reason() != Qt::MouseFocusReason && m_field->cursorPosition() == 0 &&
		    !m_field->hasSelectedText())
			m_field->end(false);
		return false;
	}

private:
	void show_beginning()
	{
		if (m_field->hasFocus() || m_field->hasSelectedText() || m_field->text().isEmpty() ||
		    m_field->cursorPosition() != m_field->text().size() || !m_field->inputMask().isEmpty() ||
		    m_field->property("qtkit_show_end").toBool())
			return;
		m_moved = true;
		m_field->setCursorPosition(0);
	}

	QLineEdit *m_field;
	bool m_typed = false;
	bool m_moved = false;
};

class beginning_filter : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		// The line of a combo box or a spin box is typed in without the focus
		// ever being its own.
		if (event->type() == QEvent::Polish)
			if (QLineEdit *field = qobject_cast<QLineEdit *>(watched); field && !field->focusProxy() &&
			    !qobject_cast<QAbstractSpinBox *>(field->parentWidget()) && !field->property(k_seen).toBool()) {
				field->setProperty(k_seen, true);
				new beginning_shower(field);
			}
		return false;
	}

private:
	static constexpr char k_seen[] = "qtkit_shows_beginning";
};

}

namespace {

constexpr int caret_rests_ms = 10000;

class caret_rester : public QObject {
public:
	explicit caret_rester(QApplication *application) : QObject(application)
	{
		m_wait.setSingleShot(true);
		m_wait.setInterval(caret_rests_ms);
		connect(&m_wait, &QTimer::timeout, this, [this] {
			QStyleHints *hints = QGuiApplication::styleHints();
			// None, or somebody else's rest.
			if (hints->cursorFlashTime() <= 0)
				return;
			m_flash = hints->cursorFlashTime();
			hints->setCursorFlashTime(0);
			qCDebug(field_log, "no key or press for %d ms: the text's cursor stands", m_wait.interval());
		});
		application->installEventFilter(this);
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		switch (event->type()) {
		case QEvent::FocusIn:
		case QEvent::KeyPress:
		case QEvent::InputMethod:
		case QEvent::MouseButtonPress:
		case QEvent::TouchBegin:
			if (!watched->isWidgetType())
				break;
			if (const int flash = std::exchange(m_flash, 0); flash > 0 && QGuiApplication::styleHints()->cursorFlashTime() == 0)
				QGuiApplication::styleHints()->setCursorFlashTime(flash);
			m_wait.start();
			break;
		default:
			break;
		}
		return false;
	}

private:
	QTimer m_wait;
	int m_flash = 0; // what it is given back
};

}

void qtkit_rest_caret(QApplication &application)
{
	if (qtkit_once(application, "qtkit_rest_caret"))
		new caret_rester(&application);
}

void qtkit_show_beginnings(QApplication &application)
{
	if (qtkit_once(application, "qtkit_show_beginnings"))
		application.installEventFilter(new beginning_filter(&application));
}

void qtkit_plain_typing(QWidget *field)
{
	if (QComboBox *combo = qobject_cast<QComboBox *>(field); combo && combo->lineEdit())
		qtkit_plain_typing(combo->lineEdit());
	field->setInputMethodHints(field->inputMethodHints() | Qt::ImhNoAutoUppercase | Qt::ImhNoPredictiveText);
}

void qtkit_bring_keyboard(QWidget *field)
{
#ifdef Q_OS_ANDROID
	if (!field)
		return;
	QTimer::singleShot(150, field, [field] {
		if (field->hasFocus())
			QGuiApplication::inputMethod()->show();
	});
#else
	Q_UNUSED(field)
#endif
}
