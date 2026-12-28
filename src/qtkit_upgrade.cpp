// qtkit_upgrade.cpp -- see include/qtkit/qtkit_upgrade.h.

#include "qtkit/qtkit_upgrade.h"
#include "qtkit_once.h"

#include <QApplication>

#if defined(Q_OS_LINUX) && !defined(Q_OS_ANDROID)

#include <QFile>
#include <QLoggingCategory>
#include <QPointer>
#include <QProcess>
#include <QTimer>
#include <QWidget>

#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utility>
#include <vector>

namespace {

Q_LOGGING_CATEGORY(upgrade_log, "qtkit.upgrade", QtInfoMsg)

constexpr char went_on[] = "QTKIT_WENT_ON";
constexpr int look_ms = 60000;
constexpr int answer_ms = 10000;

// Empty where nothing is to be gone on as.
QByteArray goes_on;

void go_on()
{
	if (goes_on.isEmpty())
		return;
	// As they were: the toolkit takes its own out of main()'s.
	QByteArray words;
	if (const int file = open("/proc/self/cmdline", O_RDONLY | O_CLOEXEC); file >= 0) {
		char part[4096];
		for (ssize_t got; (got = read(file, part, sizeof(part))) > 0;)
			words.append(part, qsizetype(got));
		close(file);
	}
	std::vector<char *> each;
	for (qsizetype at = 0; at < words.size(); at = words.indexOf('\0', at) + 1) {
		each.push_back(words.data() + at);
		if (words.indexOf('\0', at) < 0)
			break;
	}
	if (each.empty())
		each.push_back(goes_on.data());
	each.push_back(nullptr);
	// By this process, which it is still to be: what is started from it later
	// has the word too, and another number.
	setenv(went_on, QByteArray::number(qint64(getpid())).constData(), 1);
	// What a library left open would be open for good.
	for (int file = int(sysconf(_SC_OPEN_MAX) > 4096 ? 4096 : sysconf(_SC_OPEN_MAX)) - 1; file > 2; --file)
		if (const int flags = fcntl(file, F_GETFD); flags >= 0)
			fcntl(file, F_SETFD, flags | FD_CLOEXEC);
	std::fflush(nullptr);
	execv(goes_on.constData(), each.data());
	// Qt's log is gone with the application.
	std::fprintf(stderr, "qtkit.upgrade: could not go on as %s: %s\n", goes_on.constData(), std::strerror(errno));
}

// The path of what this runs, where another file is in its place.
QByteArray in_its_place()
{
	char path[4096];
	const ssize_t size = readlink("/proc/self/exe", path, sizeof(path));
	QByteArray name(path, size < 0 ? 0 : qsizetype(size));
	constexpr char gone[] = " (deleted)";
	if (!name.endsWith(gone))
		return QByteArray();
	name.chop(qsizetype(sizeof(gone)) - 1);
	return access(name.constData(), X_OK) == 0 ? name : QByteArray();
}

// Which file it is and how much of it is there.
QByteArray known_by(const QByteArray &path)
{
	struct stat is;
	if (stat(path.constData(), &is) != 0)
		return QByteArray();
	return QByteArray::number(quint64(is.st_ino)) + ' ' + QByteArray::number(qint64(is.st_size)) + ' ' +
	       QByteArray::number(qint64(is.st_mtim.tv_sec)) + '.' + QByteArray::number(qint64(is.st_mtim.tv_nsec));
}

bool somebody_is_at_it()
{
	// The icon in a panel is a window that is always shown.
	for (const QWidget *each : QApplication::topLevelWidgets())
		if (each->isVisible() && !each->inherits("QSystemTrayIconSys"))
			return true;
	return false;
}

class upgrade_watch : public QObject {
public:
	upgrade_watch(QApplication *application, std::function<bool()> may) : QObject(application), m_may(std::move(may))
	{
		connect(&m_look, &QTimer::timeout, this, [this] { look(); });
		const int every = qEnvironmentVariableIntValue("QTKIT_UPGRADE_MS"); // a test's
		m_look.start(every > 0 ? every : look_ms);
	}

private:
	void look()
	{
		const QByteArray path = in_its_place();
		const QByteArray is = path.isEmpty() ? QByteArray() : known_by(path);
		// Two looks, as what it needs may still be being put there.
		if (is.isEmpty() || is != std::exchange(m_seen, is) || is == m_bad || m_asked || !at_rest())
			return;
		ask(path, is);
	}

	bool at_rest()
	{
		const bool rests = !somebody_is_at_it() && (!m_may || m_may());
		if (!rests && !std::exchange(m_waits, true))
			qCInfo(upgrade_log, "another file is in this program's place; it goes on as that once nobody is at it");
		return rests;
	}

	void ask(const QByteArray &path, const QByteArray &is)
	{
		m_asked = new QProcess(this);
		m_asked->setStandardInputFile(QProcess::nullDevice());
		m_asked->setStandardOutputFile(QProcess::nullDevice());
		const QPointer<QProcess> asked = m_asked;
		const auto answered = [this, asked, path, is](bool well) {
			if (!asked || m_asked != asked)
				return;
			m_asked = nullptr;
			asked->disconnect(this);
			asked->kill();
			asked->deleteLater();
			if (!well) {
				qCWarning(upgrade_log, "%s was put in this program's place and does not start; this goes on as it was",
				          path.constData());
				// A library it needs may come yet, which changes no file here.
				m_seen.clear();
				if (std::exchange(m_refused, is) != is)
					m_refusals = 0;
				if (++m_refusals >= 5)
					m_bad = is;
				return;
			}
			if (!at_rest() || known_by(path) != is)
				return;
			qCInfo(upgrade_log, "%s was put in this program's place, and nobody is at a window: going on as it",
			       path.constData());
			goes_on = path;
			QCoreApplication::quit();
			// One that is here still had something against it, and is not to come
			// back when somebody ends it later.
			QTimer::singleShot(5000, this, [] { goes_on.clear(); });
		};
		connect(m_asked, &QProcess::finished, this, [answered](int code, QProcess::ExitStatus how) {
			answered(how == QProcess::NormalExit && code == 0);
		});
		connect(m_asked, &QProcess::errorOccurred, this, [answered](QProcess::ProcessError) { answered(false); });
		QTimer::singleShot(answer_ms, m_asked, [answered] { answered(false); });
		m_asked->start(QFile::decodeName(path), { QStringLiteral("--version") });
	}

	std::function<bool()> m_may;
	QTimer m_look;
	QByteArray m_seen, m_refused, m_bad;
	QPointer<QProcess> m_asked;
	int m_refusals = 0;
	bool m_waits = false;
};

}

void qtkit_go_on_as_upgraded(QApplication &application, std::function<bool()> may)
{
	if (!qtkit_once(application, "qtkit_go_on_as_upgraded"))
		return;
	new upgrade_watch(&application, std::move(may));
	// After main() has put all away: the program's name is free by then, and
	// what it keeps is written.
	std::atexit(go_on);
}

bool qtkit_went_on()
{
	return qgetenv(went_on).toLongLong() == qint64(getpid());
}

#else

void qtkit_go_on_as_upgraded(QApplication &, std::function<bool()>) {}

bool qtkit_went_on()
{
	return false;
}

#endif
