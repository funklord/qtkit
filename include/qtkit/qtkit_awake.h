// qtkit_awake.h -- the screen kept from blanking while something is watched,
// or the computer from sleeping while something is under way (project.md,
// *Staying awake*).

#ifndef QTKIT_AWAKE_H
#define QTKIT_AWAKE_H

#include <QList>
#include <QObject>
#include <QPair>
#include <QSet>
#include <QString>
#include <QTimer>

#include <functional>

class QDBusMessage;

class qtkit_awake : public QObject {
public:
	enum class what {
		screen,   // a film, a slideshow: nothing dims, blanks or locks
		computer, // a copy, a connection: the screen may go, the rest stays up
	};
	explicit qtkit_awake(what kept, QObject *parent = nullptr);
	// And let go of with it.
	~qtkit_awake() override;

	// Kept from now on, or no more; cheap to say again. `reason` is what a
	// desktop's list of such programs shows. Nothing waits for an answer, and
	// where nobody can be asked nothing happens: a screen that blanks is the
	// desktop's way, not a fault.
	void set(bool on, const QString &reason = QString());
	bool is_set() const { return m_on; }

	// For a test: the names of QDBusConnections to ask in place of the
	// session's and the system's.
	void ask_buses(const QString &session, const QString &system);

private:
	void ask(bool system, const QDBusMessage &call, std::function<void(const QDBusMessage &)> granted,
	         std::function<void(const QDBusMessage &)> release, std::function<void()> refused = {});
	void ask_for_screen(const QString &reason);
	void ask_for_computer(const QString &reason);
	void ask_portal(const QString &reason);
	void follow(const QString &service, std::function<void()> again);
	void hold(const QString &service, std::function<void()> release);

	what m_kept;
	bool m_on = false;
	// Which asking an answer is to: one to an earlier is given back.
	int m_asking = 0;
	QTimer m_beat;
	QList<QPair<QString, std::function<void()>>> m_held; // by whom
	QSet<QString> m_asked;                               // who has yet to answer
	QList<QObject *> m_watches;
	QString m_session, m_system;
};

#endif
