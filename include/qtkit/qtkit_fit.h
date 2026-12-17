// qtkit_fit.h -- widgets that fit the room they have: a stack as large as
// the page it shows, a label cut with an ellipsis, a form whose labels go
// over its fields in a narrow window (project.md, *Fitting the room*).

#ifndef QTKIT_FIT_H
#define QTKIT_FIT_H

#include <QLabel>
#include <QStackedWidget>

class QFormLayout;

// QStackedWidget asks for the largest of its pages, shown or not: a list on
// a phone was as tall as the conversation behind it, and the window ran off
// the screen. This asks for the page it shows. What is round it moves when
// the page is turned, so it is not for a wizard's pages.
class qtkit_page_stack : public QStackedWidget {
public:
	explicit qtkit_page_stack(QWidget *parent = nullptr);
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;
	bool hasHeightForWidth() const override;
	int heightForWidth(int width) const override;
};

// One line of plain text, cut with an ellipsis where it has no room, so it
// never sets how narrow a window can be. text() is the whole of it, as the
// tooltip is where it is cut and no other was set.
class qtkit_elided_label : public QLabel {
public:
	explicit qtkit_elided_label(QWidget *parent = nullptr);
	explicit qtkit_elided_label(const QString &text, QWidget *parent = nullptr);

	// Where it is cut: at the end unless told; the middle for a path.
	void set_elide(Qt::TextElideMode mode);
	// What is drawn now.
	QString shown() const;
	QSize minimumSizeHint() const override;

protected:
	void paintEvent(QPaintEvent *event) override;
	bool event(QEvent *event) override;

private:
	Qt::TextElideMode m_mode = Qt::ElideRight;
};

// `form`'s labels over its fields while `page` is narrower than `below`
// pixels, and beside them while it is not. By the width and not by touch: a
// tablet has the room and a desktop window dragged narrow has not. 480 is
// wider than a phone held upright and narrower than most dialogs, whose
// height this doubles.
void qtkit_stack_form(QFormLayout *form, QWidget *page, int below = 480);

#endif
