// qtkit_focus.cpp -- see include/qtkit/qtkit_focus.h.

#include "qtkit/qtkit_focus.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit_once.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QEvent>
#include <QFocusFrame>
#include <QKeyEvent>
#include <QPainter>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScrollArea>
#include <QTableView>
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
				// A dialog tells its own before it takes the focus from here.
				if (m_ring && m_ring->window() != widget->window())
					m_left = m_ring->parentWidget();
				delete m_ring;
				// Not by the window's WA_KeyboardFocusChange, which was still
				// set after a click had taken the focus elsewhere. Nor by the
				// reason alone: Qt gives Tab's where it moves the focus itself,
				// off a button that a click hid or turned off. Back from another
				// window or a menu it is as it was left.
				const bool back = m_left == widget &&
				                  (why == Qt::ActiveWindowFocusReason || why == Qt::PopupFocusReason);
				const bool by_keys = back || (m_key_last && (why == Qt::TabFocusReason ||
				                                             why == Qt::BacktabFocusReason ||
				                                             why == Qt::ShortcutFocusReason));
				// A dialog's own widgets have it meanwhile, or a sheet's.
				const QWidget *sheet = qtkit_open_sheet();
				if (m_left && m_left->window() == widget->window() && !(sheet && sheet->isAncestorOf(widget)))
					m_left = nullptr;
				if (by_keys && shows_nothing(widget))
					m_ring = new ring(widget);
			}
			break;
		case QEvent::FocusOut:
			if (m_ring && m_ring->parentWidget() == watched) {
				const Qt::FocusReason why = static_cast<QFocusEvent *>(event)->reason();
				if (why == Qt::ActiveWindowFocusReason || why == Qt::PopupFocusReason)
					m_left = m_ring->parentWidget();
				delete m_ring;
			}
			break;
		case QEvent::MouseButtonPress:
		case QEvent::TouchBegin:
			delete m_ring;
			m_left = nullptr;
			m_key_last = false;
			break;
		case QEvent::KeyPress:
			// A phone's Back is a finger's.
			m_key_last = static_cast<QKeyEvent *>(event)->key() != Qt::Key_Back;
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
	bool m_key_last = false;
};

class table_leaver : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::Polish)
			if (QTableView *table = qobject_cast<QTableView *>(watched);
			    table && !table->property("qtkit_tab_by_cell").toBool())
				table->setTabKeyNavigation(false);
		return false;
	}
};

}

void qtkit_show_focus(QApplication &application)
{
	if (qtkit_once(application, "qtkit_show_focus"))
		application.installEventFilter(new focus_shower(&application));
}

void qtkit_tab_out_of_tables(QApplication &application)
{
	if (qtkit_once(application, "qtkit_tab_out_of_tables"))
		application.installEventFilter(new table_leaver(&application));
}
