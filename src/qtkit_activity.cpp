// qtkit_activity.cpp -- see include/qtkit/qtkit_activity.h.

#include "qtkit/qtkit_activity.h"
#include "qtkit_once.h"

#include <QApplication>
#include <QString>

#ifdef Q_OS_ANDROID

#include <QJniEnvironment>
#include <QJniObject>
#include <QLoggingCategory>
#include <QScreen>
#include <QWindow>

#include <QtGui/private/qhighdpiscaling_p.h>
#include <qpa/qplatformscreen.h>
#include <qpa/qplatformwindow.h>
#include <qpa/qwindowsysteminterface.h>

#include <iterator>

namespace {

Q_LOGGING_CATEGORY(activity_log, "qtkit.activity", QtInfoMsg)

// android/qtkit_activity.java, in the package by qtkit.pri.
constexpr char java_class[] = "org/qtproject/qt/android/qtkit_activity";

// A screen's scale as a number of its own, set on Qt's thread alone. Qt works
// it out from the density each time it needs it, and that is a plain variable
// Android's thread writes as a display changes. Qt needs it several times in
// one paint, and at a monitor's scale, often just 1, it paints without a
// scaled surface: changed in between, it painted into nothing and crashed in
// QBackingStore::endPaint, one trip to a monitor in three (beerssh,
// 2026-12-11). A factor set for the screen goes before the density.
void pin_scale(QScreen *screen)
{
	const QPlatformScreen *handle = screen->handle();
	if (!handle)
		return;
	const qreal scale = handle->logicalDpi().first / handle->logicalBaseDpi().first;
	// Factors are not looked at until one that is not 1 has been set, which a
	// program started on a monitor would never do.
	static bool looked_at = false;
	if (!looked_at && qFuzzyCompare(scale, qreal(1)))
		QHighDpiScaling::setScreenFactor(screen, 2);
	looked_at = true;
	QHighDpiScaling::setScreenFactor(screen, scale);
}

void read_scale()
{
	QJniObject::callStaticMethod<void>(java_class, "read_scale", "()V");
	QJniEnvironment env;
	if (env.checkAndClearExceptions()) {
		qCWarning(activity_log, "the display's new scale could not be read; the old one is kept");
		return;
	}
	for (QScreen *screen : QGuiApplication::screens()) {
		const QPlatformScreen *handle = screen->handle();
		if (!handle)
			continue;
		pin_scale(screen);
		const QDpi dpi = handle->logicalDpi();
		qCInfo(activity_log, "the display's scale changed: %s is drawn at %g dots to the inch",
		       qPrintable(screen->name()), dpi.first);
		QWindowSystemInterface::handleScreenLogicalDotsPerInchChange(screen, dpi.first, dpi.second);
	}
	QWindowSystemInterface::flushWindowSystemEvents();
	// As many pixels as before, which is another size in the new scale.
	for (QWindow *window : QGuiApplication::topLevelWindows())
		if (window->handle())
			QWindowSystemInterface::handleGeometryChange(window, window->handle()->geometry());
}

// On Android's thread.
void scale_changed(JNIEnv *, jclass)
{
	if (qApp)
		QMetaObject::invokeMethod(qApp, read_scale, Qt::QueuedConnection);
}

// On a thread of Android's or the watch's, which goes on.
void ask(JNIEnv *, jclass, jint number)
{
	if (qApp)
		QMetaObject::invokeMethod(qApp, [number] { QJniObject::callStaticMethod<void>(java_class, "answered", "(I)V", number); },
		                          Qt::QueuedConnection);
}

// On Android's thread, which goes on.
void bars_wanted(JNIEnv *, jclass)
{
	if (!qApp)
		return;
	QMetaObject::invokeMethod(qApp, [] {
		bool under = false;
		for (const QWindow *window : QGuiApplication::topLevelWindows()) {
			if (!window->isVisible())
				continue;
			if (window->windowStates().testFlag(Qt::WindowFullScreen))
				return;
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
			under = under || window->flags().testFlag(Qt::ExpandedClientAreaHint);
#endif
		}
		QJniObject::callStaticMethod<void>(java_class, "show_bars", "(Z)V", jboolean(under));
	}, Qt::QueuedConnection);
}

bool hear_asking()
{
	const JNINativeMethod methods[] = { { "ask", "(I)V", reinterpret_cast<void *>(ask) } };
	return QJniEnvironment().registerNativeMethods(java_class, methods, int(std::size(methods)));
}

bool java_says(const char *what)
{
	QJniEnvironment env;
	const bool done = env.findClass(java_class) && QJniObject::callStaticMethod<jboolean>(java_class, what, "()Z");
	if (env.checkAndClearExceptions() || !done) {
		qCWarning(activity_log, "%s.%s() did nothing: not in the package, which is made without `make install` "
		          "into it, or no activity", java_class, what);
		return false;
	}
	return true;
}

}

void qtkit_follow_display_size(QApplication &application)
{
	if (!qtkit_once(application, "qtkit_follow_display_size"))
		return;
	const JNINativeMethod methods[] = { { "scale_changed", "()V", reinterpret_cast<void *>(scale_changed) } };
	QJniEnvironment env;
	if (!env.registerNativeMethods(java_class, methods, int(std::size(methods))) || !java_says("watch_scale"))
		return;
	for (QScreen *screen : QGuiApplication::screens())
		pin_scale(screen);
	QObject::connect(&application, &QGuiApplication::screenAdded, &application, pin_scale);
}

void qtkit_watch_window(QApplication &application)
{
	if (!qtkit_once(application, "qtkit_watch_window"))
		return;
	if (!hear_asking() || !java_says("watch_surfaces"))
		return;
	java_says("watch_end");
	// Queued, and so behind the event Qt posted itself as its platform was
	// made: until that one is handled it takes no size.
	QMetaObject::invokeMethod(&application, [] { java_says("tell_size"); }, Qt::QueuedConnection);
}

void qtkit_go_on_behind(QApplication &application)
{
	if (!qtkit_once(application, "qtkit_go_on_behind"))
		return;
	// Qt's own reading of the manifest. Its loop stands still behind then, by
	// design, and its silence says nothing.
	if (qEnvironmentVariableIntValue("QT_BLOCK_EVENT_LOOPS_WHEN_SUSPENDED")) {
		qCInfo(activity_log, "the manifest does not ask for android.app.background_running: nothing to keep going");
		return;
	}
	if (hear_asking())
		java_says("watch_stops");
}

void qtkit_keep_bars(QApplication &application)
{
	if (!qtkit_once(application, "qtkit_keep_bars"))
		return;
	const JNINativeMethod methods[] = { { "bars_wanted", "()V", reinterpret_cast<void *>(bars_wanted) } };
	if (QJniEnvironment().registerNativeMethods(java_class, methods, int(std::size(methods))))
		java_says("keep_bars");
}

void qtkit_keep_from_pictures(bool on)
{
	QNativeInterface::QAndroidApplication::runOnAndroidMainThread([on] {
		constexpr jint k_flag_secure = 0x2000; // WindowManager.LayoutParams.FLAG_SECURE
		const QJniObject window = QJniObject(QNativeInterface::QAndroidApplication::context())
		                              .callObjectMethod("getWindow", "()Landroid/view/Window;");
		if (window.isValid())
			window.callMethod<void>(on ? "addFlags" : "clearFlags", "(I)V", k_flag_secure);
		if (QJniEnvironment().checkAndClearExceptions() || !window.isValid())
			qCWarning(activity_log, "the window could not be %s screenshots", on ? "kept out of" : "let into");
	});
}

QString qtkit_name_filter(const QString &)
{
	return QString();
}

#else

QString qtkit_name_filter(const QString &filter)
{
	return filter;
}

void qtkit_follow_display_size(QApplication &) {}
void qtkit_go_on_behind(QApplication &) {}
void qtkit_watch_window(QApplication &) {}
void qtkit_keep_bars(QApplication &) {}
void qtkit_keep_from_pictures(bool) {}

#endif
