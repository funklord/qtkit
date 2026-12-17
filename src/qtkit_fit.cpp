// qtkit_fit.cpp -- see include/qtkit/qtkit_fit.h.

#include "qtkit/qtkit_fit.h"

#include <QCalendarWidget>
#include <QCoreApplication>
#include <QFormLayout>
#include <QHeaderView>
#include <QHelpEvent>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QStyle>
#include <QTableView>
#include <QToolButton>
#include <QToolTip>
#include <QVBoxLayout>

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

qtkit_fold::qtkit_fold(const QString &title, QWidget *parent) : QWidget(parent)
{
	m_heading = new QToolButton(this);
	m_heading->setText(title);
	m_heading->setCheckable(true);
	m_heading->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
	m_heading->setArrowType(Qt::RightArrow);
	m_heading->setAutoRaise(true);
	QFont bold = m_heading->font();
	bold.setBold(true);
	m_heading->setFont(bold);
	m_body = new QWidget(this);
	m_rows = new QVBoxLayout(m_body);
	m_rows->setContentsMargins(0, 0, 0, 0);
	m_body->hide();
	QVBoxLayout *column = new QVBoxLayout(this);
	column->setContentsMargins(0, 0, 0, 0);
	column->addWidget(m_heading);
	column->addWidget(m_body);
	connect(m_heading, &QToolButton::toggled, this, [this](bool open) {
		m_heading->setArrowType(open ? Qt::DownArrow : Qt::RightArrow);
		m_body->setVisible(open);
		emit toggled(open);
	});
}

bool qtkit_fold::is_open() const
{
	return m_heading->isChecked();
}

void qtkit_fold::set_open(bool open)
{
	m_heading->setChecked(open);
}

QStringList qtkit_not_compact(QWidget *view, const QSize &size)
{
	const QSize was = view->size();
	const bool shown = view->isVisible();
	view->resize(size);
	view->show();
	QCoreApplication::processEvents();
	const auto passed = [view](const QWidget *widget) {
		for (const QWidget *at = widget; at; at = at == view ? nullptr : at->parentWidget())
			if (at->property("qtkit_roomy").toBool())
				return true;
		return false;
	};
	QStringList found;
	for (QWidget *widget : view->findChildren<QWidget *>()) {
		if (!widget->isVisibleTo(view) || passed(widget))
			continue;
		const QString name = widget->objectName().isEmpty() ? widget->accessibleName() : widget->objectName();
		if (const QLabel *label = qobject_cast<QLabel *>(widget)) {
			// One given a least height keeps a place, as for a picture.
			if (label->text().isEmpty() && label->pixmap().isNull() && label->height() > 1 &&
			    label->minimumHeight() == 0)
				found << QStringLiteral("label \"%1\" has nothing to say and is %2 px tall")
				             .arg(name).arg(label->height());
		} else if (const QTableView *table = qobject_cast<QTableView *>(widget)) {
			const int row = table->verticalHeader()->defaultSectionSize();
			if (row > table->fontMetrics().height() + 8 && !qobject_cast<QCalendarWidget *>(table->parentWidget()))
				found << QStringLiteral("table \"%1\" has rows of %2 px for text of %3")
				             .arg(name).arg(row).arg(table->fontMetrics().height());
		} else if (const QPushButton *button = qobject_cast<QPushButton *>(widget)) {
			if (button->width() > button->sizeHint().width() + 8)
				found << QStringLiteral("button \"%1\" is %2 px wide and wants %3")
				             .arg(button->text()).arg(button->width()).arg(button->sizeHint().width());
			if (button->height() > button->fontMetrics().height() + 20)
				found << QStringLiteral("button \"%1\" is %2 px tall").arg(button->text()).arg(button->height());
		} else if (widget->metaObject() == &QWidget::staticMetaObject && widget->layout() && !widget->isWindow() &&
		           widget->layout()->contentsMargins().top() > 0 &&
		           // A page of its own, in a stack, a tab or a scroll area.
		           !qobject_cast<QStackedWidget *>(widget->parentWidget()) &&
		           !widget->parentWidget()->objectName().startsWith(QLatin1String("qt_"))) {
			found << QStringLiteral("box \"%1\" at %2,%3 repeats the margin of what it is in")
			             .arg(name).arg(widget->x()).arg(widget->y());
		}
	}
	view->resize(was);
	if (!shown)
		view->hide();
	QCoreApplication::processEvents();
	return found;
}
