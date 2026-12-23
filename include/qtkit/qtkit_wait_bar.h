// qtkit_wait_bar.h -- a bar wherever a person may wait (project.md,
// *Waiting*).

#ifndef QTKIT_WAIT_BAR_H
#define QTKIT_WAIT_BAR_H

#include <QElapsedTimer>
#include <QProgressBar>

class QTimer;

// Hidden while nothing is coming; moving where nothing can be counted;
// counted where something can. No words on it: what is waited for is said
// beside it. Called from the window's own thread, as any widget is.
class qtkit_wait_bar : public QProgressBar {
	Q_OBJECT

public:
	explicit qtkit_wait_bar(QWidget *parent = nullptr);

	// Moving: there is nothing to count.
	void busy();
	// `done` of `total`, and moving where `total` is not known, 0 or less.
	// Any size: a file's bytes are scaled to what a bar can hold.
	void counted(qint64 done, qint64 total);
	// Filling as the time expected goes by, and moving once it is past: an
	// estimate overrun says no more of how much is left.
	void timed(int expected_ms);
	// Nothing is coming any more: hidden.
	void done();

	// Moving while `status` ends in an ellipsis, as "Asking..." does, and
	// hidden otherwise: for a window whose status line says when it waits
	// already. To be connected to QStatusBar::messageChanged(), say.
	void follow(const QString &status);

	// A line of text high, where a style leaves room for words it has not.
	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

private:
	void tick();
	void begin(int most, int value);

	QTimer *m_tick;
	QElapsedTimer m_since;
	int m_expected = 0;
};

#endif
