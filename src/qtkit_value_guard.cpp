// qtkit_value_guard.cpp -- see include/qtkit/qtkit_value_guard.h.

#include "qtkit/qtkit_value_guard.h"

#include <QAbstractSlider>
#include <QAbstractSpinBox>
#include <QAccessible>
#include <QAccessibleWidget>
#include <QCoreApplication>
#include <QEvent>
#include <QLoggingCategory>
#include <QProgressBar>

#ifdef Q_OS_ANDROID
#include <QtCore/private/qjnihelpers_p.h>
#endif

namespace {

Q_LOGGING_CATEGORY(value_log, "qtkit.value", QtInfoMsg)

bool told = true;

// A control with no value of its own to ask for: it is in words, and among
// those that describe it, as Android is told a value in words only of a
// control with no name.
class without_value : public QAccessibleWidget {
public:
	using QAccessibleWidget::QAccessibleWidget;

	QString text(QAccessible::Text what) const override
	{
		const QString its = QAccessibleWidget::text(what);
		if (what == QAccessible::Value)
			return value();
		if (what != QAccessible::Description || QAccessibleWidget::text(QAccessible::Name).isEmpty())
			return its;
		const QString far = value();
		return its.isEmpty() || far.isEmpty() ? its + far : its + QStringLiteral(", ") + far;
	}

private:
	QString value() const
	{
		if (const auto *box = qobject_cast<const QAbstractSpinBox *>(widget()))
			return box->text();
		if (const auto *bar = qobject_cast<const QProgressBar *>(widget()))
			return bar->text();
		// How far a list is scrolled is a number of pixels, and says nothing.
		if (const auto *slider = qobject_cast<const QAbstractSlider *>(widget()); slider && role() != QAccessible::ScrollBar)
			return QString::number(slider->value());
		return QString();
	}
};

// By the classes Qt has an answer for, so that a program's own for a control
// of its own is asked first.
QAccessibleInterface *tell(const QString &name, QObject *object)
{
	QWidget *widget = qobject_cast<QWidget *>(object);
	if (told || !widget)
		return nullptr;
	if (name == QLatin1String("QScrollBar"))
		return new without_value(widget, QAccessible::ScrollBar);
	if (name == QLatin1String("QDial"))
		return new without_value(widget, QAccessible::Dial);
	if (name == QLatin1String("QSlider") || name == QLatin1String("QAbstractSlider"))
		return new without_value(widget, QAccessible::Slider);
	if (name == QLatin1String("QSpinBox") || name == QLatin1String("QDoubleSpinBox") ||
	    name == QLatin1String("QAbstractSpinBox"))
		return new without_value(widget, QAccessible::SpinBox);
	if (name == QLatin1String("QProgressBar"))
		return new without_value(widget, QAccessible::ProgressBar);
	return nullptr;
}

#ifdef Q_OS_ANDROID
// Installed after Qt's own, which is asked first otherwise and is there once
// there is a widget; as qtkit_sheet.cpp does for its own.
class value_teller : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *) override
	{
		if (watched->isWidgetType()) {
			QCoreApplication::instance()->removeEventFilter(this);
			deleteLater();
			qtkit_set_values_told(false);
		}
		return false;
	}
};

void keep_values()
{
	constexpr int android_11 = 30;
	const int android = QtAndroidPrivate::androidSdkVersion();
	if (android >= android_11)
		return;
	qCInfo(value_log, "Android's API %d cannot be told a control's value by Qt without ending the program; a screen "
	       "reader gets it in words", android);
	QCoreApplication *application = QCoreApplication::instance();
	application->installEventFilter(new value_teller(application));
}
Q_COREAPP_STARTUP_FUNCTION(keep_values)
#endif

}

bool qtkit_values_told()
{
	return told;
}

void qtkit_set_values_told(bool now)
{
	told = now;
	if (!told)
		QAccessible::installFactory(tell);
}
