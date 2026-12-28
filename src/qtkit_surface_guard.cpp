// qtkit_surface_guard.cpp -- see include/qtkit/qtkit_surface_guard.h.

#include "qtkit/qtkit_surface_guard.h"
#include "qtkit_once.h"

#include <QApplication>

#ifdef Q_OS_ANDROID

#include <QAccessible>
#include <QElapsedTimer>
#include <QEvent>
#include <QInputMethod>
#include <QInputMethodQueryEvent>
#include <QJniEnvironment>
#include <QJniObject>
#include <QList>
#include <QLoggingCategory>
#include <QMenu>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QPointer>
#include <QSemaphore>
#include <QSet>
#include <QThread>
#include <QTimer>
#include <QWindow>

#include <QtCore/private/qjnihelpers_p.h>
#include <QtGui/private/qguiapplication_p.h>
#include <qpa/qplatforminputcontext.h>
#include <qpa/qplatformintegration.h>

#include <memory>
#include <typeinfo>
#include <utility>

namespace {

Q_LOGGING_CATEGORY(surface_log, "qtkit.surface", QtInfoMsg)

// Past the first two the surface is left to Qt, as it was before this.
constexpr int k_queries_ms = 2000; // for queries under way to be answered
constexpr int k_arrive_ms = 1000;  // for Android's thread to come
// Android's thread is held for this after being told to go on: the surface
// takes the lock meanwhile.
constexpr int k_hold_ms = 50;
constexpr int k_settled_ms = 300; // after a window came or went
// The keyboard goes on asking for so long after its field has lost the focus.
constexpr int k_keyboard_ms = 5000;
constexpr int k_android_content = 0x01020002; // android.R.id.content

struct meeting {
	QSemaphore arrived;
	QSemaphore go;
};

// Qt 6.12 makes a window's surface at its first drawing, and aborts where a
// query of Android's is under way at that moment: both want the one lock
// that keeps its thread and Android's from waiting for each other. TalkBack
// asks about a window just as it comes up; and the keyboard asks what is round
// the caret, and is still at it when a button beside the field opens a dialog.
//
// So the surface is made here first, at a moment chosen for it: the queries
// under way answered, Android's thread held so that no other begins, and the
// surface asked for then.
//
// And what is in the windows is kept within a reader's reach afterwards,
// which Qt loses in three ways; each is told of where it is mended.
class surface_guard : public QObject {
public:
	explicit surface_guard(QObject *application) : QObject(application)
	{
		application->installEventFilter(this);
		m_settled.setSingleShot(true);
		m_settled.setInterval(k_settled_ms);
		connect(&m_settled, &QTimer::timeout, this, [this] { count_a_surface(); });
		// Qt destroys every window's surface as the program is put behind,
		// and makes it anew, as the first time, when it comes back.
		connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this] {
			m_away = behind();
			if (m_away)
				m_made.clear();
		});
		connect(qGuiApp, &QGuiApplication::focusObjectChanged, this, [this](QObject *now) {
			if (std::exchange(m_in_field, takes_text(now)))
				m_field_left.start();
		});
		m_in_field = takes_text(QGuiApplication::focusObject());
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::Show && QAccessible::isActive())
			if (const QMenu *menu = qobject_cast<QMenu *>(watched))
				own_the_entries(menu);
		if (!watched->isWindowType())
			return false;
		QWindow *window = static_cast<QWindow *>(watched);
		if (window == m_dot)
			return false;
		if (event->type() == QEvent::Hide || event->type() == QEvent::PlatformSurface) {
			// Its surface goes with it; shown again, it is made again.
			if (m_made.remove(watched) && QAccessible::isActive())
				m_settled.start();
		} else if (event->type() == QEvent::Expose && !m_making && !(m_away && behind()) &&
		           asked_about() &&
		           window->isTopLevel() && window->isVisible() && !m_made.contains(watched)) {
			m_made.insert(watched);
			make_surface(window);
			if (QAccessible::isActive()) {
				lift_the_reader();
				m_settled.start();
			}
		}
		return false;
	}

private:
	static bool takes_text(QObject *object)
	{
		if (!object)
			return false;
		QInputMethodQueryEvent asked(Qt::ImEnabled);
		QCoreApplication::sendEvent(object, &asked);
		return asked.value(Qt::ImEnabled).toBool();
	}

	// Whether Android may be asking this program something: a reader at any
	// time, the keyboard while there is a field for it and a while after.
	bool asked_about() const
	{
		return QAccessible::isActive() || m_in_field || QGuiApplication::inputMethod()->isVisible() ||
		       (m_field_left.isValid() && m_field_left.elapsed() < k_keyboard_ms);
	}

	static bool behind() { return QGuiApplication::applicationState() <= Qt::ApplicationHidden; }

	void make_surface(QWindow *window)
	{
		m_making = true;
		surface_of(window);
		m_making = false;
	}

	void surface_of(QWindow *window)
	{
		const QPointer<QWindow> still(window);
		// The lock, which a query holds while Android's thread waits for this
		// one to answer it. The answer is a call queued to this thread, so
		// those are run until the lock is free. Those alone: another queued
		// call may open a dialog and wait in it, as the password prompt of a
		// link did, whose window then came up in here, unguarded, and ended
		// the program (beerssh, 2026-12-17).
		QElapsedTimer waited;
		waited.start();
		bool held = QtAndroidPrivate::acquireAndroidDeadlockProtector();
		while (!held && waited.elapsed() < k_queries_ms) {
			answer_queries();
			QThread::usleep(200);
			held = QtAndroidPrivate::acquireAndroidDeadlockProtector();
		}
		if (!held) {
			qCWarning(surface_log, "a window's surface is left to Qt, which may end the program: a "
			          "query of Android's kept the lock for %lld ms", waited.elapsed());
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
		if (made) {
			if (window == m_dot) {
				// Nothing to see of it.
				context.functions()->glClearColor(0, 0, 0, 0);
				context.functions()->glClear(GL_COLOR_BUFFER_BIT);
				context.swapBuffers(window);
			}
			context.doneCurrent();
		}
		qCDebug(surface_log, "the surface of %s %s after %lld ms, Android's thread %s",
		        qPrintable(window->objectName()), made ? "made" : "left to Qt", waited.elapsed(),
		        here ? "held" : "not come");
	}

	// The two that Qt has Android's thread wait for with the lock held: what
	// a reader asks, which goes to a bare QObject under the application, and
	// what the keyboard asks. By the type itself: a filter of qtkit's or of a
	// program's, with no Q_OBJECT, has the meta object of a bare one, and what it
	// had put off until a menu was up was run while the menu came up.
	static void answer_queries()
	{
		// Found first: a reader's double tap is one of them, and what it does may
		// give the application another child.
		QList<QPointer<QObject>> bare;
		for (QObject *child : QCoreApplication::instance()->children())
			if (typeid(*child) == typeid(QObject))
				bare << child;
		for (const QPointer<QObject> &child : std::as_const(bare))
			if (child)
				QCoreApplication::sendPostedEvents(child, QEvent::MetaCall);
		const QPlatformIntegration *platform = QGuiApplicationPrivate::platformIntegration();
		if (QPlatformInputContext *keyboard = platform ? platform->inputContext() : nullptr)
			QCoreApplication::sendPostedEvents(keyboard, QEvent::MetaCall);
	}

	// An entry belongs, for Qt, to the first menu it was asked about in, and
	// shown in another it was called invisible. Such a one is forgotten as
	// the menu opens.
	static void own_the_entries(const QMenu *menu)
	{
		for (QAction *entry : menu->actions()) {
			QAccessibleInterface *known = QAccessible::queryAccessibleInterface(entry);
			if (!known)
				continue;
			const QAccessibleInterface *owner = known->parent();
			if (!owner || owner->object() != menu)
				QAccessible::deleteAccessibleInterface(QAccessible::uniqueId(known));
		}
	}

	// Qt's view for a reader lies over the windows there were when it was
	// made and under each later one, so that a finger on a dialog's button
	// found one nameless window. To the top again with it.
	static void lift_the_reader()
	{
		QNativeInterface::QAndroidApplication::runOnAndroidMainThread([] {
			QJniEnvironment env;
			const jclass group_class = env.findClass("android/view/ViewGroup");
			const QJniObject activity = QNativeInterface::QAndroidApplication::context();
			const QJniObject host = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
			if (!host.isValid() || !group_class)
				return;
			// The one plain View among Qt's windows, which are groups of views;
			// theirs is the only layout under the activity's content.
			QJniObject group = host.callObjectMethod("getDecorView", "()Landroid/view/View;")
			                       .callObjectMethod("findViewById", "(I)Landroid/view/View;",
			                                         jint(k_android_content));
			for (int depth = 0; depth < 3 && group.isValid(); ++depth) {
				const jint count = group.callMethod<jint>("getChildCount");
				QJniObject within;
				for (jint i = 0; i < count; ++i) {
					const QJniObject view =
					    group.callObjectMethod("getChildAt", "(I)Landroid/view/View;", i);
					if (env->IsInstanceOf(view.object(), group_class)) {
						if (!within.isValid())
							within = view;
						continue;
					}
					const QString name = view.callObjectMethod("getClass", "()Ljava/lang/Class;")
					                         .callObjectMethod<jstring>("getName")
					                         .toString();
					if (name != QLatin1String("android.view.View"))
						continue;
					if (i != count - 1)
						view.callMethod<void>("bringToFront");
					qCDebug(surface_log, "Qt's view for a screen reader was %d of %d", int(i), int(count));
					return;
				}
				group = within;
			}
			qCWarning(surface_log, "Qt's view for a screen reader was not found; what is in a second "
			          "window may not be read");
		});
	}

	// Qt answers a reader only while it counts a surface, and counts one too
	// few: clearSurface() takes one off whether or not there was any, and is
	// called before each is made, so the count never passes 1 and the first
	// window closed leaves 0, with the one behind it in plain sight and
	// every control in it gone for TalkBack. Making a surface always ends at
	// 1, so once windows have settled a dot of a child window has its own
	// made anew.
	void count_a_surface()
	{
		if (!QAccessible::isActive() || QGuiApplication::applicationState() != Qt::ApplicationActive)
			return;
		if (m_making) {
			m_settled.start();
			return;
		}
		QWindow *home = nullptr;
		for (QWindow *window : QGuiApplication::topLevelWindows())
			if (window->isVisible() && window->type() == Qt::Window && m_made.contains(window))
				home = window;
		if (!home)
			return;
		// A child, since it takes neither the focus nor a place among the
		// windows, and Qt tells a reader of the focused window's controls.
		delete m_dot;
		m_dot = new QWindow(home);
		m_dot->setObjectName(QStringLiteral("qtkit_surface_dot"));
		m_dot->setSurfaceType(QSurface::OpenGLSurface);
		m_dot->setFlags(Qt::WindowTransparentForInput | Qt::WindowDoesNotAcceptFocus);
		QSurfaceFormat format = m_dot->requestedFormat();
		format.setAlphaBufferSize(8);
		m_dot->setFormat(format);
		m_dot->setGeometry(0, 0, 1, 1);
		m_dot->show();
		make_surface(m_dot);
	}

	QSet<QObject *> m_made; // windows whose surface was made, until hidden
	bool m_making = false;
	// Put behind, which is not to be taken for the state it starts in.
	bool m_away = false;
	bool m_in_field = false; // the focus
	QElapsedTimer m_field_left;
	QTimer m_settled;
	QPointer<QWindow> m_dot;
};

}

void qtkit_guard_surfaces(QApplication &application)
{
	if (qtkit_once(application, "qtkit_guard_surfaces"))
		new surface_guard(&application);
}

#else

void qtkit_guard_surfaces(QApplication &) {}

#endif
