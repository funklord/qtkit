#include "notifier_checks.h"

#include "check.h"
#include "qtkit/qtkit_android_notifier.h"
#include "qtkit/qtkit_desktop_notifier.h"

#include <QTest>

#include <memory>

namespace {

class made_up_android : public qtkit_android_notifier {
public:
	permission now = permission::askable;
	int questions = 0;
	QStringList posted;
	QStringList up;
	QString trouble;

	void person_says(bool allowed)
	{
		now = allowed ? permission::allowed : permission::refused;
		answer(allowed);
	}

protected:
	permission look() const override { return now; }
	void request() override { ++questions; }
	QString post(const QString &key, const qtkit_notification &notification, const QString &kind, const QString &) override
	{
		if (!trouble.isEmpty())
			return trouble;
		posted << key + QLatin1Char('=') + notification.summary + QLatin1Char('/') + kind;
		up.removeAll(key);
		up << key;
		return QString();
	}
	void cancel(const QString &key) override { up.removeAll(key); }
	QStringList standing() const override { return up; }
};

// What a program hears, in the order it does.
void hear(qtkit_notifier &notifier, QStringList &heard)
{
	QObject::connect(&notifier, &qtkit_notifier::acted, [&](const QString &key, const QString &action) { heard << key + QLatin1Char(' ') + action; });
	QObject::connect(&notifier, &qtkit_notifier::closed, [&](const QString &key) { heard << key + QStringLiteral(" closed"); });
	QObject::connect(&notifier, &qtkit_notifier::refused, [&](const QString &key) { heard << key + QStringLiteral(" refused"); });
	QObject::connect(&notifier, &qtkit_notifier::permission_answered, [&](bool allowed) {
		heard << (allowed ? QStringLiteral("yes") : QStringLiteral("no"));
	});
}

void show(qtkit_notifier &notifier, const char *key, const char *summary, int urgency = -1)
{
	qtkit_notification notification;
	notification.summary = QString::fromLatin1(summary);
	notification.urgency = urgency;
	notifier.show(QString::fromLatin1(key), notification);
}

}

void test_android_notifier()
{
	{
		made_up_android android;
		QStringList heard;
		hear(android, heard);
		check(android.questions == 0, "Android's notifier: nobody is asked before there is something to show");
		show(android, "a", "one");
		show(android, "a", "two");
		show(android, "b", "three");
		check(android.questions == 1 && android.posted.isEmpty(), "asked once, and what comes meanwhile waits");
		android.person_says(true);
		check(android.posted == QStringList({ QStringLiteral("a=two/Notifications"), QStringLiteral("b=three/Notifications") }),
		      "allowed, the newest of each is shown");
		check(heard == QStringList{ QStringLiteral("yes") } && android.live() == 2, "and the answer is told");

		android.name_kind(2, QStringLiteral("Failures"), QString());
		show(android, "a", "four", 2);
		show(android, "a", "five", 9);
		check(android.posted.mid(2) == QStringList({ QStringLiteral("a=four/Failures"), QStringLiteral("a=five/Failures") }) &&
		          android.live() == 2, "a kind has the program's name, and a key is replaced");

		heard.clear();
		android.withdraw(QStringLiteral("b"));
		check(android.up == QStringList{ QStringLiteral("a") } && heard.isEmpty() && android.live() == 1,
		      "withdrawn, it goes and is not told as closed");
		android.up.clear(); // by the tap, Android
		android.told(QStringLiteral("a"), QStringLiteral("default"));
		check(heard == QStringList({ QStringLiteral("a default"), QStringLiteral("a closed") }) && android.live() == 0,
		      "a tap is told, and that it is gone");
		show(android, "r", "failed");
		heard.clear();
		{
			const auto again = QObject::connect(&android, &qtkit_notifier::acted, [&] { show(android, "r", "trying"); });
			android.told(QStringLiteral("r"), QStringLiteral("retry"));
			QObject::disconnect(again);
		}
		check(heard == QStringList{ QStringLiteral("r retry") } && android.live() == 1,
		      "one put up again by its button is not told as gone");
		android.withdraw(QStringLiteral("r"));
		android.told(QStringLiteral("old"), QStringLiteral("default"));
		check(heard.last() == QStringLiteral("old default"), "and one an earlier run left is told too");

		heard.clear();
		show(android, "c", "six");
		show(android, "d", "seven");
		android.up.removeAll(QStringLiteral("c"));
		android.look_again();
		check(heard.isEmpty(), "one Android has not put up yet is not gone");
		QTest::qWait(1050);
		android.look_again();
		check(heard == QStringList{ QStringLiteral("c closed") } && android.live() == 1, "one gone with nothing said is told");
		android.withdraw_all();
		check(android.up.isEmpty() && android.live() == 0, "withdraw_all() takes down the rest");

		android.trouble = QStringLiteral("no");
		show(android, "e", "eight");
		check(heard.last() == QStringLiteral("e refused") && android.live() == 0, "Android's refusal is told");
	}
	{
		made_up_android android;
		QStringList heard;
		hear(android, heard);
		int wanted = 0;
		QObject::connect(&android, &qtkit_notifier::permission_wanted, [&] { ++wanted; });
		show(android, "a", "one");
		check(wanted == 1 && android.questions == 0, "a program that says why first is told, and Android waits");
		android.now = qtkit_notifier::permission::allowed;
		android.look_again();
		check(android.posted.size() == 1, "allowed in the settings meanwhile, it is shown as the program comes forward");

		android.now = qtkit_notifier::permission::askable;
		show(android, "n", "older");
		android.now = qtkit_notifier::permission::allowed;
		show(android, "n", "newer");
		android.look_again();
		check(android.posted.filter(QStringLiteral("n=")).size() == 1 && android.posted.constLast().startsWith(QLatin1String("n=newer")),
		      "one that waited does not come after a newer one, in its place");
		android.withdraw(QStringLiteral("n"));

		android.now = qtkit_notifier::permission::askable;
		show(android, "b", "two");
		android.ask_permission();
		android.ask_permission();
		check(android.questions == 1, "asked at the program's word, once");
		android.person_says(false);
		check(heard == QStringList({ QStringLiteral("no"), QStringLiteral("b refused") }), "refused, what waited is told so");
		show(android, "c", "three");
		check(android.questions == 1 && wanted == 3 && heard.last() == QStringLiteral("c refused"),
		      "and nobody is asked again by itself");
	}
	{
		qputenv("DBUS_SESSION_BUS_ADDRESS", "");
		const std::unique_ptr<qtkit_notifier> here(qtkit_notifier::of_platform(QStringLiteral("Test"), QString()));
		QStringList heard;
		hear(*here, heard);
		check(qobject_cast<qtkit_desktop_notifier *>(here.get()) && here->may() == qtkit_notifier::permission::none,
		      "a desktop has the desktop's, and with no bus none are shown");
		here->ask_permission();
		QCoreApplication::processEvents();
		check(heard == QStringList{ QStringLiteral("no") }, "which it answers when asked");
	}
}
