// qtkit_text_size.cpp -- see include/qtkit/qtkit_text_size.h.

#include "qtkit/qtkit_text_size.h"

#include "qtkit/qtkit_font.h"

#include <QApplication>
#include <QFont>
#include <QHash>
#include <QLoggingCategory>
#include <QPointer>
#include <QStyle>
#include <QVariant>
#include <QWidget>

#include <utility>

#ifdef Q_OS_ANDROID
#include <QCoreApplication>
#include <QFontDatabase>
#include <QJniEnvironment>
#include <QJniObject>
#endif

namespace {

Q_LOGGING_CATEGORY(text_size_log, "qtkit.text_size", QtInfoMsg)

constexpr char keep_property[] = "qtkit_keep_font_size";
constexpr char basis_property[] = "qtkit_font_basis";

// What the fonts are now of their usual size. begin() finds it out.
qreal applied = 1;
bool following = false;
qreal followed = 0; // the system's, as it was last taken over

bool same_size(const QFont &a, const QFont &b)
{
	return qFuzzyCompare(a.pointSizeF(), b.pointSizeF()) && a.pixelSize() == b.pixelSize();
}

// A font as it was before any scale, and the one made of it last. Always from
// that one: Android's are in whole pixels, and a size carried on from the
// last one drifts by the rounding.
struct basis {
	QFont font;
	qreal scale = 1;
	QFont given;

	// `now` at `to`. One that the program has given another size since is
	// begun from anew, at the scale there was.
	QFont scaled(const QFont &now, qreal to)
	{
		if (!same_size(now, given)) {
			font = now;
			scale = applied;
		}
		const QFont sized = qtkit_scaled_font(font, to / scale);
		given = now;
		if (sized.pointSizeF() > 0)
			given.setPointSizeF(sized.pointSizeF());
		else if (sized.pixelSize() > 0)
			given.setPixelSize(sized.pixelSize());
		return given;
	}
};

basis basis_of(const QFont &font)
{
	return { font, applied, font };
}

#ifdef Q_OS_ANDROID
// The size of Android's plain text at the usual scale, in the pixels Qt counts
// in, or 0 where it does not say: what the theme has written, and not what
// comes of it, which has the owner's scale in it.
qreal usual_size()
{
	const QJniObject context = QNativeInterface::QAndroidApplication::context();
	const QJniObject theme = context.isValid()
	    ? context.callObjectMethod("getTheme", "()Landroid/content/res/Resources$Theme;") : QJniObject();
	if (!theme.isValid())
		return 0;
	const jint style = QJniObject::getStaticField<jint>("android/R$attr", "textAppearance");
	const jint size = QJniObject::getStaticField<jint>("android/R$attr", "textSize");
	QJniEnvironment env;
	const jintArray wanted = env->NewIntArray(1);
	env->SetIntArrayRegion(wanted, 0, 1, &size);
	// As Qt's ExtractStyle.java asks for the font it calls the default.
	const QJniObject found = theme.callObjectMethod(
	    "obtainStyledAttributes", "(Landroid/util/AttributeSet;[III)Landroid/content/res/TypedArray;",
	    jobject(nullptr), wanted, style, jint(0));
	env->DeleteLocalRef(wanted);
	const QJniObject value("android/util/TypedValue");
	const bool said = found.isValid() && value.isValid() &&
	                  found.callMethod<jboolean>("getValue", "(ILandroid/util/TypedValue;)Z", jint(0), value.object());
	if (found.isValid())
		found.callMethod<void>("recycle");
	if (env.checkAndClearExceptions() || !said)
		return 0;
	constexpr jint dimension = 5, scaled = 2; // TypedValue's TYPE_DIMENSION and COMPLEX_UNIT_SP
	const jint data = value.getField<jint>("data");
	if (value.getField<jint>("type") != dimension || (data & 0xf) != scaled)
		return 0;
	return QJniObject::callStaticMethod<jfloat>("android/util/TypedValue", "complexToFloat", "(I)F", data);
}

// What the fonts Qt began with have of the owner's scale in them already. Qt
// reads Android's at the program's first start on a phone, as large as they
// are then, and keeps them in a file that does not say how large that was: an
// install at twice the size had it four times over (bbq-predictor,
// 2026-12-21). So its own font is held against what the theme has written.
qreal scale_in_fonts()
{
	const qreal usual = usual_size();
	const int size = QFontDatabase::systemFont(QFontDatabase::GeneralFont).pixelSize();
	if (usual > 0 && size <= 0) {
		// The file Qt keeps them in was not there or not whole, and what it
		// takes instead is a third larger than the rest of the phone.
		qCWarning(text_size_log, "Qt has none of Android's fonts; its own is made Android's usual %g pixels", usual);
		QFont font = QGuiApplication::font();
		font.setPixelSize(qRound(usual));
		QGuiApplication::setFont(font);
		return 1;
	}
	if (usual <= 0) {
		qCWarning(text_size_log, "Android's text is %g and Qt's %d pixels; Qt's is taken to be the usual size", usual, size);
		return 1;
	}
	// Qt drops what is over a whole pixel, so within one is the usual size.
	const qreal has = qAbs(size - usual) <= 1 ? 1 : size / usual;
	qCInfo(text_size_log, "Qt's text is %d pixels where Android's usual is %g: %g times its size from the start", size,
	       usual, has);
	return has;
}
#endif

#ifdef Q_OS_ANDROID
// On Android's own thread.
void text_changed(JNIEnv *, jclass, jfloat scale)
{
	const auto take = [scale] {
		if (!following)
			return;
		followed = scale;
		qtkit_set_text_scale(scale);
	};
	if (qApp)
		QMetaObject::invokeMethod(qApp, take, Qt::QueuedConnection);
}

// android/qtkit_activity.java, in the package by qtkit.pri.
void hear_changes()
{
	const char *const java_class = "org/qtproject/qt/android/qtkit_activity";
	const JNINativeMethod methods[] = { { "text_changed", "(F)V", reinterpret_cast<void *>(text_changed) } };
	QJniEnvironment env;
	const bool heard = env.registerNativeMethods(java_class, methods, 1) &&
	                   QJniObject::callStaticMethod<jboolean>(java_class, "watch_text", "()Z");
	if (env.checkAndClearExceptions() || !heard)
		qCWarning(text_size_log, "%s does not say when the text's size changes, being in no package made without "
		          "`make install` into it; it is read as the program comes to the front", java_class);
}
#endif

// Before the fonts are first looked at.
void begin()
{
	static bool begun = false;
	if (std::exchange(begun, true))
		return;
#ifdef Q_OS_ANDROID
	applied = scale_in_fonts();
	// Said to be the program's, or Qt reads it anew as the phone turns dark,
	// from the other file, with whatever scale that one has.
	// Not QApplication's, which forgets the classes' fonts.
	QGuiApplication::setFont(QGuiApplication::font());
#endif
}

struct carried {
	QPointer<QWidget> widget;
	QFont font;
};

}

Q_DECLARE_METATYPE(basis)

qreal qtkit_system_text_scale()
{
#ifdef Q_OS_ANDROID
	const QJniObject context = QNativeInterface::QAndroidApplication::context();
	const QJniObject resources =
	    context.isValid() ? context.callObjectMethod("getResources", "()Landroid/content/res/Resources;") : QJniObject();
	const QJniObject configuration =
	    resources.isValid() ? resources.callObjectMethod("getConfiguration", "()Landroid/content/res/Configuration;")
	                        : QJniObject();
	if (!configuration.isValid()) {
		qCWarning(text_size_log, "Android gave no configuration to read the text's size from; taken as the usual");
		return 1;
	}
	const qreal scale = configuration.getField<jfloat>("fontScale");
	return scale > 0 ? scale : 1;
#else
	return 1;
#endif
}

qreal qtkit_text_scale()
{
	begin();
	return applied;
}

void qtkit_keep_font_size(QWidget *widget, bool keep)
{
	widget->setProperty(keep_property, keep);
}

void qtkit_set_text_scale(qreal scale)
{
	begin();
	static basis all = basis_of(QApplication::font());
	static QHash<QByteArray, basis> own;

	// Android's own steps go from 0.8 to 2; a reading past these is a fault
	// of somebody's, and would leave a program nobody can use.
	scale = scale > 0 ? qBound(qreal(0.5), scale, qreal(3)) : 1;
	if (qFuzzyCompare(scale, applied))
		return;
	qCInfo(text_size_log, "the text goes from %g to %g times its usual size", applied, scale);

	// Read before any is set, since the application's font reaches widgets
	// and forgets the classes'.
	QList<carried> widgets;
	QList<QPointer<QWidget>> styled;
	for (QWidget *widget : QApplication::allWidgets()) {
		if (widget->property(keep_property).toBool())
			continue;
		if (widget->testAttribute(Qt::WA_SetFont)) {
			const QVariant kept = widget->property(basis_property);
			basis from = kept.isValid() ? kept.value<basis>() : basis_of(widget->font());
			widgets.append({ widget, from.scaled(widget->font(), scale) });
			widget->setProperty(basis_property, QVariant::fromValue(from));
		} else if (widget->testAttribute(Qt::WA_StyleSheet)) {
			styled << widget;
		}
	}
	const QFont font = QApplication::font();
	QList<QPair<QByteArray, QFont>> classes;
	for (const QByteArray &name : qtkit_font_classes()) {
		const QFont now = QApplication::font(name.constData());
		// Only one that differs: a class's font is kept over what a parent
		// was given, so one for every class would undo those.
		if (now == font)
			continue;
		if (!own.contains(name))
			own.insert(name, basis_of(now));
		classes.append({ name, own[name].scaled(now, scale) });
	}
	const QFont all_scaled = all.scaled(font, scale);
	applied = scale;

	QApplication::setFont(all_scaled);
	for (const auto &[name, its] : std::as_const(classes))
		QApplication::setFont(its, name.constData());
	for (const carried &each : std::as_const(widgets))
		if (each.widget)
			each.widget->setFont(each.font);
	// One with a style sheet takes its font as it is polished, and keeps it. One
	// may be gone by now: a parent made its rows anew as it was told of its font.
	for (const QPointer<QWidget> &widget : std::as_const(styled)) {
		if (!widget)
			continue;
		widget->style()->unpolish(widget);
		widget->style()->polish(widget);
		widget->updateGeometry();
		widget->update();
	}
}

void qtkit_follow_text_size(QApplication &application, bool follow)
{
	static bool connected = false;
	following = follow;
	followed = follow ? qtkit_system_text_scale() : 1;
	qtkit_set_text_scale(followed);
	if (connected)
		return;
	connected = true;
#ifdef Q_OS_ANDROID
	hear_changes();
#endif
	QObject::connect(&application, &QGuiApplication::applicationStateChanged, &application,
	                 [](Qt::ApplicationState state) {
		if (!following || state != Qt::ApplicationActive)
			return;
		// Only another: one that the program has set since stands until then.
		if (const qreal now = qtkit_system_text_scale(); !qFuzzyCompare(now, std::exchange(followed, now)))
			qtkit_set_text_scale(now);
	});
}
