// qtkit_wrapping_check.h -- a check box and a radio button whose sentence
// wraps (project.md, *The wrapping label*).
//
// Qt's keep it on one line and ask for the whole of it as their least width,
// so "Arm a confirm window; the change is undone unless confirmed" was the
// least width of its dialog, and wider than a phone. These ask for one line
// where there is room, and for the lines it takes where there is not. text()
// is as it was given.

#ifndef QTKIT_WRAPPING_CHECK_H
#define QTKIT_WRAPPING_CHECK_H

#include <QCheckBox>
#include <QFontMetrics>
#include <QList>
#include <QRadioButton>

#include <optional>

// One of the two below. `button` is Qt's class.
template <class button> class qtkit_wrapping : public button {
public:
	explicit qtkit_wrapping(QWidget *parent = nullptr) : qtkit_wrapping(QString(), parent) {}
	explicit qtkit_wrapping(const QString &text, QWidget *parent = nullptr);

	int heightForWidth(int width) const override;
	QSize minimumSizeHint() const override;

protected:
	void initStyleOption(QStyleOptionButton *option) const override;
	void resizeEvent(QResizeEvent *event) override;

private:
	// What is beside the words: the box, its gap and an icon.
	int beside() const;
	// The text in lines of `width`; and the widest part of it there is no
	// breaking. Asked several times for each layout, and slow to work out.
	const QString &lines(int width) const;
	int widest_part() const;
	void know() const;

	struct broken_at {
		int width;
		QString lines;
	};
	mutable QString m_known_text;
	mutable std::optional<QFontMetrics> m_known_font;
	mutable QList<broken_at> m_known;
	mutable int m_widest = -1;
	bool m_laid_out = false;
};

using qtkit_wrapping_check = qtkit_wrapping<QCheckBox>;
using qtkit_wrapping_radio = qtkit_wrapping<QRadioButton>;

extern template class qtkit_wrapping<QCheckBox>;
extern template class qtkit_wrapping<QRadioButton>;

#endif
