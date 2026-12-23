// qtkit_value_guard.h -- no value for a screen reader where telling one ends
// the program (project.md, *Values and old phones*).
//
// Of a slider, a scroll bar, a spin box or a progress bar Qt tells Android how
// far along it is, with a constructor Android has from 11 on. Before that the
// refusal is left standing and the next call ends the program: at a touch, and
// wherever a list has a scroll bar, for whoever has TalkBack or any other
// accessibility service running.

#ifndef QTKIT_VALUE_GUARD_H
#define QTKIT_VALUE_GUARD_H

// Whether the values are told of: everywhere but on Android before 11, where a
// program has this without asking. What a control is, is called and does is
// told in either case.
bool qtkit_values_told();
// A test's word on it, for controls no reader has asked about yet.
void qtkit_set_values_told(bool told);

#endif
