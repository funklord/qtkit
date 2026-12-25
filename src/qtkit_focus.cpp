// qtkit_focus.cpp -- see include/qtkit/qtkit_focus.h.

#include "qtkit/qtkit_focus.h"
#include "qtkit_once.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QEvent>
#include <QFocusFrame>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScrollArea>
#include <QTextEdit>

namespace {

// A QFocusFrame by its class alone, which a screen reader passes over; laid
// inside the edge and not round it, where a list against the window's edge
// would have it cut off.
class ring : public QFocusFrame {
public:
	explicit ring(QWidget *round) : QFocusFrame(round)
	{
		setGeometry(round->rect());
		raise();
		show();
	}

protected:
	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		painter.setPen(QPen(palette().color(QPalette::Highlight), 2));
		painter.drawRect(rect().adjusted(1, 1, -1, -1));
	}
};

bool shows_nothing(const QWidget *widget)
{
	if (widget->window()->windowType() == Qt::Popup)
		return false;
	if (const QTextEdit *text = qobject_cast<const QTextEdit *>(widget))
		return text->isReadOnly();
	if (const QPlainTextEdit *text = qobject_cast<const QPlainTextEdit *>(widget))
		return text->isReadOnly();
	return qobject_cast<const QAbstractItemView *>(widget) || qobject_cast<const QScrollArea *>(widget);
}

class focus_shower : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		switch (event->type()) {
		case QEvent::FocusIn:
			if (watched->isWidgetType()) {
				QWidget *widget = static_cast<QWidget *>(watched);
				const Qt::FocusReason why = static_cast<QFocusEvent *>(event)->reason();
				delete m_ring;
				// Not by the window's WA_KeyboardFocusChange, which was still
				// set after a click had taken the focus elsewhere. Back from
				// another window it is as it was left.
				const bool by_keys = why == Qt::TabFocusReason || why == Qt::BacktabFocusReason ||
				                     why == Qt::ShortcutFocusReason ||
				                     (why == Qt::ActiveWindowFocusReason && m_left == widget);
				m_left = nullptr;
				if (by_keys && shows_nothing(widget))
					m_ring = new ring(widget);
			}
			break;
		case QEvent::FocusOut:
			if (m_ring && m_ring->parentWidget() == watched) {
				if (static_cast<QFocusEvent *>(event)->reason() == Qt::ActiveWindowFocusReason)
					m_left = m_ring->parentWidget();
				delete m_ring;
			}
			break;
		case QEvent::MouseButtonPress:
		case QEvent::TouchBegin:
			delete m_ring;
			break;
		case QEvent::Resize:
			if (m_ring && m_ring->parentWidget() == watched)
				m_ring->setGeometry(m_ring->parentWidget()->rect());
			break;
		default:
			break;
		}
		return false;
	}

private:
	QPointer<ring> m_ring;
	QPointer<QWidget> m_left;
};

}

void qtkit_show_focus(QApplication &application)
{
	if (qtkit_once(application, "qtkit_show_focus"))
		application.installEventFilter(new focus_shower(&application));
}
