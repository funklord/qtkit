// qtkit_back_key.cpp -- see include/qtkit/qtkit_back_key.h.

#include "qtkit/qtkit_back_key.h"

#include "qtkit/qtkit_sheet.h"

#include <QApplication>
#include <QDialog>
#include <QKeyEvent>
#include <QLoggingCategory>
#include <QWidget>
#include <QWindow>

#ifdef Q_OS_ANDROID
#include <QInputMethod>
#include <QJniEnvironment>
#include <QJniObject>

#include <QtGui/private/qguiapplication_p.h>
#include <qpa/qwindowsysteminterface.h>
#include <qpa/qwindowsysteminterface_p.h>
#endif

namespace {

Q_LOGGING_CATEGORY(back_log, "qtkit.back", QtInfoMsg)

// How long a swipe's Back may take after its finger closed a menu: 130 ms
// for a quick one, and a slow one is held at the edge while looking. Where
// Android says the finger lifted, as for one swipe in seven, it is there in
// 150, and a shorter wait keeps the tap that picks an entry from taking the
// next Back (beerssh and bbq-predictor, on emulators, 2026-12).
constexpr int k_swipe_ms = 1500;
constexpr int k_swipe_lifted_ms = 400;
// One Back may come as two, press, press, release, release, the second as
// late as Android's thread was busy: over 333 ms, where this stood, on a
// loaded emulator (2026-12-17). A press later than this is another, the
// release of the one before lost.
constexpr int k_copy_ms = 1500;

}

#ifdef Q_OS_ANDROID
// A swipe begins beside the dialog, which gives the keys to the window
// behind it, and keep_focus() is often too late for the swipe's own Back:
// Qt drops a key to a window behind a dialog, and to none, before any filter
// hears of it, and then leaves the program. So those are taken here, where
// Qt has all it is told pass.
struct qtkit_back_key::dropped_keys : QWindowSystemEventHandler {
	explicit dropped_keys(qtkit_back_key &to) : back(to)
	{
		QWindowSystemInterfacePrivate::installWindowSystemEventHandler(this);
		if (QWindowSystemInterfacePrivate::eventHandler != this)
			qCWarning(back_log, "something else has Qt's events first: a Back swiped beside a dialog may "
			          "leave the program");
	}

	bool sendEvent(QWindowSystemInterfacePrivate::WindowSystemEvent *event) override
	{
		if (event->type == QWindowSystemInterfacePrivate::Key) {
			auto *key = static_cast<QWindowSystemInterfacePrivate::KeyEvent *>(event);
			const bool press = key->keyType == QEvent::KeyPress;
			if (key->key == Qt::Key_Back && (press || key->keyType == QEvent::KeyRelease) &&
			    dropped(key->nullWindow() ? QGuiApplication::focusWindow() : key->window.data())) {
				qCDebug(back_log, "Back %s, which Qt would have dropped: the keys are with %s",
				        press ? "pressed" : "let go of",
				        QGuiApplication::focusWindow() ? "a window behind a dialog" : "no window");
				key->eventAccepted = back.taken(press, key->repeat);
				return true;
			}
		}
		return QWindowSystemEventHandler::sendEvent(event);
	}

	static bool dropped(QWindow *window)
	{
		if (!window)
			return true;
		// An open menu hears of every key, whoever has them.
		return !QGuiApplicationPrivate::activePopupWindow() &&
		       QGuiApplicationPrivate::instance()->isWindowBlocked(window);
	}

	qtkit_back_key &back;
};
#else
struct qtkit_back_key::dropped_keys {};
#endif

qtkit_back_key::~qtkit_back_key() = default;

qtkit_back_key::qtkit_back_key(QApplication &application, std::function<bool()> step)
    : QObject(&application), m_step(std::move(step))
{
	application.installEventFilter(this);
	// Queued: the focus is still being moved when this is said.
	connect(&application, &QGuiApplication::focusWindowChanged, this, &qtkit_back_key::keep_focus,
	        Qt::QueuedConnection);
#ifdef Q_OS_ANDROID
	m_dropped = std::make_unique<dropped_keys>(*this);
#endif
}

bool qtkit_back_key::eventFilter(QObject *watched, QEvent *event)
{
	const QEvent::Type type = event->type();
	if (type != QEvent::KeyPress && type != QEvent::KeyRelease) {
		if (watched->isWindowType())
			watch_touch(watched, event);
		return false;
	}
	const QKeyEvent *key = static_cast<QKeyEvent *>(event);
	// Once, at the window: from there the same event is offered to one
	// widget after another.
	if (key->key() != Qt::Key_Back || !watched->isWindowType())
		return false;
	const bool ours = taken(type == QEvent::KeyPress, key->isAutoRepeat());
	event->setAccepted(ours);
	return ours;
}

bool qtkit_back_key::taken(bool press, bool repeat)
{
	if (!press) {
		// Taken or not as its press was, and so is a copy's.
		m_down = false;
		return m_ours;
	}
	const bool same = repeat || (m_down && m_since.isValid() && m_since.elapsed() < k_copy_ms);
	m_since.start();
	if (same)
		return m_ours;
	// Before the work: a window being closed has events handled, and the
	// release, which may be among them, is not to find the last one's state.
	m_down = m_ours = true;
	const bool ours = went_back();
	m_ours = ours;
	if (!ours) {
		qCDebug(back_log, "Back, and nothing open nor anything to go back from: the program is left");
		emit leaving();
#ifdef Q_OS_ANDROID
		// Qt would have, and no longer hears of it.
		if (m_taken) {
			m_ours = true;
			QNativeInterface::QAndroidApplication::runOnAndroidMainThread([] {
				QJniObject(QNativeInterface::QAndroidApplication::context())
				    .callMethod<jboolean>("moveTaskToBack", "(Z)Z", jboolean(true));
			});
		}
#endif
	}
	return m_ours;
}

bool qtkit_back_key::went_back()
{
	const bool swiped = !m_swiped.hasExpired();
	m_swiped = QDeadlineTimer();
	// That touch is over, whatever was said of it.
	m_touching = false;
	if (swiped) {
		qCDebug(back_log, "Back, by the swipe whose finger has just closed a menu: that was its work");
		return true;
	}
#ifdef Q_OS_ANDROID
	if (m_taken && QGuiApplication::inputMethod()->isVisible()) {
		QGuiApplication::inputMethod()->hide();
		return true;
	}
#endif
	if (QWidget *popup = QApplication::activePopupWidget()) {
		popup->close();
		return true;
	}
	// A menu inside the window, which may be a dialog's.
	if (QWidget *sheet = qtkit_open_sheet()) {
		sheet->close();
		return true;
	}
	if (QWidget *modal = QApplication::activeModalWidget()) {
		if (QDialog *dialog = qobject_cast<QDialog *>(modal))
			dialog->reject();
		else
			modal->close();
		// Ours if it stayed open too, having a question to ask about it.
		return true;
	}
	return m_step && m_step();
}

void qtkit_back_key::watch_touch(const QObject *window, const QEvent *event)
{
	switch (event->type()) {
	case QEvent::TouchBegin:
		m_touching = true;
		m_swiped = QDeadlineTimer();
		break;
	case QEvent::Hide:
		if (m_touching && static_cast<const QWindow *>(window)->type() == Qt::Popup)
			m_swiped = QDeadlineTimer(k_swipe_ms);
		break;
	case QEvent::TouchEnd:
	case QEvent::TouchCancel:
		m_touching = false;
		if (!m_swiped.hasExpired())
			m_swiped = QDeadlineTimer(event->type() == QEvent::TouchEnd ? k_swipe_lifted_ms : k_swipe_ms);
		break;
	default:
		break;
	}
}

void qtkit_back_key::keep_focus()
{
	// A finger beside a dialog gives the keys to the window behind it, which
	// is blocked, and Qt drops them: Back then left the program.
	QWidget *modal = QApplication::activeModalWidget();
	const QWindow *focus = QGuiApplication::focusWindow();
	// One the platform draws is no window of ours to raise.
	if (!modal || !focus || modal->testAttribute(Qt::WA_DontShowOnScreen) ||
	    QApplication::activePopupWidget() || !modal->isVisible())
		return;
	const QWindow *own = modal->windowHandle();
	if (own && focus != own && !own->isAncestorOf(focus, QWindow::IncludeTransients))
		modal->activateWindow();
}

#ifdef Q_OS_ANDROID

// On Android's own thread, which must not wait for Qt's: queued among the
// touches that came before it.
static void back_pressed(JNIEnv *, jclass)
{
	for (const QEvent::Type type : { QEvent::KeyPress, QEvent::KeyRelease })
		QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::AsynchronousDelivery>(
		    nullptr, type, Qt::Key_Back, Qt::NoModifier);
}

bool qtkit_back_key::take_from_android(const char *java_class)
{
	const JNINativeMethod methods[] = {
		{ "pressed", "()V", reinterpret_cast<void *>(back_pressed) },
	};
	QJniEnvironment env;
	if (!env.registerNativeMethods(java_class, methods, 1)) {
		qCWarning(back_log, "no pressed() in %s; Back is left to Qt, which can stop the program", java_class);
		return false;
	}
	QJniObject::callStaticMethod<void>(java_class, "take", "(Landroid/content/Context;)V",
	                                   QNativeInterface::QAndroidApplication::context().object());
	if (env.checkAndClearExceptions()) {
		qCWarning(back_log, "%s.take() failed; Back is left to Qt, which can stop the program", java_class);
		return false;
	}
	m_taken = true;
	return true;
}

#endif
