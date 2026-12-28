// qtkit_wrapping_label.cpp -- see include/qtkit/qtkit_wrapping_label.h.

#include "qtkit/qtkit_wrapping_label.h"

#include "qtkit/qtkit_sheet.h"

#include <QAction>
#include <QClipboard>
#include <QContextMenuEvent>
#include <QEvent>
#include <QFormLayout>
#include <QGuiApplication>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QResizeEvent>
#include <QStyle>
#include <QTextLayout>
#include <QVBoxLayout>
#include <QtMath>

namespace {

// A word wider than this many characters is a key or a path and may be
// broken; a narrower one is a word, and the label is not squeezed below it.
constexpr int k_longest_word = 24;

// The gap between a control and its note: one thing, not touching.
constexpr int k_note_gap = 2;
const char *const note_property = "qtkit_note";

// As QLabel, by what it says and not by the window: a label that had to break
// a word jumped to the other side.
Qt::LayoutDirection direction_of(const QString &text)
{
	return text.isRightToLeft() ? Qt::RightToLeft : Qt::LeftToRight;
}

// Lays `text` out in lines of `width`; its height, and in `overflows`
// whether a line was wider still.
qreal lay_out(QTextLayout &layout, int width, QTextOption::WrapMode mode, Qt::Alignment alignment,
              bool *overflows = nullptr)
{
	QTextOption option(alignment);
	option.setTextDirection(direction_of(layout.text()));
	option.setWrapMode(mode);
	layout.setTextOption(option);
	qreal height = 0;
	layout.beginLayout();
	for (QTextLine line = layout.createLine(); line.isValid(); line = layout.createLine()) {
		line.setLineWidth(qMax(width, 1));
		line.setPosition(QPointF(0, height));
		height += line.height();
		if (overflows && line.naturalTextWidth() > width)
			*overflows = true;
	}
	layout.endLayout();
	return height;
}

// A new line in a label is a new line; in a QTextLayout it is this.
QString in_lines(QString text)
{
	return text.replace(QLatin1Char('\n'), QChar::LineSeparator);
}

bool is_note(const QWidget *widget)
{
	return widget && widget->property(note_property).toBool();
}

// A control and its note as one row, shown while either is: a layout gives a
// hidden row no room, and a pair of two hidden widgets would leave a gap.
class note_pair : public QWidget {
public:
	// `control` is a widget, or the layout of a row built as one -- a field
	// and its Browse button.
	note_pair(QLayoutItem *control, QWidget *note, QWidget *parent) : QWidget(parent)
	{
		QVBoxLayout *column = new QVBoxLayout(this);
		column->setContentsMargins(0, 0, 0, 0);
		column->setSpacing(k_note_gap);
		// The control at the width it had: a combo box is its own size and
		// stays it, a field that grew across the form still does.
		const bool grows = control->expandingDirections() & Qt::Horizontal;
		const bool taller = control->expandingDirections() & Qt::Vertical;
		const Qt::Alignment put = control->alignment();
		if (QWidget *widget = control->widget()) {
			column->addWidget(widget, taller ? 1 : 0, put || grows ? put : Qt::AlignLeft);
			m_parts << widget;
		} else if (QLayout *row = control->layout()) {
			row->setParent(nullptr);
			column->addLayout(row, taller ? 1 : 0);
			column->setAlignment(row, put);
			widgets_of(row);
		}
		column->addWidget(note);
		m_parts << note;
		for (const QPointer<QWidget> &part : std::as_const(m_parts))
			part->installEventFilter(this);
		// Its height depends on its width, through the note's, and a form
		// asks only a widget whose policy says so.
		QSizePolicy policy(QSizePolicy::Expanding, taller ? QSizePolicy::MinimumExpanding : QSizePolicy::Minimum);
		policy.setHeightForWidth(true);
		setSizePolicy(policy);
		follow();
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::ShowToParent || event->type() == QEvent::HideToParent)
			follow();
		return QWidget::eventFilter(watched, event);
	}

private:
	// Of a row all its widgets: by the note alone, a note hidden took the field
	// and its button with it.
	void widgets_of(QLayout *row)
	{
		for (int at = 0; at < row->count(); ++at) {
			if (QWidget *widget = row->itemAt(at)->widget())
				m_parts << widget;
			else if (QLayout *inner = row->itemAt(at)->layout())
				widgets_of(inner);
		}
	}

	void follow()
	{
		bool any = false;
		for (const QPointer<QWidget> &part : std::as_const(m_parts))
			any = any || (part && !part->isHidden());
		// Never shown with no parent: that would be a window of its own.
		if (!any)
			hide();
		else if (isHidden() && parentWidget())
			show();
	}

	QList<QPointer<QWidget>> m_parts;
};

// A widget comes in an item that is its taker's to free; a layout is its own.
void drop_item(QLayoutItem *item)
{
	if (item && !item->layout())
		delete item;
}

// Not a note, nor a control that has its own: a second note under a pair
// would read as the first's.
bool takes_a_note(QLayoutItem *item)
{
	if (!item)
		return false;
	if (const QWidget *widget = item->widget())
		return !is_note(widget) && !dynamic_cast<const note_pair *>(widget);
	return item->layout() != nullptr;
}

void attach_in_form(QFormLayout *form)
{
	for (int row = 1; row < form->rowCount(); ++row) {
		QLayoutItem *span = form->itemAt(row, QFormLayout::SpanningRole);
		if (!span)
			span = form->itemAt(row, QFormLayout::FieldRole);
		QWidget *note = span ? span->widget() : nullptr;
		if (!is_note(note) || form->itemAt(row, QFormLayout::LabelRole))
			continue;
		QLayoutItem *above = form->itemAt(row - 1, QFormLayout::FieldRole);
		if (!above)
			above = form->itemAt(row - 1, QFormLayout::SpanningRole);
		if (!takes_a_note(above))
			continue;

		const QFormLayout::TakeRowResult taken_note = form->takeRow(row);
		const QFormLayout::TakeRowResult taken = form->takeRow(row - 1);
		QWidget *label = taken.labelItem ? taken.labelItem->widget() : nullptr;
		QWidget *control = taken.fieldItem->widget();
		QWidget *pair = new note_pair(taken.fieldItem, note, form->parentWidget());
		drop_item(taken_note.fieldItem);
		drop_item(taken.fieldItem);
		drop_item(taken.labelItem);
		if (label)
			form->insertRow(row - 1, label, pair);
		else
			form->insertRow(row - 1, pair);
		// Qt reads a field's name off the label beside it, and in the pair
		// the field is beside it no longer: unnamed to a screen reader.
		QLabel *names = qobject_cast<QLabel *>(label);
		if (names && control) {
			names->setBuddy(control);
			if (control->accessibleName().isEmpty())
				control->setAccessibleName(names->text().remove(QLatin1Char('&')));
		}
		--row;
	}
}

void attach_in_column(QBoxLayout *column)
{
	for (int at = 1; at < column->count(); ++at) {
		QWidget *note = column->itemAt(at)->widget();
		if (!is_note(note) || !takes_a_note(column->itemAt(at - 1)))
			continue;
		const int stretch = qMax(column->stretch(at - 1), column->stretch(at));
		QLayoutItem *taken_note = column->takeAt(at);
		QLayoutItem *taken = column->takeAt(at - 1);
		QWidget *pair = new note_pair(taken, note, column->parentWidget());
		drop_item(taken_note);
		drop_item(taken);
		column->insertWidget(at - 1, pair, stretch);
		--at;
	}
}

}

qtkit_wrapping_label::qtkit_wrapping_label(QWidget *parent) : QLabel(parent), m_known_font(font())
{
	wrap();
}

qtkit_wrapping_label::qtkit_wrapping_label(const QString &text, QWidget *parent)
    : QLabel(text, parent), m_known_font(font())
{
	wrap();
}

void qtkit_wrapping_label::wrap()
{
	setWordWrap(true);
	// Minimum: the height it asks for is a floor, and a page with room to
	// spare does not squeeze it.
	QSizePolicy policy = sizePolicy();
	policy.setHeightForWidth(true);
	policy.setVerticalPolicy(QSizePolicy::Minimum);
	setSizePolicy(policy);
}

void qtkit_wrapping_label::offer_copy()
{
	if (m_copies)
		return;
	m_copies = true;
	QAction *copy = new QAction(tr("Copy"), this);
	connect(copy, &QAction::triggered, this,
	        [this] { QGuiApplication::clipboard()->setText(text()); });
	addAction(copy);
}

void qtkit_wrapping_label::contextMenuEvent(QContextMenuEvent *event)
{
	if (!m_copies) {
		QLabel::contextMenuEvent(event);
		return;
	}
	// Not by Qt::ActionsContextMenu, whose menu is always a window.
	QMenu *menu = new QMenu(this);
	menu->setAttribute(Qt::WA_DeleteOnClose);
	menu->addActions(actions());
	qtkit_popup_menu(menu, this, event->globalPos());
}

QRect qtkit_wrapping_label::text_rect(const QSize &size) const
{
	const QMargins around = contentsMargins();
	const int edge = margin();
	QRect rect = QRect(QPoint(), size).marginsRemoved(around + QMargins(edge, edge, edge, edge));
	const Qt::Alignment across = QStyle::visualAlignment(direction_of(text()), alignment());
	// Half an x where the label has a frame and was told none, as QLabel.
	const int inner = indent() >= 0 ? indent()
	                  : frameWidth() > 0 ? fontMetrics().horizontalAdvance(QLatin1Char('x')) / 2 - edge
	                                     : 0;
	if (inner > 0 && (across & Qt::AlignLeft))
		rect.setLeft(rect.left() + inner);
	if (inner > 0 && (across & Qt::AlignRight))
		rect.setRight(rect.right() - inner);
	if (inner > 0 && (across & Qt::AlignTop))
		rect.setTop(rect.top() + inner);
	if (inner > 0 && (across & Qt::AlignBottom))
		rect.setBottom(rect.bottom() - inner);
	return rect;
}

bool qtkit_wrapping_label::breaks_words(int width) const
{
	const QString said = text();
	if (said.isEmpty() || !wordWrap() || buddy() ||
	    (textInteractionFlags() & (Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard)) ||
	    (textFormat() != Qt::PlainText &&
	     (textFormat() != Qt::AutoText || Qt::mightBeRichText(said))))
		return false;
	return at_width(text_rect(QSize(width, 0)).width()).overflows;
}

qtkit_wrapping_label::laid_out &qtkit_wrapping_label::at_width(int width) const
{
	// The metrics of a font given anew, or for another screen, are others.
	if (const QFontMetrics now(font()); m_known_text != text() || m_known_font != now) {
		m_known.clear();
		m_known_text = text();
		m_known_font = now;
	}
	for (laid_out &known : m_known)
		if (known.width == width)
			return known;
	// The width it has, a word's, and those a layout tries on the way.
	if (m_known.size() >= 4)
		m_known.removeFirst();
	bool overflows = false;
	QTextLayout layout(in_lines(text()), font());
	lay_out(layout, width, QTextOption::WordWrap, Qt::AlignLeft, &overflows);
	m_known.append({ width, overflows, -1 });
	return m_known.last();
}

bool qtkit_wrapping_label::silent() const
{
	return text().isEmpty() && pixmap().isNull();
}

QSize qtkit_wrapping_label::sizeHint() const
{
	return silent() ? QSize(0, 0) : QLabel::sizeHint();
}

int qtkit_wrapping_label::heightForWidth(int width) const
{
	if (silent())
		return 0;
	if (!breaks_words(width))
		return QLabel::heightForWidth(width);
	const QRect within = text_rect(QSize(width, 0));
	laid_out &known = at_width(within.width());
	if (known.height < 0) {
		QTextLayout layout(in_lines(text()), font());
		known.height = qCeil(lay_out(layout, within.width(), QTextOption::WrapAtWordBoundaryOrAnywhere, Qt::AlignLeft));
	}
	// What is round the text, which an empty rectangle's height is less.
	return known.height - within.height();
}

QSize qtkit_wrapping_label::minimumSizeHint() const
{
	if (silent())
		return QSize(0, 0);
	QSize least = QLabel::minimumSizeHint();
	const int word = fontMetrics().averageCharWidth() * k_longest_word;
	if (least.width() > word && breaks_words(word))
		least.setWidth(word);
	// Before a layout has given it a width it is 100 pixels wide, and the
	// height at that made a dialog twice the screen's: QLabel's guess then.
	if (m_laid_out)
		least.setHeight(qMax(least.height(), heightForWidth(width())));
	return least;
}

void qtkit_wrapping_label::paintEvent(QPaintEvent *event)
{
	if (!breaks_words(width())) {
		QLabel::paintEvent(event);
		return;
	}
	QPainter painter(this);
	drawFrame(&painter);
	const QRect within = text_rect(size());
	const Qt::Alignment aligned = QStyle::visualAlignment(direction_of(text()), alignment());
	QTextLayout layout(in_lines(text()), font());
	const qreal height = lay_out(layout, within.width(), QTextOption::WrapAtWordBoundaryOrAnywhere,
	                             aligned & Qt::AlignHorizontal_Mask);
	qreal top = within.top();
	if (aligned & Qt::AlignVCenter)
		top += qMax(0.0, (within.height() - height) / 2);
	else if (aligned & Qt::AlignBottom)
		top += qMax(0.0, within.height() - height);
	painter.setPen(palette().color(foregroundRole()));
	layout.draw(&painter, QPointF(within.left(), top));
}

void qtkit_wrapping_label::resizeEvent(QResizeEvent *event)
{
	QLabel::resizeEvent(event);
	// On a width alone: at every resize it would lay out because it had laid
	// out, the height it just asked for being a resize too.
	if (event->size().width() != event->oldSize().width()) {
		m_laid_out = true;
		updateGeometry();
	}
}

qtkit_wrapping_label *qtkit_note(const QString &text, QWidget *parent)
{
	qtkit_wrapping_label *note = new qtkit_wrapping_label(text, parent);
	note->setProperty(note_property, true);
	return note;
}

void qtkit_attach_notes(QLayout *layout)
{
	if (QFormLayout *form = qobject_cast<QFormLayout *>(layout)) {
		attach_in_form(form);
		return;
	}
	QBoxLayout *column = qobject_cast<QBoxLayout *>(layout);
	if (column && (column->direction() == QBoxLayout::TopToBottom ||
	               column->direction() == QBoxLayout::BottomToTop))
		attach_in_column(column);
}
