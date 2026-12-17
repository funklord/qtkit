// qtkit_notice.cpp -- see include/qtkit/qtkit_notice.h.

#include "qtkit/qtkit_notice.h"

#include "qtkit/qtkit_flow_layout.h"
#include "qtkit/qtkit_wrapping_label.h"

#include <QAccessible>
#include <QPushButton>
#include <QVBoxLayout>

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

	QVBoxLayout *column = new QVBoxLayout(this);
	column->setContentsMargins(6, 4, 6, 4);
	column->addWidget(m_text);
	m_row = new qtkit_flow_layout(nullptr, 0, 6, 6);
	m_row->addWidget(m_dismiss);
	column->addLayout(m_row);
	hide();
}

void qtkit_notice_bar::say(const QString &text)
{
	show_text(text, {}, false);
	if (!text.isEmpty())
		emit said(text);
}

void qtkit_notice_bar::say_from_refresh(const QString &text)
{
	if (text.isEmpty() && !m_refresh)
		return;
	show_text(text, {}, true);
}

void qtkit_notice_bar::offer(const QString &text, const QList<qtkit_notice_action> &actions)
{
	show_text(text, actions, false);
}

void qtkit_notice_bar::clear()
{
	show_text(QString(), {}, false);
}

QString qtkit_notice_bar::text() const
{
	return m_text->text();
}

void qtkit_notice_bar::show_text(const QString &text, const QList<qtkit_notice_action> &actions,
                                 bool refresh)
{
	m_refresh = refresh && !text.isEmpty();
	m_actions = actions;
	m_text->setText(text);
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
	setVisible(!text.isEmpty());
	if (text.isEmpty())
		return;
	// A message box is read out as it opens, and this has no such moment.
	setAccessibleName(text);
	QAccessibleEvent alert(this, QAccessible::Alert);
	QAccessible::updateAccessibility(&alert);
}
