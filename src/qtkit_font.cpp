// qtkit_font.cpp -- see include/qtkit/qtkit_font.h.

#include "qtkit/qtkit_font.h"

#include <QFontDatabase>

QFont qtkit_scaled_font(const QFont &font, qreal factor)
{
	QFont scaled = font;
	if (factor <= 0)
		return scaled;
	if (font.pointSizeF() > 0)
		scaled.setPointSizeF(font.pointSizeF() * factor);
	else if (font.pixelSize() > 0)
		scaled.setPixelSize(qMax(1, qRound(font.pixelSize() * factor)));
	return scaled;
}

QFont qtkit_fixed_font(const QFont &body)
{
	QFont fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
	if (body.pointSizeF() > 0)
		fixed.setPointSizeF(body.pointSizeF());
	else if (body.pixelSize() > 0)
		fixed.setPixelSize(body.pixelSize());
	return fixed;
}
