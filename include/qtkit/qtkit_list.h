// qtkit_list.h -- what lists, trees and tables leave to each program:
// columns that fill and can be dragged, text that wraps in its column, the
// columns a narrow one keeps, and the reader's place across a refill
// (project.md, *Lists*).

#ifndef QTKIT_LIST_H
#define QTKIT_LIST_H

#include <QHash>
#include <QList>
#include <QModelIndex>
#include <QPersistentModelIndex>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <QStyledItemDelegate>
#include <QTreeWidgetItem>
#include <QVariant>

#include <functional>
#include <optional>

class QAbstractItemView;
class QAbstractScrollArea;
class QApplication;
class QLineEdit;
class QPoint;
class QTreeView;

// Every column of a tree or a table can be dragged, and `column` has what
// the others leave -- until it is dragged itself, when that width stays. Qt
// has one or the other: a Stretch section fills and cannot be dragged. One
// column of a view: called again, the last is it.
void qtkit_fill_column(QAbstractItemView *view, int column);

// The columns outside `keep` hidden while the view is narrower than `below`
// pixels, and shown again when it is not. The first is never hidden: a row
// without it is a blank line. One the program hid itself stays hidden.
void qtkit_narrow_columns(QAbstractItemView *view, const QList<int> &keep, int below);

// Text in `columns` wraps at its column's width, its row as tall as that
// needs, and again when the column is dragged. setWordWrap() on a tree wraps
// what is drawn and gives the row one line's height.
void qtkit_wrap_columns(QTreeView *view, const QList<int> &columns);

// What qtkit_wrap_columns() gives the view, for a program with a delegate of
// its own to make from it.
class qtkit_wrapping_delegate : public QStyledItemDelegate {
public:
	qtkit_wrapping_delegate(QTreeView *view, const QList<int> &columns);
	QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override;

private:
	QTreeView *m_view;
	QList<int> m_columns;
};

// A row of a QTreeWidget that sorts by what it is worth and not by its words, a
// price or a date: in a column where `k_value` is set, by that, a row without one
// last whichever way it is sorted. Words by the language's own order.
class qtkit_sorted_item : public QTreeWidgetItem {
public:
	static constexpr int k_value = Qt::UserRole + 0x716b;
	using QTreeWidgetItem::QTreeWidgetItem;
	void set_value(int column, const QVariant &value) { setData(column, k_value, value); }
	bool operator<(const QTreeWidgetItem &other) const override;
};

// A click and a double click on a row that was remade between press and
// release, or between the two clicks. Qt goes by the model's index, which
// goes with a refill, and then says nothing: on a phone reading ten thousand
// tunes no folder opened. The row is known by what `name` says of it, the
// text of its first column unless told, and the view's own clicked() and
// doubleClicked() are sent where Qt sent neither.
void qtkit_click_by_name(QAbstractItemView *view,
                         std::function<QString(const QModelIndex &)> name = {});

// A list whose rows a tap opens, by a program that listens to clicked(), for a
// keyboard and a remote too: Return, Enter, Space or Select is `open` of the
// current row, once however long it is held, and Menu or Shift+F10 is `menu`
// at it, where there is one. Not activated(): where the desktop opens by one
// click that comes with every tap as well, and the row opened twice. And no
// row is marked as current until something has gone to it; Qt marks the first
// as the list gets the keyboard.
void qtkit_open_by_keys(QAbstractItemView *view, std::function<void(const QModelIndex &)> open,
                        std::function<void(const QModelIndex &, const QPoint &)> menu = {});

// A finger's tap on the row of a branch opens it and shuts it, as in a phone's
// own lists: Qt does by the arrow alone, 20 pixels wide, and by a double tap.
// Two taps in a row are one. `opens` says of which branches, where a tap on
// some does something else; all of them unless told. A mouse has it as before,
// and clicked() is sent all the same.
void qtkit_open_by_tap(QTreeView *view, std::function<bool(const QModelIndex &)> opens = {});

// `find`, a field a list is searched by, for a keyboard: Down and Page Down go
// into the list, to the row that is chosen or else the first that can be,
// headings passed over. By Qt they do nothing in a field, and only Tab led to
// what was found. With `open`, Return is that of the same row, and goes no
// further: in a dialog it pressed OK. The field says no returnPressed() then.
void qtkit_find_by_keys(QLineEdit *find, QAbstractItemView *view,
                        std::function<void(const QModelIndex &)> open = {});

// `words` in the middle of the list while it shows no row, having none or with
// all of them hidden by a filter: a blank rectangle is as well one that is
// still loading, or broken. Called again it says something else, such as what
// was looked for and not found; and with no words, nothing.
void qtkit_say_when_empty(QAbstractItemView *view, const QString &words);

// No list, tree or table of the program does by itself what a press on it did
// not ask for: Qt scrolls to the row half a second later, and a tree sideways
// too, to where its column begins; and it asks a phone for its keyboard,
// which came up over the rows of lists nobody can edit. The keys still take
// the view along, and a drag to its edge still scrolls. Called once, in main().
void qtkit_still_lists(QApplication &application);

// Ctrl+C in any list, tree or table of the program copies what is chosen, a
// row to a line and its cells by tabs, as a spreadsheet takes them, where Qt
// copies the current cell alone. And a right click, or a finger held, offers
// Copy where nothing else has a menu for it. Called once, in main().
void qtkit_copy_from_lists(QApplication &application);

// What that copies: the rows and the columns in the order they are shown, and
// none that are hidden. A cell not chosen beside one that is, is left empty. In
// a view that copies by its own keyPressEvent(), this goes before it.
QString qtkit_chosen_text(const QAbstractItemView *view);

// A reader's place, kept while what is shown is cleared and filled again:
// where it was scrolled, and in an item view the rows or cells chosen, the
// current one, and which branches were open. Made before the refill; the destructor
// puts it back, or restore() before. Rows are known again by the text of
// `column`, or by what it holds under `role`, and a tree's by those of the
// branches it is in; one no longer there is chosen no more, in a table filled
// where it stands too, by setItem(), whose choice is by the row's number. Several of one
// name in one place are told apart by their order, while they are as many.
class qtkit_keep_place {
public:
	explicit qtkit_keep_place(QAbstractScrollArea *view, int column = 0, int role = Qt::DisplayRole);
	~qtkit_keep_place();
	qtkit_keep_place(const qtkit_keep_place &) = delete;
	qtkit_keep_place &operator=(const qtkit_keep_place &) = delete;

	void restore();

private:
	QString key_of(const QModelIndex &index) const;
	// A row by the names on the way to it, and by its own.
	struct row_name {
		QString way, own;
		int column = 0;
	};
	row_name name_of(const QModelIndex &index) const;
	QStringList called(const QModelIndex &parent) const;
	void note(const QModelIndex &parent, const QString &way);
	void open(const QModelIndex &parent, const QString &way);
	void find(const QModelIndex &parent, const QString &way);
	QModelIndex now_at(const row_name &row) const;

	QPointer<QAbstractScrollArea> m_view;
	int m_column, m_role;
	int m_down = 0, m_across = 0;
	row_name m_current;
	QList<row_name> m_chosen;
	// Where Qt has each of those now.
	QList<QPersistentModelIndex> m_chosen_at;
	// How many rows had the own name of one of those, and what has it now.
	QHash<QString, int> m_had;
	QHash<QString, QModelIndexList> m_named;
	QHash<QString, QModelIndex> m_found;
	QHash<QString, bool> m_open;
	QHash<QString, std::optional<bool>> m_open_anywhere; // none: they differ
	// While name_of() is asked for row after row.
	mutable QHash<QModelIndex, QStringList> m_called;
	bool m_done = false;
};

#endif
