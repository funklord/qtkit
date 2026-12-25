// qtkit_android_page.cpp -- see include/qtkit/qtkit_android_page.h.

#include "qtkit/qtkit_android_page.h"

#include <QtGlobal>

#ifdef Q_OS_ANDROID

#include <QCoreApplication>
#include <QJniEnvironment>
#include <QJniObject>
#include <QLoggingCategory>

#include <initializer_list>

namespace {

Q_LOGGING_CATEGORY(page_log, "qtkit.android_page", QtInfoMsg)

struct way {
	const char *action;
	bool by_address; // of the program, or else it is a list of all of them
	const char *extra = nullptr;
};

QJniObject text(const char *words) { return QJniObject::fromString(QLatin1String(words)); }

// By JNI itself, as QJniObject takes an exception away and says nothing of it.
bool open(const QJniObject &context, const way &by)
{
	const QJniObject name = context.callObjectMethod("getPackageName", "()Ljava/lang/String;");
	const QJniObject intent("android/content/Intent", "(Ljava/lang/String;)V", text(by.action).object<jstring>());
	if (by.by_address) {
		const QJniObject address = QJniObject::callStaticObjectMethod(
		    "android/net/Uri", "parse", "(Ljava/lang/String;)Landroid/net/Uri;",
		    QJniObject::fromString(QStringLiteral("package:") + name.toString()).object<jstring>());
		intent.callObjectMethod("setData", "(Landroid/net/Uri;)Landroid/content/Intent;", address.object());
	}
	if (by.extra)
		intent.callObjectMethod("putExtra", "(Ljava/lang/String;Ljava/lang/String;)Landroid/content/Intent;",
		                        text(by.extra).object<jstring>(), name.object<jstring>());
	// Over the program, so that Back comes to it again: as a task of its own the
	// page left it behind. A service has nothing for it to be over.
	constexpr jint new_task = 0x10000000;
	if (!QNativeInterface::QAndroidApplication::isActivityContext())
		intent.callObjectMethod("addFlags", "(I)Landroid/content/Intent;", new_task);
	QJniEnvironment env;
	const jclass kind = env->GetObjectClass(context.object());
	const jmethodID start = env->GetMethodID(kind, "startActivity", "(Landroid/content/Intent;)V");
	env->DeleteLocalRef(kind);
	if (start)
		env->CallVoidMethod(context.object(), start, intent.object());
	const bool opened = start && !env->ExceptionCheck();
	env.checkAndClearExceptions();
	qCInfo(page_log, "%s %s", by.action, opened ? "is opened" : "is not on this phone, or not for this program");
	return opened;
}

bool granted(const QJniObject &context, const char *permission)
{
	return context.callMethod<jint>("checkSelfPermission", "(Ljava/lang/String;)I", text(permission).object<jstring>()) == 0;
}

QJniObject service(const QJniObject &context, const char *name)
{
	return context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
	                                text(name).object<jstring>());
}

}

bool qtkit_open_android_page(qtkit_android_page page)
{
	const QJniObject context(QNativeInterface::QAndroidApplication::context());
	if (!context.isValid())
		return false;
	constexpr way own{ "android.settings.APPLICATION_DETAILS_SETTINGS", true };
	const auto first_of = [&](std::initializer_list<way> ways) {
		for (const way &each : ways)
			if (open(context, each))
				return true;
		return false;
	};
	switch (page) {
	case qtkit_android_page::notifications:
		return first_of({ { "android.settings.APP_NOTIFICATION_SETTINGS", false, "android.provider.extra.APP_PACKAGE" }, own });
	case qtkit_android_page::all_files:
		// Before Android 11 it is a permission as any other.
		if (QNativeInterface::QAndroidApplication::sdkVersion() < 30)
			return open(context, own);
		return first_of({ { "android.settings.MANAGE_APP_ALL_FILES_ACCESS_PERMISSION", true },
		                  { "android.settings.MANAGE_ALL_FILES_ACCESS_PERMISSION", false }, own });
	case qtkit_android_page::battery:
		// Without it in the manifest the question closes itself, and nothing
		// says so.
		if (!granted(context, "android.permission.REQUEST_IGNORE_BATTERY_OPTIMIZATIONS"))
			return first_of({ { "android.settings.IGNORE_BATTERY_OPTIMIZATION_SETTINGS", false }, own });
		return first_of({ { "android.settings.REQUEST_IGNORE_BATTERY_OPTIMIZATIONS", true },
		                  { "android.settings.IGNORE_BATTERY_OPTIMIZATION_SETTINGS", false }, own });
	case qtkit_android_page::this_program:
		break;
	}
	return open(context, own);
}

bool qtkit_android_allows(qtkit_android_page page)
{
	const QJniObject context(QNativeInterface::QAndroidApplication::context());
	if (!context.isValid())
		return true;
	switch (page) {
	case qtkit_android_page::notifications:
		return service(context, "notification").callMethod<jboolean>("areNotificationsEnabled");
	case qtkit_android_page::all_files:
		if (QNativeInterface::QAndroidApplication::sdkVersion() < 30)
			return granted(context, "android.permission.WRITE_EXTERNAL_STORAGE");
		return QJniObject::callStaticMethod<jboolean>("android/os/Environment", "isExternalStorageManager");
	case qtkit_android_page::battery:
		return service(context, "power")
		    .callMethod<jboolean>("isIgnoringBatteryOptimizations", "(Ljava/lang/String;)Z",
		                          context.callObjectMethod("getPackageName", "()Ljava/lang/String;").object<jstring>());
	case qtkit_android_page::this_program:
		break;
	}
	return true;
}

#else

bool qtkit_open_android_page(qtkit_android_page) { return false; }
bool qtkit_android_allows(qtkit_android_page) { return true; }

#endif
