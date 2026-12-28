// qtkit_start.cpp -- see include/qtkit/qtkit_start.h.

#include "qtkit/qtkit_start.h"

#include "qtkit/qtkit_activity.h"
#include "qtkit/qtkit_announce.h"
#include "qtkit/qtkit_field.h"
#include "qtkit/qtkit_file_list.h"
#include "qtkit/qtkit_finger.h"
#include "qtkit/qtkit_fit.h"
#include "qtkit/qtkit_focus.h"
#include "qtkit/qtkit_list.h"
#include "qtkit/qtkit_plain.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_surface_guard.h"
#include "qtkit/qtkit_text_size.h"

#include <QApplication>
#include <QLoggingCategory>

namespace {

Q_LOGGING_CATEGORY(start_log, "qtkit.start", QtInfoMsg)

}

// test/sibling.py refuses a function of the whole application that is neither
// here nor among those that want something of the program.
void qtkit_start(QApplication &application, qtkit_mends without)
{
	if (without)
		qCDebug(start_log, "every mend of the whole program but those of 0x%x, which it leaves out",
		        unsigned(without.toInt()));
	if (!(without & qtkit_mend_guard_surfaces))
		qtkit_guard_surfaces(application);
	if (!(without & qtkit_mend_watch_window))
		qtkit_watch_window(application);
	if (!(without & qtkit_mend_menus_in_window))
		qtkit_menus_in_window(application);
	if (!(without & qtkit_mend_follow_text_size))
		qtkit_follow_text_size(application);
	if (!(without & qtkit_mend_follow_display_size))
		qtkit_follow_display_size(application);
	if (!(without & qtkit_mend_keep_bars))
		qtkit_keep_bars(application);
	if (!(without & qtkit_mend_go_on_behind))
		qtkit_go_on_behind(application);
	if (!(without & qtkit_mend_show_words_as_written))
		qtkit_show_words_as_written(application);
	if (!(without & qtkit_mend_copy_from_lists))
		qtkit_copy_from_lists(application);
	if (!(without & qtkit_mend_still_lists))
		qtkit_still_lists(application);
	if (!(without & qtkit_mend_scroll_lists_by_finger))
		qtkit_scroll_lists_by_finger(application);
	if (!(without & qtkit_mend_commit_by_buttons))
		qtkit_commit_by_buttons(application);
	if (!(without & qtkit_mend_show_focus))
		qtkit_show_focus(application);
	if (!(without & qtkit_mend_hold_taps_for_menus))
		qtkit_hold_taps_for_menus(application);
	if (!(without & qtkit_mend_tab_out_of_tables))
		qtkit_tab_out_of_tables(application);
	if (!(without & qtkit_mend_fill_screen_by_dialogs))
		qtkit_fill_screen_by_dialogs(application);
	if (!(without & qtkit_mend_fit_windows_to_screen))
		qtkit_fit_windows_to_screen(application);
	if (!(without & qtkit_mend_show_beginnings))
		qtkit_show_beginnings(application);
	if (!(without & qtkit_mend_show_menu_tips))
		qtkit_show_menu_tips(application);
	if (!(without & qtkit_mend_name_calendars))
		qtkit_name_calendars(application);
	if (!(without & qtkit_mend_list_files_by_name))
		qtkit_list_files_by_name(application);
	if (!(without & qtkit_mend_keep_field_in_sight))
		qtkit_keep_field_in_sight(application);
	if (!(without & qtkit_mend_name_fields))
		qtkit_name_fields(application);
	if (!(without & qtkit_mend_rest_caret))
		qtkit_rest_caret(application);
}
