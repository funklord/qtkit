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

#include <qpa/qwindowsysteminterface.h>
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
// One Back may come as two, press, press, release, release. A press later
// than this is another, its release lost.
constexpr int k_copy_ms = 333;

}

qtkit_back_key::qtkit_back_key(QApplication &application, std::function<bool()> step)
    : QObject(&application), m_step(std::move(step))
{
	application.installEventFilter(this);
	// Queued: the focus is still being moved when this is said.
	connect(&application, &QGuiApplication::focusWindowChanged, this, &qtkit_back_key::keep_focus,
	        Qt::QueuedConnection);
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
	if (type == QEvent::KeyRelease) {
		// Taken or not as its press was, and so is a copy's.
		m_down = false;
		event->setAccepted(m_ours);
		return m_ours;
	}
	const bool same = key->isAutoRepeat() || (m_down && m_since.isValid() && m_since.elapsed() < k_copy_ms);
	if (!same) {
		m_ours = went_back();
		if (!m_ours) {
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
	}
	m_down = true;
	m_since.start();
	event->setAccepted(m_ours);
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
