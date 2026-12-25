// qtkit_finger.cpp -- see include/qtkit/qtkit_finger.h.

#include "qtkit/qtkit_finger.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QElapsedTimer>
#include <QHeaderView>
#include <QItemSelectionModel>
#include <QLoggingCategory>
#include <QMouseEvent>
#include <QPersistentModelIndex>
#include <QPlainTextEdit>
#include <QPointer>
#include <QScrollArea>
#include <QScrollBar>
#include <QScroller>
#include <QScrollerProperties>
#include <QThread>
#include <QStyle>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QTouchEvent>


#include <utility>

namespace {

Q_LOGGING_CATEGORY(finger_log, "qtkit.finger", QtInfoMsg)

// Android's own time for a long press.
constexpr quint64 k_hold_ms = 500;
// How far a finger held still may stray: a thumb is never quite still.
constexpr int k_hold_slop = 12;
// On a widget whose hold asks for its menu, and is for no selecting then.
constexpr const char *k_holds = "qtkit_menu_on_hold";
// How long before the lift a movement still has to do with it.
constexpr quint64 k_lately_ms = 100;

// What was pressed let go of, far outside itself, which every button and
// list takes as no click.
void let_go(QWidget *widget, Qt::KeyboardModifiers modifiers)
{
	const QPointF away(-10000, -10000);
	// A button says it was released as the pointer leaves it, and nothing at
	// a release elsewhere: one that works while it is held would go on.
	if (qobject_cast<QAbstractButton *>(widget)) {
		const QPointer<QWidget> still(widget);
		QMouseEvent leave(QEvent::MouseMove, away, away, away, Qt::NoButton, Qt::LeftButton, modifiers,
		                  Qt::MouseEventSynthesizedByApplication);
		QApplication::sendEvent(widget, &leave);
		if (!still)
			return;
	}
	QMouseEvent release(QEvent::MouseButtonRelease, away, away, away, Qt::LeftButton, Qt::NoButton,
	                    modifiers, Qt::MouseEventSynthesizedByApplication);
	QApplication::sendEvent(widget, &release);
}

// Told apart by Qt: a mouse's own, and what it makes of a finger.
bool of_a_finger(const QMouseEvent *mouse)
{
	return mouse->source() == Qt::MouseEventSynthesizedByQt ||
	       mouse->source() == Qt::MouseEventSynthesizedBySystem;
}

// One for the application. TouchGesture and this, rather than
// LeftMouseButtonGesture, which cancels the press by itself: that one holds
// back every press for a quarter of a second, and takes a real mouse's drag,
// which selects text and rows.
class finger_filter : public QObject {
public:
	static finger_filter &instance()
	{
		static QPointer<finger_filter> one;
		if (!one) {
			one = new finger_filter(qApp);
			qApp->installEventFilter(one);
		}
		return *one;
	}
	void every_list() { m_every_list = true; }

	// Whether what the finger let go of runs on as the finger went: `velocity`
	// is of the content, which goes the other way.
	bool went_so(const QPointF &velocity) const
	{
		const bool across = qAbs(velocity.x()) > qAbs(velocity.y());
		const qreal content = across ? velocity.x() : velocity.y();
		const qreal by = across ? m_lately.x() : m_lately.y();
		return (content > 0 ? -by : by) >= 4;
	}
	QPointF lately() const { return m_lately; }

private:
	explicit finger_filter(QObject *parent) : QObject(parent)
	{
		m_hold.setSingleShot(true);
		m_hold.setInterval(int(k_hold_ms));
		// A busy program has the lift waiting behind this: asked once more
		// when what waits has been heard.
		connect(&m_hold, &QTimer::timeout, this, [this] {
			QTimer::singleShot(0, this, [this] {
				if (m_text && m_reading == reading::unknown && !m_hold.isActive())
					select_word();
			});
		});
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		switch (event->type()) {
		case QEvent::Polish:
			if (m_every_list)
				take_list(watched);
			return false;
		case QEvent::TouchBegin:
		case QEvent::TouchUpdate:
		case QEvent::TouchEnd:
			// The window's: a widget has them no longer once a gesture began.
			if (watched->isWindowType())
				follow(static_cast<QTouchEvent *>(event));
			return false;
		case QEvent::TouchCancel:
			m_taken = true;
			return false;
		case QEvent::MouseButtonPress:
		case QEvent::MouseButtonDblClick:
		case QEvent::MouseMove:
		case QEvent::MouseButtonRelease:
			break;
		default:
			return false;
		}
		QWidget *widget = qobject_cast<QWidget *>(watched);
		const QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
		if (!widget || own_event())
			return false;
		const QEvent::Type type = event->type();
		// Taken away by the system, as for a phone's Back from the edge, Qt
		// makes a release where the finger was last, which clicks what lies
		// there. Qt says that one came of no finger; it is known by what it
		// follows.
		if (m_taken && type == QEvent::MouseButtonRelease) {
			m_taken = false;
			m_combo = nullptr;
			const bool pressed = !m_text || m_reading == reading::choosing;
			forget_text();
			if (!m_let_go && pressed)
				release(widget, mouse);
			return true;
		}
		// Any press ends that, a mouse's as well: a mouse's first click after a
		// touch taken away was lost.
		if (type == QEvent::MouseButtonPress)
			m_taken = false;
		if (!of_a_finger(mouse))
			return false;
		if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick) {
			m_let_go = m_one = m_taken = false;
			m_from = mouse->globalPosition();
			remember(widget);
			if (to_read(widget)) {
				hold_back(widget, mouse);
				return true;
			}
			// A combo box opens as the finger lifts, not as it lands: the
			// release went to the list just opened and closed it, and a page
			// dragged by its combo box opened it.
			m_combo = qobject_cast<QComboBox *>(widget);
			return m_combo != nullptr;
		}
		if (!m_one)
			one_scrolls(mouse->globalPosition() - m_from);
		if (m_text && m_text == widget)
			return read(widget, mouse);
		if (!m_let_go && pressable(widget) && scrolling(widget)) {
			m_let_go = true;
			if (!m_combo)
				release(widget, mouse);
			put_back(widget);
		} else if (!m_let_go && strayed(mouse) && list_at_rest(widget)) {
			m_let_go = true;
			release(widget, mouse);
			put_back(widget);
		}
		if (m_combo && m_combo == widget) {
			if (type == QEvent::MouseButtonRelease) {
				QPointer<QComboBox> combo = m_combo;
				m_combo = nullptr;
				if (!m_let_go && combo->isEnabled() &&
				    combo->rect().contains(mouse->position().toPoint()))
					QTimer::singleShot(0, combo, [combo] { combo->showPopup(); });
			}
			return true;
		}
		return m_let_go;
	}

private:
	// What a finger put down on a text to read turned out to be.
	enum class reading { unknown, passing, choosing };

	struct place {
		quint64 at;
		QPointF where;
	};

	// Where the finger was, back to the last place before k_lately_ms: on a
	// busy machine one may be all there is. The lift is no movement.
	void follow(const QTouchEvent *touch)
	{
		if (touch->type() == QEvent::TouchBegin)
			m_places.clear();
		if (touch->type() != QEvent::TouchEnd)
			m_places << place{ touch->timestamp(), touch->points().constFirst().globalPosition() };
		while (m_places.size() > 1 && m_places.at(1).at + k_lately_ms <= touch->timestamp())
			m_places.removeFirst();
		m_lately = m_places.isEmpty() ? QPointF() : m_places.last().where - m_places.first().where;
	}

	void release(QWidget *widget, const QMouseEvent *mouse)
	{
		const int before = std::exchange(m_sent_at, QThread::currentThread()->loopLevel());
		let_go(widget, mouse->modifiers());
		m_sent_at = before;
	}

	// One sent from here. What it opens may run a loop of its own, a dialog's,
	// and the fingers in that are the person's.
	bool own_event() const { return m_sent_at >= 0 && QThread::currentThread()->loopLevel() == m_sent_at; }

	bool strayed(const QMouseEvent *mouse) const
	{
		return (mouse->globalPosition() - m_from).manhattanLength() > k_hold_slop;
	}

	static bool to_read(const QWidget *viewport)
	{
		const QObject *area = viewport->parent();
		const QPlainTextEdit *plain = qobject_cast<const QPlainTextEdit *>(area);
		const QTextEdit *rich = qobject_cast<const QTextEdit *>(area);
		return ((plain && plain->isReadOnly() && plain->viewport() == viewport) ||
		        (rich && rich->isReadOnly() && rich->viewport() == viewport)) &&
		       QScroller::hasScroller(const_cast<QWidget *>(viewport));
	}

	// A text takes every press for the beginning of a choice, and went on
	// choosing under the finger that dragged it. So it has none until the
	// finger lifts where it was, a tap, or has been still for the time of a
	// hold, which chooses the word and then more of them.
	void hold_back(QWidget *text, const QMouseEvent *press)
	{
		m_text = text;
		m_reading = reading::unknown;
		m_press = { press->type(), press->position(), press->globalPosition(), press->timestamp(), press->source() };
		m_hold.start();
	}
	void forget_text()
	{
		m_hold.stop();
		m_text = nullptr;
	}

	bool read(QWidget *text, const QMouseEvent *mouse)
	{
		const bool lifted = mouse->type() == QEvent::MouseButtonRelease;
		if (m_reading == reading::choosing) {
			// Not where the finger is, or a link chosen is opened too.
			if (lifted) {
				forget_text();
				release(text, mouse);
			}
			return lifted;
		}
		if (m_reading == reading::unknown && (strayed(mouse) || scrolling(text))) {
			m_reading = reading::passing;
			m_hold.stop();
		}
		if (!lifted)
			return true;
		// Held, by the times the finger has, and the program too busy to see it
		// before the lift: taken for a tap it opened the link it was on.
		if (m_reading == reading::unknown && mouse->timestamp() >= m_press.at + k_hold_ms) {
			select_word();
			if (m_reading == reading::choosing) {
				forget_text();
				release(text, mouse);
				return true;
			}
		}
		const bool tapped = m_reading == reading::unknown;
		forget_text();
		if (tapped) {
			const QPointer<QWidget> still(text);
			send(text, m_press.type, Qt::LeftButton, m_press.at);
			if (still)
				send(text, QEvent::MouseButtonRelease, Qt::NoButton, mouse->timestamp());
		}
		return true;
	}

	void select_word()
	{
		if (m_text->property(k_holds).toBool())
			return;
		for (QWidget *at = m_text; at; at = at->isWindow() ? nullptr : at->parentWidget())
			if (QScroller::hasScroller(at))
				QScroller::scroller(at)->stop();
		m_reading = reading::choosing;
		qCDebug(finger_log, "a finger held on a text: it chooses, and scrolls no more");
		send(m_text, QEvent::MouseButtonDblClick, Qt::LeftButton, m_press.at);
	}

	// As the finger's own, by its times: a menu asked by a hold goes by them.
	void send(QWidget *text, QEvent::Type type, Qt::MouseButtons buttons, quint64 at)
	{
		QMouseEvent made(type, m_press.position, m_press.on_screen, m_press.on_screen, Qt::LeftButton, buttons,
		                 Qt::NoModifier, m_press.source);
		made.setTimestamp(at);
		const int before = std::exchange(m_sent_at, QThread::currentThread()->loopLevel());
		QApplication::sendEvent(text, &made);
		m_sent_at = before;
	}

	// What was chosen in a list before the press, which chooses the row it is
	// on. Qt puts it back where the list itself is scrolled and nowhere else.
	void remember(const QWidget *viewport)
	{
		const QAbstractItemView *view = qobject_cast<const QAbstractItemView *>(viewport->parent());
		m_rows = view && view->viewport() == viewport && !is_header(view) ? view->selectionModel() : nullptr;
		m_chosen = m_rows ? m_rows->selection() : QItemSelection();
		m_current = m_rows ? QPersistentModelIndex(m_rows->currentIndex()) : QPersistentModelIndex();
	}
	void put_back(QWidget *viewport)
	{
		QAbstractItemView *view = qobject_cast<QAbstractItemView *>(viewport->parent());
		if (!view || !m_rows || view->selectionModel() != m_rows)
			return;
		if (QScroller::hasScroller(viewport) && QScroller::scroller(viewport)->state() == QScroller::Dragging)
			return;
		const bool scrolls = view->hasAutoScroll();
		view->setAutoScroll(false);
		m_rows->select(m_chosen, QItemSelectionModel::ClearAndSelect);
		m_rows->setCurrentIndex(m_current, QItemSelectionModel::NoUpdate);
		view->setAutoScroll(scrolls);
	}

	// A finger along a header makes a column wider, or moves it.
	static bool is_header(const QAbstractItemView *view) { return qobject_cast<const QHeaderView *>(view); }

	// Too short to scroll, a list went on with the finger from row to row and
	// left the last chosen. One whose rows are dragged keeps it.
	static bool list_at_rest(const QWidget *viewport)
	{
		const QAbstractItemView *view = qobject_cast<const QAbstractItemView *>(viewport->parent());
		return view && view->viewport() == viewport && !view->dragEnabled() && !is_header(view) &&
		       QScroller::hasScroller(const_cast<QWidget *>(viewport));
	}

	// A list in a page that scrolls is two scrollers with one finger: the
	// page went with it, so to the list the finger stood still. The innermost
	// that can go that way keeps it. Asked at the finger's mouse events, its
	// touch events no longer coming here once a gesture has begun.
	void one_scrolls(const QPointF &by)
	{
		QWidgetList under;
		bool dragging = false;
		for (QWidget *at = QApplication::widgetAt(m_from.toPoint()); at;
		     at = at->isWindow() ? nullptr : at->parentWidget()) {
			if (!QScroller::hasScroller(at))
				continue;
			under << at;
			dragging = dragging || QScroller::scroller(at)->state() == QScroller::Dragging;
		}
		if (!dragging)
			return;
		m_one = true;
		for (QWidget *at : std::as_const(under)) {
			if (!can_go(at, by))
				continue;
			for (QWidget *other : std::as_const(under))
				if (other != at)
					QScroller::scroller(other)->stop();
			return;
		}
	}

	static bool can_go(const QWidget *viewport, const QPointF &by)
	{
		const QAbstractScrollArea *area = qobject_cast<const QAbstractScrollArea *>(viewport->parentWidget());
		if (!area)
			return false;
		const bool across = qAbs(by.x()) > qAbs(by.y());
		const QScrollBar *bar = across ? area->horizontalScrollBar() : area->verticalScrollBar();
		return (across ? by.x() : by.y()) < 0 ? bar->value() < bar->maximum()
		                                      : bar->value() > bar->minimum();
	}

	static bool pressable(const QWidget *widget)
	{
		return qobject_cast<const QAbstractButton *>(widget) || qobject_cast<const QComboBox *>(widget) ||
		       qobject_cast<const QAbstractItemView *>(widget->parentWidget());
	}

	static bool scrolling(QWidget *widget)
	{
		for (QWidget *at = widget; at; at = at->isWindow() ? nullptr : at->parentWidget()) {
			if (!QScroller::hasScroller(at))
				continue;
			const QScroller::State state = QScroller::scroller(at)->state();
			if (state == QScroller::Dragging || state == QScroller::Scrolling)
				return true;
		}
		return false;
	}

	static void take_list(QObject *polished)
	{
		QAbstractScrollArea *area = qobject_cast<QAbstractScrollArea *>(polished);
		if (!area || QScroller::hasScroller(area->viewport()))
			return;
		const QPlainTextEdit *plain = qobject_cast<QPlainTextEdit *>(area);
		const QTextEdit *rich = qobject_cast<QTextEdit *>(area);
		const bool text = (plain && plain->isReadOnly()) || (rich && rich->isReadOnly());
		const bool list = qobject_cast<QAbstractItemView *>(area);
		// A combo box's own list opens on a press and shuts on its release,
		// and with a scroller between it opened to nothing.
		if ((list || text) && !area->window()->inherits("QComboBoxPrivateContainer"))
			qtkit_scroll_by_finger(area);
	}

	QList<place> m_places;
	QPointF m_lately;
	QPointF m_from;
	QPointer<QComboBox> m_combo;
	struct {
		QEvent::Type type = QEvent::None;
		QPointF position;
		QPointF on_screen;
		quint64 at = 0;
		Qt::MouseEventSource source = Qt::MouseEventNotSynthesized;
	} m_press;
	QPointer<QWidget> m_text;
	QTimer m_hold;
	reading m_reading = reading::unknown;
	QPointer<QItemSelectionModel> m_rows;
	QItemSelection m_chosen;
	QPersistentModelIndex m_current;
	bool m_every_list = false;
	bool m_one = false;
	bool m_taken = false;
	bool m_let_go = false;
	int m_sent_at = -1; // the loop an event is being sent in
};

class hold_filter : public QObject {
public:
	explicit hold_filter(QWidget *widget) : QObject(widget) {}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		const QEvent::Type type = event->type();
		if (type == QEvent::Hide || type == QEvent::Leave)
			m_down = false;
		if (type != QEvent::MouseButtonPress && type != QEvent::MouseMove && type != QEvent::MouseButtonRelease)
			return QObject::eventFilter(watched, event);
		const QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
		switch (type) {
		case QEvent::MouseButtonPress:
			m_down = false;
			// A mouse has a button for this, and holds to select.
			if (of_a_finger(mouse) && mouse->button() == Qt::LeftButton) {
				m_at = mouse->position().toPoint();
				m_since = mouse->timestamp();
				m_down = true;
			}
			break;
		case QEvent::MouseMove:
			if ((mouse->position().toPoint() - m_at).manhattanLength() > k_hold_slop)
				m_down = false;
			break;
		case QEvent::MouseButtonRelease: {
			// The menu opens as the finger lifts, since one opened under it is
			// shut by its release. By the touches' own times: to a program
			// that was busy between the two, a tap had been held for long.
			const bool held = m_down && mouse->timestamp() - m_since >= k_hold_ms;
			m_down = false;
			// The release sent from far outside is no finger lifting.
			if (!held || !of_a_finger(mouse))
				break;
			QWidget *widget = static_cast<QWidget *>(watched);
			// Or what is under the finger is clicked as well.
			let_go(widget, mouse->modifiers());
			QTimer::singleShot(0, widget, [widget, at = m_at] {
				QContextMenuEvent asked(QContextMenuEvent::Mouse, at, widget->mapToGlobal(at));
				QApplication::sendEvent(widget, &asked);
			});
			return true;
		}
		default:
			break;
		}
		return QObject::eventFilter(watched, event);
	}

private:
	QPoint m_at;
	quint64 m_since = 0;
	bool m_down = false;
};

class own_finger : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		const QEvent::Type type = event->type();
		// The next finger's button takes the focus with its press, and a
		// button that loses the focus lets go of itself -- unless to a popup,
		// which it is told instead.
		if (type == QEvent::FocusOut && m_finger >= 0 &&
		    static_cast<QFocusEvent *>(event)->reason() != Qt::PopupFocusReason) {
			QFocusEvent held(QEvent::FocusOut, Qt::PopupFocusReason);
			QCoreApplication::sendEvent(watched, &held);
			return true;
		}
		if (type != QEvent::TouchBegin && type != QEvent::TouchUpdate && type != QEvent::TouchEnd &&
		    type != QEvent::TouchCancel)
			return false;
		QWidget *widget = static_cast<QWidget *>(watched);
		// One that opens a menu waits inside its press, and the release is
		// the menu's: Qt's own mouse for that.
		if (const QToolButton *button = qobject_cast<QToolButton *>(widget); button && button->menu())
			return false;
		event->accept();
		if (type == QEvent::TouchCancel) {
			if (m_finger >= 0)
				let_go(widget, Qt::NoModifier);
			m_finger = -1;
			return true;
		}
		const QPointer<QWidget> still(widget);
		// One still thought held at a first touch was let go where it was not
		// heard: over a menu its press had opened.
		if (type == QEvent::TouchBegin && m_finger >= 0) {
			m_finger = -1;
			let_go(widget, Qt::NoModifier);
		}
		for (const QEventPoint &point : static_cast<QTouchEvent *>(event)->points()) {
			// A press may be a widget's last.
			if (!still)
				break;
			if (m_finger < 0 && point.state() == QEventPoint::Pressed && widget->isEnabled()) {
				m_finger = point.id();
				const bool twice = m_since.isValid() &&
				                   m_since.elapsed() < QApplication::doubleClickInterval() &&
				                   (point.position() - m_at).manhattanLength() <
				                       4 * QApplication::startDragDistance();
				m_at = point.position();
				if (twice)
					m_since.invalidate();
				else
					m_since.start();
				send(widget, twice ? QEvent::MouseButtonDblClick : QEvent::MouseButtonPress,
				     point.position());
			} else if (point.id() == m_finger && point.state() == QEventPoint::Updated) {
				send(widget, QEvent::MouseMove, point.position());
			} else if (point.id() == m_finger && point.state() == QEventPoint::Released) {
				m_finger = -1;
				send(widget, QEvent::MouseButtonRelease, point.position());
			}
		}
		return true;
	}

private:
	static void send(QWidget *widget, QEvent::Type type, const QPointF &at)
	{
		QMouseEvent made(type, at, widget->mapToGlobal(at),
		                 type == QEvent::MouseMove ? Qt::NoButton : Qt::LeftButton,
		                 type == QEvent::MouseButtonRelease ? Qt::NoButton : Qt::LeftButton,
		                 Qt::NoModifier);
		QCoreApplication::sendEvent(widget, &made);
	}

	QElapsedTimer m_since;
	QPointF m_at;
	int m_finger = -1;
};

class caret_keeper : public QObject {
public:
	explicit caret_keeper(QScrollArea *area) : QObject(area), m_area(area) {}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::Resize) {
			const QResizeEvent *resize = static_cast<QResizeEvent *>(event);
			// Only as it shrinks, so that who then scrolls away is left
			// there; and once the page has been laid out at its new size.
			if (resize->oldSize().height() > resize->size().height())
				QTimer::singleShot(0, this, [this] { show_caret(); });
		}
		return QObject::eventFilter(watched, event);
	}

private:
	void show_caret()
	{
		const QWidget *page = m_area->widget();
		const QWidget *field = m_area->window()->focusWidget();
		if (!page || !field || !page->isAncestorOf(field) || !field->isVisible() ||
		    !field->testAttribute(Qt::WA_InputMethodEnabled))
			return;
		const QRect caret = field->inputMethodQuery(Qt::ImCursorRectangle).toRect();
		const int y = field->mapTo(page, caret.center()).y();
		// All of a line, and of a longer text the part round the caret.
		const int round = qMin(field->height(), m_area->viewport()->height() / 2) / 2 + 8;
		m_area->ensureVisible(m_area->horizontalScrollBar()->value() + m_area->viewport()->width() / 2,
		                      y, 0, round);
	}

	QScrollArea *m_area;
};

}

void qtkit_scroll_by_finger(QAbstractScrollArea *area)
{
	if (!area)
		return;
	finger_filter::instance();
	// QScroller takes a bar's numbers for pixels, and a list's are rows until
	// told otherwise: a finger moved 160 pixels asked for 160 rows.
	if (QAbstractItemView *view = qobject_cast<QAbstractItemView *>(area)) {
		view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
		view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
	}
	QScroller::grabGesture(area->viewport(), QScroller::TouchGesture);
	QScroller *scroller = QScroller::scroller(area->viewport());
	QScrollerProperties held = scroller->scrollerProperties();
	// No bounce past the ends, which moves the area's whole frame, and a
	// swipe kept to the way it mostly goes.
	const QVariant never = QVariant::fromValue(QScrollerProperties::OvershootAlwaysOff);
	held.setScrollMetric(QScrollerProperties::HorizontalOvershootPolicy, never);
	held.setScrollMetric(QScrollerProperties::VerticalOvershootPolicy, never);
	held.setScrollMetric(QScrollerProperties::AxisLockThreshold, 1.0);
	scroller->setScrollerProperties(held);
	// Once for each, however often it is asked for: a program that walks its
	// areas at each change of its layout does.
	if (scroller->property("qtkit_let_go").toBool())
		return;
	scroller->setProperty("qtkit_let_go", true);
	// Qt takes the speed of the last pixels before the lift, and whole where
	// they go back: Android has a moving finger ahead of where it is, so the
	// lift is a pixel or two behind, a millisecond later, and a page dragged
	// slowly flew back to its beginning.
	QObject::connect(scroller, &QScroller::stateChanged, area,
	                 [scroller, was = scroller->state()](QScroller::State now) mutable {
		const bool let_go_of = was == QScroller::Dragging && now == QScroller::Scrolling;
		was = now;
		const finger_filter &finger = finger_filter::instance();
		if (!let_go_of || finger.went_so(scroller->velocity()))
			return;
		qCDebug(finger_log, "a drag would run on at %g, %g m/s with the finger having gone %g, %g; stopped",
		        scroller->velocity().x(), scroller->velocity().y(), finger.lately().x(), finger.lately().y());
		scroller->stop();
	});
}

void qtkit_scroll_lists_by_finger(QApplication &)
{
	finger_filter::instance().every_list();
}

void qtkit_menu_on_hold(QWidget *widget)
{
	if (!widget)
		return;
	widget->setProperty(k_holds, true);
	widget->installEventFilter(new hold_filter(widget));
}

void qtkit_own_finger(QWidget *widget, bool on)
{
	static const QString name = QStringLiteral("qtkit_own_finger");
	QObject *had = widget->findChild<QObject *>(name, Qt::FindDirectChildrenOnly);
	widget->setAttribute(Qt::WA_AcceptTouchEvents, on);
	if (on == (had != nullptr))
		return;
	if (!on) {
		// Perhaps from inside its own press.
		had->setObjectName(QString());
		widget->removeEventFilter(had);
		had->deleteLater();
		return;
	}
	own_finger *made = new own_finger(widget);
	made->setObjectName(name);
	widget->installEventFilter(made);
	qCDebug(finger_log, "%s %s takes a finger of its own", widget->metaObject()->className(),
	        qPrintable(widget->objectName()));
}

void qtkit_keep_caret_in_sight(QScrollArea *area)
{
	if (area)
		area->viewport()->installEventFilter(new caret_keeper(area));
}
