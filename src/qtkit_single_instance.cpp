// qtkit_single_instance.cpp -- see include/qtkit/qtkit_single_instance.h.

#include "qtkit/qtkit_single_instance.h"

#include <QDataStream>
#include <QIODevice>
#include <QLoggingCategory>
#include <QSocketNotifier>
#include <QWidget>

#ifdef Q_OS_LINUX
#include <QElapsedTimer>

#include <cerrno>
#include <cstddef>
#include <cstring>

#include <poll.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/un.h>
#include <unistd.h>
#endif

namespace {

Q_LOGGING_CATEGORY(instance_log, "qtkit.single_instance", QtInfoMsg)

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)

// More than a command line is, and a bound on what is read before it is known
// to be ours.
constexpr qsizetype k_most = 4 * 1024 * 1024;
// A copy that has stopped answering is not waited for longer than this.
constexpr int k_patience_ms = 2000;
// The other side writes as it connects; this is for one put aside between.
constexpr int k_read_ms = 250;

// An abstract address, a zero byte and the name: the kernel gives it to one
// program alone, in one step, and takes it back however that program ends. A
// socket in a directory has to be told from one left behind, and two copies
// started together can each find the other's dead.
socklen_t address_of(const QByteArray &name, sockaddr_un *out)
{
	const size_t length = qMin(size_t(name.size()), sizeof(out->sun_path) - 1);
	std::memset(out, 0, sizeof(*out));
	out->sun_family = AF_UNIX;
	std::memcpy(out->sun_path + 1, name.constData(), length);
	return socklen_t(offsetof(sockaddr_un, sun_path) + 1 + length);
}

// Anybody on the machine can take an abstract name or connect to one, so each
// side asks the kernel whose the other is.
bool ours(int socket)
{
	ucred who;
	socklen_t length = sizeof(who);
	return getsockopt(socket, SOL_SOCKET, SO_PEERCRED, &who, &length) == 0 && who.uid == getuid();
}

bool send_all(int socket, const QByteArray &said)
{
	qsizetype sent = 0;
	while (sent < said.size()) {
		const ssize_t now = send(socket, said.constData() + sent, size_t(said.size() - sent), MSG_NOSIGNAL);
		if (now < 0 && errno == EINTR)
			continue;
		if (now <= 0)
			return false;
		sent += now;
	}
	return true;
}

// To the end, which the other side makes by closing; what is cut short by the
// time is not given out as if it were all.
bool read_all(int socket, QByteArray *said)
{
	QElapsedTimer clock;
	clock.start();
	char some[4096];
	while (said->size() <= k_most) {
		const int left = int(k_read_ms - clock.elapsed());
		pollfd ready = { socket, POLLIN, 0 };
		if (left <= 0 || poll(&ready, 1, left) <= 0)
			return false;
		const ssize_t now = read(socket, some, sizeof(some));
		if (now == 0)
			return true;
		if (now < 0)
			return false;
		said->append(some, now);
	}
	return false;
}

#endif

}

qtkit_single_instance::qtkit_single_instance(const QString &program, QObject *parent) : QObject(parent)
{
	// A display's screen, ":0.1", is the same desktop's.
	const QByteArray wayland = qgetenv("WAYLAND_DISPLAY");
	QByteArray display = wayland.isEmpty() ? qgetenv("DISPLAY") : wayland;
	if (const qsizetype dot = display.indexOf('.', display.indexOf(':') + 1); wayland.isEmpty() && dot >= 0)
		display.truncate(dot);
	m_name = "qtkit-" + program.toUtf8();
#ifdef Q_OS_LINUX
	m_name += '-' + QByteArray::number(qulonglong(getuid()));
#endif
	m_name += '-' + display;
}

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)

qtkit_single_instance::~qtkit_single_instance()
{
	delete m_waiting;
	if (m_held >= 0)
		close(m_held);
}

bool qtkit_single_instance::listen_on(const QByteArray &name)
{
	const int held = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
	if (held < 0)
		return false;
	sockaddr_un address;
	const socklen_t length = address_of(name, &address);
	if (bind(held, reinterpret_cast<sockaddr *>(&address), length) != 0 || listen(held, 16) != 0) {
		const int why = errno;
		close(held);
		errno = why;
		return false;
	}
	m_held = held;
	m_waiting = new QSocketNotifier(held, QSocketNotifier::Read, this);
	connect(m_waiting, &QSocketNotifier::activated, this, &qtkit_single_instance::answer);
	return true;
}

qtkit_single_instance::outcome qtkit_single_instance::claim(const QStringList &words, bool ask)
{
	// Again where the one that had the name ended between the two questions.
	for (int attempt = 0; attempt < 3; ++attempt) {
		if (m_held >= 0 || listen_on(m_name))
			return outcome::first;
		if (errno != EADDRINUSE) {
			qCWarning(instance_log, "no name could be claimed for this copy (%s); a second one will not find it",
			          std::strerror(errno));
			return outcome::alone;
		}
		const int other = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
		if (other < 0)
			return outcome::alone;
		// It bounds the connecting as well: one that hangs with its queue
		// full held every later launch for good.
		const timeval patience = { k_patience_ms / 1000, (k_patience_ms % 1000) * 1000 };
		setsockopt(other, SOL_SOCKET, SO_SNDTIMEO, &patience, sizeof(patience));
		sockaddr_un address;
		const socklen_t length = address_of(m_name, &address);
		if (::connect(other, reinterpret_cast<sockaddr *>(&address), length) != 0) {
			const int why = errno;
			close(other);
			if (why == ECONNREFUSED)
				continue;
			qCWarning(instance_log, "the copy that runs already does not answer (%s)", std::strerror(why));
			return outcome::another;
		}
		if (!ours(other)) {
			close(other);
			qCWarning(instance_log, "another user's program has the name \"%s\"; this copy goes on without it",
			          m_name.constData());
			return outcome::alone;
		}
		if (ask) {
			QByteArray said;
			QDataStream stream(&said, QIODevice::WriteOnly);
			stream.setVersion(QDataStream::Qt_6_0);
			stream << words;
			m_handed_over = said.size() <= k_most && send_all(other, said);
			if (!m_handed_over)
				qCWarning(instance_log, "the copy that runs already did not take %lld word(s)",
				          qlonglong(words.size()));
		}
		close(other);
		qCInfo(instance_log, "a copy runs already%s", m_handed_over ? ", and was asked" : "");
		return outcome::another;
	}
	return outcome::alone;
}

void qtkit_single_instance::answer()
{
	const int peer = accept4(m_held, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
	if (peer < 0)
		return;
	QByteArray said;
	const bool whole = ours(peer) && read_all(peer, &said);
	close(peer);
	// One that only looked says nothing.
	if (whole && said.isEmpty())
		return;
	QStringList words;
	QDataStream stream(said);
	stream.setVersion(QDataStream::Qt_6_0);
	stream >> words;
	if (!whole || stream.status() != QDataStream::Ok || !stream.atEnd()) {
		qCWarning(instance_log, "what connected to this copy made no sense in %lld byte(s) and is not followed",
		          qlonglong(said.size()));
		return;
	}
	qCInfo(instance_log, "a later copy asked for the window, with %lld word(s)", qlonglong(words.size()));
	if (m_asked)
		m_asked(words);
	else
		m_early.append(words);
}

#else

qtkit_single_instance::~qtkit_single_instance() = default;

bool qtkit_single_instance::listen_on(const QByteArray &)
{
	return false;
}

qtkit_single_instance::outcome qtkit_single_instance::claim(const QStringList &, bool)
{
	// Android keeps to one by itself. Elsewhere nobody has needed it yet.
	return outcome::alone;
}

void qtkit_single_instance::answer()
{
}

#endif

void qtkit_single_instance::on_asked(std::function<void(const QStringList &)> asked)
{
	m_asked = std::move(asked);
	if (!m_asked)
		return;
	for (const QStringList &words : std::exchange(m_early, {}))
		m_asked(words);
}

void qtkit_bring_forward(QWidget *window)
{
	window->show();
	window->setWindowState((window->windowState() & ~Qt::WindowMinimized) | Qt::WindowActive);
	window->raise();
	window->activateWindow();
}
