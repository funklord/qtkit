// qtkit_field.cpp -- see include/qtkit/qtkit_field.h.

#include "qtkit/qtkit_field.h"

#include "qtkit/qtkit_flow_layout.h"
#include "qtkit/qtkit_style.h"

#include <QAbstractButton>
#include <QApplication>
#include <QCheckBox>
#include <QCompleter>
#include <QCoreApplication>
#include <QInputMethod>
#include <QInputMethodQueryEvent>
#include <QKeyEvent>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QMimeData>
#include <QMouseEvent>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>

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
	completer()->setCompletionMode(QCompleter::PopupCompletion);
	set_choices(choices);
}

void qtkit_choice_edit::set_choices(const QStringList &choices)
{
	const QString typed = currentText();
	const QSignalBlocker quiet(this);
	clear();
	// A blank first, for a value that may be none.
	addItem(QString());
	addItems(choices);
	setCurrentIndex(qMax(0, findText(typed, Qt::MatchExactly | Qt::MatchCaseSensitive)));
	setEditText(typed);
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
		emit sent();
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
	if (!m_other || !m_other(what))
		QPlainTextEdit::insertFromMimeData(what);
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
		emit edited();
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
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		const QEvent::Type type = event->type();
		if (type != QEvent::MouseButtonPress && type != QEvent::TouchBegin && type != QEvent::MouseButtonRelease &&
		    type != QEvent::Polish)
			return false;
		QAbstractButton *button = qobject_cast<QAbstractButton *>(watched);
		if (!button)
			return false;
		if (type == QEvent::Polish)
			focus_later(button);
		else if (type == QEvent::MouseButtonRelease)
			focus_now(button, static_cast<QMouseEvent *>(event));
		else
			QGuiApplication::inputMethod()->commit();
		return false;
	}

private:
	static constexpr char k_later[] = "qtkit_focus_at_release";

	// Not at the press, whose taking the focus from the field puts a phone's
	// keyboard away: the form moves down into its room under the finger, and
	// the release is beside the button.
	static void focus_later(QAbstractButton *button)
	{
		if (!qtkit_finger() || !(button->focusPolicy() & Qt::ClickFocus))
			return;
		button->setFocusPolicy(Qt::FocusPolicy(button->focusPolicy() & ~Qt::ClickFocus));
		button->setProperty(k_later, true);
	}

	// Before the click, so that what its slot does with the focus stands.
	static void focus_now(QAbstractButton *button, const QMouseEvent *release)
	{
		if (button->isDown() && button->rect().contains(release->position().toPoint()) &&
		    button->property(k_later).toBool())
			button->setFocus(Qt::MouseFocusReason);
	}
};

}

void qtkit_commit_by_buttons(QApplication &application)
{
	application.installEventFilter(new word_committer(&application));
}
