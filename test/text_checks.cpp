#include "text_checks.h"

#include "check.h"
#include "qtkit/qtkit_font.h"
#include "qtkit/qtkit_text_size.h"
#include "qtkit/qtkit_theme.h"

#include <QApplication>
#include <QDir>
#include <QEvent>
#include <QFile>
#include <QFontDatabase>
#include <QFontInfo>
#include <QGlyphRun>
#include <QLabel>
#include <QPushButton>
#include <QTemporaryDir>
#include <QTextLayout>
#include <QVBoxLayout>
#include <QWidget>

#include <cstdio>

namespace {

void test_tde_font()
{
	QTemporaryDir home;
	const QString folder = home.path() + QStringLiteral("/share/config");
	QDir().mkpath(folder);
	const auto tde_says = [&](const char *text) {
		QFile file(folder + QStringLiteral("/kdeglobals"));
		check(file.open(QIODevice::WriteOnly) && file.write(text) >= 0, "a kdeglobals is written");
	};
	const QByteArray home_was = qgetenv("TDEHOME"), desktop_was = qgetenv("XDG_CURRENT_DESKTOP");
	const QByteArray theme_was = qgetenv("QT_QPA_PLATFORMTHEME");
	qputenv("TDEHOME", home.path().toLocal8Bit());
	qputenv("XDG_CURRENT_DESKTOP", "TDE");
	qunsetenv("QT_QPA_PLATFORMTHEME");
	const QFont was = QApplication::font();
	const QFont given = QFontDatabase::systemFont(QFontDatabase::GeneralFont);
	QApplication::setFont(given);

	tde_says("[Other]\nfont=Serif,30,-1,5,50,0,0,0,0,0\n[General]\nmenuFont=Serif,20,-1,5,50,0,0,0,0,0\n"
	         "font=Sans Serif,7,-1,5,75,0,0,0,0,0\nfixed=Courier,21,-1,5,50,0,0,0,0,0\n");
	qputenv("XDG_CURRENT_DESKTOP", "GNOME");
	check(!qtkit_follow_desktop_font() && QApplication::font() == given, "another desktop's session keeps Qt's font");
	check(qtkit_fixed_font().family() != QLatin1String("Courier"), "and its fixed one");
	qputenv("XDG_CURRENT_DESKTOP", "TDE");
	qputenv("QT_QPA_PLATFORMTHEME", "qt6ct");
	check(!qtkit_follow_desktop_font(), "as does a platform theme somebody named");
	qunsetenv("QT_QPA_PLATFORMTHEME");
	check(qtkit_follow_desktop_font() && qFuzzyCompare(QApplication::font().pointSizeF(), 7.0) &&
	          QApplication::font().weight() == QFont::Bold && QApplication::font().family() == QLatin1String("Sans Serif"),
	      "on TDE the text is in the font chosen there, and no other section's");
	check(qtkit_fixed_font().family() == QLatin1String("Courier") && qFuzzyCompare(qtkit_fixed_font().pointSizeF(), 7.0),
	      "and the fixed one is its family at the text's size");

	QFont chosen = given;
	chosen.setPointSizeF(15);
	QApplication::setFont(chosen);
	check(!qtkit_follow_desktop_font() && QApplication::font() == chosen, "a font the program chose is kept");
	QApplication::setFont(given);
	for (const char *bad : { "[General]\nfont=\n", "[General]\nfont=Sans Serif\n", "[General]\nfont=Sans,0,-1,5,50,0,0,0,0,0\n",
	                         "[General]\nfont=,8,-1,5,50,0,0,0,0,0\n", "" }) {
		tde_says(bad);
		check(!qtkit_follow_desktop_font() && QApplication::font() == given, "what is no font changes nothing");
	}
	QApplication::setFont(was);
	qputenv("TDEHOME", home_was);
	qputenv("XDG_CURRENT_DESKTOP", desktop_was);
	if (!theme_was.isEmpty())
		qputenv("QT_QPA_PLATFORMTHEME", theme_was);
}

// The faces a text is drawn from, each once.
QStringList faces(const QString &text)
{
	QTextLayout layout(text, QApplication::font());
	layout.beginLayout();
	layout.createLine();
	layout.endLayout();
	QStringList found;
	for (const QGlyphRun &run : layout.glyphRuns())
		if (const QString face = run.rawFont().familyName(); !found.contains(face))
			found << face;
	return found;
}

void test_emoji()
{
	if (!QFontDatabase::hasFamily(QStringLiteral("Noto Color Emoji"))) {
		std::printf("note: no colour emoji face here; emoji are not checked\n");
		return;
	}
	const QFont was = QApplication::font();
	QFont buttons = was;
	buttons.setItalic(true);
	QApplication::setFont(buttons, "QPushButton");
	const QStringList words = faces(QStringLiteral("ab12"));
	qtkit_colour_emoji();
	check(faces(QString::fromUtf8("\xf0\x9f\x91\x8d")).value(0).contains(QLatin1String("Emoji")),
	      "a thumb is drawn in colour");
	check(faces(QStringLiteral("ab12")) == words, "and letters and figures from the face they were");
	check(QApplication::font("QPushButton").italic(), "a class's own font is kept");
	QApplication::setFont(was);
}

int high(const QWidget &widget)
{
	return widget.fontMetrics().height();
}

void test_text_size()
{
	const QFont was = QApplication::font();
	// In whole pixels, as Android's are.
	QFont usual = was;
	usual.setPixelSize(23);
	QApplication::setFont(usual);
	QFont buttons = usual;
	buttons.setPixelSize(17);
	buttons.setItalic(true);
	QApplication::setFont(buttons, "QPushButton");

	QWidget window;
	QVBoxLayout column(&window);
	QLabel plain(QStringLiteral("plain")), title(QStringLiteral("title")), heading(QStringLiteral("heading"));
	QLabel sample(QStringLiteral("sample")), sheet(QStringLiteral("sheet"));
	QWidget page;
	QVBoxLayout inner(&page);
	QLabel within(QStringLiteral("within"));
	inner.addWidget(&within);
	QPushButton button(QStringLiteral("button"));
	title.setFont(qtkit_scaled_font(title.font(), 1.4));
	QFont bold = heading.font();
	bold.setBold(true);
	heading.setFont(bold);
	sample.setFont(qtkit_scaled_font(sample.font(), 2));
	qtkit_keep_font_size(&sample);
	sheet.setStyleSheet(QStringLiteral("color: red"));
	page.setStyleSheet(QStringLiteral("QLabel { color: red }"));
	for (QWidget *each : QWidgetList{ &plain, &title, &heading, &sample, &sheet, &page, &button })
		column.addWidget(each);
	window.show();
	QApplication::processEvents();
	const QList<QWidget *> follow = { &plain, &title, &heading, &sheet, &within, &button };
	QList<int> before;
	for (const QWidget *each : follow)
		before << each->font().pixelSize();
	const int line = high(plain), kept = sample.font().pixelSize();
	const auto all_at = [&](qreal scale) {
		QApplication::processEvents(); // Qt tells the widgets of a new font later
		bool right = true;
		for (int at = 0; at < follow.size(); ++at) {
			const int size = follow.at(at)->font().pixelSize();
			if (size != qRound(before.at(at) * scale)) {
				std::printf("  the %d. is %d at %g, from %d\n", at + 1, size, scale, before.at(at));
				right = false;
			}
		}
		return right;
	};

	qtkit_set_text_scale(1.5);
	check(all_at(1.5), "text set larger: the application's, a class's, a title's, a bold one's and a styled one's");
	check(high(plain) > line * 1.4, "and it is drawn so");
	check(button.font().italic() && heading.font().bold(), "as they were but for the size");
	check(sample.font().pixelSize() == kept, "a sample of a font stays");
	QLabel late(QStringLiteral("made late"));
	late.setFont(qtkit_scaled_font(late.font(), 2));
	for (const qreal scale : { 1.3, 0.8, 1.15 })
		qtkit_set_text_scale(scale);
	check(all_at(1.15), "from the size each began at, whatever there was between");
	check(qAbs(late.font().pixelSize() - 2 * 23 * 1.15) <= 2, "one made meanwhile goes on from where it was");
	QFont again = title.font();
	again.setPixelSize(60);
	title.setFont(again);
	qtkit_set_text_scale(2.3);
	check(qAbs(title.font().pixelSize() - 120) <= 1, "and one given another size since, from that");
	qtkit_set_text_scale(90);
	check(qFuzzyCompare(qtkit_text_scale(), 3.0), "no size that leaves nothing usable");
	title.setFont(qtkit_scaled_font(plain.font(), 1.4));
	qtkit_set_text_scale(0);
	before[1] = title.font().pixelSize();
	check(all_at(1), "and back to what it was");
	check(qFuzzyCompare(qtkit_system_text_scale(), 1.0), "a desktop has no such size");
	QApplication::setFont(was);
}

}

// Its rows made anew as it is told of its font, each with a style sheet.
class remade : public QWidget {
public:
	void make()
	{
		qDeleteAll(findChildren<QLabel *>());
		for (int row = 0; row < 20; ++row)
			(new QLabel(QStringLiteral("row"), this))->setStyleSheet(QStringLiteral("color: red"));
		++made;
	}
	int made = 0;

protected:
	void changeEvent(QEvent *event) override
	{
		if (event->type() == QEvent::FontChange)
			make();
	}
};

void test_remade()
{
	remade page;
	QFont own = page.font();
	own.setPointSizeF(own.pointSizeF() + 3);
	page.setFont(own);
	page.show();
	QApplication::processEvents();
	const int before = page.made;
	qtkit_set_text_scale(1.5);
	check(page.made > before && page.findChildren<QLabel *>().size() == 20, "rows made anew by the size itself are left alone");
	qtkit_set_text_scale(1);
}

void test_text(QApplication &application)
{
	test_tde_font();
	test_emoji();
	test_text_size();
	test_remade();
	qtkit_follow_text_size(application);
	check(qFuzzyCompare(qtkit_text_scale(), 1.0), "and following it changes nothing there");
	qtkit_set_text_scale(1.5);
	Q_EMIT application.applicationStateChanged(Qt::ApplicationActive);
	check(qFuzzyCompare(qtkit_text_scale(), 1.5), "a size the program sets stands as it is gone back to");
	qtkit_set_text_scale(1);
}
