// qtkit_refill.h -- a list filled again only once nobody has hold of it
// (project.md, *Lists*).

#ifndef QTKIT_REFILL_H
#define QTKIT_REFILL_H

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

#include <functional>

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

#endif
