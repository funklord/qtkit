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
// Qt has no way to say it, and set by Qt first and marked after, it was there unmarked for
// whatever watches the clipboard. By Qt all the same where this fails.
void copy_marked(const QString &text)
{
	QNativeInterface::QAndroidApplication::runOnAndroidMainThread([text] {
		QJniEnvironment env;
		const QJniObject context(QNativeInterface::QAndroidApplication::context());
		const QJniObject board = context.callObjectMethod("getSystemService", "(Ljava/lang/String;)Ljava/lang/Object;",
		                                                  QJniObject::fromString(QStringLiteral("clipboard")).object<jstring>());
		const QJniObject words = QJniObject::fromString(text);
		const QJniObject clip = QJniObject::callStaticObjectMethod(
		    "android/content/ClipData", "newPlainText",
		    "(Ljava/lang/CharSequence;Ljava/lang/CharSequence;)Landroid/content/ClipData;",
		    QJniObject::fromString(QStringLiteral("text")).object(), words.object());
		const QJniObject about = clip.isValid()
		                             ? clip.callObjectMethod("getDescription", "()Landroid/content/ClipDescription;")
		                             : QJniObject();
		if (about.isValid() && board.isValid()) {
			const QJniObject extras("android/os/PersistableBundle");
			extras.callMethod<void>("putBoolean", "(Ljava/lang/String;Z)V",
			                        QJniObject::fromString(QStringLiteral("android.content.extra.IS_SENSITIVE")).object<jstring>(),
			                        jboolean(true));
			about.callMethod<void>("setExtras", "(Landroid/os/PersistableBundle;)V", extras.object());
			board.callMethod<void>("setPrimaryClip", "(Landroid/content/ClipData;)V", clip.object());
		}
		if (env.checkAndClearExceptions() || !about.isValid() || !board.isValid()) {
			qCWarning(secret_log, "Android was not told that what was copied is a secret");
			QMetaObject::invokeMethod(qApp, [text] { QGuiApplication::clipboard()->setText(text); }, Qt::QueuedConnection);
		}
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

// Whether Android lets this program read the clipboard: its window has the
// focus. The program is as active beside another in a split screen, and under
// the notifications pulled down, and what it reads then is nothing, which was
// taken for something else that had been copied: the secret stayed for good.
bool may_read()
{
#ifdef Q_OS_ANDROID
	const QJniObject activity(QNativeInterface::QAndroidApplication::context());
	return QNativeInterface::QAndroidApplication::isActivityContext() && activity.callMethod<jboolean>("hasWindowFocus");
#else
	return true;
#endif
}

// Android lets nobody read the clipboard from behind, nor before it has given
// the window the focus, a while after the program is in front.
void take_back_in_front(const QByteArray &print, int copy)
{
	constexpr int focus_ms = 500;
	if (copy != last_copy)
		return;
	const bool active = QGuiApplication::applicationState() == Qt::ApplicationActive;
	if (!qtkit_in_window() || (active && may_read())) {
		take_back(print, copy);
		return;
	}
	if (active) {
		QTimer::singleShot(2 * focus_ms, qGuiApp, [print, copy] { take_back_in_front(print, copy); });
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
#ifdef Q_OS_ANDROID
	copy_marked(text);
#else
	QMimeData *data = new QMimeData;
	data->setText(text);
	data->setData(QStringLiteral("x-kde-passwordManagerHint"), "secret");
	QGuiApplication::clipboard()->setMimeData(data);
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
