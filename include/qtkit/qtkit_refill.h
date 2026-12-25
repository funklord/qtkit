// qtkit_refill.h -- a list filled again only once nobody has hold of it
// (project.md, *Lists*).

#ifndef QTKIT_REFILL_H
#define QTKIT_REFILL_H

#include <QElapsedTimer>
#include <QList>
#include <QObject>
#include <QString>
#include <QTimer>
#include <QVariant>

#include <functional>
#include <optional>

class QComboBox;
class QWidget;

// What fills `view`, asked for as often as news comes. Between a press and its
// release a list emptied and filled has forgotten the row, and the tap does
// nothing; filled in place, another row is under the finger. With a row's menu
// open the program acts on whoever stands there when the choice is made. So
// ask() fills at once or, while `view` is pressed or a menu, a drop-down list
// or a sheet is open anywhere, as soon as that is over, once however often it
// was asked. A press whose release never comes, as a dialog of the system's
// may keep it, holds for ten seconds. What was chosen and scrolled to is
// qtkit_keep_place's, in qtkit_list.h.
class qtkit_refill : public QObject {
public:
	// Goes with `view`.
	qtkit_refill(QWidget *view, std::function<void()> fill);

	void ask();
	// Whether it would wait now, for a program that asks before it fetches.
	bool held() const;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	QWidget *m_view;
	std::function<void()> m_fill;
	mutable QElapsedTimer m_pressed;
	QTimer m_owed;
};

struct qtkit_combo_item {
	QString text;
	// Qt::UserRole, and the role after it for a second thing to know.
	QVariant data = {};
	QVariant more = {};
};

// A combo box's entries as they are now, for a program that looks every few
// seconds. The same as before are left alone, and so is everything while its
// list or sheet is open or somebody writes in it: filled anew that went back to
// the first row under somebody walking down it, and the row they took was
// another. The next look
// fills it. `chosen` is the row to choose, -1 for none; not told, what was
// chosen stays so, by its data where it has any and else by its text, and the
// first is where it is gone. The combo box says that its choice has changed
// only where it has, and once. Whether anything was changed.
bool qtkit_fill_combo(QComboBox *combo, const QList<qtkit_combo_item> &items, std::optional<int> chosen = {});

#endif
