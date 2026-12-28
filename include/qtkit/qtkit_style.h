// qtkit_style.h -- the one style a program's windows are drawn with: the
// desktop's, with these things mended (project.md, *The style*).
//
//   - Under a mouse, layouts are four pixels from their edge and between
//     their parts, where Qt's are nine and six, met again in every page
//     inside a page; and a table's rows are as tall as their text, where
//     Qt's are 30 pixels. A layout or a table that says its own keeps it.
//   - Where there is a finger, both are left as Qt has them.
//   - On a dark ground Fusion outlines a tick box in black on near-black, so
//     an unticked one cannot be seen. It is outlined again, halfway to the
//     text's colour.
//   - A button that is on, or held down, is a shade from one that is not; its
//     fill is taken far enough from the button's colour to be seen.
//   - An icon that cannot be pressed keeps its shape: grey, as Qt has it, and
//     half as faded.
//   - With qtkit_set_touch(), what a finger presses is 48 pixels tall, and
//     what is pressed inside a control as wide: a number field has a minus and
//     a plus beside each other for two arrows of 14 by 21.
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

// Controls at a finger's size, for a phone's layout: buttons, fields, boxes,
// tabs, sliders, menu items and the rows of lists at least 48 pixels tall,
// and no frame left on what was tapped. Only where there is a finger,
// whatever is asked: a phone's layout under a mouse had every row twice the
// height of the programs beside it. Off until asked for, since a computer
// with a touchscreen is mostly used without it. Every widget asks its size
// again, so it can be turned with the layout.
void qtkit_set_touch(bool on);
// Whether the controls are a finger's size now.
bool qtkit_touch();

class qtkit_style : public QProxyStyle {
public:
	// What is round a layout and between its parts under a mouse, as
	// Trinity's programs have it.
	static constexpr int k_gap = 4;
	// What a finger can hit, as Android's and Apple's guidelines have it.
	static constexpr int k_target = 48;
	// A scroll bar's breadth then. Its whole reach is no target: a finger beside
	// it scrolls what it is the bar of (qtkit_finger.h).
	static constexpr int k_bar = 20;
	// Between two panes: 48 would be an empty strip across a phone.
	static constexpr int k_handle = 24;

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
	void drawItemText(QPainter *painter, const QRect &rect, int flags, const QPalette &palette, bool enabled,
	                  const QString &text, QPalette::ColorRole role = QPalette::NoRole) const override;
	QRect subElementRect(SubElement element, const QStyleOption *option, const QWidget *widget = nullptr) const override;
	void drawControl(ControlElement element, const QStyleOption *option, QPainter *painter,
	                 const QWidget *widget = nullptr) const override;
	void drawComplexControl(ComplexControl control, const QStyleOptionComplex *option,
	                        QPainter *painter, const QWidget *widget = nullptr) const override;
	QRect subControlRect(ComplexControl control, const QStyleOptionComplex *option, SubControl part,
	                     const QWidget *widget = nullptr) const override;
	QSize sizeFromContents(ContentsType type, const QStyleOption *option, const QSize &size,
	                       const QWidget *widget = nullptr) const override;
	QPixmap generatedIconPixmap(QIcon::Mode mode, const QPixmap &pixmap,
	                            const QStyleOption *option) const override;

	// The words on a chosen row, black or white, where the palette's own do
	// not read on its highlight (under 4.5 to 1); and a field's hint, half
	// its text, where that is lost on its ground. Android's palettes have
	// both faults. A desktop's highlight is a person's choice and is left:
	// polish() does the first on Android alone.
	static void mend_highlighted_text(QPalette &palette);
	static void mend_placeholder(QPalette &palette);
	// And disabled words of the enabled ones' colour, as Qt has Android's.
	static void mend_disabled_text(QPalette &palette);

	QPalette standardPalette() const override;
	void polish(QPalette &palette) override;
	using QProxyStyle::polish;
	using QProxyStyle::unpolish;
	void polish(QWidget *widget) override;
	void unpolish(QWidget *widget) override;

protected:
	// A table's font changed: its rows are asked for again.
	bool eventFilter(QObject *watched, QEvent *event) override;

private:
	// How wide the minus and the plus of a number field are, and the arrow of a
	// list that can be written in; 0 where they are the base style's.
	int step_width(const QStyleOptionComplex *option, const QWidget *widget) const;
	int arrow_width(const QStyleOptionComplex *option, const QWidget *widget) const;

	QString m_base;
	mutable bool m_drawing_row = false;
};

#endif
