// qtkit_fit.h -- widgets that fit the room they have: a stack as large as
// the page it shows, a label cut with an ellipsis, a form whose labels go
// over its fields in a narrow window (project.md, *Fitting the room*).

#ifndef QTKIT_FIT_H
#define QTKIT_FIT_H

#include <QByteArray>
#include <QLabel>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStringList>
#include <QTabWidget>
#include <QWidget>

#include <functional>

class QApplication;
class QDialog;
class QFormLayout;
class QPoint;
class QToolButton;
class QVBoxLayout;

// QStackedWidget asks for the largest of its pages, shown or not: a list on
// a phone was as tall as the conversation behind it, and the window ran off
// the screen. This asks for the page it shows. What is round it moves when
// the page is turned, so it is not for a wizard's pages.
class qtkit_page_stack : public QStackedWidget {
public:
	explicit qtkit_page_stack(QWidget *parent = nullptr);
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;
	bool hasHeightForWidth() const override { return false; }
	int heightForWidth(int width) const override;

protected:
	void resizeEvent(QResizeEvent *event) override;

private:
	QSize at_width(QSize hint, bool least) const;
};

// QTabWidget asks every page for its height at each width, hidden ones too,
// and each lays out its wrapped words again: half the time of a switch in a
// window with tabs in tabs. This asks the page in front. Its size hints are
// Qt's, of the largest page, so that a window does not jump as it is switched.
class qtkit_tabs : public QTabWidget {
public:
	explicit qtkit_tabs(QWidget *parent = nullptr);
	bool hasHeightForWidth() const override;
	int heightForWidth(int width) const override;

private:
	const QStackedWidget *m_stack;
};

// `window` with its top left corner at `at`, the pointer say, or as near as
// has all of it, frame and all, on the screen there; larger than the screen,
// its top left corner is what shows. Qt does this for a menu and for nothing
// else.
void qtkit_place_window(QWidget *window, const QPoint &at);
// The same for one that has grown where it stands, on the screen it is on.
void qtkit_keep_on_screen(QWidget *window);

// On a phone, where qtkit_in_window() is on, a dialog that asks for more than
// two thirds of the screen, across or down, is given all of it. Qt leaves each
// at its own size there, and one laid out for a desktop had its buttons off
// the edge. A question of a line or two stays as small as it is, and on a
// tablet most do. Every dialog there will be; one shown full already, and one
// with the property `qtkit_own_size`, is let be. Its title and an arrow to close
// it by are put over it, as Android draws neither; not where it has no title, no
// layout or a menu bar, nor with the property `qtkit_own_heading`.
void qtkit_fill_screen_by_dialogs(QApplication &application);

// That heading by itself, for a dialog that is no window but a page in one,
// which the above leaves alone. Null, with nothing done, where there would be
// none, or there is one.
QWidget *qtkit_give_heading(QDialog *dialog);

// `part`, a heading, a row of tabs or a footer round a form, is gone while the
// phone's keyboard is up for a field that is not in it, and back as the keyboard
// goes. With adjustResize the window is made as low as the keyboard leaves, and
// such parts keep their height: on a phone on its side there was nothing left of
// the form that was written in. For what can be done without while typing, which
// only the program knows. While it is away the program hides it by deleting it or
// not at all: it is shown again whatever is said meanwhile.
void qtkit_make_way(QWidget *part);

// `window` opens where and as large as it was left, with each QSplitter in it that
// has an object name; called with all of them there and before it is shown. The
// program keeps the bytes: `load` gives what `save` was given for a name, which
// is "window" or a splitter's, and nothing the first time. Saved half a second
// after a change, so that a program that is killed has it too, and as the
// window closes or the program ends; and nothing where nothing was changed. On
// a phone the splitters alone, as Android has the window's place.
void qtkit_keep_window(QWidget *window, std::function<QByteArray(const QString &name)> load,
                       std::function<void(const QString &name, const QByteArray &bytes)> save);

// Elsewhere a window opens no larger than its screen leaves, its title bar
// counted: a fixed 900 by 600, or a dialog as large as all that is in it, had
// its buttons below the edge of a small screen, or of one scaled to twice. No
// smaller than its least size. Every window with a frame, each time it is shown,
// but one with the property `qtkit_own_size`.
void qtkit_fit_windows_to_screen(QApplication &application);

// A form that scrolls where the screen is too small for it, and nowhere else.
// QScrollArea asks for 36 letters by 24 at the most, whatever is in it, so a
// dialog round a form opened with its fields cut off and two scroll bars.
// This asks for all of it, up to where the window round it is nine tenths of
// the screen: what stands over and under it in box layouts, a note and a row
// of buttons, is counted, and in any other layout the window has to bound
// itself. Qt opens a window by itself at two thirds of the screen at the most,
// and one resized to its sizeHint() before it is shown gets the rest. For the
// least a window may be, ask its layout for minimumHeightForWidth(): its
// heightForWidth() is the whole form's. Resizable from the start, and no frame;
// the first field has the focus and not the area, and the one written in stays
// in sight as the window is made lower.
class qtkit_form_area : public QScrollArea {
public:
	explicit qtkit_form_area(QWidget *form = nullptr, QWidget *parent = nullptr);
	QSize sizeHint() const override;

protected:
	bool event(QEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;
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

// A part of a page under a heading that opens and closes it, closed until
// asked: what most people never set does not take the page from what they do.
class qtkit_fold : public QWidget {
	Q_OBJECT

public:
	explicit qtkit_fold(const QString &title, QWidget *parent = nullptr);

	// Where its rows go.
	QVBoxLayout *body() const { return m_rows; }
	bool is_open() const;
	void set_open(bool open);

Q_SIGNALS:
	void toggled(bool open);

private:
	QToolButton *m_heading;
	QWidget *m_body;
	QVBoxLayout *m_rows;
};

// For a test: what in `view`, shown at a desktop's size under a mouse, is
// taller or wider than the desktop's own programs have it, a sentence each.
// A label with nothing to say that keeps a line, table rows taller than their
// text, a button stretched past its words or of a finger's height, and a box
// inside another that has the page's margin again. A widget with the property
// `qtkit_roomy` is meant to be, and passed over with what is in it.
QStringList qtkit_not_compact(QWidget *view, const QSize &size = QSize(900, 680));

#endif
