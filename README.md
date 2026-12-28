# qtkit

A Qt Widgets program should look right on the desktop it runs on. On a
dark desktop that means a dark window -- and Qt does not manage that by
itself on every desktop. On one Qt is not integrated with, such as TDE
or LXQt, it hands the program its default light palette, so the window
glares white in a dark session and nothing reports a fault.

qtkit is the small set of pieces that make a Qt Widgets program behave
the way its user's desktop does, written once with each choice tested,
for programs that would otherwise each write their own.

**Its theme** decides whether the desktop is dark by asking, in order,
what the program's user chose, Qt itself, the freedesktop portal, the
files TDE, KDE and LXQt write, and only then the palette Qt was given --
which always answers, and answers light where Qt is not integrated, so
asking it first would hide every other source. It puts a complete dark
palette on the program, including the shading roles a style draws frames
and headers with, and follows the desktop when it changes. It never asks
the session bus when none is named, because doing so starts a bus daemon
that nothing stops. On TDE it gives the program the font chosen there too, where
Qt's own guess is a size larger than every window beside it.

**Its style** makes a window as compact as the desktop's own programs.
Qt puts nine pixels round every layout, met again in every page inside a
page, and gives a table's row 30 pixels for a line of 15; with a mouse
these become four pixels and the height of the text, and with a
touchscreen they stay. It also outlines tick boxes on a dark desktop,
where Qt draws an unticked one in black on near-black, makes a button that
is switched on look it, and keeps the shape of an icon that is greyed out.
A phone's layout can ask for controls large enough for a finger, and gets
them only where there is one. The theme puts the style on, and a layout or table that sets its own sizes keeps them.

**Its wrapping label** shows all of its text. Qt gives a wrapped label in
a small window the height of a guess, and the last lines are cut; this one
asks for the height at the width it has, and breaks a key or a path no
line has room for rather than making the window as wide as it. Help text
can be put with the control it explains, nearer to it than to the next. **A
check box and a radio button** wrap their sentence too, where Qt's make the
window as wide as it.

**Its wheel guard** lets a settings page be scrolled past its combo
boxes, sliders and number fields without changing them. In Qt each takes
the wheel when the pointer happens to be over it, focused or not.

**Its lists** have what Qt leaves to each program: a column that fills the
width and can still be dragged, text that wraps in its column with a row as
tall as it needs, fewer columns where the view is narrow, and the reader's
place kept -- scrolled, chosen, opened -- when the list is filled again. It
is not filled under somebody's finger or an open menu. From the field it is
searched by, Down goes into the list and Return opens the first found.

**Widgets that fit their room**: a stack of pages as large as the one it
shows rather than its largest, tabs that do not lay out the pages behind, a
label cut with an ellipsis that still knows its whole text, a form that
puts its labels over its fields in a narrow window, and one that scrolls
where the screen is too small and opens as large as it is elsewhere, never
so large that the buttons under it are off the screen.

**What a finger does** on a page, a list or a button: it drags to scroll
and then clicks nothing it was put down on, which Qt does, holds for the
menu a mouse has a button for, and works one control while another finger
holds a second. **A list, a tree or a table scrolls under it** as Android's own do,
where Qt often chooses rows instead: a row is chosen by a tap, a finger stops a
list that runs on, and the scroll bar has a handle to take hold of where the
list is long. A mouse is left as it was, so a computer with both has both.

**A notice bar** says what happened, or asks, on the page itself rather
than in a box over it, in one line where there is room for one, and fits a
phone with three buttons. **A tab
strip** keeps every tab's name whole and is dragged along where Qt cuts
them short, and **a bottom bar** has a phone's sections where the thumb is.
**What a line says** as it changes, a screen reader is told, a notice as well.
**Where the keyboard is** can be seen on a list with no row chosen, a text to
read and a page that scrolls, where Qt shows nothing, and Tab gets past a table,
which Qt has it go round in for ever.

**A help button** makes the next press say what a control does, for a
finger that has no tooltips.

**A phone's keyboard** stays as one goes from field to field, where Qt has it go
and come again, and the field that is written in is scrolled into sight over it.

**A dialog that asks for most of a phone's screen** is given all of it, with its
title and an arrow to close it by over it, which Android does not draw.

**Menus, drop-down lists and messages inside the window**, on Android
alone: Qt there ends a program that opens one as a window of its own while
a screen reader is running, which is for the people who need it read out.
A row in them can be chosen by the screen reader, which in Qt's own lists
only marks it. The menus Qt opens by itself come there too, a field's Cut, Copy
and Paste among them, after one call, `qtkit_menus_in_window(app)`.

**A dialog under a screen reader, or beside a field that is being written in,**
on Android no longer ends the program either, nor any other window of its own:
one call in `main()`, `qtkit_guard_surfaces(app)`, for every window there is.

**Words as they are written**: a file or a contact named `<b>...` styles the
label or the tooltip that quotes it in Qt; after one call in `main()`,
`qtkit_show_words_as_written(app)`, rich text is only what asked to be.

**A window opens as it was left**, splitters too, after
`qtkit_keep_window(window, load, save)`, also where the program was killed.

**A password that is copied** is gone from the clipboard after half a minute, and
marked as one for whatever keeps a history. And `qtkit_keep_from_pictures(true)`
keeps what the program shows out of Android's screenshots and recent programs.

**Text as large as a phone's owner set it**: Android's font size is for people
who cannot read the usual one, and a Qt program ignores it. After
`qtkit_follow_text_size(app)` every font follows, titles in proportion.

**Turned off in Android's settings**, notifications, files or the battery are a tap
from being turned on again: `qtkit_open_android_page()` opens the page that this
phone has for it. And `qtkit_ends_since()` says how the program ended before, with
the trace of a crash.

**One copy of a program**: started a second time, it hands the files it was given
to the copy that runs and brings that window forward, as large as it was.

**Told to stop** by a logout, a shutdown or Ctrl-C, a program ends as if its
window were closed, and so saves; a second one still ends it where that hangs.

**The screen kept on** while a film plays, or the computer while a copy runs, on X11,
Wayland and, for the screen, Android.

**Copying from a list**: Ctrl+C and a menu take every chosen row, ready for a
spreadsheet, where Qt copies one cell and offers nothing. **Lists that stay where they are** when a row is
clicked, where Qt moves them half a second later. **A find bar** for whatever a
program shows.

**An empty list** says why it is, in its middle: `qtkit_say_when_empty(view, words)`.

**Colours that can be read**: `qtkit_readable(ink, ground)` moves one until it can
be, and `qtkit_dim(palette)` is for words that matter less than the rest.

**A wait bar** for whatever takes time: counted where something can be
counted, moving where not, filling by an estimate where there is one, and
gone when nothing is coming.

**A file picked on Android** opens whatever its name; Qt fails at one with
brackets, and saved it empty.

**What another Android app hands over**, by "Open with" or by sharing, comes to
`qtkit_on_opened(&window, ...)`: files with the names the person knows them by, a
link or a text, each once, also the one that started the program, and not again
where Android ends the program and starts it anew. The program's own files,
which any app could name to it, are refused. Which kinds are offered to it is in
the program's manifest: in its activity, `android:launchMode="singleTask"`, since
with Qt's `singleTop` an app that shares starts a second one, for which Qt ends
the program and loses what was shared; and an `<intent-filter>` with the category
`android.intent.category.DEFAULT` for each of

- `android.intent.action.VIEW`, with `<data android:scheme="content"
  android:mimeType="audio/*"/>` for files, or `<data android:scheme="magnet"/>` and
  the category `BROWSABLE` for links;
- `android.intent.action.SEND`, and `SEND_MULTIPLE` for several at once, with
  `<data android:mimeType="text/plain"/>` or the types it takes.

**A file dialog that opens no file**: Qt's own reads the start of every file in the
folder that it cannot tell by its name, which takes minutes far away and costs a
program the locks on its own database.

**A start at the login**, kept where the desktop keeps it, so that its own dialog
and the program's tick box never say different things.

**A phone's Back** closes the menu or the dialog that is open, or goes one
step back in the program, and leaves it only when there is nothing to go
back from. Qt leaves it with the dialog still up, or stops for good where
Back came as a drop-down was opening. One object made in `main()`,
`qtkit_back_key back(app)`; the Java it needs comes into the package by
itself.

**Android's "Display size"** is drawn as soon as it is changed, after
`qtkit_follow_display_size(app)`; Qt is one change late. And a program that is to
**go on in the background** does, after `qtkit_go_on_behind(app)`, where Qt may
stand still until it is shown again.

**Android's clock and its Back stay** when a program is come back to from a film
or a game that had hidden them, where Qt keeps them away until the program is
started anew. `qtkit_start(app)` does it with the rest.

**Give the activity `android:windowSoftInputMode="adjustResize"`** in the
manifest, and put a form in `qtkit_form_area()`: the window is then as high as
the keyboard leaves it, and the field written in stays in sight. Without it Qt
has Android move the whole window, and for a field at the top of it that is
down: a black strip where the clock was, and the page lower by as much. Not where
what stands over and under the form is itself as high as the keyboard leaves the
window: the form is what gives way, down to nothing (diskcfgd). There, put those
parts into what scrolls, or leave the line out.

**On a phone before Android 11** Qt ends a program that has a scroll bar as
soon as a screen reader asks about it. With qtkit in the program it does not,
and there is nothing to call.

**Two fields**: one that offers the names there are to choose from and
takes anything else typed, as typed; and one that grows line by line with
what is written, for a message. **A long value in a narrow line** shows its
beginning, where Qt shows its tail. And **a button that reads a field** gets the word a
phone's keyboard is still holding as a suggestion.

**Its flow layout** puts a row of buttons on as many lines as the window
needs. A plain horizontal row can only squeeze its buttons until their
labels are cut, and keeps any dialog holding it at least as wide as all of
them together; this one wraps, gives the window the height the wrap needs,
and on a wide window lays out exactly as the plain row would.

**Its desktop notifier** puts up the program's own notification --
an alarm, new messages -- and replaces it rather than stacking another
when the same thing happens again. It never waits on the notification
server, so a server that has hung cannot freeze the window, and asks
nothing where no session bus is named. It says whether anything is there to
show one, and takes a picture.

**On Android the same call** shows it there: `qtkit_notifier::of_platform()`
is the desktop's or Android's, whichever there is. Android asks the person
whether it may, and is made to ask when there is something to show rather than
at the first start. A tap brings the program forward and tells it which was
tapped, also where Android had ended it. The program's manifest needs
`android.permission.POST_NOTIFICATIONS`.

How it differs from what programs do without it:

- **Qt alone** follows the desktop only where a platform theme connects
  it -- GNOME, Plasma, Windows, macOS. qtkit adds the desktops that write
  their colours to a file and say nothing else.
- **Setting a style sheet or a fixed dark palette** ignores what the user
  chose for their desktop; qtkit applies dark only when the desktop is
  dark, and returns to the user's own light theme rather than one of its
  own.
- **Copying another program's theme code** copies what that program had
  learned at the time; qtkit holds the best of each copy and its reasons.

## Using it

As a submodule, and one line in the program's `.pro`:

    QT += dbus                      # optional: the portal and the notifier
    include(qtkit/qtkit.pri)

after the `.pro`'s own `SOURCES =` line. Then a whole `main()`, in the order that
each part needs of the others:

    #include "qtkit/qtkit_back_key.h"
    #include "qtkit/qtkit_single_instance.h"
    #include "qtkit/qtkit_start.h"
    #include "qtkit/qtkit_stop_signals.h"
    #include "qtkit/qtkit_theme.h"

    int main(int argc, char **argv)
    {
        QApplication application(argc, argv);
        QGuiApplication::setDesktopFileName("se.example.thing");
        QStringList files;                      // whole paths: the copy that runs
        for (const QString &file : application.arguments().mid(1))  // has its own folder
            files << QFileInfo(file).absoluteFilePath();
        qtkit_single_instance one("thing");
        if (one.claim(files) == qtkit_single_instance::outcome::another)
            return 0;
        qtkit_theme *theme = qtkit_follow_desktop(application);
        theme->set_choice(qtkit_choice_from_name(QSettings().value("theme").toString()));
        qtkit_start(application);
        qtkit_on_stop_signals();
        main_window window(theme);
        qtkit_back_key back(application);
        one.on_asked([&](const QStringList &given) {
            qtkit_bring_forward(&window);
            window.open(given);
        });
        window.open(files);
        window.show();
        return application.exec();
    }

Two of them are the least: `qtkit_follow_desktop()`, and `qtkit_start()`, which
puts on every mend that asks nothing of the program, and those that come later.
One that a program does its own way is left out by name, as in
`qtkit_start(application, qtkit_mend_scroll_lists_by_finger)`. `set_choice()` is
for a setting of light, dark or as the desktop has it, and works at once; "as the
desktop has it" is best kept as no key at all.

What a window or a page takes into use itself, each explained in its header under
`include/qtkit/`:

| For | Header | Call or class |
|---|---|---|
| a settings page or a dialog's form | `qtkit_fit.h` | `qtkit_stack_form(form, page)`, then `new qtkit_form_area(page)` |
| what is round a form, as a phone's keyboard comes up | `qtkit_fit.h` | `qtkit_make_way(part)` |
| help beside a field | `qtkit_wrapping_label.h` | `qtkit_note(words)` in the form's next row, and `qtkit_attach_notes(form)` when all are there |
| a tick box with a sentence | `qtkit_wrapping_check.h` | `qtkit_wrapping_check` |
| the wheel over a page of fields | `qtkit_wheel.h` | `qtkit_wheel_to_page(dialog)` |
| a page dragged by a finger | `qtkit_finger.h` | `qtkit_scroll_by_finger(area)` |
| a window that opens as it was left | `qtkit_fit.h` | `qtkit_keep_window(window, load, save)` |
| pages, tabs, a cut label, a fold | `qtkit_fit.h` | `qtkit_page_stack`, `qtkit_tabs`, `qtkit_elided_label`, `qtkit_fold` |
| a list's columns | `qtkit_list.h` | `qtkit_fill_column()`, `qtkit_narrow_columns()`, `qtkit_wrap_columns()` |
| a list by the keys, and its search field | `qtkit_list.h` | `qtkit_open_by_keys()`, `qtkit_find_by_keys()` |
| a tree whose rows open by a tap | `qtkit_list.h` | `qtkit_open_by_tap()` |
| an empty list | `qtkit_list.h` | `qtkit_say_when_empty()` |
| a list filled again | `qtkit_list.h`, `qtkit_refill.h` | `qtkit_keep_place`, and `qtkit_refill` for when |
| a menu at a place, a message | `qtkit_sheet.h` | `qtkit_popup_menu()`, `qtkit_show_message()` |
| what happened, an undo | `qtkit_notice.h` | `qtkit_notice_bar` |
| progress | `qtkit_wait_bar.h` | `qtkit_wait_bar` |
| finding in a text | `qtkit_find_bar.h` | `qtkit_find_bar`, which asks the program to search |
| tabs with long names, a phone's sections | `qtkit_navigation.h` | `qtkit_tab_strip`, `qtkit_bottom_bar` |
| buttons that wrap | `qtkit_flow_layout.h` | `qtkit_flow_layout` |
| "?", three dots, a button that is on | `qtkit_button.h` | `qtkit_help_button()`, `qtkit_overflow_button()`, `qtkit_show_active()` |
| a field with names to choose from, or that grows | `qtkit_field.h` | `qtkit_choice_edit`, `qtkit_line_box` |
| a password | `qtkit_secret.h` | `qtkit_show_button(field)`, `qtkit_copy_secret(text)` |
| colours of one's own | `qtkit_contrast.h` | `qtkit_readable()`, `qtkit_dim()` |
| a notification | `qtkit_notifier.h` | `qtkit_notifier::of_platform()` |
| a start at the login | `qtkit_login_start.h` | `qtkit_start_with_login()` |
| a program behind its icon, upgraded | `qtkit_upgrade.h` | `qtkit_go_on_as_upgraded()`, and `qtkit_went_on()` before showing a window |
| the screen kept on | `qtkit_awake.h` | `qtkit_awake` |
| a full screen, on another monitor too | `qtkit_full_screen.h` | `qtkit_fill_screen()` |
| a file picked on Android, or handed over | `qtkit_picked.h`, `qtkit_opened.h` | `qtkit_open_picked()`, `qtkit_on_opened()` |
| why the program ended before | `qtkit_ended.h` | `qtkit_ends_since()` |

**A phone's layout** calls `qtkit_set_touch(true)` for controls of a finger's size,
and what is pressed inside them: a number field then has a minus and a plus.
To see it on a desktop, `qtkit_set_finger(1)` and `qtkit_set_in_window(true)` at the
start are a finger and Android's menus inside the window. A menu bar that is hidden
there takes the shortcuts of its actions with it: add those to the window too.

**On Android** Qt 6.12 is what this is tried with, and Qt's private headers are
used. Begin from Qt's own `AndroidManifest.xml`, and give the activity
`android:windowSoftInputMode="adjustResize"`, `density` among its `configChanges`
for the display size, and, to go on in the background,
`<meta-data android:name="android.app.background_running" android:value="true"/>`.
A drawable named `ic_notification` is a notification's small picture.

Why each is as it is, and what was tried instead, is in [project.md](project.md).

## Building

    make          # libqtkit.a, so the tree builds on its own
    make test     # the suite, offscreen
    make test-sanitize                  # the same under gcc's sanitizers
    make test-phone PHONE_AVD=name      # Back and fingers, on that emulator

`fmake` builds it as well as `make` does.

Copyright (C) 2026 Nabeel Sowan <nabeel@vibes.se>
