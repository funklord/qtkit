// qtkit_contrast.cpp -- see include/qtkit/qtkit_contrast.h.

#include "qtkit/qtkit_contrast.h"

#include <cmath>

namespace {

double luminance(const QColor &colour)
{
	const auto part = [](double v) {
		return v <= 0.04045 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4);
	};
	const QColor c = colour.toRgb();
	return 0.2126 * part(c.redF()) + 0.7152 * part(c.greenF()) + 0.0722 * part(c.blueF());
}

QColor between(const QColor &over, const QColor &under, double share)
{
	const auto part = [share](float a, float b) { return float(share * a + (1 - share) * b); };
	const QColor a = over.toRgb(), b = under.toRgb();
	return QColor::fromRgbF(part(a.redF(), b.redF()), part(a.greenF(), b.greenF()), part(a.blueF(), b.blueF()));
}

}

double qtkit_contrast(const QColor &a, const QColor &b)
{
	const double x = luminance(a), y = luminance(b);
	return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05);
}

QColor qtkit_readable(const QColor &ink, const QColor &ground, double least)
{
	const QColor seen = between(ink, ground, ink.alphaF());
	if (qtkit_contrast(seen, ground) >= least)
		return ink;
	const QColor end = qtkit_contrast(Qt::black, ground) >= qtkit_contrast(Qt::white, ground) ? Qt::black : Qt::white;
	QColor moved = seen.toHsl();
	const float hue = moved.hslHueF(), saturation = moved.hslSaturationF(), from = moved.lightnessF();
	const float to = end == Qt::black ? 0 : 1;
	constexpr int steps = 50;
	for (int step = 1; step < steps; ++step) {
		moved.setHslF(hue, saturation, from + (to - from) * float(step) / steps);
		if (qtkit_contrast(moved, ground) >= least)
			return moved.toRgb();
	}
	return end;
}

QColor qtkit_dim(const QPalette &palette, QPalette::ColorRole ground)
{
	const QColor under = palette.color(QPalette::Active, ground);
	const QColor words = palette.color(QPalette::Active, ground == QPalette::Base ? QPalette::Text : QPalette::WindowText);
	return qtkit_readable(between(words, under, 0.6), under);
}
