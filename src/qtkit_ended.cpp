// qtkit_ended.cpp -- see include/qtkit/qtkit_ended.h.

#include "qtkit/qtkit_ended.h"

#ifdef Q_OS_ANDROID

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QLoggingCategory>

namespace {

Q_LOGGING_CATEGORY(ended_log, "qtkit.ended", QtInfoMsg)

// ApplicationExitInfo's, by number: some are younger than Android 11.
QString name_of(int reason)
{
	static const char *const names[] = { nullptr, "exit", "signal", "low-memory", "crash-java", "crash", "hang",
		                             "not-started", "permission-change", "excessive-use", "closed", "user-stopped",
		                             "dependency-died", "other", "freezer", "package-changed", "updated" };
	if (reason > 0 && reason < int(std::size(names)))
		return QLatin1String(names[reason]);
	return QStringLiteral("reason-%1").arg(reason);
}

QByteArray all_of(const QJniObject &stream)
{
	constexpr int most = 8 * 1024 * 1024, piece = 64 * 1024;
	QByteArray read;
	QJniEnvironment env;
	const jbyteArray part = env->NewByteArray(piece);
	while (part && read.size() < most) {
		const jint got = stream.callMethod<jint>("read", "([B)I", part);
		if (env.checkAndClearExceptions() || got <= 0)
			break;
		const qsizetype before = read.size();
		read.resize(before + got);
		env->GetByteArrayRegion(part, 0, got, reinterpret_cast<jbyte *>(read.data() + before));
	}
	env->DeleteLocalRef(part);
	stream.callMethod<void>("close");
	env.checkAndClearExceptions();
	return read;
}

}

QList<qtkit_ended> qtkit_ends_since(const QDateTime &since)
{
	QList<qtkit_ended> found;
	const QJniObject context(QNativeInterface::QAndroidApplication::context());
	if (QNativeInterface::QAndroidApplication::sdkVersion() < 30 || !context.isValid())
		return found;
	const QJniObject manager = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
	                                                    QJniObject::fromString(QStringLiteral("activity")).object<jstring>());
	const QJniObject all = manager.callObjectMethod(
	    "getHistoricalProcessExitReasons", "(Ljava/lang/String;II)Ljava/util/List;",
	    context.callObjectMethod("getPackageName", "()Ljava/lang/String;").object<jstring>(), jint(0), jint(0));
	if (!all.isValid()) {
		qCWarning(ended_log, "Android does not say how the program ended before");
		return found;
	}
	// The newest is first in it.
	for (jint i = all.callMethod<jint>("size") - 1; i >= 0; --i) {
		const QJniObject one = all.callObjectMethod("get", "(I)Ljava/lang/Object;", i);
		qtkit_ended end;
		end.at = QDateTime::fromMSecsSinceEpoch(one.callMethod<jlong>("getTimestamp"));
		if (since.isValid() && end.at <= since)
			continue;
		end.how = name_of(one.callMethod<jint>("getReason"));
		end.line = QStringLiteral("%1 ended: %2, status %3, importance %4, %5 MB")
		               .arg(end.at.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss")), end.how)
		               .arg(one.callMethod<jint>("getStatus"))
		               .arg(one.callMethod<jint>("getImportance"))
		               .arg(qMax(one.callMethod<jlong>("getPss"), one.callMethod<jlong>("getRss")) / 1024);
		const QString words = one.callObjectMethod("getDescription", "()Ljava/lang/String;").toString();
		if (!words.isEmpty())
			end.line += QStringLiteral(", ") + words;
		if (const QJniObject trace = one.callObjectMethod("getTraceInputStream", "()Ljava/io/InputStream;"); trace.isValid())
			end.trace = all_of(trace);
		found << end;
	}
	return found;
}

#else

QList<qtkit_ended> qtkit_ends_since(const QDateTime &) { return {}; }

#endif
