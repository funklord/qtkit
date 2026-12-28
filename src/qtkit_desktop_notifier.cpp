// qtkit_desktop_notifier.cpp -- see include/qtkit/qtkit_desktop_notifier.h.

#include "qtkit/qtkit_desktop_notifier.h"

#ifdef QTKIT_HAVE_DBUS
#include "qtkit_portal_listener.h"

#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusReply>
#include <QDBusServiceWatcher>
#include <QVariant>
#include <QVariantMap>
#endif

#include <QLoggingCategory>

#include <utility>

namespace {

#ifdef QTKIT_HAVE_DBUS
Q_LOGGING_CATEGORY(desktop_log, "qtkit.notifier", QtInfoMsg)

const char *const k_service = "org.freedesktop.Notifications";
const char *const k_path = "/org/freedesktop/Notifications";
const char *const k_interface = "org.freedesktop.Notifications";

// Five seconds, not the bus's twenty-five: the call is asynchronous, so the
// time only bounds how long a lost reply holds the key's next show.
const int k_call_timeout_ms = 5000;

QDBusMessage method(const char *member)
{
	return QDBusMessage::createMethodCall(QString::fromLatin1(k_service),
	                                      QString::fromLatin1(k_path),
	                                      QString::fromLatin1(k_interface),
	                                      QString::fromLatin1(member));
}

// The specification's (iiibiiay): width, height, bytes to a row, whether it has
// alpha, bits to a sample, samples to a pixel, and the pixels. Streamed, so that
// it goes as a struct with no type to be registered.
QDBusArgument as_image_data(const QImage &picture)
{
	// A server draws it at an icon's size, and a photograph is megabytes on the bus.
	constexpr int most = 256;
	const QImage small = picture.width() > most || picture.height() > most
	                         ? picture.scaled(most, most, Qt::KeepAspectRatio, Qt::SmoothTransformation)
	                         : picture;
	const QImage plain = small.convertToFormat(QImage::Format_RGBA8888);
	QDBusArgument made;
	made.beginStructure();
	made << plain.width() << plain.height() << int(plain.bytesPerLine()) << true << 8 << 4
	     << QByteArray(reinterpret_cast<const char *>(plain.constBits()), plain.sizeInBytes());
	made.endStructure();
	return made;
}
#endif

}  // namespace

qtkit_desktop_notifier::qtkit_desktop_notifier(const QString &app_name,
                                               const QString &desktop_entry,
                                               QObject *parent)
    : qtkit_notifier(parent), m_app_name(app_name), m_desktop_entry(desktop_entry)
{
#ifdef QTKIT_HAVE_DBUS
	// The address, not the connection, decides: asking for the session bus
	// with none named is what autolaunches the daemon.
	if (!qtkit_session_bus_present())
		return;
	start(QDBusConnection::sessionBus().name(), QDBusConnection::sessionBus().isConnected());
#endif
}

qtkit_desktop_notifier::qtkit_desktop_notifier(const QString &app_name,
                                               const QString &desktop_entry,
                                               const QString &bus_address,
                                               QObject *parent)
    : qtkit_notifier(parent), m_app_name(app_name), m_desktop_entry(desktop_entry)
{
#ifdef QTKIT_HAVE_DBUS
	// A name of this object's own, so two notifiers on one address do not
	// share, and one's destructor cannot close the other's connection.
	const QString name = QStringLiteral("qtkit_desktop_notifier_%1")
	                         .arg(quintptr(this), 0, 16);
	m_own_connection = true;
	start(name, QDBusConnection::connectToBus(bus_address, name).isConnected());
#else
	(void)bus_address;
#endif
}

qtkit_desktop_notifier::~qtkit_desktop_notifier()
{
#ifdef QTKIT_HAVE_DBUS
	if (m_own_connection)
		QDBusConnection::disconnectFromBus(m_connection);
#endif
}

void qtkit_desktop_notifier::start(const QString &connection_name, bool connected)
{
	m_connection = connection_name;
#ifdef QTKIT_HAVE_DBUS
	if (!connected)
		return;
	m_bus = true;
	QDBusConnection bus(m_connection);
	// Connected before the first call, so no answer arrives unheard.
	bus.connect(QString::fromLatin1(k_service), QString::fromLatin1(k_path),
	            QString::fromLatin1(k_interface), QStringLiteral("ActionInvoked"),
	            this, SLOT(on_action_invoked(uint, QString)));
	bus.connect(QString::fromLatin1(k_service), QString::fromLatin1(k_path),
	            QString::fromLatin1(k_interface), QStringLiteral("NotificationClosed"),
	            this, SLOT(on_closed(uint, uint)));
	auto *owner = new QDBusServiceWatcher(QString::fromLatin1(k_service), bus,
	                                      QDBusServiceWatcher::WatchForOwnerChange, this);
	connect(owner, &QDBusServiceWatcher::serviceOwnerChanged, this,
	        [this](const QString &, const QString &, const QString &now) { on_server(!now.isEmpty()); });
	ask_capabilities();
#else
	(void)connected;
#endif
}

// An id is the server's that gave it, and the next one counts from the start
// again: ours was then another program's, to be replaced and closed. Some end
// by themselves when there is nothing to show.
void qtkit_desktop_notifier::on_server(bool there)
{
	const auto gone = std::exchange(m_ids, {});
#ifdef QTKIT_HAVE_DBUS
	qCInfo(desktop_log, "the desktop's notification server %s; %d of ours went with the last",
	       there ? "is another now" : "has ended", int(gone.size()));
#endif
	if (there)
		ask_capabilities();
	for (auto one = gone.keyBegin(); one != gone.keyEnd(); ++one)
		Q_EMIT closed(*one);
}

// The shows made before the answer wait for it. An error -- no server, or one
// that will not say -- counts as no capabilities: plain text is what every
// server reads correctly.
void qtkit_desktop_notifier::ask_capabilities()
{
#ifdef QTKIT_HAVE_DBUS
	m_capabilities_known = false;
	auto *watcher = new QDBusPendingCallWatcher(
	    QDBusConnection(m_connection).asyncCall(method("GetCapabilities"), k_call_timeout_ms), this);
	connect(watcher, &QDBusPendingCallWatcher::finished, this,
	        [this, question = ++m_question](QDBusPendingCallWatcher *done) {
		done->deleteLater();
		if (question != m_question)
			return;
		const QDBusPendingReply<QStringList> reply = *done;
		m_capabilities = reply.isError() ? QStringList() : reply.value();
		m_capabilities_known = true;
		const auto waiting = std::exchange(m_waiting, {});
		for (const auto &one : waiting)
			dispatch(one.first, one.second);
	});
#endif
}

void qtkit_desktop_notifier::show(const QString &key, const qtkit_notification &notification)
{
	Q_EMIT asked(key, notification.summary, notification.actions);
	if (!m_bus) {
		QMetaObject::invokeMethod(this, [this, key] { Q_EMIT refused(key, QStringLiteral("there is no session bus")); },
		                          Qt::QueuedConnection);
		return;
	}
	if (!m_capabilities_known) {
		m_waiting.append({ key, notification });
		return;
	}
	dispatch(key, notification);
}

void qtkit_desktop_notifier::dispatch(const QString &key, const qtkit_notification &notification)
{
	pending &state = m_pending[key];
	if (state.in_flight) {
		// The id this one replaces is in the unanswered reply: hold the
		// newest until it arrives, so the two do not stack.
		state.has_next = true;
		state.withdrawn = false;
		state.next = notification;
		return;
	}
	send(key, notification);
}

void qtkit_desktop_notifier::send(const QString &key, const qtkit_notification &notification)
{
#ifdef QTKIT_HAVE_DBUS
	QVariantMap hints;
	if (!m_desktop_entry.isEmpty())
		hints.insert(QStringLiteral("desktop-entry"), m_desktop_entry);
	if (!notification.category.isEmpty())
		hints.insert(QStringLiteral("category"), notification.category);
	// The specification's type is a byte; an int goes on the wire as `i`,
	// which some servers read as no urgency at all.
	if (notification.urgency >= 0)
		hints.insert(QStringLiteral("urgency"),
		             QVariant::fromValue<uchar>(uchar(qMin(notification.urgency, 2))));
	if (!notification.picture.isNull())
		hints.insert(QStringLiteral("image-data"), QVariant::fromValue(as_image_data(notification.picture)));
	const bool markup = m_capabilities.contains(QStringLiteral("body-markup"));

	QDBusMessage call = method("Notify");
	call << m_app_name << m_ids.value(key, 0u) << m_desktop_entry << notification.summary
	     << (markup ? notification.body.toHtmlEscaped() : notification.body)
	     << notification.actions << hints << int(notification.expire_ms);

	m_pending[key].in_flight = true;
	auto *watcher = new QDBusPendingCallWatcher(
	    QDBusConnection(m_connection).asyncCall(call, k_call_timeout_ms), this);
	connect(watcher, &QDBusPendingCallWatcher::finished, this,
	        [this, key](QDBusPendingCallWatcher *done) {
		done->deleteLater();
		const QDBusPendingReply<uint> reply = *done;
		const pending state = m_pending.take(key);
		if (state.withdrawn && !reply.isError()) {
			m_ids.remove(key);
			close(reply.value());
		} else if (!reply.isError()) {
			m_ids.insert(key, reply.value());
		}
		// Before anybody is told, who may show another under this key.
		if (state.has_next && !state.withdrawn)
			send(key, state.next);
		if (reply.isError())
			Q_EMIT refused(key, reply.error().name() + QStringLiteral(": ") +
			                      reply.error().message());
		else if (!state.withdrawn)
			Q_EMIT delivered(key, reply.value());
	});
#else
	(void)key;
	(void)notification;
#endif
}

void qtkit_desktop_notifier::close(uint id)
{
#ifdef QTKIT_HAVE_DBUS
	QDBusMessage call = method("CloseNotification");
	call << id;
	QDBusConnection(m_connection).asyncCall(call, k_call_timeout_ms);
#else
	(void)id;
#endif
}

void qtkit_desktop_notifier::withdraw(const QString &key)
{
	for (int i = int(m_waiting.size()) - 1; i >= 0; --i)
		if (m_waiting.at(i).first == key)
			m_waiting.removeAt(i);
	auto in_flight = m_pending.find(key);
	if (in_flight != m_pending.end()) {
		in_flight->withdrawn = true;
		in_flight->has_next = false;
	}
	const uint id = m_ids.take(key);
	if (id)
		close(id);
}

void qtkit_desktop_notifier::withdraw_all()
{
	m_waiting.clear();
	for (pending &state : m_pending) {
		state.withdrawn = true;
		state.has_next = false;
	}
	const auto ids = std::exchange(m_ids, {});
	for (const uint id : ids)
		close(id);
}

qtkit_notifier::permission qtkit_desktop_notifier::may() const
{
	return served() == server::none ? permission::none : permission::allowed;
}

qtkit_desktop_notifier::server qtkit_desktop_notifier::served(QString *why) const
{
	QString missing;
	server found = server::none;
#ifdef QTKIT_HAVE_DBUS
	const QDBusConnection bus(m_connection);
	QDBusConnectionInterface *asked = m_bus ? bus.interface() : nullptr;
	const QString name = QString::fromLatin1(k_service);
	if (!asked) {
		missing = !m_own_connection && !qtkit_session_bus_present()
		              ? QStringLiteral("no session bus: DBUS_SESSION_BUS_ADDRESS is not set")
		              : QStringLiteral("no session bus: it could not be reached");
	} else if (asked->isServiceRegistered(name)) {
		found = server::running;
	} else if (const QDBusReply<QStringList> can = asked->activatableServiceNames();
	           can.isValid() && can.value().contains(name)) {
		found = server::starts;
	} else {
		missing = QStringLiteral("nothing has the name %1 on the session bus, and nothing can be started for it").arg(name);
	}
#else
	missing = QStringLiteral("built without QtDBus");
#endif
	if (why)
		*why = missing;
	return found;
}

void qtkit_desktop_notifier::ask_permission()
{
	QMetaObject::invokeMethod(this, [this] { Q_EMIT permission_answered(may() == permission::allowed); },
	                          Qt::QueuedConnection);
}

// Both signals are broadcast to every listener on the bus, with ids that
// mean nothing unless they are this object's.
void qtkit_desktop_notifier::on_action_invoked(uint id, const QString &action)
{
	const QString key = m_ids.key(id);
	if (!key.isEmpty())
		act(key, action);
}

void qtkit_desktop_notifier::on_closed(uint id, uint reason)
{
	(void)reason;
	const QString key = m_ids.key(id);
	if (key.isEmpty())
		return;
	m_ids.remove(key);
	Q_EMIT closed(key);
}
