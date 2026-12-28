// qtkit_field.h -- fields for a form: one that offers what there is to
// choose from, one that grows with what is written, and boxes for a few
// fixed words (project.md, *Fields*). Text goes by the names QLineEdit gives
// it, so a form changes the type and nothing else.

#ifndef QTKIT_FIELD_H
#define QTKIT_FIELD_H

#include "qtkit/qtkit_sheet.h"

#include <QPlainTextEdit>
#include <QString>
#include <QStringList>
#include <QWidget>

#include <functional>

class QApplication;
class QCheckBox;
class QMimeData;

// A value typed, or chosen from the names there are -- an interface, a
// stored secret -- where a bare line asks for their spelling to be known.
// Anything else typed stands: a pattern, a name not made yet. On a phone the
// names are a sheet in the window (qtkit_sheet.h), and only there: a list under
// the field as one types would be a window more.
class qtkit_choice_edit : public qtkit_combo_box {
	Q_OBJECT

public:
	explicit qtkit_choice_edit(const QStringList &choices = {}, QWidget *parent = nullptr);

	// The names offered, what is typed staying.
	void set_choices(const QStringList &choices);

	QString text() const { return currentText(); }
	void setText(const QString &text) { setEditText(text); }
	void setPlaceholderText(const QString &text);
};

// What a phone's keyboard shows on its Enter over `field`, and does: Send or
// Search, say, as a Return. Qt answers Next wherever another widget is below
// the field, so that Enter went to the button beside it and sent nothing.
void qtkit_enter_key(QWidget *field, Qt::EnterKeyType key);

// A button pressed takes the word still being written with it: a phone's
// keyboard has it as a suggestion until a space comes, outside the field's
// text(), and a message was sent without its last word. And a button, a combo
// box or a list tapped takes the focus as the finger lifts, not as it lands:
// with the focus the keyboard went, the form moved under the finger, and
// nothing was pressed. And the keyboard goes when the focus leaves the text for
// a list or a button, also where Android was still about to show it; from one
// text to another it stays, where Qt has it go and come again. Called
// once, in main(). Not by a screen reader, whose double tap is no press.
void qtkit_commit_by_buttons(QApplication &application);

// A line filled by the program shows its beginning. Qt leaves the cursor at the
// end of what setText() put there and scrolls to it, so a long address or path
// in a narrow field was read by its tail. Only while the field has no focus,
// and where setText() left the cursor: it is back at the end when the program
// or the Tab key gives the field the focus. Not the line of a combo box or a
// spin box, and none with the property `qtkit_show_end`. insert() after setText()
// writes at the beginning, then, unless end(false) comes between.
void qtkit_show_beginnings(QApplication &application);

// The cursor in a text stands still ten seconds after the last key, press or
// field gone to, as in GTK's, and blinks again at the next: a window left with a
// field open was drawn anew twice a second for as long as it was there. Where
// the desktop has it stand, nothing. Called once, in main().
void qtkit_rest_caret(QApplication &application);

// Android's keyboard comes up for a finger on a field, and not for setFocus():
// for one the program has just given the focus, a search or a password asked for.
// It comes once the menu or the button that asked has gone, if the field still
// has the focus then. Nothing elsewhere.
void qtkit_bring_keyboard(QWidget *field);

// `field`, a line, an editable combo box or a page to write on, takes what is
// typed as it is: a name, an address, a code. A phone's keyboard gives the
// first letter a capital and puts a word it knows for one it does not.
void qtkit_plain_typing(QWidget *field);

// Words over as many lines as they take, up to `rows`, and scrolling past
// that. Return sends and Shift+Return is a new line, as messengers have it;
// a phone's keyboard gets a Send key. What is pasted keeps its lines.
class qtkit_line_box : public QPlainTextEdit {
	Q_OBJECT

public:
	explicit qtkit_line_box(QWidget *parent = nullptr);

	QString text() const { return toPlainText(); }
	// The cursor at its end, and no edited().
	void setText(const QString &text);
	// What goes past it is not taken, wherever it is typed or pasted.
	void setMaxLength(int most);
	// Painted as it changes: Qt's paints only as a hint appears or goes, so
	// "Recording, 0:00" stood still while the seconds went on.
	void setPlaceholderText(const QString &text);
	// The most lines shown before it scrolls: five unless told.
	void set_rows(int rows);

	// Something pasted or dropped that may be no words, a picture or a file:
	// true from `takes` where it was taken.
	void on_other(std::function<bool(const QMimeData *)> takes) { m_other = std::move(takes); }

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

Q_SIGNALS:
	// Return, or a phone's Send.
	void sent();
	// A person's change, and not setText()'s.
	void edited();

protected:
	void keyPressEvent(QKeyEvent *event) override;
	bool canInsertFromMimeData(const QMimeData *what) const override;
	void insertFromMimeData(const QMimeData *what) override;
	void inputMethodEvent(QInputMethodEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;
	void changeEvent(QEvent *event) override;

private:
	// The lines the words take as they wrap now, counted to one past the
	// most shown.
	int lines() const;
	int tall() const;
	void grow();
	void changed();
	int room() const;
	QString cut_to(const QString &text, int size) const;

	std::function<bool(const QMimeData *)> m_other;
	int m_most = 0;
	int m_rows = 5;
	int m_tall = 0;
	// The last change's end, to cut what went past the most from.
	int m_added_to = 0;
	bool m_setting = false;
};

// Any of a few fixed words -- a rule's days -- as a box to tick for each, on
// as many lines as they need. They come back in the order they were set, and
// those ticked since in the boxes' order; a word set that has no box is kept,
// so that loading and saving changes nothing.
class qtkit_word_checks : public QWidget {
	Q_OBJECT

public:
	explicit qtkit_word_checks(const QStringList &words, QWidget *parent = nullptr);

	QStringList chosen() const;
	void set_chosen(const QStringList &chosen);
	// Null for a word with none.
	QCheckBox *box(const QString &word) const;

Q_SIGNALS:
	// Somebody ticked or cleared one, and not set_chosen().
	void edited();

private:
	QStringList m_words;
	QList<QCheckBox *> m_boxes;
	QStringList m_set;
};

#endif
