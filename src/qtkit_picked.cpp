// qtkit_picked.cpp -- see include/qtkit/qtkit_picked.h.

#include "qtkit/qtkit_picked.h"

#include <QFile>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QLoggingCategory>

#include <unistd.h>

namespace {

Q_LOGGING_CATEGORY(picked_log, "qtkit.picked", QtInfoMsg)

}
#endif

bool qtkit_open_picked(QFile &file, QIODevice::OpenMode mode)
{
	if (file.open(mode))
		return true;
#ifdef Q_OS_ANDROID
	const QString path = file.fileName();
	if (!path.startsWith(QLatin1String("content:")))
		return false;
	// Made again by Android itself from the document's id, as its dialog made
	// the name it let the program at. Guessing how Android writes a bracket
	// with QUrl was tried, and failed on a file named "(invalid)".
	QJniEnvironment env;
	QJniObject context(QNativeInterface::QAndroidApplication::context());
	QJniObject resolver =
	    context.callObjectMethod("getContentResolver", "()Landroid/content/ContentResolver;");
	QJniObject uri = QJniObject::callStaticObjectMethod(
	    "android/net/Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;",
	    QJniObject::fromString(path).object<jstring>());
	if (env.checkAndClearExceptions() || !uri.isValid())
		return false;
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
	// "wt" over what was there: "w" may leave the end of a longer one.
	const QString how = (mode & QIODevice::WriteOnly)
	                        ? ((mode & QIODevice::Append) ? QStringLiteral("wa") : QStringLiteral("wt"))
	                        : QStringLiteral("r");
	if (!resolver.isValid())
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
