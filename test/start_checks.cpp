#include "start_checks.h"

#include "check.h"
#include "qtkit/qtkit_file_list.h"
#include "qtkit/qtkit_list.h"
#include "qtkit/qtkit_start.h"

#include <QApplication>
#include <QCalendarWidget>
#include <QClipboard>
#include <QFile>
#include <QFileDialog>
#include <QFileIconProvider>
#include <QFileSystemModel>
#include <QLabel>
#include <QListWidget>
#include <QProcess>
#include <QScroller>
#include <QTemporaryDir>
#include <QTest>
#include <QVBoxLayout>

#include <cstdio>

#include <sys/inotify.h>
#include <unistd.h>

namespace {

// How many files a dialog of Qt's own opened to list a folder of three whose
// names say nothing of what they are.
int opened_by_a_dialog(QStringList *types = nullptr)
{
	QTemporaryDir folder;
	for (const char *name : { "store", "notes", "store.wal" }) {
		QFile file(folder.filePath(QLatin1String(name)));
		if (!file.open(QIODevice::WriteOnly) || file.write("one\n") != 4)
			return -1;
	}
	const int told = inotify_init1(IN_NONBLOCK);
	if (told < 0 || inotify_add_watch(told, QFile::encodeName(folder.path()).constData(), IN_OPEN) < 0)
		return -1;
	QFileDialog dialog(nullptr, QString(), folder.path());
	dialog.setOption(QFileDialog::DontUseNativeDialog);
	dialog.show();
	const QFileSystemModel *model = dialog.findChild<QFileSystemModel *>();
	const auto row = [&](int at, int column = 0) {
		return model->index(at, column, model->index(folder.path())).data().toString();
	};
	if (!model || !QTest::qWaitFor([&] { return model->rowCount(model->index(folder.path())) == 3 && !row(2, 2).isEmpty(); }))
		return -1;
	QTest::qWait(100);
	if (types)
		*types = { row(0, 2), row(1, 2), row(2, 2) };
	int opened = 0;
	alignas(inotify_event) char told_of[4096];
	for (ssize_t length; (length = read(told, told_of, sizeof told_of)) > 0;) {
		for (ssize_t at = 0; at < length;) {
			const inotify_event *one = reinterpret_cast<const inotify_event *>(told_of + at);
			opened += !(one->mask & IN_ISDIR);
			at += ssize_t(sizeof(inotify_event)) + one->len;
		}
	}
	close(told);
	return opened;
}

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
		check(opened_by_a_dialog() > 0, "Qt's file dialog opens the files it lists");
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
	QStringList types;
	check(opened_by_a_dialog(&types) == 0 && types.size() == 3 && !types.contains(QString()),
	      "a file dialog lists a folder with none of its files opened, and has a type for each");
	QFileDialog own;
	own.setOption(QFileDialog::DontUseNativeDialog);
	QFileIconProvider theirs;
	own.setIconProvider(&theirs);
	check(own.iconProvider() == &theirs && qtkit_icons_by_name() == qtkit_icons_by_name(),
	      "and one given an icon provider keeps it");
	QCalendarWidget calendar;
	calendar.findChild<QWidget *>(QStringLiteral("qt_calendar_yearedit"))->setAccessibleName(QStringLiteral("Year of birth"));
	calendar.show();
	const auto said = [&](const char *part) { return calendar.findChild<QWidget *>(QLatin1String(part))->accessibleName(); };
	check(!said("qt_calendar_prevmonth").isEmpty() && said("qt_calendar_prevmonth") != said("qt_calendar_nextmonth") &&
	          said("qt_calendar_yearedit") == QLatin1String("Year of birth"),
	      "a calendar's arrows are told apart by a screen reader, and a name of the program's stays");
}
