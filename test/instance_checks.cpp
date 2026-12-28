#include "instance_checks.h"

#include "check.h"
#include "qtkit/qtkit_login_start.h"
#include "qtkit/qtkit_picked.h"
#include "qtkit/qtkit_single_instance.h"
#include "qtkit/qtkit_upgrade.h"

#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QWidget>

#include <atomic>
#include <csignal>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <thread>

#include <sys/socket.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

namespace {

using outcome = qtkit_single_instance::outcome;

// A connection of somebody's who knows the name and not what is said there.
int strange_peer(const QByteArray &name)
{
	sockaddr_un address;
	std::memset(&address, 0, sizeof(address));
	address.sun_family = AF_UNIX;
	std::memcpy(address.sun_path + 1, name.constData(), size_t(name.size()));
	const int peer = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	const socklen_t length = socklen_t(offsetof(sockaddr_un, sun_path) + 1 + size_t(name.size()));
	check(connect(peer, reinterpret_cast<sockaddr *>(&address), length) == 0, "its name is as it is made here");
	return peer;
}

void test_login_start()
{
	const QByteArray config_was = qgetenv("XDG_CONFIG_HOME");
	QTemporaryDir config;
	qputenv("XDG_CONFIG_HOME", config.path().toLocal8Bit());
	const QString id = QStringLiteral("se.vibes.qtkit-suite");
	const QString path = config.path() + QStringLiteral("/autostart/se.vibes.qtkit-suite.desktop");
	const qtkit_login_entry entry = { id, QStringLiteral("A suite"), QStringLiteral("a \\ in\ntwo lines"), QString(),
		                          { QStringLiteral("--login"), QStringLiteral("50% of $HOME") } };
	const auto text = [&] {
		QFile file(path);
		return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString();
	};
	const auto written = [&](const char *more) {
		QFile file(path);
		check(file.open(QIODevice::Append) && file.write(more) > 0, "somebody's dialog writes to the entry");
	};
	check(!qtkit_starts_with_login(id) && !qtkit_login_start_answered(id), "no entry is no start at the login");
	check(qtkit_start_with_login(entry, true) && qtkit_starts_with_login(id) && qtkit_login_start_path(id) == path,
	      "asked for, there is one, where the desktop looks");
	check(text().contains(QLatin1String(" --login \"50%% of \\\\$HOME\"\n")) &&
	          text().contains(QLatin1String("Comment=a \\\\ in\\ntwo lines\n")),
	      "with its arguments and words as an entry has them");
	if (const QString validator = QStandardPaths::findExecutable(QStringLiteral("desktop-file-validate"));
	    !validator.isEmpty())
		check(QProcess::execute(validator, { path }) == 0, "which freedesktop's own checker takes");
	written("[Desktop Action x]\nHidden=true\n");
	check(qtkit_starts_with_login(id), "a line of another part of it says nothing");
	for (const char *off : { "[Desktop Entry]\nHidden=true\n", "[Desktop Entry]\nX-GNOME-Autostart-enabled=false\n" }) {
		check(qtkit_start_with_login(entry, true) && qtkit_starts_with_login(id), "asked for again, it is on again");
		written(off);
		check(!qtkit_starts_with_login(id) && qtkit_login_start_answered(id), "turned off in the desktop, it is off");
	}
	const QString theirs = text();
	check(qtkit_start_with_login(entry, false) && text() == theirs, "and its own words for that are left");
	check(qtkit_start_with_login(entry, true) && qtkit_start_with_login(entry, false) && !qtkit_starts_with_login(id) &&
	          qtkit_login_start_answered(id) && text().contains(QLatin1String("\nHidden=true\n")),
	      "turned off here, it is off, and that is an answer");
	QDir(config.path() + QStringLiteral("/autostart")).removeRecursively();
	QFile in_the_way(config.path() + QStringLiteral("/autostart"));
	check(in_the_way.open(QIODevice::WriteOnly), "a file where the folder should be");
	QString why;
	check(!qtkit_start_with_login(entry, true, &why) && why.contains(path), "what cannot be written is said");

	check(qtkit_exec_argument(QStringLiteral("/usr/bin/a-program")) == QLatin1String("/usr/bin/a-program"),
	      "a plain path stays plain");
	check(qtkit_exec_argument(QString()) == QLatin1String("\"\""), "and none is still an argument");
	// diskcfgd's, each a spelling freedesktop's checker took: a backslash
	// is halved by the string rule and again by the quoting one, a control
	// character cannot stand raw, and a per cent is no field code.
	const std::pair<const char *, const char *> spellings[] = {
		{ "/a b/x", "\"/a b/x\"" },
		{ "/$H/\"q\"", "\"/\\\\$H/\\\\\"q\\\\\"\"" },
		{ "/a\\b", "\"/a\\\\\\\\b\"" },
		{ "/a\tb", "\"/a\\tb\"" },
		{ "/a\nb", "\"/a\\nb\"" },
		{ "/a\rb", "\"/a\\rb\"" },
		{ "/a%f", "/a%%f" },
		{ "/a b%c", "\"/a b%%c\"" },
	};
	for (const auto &[path, wanted] : spellings)
		check(qtkit_exec_argument(QLatin1String(path)) == QLatin1String(wanted), wanted);
	if (const QString validator = QStandardPaths::findExecutable(QStringLiteral("desktop-file-validate"));
	    !validator.isEmpty()) {
		const QTemporaryDir entries;
		const auto put = [&](const QString &name, const QByteArray &exec) {
			QFile file(entries.filePath(name + QStringLiteral(".desktop")));
			if (file.open(QIODevice::WriteOnly))
				file.write("[Desktop Entry]\nType=Application\nName=T\nExec=" + exec + "\nTerminal=false\n");
			return file.fileName();
		};
		QStringList files;
		for (char code = 1; code < 127; ++code)
			if (code >= 32 || code == '\t' || code == '\n' || code == '\r')
				files << put(QString::number(code), qtkit_exec_argument(QStringLiteral("/a%1b").arg(QLatin1Char(code))).toUtf8());
		check(files.size() == 98 && QProcess::execute(validator, files) == 0, "every character written down is taken");
		check(QProcess::execute(validator, { put(QStringLiteral("bad"), "\"/a\\\\\"") }) != 0,
		      "and a backslash short of two is refused");
	}
	{
		QFile plain(config.path() + QStringLiteral("/notes (1).txt")), none(QStringLiteral("content://nobody/document/1"));
		check(qtkit_open_picked(plain, QIODevice::WriteOnly) && plain.write("x") == 1, "a picked path is opened as any other");
		check(!qtkit_open_picked(none, QIODevice::ReadOnly) && !none.errorString().isEmpty(), "and what is not there is not");
		check(qtkit_picked_name(plain.fileName()) == QLatin1String("notes (1).txt") &&
		          qtkit_picked_name(QStringLiteral("content://com.android.externalstorage.documents/document/"
		                                           "primary%3ADownload%2Fblue%20%281%29.txt")) ==
		              QLatin1String("blue (1).txt"),
		      "it is called by its name and not by its address");
	}
	if (config_was.isEmpty())
		qunsetenv("XDG_CONFIG_HOME");
	else
		qputenv("XDG_CONFIG_HOME", config_was);
}

}

// claim() of a copy that finds another, beside this program's loop, which is
// the other's: it waits to hear that its words were read.
outcome ask_apart(qtkit_single_instance &later, const QStringList &words, bool ask = true)
{
	outcome found = outcome::first;
	std::atomic<bool> done{ false };
	std::thread apart([&] {
		found = later.claim(words, ask);
		done = true;
	});
	(void)QTest::qWaitFor([&] { return done.load(); }, 20000);
	apart.join();
	return found;
}

// The first copy of `program`, a process that does `then` once it is that.
pid_t first_apart(const QString &program, const std::function<void()> &then)
{
	int told[2];
	if (pipe(told) != 0)
		return -1;
	const pid_t child = fork();
	if (child == 0) {
		alarm(30);
		qtkit_single_instance *one = new qtkit_single_instance(program);
		const char said = one->claim() == outcome::first ? 'y' : 'n';
		(void)!write(told[1], &said, 1);
		then();
		_exit(0);
	}
	char said = 'n';
	(void)!read(told[0], &said, 1);
	close(told[0]);
	close(told[1]);
	check(child > 0 && said == 'y', "a copy apart is the first");
	return child;
}

void test_instance_apart()
{
	const QString hangs = QStringLiteral("qtkit-suite-hangs-%1").arg(getpid());
	const pid_t hung = first_apart(hangs, [] { pause(); });
	kill(hung, SIGSTOP);
	QElapsedTimer clock;
	clock.start();
	qtkit_single_instance later(hangs);
	check(later.claim({ "a" }) == outcome::another && !later.handed_over() && clock.elapsed() < 10000,
	      "words that a hung copy never read are not said to be handed over");
	kill(hung, SIGKILL);
	waitpid(hung, nullptr, 0);

	const QString ends = QStringLiteral("qtkit-suite-ends-%1").arg(getpid());
	const pid_t ending = first_apart(ends, [] { usleep(700000); });
	qtkit_single_instance after(ends);
	check(after.claim({ "a" }) == outcome::first, "and the name of one that was ending is claimed");
	waitpid(ending, nullptr, 0);

	// Another copy between taking the name and listening for it.
	const QString starts = QStringLiteral("qtkit-suite-starts-%1").arg(getpid());
	const QByteArray name = "qtkit-" + starts.toUtf8() + '-' + QByteArray::number(qulonglong(getuid())) + "-:7";
	sockaddr_un address = {};
	address.sun_family = AF_UNIX;
	std::memcpy(address.sun_path + 1, name.constData(), size_t(name.size()));
	const int starting = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
	check(bind(starting, reinterpret_cast<sockaddr *>(&address),
	           socklen_t(offsetof(sockaddr_un, sun_path) + 1 + size_t(name.size()))) == 0, "a name is taken");
	std::thread listens([&] {
		usleep(30000);
		listen(starting, 16);
	});
	qtkit_single_instance beside(starts);
	check(beside.claim({}, false) == outcome::another, "two started together are not both alone");
	listens.join();
	close(starting);

	const QString same = QString(120, QLatin1Char('x'));
	qtkit_single_instance one(same + QLatin1Char('1')), two(same + QLatin1Char('2'));
	check(one.claim() == outcome::first && two.claim() == outcome::first, "two long names alike at the start are two");
}

void test_instance()
{
	test_login_start();
	const QByteArray display_was = qgetenv("DISPLAY"), wayland_was = qgetenv("WAYLAND_DISPLAY");
	qunsetenv("WAYLAND_DISPLAY");
	qputenv("DISPLAY", ":7");
	const QString program = QStringLiteral("qtkit-suite-%1").arg(getpid());
	QList<QStringList> heard;
	{
		qtkit_single_instance one(program);
		check(one.claim() == outcome::first && one.claim() == outcome::first, "the first copy is the one");
		qtkit_single_instance second(program);
		check(ask_apart(second, { "a file\nof two lines", QString::fromUtf8("\xc3\xa5") }) == outcome::another &&
		          second.handed_over(),
		      "the second is told so, and hands over its words");
		QTest::qWait(20);
		one.on_asked([&](const QStringList &words) { heard << words; });
		check(heard == QList<QStringList>{ { "a file\nof two lines", QString::fromUtf8("\xc3\xa5") } },
		      "which are kept until there is a window to show them in");
		qputenv("DISPLAY", ":7.1");
		qtkit_single_instance third(program);
		check(ask_apart(third, {}) == outcome::another, "another screen is the same desktop");
		QTest::qWait(20);
		check(heard.size() == 2 && heard.last().isEmpty(), "no words ask for the window alone");
		qputenv("DISPLAY", ":8");
		qtkit_single_instance elsewhere(program);
		check(elsewhere.claim() == outcome::first, "another display has a copy of its own");
		qputenv("DISPLAY", ":7");
		qtkit_single_instance looking(program);
		check(looking.claim({ "x" }, false) == outcome::another && !looking.handed_over(), "one may only look");
		const QByteArray name = "qtkit-" + program.toUtf8() + '-' + QByteArray::number(qulonglong(getuid())) + "-:7";
		int peer = strange_peer(name);
		check(write(peer, "show\n", 5) == 5, "a line is written to it");
		close(peer);
		// No words, as it is said there, and then something more.
		peer = strange_peer(name);
		check(write(peer, "\0\0\0\0x", 5) == 5, "and half of something");
		close(peer);
		peer = strange_peer(name);
		QElapsedTimer clock;
		clock.start();
		QTest::qWait(400);
		close(peer);
		check(heard.size() == 2 && clock.elapsed() < 2000, "what makes no sense is not followed, nor waited for long");

		// It hangs: nobody answers, and its queue is full.
		QList<int> queued;
		for (int waiting = 0; waiting < 17; ++waiting)
			queued << strange_peer(name);
		clock.restart();
		QList<qtkit_single_instance::outcome> found;
		bool last_taken = true;
		for (int launch = 0; launch < 3 && last_taken; ++launch) {
			qtkit_single_instance late(program);
			found << late.claim({ "y" });
			last_taken = late.handed_over();
		}
		check(!last_taken && !found.contains(outcome::first) && !found.contains(outcome::alone) &&
		          clock.elapsed() < 10000,
		      "a copy that hangs does not hold the next launch, which still knows of it");
		for (const int each : std::as_const(queued))
			close(each);
	}
	qtkit_single_instance after(program);
	check(after.claim() == outcome::first, "and once it has ended, however it did, the name is free");
	test_instance_apart();
	qputenv("DISPLAY", display_was);
	if (!wayland_was.isEmpty())
		qputenv("WAYLAND_DISPLAY", wayland_was);

	QWidget window;
	window.showMaximized();
	window.setWindowState(window.windowState() | Qt::WindowMinimized);
	qtkit_bring_forward(&window);
	check(window.isVisible() && window.isMaximized() && !window.isMinimized(),
	      "a window brought forward is as large as it was");
}

// Says so as it starts, and is at a window for the first half second.
int upgraded(QApplication &application)
{
	std::printf("started %d %s\n", qtkit_went_on(), application.arguments().last().toLocal8Bit().constData());
	std::fflush(stdout);
	if (qtkit_went_on())
		return 0;
	application.setQuitOnLastWindowClosed(false);
	QWidget window;
	window.show();
	QTimer::singleShot(500, &window, &QWidget::hide);
	bool late = false;
	QTimer::singleShot(30000, &application, [&] {
		late = true;
		application.quit();
	});
	qtkit_go_on_as_upgraded(application, [&] {
		// Asked only with nobody at a window.
		if (window.isVisible())
			std::printf("asked at a window\n");
		return !QFile::exists(QCoreApplication::applicationDirPath() + QStringLiteral("/busy"));
	});
	const int code = application.exec();
	if (late)
		std::_Exit(3);
	std::printf("ended\n");
	return code;
}

void test_upgrade()
{
	QTemporaryDir folder;
	const QString program = folder.filePath(QStringLiteral("a program")), next = folder.filePath(QStringLiteral("next")),
	              busy = folder.filePath(QStringLiteral("busy"));
	check(QFile::copy(QCoreApplication::applicationFilePath(), program), "a program to upgrade");
	const auto put = [&](const QString &what) {
		// As dpkg does.
		check(rename(QFile::encodeName(what).constData(), QFile::encodeName(program).constData()) == 0, "another in its place");
	};
	const auto made = [](const QString &path, const QByteArray &text) {
		QFile file(path);
		return file.open(QIODevice::WriteOnly) && file.write(text) == text.size() &&
		       file.setPermissions(QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
	};
	QProcess run;
	QProcessEnvironment around = QProcessEnvironment::systemEnvironment();
	around.insert(QStringLiteral("QTKIT_UPGRADE_MS"), QStringLiteral("50"));
	run.setProcessEnvironment(around);
	run.start(program, { QStringLiteral("--upgraded"), QStringLiteral("a word") });
	QByteArray said, logged;
	const auto until = [&](const QByteArray &words, int ms) {
		return QTest::qWaitFor([&] {
			said += run.readAllStandardOutput();
			logged += run.readAllStandardError();
			return said.contains(words) || logged.contains(words);
		}, ms);
	};
	check(until("started 0 a word\n", 15000), "it starts as itself");
	check(made(next, "#!/bin/sh\nexit 1\n"), "one that does not start");
	put(next);
	check(until("does not start", 15000) && run.state() == QProcess::Running, "and stays that where the new one does not start");
	check(made(busy, "x") && QFile::copy(QCoreApplication::applicationFilePath(), next), "one that does");
	put(next);
	check(!until("started 1", 700) && run.state() == QProcess::Running, "nor while the program is at something");
	const qint64 number = run.processId();
	QFile::remove(busy);
	check(until("started 1 a word\n", 15000) && said.contains("ended\nstarted 1") && run.processId() == number,
	      "then it ends as ever and goes on as the new one, with the words it had");
	check(run.waitForFinished(15000) && run.exitCode() == 0 && !said.contains("asked at a window"),
	      "having waited for its window to be closed");
	run.kill();
	run.waitForFinished(5000);
}
