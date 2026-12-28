// qtkit_start.h -- every mend of a whole program, by one call.

#ifndef QTKIT_START_H
#define QTKIT_START_H

#include <QFlags>

class QApplication;

// What qtkit_start() puts on, each by the function of its name.
enum qtkit_mend {
	qtkit_mend_guard_surfaces = 0x001,
	qtkit_mend_menus_in_window = 0x002,
	qtkit_mend_follow_text_size = 0x004,
	qtkit_mend_follow_display_size = 0x008,
	qtkit_mend_go_on_behind = 0x010,
	qtkit_mend_show_words_as_written = 0x020,
	qtkit_mend_copy_from_lists = 0x040,
	qtkit_mend_still_lists = 0x080,
	qtkit_mend_scroll_lists_by_finger = 0x100,
	qtkit_mend_commit_by_buttons = 0x200,
	qtkit_mend_show_focus = 0x400,
	qtkit_mend_watch_window = 0x800,
	qtkit_mend_hold_taps_for_menus = 0x1000,
	qtkit_mend_tab_out_of_tables = 0x2000,
	qtkit_mend_fill_screen_by_dialogs = 0x4000,
	qtkit_mend_show_beginnings = 0x8000,
	qtkit_mend_show_menu_tips = 0x10000,
	qtkit_mend_fit_windows_to_screen = 0x20000,
	qtkit_mend_keep_bars = 0x40000,
	qtkit_mend_name_calendars = 0x80000,
	qtkit_mend_list_files_by_name = 0x100000,
	qtkit_mend_keep_field_in_sight = 0x200000,
	qtkit_mend_name_fields = 0x400000,
	qtkit_mend_rest_caret = 0x800000,
};
Q_DECLARE_FLAGS(qtkit_mends, qtkit_mend)
Q_DECLARE_OPERATORS_FOR_FLAGS(qtkit_mends)

// Called once, in main(), after the theme and whatever else sets the font, and
// before the first window. What Qt does wrong in every program is put right,
// and what is mended later comes with the next update, with nothing to add;
// what does not concern the system it runs on does nothing. A program that
// calls some of them itself may go on doing so.
//
// `without` is what this program does its own way. Look at two as an older
// program takes this up: a label with markup shows it, unless its format was
// set (qtkit_plain.h), and lists scroll by a finger, unless they do already.
//
// Not here, as they want something of the program: the theme, Back
// (qtkit_back_key.h), a page of controls dragged by a finger, and going on as
// the program an upgrade has put in its place (qtkit_upgrade.h).
void qtkit_start(QApplication &application, qtkit_mends without = {});

#endif
