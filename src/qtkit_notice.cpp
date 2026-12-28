// qtkit_notice.cpp -- see include/qtkit/qtkit_notice.h.

#include "qtkit/qtkit_notice.h"

#include "qtkit/qtkit_announce.h"
#include "qtkit/qtkit_flow_layout.h"
#include "qtkit/qtkit_wrapping_label.h"

#include <QApplication>
#include <QBoxLayout>
#include <QEvent>
#include <QLoggingCategory>
#include <QPushButton>

namespace {

Q_LOGGING_CATEGORY(notice_log, "qtkit.notice", QtInfoMsg)

}

qtkit_notice_bar::qtkit_notice_bar(QWidget *parent) : QFrame(parent)
{
	setFrameShape(QFrame::StyledPanel);
	// A note laid over the page, in the palette's own colours for one. By
	// their roles, which follow a desktop that turns dark.
	setAutoFillBackground(true);
	setBackgroundRole(QPalette::ToolTipBase);
	setForegroundRole(QPalette::ToolTipText);

	m_text = new qtkit_wrapping_label(this);
	m_text->setObjectName(QStringLiteral("notice_text"));
	// Plain: it may hold a name somebody else chose.
	m_text->setTextFormat(Qt::PlainText);
	m_text->setTextInteractionFlags(Qt::TextSelectableByMouse);
	m_text->setForegroundRole(QPalette::ToolTipText);
	m_dismiss = new QPushButton(tr("Dismiss"), this);
	m_dismiss->setObjectName(QStringLiteral("notice_dismiss"));
	connect(m_dismiss, &QPushButton::clicked, this, &qtkit_notice_bar::clear);

	m_buttons_row = new QWidget(this);
	m_row = new qtkit_flow_layout(m_buttons_row, 0, 6, 6);
	m_row->addWidget(m_dismiss);
	m_layout = new QBoxLayout(QBoxLayout::TopToBottom, this);
	m_layout->setContentsMargins(6, 2, 6, 2);
	m_layout->addWidget(m_text, 1);
	m_layout->addWidget(m_buttons_row);
	hide();
	connect(qApp, &QApplication::focusChanged, this, [this](QWidget *old, QWidget *now) {
		// Not from another window, which is what had it as this one was left.
		if (old && now && isAncestorOf(now) && !isAncestorOf(old) && old->window() == window())
			m_came_from = old;
	});
}

void qtkit_notice_bar::say(const QString &text)
{
	m_answer.clear();
	m_behind.clear();
	show_text(text, {}, false);
	if (!text.isEmpty())
		Q_EMIT said(text);
}

void qtkit_notice_bar::say_from_refresh(const QString &text)
{
	if (offering()) {
		if (!text.isEmpty() && text != m_behind)
			qCDebug(notice_log, "a refresh waits behind a question that is up: %s", qPrintable(text));
		m_behind = text;
		return;
	}
	// Said at each poll while it lasts, and read out once.
	if (m_refresh ? text == m_text->text() : text.isEmpty())
		return;
	if (text.isEmpty()) {
		show_text(std::exchange(m_answer, {}), {}, false, false);
		return;
	}
	if (!m_refresh)
		m_answer = m_text->text();
	show_text(text, {}, true);
}

void qtkit_notice_bar::offer(const QString &text, const QList<qtkit_notice_action> &actions)
{
	if (m_refresh)
		m_behind = m_text->text();
	m_answer.clear();
	show_text(text, actions, false);
}

void qtkit_notice_bar::clear()
{
	m_answer.clear();
	show_text(std::exchange(m_behind, {}), {}, true);
}

QSize qtkit_notice_bar::minimumSizeHint() const
{
	// As narrow as with the buttons under the text, whichever it is now: a
	// window held to the width of both side by side never got so narrow
	// that they were put under it.
	const QMargins round = m_layout->contentsMargins();
	const int wide = qMax(m_text->minimumSizeHint().width(), m_row->minimumSize().width());
	return QSize(wide + round.left() + round.right() + 2 * frameWidth(), QFrame::minimumSizeHint().height());
}

bool qtkit_notice_bar::event(QEvent *event)
{
	const bool done = QFrame::event(event);
	// A layout request is also how a new font or style comes, once the text
	// and the buttons have it.
	if (m_layout && (event->type() == QEvent::Resize || event->type() == QEvent::LayoutRequest))
		settle();
	return done;
}

void qtkit_notice_bar::settle()
{
	const QString text = m_text->text();
	const QMargins round = m_layout->contentsMargins();
	const QMargins inside = m_text->contentsMargins();
	const int room = width() - 2 * frameWidth() - round.left() - round.right() - m_layout->spacing() -
	                 m_buttons_row->sizeHint().width();
	// Two pixels more, as a label measures by a rectangle and not an advance.
	const int wanted = m_text->fontMetrics().horizontalAdvance(text) + inside.left() + inside.right() +
	                   2 * m_text->margin() + 2;
	m_layout->setDirection(!text.contains(QLatin1Char('\n')) && wanted <= room ? QBoxLayout::LeftToRight
	                                                                          : QBoxLayout::TopToBottom);
}

QString qtkit_notice_bar::text() const
{
	return m_text->text();
}

// To where it was before a button here was pressed: Qt gives it to whatever is
// next as the button is hidden, and the arrow keys moved in no list any more.
void qtkit_notice_bar::give_focus_back(bool whole)
{
	QWidget *has = QApplication::focusWidget();
	if (!has || !isAncestorOf(has) || !(whole || m_buttons.contains(has)))
		return;
	QWidget *back = std::exchange(m_came_from, nullptr);
	if (!back || !back->isVisible() || !back->isEnabled())
		return;
	qCDebug(notice_log, "the focus goes back to %s", back->metaObject()->className());
	back->setFocus(Qt::OtherFocusReason);
}

void qtkit_notice_bar::show_text(const QString &text, const QList<qtkit_notice_action> &actions,
                                 bool refresh, bool aloud)
{
	m_refresh = refresh && !text.isEmpty();
	m_actions = actions;
	m_text->setText(text);
	give_focus_back(text.isEmpty());
	// Later: this may be running inside the click of one of them.
	for (QPushButton *button : std::as_const(m_buttons)) {
		m_row->removeWidget(button);
		button->hide();
		button->deleteLater();
	}
	m_buttons.clear();
	// Dismiss last, whatever was there before.
	m_row->removeWidget(m_dismiss);
	for (const qtkit_notice_action &action : actions) {
		QPushButton *button = new QPushButton(action.words, this);
		button->setObjectName(QStringLiteral("notice_action_%1").arg(m_buttons.size()));
		connect(button, &QPushButton::clicked, this, [this, act = action.act] {
			// Cleared first, so that an action saying here what it came to
			// is not wiped, and one saying nothing leaves no question up.
			clear();
			if (act)
				act();
		});
		m_row->addWidget(button);
		m_buttons << button;
	}
	m_row->addWidget(m_dismiss);
	// By Tab in the order seen: made after the page, they came after all of it.
	QWidget *before = m_text;
	for (QPushButton *button : std::as_const(m_buttons)) {
		setTabOrder(before, button);
		before = button;
	}
	setTabOrder(before, m_dismiss);
	settle();
	setVisible(!text.isEmpty());
	if (text.isEmpty())
		return;
	// A message box is read out as it opens, and this has no such moment.
	setAccessibleName(text);
	if (aloud)
		qtkit_announce(this, text);
}
