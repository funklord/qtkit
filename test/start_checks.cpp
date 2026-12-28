#include "start_checks.h"

#include "check.h"
#include "qtkit/qtkit_list.h"
#include "qtkit/qtkit_start.h"

#include <QApplication>
#include <QCalendarWidget>
#include <QClipboard>
#include <QLabel>
#include <QListWidget>
#include <QProcess>
#include <QScroller>
#include <QTest>
#include <QVBoxLayout>

#include <cstdio>

namespace {

// The names of a program's own two files, a list and a label quoting one.
struct program {
	QWidget window;
	QListWidget list;
	QLabel quoted{ QStringLiteral("<b>notes</b>.txt") };

	program()
	{
		QVBoxLayout *column = new QVBoxLayout(&window);
		column->addWidget(&list);
		column->addWidget(&quoted);
		list.setSelectionMode(QAbstractItemView::ExtendedSelection);
		list.addItems({ QStringLiteral("one"), QStringLiteral("two") });
		window.show();
		QTest::qWait(20);
	}

	QString copied()
	{
		QApplication::clipboard()->clear();
		list.selectAll();
		QTest::keyClick(&list, Qt::Key_C, Qt::ControlModifier);
		return QApplication::clipboard()->text();
	}
};

}

void test_start_apart()
{
	QProcess apart;
	apart.setProcessChannelMode(QProcess::ForwardedChannels);
	apart.start(QCoreApplication::applicationFilePath(), { QStringLiteral("--start") });
	check(apart.waitForFinished(60000) && apart.exitStatus() == QProcess::NormalExit && apart.exitCode() == 0,
	      "a program of one call has the mends (its own checks are above)");
}

void test_start(QApplication &application)
{
	{
		program by_qt;
		check(by_qt.quoted.textFormat() == Qt::AutoText && !by_qt.copied().contains(QLatin1String("one\ntwo")) &&
		      !QScroller::hasScroller(by_qt.list.viewport()), "Qt's program has none of it");
	}
	qtkit_start(application, qtkit_mend_scroll_lists_by_finger);
	program ours;
	check(ours.quoted.textFormat() == Qt::PlainText, "after one call a name is shown as written");
	check(ours.copied().contains(QLatin1String("one\ntwo")), "and every chosen row is copied");
	check(!QScroller::hasScroller(ours.list.viewport()), "and what the program does its own way is left to it");
	const qsizetype made = application.children().size();
	qtkit_start(application, qtkit_mend_scroll_lists_by_finger);
	qtkit_copy_from_lists(application);
	qtkit_still_lists(application);
	check(application.children().size() == made, "asked for twice, a mend is put on once");
	qtkit_start(application);
	program all;
	check(QScroller::hasScroller(all.list.viewport()), "nothing left out, lists go with a finger");
	QCalendarWidget calendar;
	calendar.findChild<QWidget *>(QStringLiteral("qt_calendar_yearedit"))->setAccessibleName(QStringLiteral("Year of birth"));
	calendar.show();
	const auto said = [&](const char *part) { return calendar.findChild<QWidget *>(QLatin1String(part))->accessibleName(); };
	check(!said("qt_calendar_prevmonth").isEmpty() && said("qt_calendar_prevmonth") != said("qt_calendar_nextmonth") &&
	          said("qt_calendar_yearedit") == QLatin1String("Year of birth"),
	      "a calendar's arrows are told apart by a screen reader, and a name of the program's stays");
}
