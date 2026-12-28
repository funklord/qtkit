// qtkit_android_notifier.cpp -- see include/qtkit/qtkit_android_notifier.h.

#include "qtkit/qtkit_android_notifier.h"

#include <QGuiApplication>
#include <QLoggingCategory>
#include <QMetaMethod>
#include <QTimer>

#include <algorithm>
#include <utility>

#ifdef Q_OS_ANDROID
#include <QFuture>
#include <QJniEnvironment>
#include <QJniObject>
#include <QMutex>
#include <QMutexLocker>

#include <QtCore/private/qandroidextras_p.h>
#include <QtCore/private/qjnihelpers_p.h>

#include <iterator>
#endif

namespace {

Q_LOGGING_CATEGORY(notifier_log, "qtkit.notifier", QtInfoMsg)

// How long Android may take to put one up, or to say that it was tapped.
constexpr int k_settle_ms = 1000;

// The urgency not told is a normal one.
int kind_of(int urgency)
{
	return urgency < 0 ? 1 : qMin(urgency, 2);
}

// Every notifier there is, the oldest first.
QList<qtkit_android_notifier *> &notifiers()
{
	static QList<qtkit_android_notifier *> all;
	return all;
}

#ifdef Q_OS_ANDROID

// android/qtkit_notifier.java, in the package by qtkit.pri.
constexpr char java_class[] = "se/vibes/qtkit/qtkit_notifier";

struct word {
	QString key;
	QString action;
};

// What Android has said and no notifier has heard. A tap that starts the program
// comes before there is one, or a QApplication.
QBasicMutex words_mutex;
Q_GLOBAL_STATIC(QList<word>, words)

void hand_out()
{
	const QList<qtkit_android_notifier *> all = notifiers();
	if (all.isEmpty())
		return;
	QList<word> said;
	{
		QMutexLocker locker(&words_mutex);
		said = std::exchange(*words(), {});
	}
	for (const word &one : said) {
		// The one that put it up; for one left by an earlier run, the first.
		const auto its = std::find_if(all.begin(), all.end(), [&](const qtkit_android_notifier *each) {
			return each->shows(one.key);
		});
		(its == all.end() ? all.first() : *its)->told(one.key, one.action);
	}
}

// On any thread.
void heard(const QString &key, const QString &action)
{
	{
		QMutexLocker locker(&words_mutex);
		words()->append({ key, action });
	}
	if (qApp)
		QMetaObject::invokeMethod(qApp, hand_out, Qt::QueuedConnection);
}

// On Android's thread.
void told_by_java(JNIEnv *, jclass, jstring key, jstring action)
{
	heard(QJniObject(key).toString(), action ? QJniObject(action).toString() : QString());
}

// The tap that an intent brings, once.
void hear_tap(const QJniObject &intent)
{
	const QJniObject here(QNativeInterface::QAndroidApplication::context());
	if (!intent.isValid() || !here.isValid())
		return;
	const QJniObject key = QJniObject::callStaticObjectMethod(
	    java_class, "tapped", "(Landroid/content/Context;Landroid/content/Intent;)Ljava/lang/String;", here.object(),
	    intent.object());
	QJniEnvironment env;
	if (!env.checkAndClearExceptions() && key.isValid())
		heard(key.toString(), QStringLiteral("default"));
}

// From the moment the program's library is loaded, which is while its activity
// is being made: where Android had ended the program and kept its place, the
// activity has its old intent, and the tap comes as a new one right after.
struct taps : QtAndroidPrivate::NewIntentListener {
	taps() { QtAndroidPrivate::registerNewIntentListener(this); }
	~taps() override { QtAndroidPrivate::unregisterNewIntentListener(this); }
	bool handleNewIntent(JNIEnv *, jobject intent) override
	{
		hear_tap(QJniObject(intent));
		return false;
	}
} listening_for_taps;

QJniObject context()
{
	return QJniObject(QNativeInterface::QAndroidApplication::context());
}

// Freedesktop's word for what it is about, as Android's; it is what "Do not
// disturb" goes by.
QString category_of(const QString &category)
{
	static const std::pair<const char *, const char *> known[] = {
		{ "im", "msg" }, { "email", "email" }, { "call", "call" }, { "transfer", "progress" },
		{ "device", "status" }, { "network", "status" }, { "presence", "social" },
	};
	const QString about = category.section(QLatin1Char('.'), 0, 0);
	for (const auto &[from, to] : known)
		if (about == QLatin1String(from))
			return QString::fromLatin1(to);
	return QString();
}

#endif

}

qtkit_android_notifier::qtkit_android_notifier(QObject *parent)
    : qtkit_notifier(parent),
      m_kinds{ { tr("Quiet notifications"), QString() },
               { tr("Notifications"), QString() },
               { tr("Urgent notifications"), QString() } }
{
	notifiers().append(this);
	if (qApp) {
		connect(qGuiApp, &QGuiApplication::applicationStateChanged, this, [this](Qt::ApplicationState state) {
			if (state == Qt::ApplicationActive)
				QTimer::singleShot(k_settle_ms, this, &qtkit_android_notifier::look_again);
		});
	}
#ifdef Q_OS_ANDROID
	static bool first = true;
	if (std::exchange(first, false)) {
		const JNINativeMethod methods[] = { { "told", "(Ljava/lang/String;Ljava/lang/String;)V",
			                                  reinterpret_cast<void *>(told_by_java) } };
		QJniEnvironment env;
		if (env.registerNativeMethods(java_class, methods, int(std::size(methods))) && context().isValid()) {
			QJniObject::callStaticMethod<void>(java_class, "listen", "(Landroid/content/Context;)V",
			                                   context().object());
		}
		if (env.checkAndClearExceptions())
			qCWarning(notifier_log, "%s is not to be reached: not in the package, which is made without "
			          "`make install` into it", java_class);
		// Started by a tap: it is on the intent the activity began with.
		const QJniObject activity(QtAndroidPrivate::activity());
		if (activity.isValid())
			hear_tap(activity.callObjectMethod("getIntent", "()Landroid/content/Intent;"));
	}
	// Once whoever made this has connected to it.
	QMetaObject::invokeMethod(this, hand_out, Qt::QueuedConnection);
#endif
}

qtkit_android_notifier::~qtkit_android_notifier()
{
	notifiers().removeAll(this);
}

void qtkit_android_notifier::name_kind(int urgency, const QString &name, const QString &description)
{
	m_kinds[kind_of(urgency)] = { name, description };
}

qtkit_notifier::permission qtkit_android_notifier::may() const
{
	return look();
}

void qtkit_android_notifier::show(const QString &key, const qtkit_notification &notification)
{
	Q_EMIT asked(key, notification.summary, notification.actions);
	const permission now = may();
	if (now == permission::allowed) {
		// Or an older one that waited comes after it, in its place.
		m_waiting.removeIf([&](const auto &one) { return one.first == key; });
		put(key, notification);
		return;
	}
	if (now == permission::none)
		return;
	if (now == permission::refused && !m_asking) {
		qCInfo(notifier_log, "not shown: the program's notifications are off in Android");
		Q_EMIT refused(key, tr("notifications are turned off in Android's settings"));
		return;
	}
	const auto same = std::find_if(m_waiting.begin(), m_waiting.end(), [&](const auto &one) { return one.first == key; });
	if (same == m_waiting.end())
		m_waiting.append({ key, notification });
	else
		same->second = notification;
	if (m_asking)
		return;
	if (isSignalConnected(QMetaMethod::fromSignal(&qtkit_notifier::permission_wanted))) {
		qCInfo(notifier_log, "one waits: the program is to say why, and then Android asks");
		Q_EMIT permission_wanted(key);
	} else {
		ask_permission();
	}
}

void qtkit_android_notifier::put(const QString &key, const qtkit_notification &notification)
{
	const auto &[name, description] = m_kinds[kind_of(notification.urgency)];
	const QString why = post(key, notification, name, description);
	if (!why.isEmpty()) {
		qCWarning(notifier_log, "not shown: %s", qPrintable(why));
		Q_EMIT refused(key, why);
		return;
	}
	m_up[key].start();
	Q_EMIT delivered(key, 0);
}

void qtkit_android_notifier::withdraw(const QString &key)
{
	m_waiting.removeIf([&](const auto &one) { return one.first == key; });
	m_up.remove(key);
	// Whether or not it is known: an earlier run may have left it.
	cancel(key);
}

void qtkit_android_notifier::withdraw_all()
{
	m_waiting.clear();
	const auto up = std::exchange(m_up, {});
	for (auto one = up.keyBegin(); one != up.keyEnd(); ++one)
		cancel(*one);
}

void qtkit_android_notifier::ask_permission()
{
	if (m_asking)
		return;
	m_asking = true;
	if (may() == permission::allowed || may() == permission::none) {
		QMetaObject::invokeMethod(this, [this] { answer(may() == permission::allowed); }, Qt::QueuedConnection);
		return;
	}
	request();
}

void qtkit_android_notifier::answer(bool allowed)
{
	m_asking = false;
	qCInfo(notifier_log, "notifications %s; %d waited", allowed ? "allowed" : "not allowed", int(m_waiting.size()));
	Q_EMIT permission_answered(allowed);
	put_waiting(allowed);
}

void qtkit_android_notifier::put_waiting(bool allowed)
{
	const auto waiting = std::exchange(m_waiting, {});
	for (const auto &[key, notification] : waiting) {
		if (allowed)
			put(key, notification);
		else
			Q_EMIT refused(key, tr("notifications were not allowed"));
	}
}

void qtkit_android_notifier::told(const QString &key, const QString &action)
{
	qCInfo(notifier_log, "one is %s", action.isEmpty() ? "put away" : qPrintable(QStringLiteral("acted on: ") + action));
	const bool ours = m_up.remove(key);
	if (!action.isEmpty())
		act(key, action);
	// Not where what was done has shown one of that key again.
	if (ours && !m_up.contains(key))
		Q_EMIT closed(key);
}

// Android puts several of a program's together, and a tap on them takes all away
// and says so of none (beerssh, 2026-12-16).
void qtkit_android_notifier::look_again()
{
	if (!m_asking && !m_waiting.isEmpty() && may() == permission::allowed)
		put_waiting(true);
	if (m_up.isEmpty())
		return;
	const QStringList there = standing();
	QStringList gone;
	for (auto one = m_up.cbegin(); one != m_up.cend(); ++one)
		if (one->hasExpired(k_settle_ms) && !there.contains(one.key()))
			gone << one.key();
	for (const QString &key : std::as_const(gone)) {
		qCInfo(notifier_log, "one is gone and nothing said so");
		m_up.remove(key);
		Q_EMIT closed(key);
	}
}

#ifdef Q_OS_ANDROID

qtkit_notifier::permission qtkit_android_notifier::look() const
{
	const QJniObject here = context();
	if (!here.isValid())
		return permission::none;
	const jint said = QJniObject::callStaticMethod<jint>(java_class, "may", "(Landroid/content/Context;)I", here.object());
	QJniEnvironment env;
	if (env.checkAndClearExceptions())
		return permission::none;
	return said > 0 ? permission::allowed : said == 0 ? permission::askable : permission::refused;
}

// By Qt, which has the activity's answer; asked on Android's thread, as from
// any other it has been dropped (beerssh). With no question shown, Android has
// answered by itself, and the answer is the same.
void qtkit_android_notifier::request()
{
	const bool can = QNativeInterface::QAndroidApplication::sdkVersion() >= 33 &&
	                 QJniObject(QtAndroidPrivate::activity()).isValid();
	if (!can) {
		qCInfo(notifier_log, "there is nobody to ask: no permission in this Android, or no activity");
		QMetaObject::invokeMethod(this, [this] { answer(false); }, Qt::QueuedConnection);
		return;
	}
	qCInfo(notifier_log, "Android asks whether notifications may be shown");
	QtAndroidPrivate::requestPermission(QStringLiteral("android.permission.POST_NOTIFICATIONS"))
	    .then(this, [this](const QFuture<QtAndroidPrivate::PermissionResult> &answered) {
		    // By the future: a question Android took away, for one of another's or
		    // as the program was started again, has no result, and asking for it
		    // ended the program. Nor has the person been asked by then.
		    if (answered.resultCount() > 0)
			    QJniObject::callStaticMethod<void>(java_class, "was_asked", "(Landroid/content/Context;)V", context().object());
		    else
			    qCInfo(notifier_log, "Android took its question away unanswered; it may be asked again");
		    answer(may() == permission::allowed);
	    });
}

QString qtkit_android_notifier::post(const QString &key, const qtkit_notification &notification,
                                     const QString &kind_name, const QString &kind_description)
{
	QStringList buttons;
	for (int i = 0; i + 1 < notification.actions.size(); i += 2)
		if (notification.actions.at(i) != QLatin1String("default"))
			buttons << notification.actions.at(i) << notification.actions.at(i + 1);
	QJniEnvironment env;
	const jclass string_class = env.findClass("java/lang/String");
	const QJniObject words = QJniObject::fromLocalRef(env->NewObjectArray(jsize(buttons.size()), string_class, nullptr));
	for (int i = 0; i < buttons.size(); ++i)
		env->SetObjectArrayElement(words.object<jobjectArray>(), i, QJniObject::fromString(buttons.at(i)).object());
	const QJniObject why = QJniObject::callStaticObjectMethod(
	    java_class, "post",
	    "(Landroid/content/Context;Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;I"
	    "Ljava/lang/String;JLjava/lang/String;Ljava/lang/String;)Ljava/lang/String;",
	    context().object(), QJniObject::fromString(key).object<jstring>(),
	    QJniObject::fromString(notification.summary).object<jstring>(),
	    QJniObject::fromString(notification.body).object<jstring>(), words.object<jobjectArray>(),
	    jint(kind_of(notification.urgency)),
	    QJniObject::fromString(category_of(notification.category)).object<jstring>(), jlong(notification.expire_ms),
	    QJniObject::fromString(kind_name).object<jstring>(),
	    QJniObject::fromString(kind_description).object<jstring>());
	if (env.checkAndClearExceptions() || !why.isValid())
		return QStringLiteral("%1 is not in the package").arg(QLatin1String(java_class));
	return why.toString();
}

void qtkit_android_notifier::cancel(const QString &key)
{
	QJniObject::callStaticMethod<void>(java_class, "cancel", "(Landroid/content/Context;Ljava/lang/String;)V",
	                                   context().object(), QJniObject::fromString(key).object<jstring>());
}

QStringList qtkit_android_notifier::standing() const
{
	const QJniObject keys = QJniObject::callStaticObjectMethod(
	    java_class, "standing", "(Landroid/content/Context;)[Ljava/lang/String;", context().object());
	QStringList all;
	QJniEnvironment env;
	// Not known is not gone.
	if (env.checkAndClearExceptions() || !keys.isValid())
		return m_up.keys();
	const jobjectArray array = keys.object<jobjectArray>();
	for (jsize i = 0; i < env->GetArrayLength(array); ++i)
		all << QJniObject::fromLocalRef(env->GetObjectArrayElement(array, i)).toString();
	return all;
}

#else

qtkit_notifier::permission qtkit_android_notifier::look() const { return permission::none; }
void qtkit_android_notifier::request() { answer(false); }
QString qtkit_android_notifier::post(const QString &, const qtkit_notification &, const QString &, const QString &)
{
	return QStringLiteral("this is not Android");
}
void qtkit_android_notifier::cancel(const QString &) {}
QStringList qtkit_android_notifier::standing() const { return {}; }

#endif
