// qtkit_notifier.cpp -- see include/qtkit/qtkit_notifier.h.

#include "qtkit/qtkit_notifier.h"

#ifdef Q_OS_ANDROID
#include "qtkit/qtkit_android_notifier.h"
#else
#include "qtkit/qtkit_desktop_notifier.h"
#endif

qtkit_notifier *qtkit_notifier::of_platform(const QString &app_name, const QString &desktop_entry, QObject *parent)
{
#ifdef Q_OS_ANDROID
	// Android has the program's name and icon from its package.
	(void)app_name;
	(void)desktop_entry;
	return new qtkit_android_notifier(parent);
#else
	return new qtkit_desktop_notifier(app_name, desktop_entry, parent);
#endif
}

void qtkit_notifier::show(const QString &key, const QString &summary, const QString &body, const QStringList &actions)
{
	qtkit_notification notification;
	notification.summary = summary;
	notification.body = body;
	notification.actions = actions;
	show(key, notification);
}

void qtkit_notifier::name_kind(int, const QString &, const QString &) {}

void qtkit_notifier::act(const QString &key, const QString &action)
{
	Q_EMIT acted(key, action);
}
