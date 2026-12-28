// qtkit_secret.cpp -- see include/qtkit/qtkit_secret.h.

#include "qtkit/qtkit_secret.h"
#include "qtkit/qtkit_sheet.h"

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

// The copy that is to be cleared: the same secret copied again has a time of its
// own, and was gone by that of the first.
int last_copy = 0;

// Clears it if it is what was copied.
void take_back(const QByteArray &print, int copy)
{
	if (copy != last_copy)
		return;
	QClipboard *board = QGuiApplication::clipboard();
	if (print_of(board->text()) != print)
		return;
	qCInfo(secret_log, "the secret that was copied is taken off the clipboard");
	board->clear();
}

// Android lets nobody read the clipboard from behind, nor before it has given
// the window the focus, a while after the program is in front.
void take_back_in_front(const QByteArray &print, int copy)
{
	constexpr int focus_ms = 500;
	if (!qtkit_in_window() || QGuiApplication::applicationState() == Qt::ApplicationActive) {
		take_back(print, copy);
		return;
	}
	qCDebug(secret_log, "a secret stays on the clipboard until the program is in front");
	QObject *waiting = new QObject(qGuiApp);
	QObject::connect(qGuiApp, &QGuiApplication::applicationStateChanged, waiting, [waiting, print, copy](Qt::ApplicationState state) {
		if (state != Qt::ApplicationActive)
			return;
		QObject::disconnect(qGuiApp, nullptr, waiting, nullptr);
		waiting->deleteLater();
		QTimer::singleShot(focus_ms, qGuiApp, [print, copy] { take_back_in_front(print, copy); });
	});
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
	QTimer::singleShot(ms, qGuiApp, [print = print_of(text), copy = ++last_copy] { take_back_in_front(print, copy); });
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
