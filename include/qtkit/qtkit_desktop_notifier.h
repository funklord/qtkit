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

#include "qtkit_notifier.h"

#include <QHash>
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

class qtkit_desktop_notifier : public qtkit_notifier {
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

	using qtkit_notifier::show;
	void show(const QString &key, const qtkit_notification &notification) override;
	void withdraw(const QString &key) override;
	void withdraw_all() override;
	int live() const override { return int(m_ids.size()); }
	// A desktop asks nobody: allowed where something shows them or can be
	// started to, and else none. Asked of the bus at each call, as at a login
	// the program may be there before the server is.
	permission may() const override;
	void ask_permission() override;

	enum class server {
		none,    // `why` says what is missing, for a log
		starts,  // not running, and the bus starts it at the first call
		running,
	};
	// Asks the bus and never the server itself, which may be slow.
	server served(QString *why = nullptr) const;

	// Whether a bus was there to ask. Decided once, at construction.
	bool on_bus() const { return m_bus; }
	// What the server said it can do, once it has answered GetCapabilities.
	// Until then a show waits, so the body is escaped or not correctly. Asked
	// again of each server that comes, as after a login or for one that ended.
	bool capabilities_known() const { return m_capabilities_known; }
	QStringList capabilities() const { return m_capabilities; }

private:
	Q_SLOT void on_action_invoked(uint id, const QString &action);
	Q_SLOT void on_closed(uint id, uint reason);

private:
	struct pending {
		bool in_flight = false;
		bool has_next = false;
		bool withdrawn = false;
		qtkit_notification next;
	};

	void start(const QString &connection_name, bool connected);
	void ask_capabilities();
	void on_server(bool there);
	void dispatch(const QString &key, const qtkit_notification &notification);
	void send(const QString &key, const qtkit_notification &notification);
	void close(uint id);

	QString m_app_name;
	QString m_desktop_entry;
	QString m_connection;      // the connection's name; empty when none
	bool m_own_connection = false;
	bool m_bus = false;
	bool m_capabilities_known = false;
	int m_question = 0; // the last asked; an earlier server's answer is none
	QStringList m_capabilities;
	QList<QPair<QString, qtkit_notification>> m_waiting;  // for the capabilities
	QHash<QString, pending> m_pending;                     // calls unanswered
	QHash<QString, uint> m_ids;                            // key -> the server's id
};

#endif
