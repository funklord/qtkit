// qtkit_style.cpp -- see include/qtkit/qtkit_style.h.

#include "qtkit/qtkit_style.h"

#include <QApplication>
#include <QEvent>
#include <QHeaderView>
#include <QInputDevice>
#include <QLoggingCategory>
#include <QPainter>
#include <QStyleFactory>
#include <QStyleOption>

namespace {

Q_LOGGING_CATEGORY(style_log, "qtkit.style", QtInfoMsg)

int finger_said = -1;

}

bool qtkit_finger()
{
	if (finger_said >= 0)
		return finger_said == 1;
#ifdef Q_OS_ANDROID
	return true;
#else
	for (const QInputDevice *device : QInputDevice::devices())
		if (device->type() == QInputDevice::DeviceType::TouchScreen)
			return true;
	return false;
#endif
}

void qtkit_set_finger(int there)
{
	finger_said = there;
}

qtkit_style::qtkit_style(const QString &base) : QProxyStyle(base), m_base(base.toLower()) {}

bool qtkit_style::install(QApplication &application, const QString &base)
{
	const qtkit_style *ours = dynamic_cast<qtkit_style *>(application.style());
	if (ours && (base.isEmpty() || ours->m_base == base.toLower()))
		return true;
	const QString name = base.isEmpty() ? application.style()->name() : base;
	// Asked first: a proxy over a name nothing makes takes the platform's
	// style instead, and says nothing.
	if (!QStyleFactory::keys().contains(name, Qt::CaseInsensitive)) {
		qCDebug(style_log, "no style can be made by the name \"%s\"; the application's %s is left as it is",
		        qPrintable(name), application.style()->metaObject()->className());
		return false;
	}
	application.setStyle(new qtkit_style(name));
	qCDebug(style_log, "qtkit's style put over %s; %s", qPrintable(name),
	        qtkit_finger() ? "there is a finger, so gaps and rows are the style's own"
	                       : "no finger, so gaps are 4 px and table rows their text's height");
	return true;
}

int qtkit_style::pixelMetric(PixelMetric metric, const QStyleOption *option,
                             const QWidget *widget) const
{
	switch (metric) {
	case PM_LayoutLeftMargin:
	case PM_LayoutTopMargin:
	case PM_LayoutRightMargin:
	case PM_LayoutBottomMargin:
	case PM_LayoutHorizontalSpacing:
	case PM_LayoutVerticalSpacing:
		if (!qtkit_finger())
			return k_gap;
		break;
	case PM_HeaderDefaultSectionSizeVertical:
		// The header asks this for rows nobody has sized, and works its
		// minimum out from its font, so a row fits its text at any size.
		if (const QHeaderView *rows = qobject_cast<const QHeaderView *>(widget);
		    rows && !qtkit_finger())
			return rows->minimumSectionSize();
		break;
	default:
		break;
	}
	return QProxyStyle::pixelMetric(metric, option, widget);
}

int qtkit_style::layoutSpacing(QSizePolicy::ControlType a, QSizePolicy::ControlType b,
                               Qt::Orientation orientation, const QStyleOption *option,
                               const QWidget *widget) const
{
	return qtkit_finger() ? QProxyStyle::layoutSpacing(a, b, orientation, option, widget) : k_gap;
}

void qtkit_style::polish(QWidget *widget)
{
	QProxyStyle::polish(widget);
	if (const QHeaderView *rows = qobject_cast<QHeaderView *>(widget);
	    rows && rows->orientation() == Qt::Vertical)
		widget->installEventFilter(this);
}

void qtkit_style::unpolish(QWidget *widget)
{
	if (qobject_cast<QHeaderView *>(widget))
		widget->removeEventFilter(this);
	QProxyStyle::unpolish(widget);
}

bool qtkit_style::eventFilter(QObject *watched, QEvent *event)
{
	// The header reads its row height when it is made and when its style
	// changes, never when its font does: at Qt's 30 pixels a larger font
	// mostly fits all the same, and in a row of the old text's height it
	// would be cut.
	if (event->type() == QEvent::FontChange) {
		QEvent again(QEvent::StyleChange);
		QCoreApplication::sendEvent(watched, &again);
	}
	return QProxyStyle::eventFilter(watched, event);
}

void qtkit_style::drawPrimitive(PrimitiveElement element, const QStyleOption *option,
                                QPainter *painter, const QWidget *widget) const
{
	QProxyStyle::drawPrimitive(element, option, painter, widget);
	const bool round = element == PE_IndicatorRadioButton;
	if (!round && element != PE_IndicatorCheckBox && element != PE_IndicatorItemViewItemCheck)
		return;
	// Another style draws its own box, perhaps of another shape.
	if (m_base != QLatin1String("fusion"))
		return;
	const QColor ground = option->palette.color(QPalette::Base);
	const QColor text = option->palette.color(QPalette::Text);
	if (ground.lightness() >= text.lightness())
		return;
	// Halfway to the text, and a third where it cannot be changed.
	const int part = option->state & State_Enabled ? 50 : 30;
	const auto mix = [part](int from, int to) { return from + (to - from) * part / 100; };
	painter->save();
	painter->setPen(QColor(mix(ground.red(), text.red()), mix(ground.green(), text.green()),
	                       mix(ground.blue(), text.blue())));
	painter->setBrush(Qt::NoBrush);
	const QRect box = option->rect.adjusted(0, 0, -1, -1);
	if (round) {
		painter->setRenderHint(QPainter::Antialiasing);
		painter->drawEllipse(box);
	} else {
		painter->drawRect(box);
	}
	painter->restore();
}
