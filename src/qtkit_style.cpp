// qtkit_style.cpp -- see include/qtkit/qtkit_style.h.

#include "qtkit/qtkit_style.h"

#include "qtkit/qtkit_contrast.h"

#include <QAbstractScrollArea>
#include <QAbstractSpinBox>
#include <QApplication>
#include <QComboBox>
#include <QDateTimeEdit>
#include <QEvent>
#include <QHeaderView>
#include <QInputDevice>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QPainter>
#include <QPixmapCache>
#include <QPointer>
#include <QScopedValueRollback>
#include <QScopeGuard>
#include <QStyleFactory>
#include <QStyleOption>
#include <QTabBar>
#include <QToolButton>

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

// A button that shows an icon or a single sign and no words, 24 wide, of which
// the program has said no width: one it made narrow has a row it is to fit in.
bool is_one_sign(const QStyleOption *option, const QWidget *widget)
{
	if (!widget || widget->minimumWidth() > 0)
		return false;
	QString text;
	bool pictured = false;
	if (const auto *tool = qstyleoption_cast<const QStyleOptionToolButton *>(option)) {
		pictured = !tool->icon.isNull() || tool->features.testFlag(QStyleOptionToolButton::Arrow);
		if (!pictured || tool->toolButtonStyle != Qt::ToolButtonIconOnly)
			text = tool->text;
	} else if (const auto *push = qstyleoption_cast<const QStyleOptionButton *>(option)) {
		pictured = !push->icon.isNull();
		text = push->text;
	}
	text.remove(QLatin1Char('&'));
	// The mark after a sign that has it drawn in colours is none of its own.
	text.remove(QChar(0xfe0f));
	return text.isEmpty() ? pictured : text.toUcs4().size() == 1;
}

// What a number or a word keeps of its field beside what is pressed there.
int room_for_words(const QStyleOption *option)
{
	return option->fontMetrics.horizontalAdvance(QStringLiteral("00000")) + 8;
}

// The field a calendar has for its year: with steps of 48 it lay over the arrow
// that turns to the next month, which was not to be hit.
bool is_calendars_year(const QWidget *widget)
{
	return widget && widget->objectName() == QLatin1String("qt_calendar_yearedit");
}

// `part` made `wide`, from the edge of the field it is at.
QRect widened(QRect part, int wide, const QRect &field)
{
	if (part.center().x() > field.center().x())
		part.setLeft(part.right() + 1 - wide);
	else
		part.setRight(part.left() - 1 + wide);
	return part;
}

// Drawn and not only asked how large its parts are: Qt asks both the same way.
bool icon_is_drawn(const QWidget *field)
{
	for (const QToolButton *button : field->findChildren<QToolButton *>(Qt::FindDirectChildrenOnly))
		if (button->testAttribute(Qt::WA_WState_InPaintEvent))
			return true;
	return false;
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
	// Fusion keeps its picture of a list to write in by its size, and drew the
	// arrow as it had been.
	QPixmapCache::clear();
	// Some are made anew by a program as it hears of it.
	QList<QPointer<QWidget>> all;
	for (QWidget *widget : QApplication::allWidgets())
		all << widget;
	for (const QPointer<QWidget> &widget : std::as_const(all)) {
		if (!widget)
			continue;
		// A tab's cross is given its size once, as it is made.
		if (const QTabBar *tabs = qobject_cast<const QTabBar *>(widget->parentWidget());
		    tabs && widget->inherits("CloseButton"))
			widget->resize(widget->sizeHint());
		QEvent changed(QEvent::StyleChange);
		QCoreApplication::sendEvent(widget, &changed);
		if (widget)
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
	// With a style sheet the application's style is one of Qt's that has no name,
	// over the one asked for here.
	const QString sheet = application.styleSheet();
	const bool under = base.isEmpty() && !sheet.isEmpty();
	if (under)
		application.setStyleSheet(QString());
	const auto put_back = qScopeGuard([&] {
		if (under)
			application.setStyleSheet(sheet);
	});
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
	// The platform's own for a class were given before there was this style to
	// mend them. Not one that is mended or there is none of, or it was pinned.
	for (const char *name_of_class : { "QLineEdit", "QTextEdit" }) {
		const QPalette its = QApplication::palette(name_of_class);
		QPalette mended = its;
		mend_placeholder(mended);
		if (mended != its)
			QApplication::setPalette(its, name_of_class);
	}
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
	case PM_SplitterWidth:
		if (qtkit_touch())
			return qMax(k_handle, QProxyStyle::pixelMetric(metric, option, widget));
		break;
	case PM_TabCloseIndicatorWidth:
	case PM_TabCloseIndicatorHeight:
		// Not as tall as its tab, which is made taller round it.
		if (qtkit_touch())
			return qMax(metric == PM_TabCloseIndicatorWidth ? k_target : k_target - 10,
			            QProxyStyle::pixelMetric(metric, option, widget));
		break;
	case PM_MenuButtonIndicator:
		// Of a button with a menu beside what it does: the arrow is pressed by
		// itself. Any other opens its menu wherever it is pressed.
		if (const QToolButton *button = qobject_cast<const QToolButton *>(widget);
		    button && button->popupMode() == QToolButton::MenuButtonPopup && qtkit_touch())
			return qMax(k_target, QProxyStyle::pixelMetric(metric, option, widget));
		break;
	case PM_LineEditIconSize:
		// Qt makes the button that empties a field 6 wider than its icon. In a
		// field with no room for both, the words have it.
		if (widget && qtkit_touch() && widget->width() >= 3 * k_target && !icon_is_drawn(widget))
			return qMax(k_target - 6, QProxyStyle::pixelMetric(metric, option, widget));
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
	const auto *number = qstyleoption_cast<const QStyleOptionSpinBox *>(option);
	if (control != CC_SpinBox || !number || !step_width(option, widget)) {
		QProxyStyle::drawComplexControl(control, option, painter, widget);
		return;
	}
	QStyleOptionSpinBox field = *number;
	field.subControls &= ~(SC_SpinBoxUp | SC_SpinBoxDown);
	field.buttonSymbols = QAbstractSpinBox::NoButtons;
	QProxyStyle::drawComplexControl(control, &field, painter, widget);
	painter->save();
	painter->setRenderHint(QPainter::Antialiasing, false);
	for (const bool up : { false, true }) {
		const SubControl part = up ? SC_SpinBoxUp : SC_SpinBoxDown;
		if (!(number->subControls & part))
			continue;
		const QRect inner = subControlRect(control, option, part, widget).adjusted(0, 2, -2, -2);
		const bool can = (number->state & State_Enabled) &&
		                 (number->stepEnabled & (up ? QAbstractSpinBox::StepUpEnabled : QAbstractSpinBox::StepDownEnabled));
		const QColor ground = number->palette.color(QPalette::Base);
		const QColor text = number->palette.color(can ? QPalette::Active : QPalette::Disabled, QPalette::Text);
		if (can && (number->state & State_Sunken) && (number->activeSubControls & part))
			painter->fillRect(inner, held_fill(ground, text));
		// As the desktop's older number fields have them, GTK's: beside each
		// other two arrows would say left and right.
		const int arm = qBound(3, inner.width() / 7, 7);
		const QPoint middle = inner.center();
		painter->fillRect(QRect(middle.x() - arm, middle.y(), 2 * arm + 1, 2), text);
		if (up)
			painter->fillRect(QRect(middle.x(), middle.y() - arm, 2, 2 * arm + 1), text);
		const bool from_the_left = number->direction == Qt::LeftToRight;
		QColor line = text;
		line.setAlpha(60);
		painter->fillRect(QRect(from_the_left ? inner.left() : inner.right(), inner.top() + 4, 1, inner.height() - 8), line);
	}
	painter->restore();
}

int qtkit_style::step_width(const QStyleOptionComplex *option, const QWidget *widget) const
{
	const auto *number = qstyleoption_cast<const QStyleOptionSpinBox *>(option);
	if (!qtkit_touch() || !number || number->buttonSymbols == QAbstractSpinBox::NoButtons || is_calendars_year(widget))
		return 0;
	// What it says now has room too, where the program gave it a width.
	int words = room_for_words(option);
	if (const QAbstractSpinBox *field = qobject_cast<const QAbstractSpinBox *>(widget))
		words = qMax(words, option->fontMetrics.horizontalAdvance(field->text()) + 12);
	const int wide = qMin(k_target, (number->rect.width() - words) / 2);
	const int usual = QProxyStyle::subControlRect(CC_SpinBox, option, SC_SpinBoxUp, widget).width();
	if (wide <= usual)
		return 0;
	// A style sheet with a border or a padding for it places the parts itself,
	// and Qt 6.8 takes one step's width from the line and not both: the line lay
	// over the minus. Then they are over each other, as Qt has them.
	static bool asking = false;
	if (widget && !asking && widget->style() != this && widget->style()->inherits("QStyleSheetStyle")) {
		asking = true;
		const QRect line = widget->style()->subControlRect(CC_SpinBox, option, SC_SpinBoxEditField, widget);
		const QRect minus = widget->style()->subControlRect(CC_SpinBox, option, SC_SpinBoxDown, widget);
		asking = false;
		if (line.intersected(minus).width() > 4)
			return 0;
	}
	return wide;
}

int qtkit_style::arrow_width(const QStyleOptionComplex *option, const QWidget *widget) const
{
	const auto *choice = qstyleoption_cast<const QStyleOptionComboBox *>(option);
	// One that cannot be written in opens wherever it is pressed.
	if (!qtkit_touch() || !choice || !choice->editable)
		return 0;
	const int wide = qMin(k_target, choice->rect.width() - room_for_words(option));
	const int usual = QProxyStyle::subControlRect(CC_ComboBox, option, SC_ComboBoxArrow, widget).width();
	return wide > usual ? wide : 0;
}

QRect qtkit_style::subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl part,
                                  const QWidget *widget) const
{
	const QRect usual = QProxyStyle::subControlRect(control, option, part, widget);
	if (control == CC_SpinBox && (part == SC_SpinBoxUp || part == SC_SpinBoxDown || part == SC_SpinBoxEditField)) {
		const int wide = step_width(option, widget);
		if (!wide)
			return usual;
		const QRect all = option->rect;
		QRect asked(all.right() + 1 - wide, all.top(), wide, all.height());
		if (part == SC_SpinBoxDown)
			asked.translate(-wide, 0);
		if (part == SC_SpinBoxEditField) {
			const int edge = usual.top() - all.top();
			asked = QRect(all.left() + edge, usual.top(), all.width() - 2 * wide - edge, usual.height());
		}
		return visualRect(option->direction, all, asked);
	}
	if (control == CC_ComboBox && (part == SC_ComboBoxArrow || part == SC_ComboBoxEditField)) {
		const int wide = arrow_width(option, widget);
		if (!wide)
			return usual;
		const QRect arrow = QProxyStyle::subControlRect(control, option, SC_ComboBoxArrow, widget);
		const QRect larger = widened(arrow, wide, option->rect);
		if (part == SC_ComboBoxArrow)
			return larger;
		return usual.adjusted(qMax(0, larger.right() + 1 - usual.left()) * (larger.left() < usual.left()), 0,
		                      qMin(0, larger.left() - 1 - usual.right()) * (larger.left() > usual.left()), 0);
	}
	return usual;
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
	case CT_HeaderSection:
		// One that sorts its list is pressed; one that names a column is not.
		if (const QHeaderView *header = qobject_cast<const QHeaderView *>(widget);
		    header && header->orientation() == Qt::Horizontal && header->sectionsClickable() && header->isSortIndicatorShown())
			wanted.setHeight(qMax(wanted.height(), k_target));
		break;
	case CT_ScrollBar:
		// A list is at the least as high as its bar would be, so one of a single
		// row was 110 high, and a page of them higher than the phone. Its handle is
		// long where there is room for it.
		if (const auto *bar = qstyleoption_cast<const QStyleOptionSlider *>(option)) {
			const int length = 2 * QProxyStyle::pixelMetric(PM_ScrollBarExtent, option, widget) +
			                   QProxyStyle::pixelMetric(PM_ScrollBarSliderMin, option, widget);
			if (bar->orientation == Qt::Vertical)
				wanted.setHeight(qMin(wanted.height(), length));
			else
				wanted.setWidth(qMin(wanted.width(), length));
		}
		break;
	case CT_SpinBox:
		if (const auto *number = qstyleoption_cast<const QStyleOptionSpinBox *>(option);
		    number && number->buttonSymbols != QAbstractSpinBox::NoButtons && !is_calendars_year(widget))
			wanted.setWidth(qMax(wanted.width(), room_for_words(option)) + 2 * k_target);
		wanted.setHeight(qMax(wanted.height(), k_target));
		break;
	case CT_ComboBox:
		// A date with a calendar asks as a list that is not written in, and is
		// drawn as one that is.
		if (const auto *choice = qstyleoption_cast<const QStyleOptionComboBox *>(option);
		    choice && (choice->editable || qobject_cast<const QDateTimeEdit *>(widget)))
			wanted.rwidth() += k_target;
		wanted.setHeight(qMax(wanted.height(), k_target));
		break;
	case CT_ToolButton:
	case CT_PushButton:
		if (is_one_sign(option, widget))
			wanted.setWidth(qMax(wanted.width(), k_target));
		wanted.setHeight(qMax(wanted.height(), k_target));
		break;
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
		// Android's of a line have it as dark as the text or darker, and an empty
		// one looked as if it were filled (fuzzypickles, 2026-12-28).
		const bool as_text = group != QPalette::Disabled &&
		                     qtkit_contrast(seen, ground) > 0.9 * qtkit_contrast(palette.color(group, QPalette::Text), ground);
		if (qtkit_contrast(seen, ground) >= 2.0 && !as_text)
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
