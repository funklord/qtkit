// qtkit_contrast.h -- words that can be read on what is behind them
// (project.md, *Readable colours*).

#ifndef QTKIT_CONTRAST_H
#define QTKIT_CONTRAST_H

#include <QColor>
#include <QPalette>

// WCAG's contrast of two colours, 1 to 21. Words want 4.5, large ones and
// marks 3.
double qtkit_contrast(const QColor &a, const QColor &b);

// `ink` as it is where it can be read on `ground`, and else as near to it as
// can be, darker or lighter and of the same hue. A see-through one counts as
// what is seen of it.
QColor qtkit_readable(const QColor &ink, const QColor &ground, double least = 4.5);

// Words that matter less than those beside them, on the palette's `ground`:
// between the two colours, and no fainter than can be read. A palette's Disabled
// text is not for that: Fusion's is 1.9 to 1.
QColor qtkit_dim(const QPalette &palette, QPalette::ColorRole ground = QPalette::Base);

#endif
