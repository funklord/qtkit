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
// language it is in; a word that is wider stays whole. In `widest` the widest
// part there is no breaking.
QString broken(const QString &text, const QFontMetrics &font, int width, int *widest = nullptr)
{
	QStringList lines;
	for (const QString &paragraph : text.split(QLatin1Char('\n'))) {
		QTextBoundaryFinder places(QTextBoundaryFinder::Line, paragraph);
		qsizetype start = 0;
		qsizetype last = 0;
		for (qsizetype at = places.toNextBoundary(); at > 0; at = places.toNextBoundary()) {
			if (widest)
				*widest = qMax(*widest, wide(font, paragraph.mid(last, at - last).trimmed()));
			if (last > start && wide(font, paragraph.mid(start, at - start).trimmed()) > width) {
				lines << paragraph.mid(start, last - start).trimmed();
				start = last;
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

template <class button> int qtkit_wrapping<button>::heightForWidth(int width) const
{
	QStyleOptionButton option;
	button::initStyleOption(&option);
	const QString lines = broken(this->text(), option.fontMetrics, width - beside());
	QSize words = this->style()->itemTextRect(option.fontMetrics, QRect(), Qt::TextShowMnemonic, false, lines).size();
	if (!option.icon.isNull())
		words.setHeight(qMax(words.height(), option.iconSize.height()));
	const QStyle::ContentsType type = std::is_same_v<button, QCheckBox> ? QStyle::CT_CheckBox : QStyle::CT_RadioButton;
	return this->style()->sizeFromContents(type, &option, words, this).height();
}

template <class button> QSize qtkit_wrapping<button>::minimumSizeHint() const
{
	QSize least = this->sizeHint();
	const QFontMetrics font = this->fontMetrics();
	int widest = font.averageCharWidth() * k_least;
	broken(this->text(), font, 0, &widest);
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
		option->text = broken(this->text(), option->fontMetrics, this->width() - beside());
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
