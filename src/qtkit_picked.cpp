// qtkit_picked.cpp -- see include/qtkit/qtkit_picked.h.

#include "qtkit/qtkit_picked.h"

#include <QFile>
#include <QUrl>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QLoggingCategory>

#include <unistd.h>

namespace {

Q_LOGGING_CATEGORY(picked_log, "qtkit.picked", QtInfoMsg)

QJniObject android_resolver()
{
	return QJniObject(QNativeInterface::QAndroidApplication::context())
	    .callObjectMethod("getContentResolver", "()Landroid/content/ContentResolver;");
}

// Made again by Android itself from the document's id, as its dialog made the
// name it let the program at. Guessing how Android writes a bracket with QUrl
// was tried, and failed on a file named "(invalid)".
QJniObject android_address(const QString &path)
{
	QJniEnvironment env;
	QJniObject context(QNativeInterface::QAndroidApplication::context());
	QJniObject uri = QJniObject::callStaticObjectMethod(
	    "android/net/Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;",
	    QJniObject::fromString(path).object<jstring>());
	if (env.checkAndClearExceptions() || !uri.isValid())
		return {};
	const char *contract = "android/provider/DocumentsContract";
	if (QJniObject::callStaticMethod<jboolean>(contract, "isDocumentUri",
	                                          "(Landroid/content/Context;Landroid/net/Uri;)Z",
	                                          context.object(), uri.object())) {
		QJniObject id = QJniObject::callStaticObjectMethod(
		    contract, "getDocumentId", "(Landroid/net/Uri;)Ljava/lang/String;", uri.object());
		QJniObject authority = uri.callObjectMethod("getAuthority", "()Ljava/lang/String;");
		QJniObject rebuilt;
		if (QJniObject::callStaticMethod<jboolean>(contract, "isTreeUri", "(Landroid/net/Uri;)Z",
		                                          uri.object())) {
			QJniObject tree_id = QJniObject::callStaticObjectMethod(
			    contract, "getTreeDocumentId", "(Landroid/net/Uri;)Ljava/lang/String;", uri.object());
			QJniObject tree = QJniObject::callStaticObjectMethod(
			    contract, "buildTreeDocumentUri",
			    "(Ljava/lang/String;Ljava/lang/String;)Landroid/net/Uri;", authority.object(),
			    tree_id.object());
			rebuilt = QJniObject::callStaticObjectMethod(
			    contract, "buildDocumentUriUsingTree",
			    "(Landroid/net/Uri;Ljava/lang/String;)Landroid/net/Uri;", tree.object(), id.object());
		} else {
			rebuilt = QJniObject::callStaticObjectMethod(
			    contract, "buildDocumentUri", "(Ljava/lang/String;Ljava/lang/String;)Landroid/net/Uri;",
			    authority.object(), id.object());
		}
		if (!env.checkAndClearExceptions() && rebuilt.isValid())
			uri = rebuilt;
	}
	return uri;
}

}
#endif

bool qtkit_open_picked(QFile &file, QIODevice::OpenMode mode)
{
	if (file.open(mode)) {
#ifdef Q_OS_ANDROID
		// Qt asks Android for "w", which leaves the end of a longer file that
		// was there: 2 kB saved over 10 were 10, eight of them the old one's.
		if ((mode & QIODevice::Truncate || (mode & (QIODevice::ReadWrite | QIODevice::Append)) == QIODevice::WriteOnly) &&
		    file.fileName().startsWith(QLatin1String("content:")) && !file.resize(0))
			qCWarning(picked_log, "%s could not be emptied to be written: %s", qPrintable(file.fileName()),
			          qPrintable(file.errorString()));
#endif
		return true;
	}
#ifdef Q_OS_ANDROID
	const QString path = file.fileName();
	if (!path.startsWith(QLatin1String("content:")))
		return false;
	QJniEnvironment env;
	QJniObject resolver = android_resolver();
	QJniObject uri = android_address(path);
	// "wt" over what was there, as for Qt's "w" above.
	const QString how = !(mode & QIODevice::WriteOnly) ? QStringLiteral("r")
	                    : mode & QIODevice::Append     ? QStringLiteral("wa")
	                    : !(mode & QIODevice::ReadOnly) ? QStringLiteral("wt")
	                    : mode & QIODevice::Truncate   ? QStringLiteral("rwt")
	                                                   : QStringLiteral("rw");
	if (!resolver.isValid() || !uri.isValid())
		return false;
	QJniObject pfd = resolver.callObjectMethod(
	    "openFileDescriptor", "(Landroid/net/Uri;Ljava/lang/String;)Landroid/os/ParcelFileDescriptor;",
	    uri.object(), QJniObject::fromString(how).object<jstring>());
	if (env.checkAndClearExceptions() || !pfd.isValid())
		return false;
	const int fd = pfd.callMethod<jint>("detachFd");
	if (env.checkAndClearExceptions() || fd < 0)
		return false;
	qCDebug(picked_log, "Qt could not open %s, and Android did", qPrintable(path));
	if (!file.open(fd, mode, QFileDevice::AutoCloseHandle)) {
		::close(fd);
		return false;
	}
	return true;
#else
	return false;
#endif
}

#ifdef Q_OS_ANDROID
static QString name_by_provider(const QString &picked)
{
	QJniEnvironment env;
	QJniObject resolver = android_resolver();
	QJniObject uri = android_address(picked);
	if (!resolver.isValid() || !uri.isValid())
		return {};
	QJniObject row = resolver.callObjectMethod(
	    "query",
	    "(Landroid/net/Uri;[Ljava/lang/String;Landroid/os/Bundle;Landroid/os/CancellationSignal;)"
	    "Landroid/database/Cursor;",
	    uri.object(), nullptr, nullptr, nullptr);
	if (env.checkAndClearExceptions() || !row.isValid())
		return {};
	QString name;
	const jint column = row.callMethod<jint>("getColumnIndex", "(Ljava/lang/String;)I",
	                                         QJniObject::fromString(QStringLiteral("_display_name")).object<jstring>());
	if (column >= 0 && row.callMethod<jboolean>("moveToFirst"))
		name = row.callObjectMethod("getString", "(I)Ljava/lang/String;", column).toString();
	row.callMethod<void>("close");
	env.checkAndClearExceptions();
	return name;
}
#endif

QString qtkit_picked_name(const QString &picked)
{
	if (!picked.startsWith(QLatin1String("content:")))
		return picked.section(QLatin1Char('/'), -1);
#ifdef Q_OS_ANDROID
	const QString known = name_by_provider(picked);
	if (!known.isEmpty())
		return known;
	qCDebug(picked_log, "no provider has a name for %s; its address's end is shown", qPrintable(picked));
#endif
	// "primary%3ADownload%2Fblue%20%281%29.txt": a folder and a file, or an id
	// that says nothing to anybody, which is still shorter than the address.
	const QString last = QUrl::fromPercentEncoding(picked.section(QLatin1Char('/'), -1).toUtf8());
	return last.mid(qMax(last.lastIndexOf(QLatin1Char('/')), last.lastIndexOf(QLatin1Char(':'))) + 1);
}
