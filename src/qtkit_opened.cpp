// qtkit_opened.cpp -- see include/qtkit/qtkit_opened.h.

#include "qtkit_handed.h"

#include <QCoreApplication>
#include <QLoggingCategory>
#include <QMutex>
#include <QMutexLocker>
#include <QPointer>

#include <utility>

#ifdef Q_OS_ANDROID
#include "qtkit/qtkit_picked.h"

#include <QDir>
#include <QFileInfo>
#include <QJniEnvironment>
#include <QJniObject>

#include <QtCore/private/qandroidextras_p.h>
#include <QtCore/private/qjnihelpers_p.h>

#include <iterator>
#endif

namespace {

Q_LOGGING_CATEGORY(opened_log, "qtkit.opened", QtInfoMsg)

// Not heard yet. The one that starts the program comes before there is a
// QApplication, and more may while its window is made.
QBasicMutex waiting_mutex;
Q_GLOBAL_STATIC(QList<qtkit_opened>, waiting)

// Of the application's thread alone.
struct listener {
	QPointer<QObject> context;
	std::function<void(const qtkit_opened &)> hear;
};
Q_GLOBAL_STATIC(listener, listening)

#ifdef Q_OS_ANDROID

// android/qtkit_opened.java, in the package by qtkit.pri.
constexpr char java_class[] = "se/vibes/qtkit/qtkit_opened";

QJniObject context()
{
	return QJniObject(QNativeInterface::QAndroidApplication::context());
}

QString ask_java(const char *what, const QString &address)
{
	const QJniObject said = QJniObject::callStaticObjectMethod(
	    java_class, what, "(Landroid/content/Context;Ljava/lang/String;)Ljava/lang/String;", context().object(),
	    QJniObject::fromString(address).object<jstring>());
	QJniEnvironment env;
	return env.checkAndClearExceptions() || !said.isValid() ? QString() : said.toString();
}

// Its links followed; as it is written where it is not to be seen from here.
QString real_path(const QString &path)
{
	const QString real = QFileInfo(path).canonicalFilePath();
	return real.isEmpty() ? QDir::cleanPath(path) : real;
}

// What is asked of the app a file comes from, which may take its time: here
// and not on Android's thread. False where it is not another app's to give.
bool look_up(qtkit_opened_file &file)
{
	const QString package = context().callObjectMethod("getPackageName", "()Ljava/lang/String;").toString();
	if (!file.address.startsWith(QLatin1String("content:"))) {
		file.address = real_path(file.address);
		file.name = file.address.section(QLatin1Char('/'), -1);
		return qtkit_path_is_shared(file.address, package);
	}
	file.name = qtkit_name_without_folder(qtkit_picked_name(file.address));
	// "image/*" is what several of a kind are shared as.
	if (file.type.isEmpty() || file.type.contains(QLatin1Char('*'))) {
		const QString type = ask_java("type", file.address);
		if (!type.isEmpty())
			file.type = type;
	}
	const QString told = ask_java("path", file.address);
	const QString path = told.isEmpty() ? told : real_path(told);
	const bool by_path = qtkit_path_is_shared(path, package) && QFileInfo(path).isReadable();
	qCDebug(opened_log, "a file is had by its %s", by_path ? "path" : "address: it has no path that can be read");
	if (by_path)
		file.address = path;
	return true;
}

#endif

void hand_out()
{
	// One at a time: `hear` may open a dialog, in which the next one comes, or
	// end its own context.
	while (listening->context) {
		qtkit_opened next;
		{
			QMutexLocker locker(&waiting_mutex);
			if (waiting->isEmpty())
				return;
			next = waiting->takeFirst();
		}
#ifdef Q_OS_ANDROID
		QList<qtkit_opened_file> theirs;
		for (qtkit_opened_file &file : next.files) {
			if (look_up(file))
				theirs << file;
			else
				qCWarning(opened_log, "a file refused: it is not in the storage that apps share");
		}
		next.files = theirs;
#endif
		if (next.text.isEmpty() && next.link.isEmpty() && next.files.isEmpty())
			continue;
		qCInfo(opened_log, "handed over: %d letters of text, %s, %d file(s)", int(next.text.size()),
		       next.link.isEmpty() ? "no link" : "a link", int(next.files.size()));
		// A copy, as it may ask for another to hear the next.
		const auto hear = listening->hear;
		hear(next);
	}
	qCDebug(opened_log, "what is handed over waits: nobody hears it yet");
}

#ifdef Q_OS_ANDROID

// On Android's thread.
void handed(JNIEnv *env, jclass, jstring text, jstring link, jstring type, jobjectArray addresses)
{
	const auto words = [](jstring said) { return said ? QJniObject(said).toString() : QString(); };
	qtkit_opened given{ words(text), words(link), {} };
	for (jsize i = 0; i < env->GetArrayLength(addresses); ++i) {
		const QJniObject address = QJniObject::fromLocalRef(env->GetObjectArrayElement(addresses, i));
		given.files.append({ address.toString(), QString(), words(type) });
	}
	qtkit_hand_over(given);
}

// From the moment the program's library is loaded, which is while its activity
// is being made: Java hears of the one that started it as that is done.
struct intents : QtAndroidPrivate::NewIntentListener {
	intents()
	{
		const JNINativeMethod methods[] = {
			{ "handed", "(Ljava/lang/String;Ljava/lang/String;Ljava/lang/String;[Ljava/lang/String;)V",
			  reinterpret_cast<void *>(handed) }
		};
		QJniEnvironment env;
		if (env.registerNativeMethods(java_class, methods, int(std::size(methods))) && context().isValid())
			QJniObject::callStaticMethod<void>(java_class, "listen", "(Landroid/content/Context;)V", context().object());
		if (env.checkAndClearExceptions()) {
			qCWarning(opened_log, "nothing will be heard of what is handed over: %s is not in the package, which "
			          "is made without `make install` into it", java_class);
			return;
		}
		QtAndroidPrivate::registerNewIntentListener(this);
	}
	~intents() override { QtAndroidPrivate::unregisterNewIntentListener(this); }
	bool handleNewIntent(JNIEnv *, jobject intent) override
	{
		QJniObject::callStaticMethod<void>(java_class, "given", "(Landroid/content/Context;Landroid/content/Intent;Z)V",
		                                   context().object(), intent, jboolean(false));
		QJniEnvironment().checkAndClearExceptions();
		return false; // others may be waiting for it too
	}
} listening_for_intents;

#endif

}

void qtkit_hand_over(const qtkit_opened &given)
{
	{
		QMutexLocker locker(&waiting_mutex);
		waiting->append(given);
	}
	if (qApp)
		QMetaObject::invokeMethod(qApp, hand_out, Qt::QueuedConnection);
}

void qtkit_on_opened(QObject *context, std::function<void(const qtkit_opened &)> hear)
{
	*listening = { context, std::move(hear) };
	QMetaObject::invokeMethod(qApp, hand_out, Qt::QueuedConnection);
}

bool qtkit_path_is_shared(const QString &path, const QString &package)
{
	if (!path.startsWith(QLatin1String("/storage/")) && !path.startsWith(QLatin1String("/sdcard/")))
		return false;
	// The storage tells no capitals apart and passes over letters that cannot
	// be seen, so neither may this.
	QString plain;
	for (const QChar letter : path.normalized(QString::NormalizationForm_KD).toCaseFolded())
		if (letter.unicode() >= 0x20 && letter.unicode() < 0x7f)
			plain += letter;
	plain += QLatin1Char('/');
	for (const char *own : { "/android/data/%1/", "/android/obb/%1/" })
		if (plain.contains(QString::fromLatin1(own).arg(package.toCaseFolded())))
			return false;
	return true;
}

QString qtkit_name_without_folder(QString name)
{
	name.replace(QLatin1Char('/'), QLatin1Char('_')).replace(QChar(0), QLatin1Char('_'));
	return name == QLatin1String(".") || name == QLatin1String("..") ? QStringLiteral("_") : name;
}
