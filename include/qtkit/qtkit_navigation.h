// qtkit_navigation.h -- a window's pages on a phone: tabs in a strip that
// scrolls under a finger, and a bar along the bottom (project.md,
// *Navigation*). With qtkit_set_touch() both are a finger's size, and under
// a mouse a line high.

#ifndef QTKIT_NAVIGATION_H
#define QTKIT_NAVIGATION_H

#include <QIcon>
#include <QList>
#include <QString>
#include <QWidget>

class QButtonGroup;
class QHBoxLayout;
class QScrollArea;
class QTabWidget;
class QToolButton;

// Tabs with their names whole, in a strip dragged along when they do not all
// fit. A QTabBar there cuts them to "Ch...", "Set...", and hides the rest
// behind arrows a few pixels wide.
class qtkit_tab_strip : public QWidget {
	Q_OBJECT

public:
	explicit qtkit_tab_strip(QWidget *parent = nullptr);

	// In place of `tabs`' own bar, which is hidden: its names, its current
	// page, and what becomes of them. Made once its tabs are there, and put
	// by the caller where it is to be.
	static qtkit_tab_strip *in_place_of(QTabWidget *tabs, QWidget *parent = nullptr);

	int add_tab(const QString &text);
	void set_tab_text(int index, const QString &text);
	int count() const { return int(m_tabs.size()); }
	int current_index() const { return m_current; }
	QString tab_text(int index) const;
	// Whether there is more than fits.
	bool scrolls() const;

	QSize sizeHint() const override;
	QSize minimumSizeHint() const override;

public:
	// Brought into sight as well.
	Q_SLOT void set_current_index(int index);

Q_SIGNALS:
	void current_changed(int index);

protected:
	void resizeEvent(QResizeEvent *event) override;
	void changeEvent(QEvent *event) override;
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	void fit();

	QScrollArea *m_scroll;
	QWidget *m_row;
	QHBoxLayout *m_layout;
	QButtonGroup *m_group;
	QList<QToolButton *> m_tabs;
	int m_current = -1;
	bool m_bar = false;
};

// The sections of a program along the bottom of a phone, where the thumb
// is: an icon over a word for each, five at most; beside it where a mouse has
// the width. Each button stands for a
// section, a number of the program's own, so they may be in another order
// than the pages; a section with no button leaves none of them lit.
class qtkit_bottom_bar : public QWidget {
	Q_OBJECT

public:
	explicit qtkit_bottom_bar(QWidget *parent = nullptr);

	void add_section(const QIcon &icon, const QString &label, int section);
	// Say, with a count of what waits there.
	void set_label(int section, const QString &label);
	int count() const { return int(m_buttons.size()); }
	// -1 where the section shown has no button.
	int current_section() const;
	QToolButton *button_for(int section) const;
	QSize minimumSizeHint() const override;

public:
	Q_SLOT void set_current_section(int section);

Q_SIGNALS:
	// Somebody chose it, and not set_current_section().
	void section_chosen(int section);

protected:
	void resizeEvent(QResizeEvent *event) override;
	void changeEvent(QEvent *event) override;

private:
	void fit();

	QHBoxLayout *m_row;
	QList<QToolButton *> m_buttons;
	QList<int> m_sections;
};

#endif
