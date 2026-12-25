// qtkit_wrapping_label.h -- a label that wraps, and is given the height its
// text then needs; and a note kept with the control it explains
// (project.md, *The wrapping label*).
//
// QLabel with setWordWrap(true) tells a layout its height for a width, and
// its least height for a width it guesses. A window at its least size is
// laid out by the guess, and the sentence loses its last lines with nothing
// to say so. This one answers with the height at the width it was given.
//
// It also breaks inside a word no line has room for -- a key, a path -- as a
// QLabel does not: there the word is the least width of the window. The text
// is whole for whoever copies it, with nothing put into it to break at.
//
// With nothing to say it takes no height: the line a page answers on is a
// gap in it until it does.

#ifndef QTKIT_WRAPPING_LABEL_H
#define QTKIT_WRAPPING_LABEL_H

#include <QFontMetrics>
#include <QLabel>
#include <QList>
#include <QString>

class QLayout;

class qtkit_wrapping_label : public QLabel {
	Q_OBJECT

public:
	explicit qtkit_wrapping_label(QWidget *parent = nullptr);
	explicit qtkit_wrapping_label(const QString &text, QWidget *parent = nullptr);

	// A menu with Copy, for the whole text: a key is wanted whole, and what
	// is broken inside a word cannot be selected with the mouse.
	void offer_copy();

	// Whatever size policy it is given: QLabel notes this in the policy as its
	// text changes, and one set after that forgets it.
	bool hasHeightForWidth() const override { return wordWrap(); }
	int heightForWidth(int width) const override;
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

protected:
	void contextMenuEvent(QContextMenuEvent *event) override;
	void paintEvent(QPaintEvent *event) override;
	void resizeEvent(QResizeEvent *event) override;

private:
	void wrap();
	bool silent() const;
	// Whether the text is drawn here rather than by QLabel: plain, not
	// selectable, and with a word too long for `width`.
	bool breaks_words(int width) const;
	// The text's own place in a label this size.
	QRect text_rect(const QSize &size) const;

	// One width the text was laid out in: whether a word was wider, and how
	// tall it is broken anywhere, where that was asked. Pages ask again and
	// again.
	struct laid_out {
		int width;
		bool overflows;
		int height;
	};
	laid_out &at_width(int width) const;
	mutable QList<laid_out> m_known;
	mutable QString m_known_text;
	mutable QFontMetrics m_known_font;

	bool m_laid_out = false;
	bool m_copies = false;
};

// Help text for the control above it. Marked as such, for the next.
qtkit_wrapping_label *qtkit_note(const QString &text, QWidget *parent = nullptr);

// Each note in `layout`, a form or a column, put with the control it
// explains. Spaced as a row of its own it is as near to the control below,
// and which of the two it is about is a guess. Control and note become one
// row, hidden when both are. Call it once the layout is built; a note with
// no control above it stays a row of its own.
void qtkit_attach_notes(QLayout *layout);

#endif
