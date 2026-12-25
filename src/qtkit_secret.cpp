// qtkit_secret.cpp -- see include/qtkit/qtkit_secret.h.

#include "qtkit/qtkit_secret.h"

#include <QClipboard>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QGuiApplication>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QMimeData>
#include <QTimer>
#include <QToolButton>

#ifdef Q_OS_ANDROID
#include <QJniEnvironment>
#include <QJniObject>
#endif

namespace {

Q_LOGGING_CATEGORY(secret_log, "qtkit.secret", QtInfoMsg)

// Not the secret itself, which would stand in memory for as long.
QByteArray print_of(const QString &text)
{
	return QCryptographicHash::hash(text.toUtf8(), QCryptographicHash::Sha256);
}

#ifdef Q_OS_ANDROID
// Qt has no way to say it, so what Qt has put there is put there again, marked.
void mark_for_android()
{
	QNativeInterface::QAndroidApplication::runOnAndroidMainThread([] {
		QJniEnvironment env;
		const QJniObject context(QNativeInterface::QAndroidApplication::context());
		const QJniObject board = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
		                                                  QJniObject::fromString(QStringLiteral("clipboard")).object<jstring>());
		const QJniObject clip = board.isValid() ? board.callObjectMethod("getPrimaryClip", "()Landroid/content/ClipData;")
		                                        : QJniObject();
		const QJniObject about = clip.isValid()
		                             ? clip.callObjectMethod("getDescription", "()Landroid/content/ClipDescription;")
		                             : QJniObject();
		if (about.isValid()) {
			const QJniObject extras("android/os/PersistableBundle");
			extras.callMethod<void>("putBoolean", "(Ljava/lang/String;Z)V",
			                        QJniObject::fromString(QStringLiteral("android.content.extra.IS_SENSITIVE")).object<jstring>(),
			                        jboolean(true));
			about.callMethod<void>("setExtras", "(Landroid/os/PersistableBundle;)V", extras.object());
			board.callMethod<void>("setPrimaryClip", "(Landroid/content/ClipData;)V", clip.object());
		}
		if (env.checkAndClearExceptions() || !about.isValid())
			qCWarning(secret_log, "Android was not told that what was copied is a secret");
	});
}
#endif

// Clears it if it is what was copied.
void take_back(const QByteArray &print)
{
	QClipboard *board = QGuiApplication::clipboard();
	if (print_of(board->text()) != print)
		return;
	qCInfo(secret_log, "the secret that was copied is taken off the clipboard");
	board->clear();
}

}

void qtkit_copy_secret(const QString &text, int ms)
{
	QMimeData *data = new QMimeData;
	data->setText(text);
	data->setData(QStringLiteral("x-kde-passwordManagerHint"), "secret");
	QGuiApplication::clipboard()->setMimeData(data);
#ifdef Q_OS_ANDROID
	mark_for_android();
#endif
	QTimer::singleShot(ms, qGuiApp, [print = print_of(text)] {
#ifdef Q_OS_ANDROID
		if (QGuiApplication::applicationState() != Qt::ApplicationActive) {
			// A while after it is in front, when Android has given it the focus.
			QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, qGuiApp,
			                 [print] { QTimer::singleShot(500, qGuiApp, [print] { take_back(print); }); },
			                 Qt::SingleShotConnection);
			return;
		}
#endif
		take_back(print);
	});
}

QToolButton *qtkit_show_button(QLineEdit *field)
{
	QToolButton *button = new QToolButton(field->parentWidget());
	button->setText(QCoreApplication::translate("qtkit_secret", "Show"));
	button->setCheckable(true);
	if (!field->accessibleName().isEmpty())
		button->setAccessibleName(QCoreApplication::translate("qtkit_secret", "Show: %1").arg(field->accessibleName()));
	QObject::connect(button, &QToolButton::toggled, field, [field](bool shown) {
		field->setEchoMode(shown ? QLineEdit::Normal : QLineEdit::Password);
		// Qt has taken these away with the dots.
		field->setInputMethodHints(field->inputMethodHints() | Qt::ImhSensitiveData | Qt::ImhNoPredictiveText |
		                           Qt::ImhNoAutoUppercase);
	});
	return button;
}
