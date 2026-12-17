// qtkit_font.h -- a font larger or smaller, whichever unit it is sized in
// (project.md, *Fonts*).
//
// A QFont has a size in points or in pixels, and answers -1 for the other.
// Android's and qtty's are in pixels, so setPointSizeF(pointSizeF() * 0.8)
// asks for -0.8 there: Qt warns, and the size stays as it was.

#ifndef QTKIT_FONT_H
#define QTKIT_FONT_H

#include <QFont>
#include <QGuiApplication>

// `font` made `factor` times as large. As it is, for a factor not above 0.
QFont qtkit_scaled_font(const QFont &font, qreal factor);

// The desktop's fixed-width family at `body`'s size. systemFont(FixedFont)
// has a size of its own as well, which on a phone is a heading's.
QFont qtkit_fixed_font(const QFont &body = QGuiApplication::font());

#endif
