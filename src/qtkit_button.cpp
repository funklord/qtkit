// qtkit_button.cpp -- see include/qtkit/qtkit_button.h.

#include "qtkit/qtkit_button.h"

#include <QApplication>
#include <QHelpEvent>
#include <QLoggingCategory>
#include <QPointer>
#include <QPushButton>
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
			QWhatsThis::showText(static_cast<QHelpEvent *>(event)->globalPos(),
			                     Qt::mightBeRichText(text) ? text : text.toHtmlEscaped(), widget);
		return true;
	}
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
	// White on this green is 4.9 to 1, whatever the desktop's colours.
	button->setStyleSheet(
	    QStringLiteral("%1 { background: #217a3c; color: white; border: 1px solid #217a3c; "
	                   "border-radius: 2px; padding: 2px 4px; }"
	                   "%1:checked { border: 2px solid palette(highlight); padding: 1px 3px; }")
	        .arg(QLatin1String(qobject_cast<QPushButton *>(button) ? "QPushButton" : "QToolButton")));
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
