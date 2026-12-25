// qtkit_announce.cpp -- see include/qtkit/qtkit_announce.h.

#include "qtkit/qtkit_announce.h"

#include <QAccessible>
#include <QEvent>
#include <QLabel>
#include <QLoggingCategory>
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
			// What it is called where it is, without a rich text's marks.
			const QAccessibleInterface *read = QAccessible::queryAccessibleInterface(m_line);
			qtkit_announce(m_line, read ? read->text(QAccessible::Name) : m_line->text());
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
