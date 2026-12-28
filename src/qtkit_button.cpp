// qtkit_button.cpp -- see include/qtkit/qtkit_button.h.

#include "qtkit/qtkit_button.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_style.h"

#include <QApplication>
#include <QHelpEvent>
#include <QKeyEvent>
#include <QLoggingCategory>
#include <QMenu>
#include <QPainter>
#include <QPointer>
#include <QPushButton>
#include <QStyleOptionToolButton>
#include <QTextDocument>
#include <QToolButton>
#include <QVariant>
#include <QWhatsThis>

namespace {

Q_LOGGING_CATEGORY(button_log, "qtkit.button", QtInfoMsg)

const char *const active_property = "qtkit_active";
const char *const plain_property = "qtkit_plain_style";

// What a control says of itself, or what is round it up to its window does.
QString told_of(const QWidget *widget)
{
	for (const QWidget *at = widget; at; at = at->isWindow() ? nullptr : at->parentWidget()) {
		if (!at->toolTip().isEmpty())
			return at->toolTip();
		if (!at->accessibleName().isEmpty())
			return at->accessibleName();
	}
	return QString();
}

// Answers "what's this?" for every widget with no text of that kind.
class help_filter : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() != QEvent::WhatsThis && event->type() != QEvent::QueryWhatsThis)
			return false;
		QWidget *widget = qobject_cast<QWidget *>(watched);
		if (!widget || !widget->whatsThis().isEmpty())
			return false;
		const QString text = told_of(widget);
		if (text.isEmpty()) {
			qCDebug(button_log, "asked what it does, %s \"%s\" has neither a tooltip nor a name",
			        widget->metaObject()->className(), qPrintable(widget->objectName()));
			return false;
		}
		event->accept();
		if (event->type() == QEvent::WhatsThis)
			QWhatsThis::showText(static_cast<QHelpEvent *>(event)->globalPos(), text, widget);
		return true;
	}
};

class overflow_button : public QToolButton {
public:
	overflow_button(QMenu *menu, QWidget *parent) : QToolButton(parent), m_menu(menu)
	{
		setAutoRaise(true);
		if (qtkit_finger())
			setMinimumSize(qtkit_style::k_target, qtkit_style::k_target);
	}

	// A tab widget and a toolbar place it by what it asks for, and not by the
	// least it was given.
	QSize sizeHint() const override { return QToolButton::sizeHint().expandedTo(minimumSize()); }

protected:
	void initStyleOption(QStyleOptionToolButton *option) const override
	{
		QToolButton::initStyleOption(option);
		option->features &= ~(QStyleOptionToolButton::HasMenu | QStyleOptionToolButton::Menu);
	}

	void paintEvent(QPaintEvent *event) override
	{
		QToolButton::paintEvent(event);
		QPainter painter(this);
		painter.setRenderHint(QPainter::Antialiasing);
		painter.setPen(Qt::NoPen);
		painter.setBrush(palette().color(foregroundRole()));
		const qreal step = iconSize().height() * 0.3;
		const QPointF middle = QRectF(rect()).center();
		for (const int at : { -1, 0, 1 })
			painter.drawEllipse(middle + QPointF(0, at * step), step * 0.3, step * 0.3);
	}

	void showEvent(QShowEvent *event) override
	{
		if (m_window != window()) {
			if (m_window)
				m_window->removeEventFilter(this);
			m_window = window();
			m_window->installEventFilter(this);
		}
		QToolButton::showEvent(event);
	}

	// What the key reaches the window with, nothing in it took. A desktop has
	// made a context menu of the key by then.
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() != QEvent::KeyPress || watched != m_window || !qtkit_in_window())
			return QToolButton::eventFilter(watched, event);
		const QKeyEvent *key = static_cast<QKeyEvent *>(event);
		if (key->key() != Qt::Key_Menu || key->modifiers() != Qt::NoModifier || !m_menu || !isVisible() ||
		    !isEnabled() || qtkit_open_sheet())
			return QToolButton::eventFilter(watched, event);
		qCDebug(button_log, "the Menu key opens the menu behind the three dots");
		if (!key->isAutoRepeat())
			click();
		event->accept();
		return true;
	}

private:
	QPointer<QMenu> m_menu;
	QPointer<QWidget> m_window;
};

}

void qtkit_show_active(QAbstractButton *button, bool active)
{
	if (!button || qtkit_shown_active(button) == active)
		return;
	button->setProperty(active_property, active);
	if (!active) {
		button->setStyleSheet(button->property(plain_property).toString());
		return;
	}
	button->setProperty(plain_property, button->styleSheet());
	// As large as before: a style sheet knows nothing of the size the style
	// gives a button, and the row moved at each lighting.
	const QSize before = button->sizeHint();
	// White on this green is 4.9 to 1, whatever the desktop's colours.
	const auto light = [&](const QSize &room) {
		button->setStyleSheet(
		    QStringLiteral("%1 { background: #217a3c; color: white; border: 1px solid #217a3c; "
		                   "border-radius: 2px; padding: 0px; min-width: %2px; min-height: %3px; }"
		                   "%1:checked { border: 2px solid palette(highlight); min-width: %4px; min-height: %5px; }")
		        .arg(QLatin1String(qobject_cast<QPushButton *>(button) ? "QPushButton" : "QToolButton"))
		        .arg(qMax(0, room.width() - 2))
		        .arg(qMax(0, room.height() - 2))
		        .arg(qMax(0, room.width() - 4))
		        .arg(qMax(0, room.height() - 4)));
	};
	light(before);
	// Qt adds three pixels of its own to a tool button that has a sheet.
	if (const QSize now = button->sizeHint(); now != before)
		light(before - (now - before));
}

bool qtkit_shown_active(const QAbstractButton *button)
{
	return button && button->property(active_property).toBool();
}

QToolButton *qtkit_help_button(QWidget *parent)
{
	static QPointer<help_filter> filter;
	if (!filter) {
		filter = new help_filter(qApp);
		qApp->installEventFilter(filter);
	}
	QToolButton *button = new QToolButton(parent);
	button->setText(QStringLiteral("?"));
	button->setAccessibleName(QCoreApplication::translate("qtkit_help_button", "What does it do?"));
	button->setToolTip(QCoreApplication::translate(
	    "qtkit_help_button", "Press, then click or tap any control: it says what it does"));
	QObject::connect(button, &QToolButton::clicked, button, [] {
		if (QWhatsThis::inWhatsThisMode())
			QWhatsThis::leaveWhatsThisMode();
		else
			QWhatsThis::enterWhatsThisMode();
	});
	return button;
}

QToolButton *qtkit_overflow_button(QMenu *menu, QWidget *parent)
{
	QToolButton *button = new overflow_button(menu, parent);
	const QString name = QCoreApplication::translate("qtkit_overflow_button", "More options");
	button->setAccessibleName(name);
	// A phone's screen reader says a tooltip after the name.
	if (!qtkit_finger())
		button->setToolTip(name);
	qtkit_attach_menu(button, menu);
	return button;
}
