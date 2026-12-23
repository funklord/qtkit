// qtkit_wait_bar.cpp -- see include/qtkit/qtkit_wait_bar.h.

#include "qtkit/qtkit_wait_bar.h"

#include <QTimer>

#include <limits>

qtkit_wait_bar::qtkit_wait_bar(QWidget *parent) : QProgressBar(parent), m_tick(new QTimer(this))
{
	setTextVisible(false);
	setAccessibleName(tr("Waiting"));
	setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
	m_tick->setInterval(250);
	connect(m_tick, &QTimer::timeout, this, &qtkit_wait_bar::tick);
	hide();
}

QSize qtkit_wait_bar::sizeHint() const
{
	return QSize(QProgressBar::sizeHint().width(), fontMetrics().height());
}

QSize qtkit_wait_bar::minimumSizeHint() const
{
	return QSize(QProgressBar::minimumSizeHint().width(), fontMetrics().height());
}

// The range is given only where it is another: given anew, a bar that moves
// starts again from its end, and one told so with every file stands still.
void qtkit_wait_bar::begin(int most, int value)
{
	if (minimum() != 0 || maximum() != most)
		setRange(0, most);
	if (most > 0)
		setValue(value);
	show();
}

void qtkit_wait_bar::busy()
{
	m_tick->stop();
	begin(0, 0);
}

void qtkit_wait_bar::counted(qint64 done, qint64 total)
{
	m_tick->stop();
	if (total <= 0) {
		begin(0, 0);
		return;
	}
	done = qBound(qint64(0), done, total);
	if (total > std::numeric_limits<int>::max()) {
		constexpr int parts = 10000;
		begin(parts, int(double(done) / double(total) * parts));
	} else {
		begin(int(total), int(done));
	}
}

void qtkit_wait_bar::timed(int expected_ms)
{
	if (expected_ms <= 0) {
		busy();
		return;
	}
	m_expected = expected_ms;
	m_since.start();
	begin(expected_ms, 0);
	m_tick->start();
}

void qtkit_wait_bar::tick()
{
	const qint64 gone = m_since.elapsed();
	if (gone >= m_expected)
		busy();
	else
		setValue(int(gone));
}

void qtkit_wait_bar::done()
{
	m_tick->stop();
	hide();
}

void qtkit_wait_bar::follow(const QString &status)
{
	const QString said = status.trimmed();
	if (said.endsWith(QChar(0x2026)) || said.endsWith(QLatin1String("...")))
		busy();
	else
		done();
}
