// qtkit_full_screen.cpp -- see include/qtkit/qtkit_full_screen.h.

#include "qtkit/qtkit_full_screen.h"

#include <QBasicTimer>
#include <QEvent>
#include <QGuiApplication>
#include <QLoggingCategory>
#include <QPointer>
#include <QScreen>
#include <QTimer>
#include <QTimerEvent>
#include <QWidget>
#include <QWindow>

namespace {

Q_LOGGING_CATEGORY(screen_log, "qtkit.full_screen", QtInfoMsg)

class screen_filler : public QObject {
public:
	explicit screen_filler(QWidget *window) : QObject(window), m_window(window)
	{
		setObjectName(name());
		window->installEventFilter(this);
	}

	static QString name() { return QStringLiteral("qtkit_screen_filler"); }

	static screen_filler *of(const QWidget *window)
	{
		return static_cast<screen_filler *>(window->findChild<QObject *>(name(), Qt::FindDirectChildrenOnly));
	}

	bool fills() const { return m_fills; }

	void fill(QScreen *screen)
	{
		// Still on its way to the last one it is as it was before that.
		if (!m_moving && !m_window->isFullScreen()) {
			m_home = m_window->screen();
			m_maximized = m_window->isMaximized();
			// Maximized a second time, Qt may have the large size as the usual
			// one too; what was noted the first time holds then.
			const QRect usual = m_window->normalGeometry();
			if (!m_maximized)
				m_back = m_window->geometry();
			else if (m_back.isNull() || usual != m_window->geometry())
				m_back = usual;
			m_fills = true;
			m_moved = false;
		}
		if (screen && (screen != m_window->screen() || !m_window->isVisible())) {
			qCDebug(screen_log, "%s fills the screen %s", m_window->metaObject()->className(), qPrintable(screen->name()));
			m_moved = m_fills;
			m_moving = true;
			go_to(screen);
		}
		// What the window system says of the steps comes later, as if the window
		// had left; twin's word of one that was maximized does so in place too.
		m_moving = true;
		m_steps.start(k_settled_ms, this);
		m_window->showFullScreen();
	}

protected:
	bool eventFilter(QObject *, QEvent *event) override
	{
		if (event->type() == QEvent::WindowStateChange)
			look();
		return false;
	}

	void timerEvent(QTimerEvent *event) override
	{
		if (event->timerId() != m_steps.timerId())
			return QObject::timerEvent(event);
		m_steps.stop();
		// Full screen is asked of the window manager, and with none it is as
		// large as it was sent. By the QWindow, as a QWidget given a place is no
		// longer a full screen.
		if (m_window->isFullScreen() && m_window->size() != m_window->screen()->size())
			m_window->windowHandle()->setGeometry(m_window->screen()->geometry());
		m_moving = false;
		look();
	}

private:
	static constexpr int k_settled_ms = 150;

	void look()
	{
		if (!m_fills || m_moving || m_window->isFullScreen())
			return;
		m_fills = false;
		go_back();
		// And again once the window system has made it a window, which it does in
		// its own time and where the full screen was; what was asked before that
		// it may have undone (twin, of maximized). Twice, for a slow one.
		if (m_moved || m_maximized) {
			QTimer::singleShot(k_settled_ms, this, &screen_filler::go_back);
			QTimer::singleShot(3 * k_settled_ms, this, &screen_filler::go_back);
		}
	}

	void go_to(QScreen *screen)
	{
		// A window manager leaves one where it fills a screen, maximized too.
		const Qt::WindowStates large = Qt::WindowFullScreen | Qt::WindowMaximized;
		if (m_window->windowState() & large)
			m_window->setWindowState(m_window->windowState() & ~large);
		// Well within it: the frame round one as large as the screen would be
		// on the next, and the window manager is who says which it fills.
		QRect within(QPoint(), m_back.size().boundedTo(screen->size() / 2));
		within.moveCenter(screen->geometry().center());
		put(screen, within);
	}

	void put(QScreen *screen, const QRect &where)
	{
		// The screen by itself too: it does not follow the place everywhere.
		m_window->winId();
		if (m_window->windowHandle())
			m_window->windowHandle()->setScreen(screen);
		m_window->setGeometry(where);
	}

	void go_back()
	{
		if (m_fills || m_window->isFullScreen())
			return;
		// Somebody has maximized it since, and it is theirs.
		if (m_window->isMaximized() && !m_maximized)
			return;
		// On its own screen the window manager knows the rest, and given a
		// place first twin leaves it small.
		if (m_moved && !is_home())
			go_home();
		if (m_maximized)
			m_window->setWindowState(m_window->windowState() | Qt::WindowMaximized);
	}

	bool is_home() const
	{
		return m_window->screen() == m_home &&
		       (m_maximized ? m_window->isMaximized() : m_window->geometry() == m_back);
	}

	void go_home()
	{
		// Maximized elsewhere it would stay there.
		if (m_window->isMaximized())
			m_window->setWindowState(m_window->windowState() & ~Qt::WindowMaximized);
		QScreen *home = m_home;
		QRect back = m_back;
		if (!home) {
			home = m_window->screen();
			back.moveCenter(home->availableGeometry().center());
			qCInfo(screen_log, "the screen that %s was on is gone; it is put on %s", m_window->metaObject()->className(),
			       qPrintable(home->name()));
		}
		put(home, back);
	}

	QWidget *m_window;
	QPointer<QScreen> m_home;
	QRect m_back;
	bool m_fills = false;
	bool m_maximized = false; // before
	bool m_moved = false;     // given the screen's own place and size
	bool m_moving = false;    // by us, and not to be put back for it
	QBasicTimer m_steps;
};

}

void qtkit_fill_screen(QWidget *window, QScreen *screen)
{
	screen_filler *filler = screen_filler::of(window);
	if (!filler)
		filler = new screen_filler(window);
	filler->fill(screen);
}

bool qtkit_fills_screen(const QWidget *window)
{
	const screen_filler *filler = screen_filler::of(window);
	return filler && filler->fills() && window->isFullScreen();
}

QScreen *qtkit_other_screen(const QWidget *window)
{
	for (QScreen *screen : QGuiApplication::screens())
		if (screen != window->screen())
			return screen;
	return nullptr;
}
