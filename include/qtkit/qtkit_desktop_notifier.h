// qtkit_desktop_notifier.h -- a desktop notification of the program's own,
// through freedesktop's org.freedesktop.Notifications on the session bus.
//
// Gathered from three copies (project.md, *The desktop notifier*): hydra's
// src/desktop_notifier, fuzzypickles' gui/src/desktop_notifier, modelled on
// hydra's, and raidcfgd's src/desktop_notifier, written apart from both.
//
//   - **One notification per key, replaced rather than stacked**, from hydra
//     and fuzzypickles: a key is what the notification is about -- a
//     conversation, an alarm -- so a second message changes the one already
//     up, the way a mail client says "3 new messages" rather than putting up
//     three.
//   - **No blocking call**, from all three: a wedged or absent server costs
//     an error reply later, never a frozen window now.
//   - **No session bus named, nothing asked**, from all three:
//     QDBusConnection::sessionBus() autolaunches a dbus-daemon nothing reaps
//     when DBUS_SESSION_BUS_ADDRESS is unset or empty.
//   - **Actions and keys given by the caller**, app name and desktop entry at
//     construction, and withdraw(key) beside withdraw_all(), from
//     fuzzypickles; the category hint and live(), from hydra.
//   - **act() and the asked signal**, from fuzzypickles, so a suite drives
//     and observes the notifier with no server at all.
//   - **The body escaped only for a server that reads markup**, and urgency
//     sent as the byte the specification names, from raidcfgd: to a server
//     without "body-markup", "&lt;" is four characters on screen.
//   - **A bus of the caller's choosing**, from raidcfgd, so a suite can run
//     its own dbus-daemon with a fake server on it.
//   - **A show for a key whose last call is unanswered waits for that
//     answer**, new: neither copy did, so two shows in quick succession
//     both went out replacing nothing and the second stacked.
//
// Built with or without QtDBus: without it (no QT += dbus before the
// include), show() still emits `asked` and nothing is sent.

#ifndef QTKIT_DESKTOP_NOTIFIER_H
#define QTKIT_DESKTOP_NOTIFIER_H

#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>
#include <QStringList>

struct qtkit_notification {
	// Plain text, as the specification has the summary.
	QString summary;
	// Plain text; escaped here where the server says it reads markup.
	QString body;
	// Pairs of an action's key and its words. "default" is a click on the
	// notification itself, and its words are not shown.
	QStringList actions;
	// Freedesktop's category, such as "im.received"; empty sends none.
	QString category;
	// 0 low, 1 normal, 2 critical; -1 sends none, leaving the server's.
	int urgency = -1;
	// Milliseconds on screen; -1 is the server's policy, 0 until dismissed.
	int expire_ms = -1;
};

class qtkit_desktop_notifier : public QObject {
	Q_OBJECT

public:
	// The session bus, where there is one: with DBUS_SESSION_BUS_ADDRESS
	// empty or unset nothing is asked and on_bus() is false.
	// `desktop_entry` is the .desktop file's name without the suffix, so the
	// server shows the program's name and icon as the launcher does.
	qtkit_desktop_notifier(const QString &app_name, const QString &desktop_entry,
	                       QObject *parent = nullptr);
	// The bus at `bus_address` instead: for a suite, which runs its own.
	qtkit_desktop_notifier(const QString &app_name, const QString &desktop_entry,
	                       const QString &bus_address, QObject *parent = nullptr);
	~qtkit_desktop_notifier() override;

	// Put up, or replace, the notification for `key`.
	void show(const QString &key, const qtkit_notification &notification);
	void show(const QString &key, const QString &summary, const QString &body,
	          const QStringList &actions = QStringList());

	// Take down the notification for `key`, or every one, that this object
	// put up and the server has not closed.
	void withdraw(const QString &key);
	void withdraw_all();

	// An action taken on `key`'s notification: what the server's
	// ActionInvoked arrives as, and what a suite calls directly.
	void act(const QString &key, const QString &action);

	// Whether a bus was there to ask. Decided once, at construction.
	bool on_bus() const { return m_bus; }
	// What the server said it can do, once it has answered GetCapabilities.
	// Until then a show waits, so the body is escaped or not correctly.
	bool capabilities_known() const { return m_capabilities_known; }
	QStringList capabilities() const { return m_capabilities; }
	// How many are up, as far as this object knows.
	int live() const { return int(m_ids.size()); }

signals:
	// Every show, bus or not: what a suite observes in place of the popup.
	void asked(const QString &key, const QString &summary, const QStringList &actions);
	// An action taken on the notification for `key`.
	void acted(const QString &key, const QString &action);
	// The server put it up, with this id.
	void delivered(const QString &key, uint id);
	// The server, or the bus, refused it, and said this.
	void refused(const QString &key, const QString &why);

private slots:
	void on_action_invoked(uint id, const QString &action);
	void on_closed(uint id, uint reason);

private:
	struct pending {
		bool in_flight = false;
		bool has_next = false;
		bool withdrawn = false;
		qtkit_notification next;
	};

	void start(const QString &connection_name, bool connected);
	void dispatch(const QString &key, const qtkit_notification &notification);
	void send(const QString &key, const qtkit_notification &notification);
	void close(uint id);

	QString m_app_name;
	QString m_desktop_entry;
	QString m_connection;      // the connection's name; empty when none
	bool m_own_connection = false;
	bool m_bus = false;
	bool m_capabilities_known = false;
	QStringList m_capabilities;
	QList<QPair<QString, qtkit_notification>> m_waiting;  // for the capabilities
	QHash<QString, pending> m_pending;                     // calls unanswered
	QHash<QString, uint> m_ids;                            // key -> the server's id
};

#endif
