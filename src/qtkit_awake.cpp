// qtkit_awake.cpp -- see include/qtkit/qtkit_awake.h.

#include "qtkit/qtkit_awake.h"

#include <QCoreApplication>
#include <QGuiApplication>
#include <QLibrary>
#include <QLoggingCategory>
#include <QPointer>

#ifdef QTKIT_HAVE_DBUS
#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusServiceWatcher>
#include <QDBusUnixFileDescriptor>

#include "qtkit_portal_listener.h"
#endif

#ifdef Q_OS_ANDROID
#include <QJniObject>
#endif

namespace {

Q_LOGGING_CATEGORY(awake_log, "qtkit.awake", QtInfoMsg)

// The X server's idle time back to nothing, as a key pressed puts it. Its own
// blanking counts from that, and so do lockers that serve nothing on the bus,
// TDE's among them. libxcb is found when first needed, on Qt's own
// connection, and nothing is linked against it. False with no X server.
bool reset_idle_time()
{
#if QT_CONFIG(xcb)
	auto *x11 = qGuiApp ? qGuiApp->nativeInterface<QNativeInterface::QX11Application>() : nullptr;
	if (!x11 || !x11->connection())
		return false;
	struct cookie {
		unsigned int sequence; // xcb_void_cookie_t
	};
	using force_call = cookie (*)(xcb_connection_t *, uint8_t);
	using flush_call = int (*)(xcb_connection_t *);
	static const force_call force =
	    reinterpret_cast<force_call>(QLibrary::resolve(QStringLiteral("xcb"), 1, "xcb_force_screen_saver"));
	static const flush_call flush =
	    reinterpret_cast<flush_call>(QLibrary::resolve(QStringLiteral("xcb"), 1, "xcb_flush"));
	if (!force || !flush)
		return false;
	force(x11->connection(), 0); // XCB_SCREEN_SAVER_RESET
	flush(x11->connection());
	return true;
#else
	return false;
#endif
}

#ifdef Q_OS_ANDROID
// The window's own flag, which needs no permission and goes when the window
// does. One for the program, so counted.
void android_screen(bool on)
{
	static int holders = 0;
	holders += on ? 1 : -1;
	if (holders != (on ? 1 : 0))
		return;
	QNativeInterface::QAndroidApplication::runOnAndroidMainThread([on] {
		const QJniObject activity = QNativeInterface::QAndroidApplication::context();
		const QJniObject window = activity.callObjectMethod("getWindow", "()Landroid/view/Window;");
		constexpr jint keep_screen_on = 0x80;
		if (window.isValid())
			window.callMethod<void>(on ? "addFlags" : "clearFlags", "(I)V", keep_screen_on);
	});
}
#endif

}

qtkit_awake::qtkit_awake(what kept, QObject *parent) : QObject(parent), m_kept(kept)
{
	// Half of the shortest wait a desktop offers, a minute.
	m_beat.setInterval(30000);
	connect(&m_beat, &QTimer::timeout, this, [] { reset_idle_time(); });
}

qtkit_awake::~qtkit_awake()
{
	set(false);
}

void qtkit_awake::set(bool on, const QString &reason)
{
	if (on == m_on)
		return;
	m_on = on;
	++m_asking;
	m_asked.clear();
	qDeleteAll(std::exchange(m_watches, {}));
	if (!on) {
		qCInfo(awake_log, "the %s may %s again", m_kept == what::screen ? "screen" : "computer",
		       m_kept == what::screen ? "blank" : "sleep");
		m_beat.stop();
#ifdef Q_OS_ANDROID
		if (m_kept == what::screen)
			android_screen(false);
#endif
		for (const auto &[who, release] : std::exchange(m_held, {}))
			release();
		return;
	}
	qCInfo(awake_log, "keeping the %s awake, for: %s", m_kept == what::screen ? "screen" : "computer",
	       qPrintable(reason));
	if (m_kept == what::computer) {
		ask_for_computer(reason);
		return;
	}
#ifdef Q_OS_ANDROID
	android_screen(true);
#else
	if (reset_idle_time())
		m_beat.start();
#endif
	ask_for_screen(reason);
}

void qtkit_awake::ask_buses(const QString &session, const QString &system)
{
	m_session = session;
	m_system = system;
}

#ifdef QTKIT_HAVE_DBUS

static QString program()
{
	const QString shown = QGuiApplication::applicationDisplayName();
	return shown.isEmpty() ? QCoreApplication::applicationName() : shown;
}

// `granted` is given the answer once it is there and still wanted, and
// `release` takes back one that came too late. Only a bus that is named is
// asked: with none, Qt starts a session bus that nothing ends.
void qtkit_awake::ask(bool system, const QDBusMessage &call, std::function<void(const QDBusMessage &)> granted,
                      std::function<void(const QDBusMessage &)> release, std::function<void()> refused)
{
	const QString &given = system ? m_system : m_session;
	if (given.isEmpty() && !m_session.isEmpty())
		return;
	if (given.isEmpty() && !system && !qtkit_session_bus_present()) {
		qCDebug(awake_log, "no session bus to ask %s on", qPrintable(call.service()));
		return;
	}
	QDBusConnection bus = !given.isEmpty() ? QDBusConnection(given)
	                      : system         ? QDBusConnection::systemBus()
	                                      : QDBusConnection::sessionBus();
	if (!bus.isConnected())
		return;
	m_asked.insert(call.service());
	QDBusPendingCallWatcher *answer = new QDBusPendingCallWatcher(bus.asyncCall(call));
	connect(answer, &QDBusPendingCallWatcher::finished, answer,
	        [answer, self = QPointer<qtkit_awake>(this), asking = m_asking, service = call.service(),
	         granted = std::move(granted), release = std::move(release), refused = std::move(refused)] {
		answer->deleteLater();
		const QDBusMessage reply = answer->reply();
		const bool wanted = self && self->m_asking == asking;
		if (wanted)
			self->m_asked.remove(service);
		if (answer->isError() || reply.arguments().isEmpty()) {
			qCDebug(awake_log, "%s does not keep anything awake: %s", qPrintable(service),
			        qPrintable(answer->error().message()));
			if (wanted && refused)
				refused();
		} else if (wanted) {
			granted(reply);
		} else if (release) {
			release(reply);
		}
	});
}

// What is kept by a number given back: the screen saver's and the old power
// manager's, alike but for their names.
static void give_back(const QDBusConnection &bus, QDBusMessage inhibit, const QDBusMessage &reply)
{
	QDBusMessage call = QDBusMessage::createMethodCall(inhibit.service(), inhibit.path(), inhibit.interface(),
	                                                   QStringLiteral("UnInhibit"));
	call << reply.arguments().constFirst().toUInt();
	bus.asyncCall(call);
}

static QDBusConnection session_of(const QString &given)
{
	return given.isEmpty() ? QDBusConnection::sessionBus() : QDBusConnection(given);
}

// Two answers of one service: it was asked again while it was starting.
void qtkit_awake::hold(const QString &service, std::function<void()> release)
{
	for (const auto &one : std::as_const(m_held)) {
		if (one.first == service) {
			release();
			return;
		}
	}
	m_held.append({ service, std::move(release) });
}

// What a server was asked goes with it, and its number is the next one's to
// give somebody else: a film went on with the screen blanking, and its end let
// go of another program's. One that comes when this is on already, as at a
// login, is asked as well.
void qtkit_awake::follow(const QString &service, std::function<void()> again)
{
	if (m_session.isEmpty() && !qtkit_session_bus_present())
		return;
	QDBusServiceWatcher *watch = new QDBusServiceWatcher(service, session_of(m_session),
	                                                     QDBusServiceWatcher::WatchForOwnerChange, this);
	m_watches << watch;
	connect(watch, &QDBusServiceWatcher::serviceOwnerChanged, this,
	        [this, again = std::move(again)](const QString &name, const QString &before, const QString &now) {
		if (!before.isEmpty())
			m_held.removeIf([&](const auto &one) { return one.first == name; });
		// One that was started to answer is about to.
		if (now.isEmpty() || (before.isEmpty() && m_asked.contains(name)))
			return;
		qCInfo(awake_log, "%s is another now, and is asked again", qPrintable(name));
		again();
	});
}

void qtkit_awake::ask_for_screen(const QString &reason)
{
	QDBusMessage call = QDBusMessage::createMethodCall(
	    QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("/org/freedesktop/ScreenSaver"),
	    QStringLiteral("org.freedesktop.ScreenSaver"), QStringLiteral("Inhibit"));
	call << program() << reason;
	const auto release = [call, given = m_session](const QDBusMessage &reply) {
		give_back(session_of(given), call, reply);
	};
	const std::function<void()> asking = [=] {
		ask(false, call,
		    [=](const QDBusMessage &reply) { hold(call.service(), [release, reply] { release(reply); }); },
		    release, [=] {
			    // With an X server to tell it is kept already.
			    if (!m_beat.isActive())
				    ask_portal(reason);
		    });
	};
	follow(call.service(), asking);
	follow(QStringLiteral("org.freedesktop.portal.Desktop"), [=] {
		if (m_held.isEmpty() && !m_beat.isActive())
			ask_portal(reason);
	});
	asking();
}

// Where there is no X server and nothing that serves the screen saver: a
// program in a sandbox, a desktop of few parts.
void qtkit_awake::ask_portal(const QString &reason)
{
	const QString service = QStringLiteral("org.freedesktop.portal.Desktop");
	QDBusMessage call = QDBusMessage::createMethodCall(service, QStringLiteral("/org/freedesktop/portal/desktop"),
	                                                   QStringLiteral("org.freedesktop.portal.Inhibit"),
	                                                   QStringLiteral("Inhibit"));
	// Asked again by the screen saver's coming and going, and one is enough.
	for (const auto &one : std::as_const(m_held))
		if (one.first == service)
			return;
	constexpr uint idle = 8;
	call << QString() << idle << QVariantMap{ { QStringLiteral("reason"), reason } };
	const auto release = [service, given = m_session](const QDBusMessage &reply) {
		const QString path = reply.arguments().constFirst().value<QDBusObjectPath>().path();
		session_of(given).asyncCall(QDBusMessage::createMethodCall(
		    service, path, QStringLiteral("org.freedesktop.portal.Request"), QStringLiteral("Close")));
	};
	ask(false, call,
	    [=](const QDBusMessage &reply) { hold(service, [release, reply] { release(reply); }); }, release);
}

// Two ways, as desktops listen in two places: systemd's, held for as long as
// the file it hands over is open, and the older one of a power manager that
// is not systemd's.
void qtkit_awake::ask_for_computer(const QString &reason)
{
	QDBusMessage lock = QDBusMessage::createMethodCall(
	    QStringLiteral("org.freedesktop.login1"), QStringLiteral("/org/freedesktop/login1"),
	    QStringLiteral("org.freedesktop.login1.Manager"), QStringLiteral("Inhibit"));
	lock << QStringLiteral("sleep:idle") << program() << reason << QStringLiteral("block");
	// Closed with the last copy of it, which is the answer that came too late
	// or the one kept here.
	ask(true, lock, [this](const QDBusMessage &reply) {
		hold(QStringLiteral("org.freedesktop.login1"),
		     [file = reply.arguments().constFirst().value<QDBusUnixFileDescriptor>()] { (void)file; });
	}, {});
	QDBusMessage call = QDBusMessage::createMethodCall(
	    QStringLiteral("org.freedesktop.PowerManagement"), QStringLiteral("/org/freedesktop/PowerManagement/Inhibit"),
	    QStringLiteral("org.freedesktop.PowerManagement.Inhibit"), QStringLiteral("Inhibit"));
	call << program() << reason;
	const auto release = [call, given = m_session](const QDBusMessage &reply) {
		give_back(session_of(given), call, reply);
	};
	const std::function<void()> asking = [=] {
		ask(false, call,
		    [=](const QDBusMessage &reply) { hold(call.service(), [release, reply] { release(reply); }); },
		    release);
	};
	follow(call.service(), asking);
	asking();
}

#else

void qtkit_awake::ask_for_screen(const QString &) {}
void qtkit_awake::ask_portal(const QString &) {}
void qtkit_awake::ask_for_computer(const QString &) {}

#endif
