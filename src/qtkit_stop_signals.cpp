// qtkit_stop_signals.cpp -- see include/qtkit/qtkit_stop_signals.h.

#include "qtkit/qtkit_stop_signals.h"

#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QLoggingCategory>

#ifdef Q_OS_UNIX
#include <QSocketNotifier>

#include <cerrno>
#include <csignal>
#include <cstring>

#include <fcntl.h>
#include <unistd.h>
#endif

namespace {

Q_LOGGING_CATEGORY(stop_log, "qtkit.stop_signals", QtInfoMsg)

#ifdef Q_OS_UNIX

constexpr int k_signals[] = { SIGTERM, SIGINT, SIGHUP };

// The process's, as its signals are: a handler is given the number alone.
int ends[2] = { -1, -1 };
volatile std::sig_atomic_t ours[3] = { 0, 0, 0 };
struct sigaction as_before[3];

// Only what POSIX allows in a handler: write() and sigaction(). Qt, or
// anything that allocates, can wait for a lock that what it interrupted has.
extern "C" void note_signal(int number)
{
	const int error = errno;
	for (int at = 0; at < 3; ++at)
		if (ours[at])
			sigaction(k_signals[at], &as_before[at], nullptr);
	const char said = char(number);
	while (write(ends[1], &said, 1) < 0 && errno == EINTR) {
	}
	errno = error;
}

class quit_heard : public QObject {
public:
	bool heard = false;

protected:
	bool eventFilter(QObject *, QEvent *event) override
	{
		heard = heard || event->type() == QEvent::Quit;
		return false;
	}
};

// Whether anything was there to quit: before exec(), in a dialog or a loop of
// the program's own, QCoreApplication::quit() returns and has done nothing.
bool quits(QCoreApplication *application)
{
	quit_heard filter;
	application->installEventFilter(&filter);
	QCoreApplication::quit();
	return filter.heard || !qobject_cast<QGuiApplication *>(application);
}

#endif

}

#ifdef Q_OS_UNIX

bool qtkit_on_stop_signals(std::function<void(int)> stop, bool hang_up)
{
	QCoreApplication *application = QCoreApplication::instance();
	if (!application || ends[0] >= 0) {
		qCWarning(stop_log, "%s", application ? "stop signals are followed already; this call does nothing"
		                                      : "stop signals are not followed without an application");
		return false;
	}
	if (pipe(ends) != 0) {
		qCWarning(stop_log, "no pipe for stop signals (%s); they end the program with nothing saved",
		          std::strerror(errno));
		ends[0] = ends[1] = -1;
		return false;
	}
	for (const int end : ends) {
		fcntl(end, F_SETFD, FD_CLOEXEC);
		fcntl(end, F_SETFL, O_NONBLOCK);
	}
	QSocketNotifier *waiting = new QSocketNotifier(ends[0], QSocketNotifier::Read, application);
	QObject::connect(waiting, &QSocketNotifier::activated, application, [application, waiting, stop = std::move(stop)] {
		char number = 0;
		if (read(ends[0], &number, 1) != 1)
			return;
		waiting->setEnabled(false);
		qCInfo(stop_log, "told to stop by signal %d", int(number));
		// A copy: what it does may be the end of all this.
		const std::function<void(int)> told = stop;
		if (told) {
			told(number);
		} else if (!quits(application)) {
			qCInfo(stop_log, "the application is not running yet and cannot be quit; signal %d ends it", int(number));
			std::raise(number);
		}
	});
	struct sigaction action;
	action.sa_handler = note_signal;
	sigemptyset(&action.sa_mask);
	// Both in, or the second could come between the first's two steps.
	for (const int number : k_signals)
		sigaddset(&action.sa_mask, number);
	action.sa_flags = SA_RESTART;
	for (int at = 0; at < 3; ++at) {
		struct sigaction now;
		if ((k_signals[at] == SIGHUP && !hang_up) || sigaction(k_signals[at], nullptr, &now) != 0 ||
		    now.sa_handler == SIG_IGN)
			continue;
		as_before[at] = now;
		ours[at] = 1;
		sigaction(k_signals[at], &action, nullptr);
	}
	return true;
}

#else

bool qtkit_on_stop_signals(std::function<void(int)>, bool)
{
	return false;
}

#endif
