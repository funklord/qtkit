// qtkit_wheel.h -- the wheel scrolls a page, and changes no control it
// passes over (project.md, *The wheel*).
//
// A combo box, a spin box, a slider and a tab bar each take a notch of the
// wheel by changing their value, focused or not. On a page that scrolls the
// wheel then means two things by where the pointer happens to be, and the
// page standing still is an invitation to wheel on. beerssh's person
// scrolled past the colour scheme and had it changed, applied and saved.

#ifndef QTKIT_WHEEL_H
#define QTKIT_WHEEL_H

class QWidget;

// For every such control under `root`, now and added later: inside a scroll
// area the wheel goes to it, focus or no focus, since somebody who has just
// chosen a value is the likeliest to wheel next. Where nothing around a
// control scrolls it keeps the wheel. The mouse, the keyboard and a finger
// set them as before.
void qtkit_wheel_to_page(QWidget *root);

#endif
