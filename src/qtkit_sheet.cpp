// qtkit_sheet.cpp -- see include/qtkit/qtkit_sheet.h.

#include "qtkit/qtkit_sheet.h"

#include "qtkit/qtkit_finger.h"
#include "qtkit/qtkit_style.h"
#include "qtkit/qtkit_wrapping_label.h"

#include <QAction>
#include <QCloseEvent>
#include <QEventLoop>
#include <QFrame>
#include <QGuiApplication>
#include <QItemSelectionModel>
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QListWidget>
#include <QLoggingCategory>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPersistentModelIndex>
#include <QPointer>
#include <QPushButton>
#include <QToolButton>
#include <QVBoxLayout>

#include <memory>

namespace {

Q_LOGGING_CATEGORY(sheet_log, "qtkit.sheet", QtInfoMsg)

#ifdef Q_OS_ANDROID
bool in_window = true;
#else
bool in_window = false;
#endif

QPointer<QWidget> open_one;

QString words(const char *text)
{
	return QCoreApplication::translate("qtkit_sheet", text);
}

// Over the whole window, what is behind it dimmed, with one panel at the
// bottom, where a thumb is.
class sheet : public QWidget {
public:
	sheet(QWidget *window, QWidget *under) : QWidget(window), m_window(window), m_under(under)
	{
		setObjectName(QStringLiteral("qtkit_sheet"));
		setAttribute(Qt::WA_DeleteOnClose);
		m_panel = new QFrame(this);
		m_panel->setFrameShape(QFrame::StyledPanel);
		m_panel->setAutoFillBackground(true);
		m_content = new QVBoxLayout(m_panel);
		window->installEventFilter(this);
	}

	QVBoxLayout *content() const { return m_content; }
	void on_closed(std::function<void()> closed) { m_closed = std::move(closed); }
	// Its rows changed, and with them its height.
	void place()
	{
		if (!m_window)
			return;
		setGeometry(m_window->rect());
		// Within the window's margins, which on a phone are the system's bars
		// it is drawn under; what is behind is dimmed to the edges.
		const QRect usable = rect().marginsRemoved(m_window->layout() ? m_window->layout()->contentsMargins()
		                                                              : QMargins());
		const int wide = qMin(usable.width(), 560);
		const int wanted = m_content->hasHeightForWidth() ? m_content->totalHeightForWidth(wide)
		                                                  : m_panel->sizeHint().height();
		const int high = qMin(wanted, usable.height() * 7 / 10);
		m_panel->setGeometry(usable.x() + (usable.width() - wide) / 2, usable.bottom() + 1 - high, wide, high);
	}
	void open()
	{
		place();
		raise();
		show();
	}

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (watched == m_window && event->type() == QEvent::Resize)
			place();
		return QWidget::eventFilter(watched, event);
	}

	void closeEvent(QCloseEvent *event) override
	{
		QWidget::closeEvent(event);
		if (open_one == this)
			open_one = m_under && m_under->isVisible() ? m_under : nullptr;
		// After it has stopped being the open one: what is said may open
		// another, which must not close this again on its way in.
		if (std::function<void()> said = std::exchange(m_closed, nullptr))
			said();
	}

	void paintEvent(QPaintEvent *) override
	{
		QPainter painter(this);
		painter.fillRect(rect(), QColor(0, 0, 0, 96));
	}

	// Closed by a whole tap outside it. Back's gesture begins as a finger at
	// the edge: closed by the press, it was gone when Back came, which then
	// left the program.
	void mousePressEvent(QMouseEvent *event) override { m_pressed = outside(event); }
	void mouseReleaseEvent(QMouseEvent *event) override
	{
		if (std::exchange(m_pressed, false) && outside(event))
			close();
	}

	void keyPressEvent(QKeyEvent *event) override
	{
		if (event->key() == Qt::Key_Escape)
			close();
		else
			QWidget::keyPressEvent(event);
	}

private:
	bool outside(const QMouseEvent *event) const
	{
		const QPoint at = event->position().toPoint();
		return rect().contains(at) && !m_panel->geometry().contains(at);
	}

	QPointer<QWidget> m_window;
	QPointer<QWidget> m_under;
	QFrame *m_panel;
	QVBoxLayout *m_content;
	std::function<void()> m_closed;
	bool m_pressed = false;
};

sheet *new_sheet(QWidget *context)
{
	if (!context) {
		qCWarning(sheet_log, "a sheet with no widget to say which window it goes in is not shown");
		return nullptr;
	}
	// One at a time, but for one opened from inside what is open, which goes
	// over it: a picker's own list closed the picker.
	QPointer<QWidget> under;
	if (open_one) {
		if (open_one->isAncestorOf(context))
			under = open_one;
		else
			open_one->close();
	}
	sheet *made = new sheet(context->window(), under);
	open_one = made;
	return made;
}

// As tall as its rows, where QListWidget's hint is 192 pixels whatever it
// holds.
class row_list : public QListWidget {
public:
	using QListWidget::QListWidget;
	QSize sizeHint() const override
	{
		int high = 2 * frameWidth();
		for (int row = 0; row < count(); ++row)
			high += sizeHintForRow(row);
		return QSize(QListWidget::sizeHint().width(), high);
	}
	QSize minimumSizeHint() const override { return QSize(0, 0); }

	QListWidgetItem *add(const QIcon &icon, const QString &text)
	{
		QListWidgetItem *row = new QListWidgetItem(icon, text, this);
		// A finger's height whatever the rest of the program has.
		if (qtkit_finger())
			row->setSizeHint(QSize(1, qMax(qtkit_style::k_target, fontMetrics().height() + 8)));
		return row;
	}
};

row_list *new_list(sheet *in, const QString &name, const std::function<void(QListWidgetItem *)> &act)
{
	row_list *list = new row_list(in);
	list->setObjectName(QStringLiteral("qtkit_sheet_list"));
	list->setAccessibleName(name);
	list->setFrameShape(QFrame::NoFrame);
	list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	qtkit_scroll_by_finger(list);
	in->content()->addWidget(list);
	const auto chosen = [act](QListWidgetItem *row) {
		if (row && (row->flags() & Qt::ItemIsEnabled))
			act(row);
	};
	// Once: a click is an activation as well where the desktop says one is.
	QObject::connect(list, &QListWidget::itemClicked, list, chosen);
	QObject::connect(list, &QListWidget::itemActivated, list, [chosen](QListWidgetItem *row) {
		if (QGuiApplication::mouseButtons() == Qt::NoButton)
			chosen(row);
	});
	qtkit_choose_by_screen_reader(list, [list, chosen](const QModelIndex &at) { chosen(list->item(at.row())); });
	return list;
}

// Without its mnemonic's marks; "&&" is one to be read.
QString without_marks(const QString &text)
{
	QString plain;
	for (qsizetype at = 0; at < text.size(); ++at) {
		if (text.at(at) == QLatin1Char('&')) {
			++at;
			if (at >= text.size())
				break;
		}
		plain += text.at(at);
	}
	return plain;
}

constexpr int k_action_role = Qt::UserRole + 1;
constexpr int k_back_role = Qt::UserRole + 2;

void fill(row_list *list, QMenu *menu, const QMenu *from)
{
	list->clear();
	emit menu->aboutToShow();
	if (from)
		list->add(QIcon(), QStringLiteral("\u2039 ") + without_marks(from->title()))->setData(k_back_role, true);
	for (QAction *action : menu->actions()) {
		if (!action->isVisible())
			continue;
		if (action->isSeparator()) {
			QListWidgetItem *gap = new QListWidgetItem(list);
			gap->setFlags(Qt::NoItemFlags);
			gap->setSizeHint(QSize(1, 8));
			continue;
		}
		// The shortcut after a tab is for keys.
		const QString text = without_marks(action->text()).section(QLatin1Char('\t'), 0, 0) +
		                     (action->menu() ? QStringLiteral(" \u203a") : QString());
		QListWidgetItem *row = list->add(action->icon(), text);
		row->setData(k_action_role, QVariant::fromValue<QObject *>(action));
		if (action->isCheckable())
			row->setCheckState(action->isChecked() ? Qt::Checked : Qt::Unchecked);
		// Shown as it is, and not turned by a tap on its box.
		row->setFlags(action->isEnabled() ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::ItemIsSelectable);
	}
}

// `chosen` is told the action, or null, as the sheet closes and before the
// action runs.
void menu_sheet(QMenu *menu, QWidget *context, std::function<void(QAction *)> chosen)
{
	sheet *made = new_sheet(context);
	if (!made) {
		chosen(nullptr);
		return;
	}
	auto picked = std::make_shared<QPointer<QAction>>();
	auto opened = std::make_shared<QList<QPointer<QMenu>>>();
	opened->append(menu);
	auto list = std::make_shared<QPointer<row_list>>();
	const auto show = [made, list, opened] {
		if (opened->constLast())
			fill(*list, opened->constLast(), opened->size() > 1 ? opened->at(opened->size() - 2).data() : nullptr);
		(*list)->updateGeometry();
		made->content()->invalidate();
		made->place();
	};
	const QString title = without_marks(menu->title());
	*list = new_list(made, title.isEmpty() ? words("Menu") : title, [=](QListWidgetItem *row) {
		if (row->data(k_back_role).toBool()) {
			opened->removeLast();
			// Later: the row clicked is one of those to go.
			QMetaObject::invokeMethod(made, show, Qt::QueuedConnection);
			return;
		}
		QAction *action = qobject_cast<QAction *>(row->data(k_action_role).value<QObject *>());
		if (!action)
			return;
		if (action->menu()) {
			opened->append(action->menu());
			QMetaObject::invokeMethod(made, show, Qt::QueuedConnection);
			return;
		}
		*picked = action;
		made->close();
	});
	const QPointer<QMenu> owner(menu);
	made->on_closed([chosen = std::move(chosen), picked, owner] {
		const QPointer<QAction> action = *picked;
		chosen(action);
		if (action)
			action->trigger();
		// One made for this use frees itself as it closes, and was never
		// opened.
		if (owner) {
			emit owner->aboutToHide();
			if (owner && owner->testAttribute(Qt::WA_DeleteOnClose))
				owner->deleteLater();
		}
	});
	show();
	made->open();
	(*list)->setFocus();
}

class bar_router : public QObject {
public:
	explicit bar_router(QMenuBar *bar) : QObject(bar), m_bar(bar) {}

protected:
	bool eventFilter(QObject *, QEvent *event) override
	{
		switch (event->type()) {
		case QEvent::MouseButtonPress: {
			const QPoint at = static_cast<QMouseEvent *>(event)->position().toPoint();
			if (QAction *title = m_bar->actionAt(at); title && title->menu() && title->isEnabled())
				qtkit_popup_menu(title->menu(), m_bar, m_bar->mapToGlobal(at));
			return true;
		}
		// The keys' way into the bar would open Qt's own.
		case QEvent::MouseButtonRelease:
		case QEvent::MouseButtonDblClick:
		case QEvent::MouseMove:
		case QEvent::Shortcut:
		case QEvent::ShortcutOverride:
		case QEvent::KeyPress:
			return true;
		default:
			return false;
		}
	}

private:
	QMenuBar *m_bar;
};

}

bool qtkit_in_window()
{
	return in_window;
}

void qtkit_set_in_window(bool on)
{
	in_window = on;
}

void qtkit_popup_menu(QMenu *menu, QWidget *context, const QPoint &global)
{
	if (in_window)
		menu_sheet(menu, context, [](QAction *) {});
	else
		menu->popup(global);
}

QAction *qtkit_exec_menu(QMenu *menu, QWidget *context, const QPoint &global)
{
	if (!in_window)
		return menu->exec(global);
	QEventLoop loop;
	QPointer<QAction> result;
	bool done = false;
	menu_sheet(menu, context, [&](QAction *chosen) {
		result = chosen;
		done = true;
		loop.quit();
	});
	if (!done)
		loop.exec();
	return result;
}

void qtkit_attach_menu(QToolButton *button, QMenu *menu)
{
	if (!in_window) {
		button->setPopupMode(QToolButton::InstantPopup);
		button->setMenu(menu);
		return;
	}
	QObject::connect(button, &QToolButton::clicked, menu, [button, menu] {
		qtkit_popup_menu(menu, button, button->mapToGlobal(QPoint(0, button->height())));
	});
}

void qtkit_route_menu_bar(QMenuBar *bar)
{
	if (in_window)
		bar->installEventFilter(new bar_router(bar));
}

void qtkit_show_message(QWidget *context, const QString &title, const QString &text, Qt::TextFormat format)
{
	if (!in_window) {
		QMessageBox *box = new QMessageBox(QMessageBox::NoIcon, title, text, QMessageBox::Ok, context);
		box->setTextFormat(format);
		box->setAttribute(Qt::WA_DeleteOnClose);
		box->open();
		return;
	}
	sheet *made = new_sheet(context);
	if (!made)
		return;
	QLabel *heading = new QLabel(title, made);
	heading->setTextFormat(Qt::PlainText);
	QFont bold = heading->font();
	bold.setBold(true);
	heading->setFont(bold);
	qtkit_wrapping_label *body = new qtkit_wrapping_label(made);
	body->setObjectName(QStringLiteral("qtkit_sheet_text"));
	body->setTextFormat(format);
	body->setText(text);
	QPushButton *ok = new QPushButton(words("OK"), made);
	ok->setObjectName(QStringLiteral("qtkit_sheet_ok"));
	if (qtkit_finger())
		ok->setMinimumHeight(qtkit_style::k_target);
	QObject::connect(ok, &QPushButton::clicked, made, &QWidget::close);
	made->content()->addWidget(heading);
	made->content()->addWidget(body);
	made->content()->addWidget(ok, 0, Qt::AlignRight);
	made->open();
	ok->setFocus();
}

void qtkit_combo_box::showPopup()
{
	if (!qtkit_combo_sheet(this))
		QComboBox::showPopup();
}

bool qtkit_combo_sheet(QComboBox *combo)
{
	if (!in_window)
		return false;
	sheet *made = new_sheet(combo);
	const QPointer<QComboBox> still(combo);
	auto list = std::make_shared<QPointer<row_list>>();
	*list = new_list(made, combo->accessibleName().isEmpty() ? words("Choose") : combo->accessibleName(),
	                 [made, still, list](QListWidgetItem *row) {
		const int chosen = (*list)->row(row);
		made->close();
		if (!still)
			return;
		still->setCurrentIndex(chosen);
		emit still->activated(chosen);
		if (still)
			emit still->textActivated(still->itemText(chosen));
	});
	const QAbstractItemModel *model = combo->model();
	for (int at = 0; at < combo->count(); ++at) {
		QListWidgetItem *row = (*list)->add(combo->itemIcon(at), combo->itemText(at));
		row->setCheckState(at == combo->currentIndex() ? Qt::Checked : Qt::Unchecked);
		const bool can = model->flags(model->index(at, combo->modelColumn(), combo->rootModelIndex()))
		                     .testFlag(Qt::ItemIsEnabled);
		row->setFlags(can ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::ItemIsSelectable);
	}
	// Current and not selected: the one selected row of a list cannot be
	// selected again, which is how a screen reader would choose it.
	(*list)->setCurrentRow(combo->currentIndex(), QItemSelectionModel::NoUpdate);
	made->open();
	(*list)->setFocus();
	(*list)->scrollToItem((*list)->currentItem());
	return true;
}

QWidget *qtkit_open_sheet()
{
	return open_one && open_one->isVisible() ? open_one.data() : nullptr;
}

void qtkit_note_open_sheet(QWidget *overlay)
{
	if (open_one && open_one != overlay)
		open_one->close();
	open_one = overlay;
}

namespace {

// Tells a screen reader's selection by what does not come with it: a mouse
// or a finger selects with a button down, and the keys move the current row
// before they select.
class reader_chooser : public QObject {
public:
	reader_chooser(QAbstractItemView *view, std::function<void(const QModelIndex &)> act)
	    : QObject(view), m_view(view), m_act(std::move(act)), m_current(view->currentIndex())
	{
		QItemSelectionModel *rows = view->selectionModel();
		connect(rows, &QItemSelectionModel::currentChanged, this, [this](const QModelIndex &now) {
			m_current = now;
			if (!same_row(now, m_last))
				m_last = QPersistentModelIndex();
		});
		connect(rows, &QItemSelectionModel::selectionChanged, this,
		        [this](const QItemSelection &on, const QItemSelection &) { selected(on); });
	}

private:
	static bool same_row(const QModelIndex &a, const QModelIndex &b)
	{
		return a.isValid() && b.isValid() && a.row() == b.row() && a.parent() == b.parent();
	}

	void selected(const QItemSelection &on)
	{
		// Clearing chooses nothing: a list emptied keeps its current row.
		if (on.isEmpty()) {
			if (!m_view->selectionModel()->hasSelection())
				m_last = QPersistentModelIndex();
			return;
		}
		if (QGuiApplication::mouseButtons() != Qt::NoButton || m_view->currentIndex() != m_current || m_waiting)
			return;
		m_waiting = true;
		// Once it has settled, a single selection clearing first; and not
		// from inside its own signal, as the choice may fill the list anew.
		QMetaObject::invokeMethod(this, &reader_chooser::settle, Qt::QueuedConnection);
	}

	void settle()
	{
		m_waiting = false;
		const QModelIndexList picked = m_view->selectionModel()->selectedIndexes();
		// The row it chose last, again: a selection widened to the row by
		// what it did, and no second tap.
		if (picked.isEmpty() || same_row(picked.constFirst(), m_last))
			return;
		const QPersistentModelIndex row = picked.constFirst().siblingAtColumn(0);
		m_view->selectionModel()->setCurrentIndex(picked.constFirst(), QItemSelectionModel::NoUpdate);
		m_last = row;
		if (m_act && row.isValid())
			m_act(row);
	}

	QAbstractItemView *m_view;
	std::function<void(const QModelIndex &)> m_act;
	QPersistentModelIndex m_current;
	QPersistentModelIndex m_last;
	bool m_waiting = false;
};

}

void qtkit_choose_by_screen_reader(QAbstractItemView *view, std::function<void(const QModelIndex &)> act)
{
	if (view && view->selectionModel())
		new reader_chooser(view, std::move(act));
}

void qtkit_name_clear_button(QLineEdit *field)
{
	for (QToolButton *button : field->findChildren<QToolButton *>())
		if (button->accessibleName().isEmpty())
			button->setAccessibleName(words("Clear: %1").arg(field->accessibleName()));
}
