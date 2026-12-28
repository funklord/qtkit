// qtkit_navigation.cpp -- see include/qtkit/qtkit_navigation.h.

#include "qtkit/qtkit_navigation.h"

#include "qtkit/qtkit_finger.h"
#include "qtkit/qtkit_font.h"
#include "qtkit/qtkit_style.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QPainter>
#include <QScrollArea>
#include <QScrollBar>
#include <QStyleOptionFocusRect>
#include <QTabBar>
#include <QTabWidget>
#include <QToolButton>
#include <QWheelEvent>

namespace {

// Its words as Qt's own buttons and tabs have them, "&" before the letter that
// chooses it and "&&" for one; and with no line under that letter, as a finger
// has no keys.
constexpr int k_words = Qt::TextHideMnemonic;

int width_of(const QFontMetrics &font, const QString &words)
{
	return font.size(k_words, words).width();
}

// A tab as phones have it: its name, and a bar under the current one. A
// pressed-in box there reads as a button that is stuck. Under a mouse it is
// the style's own button.
class strip_tab : public QToolButton {
public:
	using QToolButton::QToolButton;

	QSize sizeHint() const override
	{
		if (!qtkit_touch())
			return QToolButton::sizeHint();
		// Its name as drawn when current, in bold, or it loses a letter at
		// each end; and no narrower than a finger wants.
		return QSize(qMax(72, width_of(words(true), text()) + 16),
		             qMax(qtkit_style::k_target, QToolButton::sizeHint().height()));
	}
	QSize minimumSizeHint() const override { return sizeHint(); }

protected:
	void paintEvent(QPaintEvent *event) override
	{
		if (!qtkit_touch()) {
			QToolButton::paintEvent(event);
			return;
		}
		QPainter painter(this);
		QFont drawn = font();
		drawn.setBold(isChecked());
		painter.setFont(drawn);
		painter.setPen(palette().color(isChecked() ? QPalette::Highlight : QPalette::WindowText));
		painter.drawText(rect(), Qt::AlignCenter | k_words, text());
		if (isChecked()) {
			const int wide = width_of(words(true), text()) + 8;
			painter.fillRect(QRect((width() - wide) / 2, height() - 3, wide, 3),
			                 palette().color(QPalette::Highlight));
		}
	}

private:
	QFontMetrics words(bool bold) const
	{
		QFont drawn = font();
		drawn.setBold(bold);
		return QFontMetrics(drawn);
	}
};

// A section: the icon over its word, and behind the icon of the current one
// a pill, which is seen where the highlight and the bar are near in colour.
class section_button : public QToolButton {
public:
	explicit section_button(QWidget *parent) : QToolButton(parent)
	{
		setCheckable(true);
		setAutoRaise(true);
		setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		setFocusPolicy(Qt::TabFocus);
		fit();
	}
	QSize sizeHint() const override
	{
		return m_over ? QSize(64, 64) : QToolButton::sizeHint();
	}
	QSize minimumSizeHint() const override
	{
		return m_over ? QSize(qtkit_style::k_target, 64) : QToolButton::minimumSizeHint();
	}
	// With the word beside the icon, whole and in bold.
	int beside_width() const
	{
		return 22 + width_of(fontMetrics(), text() + QLatin1Char(' ')) + 16;
	}
	// In a window narrow for a mouse too: beside its icon a word was cut in
	// the middle, and Content and Connection were both "Co...n".
	void set_narrow(bool narrow)
	{
		if (m_narrow == narrow)
			return;
		m_narrow = narrow;
		fit();
		updateGeometry();
	}

protected:
	void changeEvent(QEvent *event) override
	{
		QToolButton::changeEvent(event);
		if (event->type() == QEvent::StyleChange)
			fit();
	}

	void paintEvent(QPaintEvent *event) override
	{
		if (!m_over) {
			QToolButton::paintEvent(event);
			return;
		}
		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing);
		const int drawn = iconSize().height();
		const QRect pill((width() - 56) / 2, 6, 56, 30);
		if (isChecked() || isDown()) {
			QColor fill = palette().color(isChecked() ? QPalette::Highlight : QPalette::WindowText);
			fill.setAlphaF(isChecked() ? 0.22f : 0.08f);
			painter.setPen(Qt::NoPen);
			painter.setBrush(fill);
			painter.drawRoundedRect(pill, pill.height() / 2.0, pill.height() / 2.0);
		}
		icon().paint(&painter, QRect((width() - drawn) / 2, pill.center().y() - drawn / 2, drawn, drawn),
		             Qt::AlignCenter, isEnabled() ? QIcon::Normal : QIcon::Disabled);
		const QRect under(0, pill.bottom() + 3, width(), height() - pill.bottom() - 3);
		const QFont word = fitting(under.size());
		painter.setFont(word);
		painter.setPen(palette().color(QPalette::WindowText));
		painter.drawText(under, Qt::AlignHCenter | Qt::AlignTop | k_words,
		                 QFontMetrics(word).elidedText(text(), Qt::ElideRight, width() - 4, Qt::TextShowMnemonic));
		if (hasFocus()) {
			QStyleOptionFocusRect frame;
			frame.initFrom(this);
			style()->drawPrimitive(QStyle::PE_FrameFocusRect, &frame, &painter, this);
		}
	}

private:
	void fit()
	{
		m_over = qtkit_touch() || m_narrow;
		setToolButtonStyle(m_over ? Qt::ToolButtonTextUnderIcon : Qt::ToolButtonTextBesideIcon);
		setIconSize(m_over ? QSize(24, 24) : QSize(22, 22));
	}

	// As large as the person's text and no larger than has room: five share
	// a phone's width, and a smaller word is read where a cut one is not.
	QFont fitting(const QSize &room) const
	{
		QFont word = font();
		word.setBold(isChecked());
		for (int tries = 0; tries < 20; ++tries) {
			const QFontMetrics size(word);
			if (width_of(size, text()) <= room.width() - 8 && size.height() <= room.height())
				break;
			word = qtkit_scaled_font(word, 0.95);
		}
		return word;
	}

	bool m_narrow = false;
	bool m_over = false; // the icon over the word
};

}

qtkit_tab_strip::qtkit_tab_strip(QWidget *parent) : QWidget(parent)
{
	m_scroll = new QScrollArea(this);
	m_scroll->setFrameShape(QFrame::NoFrame);
	m_scroll->setWidgetResizable(true);
	m_scroll->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	m_row = new QWidget(m_scroll);
	m_layout = new QHBoxLayout(m_row);
	m_layout->setContentsMargins(0, 0, 0, 0);
	m_layout->setSpacing(0);
	// At its end, so that the tabs are together at the start.
	m_layout->addStretch(1);
	m_scroll->setWidget(m_row);
	m_group = new QButtonGroup(this);

	QHBoxLayout *outer = new QHBoxLayout(this);
	outer->setContentsMargins(0, 0, 0, 0);
	outer->addWidget(m_scroll);
	qtkit_scroll_by_finger(m_scroll);
	m_scroll->viewport()->installEventFilter(this);
	setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
	fit();
}

qtkit_tab_strip *qtkit_tab_strip::in_place_of(QTabWidget *tabs, QWidget *parent)
{
	qtkit_tab_strip *strip = new qtkit_tab_strip(parent);
	tabs->tabBar()->hide();
	for (int at = 0; at < tabs->count(); ++at)
		strip->add_tab(tabs->tabText(at));
	strip->set_current_index(tabs->currentIndex());
	// Neither comes round to the other: each is silent when told what it is.
	connect(strip, &qtkit_tab_strip::current_changed, tabs, &QTabWidget::setCurrentIndex);
	connect(tabs, &QTabWidget::currentChanged, strip, &qtkit_tab_strip::set_current_index);
	return strip;
}

int qtkit_tab_strip::add_tab(const QString &text)
{
	const int index = count();
	strip_tab *tab = new strip_tab(m_row);
	tab->setText(text);
	tab->setToolButtonStyle(Qt::ToolButtonTextOnly);
	tab->setCheckable(true);
	tab->setAutoRaise(true);
	tab->setFocusPolicy(Qt::TabFocus);
	m_layout->insertWidget(index, tab);
	m_tabs << tab;
	m_group->addButton(tab, index);
	connect(tab, &QToolButton::clicked, this, [this, index] { set_current_index(index); });
	if (m_current < 0)
		set_current_index(0);
	fit();
	return index;
}

void qtkit_tab_strip::set_tab_text(int index, const QString &text)
{
	if (index >= 0 && index < count())
		m_tabs.at(index)->setText(text);
	fit();
}

QString qtkit_tab_strip::tab_text(int index) const
{
	return index >= 0 && index < count() ? m_tabs.at(index)->text() : QString();
}

bool qtkit_tab_strip::scrolls() const
{
	return m_row->sizeHint().width() > width();
}

QSize qtkit_tab_strip::sizeHint() const
{
	// The bar's height as well where there is one, or it lies over the tabs.
	const int bar = m_bar ? m_scroll->horizontalScrollBar()->sizeHint().height() : 0;
	return QSize(m_row->sizeHint().width(), m_row->sizeHint().height() + bar);
}

QSize qtkit_tab_strip::minimumSizeHint() const
{
	return QSize(qtkit_style::k_target, sizeHint().height());
}

void qtkit_tab_strip::set_current_index(int index)
{
	if (index < 0 || index >= count())
		return;
	const bool changed = index != m_current;
	m_current = index;
	m_tabs.at(index)->setChecked(true);
	m_scroll->ensureWidgetVisible(m_tabs.at(index));
	if (changed)
		Q_EMIT current_changed(index);
}

void qtkit_tab_strip::fit()
{
	// A finger finds the rest by dragging; somebody with a mouse is shown by
	// a bar that there is a rest.
	m_bar = scrolls() && !qtkit_touch();
	m_scroll->setHorizontalScrollBarPolicy(m_bar ? Qt::ScrollBarAlwaysOn : Qt::ScrollBarAlwaysOff);
	updateGeometry();
}

void qtkit_tab_strip::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	if (m_bar != (scrolls() && !qtkit_touch()))
		fit();
	// Narrowed, the current tab could be left out of sight.
	if (m_current >= 0)
		m_scroll->ensureWidgetVisible(m_tabs.at(m_current));
}

void qtkit_tab_strip::changeEvent(QEvent *event)
{
	QWidget::changeEvent(event);
	if (event->type() == QEvent::StyleChange || event->type() == QEvent::FontChange)
		fit();
}

bool qtkit_tab_strip::eventFilter(QObject *watched, QEvent *event)
{
	// A wheel turns one way and a strip goes the other: to its bar, which
	// takes either.
	if (watched == m_scroll->viewport() && event->type() == QEvent::Wheel) {
		static_cast<QObject *>(m_scroll->horizontalScrollBar())->event(event);
		event->accept();
		return true;
	}
	return QWidget::eventFilter(watched, event);
}

qtkit_bottom_bar::qtkit_bottom_bar(QWidget *parent) : QWidget(parent)
{
	// A step off the window's ground, so that it reads as what the pages go
	// under. By its role, or a desktop turning dark leaves it light.
	setAutoFillBackground(true);
	setBackgroundRole(QPalette::AlternateBase);
	m_row = new QHBoxLayout(this);
	m_row->setContentsMargins(4, 0, 4, 0);
	m_row->setSpacing(0);
	setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void qtkit_bottom_bar::add_section(const QIcon &icon, const QString &label, int section)
{
	section_button *button = new section_button(this);
	button->setIcon(icon);
	button->setText(label);
	m_row->addWidget(button, 1);
	m_buttons << button;
	m_sections << section;
	fit();
	connect(button, &QToolButton::clicked, this, [this, section] {
		set_current_section(section);
		Q_EMIT section_chosen(section);
	});
}

void qtkit_bottom_bar::set_label(int section, const QString &label)
{
	if (QToolButton *button = button_for(section))
		button->setText(label);
	fit();
}

QSize qtkit_bottom_bar::minimumSizeHint() const
{
	// As narrow as with the icons over the words, whichever it is now, or a
	// window could never be made so narrow that they went there.
	const QMargins round = m_row->contentsMargins();
	return QSize(count() * qtkit_style::k_target + round.left() + round.right(), QWidget::minimumSizeHint().height());
}

void qtkit_bottom_bar::resizeEvent(QResizeEvent *event)
{
	QWidget::resizeEvent(event);
	fit();
}

void qtkit_bottom_bar::changeEvent(QEvent *event)
{
	QWidget::changeEvent(event);
	if (event->type() == QEvent::StyleChange || event->type() == QEvent::FontChange)
		fit();
}

void qtkit_bottom_bar::fit()
{
	int widest = 0;
	for (const QToolButton *button : std::as_const(m_buttons))
		widest = qMax(widest, static_cast<const section_button *>(button)->beside_width());
	const QMargins round = m_row->contentsMargins();
	// All or none: they share the width evenly.
	const bool narrow = widest * count() > width() - round.left() - round.right();
	for (QToolButton *button : std::as_const(m_buttons))
		static_cast<section_button *>(button)->set_narrow(narrow);
}

int qtkit_bottom_bar::current_section() const
{
	for (int at = 0; at < count(); ++at)
		if (m_buttons.at(at)->isChecked())
			return m_sections.at(at);
	return -1;
}

QToolButton *qtkit_bottom_bar::button_for(int section) const
{
	return m_buttons.value(m_sections.indexOf(section), nullptr);
}

void qtkit_bottom_bar::set_current_section(int section)
{
	// Not a QButtonGroup, which cannot have none of its buttons on.
	for (int at = 0; at < count(); ++at)
		m_buttons.at(at)->setChecked(m_sections.at(at) == section);
}
