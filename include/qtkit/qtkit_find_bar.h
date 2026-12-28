// qtkit_find_bar.h -- the strip for finding something in what is shown
// (project.md, *Finding*). It knows nothing of what is searched: it says what
// was typed and which way to go, and is told how many there are.

#ifndef QTKIT_FIND_BAR_H
#define QTKIT_FIND_BAR_H

#include <QWidget>

class QLabel;
class QLineEdit;
class QToolButton;

// Hidden until begin(). Typing searches anew; Return goes on, Shift+Return
// back, as the two buttons do; Escape closes it.
class qtkit_find_bar : public QWidget {
	Q_OBJECT

public:
	explicit qtkit_find_bar(QWidget *parent = nullptr);

	// Shown, with the keyboard, what was last looked for chosen, to be typed
	// over, and looked for again. For the program's find key.
	void begin();

	QString text() const;

	// A button for capitals to count, where what is searched can tell.
	void offer_case();
	bool case_matters() const;

	// The one gone to, from 1, of how many. Nothing is said where nothing is
	// typed, and "No matches" where there are none.
	void set_result(int current, int total);
	// For a page of which nothing is known yet: the last one's count is not it.
	void clear_result();

	// Hidden, and dismissed() said: by Escape, its own button, and Back where
	// qtkit_back_key is there to ask.
	void dismiss();

Q_SIGNALS:
	// `anew` where the words or the capitals changed: from where one stands,
	// and not on to the next. Empty words are to show nothing found.
	void search(const QString &text, bool forward, bool anew);
	// Closed by the person, and hidden already: give the keyboard back.
	void dismissed();

protected:
	void keyPressEvent(QKeyEvent *event) override;
	void changeEvent(QEvent *event) override;

private:
	void fit_finger();
	void fit_count();
	void go(bool forward);

	QLineEdit *m_field;
	QToolButton *m_case;
	QLabel *m_count;
};

#endif
