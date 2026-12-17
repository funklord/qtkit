// qtkit_fit.cpp -- see include/qtkit/qtkit_fit.h.

#include "qtkit/qtkit_fit.h"

#include <QFormLayout>
#include <QHelpEvent>
#include <QPainter>
#include <QPointer>
#include <QStyle>
#include <QToolTip>

namespace {

class form_stacker : public QObject {
public:
	form_stacker(QFormLayout *form, QWidget *page, int below)
	    : QObject(page), m_form(form), m_page(page), m_below(below)
	{
		page->installEventFilter(this);
		// A page no layout has sized yet is 640 pixels or 100, and says
		// nothing; its first resize comes before it is seen.
		if (page->testAttribute(Qt::WA_Resized) || page->isVisible())
			fit();
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::Resize)
			fit();
		return QObject::eventFilter(watched, event);
	}

private:
	void fit()
	{
		if (!m_form)
			return;
		const QFormLayout::RowWrapPolicy wanted =
		    m_page->width() < m_below ? QFormLayout::WrapAllRows : QFormLayout::DontWrapRows;
		// On a change alone: setting it lays the page out again, and this
		// is asked at every pixel of a drag.
		if (m_form->rowWrapPolicy() != wanted)
			m_form->setRowWrapPolicy(wanted);
	}

	QPointer<QFormLayout> m_form;
	QWidget *m_page;
	int m_below;
};

}

qtkit_page_stack::qtkit_page_stack(QWidget *parent) : QStackedWidget(parent)
{
	connect(this, &QStackedWidget::currentChanged, this, [this] { updateGeometry(); });
}

QSize qtkit_page_stack::sizeHint() const
{
	const QWidget *page = currentWidget();
	const int edge = 2 * frameWidth();
	return page ? page->sizeHint().expandedTo(page->minimumSize()) + QSize(edge, edge) : QSize(0, 0);
}

QSize qtkit_page_stack::minimumSizeHint() const
{
	const QWidget *page = currentWidget();
	const int edge = 2 * frameWidth();
	return page ? page->minimumSizeHint().expandedTo(page->minimumSize()) + QSize(edge, edge)
	            : QSize(0, 0);
}

bool qtkit_page_stack::hasHeightForWidth() const
{
	return currentWidget() && currentWidget()->hasHeightForWidth();
}

int qtkit_page_stack::heightForWidth(int width) const
{
	const int edge = 2 * frameWidth();
	return hasHeightForWidth() ? currentWidget()->heightForWidth(width - edge) + edge : -1;
}

qtkit_elided_label::qtkit_elided_label(QWidget *parent) : qtkit_elided_label(QString(), parent) {}

qtkit_elided_label::qtkit_elided_label(const QString &text, QWidget *parent) : QLabel(text, parent)
{
	setTextFormat(Qt::PlainText);
}

void qtkit_elided_label::set_elide(Qt::TextElideMode mode)
{
	m_mode = mode;
	update();
}

QString qtkit_elided_label::shown() const
{
	// To the contents: a status bar's panel has a frame, and text cut to the
	// outer width ran under it.
	const int room = contentsRect().width() - 2 * margin() - qMax(0, indent());
	return fontMetrics().elidedText(text().simplified(), m_mode, qMax(0, room));
}

QSize qtkit_elided_label::minimumSizeHint() const
{
	// Room for the ellipsis and a few letters, whatever the text.
	const QSize whole = QLabel::minimumSizeHint();
	return QSize(qMin(whole.width(), fontMetrics().averageCharWidth() * 4 + 2 * (margin() + frameWidth())),
	             whole.height());
}

void qtkit_elided_label::paintEvent(QPaintEvent *)
{
	QPainter painter(this);
	drawFrame(&painter);
	const int edge = margin();
	QRect within = contentsRect().adjusted(edge, edge, -edge, -edge);
	const Qt::Alignment aligned = QStyle::visualAlignment(layoutDirection(), alignment());
	if (indent() > 0 && (aligned & Qt::AlignLeft))
		within.setLeft(within.left() + indent());
	if (indent() > 0 && (aligned & Qt::AlignRight))
		within.setRight(within.right() - indent());
	style()->drawItemText(&painter, within, int(aligned), palette(), isEnabled(), shown(),
	                      foregroundRole());
}

bool qtkit_elided_label::event(QEvent *event)
{
	if (event->type() == QEvent::ToolTip && toolTip().isEmpty() && shown() != text()) {
		// Escaped, or a name with a tag in it is shown as markup.
		QToolTip::showText(static_cast<QHelpEvent *>(event)->globalPos(),
		                   Qt::mightBeRichText(text()) ? text().toHtmlEscaped() : text(), this);
		return true;
	}
	return QLabel::event(event);
}

void qtkit_stack_form(QFormLayout *form, QWidget *page, int below)
{
	if (form && page)
		new form_stacker(form, page, below);
}
