// qtkit_wheel.cpp -- see include/qtkit/qtkit_wheel.h.

#include "qtkit/qtkit_wheel.h"

#include <QAbstractScrollArea>
#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QChildEvent>
#include <QComboBox>
#include <QLoggingCategory>
#include <QScrollBar>
#include <QTabBar>
#include <QWheelEvent>

namespace {

Q_LOGGING_CATEGORY(wheel_log, "qtkit.wheel", QtInfoMsg)

// A scroll bar is a slider, and the one the wheel is meant for.
bool takes_the_wheel(const QWidget *widget)
{
	return qobject_cast<const QComboBox *>(widget) || qobject_cast<const QAbstractSpinBox *>(widget) ||
	       qobject_cast<const QTabBar *>(widget) ||
	       (qobject_cast<const QAbstractSlider *>(widget) && !qobject_cast<const QScrollBar *>(widget));
}

// One for a whole page, and the page's child.
class wheel_to_page : public QObject {
public:
	explicit wheel_to_page(QWidget *root) : QObject(root) { watch(root); }

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::ChildPolished) {
			// Polished after its own children, so they are all there.
			if (QWidget *child = qobject_cast<QWidget *>(static_cast<QChildEvent *>(event)->child()))
				watch(child);
		} else if (event->type() == QEvent::Wheel) {
			QWidget *control = qobject_cast<QWidget *>(watched);
			if (control && takes_the_wheel(control))
				return scroll_around(control, static_cast<QWheelEvent *>(event));
		}
		return QObject::eventFilter(watched, event);
	}

private:
	void watch(QWidget *top)
	{
		top->installEventFilter(this);
		for (QWidget *widget : top->findChildren<QWidget *>())
			widget->installEventFilter(this);
	}

	// False where nothing around the control scrolls.
	bool scroll_around(QWidget *control, QWheelEvent *wheel)
	{
		const bool sideways = qAbs(wheel->angleDelta().x()) > qAbs(wheel->angleDelta().y());
		bool on_a_page = false;
		// To the window's edge and not past it: a dialog's parent may well
		// be on a page that scrolls.
		for (QWidget *at = control; !at->isWindow() && at->parentWidget();) {
			at = at->parentWidget();
			QAbstractScrollArea *area = qobject_cast<QAbstractScrollArea *>(at);
			if (!area)
				continue;
			on_a_page = true;
			QScrollBar *bar = sideways ? area->horizontalScrollBar() : area->verticalScrollBar();
			// A list short enough to show whole is on a page that may not be.
			if (bar->minimum() == bar->maximum())
				continue;
			// To the bar's own event(), which works out lines, pages and a
			// touchpad's small steps as ever. Not sent through the
			// application: that asks filters and then parents, and beerssh's
			// first version came round to itself until the stack ended.
			wheel->ignore();
			static_cast<QObject *>(bar)->event(wheel);
			// At its end already: what is round it goes on, as it does under
			// a label beside the control.
			if (!wheel->isAccepted())
				continue;
			return true;
		}
		// Kept from the control all the same on a page that fits: it would
		// otherwise change by the wheel or not by the window's height.
		if (on_a_page) {
			qCDebug(wheel_log, "wheel over %s %s dropped: the page round it has nowhere to scroll",
			        control->metaObject()->className(), qPrintable(control->objectName()));
			wheel->accept();
		}
		return on_a_page;
	}
};

}

void qtkit_wheel_to_page(QWidget *root)
{
	if (root)
		new wheel_to_page(root);
}
