// qtkit_plain.cpp -- see include/qtkit/qtkit_plain.h.

#include "qtkit/qtkit_plain.h"
#include "qtkit_once.h"

#include <QAbstractItemView>
#include <QApplication>
#include <QAction>
#include <QCalendarWidget>
#include <QCoreApplication>
#include <QHelpEvent>
#include <QLabel>
#include <QLoggingCategory>
#include <QMenu>
#include <QMessageBox>
#include <QPointer>
#include <QTabBar>
#include <QTextDocument>
#include <QToolTip>
#include <QVariant>

#include <utility>

namespace {

Q_LOGGING_CATEGORY(plain_log, "qtkit.plain", QtInfoMsg)

constexpr char rich_property[] = "qtkit_rich_tip";

constexpr QLatin1String tip_opens("<p style='white-space:pre-wrap'>");
constexpr QLatin1String tip_closes("</p>");

// Made by qtkit_plain_tip() already, or by fuzznet's fzn_plain_tip(), which
// writes the same: escaped again it would show its tags. A name that is
// itself such a text has no markup inside, and loses its wrapping alone.
bool escaped_already(const QString &tip)
{
	return tip.startsWith(tip_opens) && tip.endsWith(tip_closes) &&
	       tip.indexOf(QLatin1Char('<'), tip_opens.size()) == tip.size() - tip_closes.size();
}

// Qt breaks the lines of rich text alone: a plain tip of one long line is as
// wide as the screen, and cut there.
bool too_long(const QString &tip)
{
	constexpr qsizetype most = 80;
	if (tip.size() <= most)
		return false;
	for (const QStringView line : QStringView(tip).split(QLatin1Char('\n')))
		if (line.size() > most)
			return true;
	return false;
}

bool in_a_message_box(const QWidget *widget)
{
	for (; widget; widget = widget->isWindow() ? nullptr : widget->parentWidget())
		if (qobject_cast<const QMessageBox *>(widget))
			return true;
	return false;
}

// The date being typed over a calendar: Qt has the part under the keys in bold,
// and does not say that it is markup.
bool typed_date(const QLabel *label)
{
	const QWidget *frame = label->parentWidget();
	return frame && qobject_cast<const QCalendarWidget *>(frame->parentWidget());
}

class plain_filter : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::Polish) {
			if (QLabel *label = qobject_cast<QLabel *>(watched))
				make_plain(label);
			else if (QMessageBox *box = qobject_cast<QMessageBox *>(watched))
				make_plain(box);
			return false;
		}
		// What is lent to a widget while it is asked is no change of it.
		if (event->type() == QEvent::ToolTipChange)
			return m_asked && watched == m_asked;
		if (event->type() != QEvent::ToolTip || (m_asked && watched == m_asked))
			return false;
		QWidget *widget = qobject_cast<QWidget *>(watched);
		return widget && show_tip(widget, static_cast<QHelpEvent *>(event));
	}

private:
	static void make_plain(QLabel *label)
	{
		// A tooltip is a label as well, of words that have been seen to.
		if (label->textFormat() != Qt::AutoText || label->inherits("QTipLabel") || in_a_message_box(label) ||
		    typed_date(label))
			return;
		if (Qt::mightBeRichText(label->text()))
			qCDebug(plain_log, "a label \"%s\" looks like rich text and did not ask for it; shown as written",
			        qPrintable(label->objectName()));
		label->setTextFormat(Qt::PlainText);
	}

	// about() is rich and cannot say so; by its picture, which is the
	// program's own, it counts as a box with no icon.
	static void make_plain(QMessageBox *box)
	{
		if (box->textFormat() != Qt::AutoText || box->icon() == QMessageBox::NoIcon)
			return;
		if (Qt::mightBeRichText(box->text()) || Qt::mightBeRichText(box->informativeText()))
			qCDebug(plain_log, "a message box \"%s\" looks like rich text and did not ask for it; shown as written",
			        qPrintable(box->objectName()));
		box->setTextFormat(Qt::PlainText);
	}

	// True where it was shown here. A tip that Qt takes for what it is, is
	// left to Qt, and so is one a widget makes for itself.
	bool show_tip(QWidget *widget, QHelpEvent *help)
	{
		QString tip;
		QRect within;
		const QAbstractItemView *view = qobject_cast<QAbstractItemView *>(widget->parentWidget());
		if (view && view->viewport() == widget) {
			const QModelIndex index = view->indexAt(help->pos());
			tip = index.data(Qt::ToolTipRole).toString();
			within = view->visualRect(index);
		} else if (const QTabBar *bar = qobject_cast<QTabBar *>(widget)) {
			const int tab = bar->tabAt(help->pos());
			tip = tab < 0 ? QString() : bar->tabToolTip(tab);
			within = tab < 0 ? QRect() : bar->tabRect(tab);
		} else if (const QMenu *menu = qobject_cast<QMenu *>(widget)) {
			const QAction *action = menu->toolTipsVisible() ? menu->actionAt(help->pos()) : nullptr;
			// One without a tip of its own answers with its words.
			if (!action || action->toolTip() == QAction(action->text()).toolTip())
				return false;
			tip = action->toolTip();
			within = menu->actionGeometry(const_cast<QAction *>(action));
		}
		if (tip.isEmpty()) {
			tip = widget->toolTip();
			// That very text: another set since may be anybody's.
			if (widget->property(rich_property).toString() == tip)
				return false;
			return ask(widget, help);
		}
		if (qtkit_plain_tip(tip) == tip || escaped_already(tip))
			return false;
		QToolTip::showText(help->globalPos(), qtkit_plain_tip(tip), widget, within, widget->toolTipDuration());
		help->accept();
		return true;
	}

	// Of the widget as a whole: it may have another by where the pointer is, by
	// its own handler or a filter, and is asked with the tip as it is to be shown
	// in its place (snurra). Never shown first as it is: its markup may be
	// anybody's, and names files to open.
	bool ask(QWidget *widget, QHelpEvent *help)
	{
		const QString own = widget->toolTip(), plain = qtkit_plain_tip(own);
		if (plain == own || escaped_already(own))
			return false;
		const QPointer<QWidget> still(widget);
		QWidget *before = std::exchange(m_asked, widget);
		widget->setToolTip(plain);
		QCoreApplication::sendEvent(widget, help);
		// All that is round it has been asked as well.
		help->accept();
		// Or it has set one for this place, which it may have left to Qt to show.
		const QString now = still ? widget->toolTip() : QString();
		if (still && now == plain)
			widget->setToolTip(own);
		m_asked = before;
		if (still && now != plain && qtkit_plain_tip(now) != now && !escaped_already(now) && QToolTip::text() == now)
			QToolTip::showText(help->globalPos(), qtkit_plain_tip(now), widget, QRect(), widget->toolTipDuration());
		return true;
	}

	QWidget *m_asked = nullptr;
};

class menu_teller : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::Polish)
			if (QMenu *menu = qobject_cast<QMenu *>(watched))
				menu->setToolTipsVisible(true);
		return false;
	}
};

}

void qtkit_show_menu_tips(QApplication &application)
{
	if (qtkit_once(application, "qtkit_show_menu_tips"))
		application.installEventFilter(new menu_teller(&application));
}

QString qtkit_plain_caption(const QString &text)
{
	QString caption = text;
	for (QChar &each : caption)
		if (each == QLatin1Char('\t') || each == QLatin1Char('\n') || each == QLatin1Char('\r'))
			each = QLatin1Char(' ');
	return caption.replace(QLatin1Char('&'), QLatin1String("&&"));
}

void qtkit_show_words_as_written(QApplication &application)
{
	if (qtkit_once(application, "qtkit_show_words_as_written"))
		application.installEventFilter(new plain_filter(&application));
}

void qtkit_set_rich_tip(QWidget *widget, const QString &html)
{
	widget->setProperty(rich_property, html);
	widget->setToolTip(html);
}

QString qtkit_plain_tip(const QString &text)
{
	// Left alone where Qt shows it well: plain, it is one line to a line.
	return Qt::mightBeRichText(text) || too_long(text)
	           ? tip_opens + text.toHtmlEscaped() + tip_closes
	           : text;
}
