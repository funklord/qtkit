// qtkit_list.cpp -- see include/qtkit/qtkit_list.h.

#include "qtkit/qtkit_list.h"
#include "qtkit_once.h"

#include "qtkit/qtkit_contrast.h"
#include "qtkit/qtkit_finger.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_style.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDialog>
#include <QElapsedTimer>
#include <QEvent>
#include <QHeaderView>
#include <QInputMethodQueryEvent>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListView>
#include <QLoggingCategory>
#include <QMenu>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QSet>
#include <QSignalBlocker>
#include <QTableView>
#include <QThread>
#include <QTimer>
#include <QTreeView>

#include <memory>
#include <utility>

namespace {

Q_LOGGING_CATEGORY(list_log, "qtkit.list", QtInfoMsg)

QHeaderView *header_of(QAbstractItemView *view)
{
	if (QTreeView *tree = qobject_cast<QTreeView *>(view))
		return tree->header();
	if (QTableView *table = qobject_cast<QTableView *>(view))
		return table->horizontalHeader();
	if (view)
		qCWarning(list_log, "%s %s has no columns to arrange: neither a tree nor a table",
		          view->metaObject()->className(), qPrintable(view->objectName()));
	return nullptr;
}

// A copy of what the program gave: what it does may take the list away, and
// this with it, while it is still at it.
template <class... given> void call(std::function<void(given...)> act, const std::common_type_t<given> &...with)
{
	act(with...);
}

class column_filler : public QObject {
public:
	column_filler(QAbstractItemView *view, QHeaderView *header, int column)
	    : QObject(view), m_view(view), m_header(header), m_column(column)
	{
		setObjectName(name());
		header->setStretchLastSection(false);
		header->setSectionResizeMode(QHeaderView::Interactive);
		view->viewport()->installEventFilter(this);
		header->viewport()->installEventFilter(this);
		connect(header, &QHeaderView::sectionResized, this, [this](int section, int, int size) {
			if (m_fitting)
				return;
			// About to be hidden, and not yet said to be: given a width again
			// it was counted for good, as somewhere to scroll to.
			if (section == m_column && size == 0) {
				QTimer::singleShot(0, this, [this] { fit(); });
				return;
			}
			// By hand, and not by a program putting back saved widths:
			// those were last time's fill, not a choice.
			if (section == m_column && m_held)
				m_chosen = true;
			else if (section == 0 && m_lent >= 0) {
				// Its own from now on, by hand or by the program.
				m_first_chosen = m_first_chosen || m_held;
				m_lent = size;
			}
			fit();
		});
		connect(header, &QHeaderView::sectionCountChanged, this, [this] { fit(); });
		fit();
	}

	static QString name() { return QStringLiteral("qtkit_column_filler"); }

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		// The view is asked nothing until the event is one of these: others
		// come while it is being destroyed, and is a view no longer.
		switch (event->type()) {
		case QEvent::Resize:
			if (watched == m_view->viewport())
				fit();
			break;
		case QEvent::MouseButtonPress:
		case QEvent::MouseButtonDblClick:
		case QEvent::MouseButtonRelease:
			// The menu of a right press takes its release, and the column was
			// held for good (snurra).
			if (watched != m_view->viewport() && static_cast<QMouseEvent *>(event)->button() == Qt::LeftButton)
				m_held = event->type() != QEvent::MouseButtonRelease;
			break;
		default:
			break;
		}
		return QObject::eventFilter(watched, event);
	}

private:
	void fit()
	{
		// The program may give the view another.
		if (!m_header || m_column >= m_header->count())
			return;
		// Hidden, as where the view is narrow, the first has the room meanwhile:
		// the rest was an empty band beside them.
		const bool away = m_header->isSectionHidden(m_column);
		if (!away && m_lent >= 0) {
			m_fitting = true;
			m_header->resizeSection(0, std::exchange(m_lent, -1));
			m_fitting = false;
		}
		const int column = away ? 0 : m_column;
		if ((!away && m_chosen) || m_header->isSectionHidden(column) || (away && m_first_chosen))
			return;
		// Asked for first: Qt does its own waiting resizes then, and we are in
		// here again by them.
		const int own = m_header->sectionSize(0);
		if (away && m_lent < 0)
			m_lent = own;
		int others = 0;
		for (int at = 0; at < m_header->count(); ++at)
			if (at != column)
				others += m_header->sectionSize(at);
		m_fitting = true;
		// Never nothing: where the others take it all the view scrolls.
		m_header->resizeSection(column, qMax(m_header->minimumSectionSize() * 3,
		                                     m_view->viewport()->width() - others));
		m_fitting = false;
	}

	QAbstractItemView *m_view;
	QPointer<QHeaderView> m_header;
	int m_column;
	int m_lent = -1; // the first's own width, while it has this one's room
	bool m_held = false;
	bool m_chosen = false;
	bool m_first_chosen = false;
	bool m_fitting = false;
};

class column_narrower : public QObject {
public:
	column_narrower(QAbstractItemView *view, QHeaderView *header, const QList<int> &keep, int below)
	    : QObject(view), m_header(header), m_keep(keep), m_below(below)
	{
		view->installEventFilter(this);
		connect(header, &QHeaderView::sectionCountChanged, this, [this, view] { fit(view->width()); });
		if (view->testAttribute(Qt::WA_Resized) || view->isVisible())
			fit(view->width());
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::Resize)
			fit(static_cast<QWidget *>(watched)->width());
		return QObject::eventFilter(watched, event);
	}

private:
	void fit(int width)
	{
		if (!m_header)
			return;
		if (width >= m_below) {
			for (int column : std::as_const(m_hidden))
				m_header->showSection(column);
			m_hidden.clear();
			return;
		}
		for (int column = 1; column < m_header->count(); ++column) {
			if (m_keep.contains(column) || m_header->isSectionHidden(column))
				continue;
			m_header->hideSection(column);
			m_hidden << column;
		}
	}

	QPointer<QHeaderView> m_header;
	QList<int> m_keep;
	QList<int> m_hidden;
	int m_below;
};

class name_clicker : public QObject {
public:
	name_clicker(QAbstractItemView *view, std::function<QString(const QModelIndex &)> name)
	    : QObject(view), m_view(view), m_name(std::move(name))
	{
		view->viewport()->installEventFilter(this);
		connect(view, &QAbstractItemView::clicked, this, [this] { ++m_clicked; });
		connect(view, &QAbstractItemView::doubleClicked, this, [this] { ++m_doubled; });
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		const QEvent::Type type = event->type();
		if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonDblClick &&
		    type != QEvent::MouseButtonRelease)
			return QObject::eventFilter(watched, event);
		const QMouseEvent *mouse = static_cast<QMouseEvent *>(event);
		const QPoint at = mouse->position().toPoint();
		const QString under = mouse->button() == Qt::LeftButton && m_view->viewport()->rect().contains(at)
		                          ? named(at)
		                          : QString();
		const bool same = !under.isEmpty() && under == m_pressed;
		if (type == QEvent::MouseButtonRelease) {
			// The release after a double click is no click of its own.
			if (same && !m_second)
				after(at, under, &m_clicked, &QAbstractItemView::clicked, "click");
			return false;
		}
		m_pressed = under;
		m_second = type == QEvent::MouseButtonDblClick;
		if (type == QEvent::MouseButtonDblClick) {
			if (same)
				after(at, under, &m_doubled, &QAbstractItemView::doubleClicked, "double click");
		}
		return false;
	}

private:
	QString named(const QPoint &at) const
	{
		const QModelIndex index = m_view->indexAt(at);
		// Beside the row is a tree's arrow, which opens a branch and is no
		// click on it.
		if (!index.isValid() || !m_view->visualRect(index).contains(at))
			return QString();
		return m_name ? m_name(index) : index.siblingAtColumn(0).data().toString();
	}

	// Once the view has had the event, and where it said nothing of it.
	void after(const QPoint &at, const QString &name, const int *told,
	           void (QAbstractItemView::*tell)(const QModelIndex &), const char *what)
	{
		QTimer::singleShot(0, this, [this, at, name, told, before = *told, tell, what] {
			// Remade once more, perhaps, and another row there.
			if (*told != before || named(at) != name)
				return;
			qCDebug(list_log, "the list was remade during a %s on \"%s\"; taken as the %s it is", what,
			        qPrintable(name), what);
			Q_EMIT (m_view->*tell)(m_view->indexAt(at));
		});
	}

	QAbstractItemView *m_view;
	std::function<QString(const QModelIndex &)> m_name;
	QString m_pressed;
	bool m_second = false;
	// How many the view has said: a double click's two lifts may both come
	// before the first is looked into.
	int m_clicked = 0;
	int m_doubled = 0;
};

}

namespace {

class row_keys : public QObject {
public:
	row_keys(QAbstractItemView *view, std::function<void(const QModelIndex &)> open,
	         std::function<void(const QModelIndex &, const QPoint &)> menu)
	    : QObject(view), m_view(view), m_open(std::move(open)), m_menu(std::move(menu))
	{
		view->installEventFilter(this);
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (watched != m_view || m_passing)
			return false;
		if (event->type() == QEvent::FocusIn)
			return focus_in(event);
		return event->type() == QEvent::KeyPress && key(static_cast<QKeyEvent *>(event));
	}

private:
	bool focus_in(QEvent *event)
	{
		QItemSelectionModel *rows = m_view->selectionModel();
		if (!rows || rows->currentIndex().isValid())
			return false;
		// Nobody is told of a row come and gone.
		const QSignalBlocker quiet(rows);
		m_passing = true;
		QCoreApplication::sendEvent(m_view, event);
		m_passing = false;
		rows->clearCurrentIndex();
		return true;
	}

	bool key(const QKeyEvent *pressed)
	{
		const QModelIndex at = m_view->currentIndex();
		const bool shown = at.isValid() && m_view->visualRect(at).isValid();
		// A field open in the row has the keys.
		if (!shown || !at.flags().testFlag(Qt::ItemIsEnabled) || m_view->indexWidget(at))
			return false;
		switch (pressed->key()) {
		case Qt::Key_Return:
		case Qt::Key_Enter:
		case Qt::Key_Space:
		case Qt::Key_Select:
			if (!pressed->isAutoRepeat())
				call(m_open, at);
			return true;
		case Qt::Key_F10:
			if (!pressed->modifiers().testFlag(Qt::ShiftModifier))
				return false;
			Q_FALLTHROUGH();
		case Qt::Key_Menu:
			if (!m_menu)
				return false;
			call(m_menu, at, m_view->viewport()->mapToGlobal(m_view->visualRect(at).center()));
			return true;
		default:
			return false;
		}
	}

	QAbstractItemView *m_view;
	std::function<void(const QModelIndex &)> m_open;
	std::function<void(const QModelIndex &, const QPoint &)> m_menu;
	bool m_passing = false;
};

}

namespace {

class find_keys : public QObject {
public:
	find_keys(QLineEdit *find, QAbstractItemView *view, std::function<void(const QModelIndex &)> open)
	    : QObject(find), m_view(view), m_open(std::move(open))
	{
		find->installEventFilter(this);
	}

protected:
	bool eventFilter(QObject *, QEvent *event) override
	{
		if (event->type() != QEvent::KeyPress || !m_view)
			return false;
		const QKeyEvent *pressed = static_cast<QKeyEvent *>(event);
		if (pressed->modifiers() & ~Qt::KeypadModifier)
			return false;
		switch (pressed->key()) {
		case Qt::Key_Down:
		case Qt::Key_PageDown: {
			const QModelIndex row = found();
			if (!row.isValid())
				return false;
			if (row != m_view->currentIndex())
				m_view->setCurrentIndex(row);
			m_view->setFocus(Qt::OtherFocusReason);
			return true;
		}
		case Qt::Key_Return:
		case Qt::Key_Enter: {
			if (!m_open)
				return false;
			// Found nothing, it is no OK either.
			const QModelIndex row = found();
			if (row.isValid() && !pressed->isAutoRepeat())
				call(m_open, row);
			return true;
		}
		default:
			return false;
		}
	}

private:
	bool can_be(const QModelIndex &row) const
	{
		// One of a folder that is shut, or left out by the search, has no place.
		return row.isValid() && !m_view->visualRect(row).isEmpty() &&
		       row.flags().testFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
	}

	QModelIndex found() const
	{
		if (!m_view->isVisible() || !m_view->model())
			return QModelIndex();
		const QModelIndex now = m_view->currentIndex();
		if (can_be(now))
			return now;
		const QTreeView *tree = qobject_cast<const QTreeView *>(m_view.data());
		const QAbstractItemModel *model = m_view->model();
		const QModelIndex root = m_view->rootIndex();
		QModelIndex row = model->index(0, 0, root);
		while (row.isValid() && !can_be(row))
			row = tree ? tree->indexBelow(row) : model->index(row.row() + 1, 0, root);
		return row;
	}

	QPointer<QAbstractItemView> m_view;
	std::function<void(const QModelIndex &)> m_open;
};

}

void qtkit_find_by_keys(QLineEdit *find, QAbstractItemView *view, std::function<void(const QModelIndex &)> open)
{
	new find_keys(find, view, std::move(open));
}

void qtkit_open_by_keys(QAbstractItemView *view, std::function<void(const QModelIndex &)> open,
                        std::function<void(const QModelIndex &, const QPoint &)> menu)
{
	new row_keys(view, std::move(open), std::move(menu));
}

void qtkit_open_by_tap(QTreeView *view, std::function<bool(const QModelIndex &)> opens)
{
	struct second_tap {
		QElapsedTimer since;
		QTimer over;
		bool by_double = false;
	};
	const auto last = std::make_shared<second_tap>();
	last->over.setSingleShot(true);
	// Qt's double click shuts what the first tap has opened.
	QObject::connect(&last->over, &QTimer::timeout, view, [view, last] { view->setExpandsOnDoubleClick(last->by_double); });
	QObject::connect(view, &QAbstractItemView::clicked, view, [view, last, opens = std::move(opens)](const QModelIndex &row) {
		// The arrow's own press has no click.
		if (!qtkit_finger_acts())
			return;
		const QModelIndex branch = row.siblingAtColumn(0);
		if (!view->model()->hasChildren(branch) || (opens && !opens(branch)))
			return;
		const int apart = QApplication::doubleClickInterval();
		if (last->since.isValid() && last->since.elapsed() < apart)
			return;
		last->since.start();
		if (!last->over.isActive())
			last->by_double = view->expandsOnDoubleClick();
		view->setExpandsOnDoubleClick(false);
		last->over.start(apart);
		view->setExpanded(branch, !view->isExpanded(branch));
	});
}

void qtkit_click_by_name(QAbstractItemView *view, std::function<QString(const QModelIndex &)> name)
{
	new name_clicker(view, std::move(name));
}

void qtkit_fill_column(QAbstractItemView *view, int column)
{
	QHeaderView *header = header_of(view);
	if (!header)
		return;
	// Two would each take the other's filling for a width of its own.
	if (QObject *before = view->findChild<QObject *>(column_filler::name(), Qt::FindDirectChildrenOnly)) {
		qCDebug(list_log, "%s %s fills column %d from now on, and no more the one before", view->metaObject()->className(),
		        qPrintable(view->objectName()), column);
		delete before;
	}
	new column_filler(view, header, column);
}

void qtkit_narrow_columns(QAbstractItemView *view, const QList<int> &keep, int below)
{
	if (QHeaderView *header = header_of(view))
		new column_narrower(view, header, keep, below);
}

void qtkit_wrap_columns(QTreeView *view, const QList<int> &columns)
{
	view->setItemDelegate(new qtkit_wrapping_delegate(view, columns));
}

qtkit_wrapping_delegate::qtkit_wrapping_delegate(QTreeView *view, const QList<int> &columns)
    : QStyledItemDelegate(view), m_view(view), m_columns(columns)
{
	view->setWordWrap(true);
	view->setUniformRowHeights(false);
	// Once for a whole drag's worth of steps in one turn of the event loop.
	QTimer *again = new QTimer(this);
	again->setSingleShot(true);
	connect(again, &QTimer::timeout, view, [view] { view->doItemsLayout(); });
	connect(view->header(), &QHeaderView::sectionResized, again, [this, again](int column) {
		if (m_columns.contains(column))
			again->start(0);
	});
}

QSize qtkit_wrapping_delegate::sizeHint(const QStyleOptionViewItem &option,
                                        const QModelIndex &index) const
{
	if (!m_columns.contains(index.column()))
		return QStyledItemDelegate::sizeHint(option, index);
	int width = m_view->header()->sectionSize(index.column());
	if (m_view->header()->visualIndex(index.column()) == 0 || index.column() == m_view->treePosition()) {
		int depth = m_view->rootIsDecorated() ? 1 : 0;
		for (QModelIndex up = index.parent(); up.isValid() && up != m_view->rootIndex(); up = up.parent())
			++depth;
		width -= depth * m_view->indentation();
	}
	if (width <= 0)
		return QStyledItemDelegate::sizeHint(option, index);
	// The style wraps at the rectangle it is told, and a tree tells it none;
	// one of no height is none to it either.
	QStyleOptionViewItem within = option;
	within.rect = QRect(0, 0, width, QWIDGETSIZE_MAX);
	within.features |= QStyleOptionViewItem::WrapText;
	return QStyledItemDelegate::sizeHint(within, index);
}

qtkit_keep_place::qtkit_keep_place(QAbstractScrollArea *view, int column, int role)
    : m_view(view), m_column(column), m_role(role)
{
	if (!view)
		return;
	m_down = view->verticalScrollBar()->value();
	m_across = view->horizontalScrollBar()->value();
	QAbstractItemView *items = qobject_cast<QAbstractItemView *>(view);
	if (!items || !items->model() || !items->selectionModel())
		return;
	m_current = name_of(items->currentIndex());
	// Rows, whatever of them was chosen, but where it is cells that are.
	const bool by_cell = items->selectionBehavior() != QAbstractItemView::SelectRows;
	QSet<QString> seen;
	for (const QModelIndex &index : items->selectionModel()->selectedIndexes())
		if (const row_name row = name_of(index); !row.own.isEmpty() && (by_cell || !seen.contains(row.way))) {
			seen << row.way;
			m_chosen << row;
			m_chosen_at << index;
			m_had.insert(row.own, 0);
		}
	if (!m_current.own.isEmpty())
		m_had.insert(m_current.own, 0);
	if (qobject_cast<QTreeView *>(view) || !m_had.isEmpty())
		note(items->rootIndex(), QString());
	m_called.clear();
}

qtkit_keep_place::~qtkit_keep_place()
{
	restore();
}

QString qtkit_keep_place::key_of(const QModelIndex &index) const
{
	return index.isValid() ? index.siblingAtColumn(m_column).data(m_role).toString() : QString();
}

// What to add to `parent`'s way for each of its rows. Of several with one name
// it says which: the second was chosen and after the refill the first was, for
// the program to delete. And of how many, as with one more or less nobody can
// tell which is which; then none of them is chosen.
QStringList qtkit_keep_place::called(const QModelIndex &parent) const
{
	const QAbstractItemModel *model = static_cast<const QAbstractItemView *>(m_view.data())->model();
	QStringList names;
	QHash<QString, int> all, before;
	for (int row = 0; row < model->rowCount(parent); ++row) {
		names << key_of(model->index(row, 0, parent));
		++all[names.constLast()];
	}
	for (QString &name : names) {
		const int same = all.value(name);
		const QString which = same > 1 ? QStringLiteral("\x1e%1/%2").arg(before[name]++).arg(same) : QString();
		name = QChar(0x1f) + name + which;
	}
	return names;
}

qtkit_keep_place::row_name qtkit_keep_place::name_of(const QModelIndex &index) const
{
	const QModelIndex root = static_cast<const QAbstractItemView *>(m_view.data())->rootIndex();
	QModelIndexList down;
	for (QModelIndex at = index; at.isValid() && at != root; at = at.parent())
		down.prepend(at);
	QString way;
	for (const QModelIndex &at : std::as_const(down)) {
		if (!m_called.contains(at.parent()))
			m_called.insert(at.parent(), called(at.parent()));
		way += m_called.value(at.parent()).value(at.row());
	}
	return { way, key_of(index), index.column() };
}

void qtkit_keep_place::note(const QModelIndex &parent, const QString &way)
{
	const QTreeView *tree = qobject_cast<const QTreeView *>(m_view.data());
	const QAbstractItemModel *model = static_cast<const QAbstractItemView *>(m_view.data())->model();
	const QStringList names = called(parent);
	for (int row = 0; row < names.size(); ++row) {
		const QModelIndex at = model->index(row, 0, parent);
		if (const auto had = m_had.find(key_of(at)); had != m_had.end())
			++*had;
		if (model->rowCount(at) == 0)
			continue;
		const QString here = way + names.at(row);
		const bool open = tree && tree->isExpanded(at);
		m_open.insert(here, open);
		// Of several with one name, some open and some not, nobody can tell
		// which is which once they are more or fewer; nor of rows without one.
		// Each had the first one's, and a heading opened as another row went
		// (fuzznet).
		if (const QString own = key_of(at); !own.isEmpty()) {
			if (const auto known = m_open_anywhere.find(own); known == m_open_anywhere.end())
				m_open_anywhere.insert(own, open);
			else if (*known != open)
				known->reset();
		}
		note(at, here);
	}
}

void qtkit_keep_place::open(const QModelIndex &parent, const QString &way)
{
	QTreeView *tree = static_cast<QTreeView *>(m_view.data());
	const QAbstractItemModel *model = tree->model();
	const QStringList names = called(parent);
	for (int row = 0; row < names.size(); ++row) {
		const QModelIndex at = model->index(row, 0, parent);
		const QString here = way + names.at(row);
		// Under another branch now, it is known by its own name.
		if (const auto known = m_open.constFind(here); known != m_open.cend())
			tree->setExpanded(at, *known);
		else if (const auto own = m_open_anywhere.constFind(key_of(at)); own != m_open_anywhere.cend() && *own)
			tree->setExpanded(at, **own);
		open(at, here);
	}
}

void qtkit_keep_place::find(const QModelIndex &parent, const QString &way)
{
	const QAbstractItemModel *model = static_cast<const QAbstractItemView *>(m_view.data())->model();
	const QStringList names = called(parent);
	for (int row = 0; row < names.size(); ++row) {
		const QModelIndex at = model->index(row, 0, parent);
		const QString own = key_of(at), here = way + names.at(row);
		if (m_had.contains(own)) {
			m_named[own] << at;
			m_found.insert(here, at);
		}
		find(at, here);
	}
}

// Under another branch now, by its own name where no other has or had it: the
// one still there of two called the same is not the one that is gone.
QModelIndex qtkit_keep_place::now_at(const row_name &row) const
{
	if (row.own.isEmpty())
		return QModelIndex();
	QModelIndex at = m_found.value(row.way);
	if (const QModelIndexList named = m_named.value(row.own); !at.isValid() && named.size() == 1 && m_had.value(row.own) <= 1)
		at = named.constFirst();
	// In the cell it was in: somebody going along a row by the keys was put
	// back to its start at each refill (fuzznet).
	const QModelIndex cell = at.siblingAtColumn(row.column);
	return cell.isValid() ? cell : at;
}

void qtkit_keep_place::restore()
{
	if (m_done || !m_view)
		return;
	m_done = true;
	QAbstractItemView *items = qobject_cast<QAbstractItemView *>(m_view.data());
	if (items && items->model() && items->selectionModel()) {
		if (!m_had.isEmpty())
			find(items->rootIndex(), QString());
		if (qobject_cast<QTreeView *>(items) && !m_open.isEmpty())
			open(items->rootIndex(), QString());
		if (const QModelIndex at = now_at(m_current); at.isValid()) {
			// Without going to it: a tree opens whatever is folded over the
			// row it goes to, and a branch folded over the current one opened
			// at each refill (diskcfgd).
			const bool goes_to = items->hasAutoScroll();
			items->setAutoScroll(false);
			items->selectionModel()->setCurrentIndex(at, QItemSelectionModel::NoUpdate);
			items->setAutoScroll(goes_to);
		} else if (!m_current.own.isEmpty() && key_of(items->currentIndex()) != m_current.own) {
			items->selectionModel()->setCurrentIndex(QModelIndex(), QItemSelectionModel::NoUpdate);
		}
		const bool rows = items->selectionBehavior() == QAbstractItemView::SelectRows;
		const QItemSelectionModel::SelectionFlags how =
		    items->selectionBehavior() == QAbstractItemView::SelectRows
		        ? QItemSelectionModel::Select | QItemSelectionModel::Rows
		        : QItemSelectionModel::SelectionFlags(QItemSelectionModel::Select);
		// All at once: one by one each is weighed against all before it, and two
		// thousand rows took a second.
		QItemSelection chosen;
		QSet<QModelIndex> known;
		for (qsizetype each = 0; each < m_chosen.size(); ++each) {
			const row_name &row = m_chosen.at(each);
			QModelIndex at = now_at(row);
			// One of several called the same, which has not been taken away.
			if (const QModelIndex was = m_chosen_at.at(each); !at.isValid() && was.isValid() && key_of(was) == row.own)
				at = was;
			known << (rows ? at.siblingAtColumn(0) : at);
			if (at.isValid())
				chosen.select(at, at);
			else
				qCDebug(list_log, "the chosen row \"%s\" is gone from %s after its refill; not chosen again",
				        qPrintable(row.own), items->metaObject()->className());
		}
		// A table filled where it stands has the choice at the row's number still,
		// or Qt's own beside one taken away: Delete, pressed next, was for a row
		// nobody chose (netcfgd, fuzznet).
		QItemSelection stray;
		if (!m_chosen.isEmpty())
			for (const QModelIndex &index : items->selectionModel()->selectedIndexes())
				if (!known.contains(rows ? index.siblingAtColumn(0) : index))
					stray.select(index, index);
		if (!stray.isEmpty())
			items->selectionModel()->select(stray, QItemSelectionModel::Deselect);
		if (!chosen.isEmpty())
			items->selectionModel()->select(chosen, how);
		// The bars' range is worked out with the rows, and a value past it
		// now would be cut to the top.
		items->doItemsLayout();
	}
	m_view->verticalScrollBar()->setValue(m_down);
	m_view->horizontalScrollBar()->setValue(m_across);
}

namespace {

// Where a row stands among those shown: its place under its parent, and
// before that its parent's. By the row alone the first under one branch and
// the first under another were one line.
QList<int> standing(QModelIndex index)
{
	QList<int> at;
	for (; index.isValid(); index = index.parent())
		at.prepend(index.row());
	return at;
}

const QHeaderView *columns_of(const QAbstractItemView *view)
{
	if (const QTreeView *tree = qobject_cast<const QTreeView *>(view))
		return tree->header();
	if (const QTableView *table = qobject_cast<const QTableView *>(view))
		return table->horizontalHeader();
	return nullptr;
}

QString text_of(const QAbstractItemView *view, const QModelIndexList &cells)
{
	const QHeaderView *columns = columns_of(view);
	const QTableView *table = qobject_cast<const QTableView *>(view);
	QMap<QList<int>, QMap<int, QString>> rows;
	// Of any row: a cell chosen in the second column alone went into a
	// spreadsheet's first.
	QMap<int, QString> places;
	for (const QModelIndex &cell : cells) {
		if (columns && columns->isSectionHidden(cell.column()))
			continue;
		// A tree and a list choose no hidden row; a table does, where its
		// neighbours are chosen, or all.
		if (table && table->isRowHidden(cell.row()))
			continue;
		QList<int> row = standing(cell);
		// A table's rows can be dragged into another order.
		if (table)
			row.last() = table->verticalHeader()->visualIndex(cell.row());
		const int place = columns ? columns->visualIndex(cell.column()) : cell.column();
		rows[row][place] = cell.data(Qt::DisplayRole).toString();
		places.insert(place, QString());
	}
	QStringList lines;
	for (const QMap<int, QString> &row : std::as_const(rows)) {
		QMap<int, QString> whole = places;
		whole.insert(row);
		lines << QStringList(whole.values()).join(QLatin1Char('\t'));
	}
	return lines.join(QLatin1Char('\n'));
}

class list_copier : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::KeyPress) {
			QAbstractItemView *view = qobject_cast<QAbstractItemView *>(watched);
			return view && static_cast<QKeyEvent *>(event)->matches(QKeySequence::Copy) &&
			       copy(qtkit_chosen_text(view));
		}
		// While somebody is asked, all that he shows for it, in a loop of its own
		// as well.
		if (event->type() == QEvent::Show && m_asked.level >= 0 && watched->isWidgetType()) {
			const QWidget *shown = static_cast<QWidget *>(watched);
			m_asked.shown |= shown->isWindow() || shown == qtkit_open_sheet();
		}
		if (asking()) {
			if (event->type() == QEvent::ContextMenu)
				m_asked.dialog = qobject_cast<QDialog *>(watched);
			return false;
		}
		return event->type() == QEvent::ContextMenu && watched->isWidgetType() &&
		       offer(static_cast<QWidget *>(watched), static_cast<QContextMenuEvent *>(event));
	}

private:
	static bool copy(const QString &text)
	{
		if (text.isEmpty())
			return false;
		QGuiApplication::clipboard()->setText(text);
		return true;
	}

	bool offer(QWidget *on, QContextMenuEvent *event)
	{
		QPointer<QAbstractItemView> view = qobject_cast<QAbstractItemView *>(on->parentWidget());
		if (!view || view->viewport() != on)
			return false;
		const QPersistentModelIndex under = view->indexAt(event->pos());
		// Everybody who may have a menu for it is asked first, the view and
		// what it stands in: a view that has one by its own event handler
		// says nowhere that it has.
		const asked before = std::exchange(m_asked, asked{ QThread::currentThread()->loopLevel() });
		QCoreApplication::sendEvent(on, event);
		const asked answer = std::exchange(m_asked, before);
		// A dialog takes every one, for its What's This, and mostly has none: a
		// list in one had no menu at all.
		const bool taken = event->isAccepted() && (!answer.dialog || answer.shown);
		// Or Qt asks what the view stands in once more.
		event->accept();
		if (taken || !view)
			return true;
		QString text = qtkit_chosen_text(view);
		// A view of which nothing can be chosen has rows to copy all the same.
		if (text.isEmpty() && under.isValid()) {
			QModelIndexList row;
			for (int column = 0; column < under.model()->columnCount(under.parent()); ++column)
				row << under.sibling(under.row(), column);
			text = text_of(view, row);
		}
		if (text.isEmpty())
			return true;
		QMenu *menu = new QMenu(view);
		menu->setAttribute(Qt::WA_DeleteOnClose);
		QAction *action = menu->addAction(QCoreApplication::translate("qtkit_list", "&Copy"));
		action->setShortcut(QKeySequence::Copy);
		connect(action, &QAction::triggered, this, [text] { copy(text); });
		qtkit_popup_menu(menu, view, event->globalPos());
		return true;
	}

	struct asked {
		int level = -1; // the event loop it is asked in
		bool dialog = false; // who had it last is one
		bool shown = false;
	};

	// Not in a loop further in: a window opened by the menu that was asked for
	// has lists of its own.
	bool asking() const { return m_asked.level == QThread::currentThread()->loopLevel(); }

	asked m_asked;
};

}

namespace {

class list_stiller : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		const QEvent::Type type = event->type();
		if (type == QEvent::InputMethodQuery)
			return refuse_keyboard(qobject_cast<QAbstractItemView *>(watched),
			                       static_cast<QInputMethodQueryEvent *>(event));
		if ((type == QEvent::MouseButtonPress || type == QEvent::MouseButtonDblClick) && watched->isWidgetType())
			hold(qobject_cast<QAbstractItemView *>(watched->parent()), watched);
		return false;
	}

private:
	// The press starts the timer only where the view scrolls by itself, and
	// nothing else of that is wanted before the event loop turns: a drag to
	// the edge comes after.
	static void hold(QAbstractItemView *view, const QObject *pressed)
	{
		if (!view || view->viewport() != pressed || !view->hasAutoScroll())
			return;
		view->setAutoScroll(false);
		QTimer::singleShot(0, view, [view] { view->setAutoScroll(true); });
	}

	// Where a row is edited the focus is its editor's. But a list that begins
	// to edit at any key takes a composed one too, by a keyboard on a desk.
	static bool refuse_keyboard(const QAbstractItemView *view, QInputMethodQueryEvent *asked)
	{
		if (!view || !(asked->queries() & Qt::ImEnabled) ||
		    (!qtkit_touch() && (view->editTriggers() & QAbstractItemView::AnyKeyPressed)))
			return false;
		asked->setValue(Qt::ImEnabled, false);
		asked->accept();
		return true;
	}
};

}

namespace {

// Laid over the viewport, which it goes with. What is asked of the view is
// asked at the viewport's own painting: a model set later, and rows that a
// filter hides, are told to nobody.
class empty_words : public QLabel {
public:
	explicit empty_words(QWidget *viewport) : QLabel(viewport)
	{
		setObjectName(QStringLiteral("qtkit_empty_words"));
		setTextFormat(Qt::PlainText);
		// The list under it is still what is clicked.
		setAttribute(Qt::WA_TransparentForMouseEvents);
		setGeometry(viewport->rect());
		hide();
		viewport->installEventFilter(this);
		look();
	}

	void look()
	{
		// While the view is being destroyed this says that it is one no more.
		const QAbstractItemView *view = qobject_cast<const QAbstractItemView *>(parentWidget()->parentWidget());
		if (view)
			setVisible(!text().isEmpty() && shows_none(view));
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::Resize) {
			setGeometry(parentWidget()->rect());
		} else if (event->type() == QEvent::Paint && watched == parentWidget()) {
			const QAbstractItemView *view = qobject_cast<const QAbstractItemView *>(watched->parent());
			if (view && isHidden() == (!text().isEmpty() && shows_none(view)))
				QTimer::singleShot(0, this, [this] { look(); });
		}
		return QLabel::eventFilter(watched, event);
	}

	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		// The view's, which has a style sheet's colours; this has not.
		painter.setPen(qtkit_dim(parentWidget()->parentWidget()->palette()));
		constexpr int round = 8;
		painter.drawText(rect().adjusted(round, round, -round, -round), Qt::AlignCenter | Qt::TextWordWrap, text());
	}

private:
	bool shows_none(const QAbstractItemView *view)
	{
		const QModelIndex root = view->rootIndex();
		const int rows = view->model() ? view->model()->rowCount(root) : 0;
		const QTreeView *tree = qobject_cast<const QTreeView *>(view);
		const QTableView *table = qobject_cast<const QTableView *>(view);
		const QListView *list = qobject_cast<const QListView *>(view);
		const auto shown = [&](int row) {
			return !(tree    ? tree->isRowHidden(row, root)
			         : table ? table->isRowHidden(row)
			         : list  ? list->isRowHidden(row)
			                 : false);
		};
		// The one found last is asked first: at each painting of a long list
		// with all but its end filtered away, every row was asked.
		if (m_shown < rows && shown(m_shown))
			return false;
		for (m_shown = 0; m_shown < rows; ++m_shown)
			if (shown(m_shown))
				return false;
		return true;
	}

	int m_shown = 0;
};

}

void qtkit_say_when_empty(QAbstractItemView *view, const QString &words)
{
	QLabel *label = view->viewport()->findChild<QLabel *>(QStringLiteral("qtkit_empty_words"), Qt::FindDirectChildrenOnly);
	empty_words *there = label ? static_cast<empty_words *>(label) : new empty_words(view->viewport());
	there->setText(words);
	there->look();
}

void qtkit_still_lists(QApplication &application)
{
	if (qtkit_once(application, "qtkit_still_lists"))
		application.installEventFilter(new list_stiller(&application));
}

void qtkit_copy_from_lists(QApplication &application)
{
	if (qtkit_once(application, "qtkit_copy_from_lists"))
		application.installEventFilter(new list_copier(&application));
}

QString qtkit_chosen_text(const QAbstractItemView *view)
{
	return view && view->selectionModel() ? text_of(view, view->selectionModel()->selectedIndexes()) : QString();
}

bool qtkit_sorted_item::operator<(const QTreeWidgetItem &other) const
{
	const QTreeWidget *tree = treeWidget();
	const int column = tree ? tree->sortColumn() : 0;
	const QVariant value = data(column, k_value), others = other.data(column, k_value);
	if (value.isValid() != others.isValid())
		return value.isValid() == (!tree || tree->header()->sortIndicatorOrder() == Qt::AscendingOrder);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
	if (value.isValid())
		return QVariant::compare(value, others) == QPartialOrdering::Less;
#else
	if (value.isValid())
		return value < others;
#endif
	return QString::localeAwareCompare(text(column), other.text(column)) < 0;
}
