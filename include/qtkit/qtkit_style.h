// qtkit_style.h -- the one style a program's windows are drawn with: the
// desktop's, with three things mended (project.md, *The style*).
//
//   - Under a mouse, layouts are four pixels from their edge and between
//     their parts, where Qt's are nine and six, met again in every page
//     inside a page; and a table's rows are as tall as their text, where
//     Qt's are 30 pixels. A layout or a table that says its own keeps it.
//   - Where there is a finger, both are left as Qt has them.
//   - On a dark ground Fusion outlines a tick box in black on near-black, so
//     an unticked one cannot be seen. It is outlined again, halfway to the
//     text's colour.
//
// A program following the desktop with qtkit_theme has it already, kept on
// when the desktop turns dark. One that sets its own styles calls
// qtkit_style::install() after each.
//
// Not for a program drawing on a terminal with qtty, where four pixels are
// four cells: such a program calls neither.

#ifndef QTKIT_STYLE_H
#define QTKIT_STYLE_H

#include <QProxyStyle>
#include <QString>

class QApplication;

// Whether there is a finger to press with: Android, or a computer one of
// whose screens takes touch. Not whether the program shows a phone's layout,
// which a person may choose for a narrow window under a mouse.
bool qtkit_finger();

// A test's word on it, a test having no devices: 1, 0, or -1 to ask the
// devices again. Before the widgets it is to reach are made.
void qtkit_set_finger(int there);

class qtkit_style : public QProxyStyle {
public:
	// What is round a layout and between its parts under a mouse, as
	// Trinity's programs have it.
	static constexpr int k_gap = 4;

	// Over the style of this name, one of QStyleFactory::keys().
	explicit qtkit_style(const QString &base);

	// Over the application's style, or over `base` in its place. Nothing is
	// done where it is there already. False, and the style left alone, where
	// there is nothing to make it over: a style of the program's own has no
	// name to make another by.
	static bool install(QApplication &application, const QString &base = QString());

	int pixelMetric(PixelMetric metric, const QStyleOption *option = nullptr,
	                const QWidget *widget = nullptr) const override;
	int layoutSpacing(QSizePolicy::ControlType a, QSizePolicy::ControlType b,
	                  Qt::Orientation orientation, const QStyleOption *option = nullptr,
	                  const QWidget *widget = nullptr) const override;
	void drawPrimitive(PrimitiveElement element, const QStyleOption *option,
	                   QPainter *painter, const QWidget *widget = nullptr) const override;
	using QProxyStyle::polish;
	using QProxyStyle::unpolish;
	void polish(QWidget *widget) override;
	void unpolish(QWidget *widget) override;

protected:
	// A table's font changed: its rows are asked for again.
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	QString m_base;
};

#endif
