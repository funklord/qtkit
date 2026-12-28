// qtkit_announce.cpp -- see include/qtkit/qtkit_announce.h.

#include "qtkit/qtkit_announce.h"
#include "qtkit_once.h"

#include <QAccessible>
#include <QApplication>
#include <QCalendarWidget>
#include <QEvent>
#include <QLabel>
#include <QLoggingCategory>
#include <QTextDocumentFragment>
#include <QTimer>

Q_LOGGING_CATEGORY(announce_log, "qtkit.announce", QtWarningMsg)

namespace {

constexpr int k_settled_ms = 400;

class line_announcer : public QObject {
public:
	explicit line_announcer(QLabel *line) : QObject(line), m_line(line), m_seen(line->text())
	{
		setObjectName(QStringLiteral("qtkit_line_announcer"));
		m_wait.setSingleShot(true);
		m_wait.setInterval(k_settled_ms);
		connect(&m_wait, &QTimer::timeout, this, [this] {
			if (m_line->text().isEmpty() || !m_line->isVisible())
				return;
			// Its words and not its accessible name, which may be "Status".
			const QString words = m_line->text();
			const bool rich = m_line->textFormat() == Qt::RichText ||
			                  (m_line->textFormat() == Qt::AutoText && Qt::mightBeRichText(words));
			qtkit_announce(m_line, rich ? QTextDocumentFragment::fromHtml(words).toPlainText() : words);
		});
		line->installEventFilter(this);
	}

	// A label says nothing of its words changing, but is painted, and only
	// where it can be seen.
	bool eventFilter(QObject *, QEvent *event) override
	{
		if (event->type() == QEvent::Paint && m_line->text() != m_seen) {
			m_seen = m_line->text();
			m_wait.start();
		}
		return false;
	}

private:
	QLabel *m_line;
	QTimer m_wait;
	QString m_seen;
};

class calendar_namer : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() == QEvent::Polish)
			if (const QCalendarWidget *calendar = qobject_cast<QCalendarWidget *>(watched))
				name_parts(calendar);
		return false;
	}

private:
	// Found by the names Qt gives them, for style sheets.
	static void name_parts(const QCalendarWidget *calendar)
	{
		const auto name = [calendar](const char *part, const QString &words) {
			QWidget *widget = calendar->findChild<QWidget *>(QLatin1String(part));
			if (widget && widget->accessibleName().isEmpty())
				widget->setAccessibleName(words);
		};
		name("qt_calendar_prevmonth", QCoreApplication::translate("qtkit_calendar", "Previous month"));
		name("qt_calendar_nextmonth", QCoreApplication::translate("qtkit_calendar", "Next month"));
		name("qt_calendar_yearedit", QCoreApplication::translate("qtkit_calendar", "Year"));
		name("qt_calendar_calendarview", QCoreApplication::translate("qtkit_calendar", "Days of the month"));
	}
};

}

void qtkit_announce(QObject *of, const QString &words)
{
	if (!of || words.isEmpty())
		return;
	// Not the words, which may be a person's own.
	qCDebug(announce_log, "%d characters are there for a screen reader to say, of %s", int(words.size()),
	        of->metaObject()->className());
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
	QAccessibleAnnouncementEvent event(of, words);
#else
	QAccessibleEvent event(of, QAccessible::Alert);
#endif
	QAccessible::updateAccessibility(&event);
}

void qtkit_announce_changes(QLabel *line)
{
	if (line && !line->findChild<QObject *>(QStringLiteral("qtkit_line_announcer"), Qt::FindDirectChildrenOnly))
		new line_announcer(line);
}

void qtkit_name_calendars(QApplication &application)
{
	if (qtkit_once(application, "qtkit_name_calendars"))
		application.installEventFilter(new calendar_namer(&application));
}
