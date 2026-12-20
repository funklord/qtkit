#include "instance_checks.h"

#include "check.h"
#include "qtkit/qtkit_single_instance.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QTest>
#include <QWidget>

#include <cstddef>
#include <cstring>

#include <sys/socket.h>
#include <sys/un.h>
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

}

void test_instance()
{
	const QByteArray display_was = qgetenv("DISPLAY"), wayland_was = qgetenv("WAYLAND_DISPLAY");
	qunsetenv("WAYLAND_DISPLAY");
	qputenv("DISPLAY", ":7");
	const QString program = QStringLiteral("qtkit-suite-%1").arg(getpid());
	QList<QStringList> heard;
	{
		qtkit_single_instance one(program);
		check(one.claim() == outcome::first && one.claim() == outcome::first, "the first copy is the one");
		qtkit_single_instance second(program);
		check(second.claim({ "a file\nof two lines", QString::fromUtf8("\xc3\xa5") }) == outcome::another &&
		          second.handed_over(),
		      "the second is told so, and hands over its words");
		QTest::qWait(20);
		one.on_asked([&](const QStringList &words) { heard << words; });
		check(heard == QList<QStringList>{ { "a file\nof two lines", QString::fromUtf8("\xc3\xa5") } },
		      "which are kept until there is a window to show them in");
		qputenv("DISPLAY", ":7.1");
		qtkit_single_instance third(program);
		check(third.claim() == outcome::another, "another screen is the same desktop");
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
		peer = strange_peer(name);
		QElapsedTimer clock;
		clock.start();
		QTest::qWait(400);
		close(peer);
		check(heard.size() == 2 && clock.elapsed() < 2000, "what makes no sense is not followed, nor waited for long");

		// It hangs: nobody answers, and its queue fills.
		clock.restart();
		QList<qtkit_single_instance::outcome> found;
		bool last_taken = true;
		for (int launch = 0; launch < 40 && last_taken; ++launch) {
			qtkit_single_instance late(program);
			found << late.claim({ "y" });
			last_taken = late.handed_over();
		}
		check(!last_taken && !found.contains(outcome::first) && !found.contains(outcome::alone) &&
		          clock.elapsed() < 10000,
		      "a copy that hangs does not hold the next launch, which still knows of it");
	}
	qtkit_single_instance after(program);
	check(after.claim() == outcome::first, "and once it has ended, however it did, the name is free");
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
