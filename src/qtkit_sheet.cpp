// qtkit_sheet.cpp -- see include/qtkit/qtkit_sheet.h.

#include "qtkit/qtkit_sheet.h"
#include "qtkit_once.h"

#include "qtkit/qtkit_finger.h"
#include "qtkit/qtkit_style.h"
#include "qtkit/qtkit_wrapping_label.h"

#include <QAbstractSpinBox>
#include <QAccessible>
#include <QAccessibleWidget>
#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QCloseEvent>
#include <QContextMenuEvent>
#include <QEventLoop>
#include <QFrame>
#include <QGuiApplication>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QLoggingCategory>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPersistentModelIndex>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QScrollArea>
#include <QScopeGuard>
#include <QScrollBar>
#include <QTextDocument>
#include <QTextEdit>
#include <QToolButton>
#include <QTreeView>
#include <QVBoxLayout>
#include <QWindow>

#include <deque>
#include <memory>

namespace {

Q_LOGGING_CATEGORY(sheet_log, "qtkit.sheet", QtInfoMsg)

#ifdef Q_OS_ANDROID
bool in_window = true;
#else
bool in_window = false;
#endif

QPointer<QWidget> open_one;

// Over the whole window, what is behind it dimmed, with one panel at the
// bottom, where a thumb is.
class sheet : public QWidget {
public:
	sheet(QWidget *window, QWidget *under) : QWidget(window), m_window(window), m_under(under)
	{
		setObjectName(QStringLiteral("qtkit_sheet"));
		setAttribute(Qt::WA_DeleteOnClose);
		m_panel = new QFrame(this);
		m_panel->setFrameShape(QFrame::StyledPanel);
		m_panel->setAutoFillBackground(true);
		m_content = new QVBoxLayout(m_panel);
		m_panel->installEventFilter(this);
		window->installEventFilter(this);
		m_had = window->focusWidget();
	}
	// Gone with its window, which closes nothing in it. Said once the window is
	// gone whole: what hears it may be half of what is being taken down.
	~sheet() override
	{
		if (m_closed && qApp) {
			qCDebug(sheet_log, "a sheet went with its window; taken as closed");
			QMetaObject::invokeMethod(qApp, std::exchange(m_closed, nullptr), Qt::QueuedConnection);
		}
	}

	QVBoxLayout *content() const { return m_content; }
	void on_closed(std::function<void()> closed) { m_closed = std::move(closed); }
	// Its rows changed, and with them its height.
	void place()
	{
		if (!m_window)
			return;
		setGeometry(m_window->rect());
		const QRect usable = rect().marginsRemoved(kept_clear());
		const int wide = qMin(usable.width(), 560);
		const int wanted = m_content->hasHeightForWidth() ? m_content->totalHeightForWidth(wide)
		                                                  : m_panel->sizeHint().height();
		const int high = qMin(wanted, usable.height() * 7 / 10);
		m_panel->setGeometry(usable.x() + (usable.width() - wide) / 2, usable.bottom() + 1 - high, wide, high);
	}
	void open()
	{
		place();
		raise();
		show();
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		// Its margins as well as its size: a phone's keyboard gone, and the
		// margin with it a moment later, the sheet stayed in mid-screen
		// (fuzzypickles, 2026-12-24).
		if (watched == m_window && (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest))
			place();
		if (watched == m_panel && event->type() == QEvent::LayoutRequest)
			place();
		// The program put the window away, which leaves nobody to answer; not
		// a window made small, which is said to be hidden as well.
		if (watched == m_window && event->type() == QEvent::Hide && !event->spontaneous())
			QMetaObject::invokeMethod(this, &QWidget::close, Qt::QueuedConnection);
		return QWidget::eventFilter(watched, event);
	}

	void closeEvent(QCloseEvent *event) override
	{
		QWidget::closeEvent(event);
		if (open_one == this)
			open_one = m_under && m_under->isVisible() ? m_under : nullptr;
		give_focus_back();
		// Qt hides it after this, and it stood over the window for as long as a
		// dialog that is opened by what was chosen.
		hide();
		// After it has stopped being the open one: what is said may open
		// another, which must not close this again on its way in.
		if (std::function<void()> said = std::exchange(m_closed, nullptr))
			said();
	}

	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		painter.fillRect(rect(), QColor(0, 0, 0, 96));
	}

	// Closed by a whole tap outside it. Back's gesture begins as a finger at
	// the edge: closed by the press, it was gone when Back came, which then
	// left the program.
	// And by a tap alone: one swipe in seven ends as a finger lifted and not
	// as one taken away, and the Back after it then went a step further.
	void mousePressEvent(QMouseEvent *event) override
	{
		m_pressed = outside(event);
		m_from = event->position();
	}
	void mouseReleaseEvent(QMouseEvent *event) override
	{
		const qreal moved = (event->position() - m_from).manhattanLength();
		if (std::exchange(m_pressed, false) && outside(event) && moved <= 2 * QApplication::startDragDistance())
			close();
	}

	void keyPressEvent(QKeyEvent *event) override
	{
		if (event->key() == Qt::Key_Escape)
			close();
		else
			QWidget::keyPressEvent(event);
	}

	// Under a menu of Qt's no shortcut of the window works. Back is above the
	// others in Qt's numbers, and the volume and its like, which are Android's.
	bool event(QEvent *event) override
	{
		if (event->type() == QEvent::ShortcutOverride && static_cast<QKeyEvent *>(event)->key() < Qt::Key_Back) {
			event->accept();
			return true;
		}
		return QWidget::event(event);
	}

	// Tab went to what is behind, dimmed, and Escape then closed nothing.
	bool focusNextPrevChild(bool next) override
	{
		QWidget *from = window()->focusWidget();
		if (!from || !isAncestorOf(from))
			from = this;
		for (QWidget *at = from;;) {
			at = next ? at->nextInFocusChain() : at->previousInFocusChain();
			if (at == from)
				return true;
			if (isAncestorOf(at) && at->isVisible() && at->isEnabled() && (at->focusPolicy() & Qt::TabFocus)) {
				at->setFocus(next ? Qt::TabFocusReason : Qt::BacktabFocusReason);
				return true;
			}
		}
	}

private:
	// Before anything is told of the closing, which may put it elsewhere. Left to
	// Qt it went to the window's first field, and what was typed next with it.
	void give_focus_back()
	{
		QWidget *in = window()->focusWidget();
		if (!in || !isAncestorOf(in))
			return;
		// Not isVisible(): the window may be the one that has been put away.
		if (m_had && m_had->window() == window() && m_had->isVisibleTo(window()) && m_had->isEnabled())
			m_had->setFocus(Qt::PopupFocusReason);
		else
			in->clearFocus();
	}

	bool outside(const QMouseEvent *event) const
	{
		const QPoint at = event->position().toPoint();
		return rect().contains(at) && !m_panel->geometry().contains(at);
	}

	// What of the window the panel stays out of; what is behind is dimmed to
	// the edges. A phone's bars are in the layout's margins where the program
	// puts them there. Where Qt does, by the window's safe area, they are not
	// (a QMainWindow has none to see), and Qt keeps no QFrame clear of them:
	// the last row lay under the gesture bar, which took the tap (beerssh,
	// 2026-12-18).
	QMargins kept_clear() const
	{
		QMargins margins = m_window->layout() ? m_window->layout()->contentsMargins() : QMargins();
#if QT_VERSION >= QT_VERSION_CHECK(6, 9, 0)
		if (const QWindow *handle = m_window->windowHandle())
			margins = margins | handle->safeAreaMargins();
#endif
		return margins;
	}

	QPointer<QWidget> m_window;
	QPointer<QWidget> m_under;
	QPointer<QWidget> m_had; // the focus, as it opened
	QFrame *m_panel;
	QVBoxLayout *m_content;
	std::function<void()> m_closed;
	bool m_pressed = false;
	QPointF m_from;
};

// Closes what is open until `stays` says of one that it does. One closed leaves
// the one it was over open: closed once, a list over a picker left the picker
// standing with nobody knowing of it, and Back went past it. What a closing
// opens is closed too, a few times over and not for ever.
template <class kept> void close_to(kept stays)
{
	for (int most = 16; most > 0 && open_one && !stays(open_one.data()); --most) {
		const QPointer<QWidget> closing = open_one;
		closing->close();
		if (open_one == closing)
			open_one = nullptr;
	}
}

sheet *new_sheet(QWidget *context)
{
	if (!context) {
		qCWarning(sheet_log, "a sheet with no widget to say which window it goes in is not shown");
		return nullptr;
	}
	// One at a time, but for one opened from inside what is open, which goes
	// over it: a picker's own list closed the picker.
	const QPointer<QWidget> from(context);
	close_to([from](QWidget *open) { return !from || open->isAncestorOf(from); });
	if (!from) {
		qCInfo(sheet_log, "what a sheet was for went as the one before it closed; not shown");
		return nullptr;
	}
	sheet *made = new sheet(from->window(), open_one);
	open_one = made;
	return made;
}

// As tall as its rows, where QListWidget's hint is 192 pixels whatever it
// holds.
class row_list : public QListWidget {
public:
	using QListWidget::QListWidget;
	QSize sizeHint() const override
	{
		int high = 2 * frameWidth();
		for (int row = 0; row < count(); ++row)
			high += sizeHintForRow(row);
		return QSize(QListWidget::sizeHint().width(), high);
	}
	QSize minimumSizeHint() const override { return QSize(0, 0); }

	QListWidgetItem *add(const QIcon &icon, const QString &text, const QString &why = QString())
	{
		QListWidgetItem *row = new QListWidgetItem(icon, text, this);
		// A finger's height whatever the rest of the program has.
		if (qtkit_finger())
			row->setSizeHint(QSize(1, qMax(qtkit_style::k_target, fontMetrics().height() + 8)));
		if (!why.isEmpty()) {
			row->setText(text + QLatin1Char('\n') + why);
			setWordWrap(true);
			m_said_why = true;
			fit_words();
		}
		return row;
	}
	void clear_rows()
	{
		clear();
		m_said_why = false;
	}

protected:
	void resizeEvent(QResizeEvent *event) override
	{
		QListWidget::resizeEvent(event);
		if (m_said_why && event->size().width() != event->oldSize().width()) {
			fit_words();
			updateGeometry();
		}
	}

private:
	// As tall as the reason needs at this width.
	void fit_words()
	{
		const int least = qtkit_finger() ? int(qtkit_style::k_target) : 0;
		for (int at = 0; at < count(); ++at) {
			QListWidgetItem *row = item(at);
			if (!row->text().contains(QLatin1Char('\n')))
				continue;
			const int beside = (row->icon().isNull() ? 0 : iconSize().width() + 8) +
			                   2 * (style()->pixelMetric(QStyle::PM_FocusFrameHMargin, nullptr, this) + 1);
			const int wide = qMax(fontMetrics().averageCharWidth() * 12, viewport()->width() - beside);
			const int high = fontMetrics().boundingRect(QRect(0, 0, wide, 10000), Qt::TextWordWrap, row->text()).height();
			row->setSizeHint(QSize(1, qMax(least, high + 8)));
		}
	}

	bool m_said_why = false;
};

// As tall as its words, and scrolled where the sheet has no room for them all:
// the end of a long error was cut off, with nothing to say so.
class message_area : public QScrollArea {
public:
	explicit message_area(QWidget *parent) : QScrollArea(parent)
	{
		setFrameShape(QFrame::NoFrame);
		setWidgetResizable(true);
		setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	}
	bool hasHeightForWidth() const override { return true; }
	int heightForWidth(int width) const override { return widget() ? widget()->heightForWidth(width) : -1; }
	QSize sizeHint() const override { return widget() ? widget()->sizeHint() : QScrollArea::sizeHint(); }
	QSize minimumSizeHint() const override
	{
		return QSize(widget() ? widget()->minimumSizeHint().width() : 0, fontMetrics().lineSpacing());
	}

protected:
	// Its words are larger now, as when a phone's text size is changed.
	bool viewportEvent(QEvent *event) override
	{
		if (event->type() == QEvent::LayoutRequest) {
			updateGeometry();
			ask_for_bar();
		}
		return QScrollArea::viewportEvent(event);
	}
	void resizeEvent(QResizeEvent *event) override
	{
		ask_for_bar();
		QScrollArea::resizeEvent(event);
	}

private:
	// By the whole width: a bar shown while it was lower makes the words
	// narrower and so higher, and they then want the bar.
	void ask_for_bar()
	{
		setVerticalScrollBarPolicy(heightForWidth(width()) <= height() ? Qt::ScrollBarAlwaysOff : Qt::ScrollBarAsNeeded);
	}
};

row_list *new_list(sheet *in, const QString &name, const std::function<void(QListWidgetItem *)> &act)
{
	row_list *list = new row_list(in);
	list->setObjectName(QStringLiteral("qtkit_sheet_list"));
	list->setAccessibleName(name);
	list->setFrameShape(QFrame::NoFrame);
	list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	qtkit_scroll_by_finger(list);
	in->content()->addWidget(list);
	// Later: Qt is in the list yet as it says so, and what the program does then
	// may be to delete the window it is in.
	QObject *later = new QObject(list);
	const auto waiting = std::make_shared<bool>(false);
	const auto chosen = [act, list, later, waiting](QListWidgetItem *row) {
		if (!row || !(row->flags() & Qt::ItemIsEnabled) || std::exchange(*waiting, true))
			return;
		const QPersistentModelIndex at = list->model()->index(list->row(row), 0);
		QMetaObject::invokeMethod(later, [act, list, waiting, at] {
			*waiting = false;
			if (at.isValid())
				act(list->item(at.row()));
		}, Qt::QueuedConnection);
	};
	// Once: a click is an activation as well where the desktop says one is.
	QObject::connect(list, &QListWidget::itemClicked, list, chosen);
	QObject::connect(list, &QListWidget::itemActivated, list, [chosen](QListWidgetItem *row) {
		if (QGuiApplication::mouseButtons() == Qt::NoButton)
			chosen(row);
	});
	// Which has waited already.
	qtkit_choose_by_screen_reader(list, [list, act](const QModelIndex &at) {
		if (QListWidgetItem *row = list->item(at.row()); row && (row->flags() & Qt::ItemIsEnabled))
			act(row);
	});
	return list;
}

// Without its mnemonic's marks; "&&" is one to be read.
QString without_marks(const QString &text)
{
	QString plain;
	for (qsizetype at = 0; at < text.size(); ++at) {
		if (text.at(at) == QLatin1Char('&')) {
			++at;
			if (at >= text.size())
				break;
		}
		plain += text.at(at);
	}
	return plain;
}

// A context menu mostly has no title, and a submenu's way back to it was read
// out as the mark alone (beerssh under TalkBack, 2026-12-18).
QString name_of(const QMenu *menu)
{
	const QString title = without_marks(menu->title());
	return title.isEmpty() ? QCoreApplication::translate("qtkit_sheet", "Menu") : title;
}

constexpr int k_action_role = Qt::UserRole + 1;
constexpr int k_back_role = Qt::UserRole + 2;

void fill(row_list *list, QMenu *menu, const QMenu *from)
{
	list->clear_rows();
	Q_EMIT menu->aboutToShow();
	if (from)
		list->add(QIcon(), QStringLiteral("\u2039 ") + name_of(from))->setData(k_back_role, true);
	for (QAction *action : menu->actions()) {
		if (!action->isVisible())
			continue;
		if (action->isSeparator()) {
			QListWidgetItem *gap = new QListWidgetItem(list);
			gap->setFlags(Qt::NoItemFlags);
			gap->setSizeHint(QSize(1, 8));
			continue;
		}
		// The shortcut after a tab is for keys.
		const QString text = without_marks(action->text()).section(QLatin1Char('\t'), 0, 0) +
		                     (action->menu() ? QStringLiteral(" \u203a") : QString());
		// Why it cannot be chosen is in its tip, which a finger never raises.
		// With none set, Qt answers the action's own words.
		const QString tip = action->toolTip();
		const auto bare = [](const QString &words) {
			return words.section(QLatin1Char('\t'), 0, 0).remove(QStringLiteral("...")).trimmed();
		};
		const bool own_tip = !action->isEnabled() && !Qt::mightBeRichText(tip) &&
		                     bare(tip) != bare(without_marks(action->text()));
		QListWidgetItem *row = list->add(action->icon(), text, own_tip ? tip : QString());
		row->setData(k_action_role, QVariant::fromValue(QPointer<QObject>(action)));
		if (action->isCheckable())
			row->setCheckState(action->isChecked() ? Qt::Checked : Qt::Unchecked);
		// Shown as it is, and not turned by a tap on its box.
		row->setFlags(action->isEnabled() ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::ItemIsSelectable);
	}
}

// Closes `open`, what lists something of `of`, once `of` is gone: a row chosen
// then ran for a view that was no more (fuzznet, 2026-12-28). Later, as what is
// being taken down is half gone when it says so.
QMetaObject::Connection close_with(QObject *of, QWidget *open)
{
	return QObject::connect(of, &QObject::destroyed, open, [open] {
		// A menu made for one use goes after its sheet has closed.
		if (!open->isVisible())
			return;
		qCInfo(sheet_log, "what a menu or a list was opened for is gone; it is closed, and nothing chosen");
		QMetaObject::invokeMethod(open, &QWidget::close, Qt::QueuedConnection);
	});
}

// `chosen` is told the action, or null, as the sheet closes and before the
// action runs.
void menu_sheet(QMenu *menu, QWidget *context, std::function<void(QAction *)> chosen)
{
	sheet *made = new_sheet(context);
	if (!made) {
		chosen(nullptr);
		return;
	}
	auto picked = std::make_shared<QPointer<QAction>>();
	auto opened = std::make_shared<QList<QPointer<QMenu>>>();
	opened->append(menu);
	auto done = std::make_shared<bool>(false);
	auto list = std::make_shared<QPointer<row_list>>();
	const auto show = [made, list, opened] {
		if (opened->constLast())
			fill(*list, opened->constLast(), opened->size() > 1 ? opened->at(opened->size() - 2).data() : nullptr);
		(*list)->updateGeometry();
		made->content()->invalidate();
		made->place();
	};
	const QPointer<QWidget> on(context);
	*list = new_list(made, name_of(menu), [=, had = context != nullptr](QListWidgetItem *row) {
		if (had && !on)
			return; // it closes by itself
		// It has done one thing, and the rows may be of a menu since gone.
		if (*done) {
			qCDebug(sheet_log, "a row chosen in a menu's sheet that has closed: left");
			return;
		}
		if (row->data(k_back_role).toBool()) {
			if (const QPointer<QMenu> left = opened->takeLast())
				Q_EMIT left->aboutToHide();
			show();
			return;
		}
		QAction *action = qobject_cast<QAction *>(row->data(k_action_role).value<QPointer<QObject>>().data());
		if (!action) {
			qCInfo(sheet_log, "\"%s\" is gone from its menu, which was filled anew; nothing is chosen",
			       qPrintable(row->text()));
			return;
		}
		if (action->menu()) {
			opened->append(action->menu());
			show();
			return;
		}
		*picked = action;
		*done = true;
		made->close();
	});
	const QPointer<QMenu> owner(menu);
	made->on_closed([chosen = std::move(chosen), picked, owner, opened] {
		const QPointer<QAction> action = *picked;
		// In Qt's order: what a program puts back as its menu goes must not undo
		// what the action did.
		while (!opened->isEmpty())
			if (const QPointer<QMenu> left = opened->takeLast())
				Q_EMIT left->aboutToHide();
		chosen(action);
		if (action)
			action->trigger();
		// One made for this use frees itself as it closes, and was never
		// opened.
		if (owner && owner->testAttribute(Qt::WA_DeleteOnClose))
			owner->deleteLater();
	});
	close_with(menu, made);
	close_with(context, made);
	show();
	made->open();
	// As a menu takes it: for any other reason a field lets go of what is
	// selected in it, and its Copy had nothing to copy.
	(*list)->setFocus(Qt::PopupFocusReason);
}

// QMenu::internalDelayedPopup() shows the submenu and goes on with the pointer
// to it, which closing the menu before it has cleared meanwhile. The touch
// itself is let by: with a menu open Qt makes no use of it, and a mouse's
// events of it.
class tap_holder : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		switch (event->type()) {
		case QEvent::Show:
			// Said just before the window is, in the one call. What is queued
			// here is not run by that, as a tap is.
			if (!event->spontaneous() && qobject_cast<QMenu *>(watched)) {
				m_showing = true;
				QMetaObject::invokeMethod(this, &tap_holder::give, Qt::QueuedConnection);
			}
			return false;
		case QEvent::MouseButtonPress:
		case QEvent::MouseButtonRelease:
		case QEvent::MouseButtonDblClick:
		case QEvent::MouseMove:
			if (!m_showing || !watched->isWindowType())
				return false;
			if (event->type() != QEvent::MouseMove)
				qCDebug(sheet_log, "a %s while a menu is being shown is held until it is",
				        event->type() == QEvent::MouseButtonRelease ? "release" : "press");
			m_held.push_back({ watched, std::unique_ptr<QEvent>(event->clone()) });
			return true;
		default:
			return false;
		}
	}

private:
	struct held {
		QPointer<QObject> window;
		std::unique_ptr<QEvent> event;
	};

	void give()
	{
		m_showing = false;
		// One of them may open the next menu, which holds the rest.
		while (!m_held.empty() && !m_showing) {
			const held next = std::move(m_held.front());
			m_held.pop_front();
			if (next.window)
				QCoreApplication::sendEvent(next.window, next.event.get());
		}
	}

	bool m_showing = false;
	std::deque<held> m_held;
};

// The menus Qt makes by itself, for the widgets it makes them for.
class menu_keeper : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (!in_window || !watched->isWidgetType())
			return false;
		// A tooltip is a window as well, and nothing rests over a phone.
		if (event->type() == QEvent::ToolTip)
			return true;
		if (event->type() != QEvent::ContextMenu)
			return false;
		// "Scroll here" and the like, which no finger needs.
		if (qobject_cast<QScrollBar *>(watched))
			return true;
		QWidget *on = static_cast<QWidget *>(watched);
		const QPoint at = static_cast<QContextMenuEvent *>(event)->globalPos();
		// What a viewport shows is its area's.
		if (QAbstractScrollArea *area = qobject_cast<QAbstractScrollArea *>(on->parentWidget());
		    area && area->viewport() == on && on->contextMenuPolicy() == Qt::DefaultContextMenu)
			on = area;
		QMenu *menu = menu_of(on, at);
		if (!menu)
			return false;
		event->accept();
		if (menu->isEmpty()) {
			delete menu;
			return true;
		}
		menu->setAttribute(Qt::WA_DeleteOnClose);
		qtkit_popup_menu(menu, on, at);
		return true;
	}

private:
	static QMenu *menu_of(QWidget *on, const QPoint &at)
	{
		if (on->contextMenuPolicy() == Qt::ActionsContextMenu) {
			QMenu *menu = new QMenu(on);
			menu->addActions(on->actions());
			return menu;
		}
		if (on->contextMenuPolicy() != Qt::DefaultContextMenu)
			return nullptr;
		if (QLineEdit *line = qobject_cast<QLineEdit *>(on))
			return line->createStandardContextMenu();
		// The line in these leaves the menu to them.
		if (QComboBox *combo = qobject_cast<QComboBox *>(on))
			return combo->isEditable() ? combo->lineEdit()->createStandardContextMenu() : nullptr;
		if (qobject_cast<QAbstractSpinBox *>(on)) {
			QLineEdit *line = on->findChild<QLineEdit *>();
			return line ? line->createStandardContextMenu() : nullptr;
		}
		if (QPlainTextEdit *text = qobject_cast<QPlainTextEdit *>(on))
			return text->createStandardContextMenu(text->viewport()->mapFromGlobal(at));
		// Which wants the place in the whole text, and not in what is seen of it:
		// scrolled, its Copy Link copied another.
		if (QTextEdit *text = qobject_cast<QTextEdit *>(on)) {
			const QScrollBar *across = text->horizontalScrollBar();
			return text->createStandardContextMenu(
			    text->viewport()->mapFromGlobal(at) +
			    QPoint(text->isRightToLeft() ? across->maximum() - across->value() : across->value(),
			           text->verticalScrollBar()->value()));
		}
		// Qt makes one of its own for text that can be selected, and hands it
		// to nobody. qtkit's label has a Copy of its own already.
		if (QLabel *label = qobject_cast<QLabel *>(on);
		    label && !qobject_cast<qtkit_wrapping_label *>(on) &&
		    (label->textInteractionFlags() & Qt::TextSelectableByMouse)) {
			QMenu *menu = new QMenu(label);
			QAction *copy = menu->addAction(QCoreApplication::translate("qtkit_sheet", "Copy"));
			QObject::connect(copy, &QAction::triggered, label, [words = words_of(label)] {
				QGuiApplication::clipboard()->setText(words);
			});
			return menu;
		}
		return nullptr;
	}

	static QString words_of(const QLabel *label)
	{
		if (label->hasSelectedText())
			return label->selectedText();
		const bool rich = label->textFormat() == Qt::RichText || label->textFormat() == Qt::MarkdownText ||
		                  (label->textFormat() == Qt::AutoText && Qt::mightBeRichText(label->text()));
		if (!rich)
			return label->text();
		QTextDocument document;
		if (label->textFormat() == Qt::MarkdownText)
			document.setMarkdown(label->text());
		else
			document.setHtml(label->text());
		return document.toPlainText();
	}
};

// A window as a screen reader is told of it: with a sheet open over it, that
// and nothing else. Qt finds what is under a finger by the first child that
// has the place, and the sheet is the last, so a row touched read out what
// is behind it and a double tap worked that (snurra, under TalkBack,
// 2026-12-17).
class covered_window : public QAccessibleWidget {
public:
	using QAccessibleWidget::QAccessibleWidget;
	int childCount() const override { return over() ? 1 : QAccessibleWidget::childCount(); }
	QAccessibleInterface *child(int index) const override
	{
		QWidget *sheet = over();
		if (!sheet)
			return QAccessibleWidget::child(index);
		return index == 0 ? QAccessible::queryAccessibleInterface(sheet) : nullptr;
	}
	int indexOfChild(const QAccessibleInterface *child) const override
	{
		QWidget *sheet = over();
		if (!sheet)
			return QAccessibleWidget::indexOfChild(child);
		return child && child->object() == sheet ? 0 : -1;
	}
	QAccessibleInterface *childAt(int x, int y) const override
	{
		QWidget *sheet = over();
		if (!sheet)
			return QAccessibleWidget::childAt(x, y);
		QAccessibleInterface *its = QAccessible::queryAccessibleInterface(sheet);
		return its && its->rect().contains(x, y) ? its : nullptr;
	}

private:
	QWidget *over() const
	{
		QWidget *sheet = qtkit_open_sheet();
		return sheet && sheet->parentWidget() == widget() ? sheet : nullptr;
	}
};

// By the classes Qt has an answer for, so that a program's own for its window
// is asked first.
QAccessibleInterface *tell_of_window(const QString &name, QObject *object)
{
	QWidget *widget = qobject_cast<QWidget *>(object);
	if (!widget || !widget->isWindow())
		return nullptr;
	if (name == QLatin1String("QMainWindow"))
		return new covered_window(widget, QAccessible::Window);
	if (name == QLatin1String("QDialog"))
		return new covered_window(widget, QAccessible::Dialog);
	if (name == QLatin1String("QWidget"))
		return new covered_window(widget, QAccessible::Client);
	return nullptr;
}

#ifdef Q_OS_ANDROID
// Installed after Qt's own, which is asked first otherwise and is there once
// there is a widget; and before anybody asks of a window, what was answered
// being kept.
class window_teller : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *) override
	{
		if (watched->isWidgetType()) {
			QCoreApplication::instance()->removeEventFilter(this);
			deleteLater();
			QAccessible::installFactory(tell_of_window);
		}
		return false;
	}
};

void tell_of_windows()
{
	QCoreApplication *application = QCoreApplication::instance();
	application->installEventFilter(new window_teller(application));
}
Q_COREAPP_STARTUP_FUNCTION(tell_of_windows)
#endif

class bar_router : public QObject {
public:
	explicit bar_router(QMenuBar *bar) : QObject(bar), m_bar(bar) {}

protected:
	bool eventFilter(QObject *, QEvent *event) override
	{
		switch (event->type()) {
		case QEvent::MouseButtonPress: {
			const QPoint at = static_cast<QMouseEvent *>(event)->position().toPoint();
			if (QAction *title = m_bar->actionAt(at); title && title->menu() && title->isEnabled())
				qtkit_popup_menu(title->menu(), m_bar, m_bar->mapToGlobal(at));
			return true;
		}
		// The keys' way into the bar would open Qt's own.
		case QEvent::MouseButtonRelease:
		case QEvent::MouseButtonDblClick:
		case QEvent::MouseMove:
		case QEvent::Shortcut:
		case QEvent::ShortcutOverride:
		case QEvent::KeyPress:
			return true;
		default:
			return false;
		}
	}

private:
	QMenuBar *m_bar;
};

}

bool qtkit_in_window()
{
	return in_window;
}

void qtkit_set_in_window(bool on)
{
	in_window = on;
	if (on)
		QAccessible::installFactory(tell_of_window);
}

void qtkit_popup_menu(QMenu *menu, QWidget *context, const QPoint &global)
{
	if (in_window) {
		menu_sheet(menu, context, [](QAction *) {});
		return;
	}
	if (context) {
		const QMetaObject::Connection until = close_with(context, menu);
		QObject::connect(menu, &QMenu::aboutToHide, menu, [until] { QObject::disconnect(until); },
		                 Qt::SingleShotConnection);
	}
	menu->popup(global);
}

QAction *qtkit_exec_menu(QMenu *menu, QWidget *context, const QPoint &global)
{
	// One on the caller's stack was freed by its parent, and again as the caller
	// left. It is said before a widget frees what is in it, so there is time to
	// be none of that.
	const QMetaObject::Connection apart =
	    menu->parentWidget() ? QObject::connect(menu->parentWidget(), &QObject::destroyed, menu, [menu] {
		    qCInfo(sheet_log, "a menu's parent is gone while it is open; the menu is its caller's now");
		    menu->setParent(nullptr, menu->windowFlags());
	    }) : QMetaObject::Connection();
	const auto let_go = qScopeGuard([apart] { QObject::disconnect(apart); });
	if (!in_window) {
		const QMetaObject::Connection until = context ? close_with(context, menu) : QMetaObject::Connection();
		QAction *chosen = menu->exec(global);
		QObject::disconnect(until);
		return chosen;
	}
	// Held by both: a program told to end leaves the loop with the sheet up.
	struct answer {
		QEventLoop loop;
		QPointer<QAction> chosen;
		bool done = false;
	};
	const auto said = std::make_shared<answer>();
	menu_sheet(menu, context, [said](QAction *chosen) {
		said->chosen = chosen;
		said->done = true;
		said->loop.quit();
	});
	if (!said->done)
		said->loop.exec();
	return said->chosen;
}

void qtkit_hold_taps_for_menus(QApplication &application)
{
	if (qtkit_once(application, "qtkit_hold_taps_for_menus"))
		application.installEventFilter(new tap_holder(&application));
}

void qtkit_menus_in_window(QApplication &application)
{
	if (!qtkit_once(application, "qtkit_menus_in_window"))
		return;
#ifdef Q_OS_ANDROID
	// Android's own bar, which Qt has it show for a window's menus, lies over
	// the window's top row, or is not to be had at all. Read as a bar is made.
	QCoreApplication::setAttribute(Qt::AA_DontUseNativeMenuBar);
#endif
	application.installEventFilter(new menu_keeper(&application));
}

void qtkit_attach_menu(QToolButton *button, QMenu *menu)
{
	if (!in_window) {
		button->setPopupMode(QToolButton::InstantPopup);
		button->setMenu(menu);
		return;
	}
	QObject::connect(button, &QToolButton::clicked, menu, [button, menu] {
		qtkit_popup_menu(menu, button, button->mapToGlobal(QPoint(0, button->height())));
	});
}

void qtkit_route_menu_bar(QMenuBar *bar)
{
	if (in_window)
		bar->installEventFilter(new bar_router(bar));
}

void qtkit_show_message(QWidget *context, const QString &title, const QString &text, Qt::TextFormat format)
{
	if (!in_window) {
		QMessageBox *box = new QMessageBox(QMessageBox::NoIcon, title, text, QMessageBox::Ok, context);
		box->setTextFormat(format);
		box->setAttribute(Qt::WA_DeleteOnClose);
		box->open();
		return;
	}
	sheet *made = new_sheet(context);
	if (!made)
		return;
	qtkit_wrapping_label *heading = new qtkit_wrapping_label(made);
	heading->setObjectName(QStringLiteral("qtkit_sheet_title"));
	heading->setTextFormat(Qt::PlainText);
	heading->setText(title);
	QFont bold = heading->font();
	bold.setBold(true);
	heading->setFont(bold);
	qtkit_wrapping_label *body = new qtkit_wrapping_label(made);
	body->setObjectName(QStringLiteral("qtkit_sheet_text"));
	body->setTextFormat(format);
	body->setText(text);
	// The least a QLabel asks for is as high as its words are at a width it
	// guesses, and the area made it so: three lines stood in the middle of four,
	// scrolled, and the last was cut (fuzzypickles, 2026-12-28).
	body->setMinimumHeight(1);
	message_area *area = new message_area(made);
	area->setWidget(body);
	qtkit_scroll_by_finger(area);
	QPushButton *ok = new QPushButton(QCoreApplication::translate("qtkit_sheet", "OK"), made);
	ok->setObjectName(QStringLiteral("qtkit_sheet_ok"));
	if (qtkit_finger())
		ok->setMinimumHeight(qtkit_style::k_target);
	QObject::connect(ok, &QPushButton::clicked, made, &QWidget::close);
	made->content()->addWidget(heading);
	made->content()->addWidget(area);
	made->content()->addWidget(ok, 0, Qt::AlignRight);
	made->open();
	ok->setFocus();
}

void qtkit_combo_box::showPopup()
{
	if (!qtkit_combo_sheet(this))
		QComboBox::showPopup();
}

void qtkit_combo_box::showEvent(QShowEvent *event)
{
	QComboBox::showEvent(event);
	// What the program has said is left as it is.
	if (!in_window || !parentWidget() || accessibleDescription() != m_described)
		return;
	for (const QLabel *label : parentWidget()->findChildren<QLabel *>()) {
		if (label->buddy() != this)
			continue;
		QString said = without_marks(label->text()).trimmed();
		while (said.endsWith(QLatin1Char(':')))
			said.chop(1);
		m_described = said;
		setAccessibleDescription(said);
		return;
	}
}

bool qtkit_combo_sheet(QComboBox *combo)
{
	// With nothing to list Qt opens nothing either.
	if (!in_window || combo->count() <= 0)
		return false;
	const QPointer<QComboBox> still(combo);
	sheet *made = new_sheet(combo);
	if (!made)
		return true;
	auto list = std::make_shared<QPointer<row_list>>();
	// The combo box may be filled anew under the sheet: each row is the entry it
	// was, and not whichever has its number now.
	auto listed = std::make_shared<QList<QPair<QString, QVariant>>>();
	for (int at = 0; at < combo->count(); ++at)
		listed->append({ combo->itemText(at), combo->itemData(at) });
	*list = new_list(made,
	                 combo->accessibleName().isEmpty() ? QCoreApplication::translate("qtkit_sheet", "Choose")
	                                                   : combo->accessibleName(),
	                 [made, still, list, listed](QListWidgetItem *row) {
		int chosen = (*list)->row(row);
		made->close();
		if (!still)
			return;
		const auto is_it = [&](int at) {
			return still->itemText(at) == listed->at(chosen).first && still->itemData(at) == listed->at(chosen).second;
		};
		if (!is_it(chosen)) {
			int now = 0;
			while (now < still->count() && !is_it(now))
				++now;
			if (now == still->count()) {
				qCInfo(sheet_log, "what was chosen is gone from \"%s\", which was filled anew; nothing is",
				       qPrintable(still->objectName()));
				return;
			}
			chosen = now;
		}
		still->setCurrentIndex(chosen);
		if (!still)
			return;
		Q_EMIT still->activated(chosen);
		if (still)
			Q_EMIT still->textActivated(still->itemText(chosen));
	});
	const QAbstractItemModel *model = combo->model();
	// What stands in one that is typed in may be none of them, and Qt's current
	// row is then the last chosen.
	const int current = combo->isEditable()
	                        ? combo->findText(combo->currentText(), Qt::MatchExactly | Qt::MatchCaseSensitive)
	                        : combo->currentIndex();
	for (int at = 0; at < combo->count(); ++at) {
		QListWidgetItem *row = (*list)->add(combo->itemIcon(at), combo->itemText(at));
		// A blank to choose, for no value, has to be told of as something.
		if (combo->itemText(at).isEmpty())
			row->setData(Qt::AccessibleTextRole, QCoreApplication::translate("qtkit_sheet", "None"));
		row->setCheckState(at == current ? Qt::Checked : Qt::Unchecked);
		const bool can = model->flags(model->index(at, combo->modelColumn(), combo->rootModelIndex()))
		                     .testFlag(Qt::ItemIsEnabled);
		row->setFlags(can ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::ItemIsSelectable);
	}
	// Current and not selected: the one selected row of a list cannot be
	// selected again, which is how a screen reader would choose it.
	(*list)->setCurrentRow(current, QItemSelectionModel::NoUpdate);
	close_with(combo, made);
	made->open();
	(*list)->setFocus();
	if (QListWidgetItem *row = (*list)->currentItem())
		(*list)->scrollToItem(row);
	return true;
}

QWidget *qtkit_open_sheet()
{
	return open_one && open_one->isVisible() ? open_one.data() : nullptr;
}

void qtkit_note_open_sheet(QWidget *overlay)
{
	close_to([overlay](const QWidget *open) { return open == overlay; });
	open_one = overlay;
}

namespace {

// Tells a screen reader's selection by what does not come with it: a mouse
// or a finger selects with a button down, and the keys move the current row
// before they select.
class reader_chooser;

// Android says that a reader has come or gone on its own thread, and Qt goes
// through who wants to know there, with no lock. So there is one, which stays
// for good, and it only passes the word on.
class reader_watch : public QObject, public QAccessible::ActivationObserver {
public:
	static reader_watch &one()
	{
		static reader_watch *made = new reader_watch;
		return *made;
	}
	void accessibilityActiveChanged(bool active) override
	{
		QMetaObject::invokeMethod(this, [this, active] { tell(active); }, Qt::QueuedConnection);
	}
	QList<reader_chooser *> choosers;

private:
	reader_watch() { QAccessible::installActivationObserver(this); }
	void tell(bool active);
};

class reader_chooser : public QObject {
public:
	reader_chooser(QAbstractItemView *view, std::function<void(const QModelIndex &)> act)
	    : QObject(view), m_view(view), m_act(std::move(act)), m_current(view->currentIndex())
	{
		QItemSelectionModel *rows = view->selectionModel();
		m_heard << connect(rows, &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &now) {
			m_current = now;
			if (!same_row(now, m_last))
				m_last = QPersistentModelIndex();
		});
		m_heard << connect(rows, &QItemSelectionModel::selectionChanged, this,
		                   [this](const QItemSelection &on, const QItemSelection &) { selected(on); });
		QList<reader_chooser *> &all = reader_watch::one().choosers;
		for (reader_chooser *before : QList(all))
			if (before->m_view == view)
				before->retire();
		all.append(this);
		reader_there(QAccessible::isActive());
	}
	~reader_chooser() override { reader_watch::one().choosers.removeOne(this); }

	// Of a tree whose rows are chosen whole, Qt has a cell chosen by its row
	// within its parent, taken for its place among all the rows on show: in one
	// with a branch open that is another row. Chosen by the cell it is the right
	// one, and the rest of its row is chosen here. Only while a reader is
	// there, as the arrow keys go from cell to cell then.
	void reader_there(bool active)
	{
		// Of the view and not of this, as another is made with a new model.
		constexpr const char *whole = "qtkit_whole_rows";
		m_whole_rows = m_view->property(whole).toBool();
		if (!active || m_whole_rows || !qobject_cast<QTreeView *>(m_view) ||
		    m_view->selectionMode() != QAbstractItemView::SingleSelection ||
		    m_view->selectionBehavior() != QAbstractItemView::SelectRows)
			return;
		qCDebug(sheet_log, "\"%s\" has its rows chosen by their cells, for a screen reader",
		        qPrintable(m_view->objectName()));
		m_view->setSelectionBehavior(QAbstractItemView::SelectItems);
		m_view->setProperty(whole, true);
		m_whole_rows = true;
	}

private:
	// Not deleted here: it may be what it did that made the new one.
	void retire()
	{
		for (const QMetaObject::Connection &each : m_heard)
			disconnect(each);
		m_retired = true;
		reader_watch::one().choosers.removeOne(this);
		deleteLater();
	}

	static bool same_row(const QModelIndex &a, const QModelIndex &b)
	{
		return a.isValid() && b.isValid() && a.row() == b.row() && a.parent() == b.parent();
	}

	void selected(const QItemSelection &on)
	{
		if (m_widening)
			return;
		if (m_whole_rows) {
			// By what is chosen now: a key has its cell chosen twice, the second
			// time adding nothing and taking the rest of the row away.
			m_widening = true;
			m_view->selectionModel()->select(m_view->selectionModel()->selection(),
			                                 QItemSelectionModel::Select | QItemSelectionModel::Rows);
			m_widening = false;
		}
		// Clearing chooses nothing: a list emptied keeps its current row.
		if (on.isEmpty()) {
			if (!m_view->selectionModel()->hasSelection())
				m_last = QPersistentModelIndex();
			return;
		}
		// A double tap is on one row; a program selecting them all is no choice.
		if (on.size() != 1 || on.constFirst().height() != 1)
			return;
		// A finger's row is chosen by its click.
		if (qtkit_finger_acts() || QGuiApplication::mouseButtons() != Qt::NoButton || m_view->currentIndex() != m_current || m_waiting)
			return;
		m_waiting = true;
		m_row = on.constFirst().topLeft();
		// Once it has settled, a single selection clearing first; and not
		// from inside its own signal, as the choice may fill the list anew.
		QMetaObject::invokeMethod(this, &reader_chooser::settle, Qt::QueuedConnection);
	}

	void settle()
	{
		m_waiting = false;
		if (m_retired)
			return;
		QItemSelectionModel *rows = m_view->selectionModel();
		const QModelIndex picked = m_row;
		// The row it chose last, again: a selection widened to the row by
		// what it did, and no second tap.
		if (!picked.isValid() || !rows->isSelected(picked) || same_row(picked, m_last))
			return;
		const QPersistentModelIndex row = picked.siblingAtColumn(0);
		// Alone, as a tap has it: in a list of which many can be chosen a
		// double tap adds the row to those before it. Where each tap turns one
		// row on or off, that is what was meant.
		const bool many = m_view->selectionMode() == QAbstractItemView::ExtendedSelection ||
		                  m_view->selectionMode() == QAbstractItemView::ContiguousSelection;
		const bool whole = m_view->selectionBehavior() == QAbstractItemView::SelectRows;
		rows->setCurrentIndex(picked, !many   ? QItemSelectionModel::NoUpdate
		                              : whole ? QItemSelectionModel::ClearAndSelect | QItemSelectionModel::Rows
		                                      : QItemSelectionModel::ClearAndSelect);
		m_last = row;
		// A copy: this may be gone with its window by what is done.
		if (const auto act = m_act; act && row.isValid())
			act(row);
	}

	QAbstractItemView *m_view;
	std::function<void(const QModelIndex &)> m_act;
	QPersistentModelIndex m_current;
	QPersistentModelIndex m_last;
	QPersistentModelIndex m_row;
	bool m_waiting = false;
	bool m_whole_rows = false;
	bool m_widening = false;
	bool m_retired = false;
	QList<QMetaObject::Connection> m_heard;
};

void reader_watch::tell(bool active)
{
	for (reader_chooser *each : std::as_const(choosers))
		each->reader_there(active);
}

}

void qtkit_choose_by_screen_reader(QAbstractItemView *view, std::function<void(const QModelIndex &)> act)
{
	if (view && view->selectionModel())
		new reader_chooser(view, std::move(act));
}

void qtkit_name_clear_button(QLineEdit *field)
{
	for (QToolButton *button : field->findChildren<QToolButton *>())
		if (button->accessibleName().isEmpty())
			button->setAccessibleName(QCoreApplication::translate("qtkit_sheet", "Clear: %1").arg(field->accessibleName()));
}
