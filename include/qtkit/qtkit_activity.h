// qtkit_activity.h -- what Qt on Android is not told of its activity, or
// waits for and never gets (project.md, *The activity*). Off Android nothing
// here does anything.

#ifndef QTKIT_ACTIVITY_H
#define QTKIT_ACTIVITY_H

class QApplication;
class QString;

// These four are called once, in main(), after the application is made.

// "Display size" in Android's settings, for whoever needs everything larger,
// and a monitor with a scale of its own, are drawn as soon as they change. Qt
// draws them one change late, with the bottom of the window off the screen,
// and may crash as it paints. For a manifest that lists `density` among its
// configChanges, as Qt's own does; else Android starts the program anew.
void qtkit_follow_display_size(QApplication &application);

// A program that goes on in the background, by `android.app.background_running`
// in its manifest, does go on. Painting as it is put away, Qt can wait for a
// surface that a stopped activity never gets, and downloads, sessions and
// everything else on its thread stand still until it is shown again.
void qtkit_go_on_behind(QApplication &application);

// The program comes up, and ends. Qt on Android can miss the size its window is
// given while it starts, or the surface made for a window, once, and then waits
// for the next: it stood black until it was left and opened again. And swiped
// away it could wait for a surface as it ended, when none would come: its
// process stayed, and every later start stood at its picture.
void qtkit_watch_window(QApplication &application);

// Android's clock and its Back stay. Come back to from a film or a game that
// had hidden them, Qt takes that for a full screen of the program's own and
// keeps them away until it is started anew. A window that is a full screen is
// left one.
void qtkit_keep_bars(QApplication &application);

// What the program shows is in no screenshot, no recording and not in the
// picture of it among the recent programs, until told false: for a terminal, or
// a person who locks the program. Of the whole program, its dialogs and menus
// too, and to be said as the setting is read, before anything is shown.
void qtkit_keep_from_pictures(bool on);

// A file dialog's name filter as it can be given: none on Android. Qt makes
// MIME types of the patterns, and Android's own picker greys out every file
// it knows by another type: "*.spec" was an RPM's, and no file of that name
// could be chosen. What is chosen is to be looked at anyway.
QString qtkit_name_filter(const QString &filter);

#endif
