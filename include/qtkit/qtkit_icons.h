// qtkit_icons.h -- the desktop's icon theme, which Qt does not know on TDE.
//
// Measured on TDE (Qt 6.8.2, xcb, no platform theme): Qt reports the theme
// as `hicolor`, which holds application icons alone, so
// QIcon::fromTheme("document-open") comes back null and every toolbar, menu
// and tray icon asked for by name is blank. With the theme TDE's kdeglobals
// names (`crystalsvg`, its default) they draw. Gathered from hydra's
// theme.cpp and hull's gui/src/icons.cpp (project.md, *The icon theme*):
//
//   1. a theme Qt already has that draws an action icon is kept;
//   2. otherwise the theme the running desktop names -- kdeglobals [Icons]
//      Theme for TDE, KDE 3 and KDE, lxqt.conf's icon_theme for LXQt, GTK's
//      gtk-icon-theme-name -- then crystalsvg, breeze and oxygen, each set
//      and kept only if an action icon then loads: present is not usable,
//      and Adwaita, installed nearly everywhere, draws no action icons;
//   3. otherwise no name, so each icon's fallback draws.
//
// Every icon still needs a fallback: QIcon::fromTheme(name, fallback).

#ifndef QTKIT_ICONS_H
#define QTKIT_ICONS_H

#include "qtkit/qtkit_theme.h"

#include <QString>
#include <QStringList>

// The icon theme the first of `paths` names, "" where none does. A
// kdeglobals is read under [Icons] only, where a bare Theme= elsewhere is
// the colour scheme's; other files are read whole.
QString qtkit_icon_theme_from(const QStringList &paths);

// The icon theme the desktop names, the running session's files first.
QString qtkit_desktop_icon_theme();

// Sets an icon theme that draws, by the steps above, preferring a theme's
// `-dark` variant on a dark scheme where one is installed. Returns the theme
// set, "" when none draws. qtkit_follow_desktop calls it, and again when the
// desktop turns dark or light; call it yourself only after changing QIcon's
// search paths.
QString qtkit_follow_desktop_icons(qtkit_scheme scheme = qtkit_scheme::unknown);

#endif
