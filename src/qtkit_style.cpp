// qtkit_style.cpp -- see include/qtkit/qtkit_style.h.

#include "qtkit/qtkit_style.h"

#include "qtkit/qtkit_contrast.h"

#include <QAbstractScrollArea>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QEvent>
#include <QHeaderView>
#include <QInputDevice>
#include <QLoggingCategory>
#include <QPainter>
#include <QPointer>
#include <QScopedValueRollback>
#include <QStyleFactory>
#include <QStyleOption>

#include <cmath>
#include <utility>

namespace {

Q_LOGGING_CATEGORY(style_log, "qtkit.style", QtInfoMsg)

int finger_said = -1;
bool touch_asked = false;

// What a button that is on is filled with: away from its own colour, in the
// direction with the room, until the two are told apart without looking. Not
// the highlight, which is the desktop's and may be anything beside it.
QColor held_fill(const QColor &button, const QColor &words)
{
	// Two grounds beside each other, not a word on one: less than text needs.
	constexpr double wanted = 1.6;
	constexpr double for_words = 4.5;
	// Fusion draws a button lighter than the palette says, so a fill that
	// clears the palette's colour alone had not cleared the one beside it.
	const QColor drawn = button.lighter(133);
	const auto moved = [&](bool lighter) {
		// Black times anything is black.
		QColor fill = lighter && button.value() < 16 ? QColor(16, 16, 16) : button;
		for (int step = 0; step < 96; ++step) {
			if (qtkit_contrast(fill, button) >= wanted && qtkit_contrast(fill, drawn) >= wanted)
				break;
			fill = lighter ? fill.lighter(105) : fill.darker(105);
		}
		return fill;
	};
	const bool lighter = qtkit_contrast(button, Qt::white) > qtkit_contrast(button, Qt::black);
	const QColor fill = moved(lighter);
	if (qtkit_contrast(fill, words) >= for_words)
		return fill;
	// On a mid-grey the further way may be towards the words.
	const QColor other = moved(!lighter);
	return qtkit_contrast(other, words) > qtkit_contrast(fill, words) ? other : fill;
}

// Qt's own blue, where no desktop has named one, has white on it at 3.7 to 1,
// and in Qt's dark palette a grey at 3.2; darker, each at 4.6. Nobody chose it.
void darken_blue(QPalette &palette)
{
	for (QPalette::ColorGroup group : { QPalette::Active, QPalette::Inactive })
		if (palette.color(group, QPalette::Highlight) == QColor(0x30, 0x8c, 0xc6)) {
			const QColor words = palette.color(group, QPalette::HighlightedText);
			if (words == Qt::white)
				palette.setColor(group, QPalette::Highlight, QColor(0x2a, 0x7b, 0xae));
			else if (words == QColor(240, 240, 240))
				palette.setColor(group, QPalette::Highlight, QColor(0x27, 0x72, 0xa1));
		}
}

// An option drawn as though never focused nor under a pointer, and handed
// back as it came. A tap leaves both behind on a button, with no key or
// mouse to move them on: Send stood framed after every message.
struct untouched {
	QStyleOption *option;
	QStyle::State had;
	untouched(const QStyleOption *given, bool strip)
	    : option(const_cast<QStyleOption *>(given)),
	      had(strip && given ? given->state & (QStyle::State_HasFocus | QStyle::State_MouseOver)
	                         : QStyle::State(QStyle::State_None))
	{
		if (had)
			option->state &= ~had;
	}
	~untouched()
	{
		if (had)
			option->state |= had;
	}
	untouched(const untouched &) = delete;
	untouched &operator=(const untouched &) = delete;
};

}

void qtkit_set_touch(bool on)
{
	const bool before = qtkit_touch();
	touch_asked = on;
	if (on && !qtkit_finger())
		qCDebug(style_log, "a finger's sizes asked for, and there is no finger: a mouse's are kept");
	if (before == qtkit_touch())
		return;
	// A button keeps the size it worked out until its style changes.
	for (QWidget *widget : QApplication::allWidgets()) {
		QEvent changed(QEvent::StyleChange);
		QCoreApplication::sendEvent(widget, &changed);
		widget->updateGeometry();
	}
}

bool qtkit_touch()
{
	return touch_asked && qtkit_finger();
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
	// Kept, as the application's style is one of Qt's over it once the
	// application has a style sheet; gone with whatever is put in its place.
	static QPointer<qtkit_style> ours;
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
	ours = new qtkit_style(name);
	application.setStyle(ours);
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
	case PM_IndicatorWidth:
	case PM_IndicatorHeight:
	case PM_ExclusiveIndicatorWidth:
	case PM_ExclusiveIndicatorHeight: {
		// A style's box is of one size, and whoever has the text at twice the
		// size could not see whether it was ticked.
		const int text = option   ? option->fontMetrics.height()
		                 : widget ? widget->fontMetrics().height()
		                          : QFontMetrics(QApplication::font()).height();
		return qMax(QProxyStyle::pixelMetric(metric, option, widget), text * 3 / 4);
	}
	case PM_HeaderDefaultSectionSizeVertical:
		// The header asks this for rows nobody has sized, and works its
		// minimum out from its font, so a row fits its text at any size.
		if (const QHeaderView *rows = qobject_cast<const QHeaderView *>(widget);
		    rows && !qtkit_finger())
			return rows->minimumSectionSize();
		if (qtkit_touch())
			return qMax(k_target, QProxyStyle::pixelMetric(metric, option, widget));
		break;
	case PM_ScrollBarSliderMin:
		// The handle of a long list, or there is nothing to take hold of.
		if (qtkit_touch())
			return qMax(k_target, QProxyStyle::pixelMetric(metric, option, widget));
		break;
	case PM_TabBarScrollButtonWidth:
		// The arrows of a row with more tabs than it has room for.
		if (qtkit_touch())
			return qMax(k_target, QProxyStyle::pixelMetric(metric, option, widget));
		break;
	case PM_ScrollBarExtent:
		if (qtkit_touch())
			return qMax(k_bar, QProxyStyle::pixelMetric(metric, option, widget));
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
	const bool pressed = element == PE_PanelButtonCommand || element == PE_PanelButtonTool ||
	                     element == PE_PanelButtonBevel;
	if (qtkit_touch() && element == PE_FrameFocusRect)
		return;
	const untouched as_it_was(option, qtkit_touch() && (pressed || element == PE_PanelItemViewItem));
	QProxyStyle::drawPrimitive(element, option, painter, widget);
	if (pressed && element != PE_PanelButtonBevel && (option->state & (State_On | State_Sunken)) &&
	    m_base == QLatin1String("fusion")) {
		// Over what the style drew, its edge left: under it the style paints
		// its own panel on top and nothing is seen to change.
		const QRect inner = option->rect.adjusted(1, 1, -1, -1);
		if (!inner.isEmpty())
			painter->fillRect(inner, held_fill(option->palette.color(QPalette::Button), option->palette.color(QPalette::ButtonText)));
		return;
	}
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

// Where a list's tick box is, for a press alone: drawn, it is as it was.
QRect qtkit_style::subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget) const
{
	const QRect rect = QProxyStyle::subElementRect(element, option, widget);
	if (element != SE_ItemViewItemCheckIndicator || m_drawing_row || !qtkit_touch() || !option || !rect.isValid())
		return rect;
	// A style sheet over this one asks as it draws, before it has us draw, and
	// leaves the words out of what it is told.
	const QAbstractScrollArea *view = qobject_cast<const QAbstractScrollArea *>(widget);
	if (view && view->viewport()->testAttribute(Qt::WA_WState_InPaintEvent))
		return rect;
	const QRect row = option->rect;
	const QPoint middle = rect.center();
	QRect target(0, row.top(), k_target, row.height());
	// From the row's edge where it is beside that.
	if (rect.right() - row.left() < k_target)
		target.moveLeft(row.left());
	else if (row.right() - rect.left() < k_target)
		target.moveRight(row.right());
	else
		target.moveCenter(QPoint(middle.x(), row.center().y()));
	return target.intersected(row);
}

void qtkit_style::drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
                              const QWidget *widget) const
{
	const bool pressed = element == CE_PushButton || element == CE_PushButtonBevel ||
	                     element == CE_PushButtonLabel || element == CE_ItemViewItem ||
	                     element == CE_ToolButtonLabel || element == CE_CheckBox ||
	                     element == CE_RadioButton;
	const untouched as_it_was(option, qtkit_touch() && pressed);
	const QScopedValueRollback<bool> drawing(m_drawing_row, m_drawing_row || element == CE_ItemViewItem);
	if (const auto *item = qstyleoption_cast<const QStyleOptionViewItem *>(option);
	    item && element == CE_ItemViewItem && !(item->state & State_Enabled)) {
		QStyleOptionViewItem mended = *item;
		mend_disabled_text(mended.palette);
		QProxyStyle::drawControl(element, &mended, painter, widget);
		return;
	}
	QProxyStyle::drawControl(element, option, painter, widget);
}

void qtkit_style::drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
                                     QPainter *painter, const QWidget *widget) const
{
	const untouched as_it_was(option, qtkit_touch() && control == CC_ToolButton);
	QProxyStyle::drawComplexControl(control, option, painter, widget);
}

// A kind of widget may have a palette of its own from the platform, which
// polish() is not given.
void qtkit_style::drawItemText(QPainter *painter, const QRect &rect, int flags, const QPalette &palette,
                               bool enabled, const QString &text, QPalette::ColorRole role) const
{
	if (enabled) {
		QProxyStyle::drawItemText(painter, rect, flags, palette, enabled, text, role);
		return;
	}
	QPalette mended = palette;
	mend_disabled_text(mended);
	QProxyStyle::drawItemText(painter, rect, flags, mended, enabled, text, role);
}

QSize qtkit_style::sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size,
                                    const QWidget *widget) const
{
	QSize wanted = QProxyStyle::sizeFromContents(type, option, size, widget);
	if (type == CT_MenuItem && option && qtkit_finger()) {
		// The width a menu asks for and the one it cuts its words to differ
		// by some pixels at a phone's scale: "Something Go...hrough Here".
		wanted.rwidth() += 2 * option->fontMetrics.averageCharWidth();
	}
	if (!qtkit_touch())
		return wanted;
	switch (type) {
	case CT_MenuItem:
		// A line between items is not pressed; at 48 it was a hole.
		if (const auto *item = qstyleoption_cast<const QStyleOptionMenuItem *>(option);
		    item && item->menuItemType == QStyleOptionMenuItem::Separator)
			break;
		wanted.setHeight(qMax(wanted.height(), k_target));
		break;
	case CT_Slider:
		// Only across the way it is dragged.
		if (const auto *slider = qstyleoption_cast<const QStyleOptionSlider *>(option);
		    slider && slider->orientation == Qt::Vertical) {
			wanted.setWidth(qMax(wanted.width(), k_target));
			break;
		}
		wanted.setHeight(qMax(wanted.height(), k_target));
		break;
	case CT_LineEdit:
		// The line in a spin box or a combo box is no target of its own, and
		// the box is sized round it.
		if (widget && (qobject_cast<const QAbstractSpinBox *>(widget->parentWidget()) ||
		               qobject_cast<const QComboBox *>(widget->parentWidget())))
			break;
		wanted.setHeight(qMax(wanted.height(), k_target));
		break;
	case CT_PushButton:
	case CT_ToolButton:
	case CT_ComboBox:
	case CT_SpinBox:
	case CT_CheckBox:
	case CT_RadioButton:
	case CT_TabBarTab:
	case CT_ItemViewItem:
		wanted.setHeight(qMax(wanted.height(), k_target));
		break;
	default:
		break;
	}
	return wanted;
}

QPixmap qtkit_style::generatedIconPixmap(QIcon::Mode mode, const QPixmap &pixmap,
                                         const QStyleOption *option) const
{
	if (mode != QIcon::Disabled || pixmap.isNull())
		return QProxyStyle::generatedIconPixmap(mode, pixmap, option);
	// Towards the ground it is on, half as far as Qt goes: grey already says
	// it cannot be pressed, and the rest of the way took its shape with it.
	constexpr double fade = 0.20;
	const QPalette palette = option ? option->palette : QApplication::palette();
	const double ground = qGray(palette.color(QPalette::Window).rgb());
	QImage image = pixmap.toImage().convertToFormat(QImage::Format_ARGB32);
	for (int y = 0; y < image.height(); ++y) {
		QRgb *line = reinterpret_cast<QRgb *>(image.scanLine(y));
		for (int x = 0; x < image.width(); ++x) {
			const int alpha = qAlpha(line[x]);
			if (!alpha)
				continue;
			const double grey = qGray(line[x]);
			const int faded = qBound(0, int(grey + (ground - grey) * fade), 255);
			line[x] = qRgba(faded, faded, faded, alpha);
		}
	}
	QPixmap made = QPixmap::fromImage(image);
	made.setDevicePixelRatio(pixmap.devicePixelRatio());
	return made;
}

void qtkit_style::mend_highlighted_text(QPalette &palette)
{
	for (QPalette::ColorGroup group : { QPalette::Active, QPalette::Inactive, QPalette::Disabled }) {
		const QColor ground = palette.color(group, QPalette::Highlight);
		if (qtkit_contrast(palette.color(group, QPalette::HighlightedText), ground) >= 4.5)
			continue;
		palette.setColor(group, QPalette::HighlightedText,
		                 qtkit_contrast(Qt::white, ground) >= qtkit_contrast(Qt::black, ground) ? Qt::white : Qt::black);
	}
}

void qtkit_style::mend_placeholder(QPalette &palette)
{
	for (QPalette::ColorGroup group : { QPalette::Active, QPalette::Inactive, QPalette::Disabled }) {
		const QColor ground = palette.color(group, QPalette::Base);
		const QColor hint = palette.color(group, QPalette::PlaceholderText);
		// As it is seen, its ground showing through it.
		const auto over = [&hint](double of, double under) {
			return under + (of - under) * hint.alphaF();
		};
		const QColor seen = QColor::fromRgbF(float(over(hint.redF(), ground.redF())),
		                                     float(over(hint.greenF(), ground.greenF())),
		                                     float(over(hint.blueF(), ground.blueF())));
		if (qtkit_contrast(seen, ground) >= 2.0)
			continue;
		QColor half = palette.color(group, QPalette::Text);
		half.setAlpha(128);
		palette.setColor(group, QPalette::PlaceholderText, half);
	}
}

void qtkit_style::mend_disabled_text(QPalette &palette)
{
	constexpr std::pair<QPalette::ColorRole, QPalette::ColorRole> on[] = {
		{ QPalette::WindowText, QPalette::Window },
		{ QPalette::Text, QPalette::Base },
		{ QPalette::ButtonText, QPalette::Button },
	};
	for (const auto &[words, ground] : on) {
		const QColor lit = palette.color(QPalette::Active, words), under = palette.color(QPalette::Active, ground);
		if (palette.color(QPalette::Disabled, words) != lit)
			continue;
		const auto mix = [](int a, int b) { return (a * 45 + b * 55) / 100; };
		palette.setColor(QPalette::Disabled, words,
		                 QColor(mix(lit.red(), under.red()), mix(lit.green(), under.green()),
		                        mix(lit.blue(), under.blue())));
	}
}

// Where a program takes the style's palette as its own, as qtkit_theme does,
// polish() is not asked.
QPalette qtkit_style::standardPalette() const
{
	QPalette palette = QProxyStyle::standardPalette();
	darken_blue(palette);
	return palette;
}

void qtkit_style::polish(QPalette &palette)
{
	QProxyStyle::polish(palette);
	mend_placeholder(palette);
	mend_disabled_text(palette);
	darken_blue(palette);
#ifdef Q_OS_ANDROID
	mend_highlighted_text(palette);
#endif
}
