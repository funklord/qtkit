// qtkit_notice.h -- a line over a page saying what happened, or asking, in
// place of a message box (project.md, *The notice bar*).

#ifndef QTKIT_NOTICE_H
#define QTKIT_NOTICE_H

#include <QFrame>
#include <QList>
#include <QPointer>
#include <QString>

#include <functional>

class QBoxLayout;
class QPushButton;
class qtkit_flow_layout;
class qtkit_wrapping_label;

struct qtkit_notice_action {
	QString words;
	std::function<void()> act;
};

// Hidden until it has something to say, and one thing at a time: what is
// said next replaces it. Dismiss is always there, and is the No of a
// question. One line where the text and the buttons fit on one; else the text
// has the width to itself and the buttons go under it, as many to a line as
// fit, so it is as narrow as a phone.
class qtkit_notice_bar : public QFrame {
	Q_OBJECT

public:
	explicit qtkit_notice_bar(QWidget *parent = nullptr);

	// What an act came to, or why it failed. Empty clears it.
	void say(const QString &text);
	// The same from a page's own refresh, which clears what a refresh said
	// and nothing else: the answer to what a person did stays for them to
	// read, where a poll a second later had taken it away. It is back once a
	// refresh that failed over it succeeds; and a question is not taken away
	// by one, which is said when that is answered.
	void say_from_refresh(const QString &text);
	// A question, or an offer: each action is a button, and the confirming
	// one says what it does.
	void offer(const QString &text, const QList<qtkit_notice_action> &actions);
	void clear();

	QString text() const;
	bool offering() const { return !m_actions.isEmpty(); }
	QSize minimumSizeHint() const override;

Q_SIGNALS:
	// Something was said of what a person did: for a log. Not a refresh's
	// words, nor an offer.
	void said(const QString &text);

protected:
	bool event(QEvent *event) override;

private:
	void settle();
	void give_focus_back(bool whole);
	void show_text(const QString &text, const QList<qtkit_notice_action> &actions, bool refresh,
	               bool aloud = true);

	QBoxLayout *m_layout = nullptr;
	qtkit_wrapping_label *m_text;
	QWidget *m_buttons_row;
	qtkit_flow_layout *m_row;
	QPushButton *m_dismiss;
	QList<QPushButton *> m_buttons;
	QList<qtkit_notice_action> m_actions;
	QPointer<QWidget> m_came_from; // had the focus before a button here
	bool m_refresh = false;
	QString m_answer; // what a refresh's words are over
	QString m_behind; // a refresh's, for when the question is gone
};

#endif
