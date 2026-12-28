// qtkit_fit.cpp -- see include/qtkit/qtkit_fit.h.

#include "qtkit/qtkit_fit.h"
#include "qtkit/qtkit_finger.h"
#include "qtkit/qtkit_full_screen.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_style.h"
#include "qtkit/qtkit_wrapping_label.h"
#include "qtkit_once.h"

#include <QApplication>
#include <QBoxLayout>
#include <QCalendarWidget>
#include <QCoreApplication>
#include <QDataStream>
#include <QDialog>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHeaderView>
#include <QHelpEvent>
#include <QInputMethod>
#include <QLoggingCategory>
#include <QMessageBox>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QScopedValueRollback>
#include <QScreen>
#include <QScrollBar>
#include <QSet>
#include <QSplitter>
#include <QStyle>
#include <QTableView>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>
#include <QWizard>

#include <algorithm>
#include <utility>

Q_LOGGING_CATEGORY(fit_log, "qtkit.fit", QtWarningMsg)

namespace {

class form_stacker : public QObject {
public:
	form_stacker(QFormLayout *form, QWidget *page, int below)
	    : QObject(page), m_form(form), m_page(page), m_below(below)
	{
		page->installEventFilter(this);
		// A page no layout has sized yet is 640 pixels or 100, and says
		// nothing; its first resize comes before it is seen.
		if (page->testAttribute(Qt::WA_Resized) || page->isVisible())
			fit(m_page->width());
	}

	// Before the window has a size, and is asked how large it would be: it
	// opened as high as with the labels beside the fields, was too narrow for
	// that, and had half of the form out of sight. `room` is what it will have
	// beside the form's own width, and `widest` what is over or under it, which
	// may make it wide enough by itself.
	void fit_ahead(int room, int widest)
	{
		const QWidget *window = m_page->window();
		if (!m_form || m_page->isVisible())
			return;
		if (window->testAttribute(Qt::WA_Resized)) {
			fit(window->width());
			return;
		}
		// Once for the rows there are, as finding out has the page laid out anew.
		int rows = 0;
		for (int row = 0; row < m_form->rowCount(); ++row)
			rows += m_form->isRowVisible(row);
		if (std::exchange(m_rows, rows) == rows)
			return;
		m_form->setRowWrapPolicy(QFormLayout::DontWrapRows);
		fit(qMax(qMax(m_page->sizeHint().width() + room, widest), window->minimumWidth()));
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		// Shown too: while it was hidden, as behind another tab, the size it
		// would like was asked for by a guess at its width.
		if (event->type() == QEvent::Resize || event->type() == QEvent::Show)
			fit(m_page->width());
		else if (event->type() == QEvent::Hide && m_form) {
			// Shown again it is asked anew, and Qt would answer as before.
			m_rows = -1;
			m_form->invalidate();
		}
		return QObject::eventFilter(watched, event);
	}

private:
	void fit(int width)
	{
		if (!m_form)
			return;
		const QFormLayout::RowWrapPolicy wanted =
		    width < m_below ? QFormLayout::WrapAllRows : QFormLayout::DontWrapRows;
		// On a change alone: setting it lays the page out again, and this
		// is asked at every pixel of a drag.
		if (m_form->rowWrapPolicy() == wanted)
			return;
		m_form->setRowWrapPolicy(wanted);
		// Once more, when the page has its new height: the rows were placed by
		// what a wrapped text needed at the width it had before, and it was cut.
		QTimer::singleShot(0, this, [this] {
			if (m_form)
				m_form->invalidate();
		});
	}

	QPointer<QFormLayout> m_form;
	QWidget *m_page;
	int m_below;
	int m_rows = -1;
};

}

qtkit_page_stack::qtkit_page_stack(QWidget *parent) : QStackedWidget(parent)
{
	connect(this, &QStackedWidget::currentChanged, this, [this] { updateGeometry(); });
}

QSize qtkit_page_stack::sizeHint() const
{
	const QWidget *page = currentWidget();
	const int edge = 2 * frameWidth();
	return page ? at_width(page->sizeHint().expandedTo(page->minimumSize()), false) + QSize(edge, edge) : QSize(0, 0);
}

QSize qtkit_page_stack::minimumSizeHint() const
{
	const QWidget *page = currentWidget();
	const int edge = 2 * frameWidth();
	return page ? at_width(page->minimumSizeHint().expandedTo(page->minimumSize()), true) + QSize(edge, edge)
	            : QSize(0, 0);
}

// A layout asks a stack nothing about a width, but the layout within it, which
// answers for the tallest page: so a stack says that it has none to be asked
// for, and its hints are for the width it was given.
QSize qtkit_page_stack::at_width(QSize hint, bool least) const
{
	const QWidget *page = currentWidget();
	if (!page->hasHeightForWidth() || !testAttribute(Qt::WA_Resized))
		return hint;
	// A stack within this one has said it already, for its page alone.
	if (least && qobject_cast<const QStackedWidget *>(page))
		return hint;
	const int wide = width() - 2 * frameWidth();
	// What a page would like is not the least it can do with: one with a text to
	// write in held the window to that text's own wish.
	const int high = least && page->layout() ? page->layout()->totalMinimumHeightForWidth(wide) : page->heightForWidth(wide);
	hint.setHeight(qMax(page->minimumHeight(), high));
	return hint;
}

void qtkit_page_stack::resizeEvent(QResizeEvent *event)
{
	QStackedWidget::resizeEvent(event);
	if (event->size().width() != event->oldSize().width() && currentWidget() && currentWidget()->hasHeightForWidth())
		updateGeometry();
}

int qtkit_page_stack::heightForWidth(int width) const
{
	const int edge = 2 * frameWidth();
	return currentWidget() && currentWidget()->hasHeightForWidth() ? currentWidget()->heightForWidth(width - edge) + edge
	                                                               : -1;
}

qtkit_tabs::qtkit_tabs(QWidget *parent)
    : QTabWidget(parent), m_stack(findChild<QStackedWidget *>(QString(), Qt::FindDirectChildrenOnly))
{
	connect(this, &QTabWidget::currentChanged, this, [this] { updateGeometry(); });
}

bool qtkit_tabs::hasHeightForWidth() const
{
	return currentWidget() && currentWidget()->hasHeightForWidth();
}

int qtkit_tabs::heightForWidth(int width) const
{
	if (!hasHeightForWidth())
		return -1;
	// The tabs and the frame are what is round the pages as they were last laid
	// out; until they have been, Qt reckons it.
	const QSize around = m_stack ? size() - m_stack->size() : QSize();
	if (!m_stack || m_stack->size().isEmpty() || !testAttribute(Qt::WA_Resized) || around.width() < 0 ||
	    around.height() < 0)
		return QTabWidget::heightForWidth(width);
	return qMax(currentWidget()->heightForWidth(width - around.width()), currentWidget()->minimumSizeHint().height()) +
	       around.height();
}

namespace {

void place_within(QWidget *window, const QPoint &at, const QScreen *screen)
{
	if (!screen)
		return;
	const QRect room = screen->availableGeometry();
	// Its frame is known once it has been shown, and none before that.
	const QSize size = window->frameGeometry().size();
	const QPoint placed(qMax(room.left(), qMin(at.x(), room.right() + 1 - size.width())),
	                    qMax(room.top(), qMin(at.y(), room.bottom() + 1 - size.height())));
	if (placed != window->pos())
		window->move(placed);
}

}

void qtkit_place_window(QWidget *window, const QPoint &at)
{
	// One not shown yet has no size of its own unless it was given one.
	if (!window->testAttribute(Qt::WA_Resized) && !window->isVisible())
		window->adjustSize();
	const QScreen *there = QGuiApplication::screenAt(at);
	place_within(window, at, there ? there : QGuiApplication::primaryScreen());
}

void qtkit_keep_on_screen(QWidget *window)
{
	// One that fills the screen is where it should be.
	if (window->isVisible() && !(window->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)))
		place_within(window, window->pos(), window->screen());
}

namespace {

class window_fitter : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() != QEvent::Show || event->spontaneous() || !watched->isWidgetType() || qtkit_in_window())
			return false;
		QWidget *window = static_cast<QWidget *>(watched);
		const Qt::WindowType type = window->windowType();
		if ((type != Qt::Window && type != Qt::Dialog) || (window->windowFlags() & Qt::FramelessWindowHint) ||
		    (window->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)) ||
		    window->property("qtkit_own_size").toBool())
			return false;
		// Its frame is not known before the window manager has seen it.
		constexpr QSize frame(20, 50);
		const QSize room = window->screen()->availableGeometry().size() - frame;
		const QSize fits = window->size().boundedTo(room).expandedTo(window->minimumSize());
		if (fits == window->size())
			return false;
		qCDebug(fit_log, "a %s of %d x %d opens at %d x %d, as its screen has no more", window->metaObject()->className(),
		        window->width(), window->height(), fits.width(), fits.height());
		window->resize(fits);
		if (window->testAttribute(Qt::WA_Moved))
			place_within(window, window->pos(), window->screen());
		return false;
	}
};

// Tells a heading of ours from one that a program made by the same name.
constexpr char given_property[] = "qtkit_given_heading";

class dialog_filler : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		// The program gave the dialog another layout, or a menu bar: the heading
		// lay over it.
		if (event->type() == QEvent::LayoutRequest && qobject_cast<QDialog *>(watched)) {
			QDialog *dialog = static_cast<QDialog *>(watched);
			QWidget *heading = dialog->findChild<QWidget *>(QStringLiteral("qtkit_heading"), Qt::FindDirectChildrenOnly);
			if (heading && heading->property(given_property).toBool() && (!dialog->layout() || dialog->layout()->menuBar() != heading)) {
				delete heading;
				qtkit_give_heading(dialog);
			}
		}
		// Said just before the window is, and the state is made with it.
		if (event->type() != QEvent::Show || event->spontaneous() || !qtkit_in_window())
			return false;
		QDialog *dialog = qobject_cast<QDialog *>(watched);
		// A message box makes itself as wide as its screen allows, after this:
		// what it asks for until then is its whole text in one line.
		if (!dialog || !dialog->isWindow() || qobject_cast<QMessageBox *>(dialog) || dialog->property("qtkit_own_size").toBool() ||
		    (dialog->windowState() & (Qt::WindowMaximized | Qt::WindowFullScreen)))
			return false;
		const QSize room = dialog->screen()->availableGeometry().size() * 2 / 3;
		const QSize asked = dialog->size().expandedTo(dialog->sizeHint());
		if (asked.width() > room.width() || asked.height() > room.height()) {
			qCDebug(fit_log, "a %s of %d x %d is given the whole screen", dialog->metaObject()->className(),
			        asked.width(), asked.height());
			// A least size meant for a desktop kept it wider than the screen, with
			// its buttons past the edge (hydra). What its layout needs stays.
			const QSize least = dialog->minimumSize().boundedTo(dialog->screen()->availableGeometry().size());
			if (least != dialog->minimumSize()) {
				qCDebug(fit_log, "its least size, %d x %d, is more than the screen has", dialog->minimumWidth(),
				        dialog->minimumHeight());
				dialog->setMinimumSize(least);
			}
			dialog->setWindowState(dialog->windowState() | Qt::WindowMaximized);
			qtkit_give_heading(dialog);
		}
		return false;
	}
};

// How high what stands over and under `widget` is, in the box layouts of its
// window from it outwards, at this width; -1 where `layout` has it not.
int height_beside(QLayout *layout, const QWidget *widget, int width)
{
	const QBoxLayout *box = qobject_cast<const QBoxLayout *>(layout);
	const QMargins round = layout->contentsMargins();
	int inside = -1, beside = 0, shown = 0;
	for (int at = 0; at < layout->count(); ++at) {
		QLayoutItem *item = layout->itemAt(at);
		if (item->widget() == widget) {
			inside = 0;
			++shown;
		} else if (const int deeper = item->layout() ? height_beside(item->layout(), widget, width) : -1; deeper >= 0) {
			inside = deeper;
			++shown;
		} else if (!item->isEmpty()) {
			beside += item->hasHeightForWidth() ? item->heightForWidth(width - round.left() - round.right())
			                                    : item->sizeHint().height();
			++shown;
		}
	}
	if (inside < 0)
		return -1;
	inside += round.top() + round.bottom();
	const bool column = box && (box->direction() == QBoxLayout::TopToBottom || box->direction() == QBoxLayout::BottomToTop);
	return column ? inside + beside + (shown - 1) * qMax(0, box->spacing()) : inside;
}

// The width that what is over or under `widget` in this layout would like, and
// -1 where it is not in it.
int widest_over(QLayout *layout, const QWidget *widget)
{
	const QBoxLayout *box = qobject_cast<const QBoxLayout *>(layout);
	const bool column = box && (box->direction() == QBoxLayout::TopToBottom || box->direction() == QBoxLayout::BottomToTop);
	int inside = -1, others = 0;
	for (int at = 0; at < layout->count(); ++at) {
		QLayoutItem *item = layout->itemAt(at);
		if (item->widget() == widget)
			inside = 0;
		else if (const int deeper = item->layout() ? widest_over(item->layout(), widget) : -1; deeper >= 0)
			inside = deeper;
		else if (!item->isEmpty())
			others = qMax(others, item->sizeHint().width());
	}
	return inside < 0 ? -1 : column ? qMax(inside, others) : inside;
}

}

qtkit_form_area::qtkit_form_area(QWidget *form, QWidget *parent) : QScrollArea(parent)
{
	setWidgetResizable(true);
	setFrameShape(QFrame::NoFrame);
	if (form)
		setWidget(form);
	// A window made lower, as by a phone's keyboard, keeps what is written in.
	qtkit_keep_caret_in_sight(this);
}

bool qtkit_form_area::event(QEvent *event)
{
	// Of a form with a field the area is no stop of its own: it had the focus as
	// a dialog opened, and what was typed went nowhere. The keys that scroll
	// come to it from a field that has no use for them. One whose fields are all
	// off is only read, and is scrolled by keys as before.
	if (event->type() == QEvent::Show && widget() && focusPolicy() == Qt::StrongFocus) {
		const QList<QWidget *> all = widget()->findChildren<QWidget *>();
		if (std::any_of(all.begin(), all.end(), [](const QWidget *each) {
			return each->isEnabled() && !each->isHidden() && (each->focusPolicy() & Qt::TabFocus);
		}))
			setFocusPolicy(Qt::NoFocus);
	}
	return QScrollArea::event(event);
}

QSize qtkit_form_area::sizeHint() const
{
	const QWidget *form = widget();
	// Asked what is beside it, another of these in the window asks this one.
	static bool asking = false;
	if (!form || asking)
		return QScrollArea::sizeHint();
	const QScopedValueRollback<bool> once(asking, true);
	for (QObject *each : form->children()) {
		form_stacker *stacker = dynamic_cast<form_stacker *>(each);
		if (!stacker)
			continue;
		int widest = 0;
		for (const QWidget *inner = this; !inner->isWindow() && inner->parentWidget(); inner = inner->parentWidget())
			if (QLayout *layout = inner->parentWidget()->layout())
				widest = qMax(widest, widest_over(layout, inner));
		stacker->fit_ahead(verticalScrollBar()->sizeHint().width(), widest);
	}
	const QSize wanted = form->sizeHint().expandedTo(form->minimumSizeHint());
	const int frame = 2 * frameWidth();
	// Room for the bar down the side, there or not: where it comes it would
	// take the form's own, and bring the one along the bottom with it.
	QSize size(wanted.width() + verticalScrollBar()->sizeHint().width() + frame,
	           (form->hasHeightForWidth() ? form->heightForWidth(wanted.width()) : wanted.height()) + frame);
	const QScreen *on = screen();
	if (!on)
		return size;
	const QSize most = on->availableGeometry().size() * 9 / 10;
	size.setWidth(qMin(size.width(), most.width()));
	int beside = 0;
	for (const QWidget *inner = this; !inner->isWindow() && inner->parentWidget(); inner = inner->parentWidget())
		if (QLayout *layout = inner->parentWidget()->layout())
			beside += qMax(0, height_beside(layout, inner, size.width()));
	// Some of the form always, whatever stands round it.
	size.setHeight(qMin(size.height(), qMax(most.height() - beside, minimumSizeHint().height())));
	return size;
}

bool qtkit_form_area::eventFilter(QObject *watched, QEvent *event)
{
	if (watched == widget() && event->type() == QEvent::LayoutRequest)
		updateGeometry();
	return QScrollArea::eventFilter(watched, event);
}

qtkit_elided_label::qtkit_elided_label(QWidget *parent) : qtkit_elided_label(QString(), parent) {}

qtkit_elided_label::qtkit_elided_label(const QString &text, QWidget *parent) : QLabel(text, parent)
{
	setTextFormat(Qt::PlainText);
}

void qtkit_elided_label::set_elide(Qt::TextElideMode mode)
{
	m_mode = mode;
	update();
}

QString qtkit_elided_label::shown() const
{
	// To the contents: a status bar's panel has a frame, and text cut to the
	// outer width ran under it.
	const int room = contentsRect().width() - 2 * margin() - qMax(0, indent());
	return fontMetrics().elidedText(text().simplified(), m_mode, qMax(0, room));
}

QSize qtkit_elided_label::minimumSizeHint() const
{
	// Room for the ellipsis and a few letters, whatever the text.
	const QSize whole = QLabel::minimumSizeHint();
	return QSize(qMin(whole.width(), fontMetrics().averageCharWidth() * 4 + 2 * (margin() + frameWidth())),
	             whole.height());
}

void qtkit_elided_label::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	drawFrame(&painter);
	const int edge = margin();
	QRect within = contentsRect().adjusted(edge, edge, -edge, -edge);
	const Qt::Alignment aligned = QStyle::visualAlignment(layoutDirection(), alignment());
	if (indent() > 0 && (aligned & Qt::AlignLeft))
		within.setLeft(within.left() + indent());
	if (indent() > 0 && (aligned & Qt::AlignRight))
		within.setRight(within.right() - indent());
	style()->drawItemText(&painter, within, int(aligned), palette(), isEnabled(), shown(),
	                      foregroundRole());
}

bool qtkit_elided_label::event(QEvent *event)
{
	if (event->type() == QEvent::ToolTip && toolTip().isEmpty() && shown() != text()) {
		// Escaped, or a name with a tag in it is shown as markup.
		QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(),
		                   Qt::mightBeRichText(text()) ? text().toHtmlEscaped() : text(), this);
		return true;
	}
	return QLabel::event(event);
}

void qtkit_stack_form(QFormLayout *form, QWidget *page, int below)
{
	if (form && page)
		new form_stacker(form, page, below);
}

qtkit_fold::qtkit_fold(const QString &title, QWidget *parent) : QWidget(parent)
{
	m_heading = new QToolButton(this);
	m_heading->setText(title);
	m_heading->setCheckable(true);
	m_heading->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_heading->setArrowType(Qt::RightArrow);
	m_heading->setAutoRaise(true);
	QFont bold = m_heading->font();
	bold.setBold(true);
	m_heading->setFont(bold);
	m_body = new QWidget(this);
	m_rows = new QVBoxLayout(m_body);
	m_rows->setContentsMargins(0, 0, 0, 0);
	m_body->hide();
	QVBoxLayout *column = new QVBoxLayout(this);
	column->setContentsMargins(0, 0, 0, 0);
	column->addWidget(m_heading);
	column->addWidget(m_body);
	connect(m_heading, &QToolButton::toggled, this, [this](bool open) {
		m_heading->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
		m_body->setVisible(open);
		Q_EMIT toggled(open);
	});
}

bool qtkit_fold::is_open() const
{
	return m_heading->isChecked();
}

void qtkit_fold::set_open(bool open)
{
	m_heading->setChecked(open);
}

QStringList qtkit_not_compact(QWidget *view, const QSize &size)
{
	const QSize was = view->size();
	const bool shown = view->isVisible();
	view->resize(size);
	view->show();
	QCoreApplication::processEvents();
	const auto passed = [view](const QWidget *widget) {
		for (const QWidget *at = widget; at; at = at == view ? nullptr : at->parentWidget())
			if (at->property("qtkit_roomy").toBool())
				return true;
		return false;
	};
	QStringList found;
	for (QWidget *widget : view->findChildren<QWidget *>()) {
		if (!widget->isVisibleTo(view) || passed(widget))
			continue;
		const QString name = widget->objectName().isEmpty() ? widget->accessibleName() : widget->objectName();
		if (const QLabel *label = qobject_cast<QLabel *>(widget)) {
			// One given a least height keeps a place, as for a picture.
			if (label->text().isEmpty() && label->pixmap().isNull() && label->height() > 1 &&
			    label->minimumHeight() == 0)
				found << QStringLiteral("label \"%1\" has nothing to say and is %2 px tall")
				             .arg(name).arg(label->height());
		} else if (const QTableView *table = qobject_cast<QTableView *>(widget)) {
			const int row = table->verticalHeader()->defaultSectionSize();
			if (row > table->fontMetrics().height() + 8 && !qobject_cast<QCalendarWidget *>(table->parentWidget()))
				found << QStringLiteral("table \"%1\" has rows of %2 px for text of %3")
				             .arg(name).arg(row).arg(table->fontMetrics().height());
		} else if (const QPushButton *button = qobject_cast<QPushButton *>(widget)) {
			if (button->width() > button->sizeHint().width() + 8)
				found << QStringLiteral("button \"%1\" is %2 px wide and wants %3")
				             .arg(button->text()).arg(button->width()).arg(button->sizeHint().width());
			if (button->height() > button->fontMetrics().height() + 20)
				found << QStringLiteral("button \"%1\" is %2 px tall").arg(button->text()).arg(button->height());
		} else if (widget->metaObject() == &QWidget::staticMetaObject && widget->layout() && !widget->isWindow() &&
		           widget->layout()->contentsMargins().top() > 0 &&
		           // A page of its own, in a stack, a tab or a scroll area.
		           !qobject_cast<QStackedWidget *>(widget->parentWidget()) &&
		           !widget->parentWidget()->objectName().startsWith(QLatin1String("qt_"))) {
			found << QStringLiteral("box \"%1\" at %2,%3 repeats the margin of what it is in")
			             .arg(name).arg(widget->x()).arg(widget->y());
		}
	}
	view->resize(was);
	if (!shown)
		view->hide();
	QCoreApplication::processEvents();
	return found;
}

void qtkit_fit_windows_to_screen(QApplication &application)
{
	if (qtkit_once(application, "qtkit_fit_windows_to_screen"))
		application.installEventFilter(new window_fitter(&application));
}

namespace {

class window_keeper : public QObject {
public:
	window_keeper(QWidget *window, std::function<QByteArray(const QString &)> load,
	              std::function<void(const QString &, const QByteArray &)> save)
	    : QObject(window), m_window(window), m_save(std::move(save))
	{
		setObjectName(QStringLiteral("qtkit_window_keeper"));
		if (!qtkit_in_window()) {
			const QByteArray was = load(window_name());
			if (!was.isEmpty() && !window->restoreGeometry(was))
				qCInfo(fit_log, "where the window was, %d bytes, cannot be read: it opens as it is made", int(was.size()));
		}
		for (QSplitter *splitter : window->findChildren<QSplitter *>()) {
			if (splitter->objectName().isEmpty())
				continue;
			const QByteArray was = load(splitter->objectName());
			if (!was.isEmpty() && !put_back(splitter, was))
				qCInfo(fit_log, "how the splitter %s was, %d bytes, is of other panes or cannot be read: it is left as it is made",
				       qPrintable(splitter->objectName()), int(was.size()));
			m_splitters << splitter;
			connect(splitter, &QSplitter::splitterMoved, this, [this, splitter] {
				m_moved.insert(splitter->objectName());
				m_wait.start();
			});
		}
		m_wait.setSingleShot(true);
		m_wait.setInterval(500);
		connect(&m_wait, &QTimer::timeout, this, &window_keeper::keep);
		connect(qApp, &QCoreApplication::aboutToQuit, this, &window_keeper::keep_now);
		window->installEventFilter(this);
	}

protected:
	bool eventFilter(QObject *, QEvent *event) override
	{
		switch (event->type()) {
		case QEvent::Move:
		case QEvent::Resize:
		case QEvent::WindowStateChange:
			if (m_window->isVisible())
				m_wait.start();
			break;
		case QEvent::Show:
			if (m_known.isEmpty())
				m_opened_large = large();
			m_wait.start();
			break;
		case QEvent::Close:
			keep_now();
			break;
		default:
			break;
		}
		return false;
	}

private:
	static QString window_name() { return QStringLiteral("window"); }

	bool large() const { return m_window->isMaximized() || m_window->isFullScreen(); }

	// The sizes alone. Qt's state has what the program set beside them, as it
	// was when the state was kept, and a pane that has been added since is
	// nothing wide.
	static bool put_back(QSplitter *splitter, const QByteArray &was)
	{
		QDataStream stream(was);
		qint32 marker = 0, version = 0;
		QList<int> sizes;
		stream >> marker >> version >> sizes;
		if (stream.status() != QDataStream::Ok || sizes.size() != splitter->count())
			return false;
		const Qt::Orientation way = splitter->orientation();
		// The style's own unless the program chose another, or a finger's was
		// never to be had.
		const int usual = splitter->style()->pixelMetric(QStyle::PM_SplitterWidth, nullptr, splitter);
		const int handle = splitter->handleWidth() == usual ? -1 : splitter->handleWidth();
		const bool collapsible = splitter->childrenCollapsible(), opaque = splitter->opaqueResize();
		const bool done = splitter->restoreState(was);
		splitter->setOrientation(way);
		splitter->setHandleWidth(handle);
		splitter->setChildrenCollapsible(collapsible);
		splitter->setOpaqueResize(opaque);
		return done;
	}

	void keep_now()
	{
		if (!m_wait.isActive())
			return;
		m_wait.stop();
		keep();
	}

	void keep()
	{
		if (!qtkit_in_window() && !qtkit_fills_screen(m_window)) {
			const QByteArray now = m_window->saveGeometry();
			// What it opened as, once a window manager has had its say, is
			// nobody's choice. But made as large as the screen, it is one.
			const bool first = m_known.isEmpty();
			if (first ? large() != m_opened_large : now != m_known)
				m_save(window_name(), now);
			m_known = now;
		}
		for (const QPointer<QSplitter> &splitter : std::as_const(m_splitters))
			if (splitter && m_moved.remove(splitter->objectName()))
				m_save(splitter->objectName(), splitter->saveState());
	}

	QWidget *m_window;
	std::function<void(const QString &, const QByteArray &)> m_save;
	QList<QPointer<QSplitter>> m_splitters;
	QSet<QString> m_moved;
	QByteArray m_known;
	bool m_opened_large = false;
	QTimer m_wait;
};

}

void qtkit_keep_window(QWidget *window, std::function<QByteArray(const QString &name)> load,
                       std::function<void(const QString &name, const QByteArray &bytes)> save)
{
	if (window && load && save &&
	    !window->findChild<QObject *>(QStringLiteral("qtkit_window_keeper"), Qt::FindDirectChildrenOnly))
		new window_keeper(window, std::move(load), std::move(save));
}

namespace {

class way_maker : public QObject {
public:
	explicit way_maker(QWidget *part) : QObject(part), m_part(part)
	{
		part->installEventFilter(this);
		connect(qApp, &QApplication::focusChanged, this, [this] { look(); });
		follow();
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (watched == m_part && (event->type() == QEvent::Show || event->type() == QEvent::ParentChange))
			follow();
		// A program may have the keyboard as its layout's margin instead.
		if (watched == m_window && (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest)) {
			measure();
			look();
		}
		return false;
	}

private:
	// Since 6.9 the window is as high as before with the keyboard up, which is in
	// the part of it that Qt has the contents keep clear of; that is told of as a
	// resize.
	int room() const
	{
		QMargins kept = m_window->contentsMargins();
		if (const QLayout *layout = m_window->layout())
			kept = kept | layout->contentsMargins();
		return m_window->height() - kept.top() - kept.bottom();
	}

	// The most it has had at this width, turned or in half a screen. Not what the
	// screen has to give, which Android says is less by the keyboard as well; that
	// is asked for all of it where the window is turned with the keyboard up.
	void measure()
	{
		if (m_window->width() != m_across) {
			m_across = m_window->width();
			m_full = QGuiApplication::inputMethod()->isVisible() ? m_window->screen()->geometry().height() : 0;
		}
		m_full = qMax(m_full, room());
	}

	void follow()
	{
		QWidget *window = m_part->window();
		if (window == m_window)
			return;
		if (m_window && m_window != m_part)
			m_window->removeEventFilter(this);
		m_window = window;
		if (window != m_part)
			window->installEventFilter(this);
		m_across = -1;
		measure();
	}

	// By the room and not by the keyboard, of which Qt's word on Android is
	// wrong as it comes and goes.
	bool low() const { return room() < m_full * 3 / 4; }

	void look()
	{
		if (!m_window || !m_window->isVisible() || !qtkit_in_window())
			return;
		if (m_away) {
			if (low())
				return;
			m_away = false;
			m_part->show();
			return;
		}
		const QWidget *in = m_window->focusWidget();
		if (m_part->isHidden() || !in || in != QApplication::focusWidget() || !in->testAttribute(Qt::WA_InputMethodEnabled) ||
		    m_part->isAncestorOf(in) || !low())
			return;
		qCDebug(fit_log, "%s \"%s\" makes way for the keyboard, which leaves %d of %d", m_part->metaObject()->className(),
		        qPrintable(m_part->objectName()), room(), m_full);
		m_away = true;
		m_part->hide();
	}

	QWidget *m_part;
	QPointer<QWidget> m_window;
	int m_across = -1, m_full = 0;
	bool m_away = false;
};

}

void qtkit_make_way(QWidget *part)
{
	if (part)
		new way_maker(part);
}

// Where a layout keeps its menu bar, which is over all of it in every kind.
QWidget *qtkit_give_heading(QDialog *dialog)
{
	QLayout *layout = dialog ? dialog->layout() : nullptr;
	if (!layout || layout->menuBar() || dialog->windowTitle().isEmpty() || qobject_cast<QWizard *>(dialog) ||
	    dialog->property("qtkit_own_heading").toBool())
		return nullptr;
	QWidget *heading = new QWidget(dialog);
	heading->setObjectName(QStringLiteral("qtkit_heading"));
	heading->setProperty(given_property, true);
	QHBoxLayout *row = new QHBoxLayout(heading);
	row->setContentsMargins(0, 0, 8, 0);
	QToolButton *back = new QToolButton(heading);
	back->setObjectName(QStringLiteral("qtkit_heading_back"));
	back->setIcon(dialog->style()->standardIcon(QStyle::SP_ArrowBack));
	back->setAutoRaise(true);
	back->setMinimumSize(qtkit_style::k_target, qtkit_style::k_target);
	back->setAccessibleName(QCoreApplication::translate("qtkit_heading", "Close"));
	QObject::connect(back, &QToolButton::clicked, dialog, &QDialog::reject);
	row->addWidget(back);
	qtkit_wrapping_label *title = new qtkit_wrapping_label(heading);
	title->setObjectName(QStringLiteral("qtkit_heading_title"));
	title->setTextFormat(Qt::PlainText);
	QFont bold = title->font();
	bold.setBold(true);
	title->setFont(bold);
	// "[*]" is where a changed document's star goes.
	const auto say = [dialog, title] { title->setText(dialog->windowTitle().remove(QLatin1String("[*]"))); };
	say();
	QObject::connect(dialog, &QWidget::windowTitleChanged, title, say);
	row->addWidget(title, 1);
	layout->setMenuBar(heading);
	// It is no place to begin, in a dialog that has just given its focus.
	back->setFocusPolicy(Qt::TabFocus);
	heading->show();
	return heading;
}

void qtkit_fill_screen_by_dialogs(QApplication &application)
{
	if (qtkit_once(application, "qtkit_fill_screen_by_dialogs"))
		application.installEventFilter(new dialog_filler(&application));
}
