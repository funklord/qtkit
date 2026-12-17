// qtkit_surface_guard.cpp -- see include/qtkit/qtkit_surface_guard.h.

#include "qtkit/qtkit_surface_guard.h"

#include <QApplication>

#ifdef Q_OS_ANDROID

#include <QAccessible>
#include <QElapsedTimer>
#include <QEvent>
#include <QLoggingCategory>
#include <QOpenGLContext>
#include <QPointer>
#include <QSemaphore>
#include <QSet>
#include <QThread>
#include <QWindow>

#include <QtCore/private/qjnihelpers_p.h>

#include <memory>

namespace {

Q_LOGGING_CATEGORY(surface_log, "qtkit.surface", QtInfoMsg)

// Past the first two the surface is left to Qt, as it was before this.
constexpr int k_queries_ms = 2000; // for queries under way to be answered
constexpr int k_arrive_ms = 1000;  // for Android's thread to come
// Android's thread is held for this after being told to go on: the surface
// takes the lock meanwhile.
constexpr int k_hold_ms = 50;

struct meeting {
	QSemaphore arrived;
	QSemaphore go;
};

// Qt 6.12 makes a window's surface at its first drawing, and aborts where an
// accessibility query is under way at that moment: both want the one lock
// that keeps its thread and Android's from waiting for each other. TalkBack
// asks about a window just as it comes up.
//
// So the surface is made here first, at a moment chosen for it: the queries
// under way answered, Android's thread held so that no other begins, and the
// surface asked for then.
class surface_guard : public QObject {
public:
	explicit surface_guard(QObject *application) : QObject(application) { application->installEventFilter(this); }

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (!watched->isWindowType())
			return false;
		QWindow *window = static_cast<QWindow *>(watched);
		if (event->type() == QEvent::Hide || event->type() == QEvent::PlatformSurface) {
			// Its surface goes with it; shown again, it is made again.
			m_made.remove(watched);
		} else if (event->type() == QEvent::Expose && !m_making && QAccessible::isActive() &&
		           window->isTopLevel() && window->isVisible() && !m_made.contains(watched)) {
			m_making = true;
			m_made.insert(watched);
			make_surface(window);
			m_making = false;
		}
		return false;
	}

private:
	static void make_surface(QWindow *window)
	{
		const QPointer<QWindow> still(window);
		// The lock, which a query holds while Android's thread waits for this
		// one to answer it. The answer is a call queued to this thread, so
		// those are run until the lock is free; this is called from the event
		// loop, which would have run them next.
		QElapsedTimer waited;
		waited.start();
		bool held = QtAndroidPrivate::acquireAndroidDeadlockProtector();
		while (!held && waited.elapsed() < k_queries_ms) {
			QCoreApplication::sendPostedEvents(nullptr, QEvent::MetaCall);
			QThread::usleep(200);
			held = QtAndroidPrivate::acquireAndroidDeadlockProtector();
		}
		if (!held) {
			qCWarning(surface_log, "a window's surface is left to Qt, which may end the program: an "
			          "accessibility query kept the lock for %lld ms", waited.elapsed());
			return;
		}
		if (!still) {
			QtAndroidPrivate::releaseAndroidDeadlockProtector();
			qCDebug(surface_log, "a window went while the queries before its surface were answered");
			return;
		}

		// Android's thread brought here and held. Queries begun while the lock
		// is ours are refused at once rather than waiting, so it does come.
		// Shared, since it may arrive after this has given up on it.
		const auto met = std::make_shared<meeting>();
		QNativeInterface::QAndroidApplication::runOnAndroidMainThread([met] {
			met->arrived.release();
			if (met->go.tryAcquire(1, k_arrive_ms))
				QThread::msleep(k_hold_ms);
		});
		const bool here = met->arrived.tryAcquire(1, k_arrive_ms);

		// As the window's own drawing will ask for it (QRhiGles2's format),
		// since the surface is kept and has to fit.
		QSurfaceFormat format = window->requestedFormat();
		if (format.depthBufferSize() < 0)
			format.setDepthBufferSize(24);
		if (format.stencilBufferSize() < 0)
			format.setStencilBufferSize(8);
		QOpenGLContext context;
		context.setFormat(format);
		const bool created = context.create();

		QtAndroidPrivate::releaseAndroidDeadlockProtector();
		met->go.release();
		const bool made = created && window->supportsOpenGL() && context.makeCurrent(window);
		if (made)
			context.doneCurrent();
		qCDebug(surface_log, "the surface of %s %s after %lld ms, Android's thread %s",
		        qPrintable(window->objectName()), made ? "made" : "left to Qt", waited.elapsed(),
		        here ? "held" : "not come");
	}

	QSet<QObject *> m_made; // windows whose surface was made, until hidden
	bool m_making = false;
};

}

void qtkit_guard_surfaces(QApplication &application)
{
	new surface_guard(&application);
}

#else

void qtkit_guard_surfaces(QApplication &) {}

#endif
