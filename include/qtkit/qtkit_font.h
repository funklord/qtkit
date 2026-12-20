// qtkit_font.h -- a font larger or smaller, whichever unit it is sized in, the
// fonts a desktop chose that Qt does not ask, and emoji in colour (project.md,
// *Fonts*).
//
// A QFont has a size in points or in pixels, and answers -1 for the other.
// Android's and qtty's are in pixels, so setPointSizeF(pointSizeF() * 0.8)
// asks for -0.8 there: Qt warns, and the size stays as it was.

#ifndef QTKIT_FONT_H
#define QTKIT_FONT_H

#include <QFont>
#include <QGuiApplication>
#include <QList>

// `font` made `factor` times as large. As it is, for a factor not above 0.
QFont qtkit_scaled_font(const QFont &font, qreal factor);

// The desktop's fixed-width family at `body`'s size, on TDE the one chosen
// there. systemFont(FixedFont) has a size of its own as well, which on a phone
// is a heading's.
QFont qtkit_fixed_font(const QFont &body = QGuiApplication::font());

// TDE's font for the application's, which Qt does not ask it for: its own
// guess there is a size larger than every program beside it. False where
// nothing was done: on another desktop, whose platform theme answers; with a
// platform theme named by QT_QPA_PLATFORMTHEME; and where the program or its
// command line has chosen a font already. qtkit_follow_desktop() calls it; a
// program that holds a qtkit_theme of its own calls it before its first
// window.
bool qtkit_follow_desktop_font();

// Emoji in colour, for a program that shows what people write. Before 6.9 Qt
// takes them from whichever font has them first, as black outlines, and a flag
// as two boxes; since then it does this itself, and the call does nothing. It
// names the colour face after the text's own, so a sign that is both, such as
// a cogwheel or a play mark, turns colour as well where the text's face lacks
// it. In main(), after what else sets the application's font and before
// qtkit_follow_text_size(). The face named, or empty.
QString qtkit_colour_emoji();

// The classes a platform may have given a font of their own, which setting
// the application's forgets.
QList<QByteArray> qtkit_font_classes();

#endif
