// qtkit_finger.cpp -- see include/qtkit/qtkit_finger.h.

#include "qtkit/qtkit_finger.h"

#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_style.h"
#include "qtkit_once.h"

#include <QAbstractButton>
#include <QAbstractItemView>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QDial>
#include <QElapsedTimer>
#include <QHeaderView>
#include <QHash>
#include <QInputMethod>
#include <QItemSelectionModel>
#include <QLabel>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QMouseEvent>
#include <QPersistentModelIndex>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QScroller>
#include <QScrollerProperties>
#include <QSlider>
#include <QThread>
#include <QStyle>
#include <QStyleOptionSlider>
#include <QTabBar>
#include <QTextEdit>
#include <QTimer>
#include <QToolButton>
#include <QTouchEvent>
#include <QTreeView>
#include <QWheelEvent>

#include <iterator>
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
// How far a finger goes before it is scrolling: Android's own, 8 dp, where
// QScroller waits for 5 mm, four times that.
constexpr int k_scroll_slop = 8;
// Slower than this, in m/s, what runs on is as good as still: a finger put on
// it is a tap and has not come to stop it.
constexpr qreal k_still = 0.02;
// Android has a handle to drag where there are so many pages and no fewer.
constexpr int k_handle_pages = 4;
// A handle is taken hold of over so many pixels, however short it is.
constexpr int k_handle = 48;
// On the scroller of an area asked for here: the gesture it had by then.
constexpr const char *k_ours = "qtkit_by_finger";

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

// Whether a finger scrolls it from here. One a program has given Qt's gesture
// since is that one's.
bool ours(const QWidget *viewport)
{
	QWidget *target = const_cast<QWidget *>(viewport);
	if (!QScroller::hasScroller(target))
		return false;
	const QVariant had = QScroller::scroller(target)->property(k_ours);
	return had.isValid() && had.toInt() == int(QScroller::grabbedGesture(target));
}

// One for the application. It drives each area's QScroller itself, for the
// running on and for whoever listens to it, rather than by a gesture of Qt's:
// LeftMouseButtonGesture holds back every press for a quarter of a second and
// takes a real mouse's drag, which selects text and rows, and either waits for
// 5 mm and gives a finger up that goes the wrong way in them.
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
	int down_for() const { return own_event() ? int(m_down.elapsed()) : 0; }

	// One sent from here. What it opens may run a loop of its own, a dialog's,
	// and the fingers in that are the person's.
	static bool own_event() { return s_sent_at >= 0 && QThread::currentThread()->loopLevel() == s_sent_at; }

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
					held_still();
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
		case QEvent::TouchCancel:
			m_taken = true;
			end_scroll(false, 0);
			return false;
		case QEvent::TouchUpdate:
		case QEvent::TouchEnd:
			if (watched->isWindowType())
				m_lifting = static_cast<QTouchEvent *>(event)->touchPointStates() & QEventPoint::Released;
			return false;
		case QEvent::Wheel:
			// Else what runs on goes back to where it was going.
			if (watched->isWidgetType())
				stop_running(areas_over(static_cast<QWidget *>(watched)));
			return false;
		case QEvent::MouseButtonPress:
		case QEvent::MouseButtonDblClick:
		case QEvent::MouseMove:
		case QEvent::MouseButtonRelease:
			break;
		default:
			return false;
		}
		const QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
		// Qt goes to where a finger lands before its press. Taken for the last
		// one going on, it stopped a list that ran, and the finger was a tap.
		if (mouse->type() == QEvent::MouseMove && !mouse->buttons() && of_a_finger(mouse))
			return false;
		// The window has each once and before any widget, which each parent of
		// the widget may have again.
		if (watched->isWindowType()) {
			if (of_a_finger(mouse))
				follow(mouse);
			return false;
		}
		QWidget *widget = qobject_cast<QWidget *>(watched);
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
			if (!m_let_go && pressed) {
				release(widget, mouse);
				put_back(widget);
			}
			return true;
		}
		// Any press ends that, a mouse's as well: a mouse's first click after a
		// touch taken away was lost.
		if (type == QEvent::MouseButtonPress)
			m_taken = false;
		if (!of_a_finger(mouse)) {
			// A mouse on what a finger has set going, its bar too.
			if (type != QEvent::MouseMove)
				stop_running(areas_over(widget));
			return false;
		}
		if (type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick) {
			// Sent by the program itself, no window has seen it.
			if (mouse->timestamp() != m_began)
				put_down(mouse);
			m_let_go = m_one = m_taken = false;
			// Put on what was running it has stopped that, and is no tap.
			if (m_caught) {
				forget_text();
				m_combo = nullptr;
				m_let_go = true;
				return true;
			}
			remember(widget);
			if (waits(widget)) {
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
		if (!m_let_go && !m_own && pressable(widget) && scrolling(widget)) {
			m_let_go = true;
			const QPointer<QWidget> still(widget);
			if (!m_combo)
				release(widget, mouse);
			if (!still)
				return true;
			choose_nothing(widget);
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

	// What one finger does is decided here and nowhere else, for every area
	// asked for by qtkit_scroll_by_finger(). By Qt's own gesture each area under
	// it decided for itself, and gave the finger up for good where it went
	// sideways first.
	void follow(const QMouseEvent *mouse)
	{
		if (mouse->type() == QEvent::MouseButtonPress || mouse->type() == QEvent::MouseButtonDblClick) {
			// The second of two taps comes as both.
			if (mouse->timestamp() != m_began)
				put_down(mouse);
			return;
		}
		const quint64 before = m_places.isEmpty() ? m_began : m_places.last().at;
		const bool lifted = mouse->type() == QEvent::MouseButtonRelease;
		// On a busy phone a quick finger's whole way may come with its lift.
		// After any movement a lift is none: Android has a moving finger ahead of
		// where it is, by 33 pixels in a flick, which was then one backwards. Qt
		// makes a movement of that itself, before the release.
		const bool gone = !(lifted || m_lifting) || !m_moved;
		m_moved = true;
		if (gone)
			m_places << place{ mouse->timestamp(), mouse->globalPosition() };
		// Back to the last place before k_lately_ms: on a busy machine one may
		// be all there is.
		while (m_places.size() > 1 && m_places.at(1).at + k_lately_ms <= mouse->timestamp())
			m_places.removeFirst();
		m_lately = m_places.isEmpty() ? QPointF() : m_places.last().where - m_places.first().where;
		if (gone)
			go_on(mouse, before);
		if (lifted)
			end_scroll(true, mouse->timestamp());
	}

	void go_on(const QMouseEvent *mouse, quint64 before)
	{
		const QPointF by = mouse->globalPosition() - m_start;
		if (m_handle)
			drag_handle(by);
		else if (m_area)
			QScroller::scroller(m_area->viewport())->handleInput(QScroller::InputMove, along(by), qint64(mouse->timestamp()));
		else if (!m_own)
			begin_scroll(by, before, mouse->timestamp());
	}

	void put_down(const QMouseEvent *press)
	{
		// A lift nobody heard, as under a menu that opened.
		end_scroll(false, 0);
		m_down.start();
		m_began = press->timestamp();
		m_from = m_start = press->globalPosition();
		m_against = m_moved = m_lifting = false;
		m_places = { place{ m_began, m_from } };
		m_lately = QPointF();
		m_own = false;
		QWidget *on = QApplication::widgetAt(m_from.toPoint());
		m_under = areas_over(on);
		for (const QPointer<QAbstractScrollArea> &area : std::as_const(m_under))
			if (QTreeView *tree = qobject_cast<QTreeView *>(area.data()))
				tree->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
		m_caught = stop_running(m_under);
		if (m_caught)
			qCDebug(finger_log, "a finger stopped what was running on");
		m_slider = qobject_cast<QSlider *>(on);
		// A header's column and a dial go every way a finger does.
		m_own = on && (qobject_cast<QHeaderView *>(on->parentWidget()) || qobject_cast<QDial *>(on));
		QScrollBar *bar = qobject_cast<QScrollBar *>(on);
		if (bar && !m_under.isEmpty() && on_handle(bar))
			m_handle = bar;
	}

	// The areas scrolled by a finger that `widget` is in, or whose bar it is,
	// the innermost first.
	static QList<QPointer<QAbstractScrollArea>> areas_over(QWidget *widget)
	{
		QList<QPointer<QAbstractScrollArea>> over;
		for (QWidget *at = widget; at; at = at->isWindow() ? nullptr : at->parentWidget())
			if (QAbstractScrollArea *area = qobject_cast<QAbstractScrollArea *>(at); area && ours(area->viewport()))
				over << area;
		return over;
	}

	static bool stop_running(const QList<QPointer<QAbstractScrollArea>> &areas)
	{
		bool ran = false;
		for (const QPointer<QAbstractScrollArea> &area : areas) {
			QScroller *scroller = area ? QScroller::scroller(area->viewport()) : nullptr;
			if (!scroller || scroller->state() != QScroller::Scrolling)
				continue;
			ran = ran || QLineF(QPointF(), scroller->velocity()).length() > k_still;
			scroller->stop();
		}
		return ran;
	}

	// The way it mostly goes, where something can go that way; else the other,
	// so that a thumb drawn over a list in a bow scrolls it. A finger that
	// began against an end is waited for, and scrolls the way it then turns: a
	// table at its left took a bow for a way further left, and stood still.
	void begin_scroll(const QPointF &by, quint64 before, quint64 now)
	{
		const bool mostly = qAbs(by.x()) > qAbs(by.y());
		// A slider goes along itself, and across it the page does.
		if (m_slider && mostly == (m_slider->orientation() == Qt::Horizontal)) {
			if (qMax(qAbs(by.x()), qAbs(by.y())) > k_scroll_slop)
				m_own = true;
			return;
		}
		for (const bool across : { mostly, !mostly }) {
			const qreal gone = across ? by.x() : by.y();
			if (qAbs(gone) <= k_scroll_slop)
				continue;
			QAbstractScrollArea *area = that_goes(across, gone);
			if (!area)
				continue;
			if (!can_go(area, across, gone)) {
				// From here, so that turning back counts at once.
				(across ? m_start.rx() : m_start.ry()) += gone;
				m_against = true;
				continue;
			}
			// Drawn on against the end it drifts, and that is no other way.
			if (m_against && across != (qAbs(m_lately.x()) > qAbs(m_lately.y())))
				continue;
			m_across = across;
			qCDebug(finger_log, "a finger scrolls %s %s, after %g, %g", area->metaObject()->className(),
			        across ? "across" : "down or up", by.x(), by.y());
			// From where the finger was by then, or the content jumps to it.
			const QPointF slop = across ? QPointF(gone < 0 ? -k_scroll_slop : k_scroll_slop, 0)
			                            : QPointF(0, gone < 0 ? -k_scroll_slop : k_scroll_slop);
			QScroller *scroller = QScroller::scroller(area->viewport());
			scroller->stop();
			m_area = area;
			scroller->handleInput(QScroller::InputPress, along(slop), qint64(before));
			scroller->handleInput(QScroller::InputMove, along(by), qint64(now));
			if (!m_area || scroller->state() != QScroller::Dragging) {
				qCDebug(finger_log, "%s would not be scrolled", area->metaObject()->className());
				m_area = nullptr;
			}
			return;
		}
	}

	// The innermost that can go that way, or that could go back again.
	QAbstractScrollArea *that_goes(bool across, qreal gone) const
	{
		QAbstractScrollArea *at_its_end = nullptr;
		for (const QPointer<QAbstractScrollArea> &area : m_under) {
			if (!area)
				continue;
			if (can_go(area, across, gone))
				return area;
			const QScrollBar *bar = across ? area->horizontalScrollBar() : area->verticalScrollBar();
			if (!at_its_end && bar->maximum() > bar->minimum())
				at_its_end = area;
		}
		return at_its_end;
	}

	// A place for the scroller, off the way it is scrolled by nothing. Outside
	// the area, as one that begins on a slider is refused; and mirrored where the
	// area is, or it went against the finger.
	QPointF along(const QPointF &by) const
	{
		const qreal x = m_area->isRightToLeft() ? -by.x() : by.x();
		return QPointF(-100000, -100000) + (m_across ? QPointF(x, 0) : QPointF(0, by.y()));
	}

	void end_scroll(bool lifted, quint64 at)
	{
		if (m_handle && m_handle->isSliderDown())
			m_handle->setSliderDown(false);
		m_handle = nullptr;
		QAbstractScrollArea *area = std::exchange(m_area, nullptr);
		if (!area)
			return;
		QScroller *scroller = QScroller::scroller(area->viewport());
		if (!lifted) {
			scroller->stop();
			return;
		}
		m_area = area;
		const QPointF last = along(m_places.last().where - m_start);
		m_area = nullptr;
		scroller->handleInput(QScroller::InputRelease, last, qint64(at));
	}

	// Whether the finger has the bar's handle, and there is one to have. A
	// finger beside it scrolls the area as it would on the content: drawn up the
	// edge of a short list, the bar went the other way.
	bool on_handle(QScrollBar *bar)
	{
		if (qint64(bar->maximum()) - bar->minimum() < qint64(k_handle_pages - 1) * bar->pageStep())
			return false;
		QStyleOptionSlider option;
		option.initFrom(bar);
		option.orientation = bar->orientation();
		if (bar->orientation() == Qt::Horizontal)
			option.state |= QStyle::State_Horizontal;
		option.minimum = bar->minimum();
		option.maximum = bar->maximum();
		option.sliderPosition = option.sliderValue = bar->sliderPosition();
		option.singleStep = bar->singleStep();
		option.pageStep = bar->pageStep();
		option.upsideDown = bar->invertedAppearance();
		option.subControls = QStyle::SC_All;
		QStyle *style = bar->style();
		const QRect handle = style->subControlRect(QStyle::CC_ScrollBar, &option, QStyle::SC_ScrollBarSlider, bar);
		const QRect groove = style->subControlRect(QStyle::CC_ScrollBar, &option, QStyle::SC_ScrollBarGroove, bar);
		const bool across = bar->orientation() == Qt::Horizontal;
		const QPoint at = bar->mapFromGlobal(m_from).toPoint();
		const int length = across ? handle.width() : handle.height();
		const int off = across ? at.x() - handle.center().x() : at.y() - handle.center().y();
		m_room = (across ? groove.width() : groove.height()) - length;
		if (m_room <= 0 || qAbs(off) > qMax(length, k_handle) / 2)
			return false;
		m_had = bar->value();
		const bool mirrored = across && bar->isRightToLeft();
		m_back = option.upsideDown != mirrored;
		return true;
	}

	void drag_handle(const QPointF &by)
	{
		qreal gone = m_handle->orientation() == Qt::Horizontal ? by.x() : by.y();
		if (!m_handle->isSliderDown()) {
			if (qAbs(gone) <= k_scroll_slop)
				return;
			m_start += m_handle->orientation() == Qt::Horizontal ? QPointF(gone < 0 ? -k_scroll_slop : k_scroll_slop, 0)
			                                                    : QPointF(0, gone < 0 ? -k_scroll_slop : k_scroll_slop);
			gone += gone < 0 ? k_scroll_slop : -k_scroll_slop;
			m_handle->setSliderDown(true);
			// Who hears of it may do away with the bar.
			if (!m_handle)
				return;
		}
		const qreal range = qreal(m_handle->maximum()) - m_handle->minimum();
		const qreal to = m_had + (m_back ? -gone : gone) * range / m_room;
		m_handle->setSliderPosition(int(qBound(qreal(m_handle->minimum()), to, qreal(m_handle->maximum()))));
	}

	void release(QWidget *widget, const QMouseEvent *mouse)
	{
		const int before = std::exchange(s_sent_at, QThread::currentThread()->loopLevel());
		let_go(widget, mouse->modifiers());
		s_sent_at = before;
	}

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

	static bool rows(const QWidget *viewport)
	{
		const QAbstractItemView *view = qobject_cast<const QAbstractItemView *>(viewport->parent());
		return view && view->viewport() == viewport && !is_header(view) && ours(viewport);
	}

	static bool opens_menu(const QWidget *widget)
	{
		const QToolButton *tool = qobject_cast<const QToolButton *>(widget);
		const QPushButton *push = qobject_cast<const QPushButton *>(widget);
		return (tool && tool->menu() && tool->popupMode() == QToolButton::InstantPopup) || (push && push->menu());
	}

	// What takes a press for more than the beginning of a tap: a spin box's
	// arrow counts on for as long as it is held, a tab is turned to and a menu
	// opened, and the page then went from under each.
	bool waits(QWidget *widget) const
	{
		return to_read(widget) || rows(widget) ||
		       ((qobject_cast<QScrollBar *>(widget) || qobject_cast<QSlider *>(widget) ||
		         qobject_cast<QAbstractSpinBox *>(widget) || qobject_cast<QTabBar *>(widget) || opens_menu(widget)) &&
		        !areas_over(widget).isEmpty());
	}

	// A text takes every press for the beginning of a choice, and went on
	// choosing under the finger that dragged it; a list chooses the row, which
	// a program may open, before the finger has shown that it scrolls. So they
	// have none until the finger lifts where it was, a tap, or has been still
	// for the time of a hold. That chooses the word and then more of them; to a
	// list it is the press, for a menu or for its rows to be dragged.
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
		if (m_reading == reading::unknown && m_own && qobject_cast<QSlider *>(text)) {
			// Along itself: the slider's from here on, this movement too.
			m_hold.stop();
			press_late();
			return false;
		}
		// A slider is either's until the finger has gone one way or the other.
		if (m_reading == reading::unknown &&
		    (scrolling(text) || (strayed(mouse) && !qobject_cast<QSlider *>(text)))) {
			m_reading = reading::passing;
			m_hold.stop();
		}
		if (!lifted)
			return true;
		// Held, by the times the finger has, and the program too busy to see it
		// before the lift: taken for a tap it opened the link it was on.
		if (m_reading == reading::unknown && to_read(text) && mouse->timestamp() >= m_press.at + k_hold_ms) {
			const QPointer<QWidget> still(text);
			select_word();
			if (m_reading == reading::choosing) {
				forget_text();
				if (still)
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

	// The press that was held back, and the finger the widget's as any other is.
	void press_late()
	{
		const QPointer<QWidget> widget = std::exchange(m_text, nullptr);
		send(widget, m_press.type, Qt::LeftButton, m_press.at);
	}

	void held_still()
	{
		if (to_read(m_text)) {
			select_word();
			return;
		}
		if (qobject_cast<QScrollBar *>(m_text))
			return;
		// Where rows are dragged a hold is for that; elsewhere a finger that
		// goes on after a rest scrolls.
		const QAbstractItemView *view = qobject_cast<const QAbstractItemView *>(m_text->parent());
		m_own = !view || view->dragEnabled();
		qCDebug(finger_log, "a finger held on %s: pressed%s", m_text->metaObject()->className(),
		        m_own ? ", and it scrolls no more" : "");
		press_late();
	}

	void select_word()
	{
		if (m_text->property(k_holds).toBool())
			return;
		for (QWidget *at = m_text; at; at = at->isWindow() ? nullptr : at->parentWidget())
			if (QScroller::hasScroller(at))
				QScroller::scroller(at)->stop();
		m_own = true;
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
		const int before = std::exchange(s_sent_at, QThread::currentThread()->loopLevel());
		QApplication::sendEvent(text, &made);
		s_sent_at = before;
	}

	// What was chosen in a list before the press, which chooses the row it is
	// on. Qt puts back what was chosen as the scrolling began, which after a
	// hold is that row.
	void remember(const QWidget *viewport)
	{
		const QAbstractItemView *view = qobject_cast<const QAbstractItemView *>(viewport->parent());
		m_rows = view && view->viewport() == viewport && !is_header(view) ? view->selectionModel() : nullptr;
		m_chosen = m_rows ? m_rows->selection() : QItemSelection();
		m_current = m_rows ? QPersistentModelIndex(m_rows->currentIndex()) : QPersistentModelIndex();
	}
	void put_back(QWidget *viewport)
	{
		// The program is told, and may take the list away.
		const QPointer<QAbstractItemView> view = qobject_cast<QAbstractItemView *>(viewport->parent());
		if (!view || !m_rows || view->selectionModel() != m_rows)
			return;
		const bool scrolls = view->hasAutoScroll();
		view->setAutoScroll(false);
		const int before = std::exchange(s_sent_at, QThread::currentThread()->loopLevel());
		m_rows->select(m_chosen, QItemSelectionModel::ClearAndSelect);
		if (m_rows)
			m_rows->setCurrentIndex(m_current, QItemSelectionModel::NoUpdate);
		s_sent_at = before;
		if (view)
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

	// Scrollers a program has given its areas itself, one in another or in one
	// of ours: the page went with the finger, so to the list it stood still. The
	// innermost that can go that way keeps it.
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
		if (m_area) {
			for (QWidget *other : std::as_const(under))
				if (other != m_area->viewport())
					QScroller::scroller(other)->stop();
			return;
		}
		m_one = true;
		const bool across = qAbs(by.x()) > qAbs(by.y());
		for (QWidget *at : std::as_const(under)) {
			const QAbstractScrollArea *area = qobject_cast<const QAbstractScrollArea *>(at->parentWidget());
			if (!area || !can_go(area, across, across ? by.x() : by.y()))
				continue;
			for (QWidget *other : std::as_const(under))
				if (other != at)
					QScroller::scroller(other)->stop();
			return;
		}
	}

	static bool can_go(const QAbstractScrollArea *area, bool across, qreal gone)
	{
		const QScrollBar *bar = across ? area->horizontalScrollBar() : area->verticalScrollBar();
		// Read from the right, a finger to the right goes on.
		const bool on = (gone < 0) != (across && area->isRightToLeft());
		return on ? bar->value() < bar->maximum() : bar->value() > bar->minimum();
	}

	// Has a press of its own that a scroll takes back. A field and a text went
	// on choosing under the finger, and the next key wrote over what they chose; a
	// label opened its link.
	static bool pressable(const QWidget *widget)
	{
		const QWidget *area = widget->parentWidget();
		return qobject_cast<const QAbstractButton *>(widget) || qobject_cast<const QComboBox *>(widget) ||
		       qobject_cast<const QLineEdit *>(widget) || qobject_cast<const QLabel *>(widget) ||
		       qobject_cast<const QAbstractItemView *>(area) || qobject_cast<const QPlainTextEdit *>(area) ||
		       qobject_cast<const QTextEdit *>(area);
	}

	// The few pixels before the scroll may have chosen a letter.
	static void choose_nothing(QWidget *widget)
	{
		if (QLineEdit *line = qobject_cast<QLineEdit *>(widget)) {
			line->deselect();
		} else if (QPlainTextEdit *plain = qobject_cast<QPlainTextEdit *>(widget->parentWidget())) {
			QTextCursor cursor = plain->textCursor();
			cursor.clearSelection();
			plain->setTextCursor(cursor);
		} else if (QTextEdit *rich = qobject_cast<QTextEdit *>(widget->parentWidget())) {
			QTextCursor cursor = rich->textCursor();
			cursor.clearSelection();
			rich->setTextCursor(cursor);
		}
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
		const bool list = qobject_cast<QAbstractItemView *>(area) && !qobject_cast<QHeaderView *>(area);
		// A combo box's own list opens on a press and shuts on its release,
		// and with a scroller between it opened to nothing.
		if ((list || text) && !area->window()->inherits("QComboBoxPrivateContainer"))
			qtkit_scroll_by_finger(area);
	}

	QList<place> m_places;
	QPointF m_lately;
	QPointF m_from;
	QPointF m_start; // where the way it scrolls is counted from
	bool m_against = false;
	bool m_moved = false;
	bool m_lifting = false;
	quint64 m_began = 0;
	QElapsedTimer m_down; // since then, by a clock that can be read
	QList<QPointer<QAbstractScrollArea>> m_under;
	QPointer<QAbstractScrollArea> m_area; // that goes with the finger
	bool m_across = false;
	bool m_caught = false; // the finger stopped something, and is no tap
	bool m_own = false;    // what it was put down on keeps it, and nothing scrolls
	QPointer<QSlider> m_slider;
	QPointer<QScrollBar> m_handle;
	int m_had = 0, m_room = 1;
	bool m_back = false;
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
	static inline int s_sent_at = -1; // the loop an event is being sent in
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
			// First, as the button may be gone by its own release, and this too.
			if (std::exchange(m_finger, -1) >= 0)
				let_go(widget, Qt::NoModifier);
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

// The caret of the field that has the focus, scrolled into `area`.
void show_caret(QScrollArea *area)
{
	const QWidget *page = area->widget();
	const QWidget *field = area->window()->focusWidget();
	if (!page || !field || !page->isAncestorOf(field) || !field->isVisible() ||
	    !field->testAttribute(Qt::WA_InputMethodEnabled))
		return;
	const QRect caret = field->inputMethodQuery(Qt::ImCursorRectangle).toRect();
	const int y = field->mapTo(page, caret.center()).y();
	// All of a line, and of a longer text the part round the caret.
	const int round = qMin(field->height(), area->viewport()->height() / 2) / 2 + 8;
	area->ensureVisible(area->horizontalScrollBar()->value() + area->viewport()->width() / 2, y, 0, round);
}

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
				QTimer::singleShot(0, this, [this] { show_caret(m_area); });
		}
		return QObject::eventFilter(watched, event);
	}

private:
	QScrollArea *m_area;
};

class field_shower : public QObject {
public:
	explicit field_shower(QApplication &application) : QObject(&application)
	{
		connect(&application, &QApplication::focusChanged, this, &field_shower::soon);
		const QInputMethod *keyboard = QGuiApplication::inputMethod();
		// Not as it goes, which is somebody done with writing.
		const auto moved = [this, keyboard] {
			if (keyboard->isVisible())
				soon();
			else
				m_again.stop();
		};
		connect(keyboard, &QInputMethod::visibleChanged, this, moved);
		connect(keyboard, &QInputMethod::keyboardRectangleChanged, this, moved);
		m_again.setSingleShot(true);
		connect(&m_again, &QTimer::timeout, this, [this] {
			if (show() && ++m_shown < int(std::size(k_after_ms)))
				m_again.start(k_after_ms[m_shown]);
		});
	}

private:
	// The window is made lower for the keyboard some time after that has said
	// that it is there, and later on a busy phone.
	static constexpr int k_after_ms[] = { 0, 300, 500 };

	void soon()
	{
		m_shown = 0;
		m_left_at.clear();
		if (qtkit_in_window())
			m_again.start(k_after_ms[0]);
	}

	// Whether to look again.
	bool show()
	{
		const QWidget *field = QApplication::focusWidget();
		if (!field)
			return false;
		// Not under a finger, which may be scrolling to somewhere else.
		if (QApplication::mouseButtons() != Qt::NoButton)
			return true;
		// The window too, which may be the page itself.
		for (QWidget *up = field->parentWidget(); up; up = up->isWindow() ? nullptr : up->parentWidget())
			if (QScrollArea *area = qobject_cast<QScrollArea *>(up)) {
				const int was = area->verticalScrollBar()->value();
				// Nor where somebody has scrolled since the last look.
				if (m_left_at.value(area, was) != was)
					return false;
				show_caret(area);
				m_left_at.insert(area, area->verticalScrollBar()->value());
				if (area->verticalScrollBar()->value() != was)
					qCDebug(finger_log, "the page is scrolled from %d to %d, for the %s written in to be seen", was,
					        area->verticalScrollBar()->value(), field->metaObject()->className());
			}
		return true;
	}

	QTimer m_again;
	QHash<const QScrollArea *, int> m_left_at;
	int m_shown = 0;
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
		// For that a tree of rows that may differ in height asks each of them
		// for it at every change: 1.4 s for one more row of 20000. So with no
		// finger there it waits for the first one, in put_down().
		const QTreeView *tree = qobject_cast<const QTreeView *>(view);
		if (!tree || tree->uniformRowHeights() || qtkit_finger())
			view->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
		view->setHorizontalScrollMode(QAbstractItemView::ScrollPerPixel);
	}
	QWidget *viewport = area->viewport();
	QScroller *scroller = QScroller::scroller(viewport);
	QScroller::ungrabGesture(viewport);
	// Qt's own two fingers move the bars as well.
	viewport->ungrabGesture(Qt::PanGesture);
	viewport->setAttribute(Qt::WA_AcceptTouchEvents);
	scroller->setProperty(k_ours, int(QScroller::grabbedGesture(viewport)));
	QScrollerProperties held = scroller->scrollerProperties();
	// No bounce past the ends, which moves the area's whole frame.
	const QVariant never = QVariant::fromValue(QScrollerProperties::OvershootAlwaysOff);
	held.setScrollMetric(QScrollerProperties::HorizontalOvershootPolicy, never);
	held.setScrollMetric(QScrollerProperties::VerticalOvershootPolicy, never);
	// When it begins is decided before it is told. And one flick after another
	// went at three times the first one's speed, however slow the finger.
	held.setScrollMetric(QScrollerProperties::DragStartDistance, 0.0);
	held.setScrollMetric(QScrollerProperties::AcceleratingFlickMaximumTime, 0.0);
	// A slow flick runs on a little, where Qt stops it dead below 50 mm/s.
	held.setScrollMetric(QScrollerProperties::MinimumVelocity, k_still);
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

bool qtkit_finger_acts()
{
	return finger_filter::own_event();
}

int qtkit_finger_down_for()
{
	return finger_filter::instance().down_for();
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

void qtkit_keep_field_in_sight(QApplication &application)
{
	if (qtkit_once(application, "qtkit_keep_field_in_sight"))
		new field_shower(application);
}

void qtkit_keep_caret_in_sight(QScrollArea *area)
{
	if (area)
		area->viewport()->installEventFilter(new caret_keeper(area));
}
