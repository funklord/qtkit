// qtkit_find_bar.cpp -- see include/qtkit/qtkit_find_bar.h.

#include "qtkit/qtkit_find_bar.h"

#include "qtkit/qtkit_field.h"
#include "qtkit/qtkit_style.h"

#include <QGuiApplication>
#include <QHBoxLayout>
#include <QInputMethod>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QStyle>
#include <QTimer>
#include <QToolButton>

qtkit_find_bar::qtkit_find_bar(QWidget *parent)
    : QWidget(parent), m_field(new QLineEdit), m_case(new QToolButton), m_count(new QLabel)
{
	QHBoxLayout *row = new QHBoxLayout(this);
	m_field->setObjectName(QStringLiteral("find_field"));
	m_field->setPlaceholderText(tr("Find"));
	m_field->setAccessibleName(tr("Find"));
	m_field->setClearButtonEnabled(true);
	qtkit_enter_key(m_field, Qt::EnterKeySearch);
	row->addWidget(m_field, 1);

	// As wide as its longest fixed words: it changes with every letter, and
	// the buttons beside it would move.
	m_count->setObjectName(QStringLiteral("find_count"));
	m_count->setTextFormat(Qt::PlainText);
	fit_count();
	row->addWidget(m_count);

	m_case->setObjectName(QStringLiteral("find_case"));
	m_case->setText(QStringLiteral("Aa"));
	m_case->setAccessibleName(tr("Match case"));
	m_case->setToolTip(tr("Match case"));
	m_case->setCheckable(true);
	m_case->hide();
	row->addWidget(m_case);

	// The style's pictures, as a phone's font had no arrow and drew a box.
	const auto button = [&](const char *name, QStyle::StandardPixmap icon, const QString &what, const QString &tip) {
		QToolButton *made = new QToolButton;
		made->setObjectName(QLatin1String(name));
		made->setIcon(style()->standardIcon(icon));
		made->setAccessibleName(what);
		made->setToolTip(tip);
		row->addWidget(made);
		return made;
	};
	const QToolButton *back =
	    button("find_previous", QStyle::SP_ArrowUp, tr("Previous match"), tr("Previous match (Shift+Enter)"));
	const QToolButton *on = button("find_next", QStyle::SP_ArrowDown, tr("Next match"), tr("Next match (Enter)"));
	const QToolButton *close =
	    button("find_close", QStyle::SP_DialogCloseButton, tr("Close"), tr("Close (Esc)"));

	connect(m_field, &QLineEdit::textChanged, this, [this](const QString &text) {
		if (text.isEmpty())
			m_count->clear();
		Q_EMIT search(text, true, true);
	});
	connect(m_case, &QToolButton::toggled, this, [this] {
		if (!text().isEmpty())
			Q_EMIT search(text(), true, true);
	});
	connect(back, &QToolButton::clicked, this, [this] { go(false); });
	connect(on, &QToolButton::clicked, this, [this] { go(true); });
	connect(close, &QToolButton::clicked, this, &qtkit_find_bar::dismiss);
	// Return too comes to keyPressEvent(), after the field has had it.
	fit_finger();
	hide();
}

// By the bar itself and not by the style alone, which a program may not have
// on (beerssh, 2026-12-20: they stood 23 to 28 pixels). As wide as they are
// tall would leave the words no room on a phone.
void qtkit_find_bar::fit_finger()
{
	constexpr int wide = 40;
	const bool touch = qtkit_touch();
	for (QWidget *each : findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
		if (each == m_count)
			continue;
		const QSize least(touch && each != m_field ? wide : 0, touch ? qtkit_style::k_target : 0);
		if (each->minimumSize() != least)
			each->setMinimumSize(least);
	}
}

// So that the buttons after it stay where they are.
void qtkit_find_bar::fit_count()
{
	m_count->setMinimumWidth(m_count->fontMetrics().horizontalAdvance(tr("No matches")) + 4);
}

void qtkit_find_bar::changeEvent(QEvent *event)
{
	QWidget::changeEvent(event);
	if (event->type() == QEvent::FontChange || event->type() == QEvent::StyleChange)
		fit_count();
	// qtkit_set_touch() says so by this one.
	if (event->type() == QEvent::StyleChange)
		fit_finger();
}

void qtkit_find_bar::begin()
{
	show();
	m_field->setFocus();
	m_field->selectAll();
#ifdef Q_OS_ANDROID
	// Android brings its keyboard up for a finger on the field, and this was
	// asked for by a button or a menu, which has the focus until it is gone.
	QTimer::singleShot(150, m_field, [field = m_field] {
		if (field->hasFocus())
			QGuiApplication::inputMethod()->show();
	});
#endif
	if (!text().isEmpty())
		Q_EMIT search(text(), true, true);
}

QString qtkit_find_bar::text() const
{
	return m_field->text();
}

void qtkit_find_bar::offer_case()
{
	m_case->show();
}

bool qtkit_find_bar::case_matters() const
{
	return m_case->isChecked();
}

void qtkit_find_bar::set_result(int current, int total)
{
	if (text().isEmpty())
		m_count->clear();
	else
		m_count->setText(total <= 0 ? tr("No matches") : tr("%1 of %2").arg(current).arg(total));
}

void qtkit_find_bar::clear_result()
{
	m_count->clear();
}

void qtkit_find_bar::go(bool forward)
{
	if (!text().isEmpty())
		Q_EMIT search(text(), forward, false);
}

void qtkit_find_bar::dismiss()
{
	hide();
	Q_EMIT dismissed();
}

void qtkit_find_bar::keyPressEvent(QKeyEvent *event)
{
	switch (event->key()) {
	case Qt::Key_Escape:
		dismiss();
		return;
	case Qt::Key_Return:
	case Qt::Key_Enter:
		// And no further: a dialog's default button would have it.
		if (m_field->hasFocus())
			go(!event->modifiers().testFlag(Qt::ShiftModifier));
		return;
	default:
		QWidget::keyPressEvent(event);
	}
}
