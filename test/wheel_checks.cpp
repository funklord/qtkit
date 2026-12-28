#include "wheel_checks.h"

#include "check.h"
#include "qtkit/qtkit_wheel.h"

#include <QApplication>
#include <QComboBox>
#include <QDialog>
#include <QListWidget>
#include <QScrollArea>
#include <QScrollBar>
#include <QSlider>
#include <QSpinBox>
#include <QTabBar>
#include <QVBoxLayout>
#include <QWheelEvent>

namespace {

void notch(QWidget *over, int delta = -120)
{
	const QPointF middle = over->rect().center();
	QWheelEvent wheel(middle, over->mapToGlobal(middle), QPoint(), QPoint(0, delta), Qt::NoButton,
	                  Qt::NoModifier, Qt::NoScrollPhase, false);
	QApplication::sendEvent(over, &wheel);
}

QComboBox *a_choice(QWidget *parent = nullptr)
{
	QComboBox *box = new QComboBox(parent);
	box->addItems({ QStringLiteral("system"), QStringLiteral("light"), QStringLiteral("dark") });
	return box;
}

// A page taller than its window, with one of each control.
struct page {
	QScrollArea area;
	QWidget *inside = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(inside);
	QComboBox *choice = a_choice();
	QSpinBox *number = new QSpinBox;
	QSlider *slide = new QSlider(Qt::Horizontal);
	QTabBar *tabs = new QTabBar;
	QListWidget *list = new QListWidget;

	page()
	{
		tabs->addTab(QStringLiteral("one"));
		tabs->addTab(QStringLiteral("two"));
		number->setValue(50);
		slide->setValue(50);
		for (QWidget *each : QWidgetList{ choice, number, slide, tabs, list })
			column->addWidget(each);
		column->addSpacing(2000);
		area.setWidget(inside);
		area.resize(300, 200);
		area.show();
		QApplication::processEvents();
	}
	int at() const { return area.verticalScrollBar()->value(); }
	bool untouched() const
	{
		return choice->currentIndex() == 0 && number->value() == 50 && slide->value() == 50 &&
		       tabs->currentIndex() == 0;
	}
};

}

void test_wheel()
{
	{
		page plain;
		notch(plain.choice);
		check(plain.choice->currentIndex() == 1 && plain.at() == 0,
		      "Qt's own combo box changes by the wheel, or there is nothing to mend");
	}

	page guarded;
	qtkit_wheel_to_page(guarded.inside);
	int before = 0;
	bool every = true;
	for (QWidget *over : QWidgetList{ guarded.choice, guarded.number, guarded.slide, guarded.tabs }) {
		notch(over);
		every = every && guarded.at() > before;
		before = guarded.at();
	}
	check(every && guarded.untouched(), "a notch over each control scrolls the page and changes none");
	guarded.choice->setFocus();
	notch(guarded.choice);
	check(guarded.untouched(), "nor with the focus in it");
	for (int i = 0; i < 4; ++i)
		notch(guarded.choice, -30);
	check(guarded.at() > before, "a touchpad's small steps add up");
	before = guarded.at();
	notch(guarded.choice, 120);
	check(guarded.at() < before, "and back the other way");

	QWidget *group = new QWidget;
	QVBoxLayout *in_group = new QVBoxLayout(group);
	QComboBox *late = a_choice();
	in_group->addWidget(late);
	guarded.column->insertWidget(0, group);
	QApplication::processEvents();
	guarded.area.verticalScrollBar()->setValue(0);
	notch(late);
	check(late->currentIndex() == 0 && guarded.at() > 0, "a control added later too");

	// In a list that is itself on the page, with nothing of its own to scroll.
	QListWidgetItem *row = new QListWidgetItem(guarded.list);
	QComboBox *in_row = a_choice();
	guarded.list->setItemWidget(row, in_row);
	QApplication::processEvents();
	guarded.area.verticalScrollBar()->setValue(0);
	notch(in_row);
	check(in_row->currentIndex() == 0 && guarded.at() > 0, "past a list with nowhere to scroll, to the page");

	// And where the list is at its own end.
	for (int more = 0; more < 60; ++more)
		guarded.list->addItem(QStringLiteral("row"));
	guarded.list->setFixedHeight(80);
	QApplication::processEvents();
	guarded.area.verticalScrollBar()->setValue(0);
	notch(in_row);
	check(guarded.at() == 0 && guarded.list->verticalScrollBar()->value() > 0, "a list with more to show goes first");
	guarded.list->verticalScrollBar()->setValue(guarded.list->verticalScrollBar()->maximum());
	notch(in_row);
	check(guarded.at() > 0 && in_row->currentIndex() == 0, "and at its end the page goes on");

	QDialog over_it(guarded.inside);
	QVBoxLayout in_dialog(&over_it);
	QComboBox *apart = a_choice();
	in_dialog.addWidget(apart);
	over_it.show();
	QApplication::processEvents();
	guarded.area.verticalScrollBar()->setValue(0);
	notch(apart);
	check(apart->currentIndex() == 1 && guarded.at() == 0,
	      "a dialog opened from the page is no part of it, and keeps the wheel");

	guarded.area.resize(300, 4000);
	QApplication::processEvents();
	notch(guarded.choice);
	check(guarded.choice->currentIndex() == 0, "on a page that fits its controls do not change either");
}
