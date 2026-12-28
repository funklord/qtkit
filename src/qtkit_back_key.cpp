// qtkit_back_key.cpp -- see include/qtkit/qtkit_back_key.h.

#include "qtkit/qtkit_back_key.h"

#include "qtkit/qtkit_find_bar.h"
#include "qtkit/qtkit_sheet.h"

#include <QApplication>
#include <QDialog>
#include <QKeyEvent>
#include <QLoggingCategory>
#include <QMessageBox>
#include <QScreen>
#include <QTouchEvent>
#include <QWidget>
#include <QWindow>

#include <iterator>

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
// for a quick one, and a slow one is held at the edge while looking.
constexpr int k_swipe_ms = 1500;
// Android says of one swipe in seven that its finger lifted, as of a tap, and
// the tap that picks an entry is not to take the next Back. A time told them
// apart, 400 ms, until a busy emulator was later than that (2026-12-17): a
// swipe begins at a side of the screen, within this, and goes somewhere.
constexpr int k_edge = 48;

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
	m_taken = take_from_android();
	// Qt has Android draw a QMessageBox, whose window has the keys, and has it
	// refuse Back where the box has buttons (QtMessageDialogHelper.java): a
	// question stood until one was tapped (hydra, 2026-12-24). Read as each is
	// shown; Android's file chooser is not asked for by it, and stays.
	qputenv("QT_USE_ANDROID_NATIVE_DIALOGS", "0");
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
		Q_EMIT leaving();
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

// The dialog in front that is not modal. Android has a window that is touched go
// over its own dialogs, as no desktop does, and a swipe for Back is a touch of
// what is beside a small one: there each of the window's that is shown counts, and
// first one that is another's.
static QDialog *left_open()
{
	QWidget *active = QApplication::activeWindow();
	if (QDialog *dialog = qobject_cast<QDialog *>(active); dialog && dialog->parentWidget())
		return dialog;
	QDialog *found = nullptr;
	if (!active || !qtkit_in_window())
		return found;
	for (QDialog *dialog : active->findChildren<QDialog *>())
		if (dialog->isWindow() && dialog->isVisible() && (!found || found->findChildren<QDialog *>().contains(dialog)))
			found = dialog;
	return found;
}

bool qtkit_back_key::went_back()
{
	// Gone counts before it has said so: a menu being closed has events
	// handled, and the Back may be among them.
	const bool gone = m_hid || (m_popup && QApplication::activePopupWidget() != m_popup);
	const bool swiped = gone && !m_swiped.hasExpired();
	// That touch is over, whatever was said of it. All of it: of the next
	// there may be a cancel alone, where it begins behind a dialog.
	forget_touch();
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
	// Over what it finds in, a dialog's page or the window's: Back went past it
	// and out of the program (hydra, 2026-12-24).
	const QWidget *const over = QApplication::activeModalWidget();
	if (const QWidget *window = over ? over : QApplication::activeWindow())
		for (qtkit_find_bar *bar : window->findChildren<qtkit_find_bar *>())
			if (bar->isVisible() && bar->window() == window) {
				bar->dismiss();
				return true;
			}
	if (QWidget *modal = QApplication::activeModalWidget()) {
		if (qobject_cast<QMessageBox *>(modal)) {
			// The button Escape stands for, and where none does, nothing: a
			// box rejected is closed with no button clicked.
			QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
			QCoreApplication::sendEvent(modal, &escape);
		} else if (QDialog *dialog = qobject_cast<QDialog *>(modal))
			dialog->reject();
		else
			modal->close();
		// Ours if it stayed open too, having a question to ask about it.
		return true;
	}
	// One that leaves the window behind in use, and is in front. On a phone it
	// lies over the window, whose page was turned with nobody seeing it
	// (dirigent, 2026-12-28). A dialog that is all there is of a program is its
	// window.
	if (QDialog *dialog = left_open()) {
		qCDebug(back_log, "Back closes the %s in front, which is not modal", dialog->metaObject()->className());
		dialog->reject();
		return true;
	}
	return m_step && m_step();
}

static QPointF touched(const QEvent *event)
{
	const QList<QEventPoint> points = static_cast<const QTouchEvent *>(event)->points();
	return points.isEmpty() ? QPointF() : points.constFirst().globalPosition();
}

bool qtkit_back_key::swiped(const QObject *window, const QPointF &to) const
{
	const QRect screen = static_cast<const QWindow *>(window)->screen()->geometry();
	return (m_from.x() < screen.left() + k_edge || m_from.x() > screen.right() - k_edge) &&
	       qAbs(to.x() - m_from.x()) > 2 * QApplication::startDragDistance();
}

void qtkit_back_key::forget_touch()
{
	m_touching = m_hid = false;
	m_popup = nullptr;
	m_swiped = QDeadlineTimer();
}

void qtkit_back_key::watch_touch(const QObject *window, const QEvent *event)
{
	switch (event->type()) {
	case QEvent::TouchBegin: {
		// One finger may be said to come down twice, to the menu and, that
		// closed, to the window behind it.
		const QWidget *popup = QApplication::activePopupWidget();
		if (popup || !m_touching)
			m_popup = popup;
		m_from = touched(event);
		m_touching = true;
		m_hid = false;
		m_swiped = QDeadlineTimer(QDeadlineTimer::Forever);
		break;
	}
	case QEvent::Hide:
		if (m_touching && static_cast<const QWindow *>(window)->type() == Qt::Popup) {
			m_hid = true;
			m_swiped = QDeadlineTimer(k_swipe_ms);
		}
		break;
	case QEvent::TouchEnd:
	case QEvent::TouchCancel:
		if (event->type() == QEvent::TouchEnd && !swiped(window, touched(event))) {
			forget_touch();
		} else {
			m_touching = false;
			m_swiped = QDeadlineTimer(k_swipe_ms);
		}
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
	qCDebug(back_log, "Back, handed over by Android");
	for (const QEvent::Type type : { QEvent::KeyPress, QEvent::KeyRelease })
		QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::AsynchronousDelivery>(
		    nullptr, type, Qt::Key_Back, Qt::NoModifier);
}

// The Menu key, among Qt's events like any other: what the program does with
// it is its own.
static void menu_key(JNIEnv *, jclass, jboolean down, jboolean repeat)
{
	QWindowSystemInterface::handleKeyEvent<QWindowSystemInterface::AsynchronousDelivery>(
	    nullptr, down ? QEvent::KeyPress : QEvent::KeyRelease, Qt::Key_Menu, Qt::NoModifier, QString(), repeat);
}

// android/qtkit_back.java, in the package by qtkit.pri.
bool qtkit_back_key::take_from_android()
{
	const char *const java_class = "se/vibes/qtkit/qtkit_back";
	const JNINativeMethod methods[] = {
		{ "pressed", "()V", reinterpret_cast<void *>(back_pressed) },
		{ "menu", "(ZZ)V", reinterpret_cast<void *>(menu_key) },
	};
	QJniEnvironment env;
	if (!env.registerNativeMethods(java_class, methods, int(std::size(methods)))) {
		qCWarning(back_log, "%s is not in the package, which is made without `make install` into it; Back is "
		          "left to Qt, which can stop the program for good as a drop-down opens", java_class);
		return false;
	}
	const bool taken = QJniObject::callStaticMethod<jboolean>(
	    java_class, "take", "(Landroid/content/Context;)Z",
	    QNativeInterface::QAndroidApplication::context().object());
	if (env.checkAndClearExceptions()) {
		qCWarning(back_log, "%s.take() failed; Back is left to Qt, which can stop the program for good as a "
		          "drop-down opens", java_class);
		return false;
	}
	if (!taken)
		qCDebug(back_log, "no window to take Back from: not an activity");
	return taken;
}

#endif
