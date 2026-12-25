// qtkit_android_notifier.h -- the program's own notification on Android, by
// android/qtkit_notifier.java, which qtkit.pri brings into the package.
//
// Gathered from four copies (project.md, *The Android notifier*): beerssh's
// BsshNotify, hydra's PagePrompt and HydraDownloads, fuzzypickles'
// DaemonService and diskcfgd's phone_notice.
//
//   - **The permission is asked for when there is something to show**, with
//     the program's own reason first if it has one: at the first start it is
//     refused by reflex. By itself this asks once; a refusal is an answer.
//   - **One notification per key, replaced rather than stacked**, and still
//     there when the program has ended: a tap then starts it, and acted()
//     says so to the first notifier made. Keys are the whole program's, and one
//     notifier is enough for it; two do not share a key.
//   - **A tap brings the program forward** and is acted(key, "default"),
//     whether or not "default" is among the actions. **A button does not**: it
//     is acted() alone, and only while the program runs, since what Android
//     would start for it needs a line in the manifest. Three are shown.
//   - **Three kinds by urgency**, low without a sound, critical over what is on
//     the screen, each made in Android's settings when first used.
//
// The manifest has to have android.permission.POST_NOTIFICATIONS, or Android
// refuses without asking. A drawable of the package called ic_notification,
// white on nothing, is the small picture; without it, one of Android's.
//
// A service that keeps the program running has a notification of its own, and
// that stays the service's.

#ifndef QTKIT_ANDROID_NOTIFIER_H
#define QTKIT_ANDROID_NOTIFIER_H

#include "qtkit_notifier.h"

#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QPair>

class qtkit_android_notifier : public qtkit_notifier {
	Q_OBJECT

public:
	explicit qtkit_android_notifier(QObject *parent = nullptr);
	~qtkit_android_notifier() override;

	using qtkit_notifier::show;
	void show(const QString &key, const qtkit_notification &notification) override;
	void withdraw(const QString &key) override;
	void withdraw_all() override;
	int live() const override { return int(m_up.size()); }
	void name_kind(int urgency, const QString &name, const QString &description) override;
	permission may() const override;
	void ask_permission() override;

	bool shows(const QString &key) const { return m_up.contains(key); }
	// Android's word that `key` was acted on, or, with no action, is gone.
	void told(const QString &key, const QString &action);
	// Looks for those gone with nothing said, and shows what waited where the
	// person has allowed it in Android's settings; done as the program comes
	// forward.
	void look_again();

protected:
	// Android itself, for a suite to stand in for. Elsewhere there is none.
	virtual permission look() const;
	// Has Android ask, and answers by answer().
	virtual void request();
	void answer(bool allowed);
	// Empty where it was put up, and else why not.
	virtual QString post(const QString &key, const qtkit_notification &notification, const QString &kind_name,
	                     const QString &kind_description);
	virtual void cancel(const QString &key);
	virtual QStringList standing() const;

private:
	void put(const QString &key, const qtkit_notification &notification);
	void put_waiting(bool allowed);

	bool m_asking = false;
	QList<QPair<QString, qtkit_notification>> m_waiting; // on the answer, the newest of each key
	QHash<QString, QElapsedTimer> m_up;                  // since when
	QPair<QString, QString> m_kinds[3];                  // name and description, by urgency
};

#endif
