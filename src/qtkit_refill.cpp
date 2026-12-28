// qtkit_refill.cpp -- see include/qtkit/qtkit_refill.h.

#include "qtkit/qtkit_refill.h"

#include "qtkit/qtkit_sheet.h"

#include <QAbstractItemView>
#include <QAbstractScrollArea>
#include <QApplication>
#include <QComboBox>
#include <QLineEdit>
#include <QLoggingCategory>
#include <QMouseEvent>
#include <QSignalBlocker>

namespace {

Q_LOGGING_CATEGORY(refill_log, "qtkit.refill", QtInfoMsg)

constexpr int longest_press = 10000;

// A copy: the view may be gone, and its refill with it, before it is done.
void call(std::function<void()> fill)
{
	fill();
}

}

qtkit_refill::qtkit_refill(QWidget *view, std::function<void()> fill)
    : QObject(view), m_view(view), m_fill(std::move(fill))
{
	QAbstractScrollArea *area = qobject_cast<QAbstractScrollArea *>(view);
	(area ? area->viewport() : view)->installEventFilter(this);
	// Looked at rather than told of: a menu, a combo box's list and a sheet
	// each end in a way of their own, and only while something is owed.
	m_owed.setInterval(50);
	connect(&m_owed, &QTimer::timeout, this, [this] {
		if (held())
			return;
		m_owed.stop();
		call(m_fill);
	});
}

bool qtkit_refill::held() const
{
	// A menu opened by the press takes its release, and the view never has it.
	if (QApplication::activePopupWidget())
		m_pressed.invalidate();
	if (m_pressed.isValid() && m_pressed.elapsed() < longest_press)
		return true;
	// A list that is itself in the popup or the sheet is not kept by it.
	const QWidget *popup = QApplication::activePopupWidget(), *sheet = qtkit_open_sheet();
	return (popup && popup != m_view->window()) || (sheet && sheet != m_view && !sheet->isAncestorOf(m_view));
}

void qtkit_refill::ask()
{
	if (held()) {
		if (!m_owed.isActive())
			qCDebug(refill_log, "%s is not filled again before it is let go of", m_view->metaObject()->className());
		m_owed.start();
		return;
	}
	m_owed.stop();
	call(m_fill);
}

bool qtkit_refill::eventFilter(QObject *watched, QEvent *event)
{
	switch (event->type()) {
	case QEvent::ContextMenu:
		// Asked after the press on Linux, whose release its menu then takes.
		m_pressed.invalidate();
		break;
	case QEvent::MouseButtonPress:
	case QEvent::MouseButtonDblClick:
	case QEvent::TouchBegin:
		m_pressed.start();
		break;
	case QEvent::MouseButtonRelease:
		if (static_cast<QMouseEvent *>(event)->buttons() != Qt::NoButton)
			break;
		Q_FALLTHROUGH();
	case QEvent::TouchEnd:
	// Of a row dragged, whose release the drag took.
	case QEvent::Drop:
	case QEvent::TouchCancel:
	case QEvent::Hide:
		// The view has yet to take the release, and a program that fills on
		// each click asks within it.
		QTimer::singleShot(0, this, [this, began = m_pressed] {
			if (began == m_pressed)
				m_pressed.invalidate();
		});
		break;
	default:
		break;
	}
	return QObject::eventFilter(watched, event);
}

bool qtkit_fill_combo(QComboBox *combo, const QList<qtkit_combo_item> &items, std::optional<int> chosen)
{
	constexpr int more_role = Qt::UserRole + 1;
	const QWidget *sheet = qtkit_open_sheet();
	if (combo->view()->isVisible() || (sheet && !sheet->isAncestorOf(combo))) {
		qCDebug(refill_log, "\"%s\" is open; its %d entries wait for the next look", qPrintable(combo->objectName()),
		        int(items.size()));
		return false;
	}
	bool same = combo->count() == items.size();
	for (int at = 0; same && at < items.size(); ++at)
		same = combo->itemText(at) == items.at(at).text && combo->itemData(at) == items.at(at).data &&
		       combo->itemData(at, more_role) == items.at(at).more;
	const int row = combo->currentIndex();
	const bool was_empty = combo->count() == 0;
	if (same && (!chosen || *chosen == row))
		return false;
	const QString text = combo->currentText(), chosen_text = combo->itemText(row);
	// Emptying it puts the cursor at the end, and ends a phone's word.
	if (!chosen && combo->isEditable() && combo->lineEdit()->hasFocus() && text != chosen_text) {
		qCDebug(refill_log, "\"%s\" is being written in; its %d entries wait for the next look",
		        qPrintable(combo->objectName()), int(items.size()));
		return false;
	}
	const QVariant data = combo->itemData(row);
	const auto same_as_chosen = [&](int at) {
		return data.isValid() ? combo->itemData(at) == data : combo->itemText(at) == chosen_text;
	};
	// Two sound cards of one name: which of them it is.
	int before = 0;
	for (int at = 0; at < row; ++at)
		before += same_as_chosen(at);
	{
		const QSignalBlocker quiet(combo);
		if (!same) {
			combo->clear();
			for (const qtkit_combo_item &item : items) {
				combo->addItem(item.text, item.data);
				if (item.more.isValid())
					combo->setItemData(combo->count() - 1, item.more, more_role);
			}
		}
		int now = chosen.value_or(was_empty && !items.isEmpty() ? 0 : -1);
		if (!chosen && row >= 0) {
			for (int at = 0; at < combo->count() && before >= 0; ++at)
				if (same_as_chosen(at)) {
					now = at;
					--before;
				}
			if (now < 0 && combo->count() > 0)
				now = 0;
		}
		combo->setCurrentIndex(now);
		// What was being typed is none of the entries'.
		if (!chosen && combo->isEditable() && text != chosen_text)
			combo->setEditText(text);
	}
	if (combo->currentIndex() != row || combo->itemData(combo->currentIndex()) != data ||
	    combo->itemText(combo->currentIndex()) != chosen_text)
		Q_EMIT combo->currentIndexChanged(combo->currentIndex());
	if (combo->currentText() != text)
		Q_EMIT combo->currentTextChanged(combo->currentText());
	return true;
}
