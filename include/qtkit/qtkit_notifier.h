// qtkit_notifier.h -- the program's own notification, by whatever shows one
// where it runs: a desktop's server (qtkit_desktop_notifier.h) or Android
// (qtkit_android_notifier.h). A program that runs on both makes one by
// of_platform() and shows, withdraws and hears in one place (project.md, *The
// Android notifier*).

#ifndef QTKIT_NOTIFIER_H
#define QTKIT_NOTIFIER_H

#include <QImage>
#include <QObject>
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
	// Beside the words, where the desktop's server shows one. Android has the
	// program's icon there and is given none.
	QImage picture;
	// Milliseconds on screen; -1 is the server's policy, 0 until dismissed.
	int expire_ms = -1;
};

class qtkit_notifier : public QObject {
	Q_OBJECT

public:
	enum class permission {
		allowed, // shown
		askable, // not yet: Android asks the person, once it is told to
		refused, // not shown, and asking would most likely show no question
		none,    // nothing here shows notifications
	};

	// This system's. The names are the desktop's: see qtkit_desktop_notifier.
	static qtkit_notifier *of_platform(const QString &app_name, const QString &desktop_entry,
	                                   QObject *parent = nullptr);

	// Put up, or replace, the notification for `key`.
	virtual void show(const QString &key, const qtkit_notification &notification) = 0;
	void show(const QString &key, const QString &summary, const QString &body,
	          const QStringList &actions = QStringList());

	// Take down the notification for `key`, or every one, that this object
	// put up and nobody has closed.
	virtual void withdraw(const QString &key) = 0;
	virtual void withdraw_all() = 0;

	// How many are up, as far as this object knows.
	virtual int live() const = 0;

	// What the system's settings call those of an urgency, where a person
	// sets each kind apart, as Android's do. Before the first of the kind is
	// shown. A desktop has no such place.
	virtual void name_kind(int urgency, const QString &name, const QString &description);

	virtual permission may() const = 0;
	// Has the system ask the person; permission_answered() follows.
	virtual void ask_permission() = 0;

	// An action taken on `key`'s notification: what the system's own word
	// arrives as, and what a suite calls directly.
	void act(const QString &key, const QString &action);

Q_SIGNALS:
	// Every show, whatever comes of it: what a suite observes in place of the
	// popup.
	void asked(const QString &key, const QString &summary, const QStringList &actions);
	// An action taken on the notification for `key`.
	void acted(const QString &key, const QString &action);
	// The system put it up, with this id; Android gives none, and says 0.
	void delivered(const QString &key, uint id);
	// It was refused, for this reason.
	void refused(const QString &key, const QString &why);
	// It is gone, and not by withdraw(): put away, acted on, or timed out.
	void closed(const QString &key);

	// Something waits to be shown and the person has not been asked. Whoever
	// listens says why it would like to, and calls ask_permission() if they
	// agree; with nobody listening the system asks at once. What waits is
	// shown, or refused, by the answer.
	void permission_wanted(const QString &key);
	void permission_answered(bool allowed);

protected:
	using QObject::QObject;
};

#endif
