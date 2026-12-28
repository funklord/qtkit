// qtkit_wrapping_check.cpp -- see include/qtkit/qtkit_wrapping_check.h.

#include "qtkit/qtkit_wrapping_check.h"

#include <QResizeEvent>
#include <QStyle>
#include <QStyleOptionButton>
#include <QTextBoundaryFinder>

#include <type_traits>

namespace {

// Not squeezed below this many characters: a word to a line is no sentence.
constexpr int k_least = 16;

// As it is drawn, a "&" being the line under the next letter.
int wide(const QFontMetrics &font, const QString &text)
{
	return font.size(Qt::TextShowMnemonic, text).width();
}

// `text` with its lines broken to `width`, where a line may be broken in the
// language it is in; a word that is wider stays whole.
QString broken(const QString &text, const QFontMetrics &font, int width)
{
	QStringList lines;
	for (const QString &paragraph : text.split(QLatin1Char('\n'))) {
		QTextBoundaryFinder places(QTextBoundaryFinder::Line, paragraph);
		qsizetype start = 0;
		qsizetype last = 0;
		int sum = 0;
		for (qsizetype at = places.toNextBoundary(); at > 0; at = places.toNextBoundary()) {
			const int part = wide(font, paragraph.mid(last, at - last));
			sum += part;
			// The parts added up are not the line, which has kerning and no space
			// at its end, but near it: only one about as wide is measured whole.
			if (last > start && sum > width - width / 8 &&
			    wide(font, paragraph.mid(start, at - start).trimmed()) > width) {
				lines << paragraph.mid(start, last - start).trimmed();
				start = last;
				sum = part;
			}
			last = at;
		}
		lines << paragraph.mid(start).trimmed();
	}
	return lines.join(QLatin1Char('\n'));
}

}

template <class button>
qtkit_wrapping<button>::qtkit_wrapping(const QString &text, QWidget *parent) : button(text, parent)
{
	// Qt's take their hint for the least width.
	QSizePolicy policy(QSizePolicy::Preferred, QSizePolicy::Minimum, this->sizePolicy().controlType());
	policy.setHeightForWidth(true);
	this->setSizePolicy(policy);
}

template <class button> int qtkit_wrapping<button>::beside() const
{
	QStyleOptionButton option;
	button::initStyleOption(&option);
	const QStyle::ContentsType type = std::is_same_v<button, QCheckBox> ? QStyle::CT_CheckBox : QStyle::CT_RadioButton;
	const QSize words(1000, option.fontMetrics.height());
	const int round = this->style()->sizeFromContents(type, &option, words, this).width() - words.width();
	return round + (option.icon.isNull() ? 0 : option.iconSize.width() + 4);
}

template <class button> void qtkit_wrapping<button>::know() const
{
	if (const QFontMetrics now = this->fontMetrics(); m_known_text != this->text() || !m_known_font || *m_known_font != now) {
		m_known.clear();
		m_widest = -1;
		m_known_text = this->text();
		m_known_font = now;
	}
}

template <class button> const QString &qtkit_wrapping<button>::lines(int width) const
{
	know();
	for (const broken_at &known : std::as_const(m_known))
		if (known.width == width)
			return known.lines;
	// The width it has, and those a layout tries on the way.
	if (m_known.size() >= 4)
		m_known.removeFirst();
	m_known.append({ width, broken(this->text(), this->fontMetrics(), width) });
	return m_known.constLast().lines;
}

template <class button> int qtkit_wrapping<button>::widest_part() const
{
	know();
	if (m_widest >= 0)
		return m_widest;
	m_widest = 0;
	for (const QString &line : this->text().split(QLatin1Char('\n'))) {
		QTextBoundaryFinder places(QTextBoundaryFinder::Line, line);
		qsizetype last = 0;
		for (qsizetype at = places.toNextBoundary(); at > 0; at = places.toNextBoundary()) {
			m_widest = qMax(m_widest, wide(this->fontMetrics(), line.mid(last, at - last).trimmed()));
			last = at;
		}
	}
	return m_widest;
}

template <class button> int qtkit_wrapping<button>::heightForWidth(int width) const
{
	QStyleOptionButton option;
	button::initStyleOption(&option);
	QSize words = this->style()->itemTextRect(option.fontMetrics, QRect(), Qt::TextShowMnemonic, false,
	                                         lines(width - beside())).size();
	if (!option.icon.isNull())
		words.setHeight(qMax(words.height(), option.iconSize.height()));
	const QStyle::ContentsType type = std::is_same_v<button, QCheckBox> ? QStyle::CT_CheckBox : QStyle::CT_RadioButton;
	return this->style()->sizeFromContents(type, &option, words, this).height();
}

template <class button> QSize qtkit_wrapping<button>::minimumSizeHint() const
{
	QSize least = this->sizeHint();
	const QFontMetrics font = this->fontMetrics();
	const int widest = qMax(font.averageCharWidth() * k_least, widest_part());
	least.setWidth(qMin(least.width(), widest + beside()));
	// As the wrapping label: a layout at its least size asks no height for a
	// width, and before it has given one there is none to go by.
	if (m_laid_out)
		least.setHeight(heightForWidth(this->width()));
	return least;
}

template <class button> void qtkit_wrapping<button>::initStyleOption(QStyleOptionButton *option) const
{
	button::initStyleOption(option);
	// Qt's sizeHint() asks too, for one line, before there is a width.
	if (option && m_laid_out)
		option->text = lines(this->width() - beside());
}

template <class button> void qtkit_wrapping<button>::resizeEvent(QResizeEvent *event)
{
	button::resizeEvent(event);
	if (event->size().width() != event->oldSize().width()) {
		m_laid_out = true;
		this->updateGeometry();
	}
}

template class qtkit_wrapping<QCheckBox>;
template class qtkit_wrapping<QRadioButton>;
