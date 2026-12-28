# qtkit

## What this is

**The Qt Widgets pieces every GUI in this workspace needs and each was
writing for itself**, gathered once, tested once, and vendored by the
programs that use them. Started 2026-11-20 at the holder's word, after a
survey of ten GUI trees found the dark-desktop detection written five
times (hydra, beerssh, snurra, situ, and beerssh's palette beside it),
each with a part the others lacked.

The aim: a new GUI here gets the behaviour the others have by including
one `.pri`, and a fix to that behaviour lands in every program that
takes the update, instead of in the one tree whose session noticed.

### What belongs here

- **A basic widget made to do better what every program wants of it
  moves in at the first copy** (holder, 2026-12-17;
  `harmonization.md`, *Sharing technology*): a label, button, field, list,
  table, menu, scroll area or layout. What it mends is Qt's, so every GUI
  has the fault whether it has noticed or not.
- **Anything else moves in when two trees have written it**, not when one
  might. What knows what its program is about stays in that program.
- **The best of the copies, not the first**: every copy is read, the
  parts compared, and the reasons for each choice written below. A copy
  picked arbitrarily would lose what the others learned.
- **Qt Widgets only.** No QML, no QtQuick (`harmonization.md`), and
  nothing that is not Qt: a low-level C kit, if one is ever earned, is
  another project.

### How it is consumed

As a git submodule at the root of the consuming tree, `qtkit/` -- where
the workspace keeps vendored siblings (`harmonization.md`) -- and one
line in the program's `.pro`:

    QT += dbus                      # optional, and BEFORE the include
    include(qtkit/qtkit.pri)

A consumer that also builds with fmake excludes `qtkit/test` and
`qtkit/tool` in its `fmake.toml`, or fmake reads `test/main.cpp` as a
program of its own (hydra, 2026-12-13).

The sources compile into the program with its own flags, as softkeys
does, so its `--gc-sections` drops whatever it does not call. Without
`QT += dbus` the portal and the notifier's bus are left out and the rest
works. The include goes after the `.pro`'s own `SOURCES = ...`, which
would otherwise replace what it added (raidcfgd, 2026-11-24).

Then, after the `QApplication` exists and before the first window:

    qtkit_follow_desktop(application, "SITU_THEME");

or a `qtkit_theme` held by the program where it offers a System / Light
/ Dark choice.

### Every file is named qtkit_* {#file-names}

Status: settled 2026-12-13
Decides: file-names

qmake names an object, and moc its output, by the file's base name in one
build directory. fuzzypickles took qtkit beside `snurra.pri` (2026-11-23):
both listed a `src/theme.cpp`, one `theme.o` was built over the other, and
the link failed. A header has the same fault through moc -- two
`desktop_notifier.h` with `Q_OBJECT` both make `moc_desktop_notifier.cpp`,
measured with qmake 6.8.2 -- and hydra, fuzzypickles and raidcfgd each
have one. So every file `qtkit.pri` lists is `qtkit_*`, headers included:
`#include "qtkit/qtkit_theme.h"`.

`make test` holds it two ways: `test/sibling.py` refuses an unprefixed
file in `qtkit.pri`, and builds and runs a consumer that also includes a
sibling holding every one of qtkit's names less the prefix. Renaming
`qtkit_theme.cpp` back made both fail -- the name check, and with it
skipped, the link.

That consumer is built without Qt's keywords and takes in every header, so
headers and sources say `Q_SIGNALS`, `Q_SLOT` and `Q_EMIT`: fuzznet builds
with `QT_NO_KEYWORDS`, and had to copy a declaration by hand to use a header
that said `signals:` (2026-12-25).

The old names `theme.h`, `flow_layout.h` and `icons.h` were kept as
forwarding headers until no tree's master included them, and went on
2026-12-20; a tree still pinned before that builds as it did, and one
updating its gitlink past it must include the `qtkit_` names. `CONFIG += object_parallel_to_source`, the
workaround fuzzypickles and raidcfgd carry, fixes the objects but not
moc's output.

### One call for a whole program {#start}

Status: settled 2026-12-24
Decides: start

`qtkit_start(app)` puts on every mend that is of the whole program. Until
then a program had to know of ten calls and make each, and a new mend reached
nobody until its tree added a line, against the aim above: on 2026-12-24 none
of the twelve trees made all of them; fuzzypickles made all but one, hydra
five, snurra one and fuzznet none.

- **What is left out is named**, by a flag, and not what is put on: a list of
  what a program wants would stop at the day it was written.
- **A piece asked for twice is put on once**, so that a program may take the
  call up without looking for its older ones.
- **The theme, Back and a dragged page are not in it.** Each wants something
  of the program: its variable's name, its steps, the page.
- **`test/sibling.py` refuses a function of the whole application that is in
  neither**, so that the next one is not forgotten.

## The theme {#theme}

Status: settled 2026-11-20
Decides: dark-desktop-detection

`include/qtkit/qtkit_theme.h`. Whether the desktop is dark, qtkit's dark
palette, and following the desktop when it changes. The consult order is
the one `qt-desktop-integration` settles -- the program's choice, an
override variable, Qt's hint, the portal, the desktop's files, the
palette last -- and the header says why.

### Where each part came from {#sources}

Five implementations were read in full on 2026-11-20. What was taken,
and why it beat the others:

| Part | Taken from | Why, and what the others did |
|---|---|---|
| Consult order, 0 and -1 from the portal both falling through | hydra, src/theme.cpp | the settled order; snurra and situ skipped the portal |
| Portal read behind `DBUS_SESSION_BUS_ADDRESS` | hydra, src/session_bus.h; beerssh | asking with no bus autolaunches an unreaped `dbus-daemon` |
| The portal waited for one second, and then beside the program | new | one that hung held a start for 50 seconds before its first window: Qt's D-Bus interface asks what it is, then the question, 25 each (2026-12-28). What it says later is applied as it comes |
| Desktop files read session first | snurra, situ | measured on a machine with TDE and LXQt both installed; hydra read the first file present |
| `~/.config/kdeglobals` for KDE | hydra | snurra and situ read only TDE's and KDE 3's |
| One reader for both dialects, sections respected | hydra `color_scheme_from` | a hex in kdeglobals or a triple in lxqt.conf is still read |
| Channels range-checked | situ | hydra accepted 300 |
| Identical colours abstain | hydra | snurra and situ called them light |
| Dark palette | hydra | the only one setting the five shading roles (Light ... Shadow) and a disabled Highlight; in hydra their absence drew near-white frames under near-white text |
| BrightText in the dark palette | beerssh, snurra, situ | hydra left it at the light value |
| Fusion when dark | snurra, situ | a native style may ignore the palette |
| Light restored as the style's own palette | hydra | beerssh wrote its own light, which replaces the user's light theme |
| Following changes: Qt's signal and the portal's | hydra, beerssh | snurra and situ applied once at start |
| No re-apply when the answer has not changed | beerssh, hydra | setPalette raises the event a platform may report a change through |
| Telling Qt the scheme (Qt 6.8) | hydra, beerssh | Qt's own dialogs read the hint, not the palette |
| The hint skipped once qtkit has set it | new | see below |
| Qt not told what it says by itself | new | see *On a phone* below |

**The hint read back, unverified.** Once a program calls
`QStyleHints::setColorScheme`, `colorScheme()` may report that request
rather than the desktop, and a detector asking the hint first would then
never see the desktop change. qtkit skips the hint after setting it. On
this machine the question cannot be put: the offscreen platform and an
unthemed xcb ignore the request, so the test prints that the guard went
unexercised rather than passing silently. hydra and beerssh both set
and then read the hint; whether they stick on a desktop whose platform
theme honours the request (GTK's, Plasma's) is theirs to measure, and it
is recorded here, not reported as a fault.

**On a phone nothing but the hint says that it turned dark.** Once told a
scheme, Qt's Android half reports that one and no change of the system's
(`QAndroidPlatformTheme::colorScheme()`, Qt 6.12), and there is no portal and
no file to ask instead: a program that began light stayed light. beerssh
met it on an emulator with Qt 6.11.1 and read Android's own setting by JNI. Now
Qt is not told what it already says, so the hint goes on following, and it is
let go of when the choice goes back to the system's. `make test-phone`, `night`.

**A disabled entry's Light is the ground's colour** (beerssh, 2026-12-17).
Fusion draws a disabled menu entry's words twice, the under ones in the
Disabled group's Light, an etching on a light ground. On a dark one it is a
ghost brighter than the words: 210 from the ground where an enabled entry
is 185, with Light left white, and 112, the words' own, as it is now.

**Mid is darker than the window**, as Qt's order has it in any palette.
snurra drew a waveform's unplayed part in Mid expecting a lighter shade,
and on qtkit's dark palette it all but vanished (snurra 1aaaa00, the
consumer's own fix). The header says so, and the suite pins Mid below the
window and Midlight above it.

## The style {#style}

Status: settled 2026-12-17
Decides: compact-desktop, finger, visible-checks, touch-sizing, held-buttons

`include/qtkit/qtkit_style.h`. One `QProxyStyle` over the application's
style: compact gaps and table rows under a mouse, Qt's own where there is
a finger, and a tick box that can be seen on a dark ground. The holder,
2026-12-17: "all the widgets are much taller than they'd normally be,
wasting space and decreasing readability", with TDE's programs as the
model (`harmonization.md`, *As compact as the desktop's own programs*).

**`qtkit_theme` puts it on and keeps it on**, so a program that follows
the desktop does nothing. Three trees put a proxy of their own over the
theme's style and had to again at each `applied_changed`, since turning
dark sets a style and drops whatever proxy was there. One style rather
than three stacked, for the same reason.

Read in full: qtview's `app/compact` (96ddc78; hull's and situ's are
copies of it), fuzzypickles' `gui/src/touch_style`, diskcfgd's
`src/visible_checks`, and the question of the finger in softkeys'
`src/key_row.cpp`.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| Margins and gaps of 4, through `pixelMetric` | qtview, fuzzypickles | a view that says none follows; one that says its own keeps it |
| `layoutSpacing` too | fuzzypickles | a style that answers it is asked before the metric, so qtview's gaps would stay wide there |
| Made over the style there is, by its name | qtview | fuzzypickles took the platform's default, whatever was set |
| A name nothing makes refused | new | `QProxyStyle` takes the platform's style for an unknown name and says nothing |
| Table rows through the style's own metric | new | qtview's `compact_rows` was a call per table; the header asks `PM_HeaderDefaultSectionSizeVertical`, so every table follows, and one that sets its own size keeps it |
| Rows asked for again when the font changes | new | a header reads the metric when made and at a style change only: at 40 px of font the row stayed 21 |
| A finger is Android or a `TouchScreen` | fuzzypickles, softkeys | not the phone's layout, which may be chosen under a mouse |
| `qtkit_set_finger` for a test | fuzzypickles | a test has no devices |
| The box outlined halfway to the text, a third when disabled | diskcfgd | over Fusion alone here, since another style draws its own shape |
| The palette left as it was | new | diskcfgd set it again after the style, which marks it as the program's choice; `setStyle` keeps it by itself, and the suite checks the mask |

| A button that is on filled to 1.6 to 1 from its own colour, and from a third lighter | hydra src/theme.cpp | its person could not tell a held button; Fusion gives 1.15 dark and 1.26 light here, qtkit 1.76 and 1.74. snurra's `snurra_show_on` filled it with the highlight, one button at a time: the highlight is the desktop's and may be near the button's own colour |
| A disabled icon half as faded as Qt's | hydra src/theme.cpp | Qt takes its colour and then 40% of its contrast, and the shape goes |
| Controls 48 px for a finger, by the style | fuzzypickles | beerssh's `ui/touch_metrics` walks each finished form and sets a least height. Its reasons (its session, 2026-12-17): a walk tells a part from a control, and a test can ask each widget. A style was not tried, and the walk is done again for a widget made later; four were missed |
| The line in a spin box or combo box left to its box | beerssh | the fault it expected of a style, that parts are asked as well as controls; the box is sized round its line |
| Sliders among them | beerssh | dragged, which is harder than a tap |
| Only where there is a finger, inside the function | new | fuzzypickles asks both questions at each caller, having once asked one |
| Off until asked for | fuzzypickles | a touchscreen laptop is mostly used by its mouse |
| No frame nor hover left on what was tapped | fuzzypickles | |
| A menu item wider by two letters on a phone | hydra | fuzzypickles gave 24 px for the same cut labels; letters follow the font |
| Qt's own blue a shade darker | fuzzypickles' look at itself, 2026-12-24 | white on `#308cc6` is 3.7 to 1, where 4.5 is wanted for words, and every chosen row stands on it. That one colour alone: any other is somebody's choice. The dark palette's accent likewise, 4.3 to 4.8 |
| A list's tick box pressed anywhere in the first 48 pixels of its row, for a finger | fuzznet `gui/tasks_view.cpp`, 2026-12-28 | it is about 11 dp there, and a finger at its edge opened the row. fuzznet filters the list's presses; by the style every list has it, and it is drawn as it was |
| The arrows of a row of tabs 48 wide for a finger | netcfgd's style sheet, 2026-12-28 | 16 of 48 |
| What is pressed inside a control 48 wide too: a number field's steps, the arrow of a list to write in, of a date and of a button with a menu beside it, the cross in a field and on a tab, a calendar's months; 48 tall a heading that sorts | new, 2026-12-28 | the controls were 48 and these were not: a number field's arrows were 14 by 21, one over the other. netcfgd makes 49 such fields and beerssh 13, and neither calls `qtkit_set_touch()` yet, so theirs still are; both were told. Asked by pressing each, in both directions of writing |
| A number's steps are a minus and a plus beside each other | GTK 3's spin button | two arrows of 48 do not go over each other in 48. In a field a program made narrow they are as wide as leaves five digits |
| Those steps over each other, as Qt has them, where a style sheet gives a number field a border or a padding under Qt 6.8 | read again, 2026-12-28 | the sheet places the line itself and leaves room for one step: the minus lay under the number. So too in a calendar's year, whose plus lay over the next month |
| 24 between two panes | Material's handle between panes | it was 4; 48 would be an empty strip across a phone. `setHandleWidth()` holds |
| A button of an icon, an arrow or one sign alone 48 wide too, where its program set no least width | new, 2026-12-28 | 24 wide. Every row of such buttons in the six programs that ask for a finger's sizes was measured at 360 px and none stops fitting; two signs ("fx") would have cut snurra's names. One its program made narrow has a row to fit in, beerssh's file panel by a comment that says so |
| A list as low as under a mouse all the same | netcfgd `gui/src/table_view.cpp`, 2026-12-28 | Qt makes one at the least as high as its scroll bar, whose handle is 48 then: 110 for a table of one row, and netcfgd's window was 665 high on a phone of 640 |
| Left: a tick box in a group's title and the arrow of a tree's branch | | 14 and 20 wide. No program here ticks a group, and a wider step in for each branch is taken from the words |
| A check box's square and a radio button's ring three quarters of the text's height at the least | bbq-predictor, 2026-12-24 | Fusion's is of one size, so with a phone's text at twice the size whoever needs it could not see whether the box was ticked. At the usual size nothing changes |
| Disabled words halfway to their ground, where the platform gives them the enabled ones' colour | diskcfgd, 2026-12-25 | Qt's Android plugin fills that group from the theme's colour for no state at all, which is the enabled one: every disabled button, row and label looked as if it could be used. Mended as it is drawn too, as Qt gives a kind of widget a palette the style is not shown |
| For a finger the scroll bar is 20 px across and its handle 48 long at least | the holder, 2026-12-25 | in a long list Fusion's handle was a sliver |
| The hint and the chosen row's words mended where they cannot be read | fuzzypickles | it replaced every hint; a palette whose hint reads is left here |

Measured on the dark palette, the brightest pixel of an unticked box above
its ground: Fusion 2 of 255 (a radio button 0), qtkit 98 (80).

**An application's style sheet may be there first** (2026-12-28): the style then is one
of Qt's with no name, and `install` left it alone with a word in the debug log. It
takes the sheet off and puts it back.

**A hint is told from what is written** (fuzzypickles, 2026-12-28). Android gives lines a
palette of their own with the hint darker than the text, and an empty field looked
filled. Mended where it is no fainter on its ground than the text is
(`make test-phone`, `hint`).

**A program on a terminal with qtty calls
neither it nor the theme**, four pixels there being four cells; situ's
does not already. **A program's own proxy style** has no name to make
another by, so `install` leaves it and answers false; give it qtkit's as
its base, `new their_style(new qtkit_style("Fusion"))`, and put it on again
at `applied_changed`. A style derived from `qtkit_style` is left in place for
as long as the base is the one it was made with, which is what fuzzypickles
does (2026-12-17).

Each was broken in turn and the suite failed: the theme setting a bare
Fusion, the font change not followed, the box not outlined.

**Turned on and off with the windows there** (2026-12-28). Each widget is held by a
`QPointer` as it is told, since some make their children anew then and the program
ended; a tab's cross is given its size again, which Qt does once; what Fusion has
drawn is forgotten, as it keeps an editable list's picture by its size alone; and
`qtkit_keep_window()` puts back no handle's width that is the style's own.

### Readable colours {#contrast}

Status: settled 2026-12-28
Decides: contrast

`include/qtkit/qtkit_contrast.h`, from snurra's `src/controls.cpp`: five trees
work out WCAG's contrast, this one's style among them. A colour that cannot be
read on its ground is moved, in its own hue, until it can. `qtkit_dim()` is new:
the usual way to words that matter less is the palette's Disabled text or its
placeholder, and Fusion's Disabled is 1.9 to 1.

## The wrapping label {#wrapping-label}

Status: settled 2026-12-17
Decides: wrapping-label

`include/qtkit/qtkit_wrapping_label.h`. A label given the height its text
needs, that breaks inside a word no line has room for; and help text kept
with the control it explains. Measured here: in a 220 pixel window at its
least height, a wrapped `QLabel` of one long sentence is 80 pixels short
of its text, cut with nothing to say so.

Read in full: diskcfgd's `src/wrapping_label.h`, beerssh's
`src/ui/wrapped_note`, netcfgd's `ncfg_wrapping_label` in
`gui/src/layout`, and hydra's `wrapping_delegate` (a list's cells: another
fault, see the candidates).

| Part | Taken from | Why, and what the others did |
|---|---|---|
| The least height is the height at the width it has | diskcfgd | beerssh set the size policy alone, which `setWordWrap` does too, and which a layout at its least size does not ask |
| Only once a layout has given it a width | diskcfgd | before that it is 100 pixels wide, and a dialog sized by that opened 1261 pixels tall |
| Asked again on a change of width alone | diskcfgd | the height it asked for is a resize too |
| A floor in height, not squeezed | beerssh | |
| A word broken where no line has room for it | netcfgd | a key made the window wider than a phone; the text is not altered, so it copies whole |
| Only then drawn here, QLabel drawing the rest | new | netcfgd drew every text itself, and lost alignment, the disabled colour, rich text and selection by the mouse |
| No height with nothing to say | fuzznet `gui/plain_label.h` | the line a view answers on was a gap in the page |
| Its height by its width whatever policy it is given | bbq-predictor, 2026-12-24 | `QLabel` notes it in the policy as its text changes: a policy set later forgets it, and at 200 % text a status line showed one and a half of its three lines |
| A word up to 24 characters never squeezed | new | netcfgd's label could be squeezed to eight, ordinary words broken |
| Copy from a menu, asked for | netcfgd | there on every label; a broken word cannot be selected |
| A note and its control one row | beerssh | the holder, 2026-10-31: help text as far from the next control as from its own is "unclear what it pertains to ... general advice for widgets". Pairs hide together, and the control keeps its name for a screen reader |

**A check box and a radio button of the same kind**
(`include/qtkit/qtkit_wrapping_check.h`, 2026-12-23). Qt draws several lines
there and breaks none, and asks for the whole sentence as its least width.
netcfgd broke the text itself once, at 260 pixels, in a walk over every window
(`gui/src/layout.cpp`); some 24 boxes in seven trees are as long. Here text() is
left as it is and the break goes by the width, in the option Qt draws from, where
the language it is in may break a line.

Text that is selectable, rich, or has a buddy breaks between words only, as
`QLabel` does.

What it lays out to know whether a word is too long is kept for as long as
text, font and width are the same: a stack of pages asks every label of every
page, hidden ones too, at each turn, four layouts of the text each time
(netcfgd, 2026-12-23, 5 to 7 % of changing a tab there). Qt's own layout of
the rest is not kept, as what it goes by is Qt's to know.

## Words as written {#plain}

Status: settled 2026-12-17
Decides: plain-words

`include/qtkit/qtkit_plain.h`, from fuzznet's `gui/plain_label.h`, the one
copy, read in full. Qt shows a label's or a tooltip's text as rich text where
it looks like it, so a file, a contact or a page named `<b>...` styles the
line that quotes it: fuzzypickles saw a question turned bold (its inbox,
2026-11-27). The other programs make their labels with Qt's own and had
nothing against it.

| Part | Taken from | Why, and what fuzznet did |
|---|---|---|
| Every label made plain as it is first shown, by one call | new | there each label is made by a function and the gate refuses `new QLabel(`; a program of 130 labels takes one line here |
| One that set its format left as it is | new | rich text is then what is asked for |
| A tooltip escaped as it is shown, a list item's and a tab's too | fuzznet, its `fzn_plain_tip` | there where it is set; names come mostly by a model's `ToolTipRole` |
| One escaped already left as it is | new | a view that came with `fzn_plain_tip`'s in it, in a program that makes the call, showed its tags (fuzzypickles, 2026-12-18). The two write the same text, so it is known by its form; one with markup inside is escaped all the same |
| A message box with one of Qt's icons made plain | new | a question names a file as often as a label does. One without is left: `about()` is rich and cannot say so, and by its picture counts as having none (2026-12-28; until then every box was left) |
| The date typed over a calendar left alone | new | Qt marks the part being typed in bold and does not say so; the tags were shown (2026-12-28) |
| Opt in | new | a program with rich labels that never said so would show their tags |

**A caption** is `qtkit_plain_caption()` (2026-12-25): five programs double the
"&" of somebody else's words by hand and each has places it forgot, a
session's title among them, which the machine at the other end may set. It is
the program's to call: an "&" of its own names a key.

**A widget's own tip by where the pointer is comes first** (snurra, 2026-12-28): the long
one it has for the rest was shown over all of it, since a tip is broken into lines.
The widget is asked, with its tip as written in place of its own meanwhile, and
what it shows stands. Asked first and mended after, a name with markup in it would
have been read as such once, with the files it names.

**A menu's tips** are shown (2026-12-25), as Qt does only where a menu was told
to: fuzznet, netcfgd, snurra and diskcfgd tell some of theirs, and qtview's
recent files and hydra's notifications have tips nobody could see.

Not taken: a label with nothing to say having no height, which
`qtkit_wrapping_label` has.

## The wheel {#wheel}

Status: settled 2026-12-17
Decides: wheel-to-page

`include/qtkit/qtkit_wheel.h`. Inside a scroll area the wheel scrolls it,
whatever control the pointer is over, and changes none. One copy, beerssh's
`src/ui/scroll_guard`, written after its person scrolled past the colour
scheme and had it changed, applied and saved.

| Part | Taken from | Why |
|---|---|---|
| Focus or no focus | beerssh | who has just chosen a value is the likeliest to wheel next |
| Scroll bars left out | beerssh | they are sliders, and forwarding through them recursed until the stack ended |
| Controls added later | new | beerssh's is called when the page is full; here a child's arrival is watched |
| The notch given to the bar's own `event()` | new | beerssh worked out lines and pages itself, and dropped what a touchpad's small steps leave over; called directly it meets no filter and no parent, so it cannot come round |
| A list with nowhere to scroll passed over | new | beerssh stopped at the nearest scroll area, so a combo box in a short list held the page still |
| Not past the window's edge | new | a dialog's parent may be on a page, which beerssh's scrolled from inside the dialog |
| A tab bar too | new | it turns by the wheel in the same way |
| Kept from a control on a page that fits | beerssh | it would otherwise change by the wheel or not by the window's height |

Asked for by a page, not done by the style to every program: a slider on a
page that scrolls may be one its program wants turned by the wheel.

## Lists {#lists}

Status: settled 2026-12-23
Decides: lists

`include/qtkit/qtkit_list.h`: four things for a tree or a table.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| A column that fills and can be dragged | hydra, src/list_columns.h | a `Stretch` section fills and cannot be dragged; eight more views in four trees have one (2026-12-17) |
| Only the mouse makes it a person's width | new | hydra took any resize for a drag, so a program restoring saved widths stopped the column filling for good |
| Only its left button | snurra b43706c | a right press opens a menu, which takes the release, and every later resize was a person's |
| Tables too, and columns made after the call | new | hydra's was for a `QTreeView` with its columns there |
| Text that wraps in its column | hydra `wrapping_delegate` in `notification_window.cpp` | `setWordWrap` wraps what a tree draws and leaves the row one line high: measured 17 pixels where 102 were needed |
| Its height asked of the style, told the column's width | new | hydra measured the text itself with margins guessed to match; the style ignores a rectangle with no height, so it is given one |
| Columns hidden in a narrow view | fuzzypickles `gui/src/narrow_tree.h` | by the view's own width here; fuzzypickles' host says when. One the program hid stays hidden |
| The place kept by scroll and by the chosen row's key | fuzznet `gui/keep_place.h` | fuzzypickles `gui/src/keep_scroll.h` kept the scroll alone, for any scroll area, which this does too |
| The cell, and not its row alone | fuzznet `gui/keep_place.h` | the first column was made current, and a person going along a row by the keys was back at its start with each refill (2026-12-28) |
| Folds not guessed among branches of one name, or of none, once they are more or fewer | new, reported by fuzznet, 2026-12-28 | each had the first one's: a conversation put away opened another heading |
| Every chosen row, and what was open | snurra, src/library.cpp | fuzznet kept one row, and a tree came back shut |
| A click on a row remade meanwhile | snurra, src/library.cpp | Qt goes by the index, which a refill drops, and says nothing: no folder opened while ten thousand tunes were read. The row goes by a name the program gives; snurra's was inside its own view, and mended a double click and a folder's tap |
| A branch and a row known by the names on the way to it | new | of two called `src` the first was opened or shut as the last had been, and of two rows the first was chosen for the other (2026-12-28). One that moved goes by its own name, where no other has it |
| The scroll last, after the layout | all three | choosing a row scrolls to it, and the bar's range is not known before |

**An empty list says why** (`qtkit_say_when_empty`, hydra
`src/empty_state`, 2026-12-28; beerssh had a row that was none). hydra's
reasons are kept: the words are in the list and not under it, a click goes
through them, and the view is asked nothing while it is destroyed, when it is
a view no longer. New: it looks as the viewport is painted, and so sees a model
set later and rows that a filter hides, which no signal tells; and its words
can be read, where hydra's took the Disabled colour (*Readable colours*).

**By the keyboard and a remote** (`qtkit_open_by_keys`, beerssh
`src/ui/list_keys`, 2026-12-18): a list a tap opens, by `clicked()`, did
nothing for Return. beerssh's reasons are kept: `activated()` comes with every
tap too where the desktop opens by one click, and no row is marked until
something has gone to it. New: any view and not a `QListWidget` alone, and a
row that is off is not opened.

**Searched by the keyboard** (`qtkit_find_by_keys`, 2026-12-24): snurra's
library and hydra's history and settings each send Down from the search field
into the list, by hand; a dozen search fields of hydra, beerssh, fuzznet and
diskcfgd do not, and there only Tab leads to what was found. Kept of each: a
row already chosen stays so (snurra), a heading is no row, and Return opens
the first found and is kept from the dialog, where it was OK and closed it
(hydra). New: a row the search has hidden is passed over.

**Copied from** (`qtkit_copy_from_lists`, netcfgd `gui/src/item_copy`; the
holder, 2026-12-13: "many fields can be selected but not modified or
copied"): Qt's Ctrl+C copies the current cell alone, and nothing offers more.
One call for every view there is or will be, netcfgd's way. New: rows of a
tree go by their branch, where the first of two branches became one line;
columns and dragged rows go as they are shown, hidden ones not at all (rows
that a filter hid in a table since 2026-12-28: Qt chooses those too), and a
cell not chosen beside one that is keeps its place; a view
with a menu by its own event handler keeps it, which nothing else tells of;
and where nothing can be chosen the row pointed at is copied. A `QDialog` takes
every such question, for the What's This it mostly has none of, so no list in a
dialog had a Copy until 2026-12-28; now it counts as answered there only if
something was shown. Nor had one in a window opened from a menu's row, the menu
being asked for still.

**Still under a finger** (`qtkit_still_lists`, one call for every list): what
Qt does by itself after a press, and nobody asked for.

- hydra `src/still_lists.h` (the holder, 2026-12-13: "when you select things
  in a list it jumps the view to the start of that row"). A press starts a
  timer, of a double click's time and 100 ms, and then the view scrolls to the
  row; a tree goes sideways to where its column begins. Ten more programs have
  lists and none had this. Off while the press is handled and no longer, as
  hydra has it, so that the keys and a drag to the edge still scroll.
- fuzzypickles `gui/src/main_window.cpp`: a list asks for a phone's keyboard
  wherever its current row could be edited, though the list lets nobody. New:
  one that begins to edit at any key still asks on a desk, or a word composed
  for a cell in Chinese would never reach it.

And the place kept no longer opens a branch folded over the current row, which
diskcfgd had met in its own refill and mended there: a tree opens what is over
a row it goes to.

**Not filled under a press** (`qtkit_refill`, 2026-12-25), from fuzznet's
`fzn_press_hold` and fuzzypickles' `main_window::finger_down()`. A list filled
between a press and its release lost one tap in fourteen on fuzzypickles' list
of conversations, and with a row's menu open "Share my location", chosen for one
person, was done for whoever had moved to that row.

| Part | Taken from | Why, and what the other did |
|---|---|---|
| A piece to a view, given what fills it | fuzznet | fuzzypickles asks in each of its three refreshes |
| A menu or a sheet open holds it as well | fuzzypickles | fuzznet's was a press alone, and its view was the one with the menu |
| Ten seconds for a press with no release | fuzzypickles | fuzznet's three are less than a slow hold for a menu |
| Its own popup does not hold it | new | a list in a drop-down would never fill |
| Whatever ends it, looked for every 50 ms while something is owed | new | a menu, a combo box's list and a sheet each end in their own way |

**A table filled where it stands** (2026-12-28), by `setItem()` and not cleared
first, keeps Qt's choice at the row's number, or on the row beside one taken away:
Delete, pressed next, was for a row nobody chose. netcfgd cleared the choice by
hand and fuzznet kept a class over `qtkit_keep_place` for it; it lets go of every
row it did not find again. Where nothing moved, nothing is told.

**A tap on a branch's row opens it** (`qtkit_open_by_tap`, 2026-12-28): dirigent's
waiting list, snurra's library and one heading of fuzznet's each did, as the arrow
is 20 wide. Not by itself in every tree, since what a tap on a branch does besides
is the program's: diskcfgd's shows the array. An arrow of 48 was weighed, and takes
half the width of a phone at the fourth step in.

**Rows of one name in one place** (2026-12-28) are told apart by their order,
as long as they are as many as before the refill: of two the second was chosen,
and afterwards the first, for Delete to act on. With one more or fewer nobody
can say which is which, and none is chosen; the first was, for wanting to
choose something. `qtkit_fill_combo()` goes by the order as well, and takes the
last there is, as a combo box shows something in any case.

**A combo box filled at each look** is `qtkit_fill_combo()` (2026-12-25), from
fuzznet's `fzn_combo_fill` and fuzzypickles' `fzp_fill_combo`. Both leave the
same entries alone, and wait while the list is open; fuzznet's did not know of
qtkit's sheet, which fuzzypickles shows its combo boxes in. The combo box says
once that its choice changed, where both had it told of -1 and the first row on
the way. And the sheet chooses the entry that was read on the row and not the
row's number, as entries came and went under it: whatever fills them, the
person tapped "bob".

fuzznet's `fzn_keep_answer`, which keeps the answer on a view's status line
across a refresh, knows how its views talk and stays there.

## Fitting the room {#fit}

Status: settled 2026-12-17
Decides: fit-the-room

`include/qtkit/qtkit_fit.h`, each from one copy.

- **A dialog that wants most of a phone's screen has all of it**
  (2026-12-25; hydra `src/android_dialogs.cpp`, netcfgd `ncfg_mobile_fit` and
  beerssh `bssh_fit_dialog_to_input`, each its own). Qt opens every window
  full there but a dialog
  (`QAndroidPlatformIntegration::defaultWindowState()`), and one made for a
  desktop had its buttons off the edge. hydra fills with every one, and had to
  move a small question down from under the status bar; netcfgd leaves a message
  box; beerssh says so for each. Here by what it asks for: two thirds of the
  screen is what Qt gives a window by itself on a desktop, and more was cut off.
  **No least size keeps it wider than the screen** (hydra `android_dialogs`): one
  that its program set for a desktop is cut to it (2026-12-28).
- **Such a dialog has its title and an arrow to close it by** (2026-12-28;
  dirigent `phone_dialogs`, snurra's cover): Android draws neither over a window.
  dirigent put them in as the first row, which wants a form or a column; here
  they are where a layout keeps its menu bar, which every kind has. Not in a
  wizard, which has a title and a Back of its own. `qtkit_give_heading()` for a
  dialog that is a page of its window (netcfgd, all 26 of its).
- **A window opens as it was left** (`qtkit_keep_window`, 2026-12-28), and its
  splitters: hydra, diskcfgd, qtview and dirigent each. Saved soon after a
  change is hydra's, since the others lost it where the program was killed;
  before it is shown is diskcfgd's. New: nothing is kept of a window that was only
  looked at. Where to keep it is the program's, as each has a store of its own.
  Of a splitter's state the sizes alone are put back, and none where the panes are
  another number: Qt's has all that the program set, and a new pane at nothing.
- **What a new program met** (2026-12-28, one written from the README alone): a
  form dialog narrower than 480 opened half as high as it needed, since it was
  asked for its size with the labels still beside the fields; a wrapped text
  beside them was cut as they moved, as `QFormLayout` places its rows by the
  heights of before; and the area had the focus and not its first field.
- **A window opens within its screen** on a desktop (2026-12-25): hydra
  (`open_at_size`), netcfgd (`ncfg_resize_to_screen`), diskcfgd, beerssh,
  bbq-predictor and snurra each bound some of theirs, with a margin of 40 by 60, a
  tenth, or none, which put the buttons down by a title bar's height. By
  `qtkit_start()` for all; a size below the window's least is not forced on it.
- **A stack as large as the page it shows** (fuzzypickles
  `gui/src/shown_page_stack.h`): `QStackedWidget` asks for its largest,
  and a list on a phone was as tall as the conversation behind it. New: its
  frame counted, and the page's height at the width the stack has, as its hint.
  Passed on as a height for a width it did nothing: a layout asks the layout
  inside a stack for that, which answers for the tallest page (2026-12-28).
- **Tabs as high as the page in front** (netcfgd's `ncfg_tab_group`,
  2026-12-23): `QTabWidget` asks every hidden page for its height at a width,
  and each wrapped label shapes its words again for each ask. netcfgd measured
  a switch at 61 to 66 ms of processor time and 26 to 34 with it, drawn the same
  to the pixel. The size hints are left Qt's, of the largest page: a window
  that grew and shrank with each tab would be the worse fault.
- **A label cut with an ellipsis** (fuzzypickles `gui/src/elided_text.h`).
  There the label's text was the cut one and the whole a property, with an
  event filter for the owner to pass events to. Here `text()` is the whole
  and the cut is in the drawing, so nobody has to ask again. Its least
  width is four letters; the whole is the tooltip only where it is cut.
- **A form whose labels go over its fields by width** (beerssh
  `src/ui/form_wrap`): by touch, an unfolded phone had a layout for its
  small screen and a narrow desktop window starved its fields. beerssh does
  it below 600, the width its whole layout turns on; here the program says,
  and 480 where it does not, since many a desktop dialog is narrower than
  600 and stacking doubles its height, which is the holder's complaint
  about our windows (*The style*).
- **A form that scrolls only where it must** (diskcfgd `src/settings_dialog.cpp`
  and netcfgd's network and interface dialogs, each by hand, 2026-12-23):
  `QScrollArea` asks for 36 letters by 24 at the most, so netcfgd's address
  fields read "192....". diskcfgd's, which knows a form whose height goes by its
  width, as a class; netcfgd resized the dialog once, in its constructor.
  The nine tenths of the screen are the window's, since 2026-12-25: counted for
  the area alone, netcfgd's dialogs with a note and buttons under it came out
  886 pixels high on a screen of 900, with Save under the edge, and diskcfgd's
  1128 on one of 1080. The area looks at the box layouts round it, so that
  `resize(sizeHint())` is right as it stands; the other way, a function to call
  in place of it, would have left each dialog written before as it was.
- **A window kept on the screen** (beerssh's `bssh_fit_on_screen` for a tab torn
  out, snurra's `keep_on_screen` for one that grew and `show_at_pointer`; each
  met on Xvfb as a window mostly out of sight). The frame counts, as in snurra's
  alone, and one that fills the screen is let be. A size and place remembered
  from before are `restoreGeometry()`'s, which sees to it itself.
- **A part of a page that opens under a heading** (beerssh `bssh_foldable`
  in `src/ui/form_wrap.cpp`; the holder, 2026-11-02): what one host in many
  sets squeezed what every host has into a strip.
- **What in a view is not compact**, for a test (fuzznet
  `gui/test/shot.h`, which found 83 faults in forty views). It answers with
  sentences where fuzznet's ended the test, and a widget meant to be roomy
  says so by a property.

## The notice bar {#notice}

Status: settled 2026-12-17
Decides: notice-bar

`include/qtkit/qtkit_notice.h`, from fuzzypickles' `gui/src/notice_bar.h`
and fuzznet's `gui/notice_line.h`, written after it.

| Part | Taken from | Why, and what the other did |
|---|---|---|
| The text a line to itself, the buttons wrapping under it | fuzzypickles | in one row its text was a column one word wide on a Fold, and the page wider than the phone; fuzznet's is one row |
| Beside it where all of it fits on one line | fuzzypickles, later | two rows on a desktop for one short line (the holder, 2026-12-17: every widget too high). It holds the buttons to their width, and so a window to the width of both; here the bar always says it can be as narrow as with them under the text |
| Any number of actions | fuzzypickles | it had two; fuzznet one |
| Cleared before the action runs | fuzzypickles | fuzznet's action is to say what it came to, and one that does not leaves its question up |
| A refresh clears what a refresh said alone | fuzznet | the answer to a person's act was gone with the next poll |
| `said`, for a log | fuzznet | |
| Plain and selectable text | fuzznet | fuzzypickles' was plain |
| The note's colours by role | new | fuzzypickles copied them when it was made, and kept a light note on a desktop turned dark |
| Read out as it appears | new | a message box is, as it opens. By `qtkit_announce()` since 2026-12-25 (see *Read out*): it was silent until then |
| Tab goes to the actions and then to Dismiss | fuzzypickles' look at itself, 2026-12-24 | made after the page, the actions came after all of it, and the one that answers the question last |

## Read out {#read-out}

Status: settled 2026-12-25
Decides: announce

`include/qtkit/qtkit_announce.h`, from fuzznet's `gui/announce.h` and beerssh's
terminal. The notice bar raised `QAccessible::Alert`, and fuzznet and fuzzypickles
took it from there, taking it to be heard. **Nobody hears one**: Qt leaves it out
on Linux (`atspiadaptor.cpp`, among the events ignored) and on Android
(`qandroidplatformaccessibility.cpp`), and on Windows plays a sound for it (Qt
6.12's source). `QAccessibleAnnouncementEvent`, which beerssh uses and Qt has from
6.8, is passed on by all three. Before 6.8 there is only the alert.

- A line's words once they have stood 0.4 s, by its being painted: fuzznet's, a
  label saying nothing as its words change. The same words after others are
  said again, where fuzznet's are not: the second try failed as the first did.
- Nothing is announced of what stood there as the window opened: a reader
  finds that by itself.
- **A calendar's parts have names** (fuzznet `gui/calendar_view.cpp`,
  2026-12-28): Qt gives its two arrows none, nor its days and its year. By
  `qtkit_start()`, for every calendar there is.
- **A field whose only label is the grey words in it is named by them**
  (2026-12-28): hydra, snurra, diskcfgd and fuzznet say them twice at each such
  field. Qt gives them as its description, and the name is empty. An example of
  what to write is a poor name, and better than none.

## Navigation {#navigation}

Status: settled 2026-12-17
Decides: phone-navigation

`include/qtkit/qtkit_navigation.h`: fuzzypickles' `gui/src/fzp_tab_strip`
and `gui/src/fzp_bottom_nav`, the one copy of each. Their sizes follow
`qtkit_set_touch()`, where theirs are told. New in the strip: made from a
`QTabWidget` by one call, which was the window's; its scroll bar under the
tabs rather than over them; and a mouse's wheel takes it along.

**The bar in a narrow window with a mouse** (2026-12-25) has its icons over the
words, as for a finger, as soon as one word would not fit beside its icon: Qt
cuts a button's word in the middle, and at 360 pixels fuzzypickles' Content and
Connection were "Co...nt" and "Co...on".

## Where the keyboard is {#focus}

Status: settled 2026-12-25
Decides: show-focus

`include/qtkit/qtkit_focus.h`. fuzzypickles compared pictures of some twenty of
its lists with the keyboard on them and off: not a pixel differed where no row
was current, nor on a text that can only be read. Qt marks a row and leaves the
rest to the style, and Fusion does nothing. Framed now, a page that scrolls as
well, which Tab stops at just as silently.

- Only where the keys are what moved it, by the reason Qt gives with the
  focus and by a key having been the last thing pressed: Qt gives Tab's reason
  too where it moves the focus itself, off a button its own click hid. Its mark
  on the window, which Fusion goes by for a button, was still
  there after a click elsewhere (Qt 6.8).
  A frame round every list pressed on would be new
  on each desktop, and nobody asked for it.
- Inside the edge and not by `QFocusFrame::setWidget()`, which draws outside
  the widget: a list against the window's edge would have none of it.
- Rejected: making a row current as the keyboard comes. `qtkit_open_by_keys`
  keeps Qt from it on purpose, as an unasked choice is acted on by the next key.

**Tab leaves a table** (2026-12-25, from fuzznet's `gui/tab_leaves.h`; fuzzypickles
met it going round its window by keys). A `QTableView` takes Tab for its cells and
goes from the last to the first, so nothing after it could be reached forwards. In
Qt a list and a tree let it by. Off for every table by `qtkit_start()`, as no tree
turns it on; netcfgd makes 48 and turned it off for none. A box to write in, which
takes Tab for its text, is left: in a piece of configuration that is wanted.

## Buttons {#buttons}

Status: settled 2026-12-17
Decides: buttons

`include/qtkit/qtkit_button.h`: snurra's `snurra_show_active` (the holder,
2026-12-17: a button with "something active inside it ... should be
coloured or highlighted") and `snurra_help_button` (the holder,
2026-12-15), the one copy of each. A button that is merely on is the
style's, above.

`qtkit_overflow_button(menu, parent)` is three dots with a menu behind them
(2026-12-28): netcfgd, fuzzypickles and beerssh each made one. Two draw the dots
and one writes U+22EE, which a phone's fonts may lack; two open the menu by hand
to be rid of Qt's arrow beside the dots, which here is left out of what is drawn,
so that Qt still places the menu and closes it at a second press. netcfgd's asks
for the size it is given, as a tab widget goes by nothing else and put it 16
pixels past the window's edge, and opens by the Menu key where nothing else takes
that. On a desktop the key is left alone: the context menu is made of it before
the window hears of it. What the menu holds is the program's.

## Fingers {#fingers}

Status: settled 2026-12-17
Decides: finger-scroll, menu-on-hold, own-finger, caret-in-sight

`include/qtkit/qtkit_finger.h`. None of it reacts to a mouse, so nothing
is asked by platform, and the suite works it with touches Qt's own test
library makes. Read in full: fuzzypickles' `gui/src/finger_drag.h` and
`page_scroll` in `gui/src/main_window.cpp`; hydra's `src/touch_scroll.h`;
the scroller in snurra's library view and beerssh's and bbq-predictor's
calls; beerssh's `src/ui/long_press`, snurra's `hold_filter` and
`finger_filter` in its `controls.cpp`, and fuzznet's conversation view.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| One filter follows the finger and moves the area's `QScroller` itself | new, 2026-12-25 | *What a finger on a list is*, below. Until then `TouchGesture` and a filter that cancels the press, fuzzypickles'; hydra, beerssh, snurra and bbq-predictor take `LeftMouseButtonGesture`, which holds every press back a quarter of a second and takes a real mouse's drag, which selects |
| A press the system takes away presses nothing | fuzzypickles | Back's gesture clicked what lay at the edge |
| The inner of two areas first | fuzzypickles | both took the finger and the page won |
| A list by the pixel | all | a finger's 160 pixels were 160 rows. A tree whose rows may differ in height only once a finger comes (2026-12-28): it asks each row for its height at every change then, 1.4 s for one more of 20000 on a desk |
| No bounce past the ends; a swipe kept to its way | hydra, snurra | the holder on a Fold3, 2026-12-15: "the whole frame moves in all directions outside bounds" |
| A slow drag stays where it is let go of | new | `QScroller` takes the speed of the last pixels before the lift whole where they go back, and Android has a moving finger a little ahead of where it is. Since 2026-12-25 the lift is no movement at all. A page dragged 173 pixels flew back to 0 on Android 16 (2026-12-24); in the suite three pixels back after 2 ms are 580. It is stopped where it would run on otherwise than the finger went in its last 100 ms |
| Every list and read-only text, as it is shown | hydra | the others name each list, and forgot some |
| A text to read has no press until the finger has shown what it is | beerssh's report | it chose words under the finger that dragged it (2026-12-24, and seen here: 288 characters while the text went along). A tap is given as it lifts, so links open and a drag leaves what was chosen; still for half a second chooses the word, and the finger then more. Where the hold is for a menu it stays that. Text to write in keeps what Android does |
| What was chosen in a list is put back as a finger strays from its press | beerssh's report | Qt does so only where the list itself is scrolled; a list too short for it went from row to row and kept the last. A list whose rows are dragged is left alone |
| A combo box opens as the finger lifts | hydra | its release shut the list it had opened. beerssh drops a release that had no press; hydra's also keeps a page dragged by the box from opening it, with the cancelling here |
| A menu on lifting, after half a second | beerssh | one opened under the finger was shut by its release on beerssh's phone; snurra opens it at 600 ms, fuzznet by a timer too |
| By the event a right click sends | new | beerssh has a signal, snurra emits `customContextMenuRequested`; the event reaches every way a widget has of having a menu |
| What was pressed let go of first | new | beerssh swallowed the release, and a button stayed down |
| Several fingers, each its own press | snurra | Qt makes a mouse of the first alone |
| A held button not let go as the next takes the focus | new | snurra's take none, and did not meet it; a `QPushButton` does |
| The caret in sight as the page shrinks | fuzzypickles | |

**Tried on an emulator on 2026-12-17**, Android 16 and Qt 6.12.0, in a small
program with all of it in one window. As it should be: a page dragged and
flicked by a button and by a combo box, a list in it that goes first and the
page after, no row left chosen by a drag, combo boxes tapped for
30, 60 and 120 ms, a menu held for, two buttons held by two fingers, and
Back's swipe over a button (8 of 8 clicked nothing). A field under the
keyboard is in sight both ways: with Qt's own manifest Android moves the whole
window up, and with `adjustResize` the page shrinks and is scrolled.

**Whose manifest says nothing of the keyboard** (2026-12-28, Android 16, Qt
6.12.0) has the window moved the other way too: for a field at the top Android
moves it *down* by 120 pixels, a black strip over it, with qtkit's bars mend or
without. Qt chooses that in `QtInputDelegate.updateSoftInputMode()`. Qt's class
could be told otherwise from here, and is not: a page that cannot scroll is
squeezed by `adjustResize` where it was moved, so it is each program's to take.
The README asks for it and the log says where it is missing. diskcfgd tried it and
left it out (2026-12-28): headers, two rows of tabs and a footer kept their height
over a form that was squeezed to nothing. So `qtkit_make_way(part)` has a part the
program names go while the keyboard is up for a field that is not in it, and come
back as it goes. Known by the window being lower than three quarters of what it has been at that
width, since Qt's word on the keyboard is wrong as it comes and goes, and Android
takes the keyboard off what it says the screen has too. Since Qt 6.9 the window is as
high as before, and the keyboard in the margin its contents keep clear of: by its
height, nothing ever went (`make-way`); and for the parts
named alone, as a footer with the only button to go on by is not to go. Found as
`finger/step` "failed on slow machines": it failed on a quiet one, in the
package without it, each time.

**What a finger on a list is** (2026-12-25; the holder: on a phone lists
"often keep selecting instead of scrolling", and the scroll bar "has some
finicky behaviour"). Qt's own gesture was at the bottom of it: each area under
the finger decides for itself, a finger that begins sideways has it given up
until it is lifted, it wants a longer way than Android does, and until it has
made up its mind the list has the press and chooses. So no gesture is grabbed;
Android's own rules are the model.

| Part | Why, and what Qt did |
|---|---|
| It scrolls from 8 px, the way it mostly goes, else the other way where only that can go | a thumb is drawn in a bow, and the few millimetres before Qt scrolled had chosen a row |
| Begun against an end, it is waited for and scrolls the way it then turns | a table at its left edge took a thumb's bow for a way further left, and stood still |
| Kept to that way until lifted, a table too | it wandered sideways as it was read down |
| A row has its press at the lift, or after half a second still | a program that opens what is chosen had opened it before the finger scrolled. A hold for a menu counts from that press's own time |
| A finger that goes on after such a rest still scrolls, and what was chosen is put back; where the list lets its rows be dragged, the hold is for that | a list with `dragEnabled` or of many choices could not be scrolled at all |
| A finger on a list that runs on stops it, and is no tap | it clicked whatever row was passing |
| A wheel or a mouse's press stops it too | it ran on to where it had been going |
| The bar's handle is dragged only where there are four pages or more, by how far the finger goes, and 48 px round it will do | Android's own list has a handle from four. The handle jumped to the finger |
| Beside the handle the content is scrolled; a tap there is one page | a finger resting there paged on and on, and one drawn up the edge of a short list went the wrong way |
| A slider goes along itself; across it the page does | a page swiped by its slider changed the setting |
| A header scrolls nothing | a finger there makes a column wider. It had no scroller of its own from the start, but the table round it went along, so that a column came out 92 wide for 40, and the drag sorted it (2026-12-28) |
| A field, a text to write in and a label are let go of as the page scrolls, with nothing chosen | the page went from under the finger, which chose what passed, and the next key wrote over it: "server.example.org" was "serv1"; a label opened its link (2026-12-28) |
| A spin box's arrow, a tab and a button with a menu wait for the lift, as a row does | each does its thing at the press: 500 was 493 at the end of one swipe. An arrow that is held begins to count half a second later for it |
| A dial has the finger to itself | it is turned every way a finger goes |

Rejected: `QScrollerProperties` alone (the sideways start and the early press
are not among them), and Qt's gesture with its press cancelled later, as
before: the row is chosen by then, and a program has been told. The scroller
itself is kept, for its running on and its stopping. A program that asked for a
scroller of its own keeps that, by Qt's rules.
`make test-phone`, `finger/long*`, has it on Android, and an emulator showed
two things no test here had, both of movements Qt makes itself. One comes
before a finger's press, to where it lands: taken for the finger before going
on, it stopped the list that ran and left the new one a tap. The other comes
before the lift, which in a flick is some 33 px behind where Android had said
the finger was: the flick went backwards, and was stopped. Where a busy
phone tells of no other movement, that one is the whole of the finger's way.

A row's press comes late, and a program that counts a hold of its own from it
opened its menu half a second after the hold: fuzznet kept a clock of every press
its windows heard, and snurra took half a second off where it knew the list for
ours. `qtkit_finger_down_for()` says how long the finger had been down by then
(2026-12-27).

A press given as the finger lifts has no button down behind it, and
`qtkit_choose_by_screen_reader()` told a reader from a finger by that button: a
tap acted twice, and in a menu's sheet the second read an action whose menu was
gone (fuzzypickles, 2026-12-25, SIGSEGV on Android 16). `qtkit_finger_acts()`
says it now, for a program that asks the same; and a sheet that has done one
thing does no other. Of the finger's way the 8 pixels it begins with are not
scrolled, as in Android's own lists.

The tries of 2026-12-17 found two faults, mended since:

- **A tap was taken for a hold.** The half second was counted by the program's
  own clock, and a busy program hears the release late: a tap of 90 ms opened
  the menu. It goes by the times the touches carry now.
- **A press that was cancelled never said `released()`**, which Qt gives as
  the pointer leaves a button and not at a release elsewhere. One that works
  while it is held would have gone on.

**The field written in is in sight** (`qtkit_keep_field_in_sight`, 2026-12-28;
netcfgd `keep_focus_seen`, fuzzypickles `page_scroll`): the keyboard's Next went
to a field half under the edge. netcfgd's moments, as the focus moves and the
keyboard comes and twice after, since the window is made lower for it later; and
the caret rather than the field, which may be higher than the page.
Not as the keyboard goes, nor where somebody has scrolled since.
`qtkit_keep_caret_in_sight()` is for one area, as it is made lower, on a desktop too.

## In the window {#in-window}

Status: settled 2026-12-17
Decides: in-window-menus, screen-reader-choice

`include/qtkit/qtkit_sheet.h`. Qt 6.12 on Android aborts a Widgets program
that makes a second window while an accessibility service runs (measured in
hydra for a menu, a popup and a dialog); TalkBack is one. Read in full:
fuzzypickles' `gui/src/in_window`, and fuzznet's `gui/combo.h`,
`gui/menu_exec.h`, `gui/choose_accessible.h` and `gui/press_again.h`.

**What a sheet leaves behind** (2026-12-28). The focus goes back where it was,
before anything is told of the closing; left to Qt it went to the window's first
field, and what was typed next with it. A menu says `aboutToHide` before its
action is done, each opened one from the innermost out, as in Qt: the other way
round, what a program or the piece itself put back undid what the action did, and
a row renamed by its menu closed at once. Tab stays in the sheet and the window's
shortcuts wait, as under a menu of Qt's.

**A menu or a list closes with what it was opened on** (fuzznet, 2026-12-28): a
view made anew while its menu was up left the menu standing, and a row pressed
then ran for the view that was gone. On a desktop too. And a menu on the caller's
stack whose parent goes meanwhile was freed twice, which ended the program:
`qtkit_exec_menu()` takes it from its parent as that says it is going, before it
frees what is in it. A menu made by `new` is then the caller's to delete.

**What was chosen is done outside the list** (2026-12-28). The program was told from
in the list's own click: a row that deleted its window ended the program, which one
of Qt's menus stands. And the sheet was put away after the action was done, so a
dialog opened by a row had the window behind it dimmed with the menu still on it
for as long as it was up.

**A message is as high as its words** (fuzzypickles' About, 2026-12-28). It scrolls
since the same day where the sheet has no room, and of three lines showed one
and a half with the screen empty over it: `QScrollArea` makes what is in it as
high as its least hint, which `QLabel` guesses for a narrower width. The bar is
asked for by the whole width, as one that shows makes the words need it. Tried
at 420 sizes under Qt 6.8 and 6.12, 290 of them wrong before and none after.

**A window's menu bar is Qt's own on Android** (2026-12-28), by the same call:
Qt hides it there and has Android show the menus, in a bar of its own or not at
all. Five programs turned that off by hand (`AA_DontUseNativeMenuBar`), each in
its own `main()`.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| A sheet in the window lists the menu, the combo box, the message | fuzzypickles | fuzznet's two are hooks for a host to do that with, and need one to |
| Clear of what the window's margins and its safe area both keep | new | beerssh saw the last row under the gesture bar, which took the tap (2026-12-18): a `QMainWindow`'s layout has no margins to see, and Qt keeps no `QFrame` within the safe area. The row went to 2359 where the bar began at 2337, on an emulator; `make test-phone`, `sheet-bars` |
| The way back named "Menu" where the menu has no title | beerssh | a context menu mostly has none, and TalkBack read the mark alone |
| A row chosen by a screen reader | fuzznet | its double tap only selects, so a list acting on a click could be read and not chosen from |
| One sheet at a time, but over the overlay it came from | fuzzypickles | a picker's own list closed the picker |
| Why a row is disabled, on lines of its own under it | diskcfgd, 2026-12-25 | the action's tooltip has it, which a finger never raises. Only one the program set, and only on a disabled row |
| Closed by a whole tap outside, not its press | fuzzypickles | Back's gesture begins as one |
| And by no finger that has moved | new | a swipe that Android ends as a finger lifted closed the sheet, and its Back then went a step further; `make test-phone` met it |
| Back closes it | new | fuzzypickles' window asks for the open one itself; `qtkit_back_key` does here |
| Rows 48 px for a finger by themselves | new | fuzzypickles' come of its touch style |
| A label's Copy by it | new | `Qt::ActionsContextMenu` always makes a window |
| With a sheet open, the window has no other child for a screen reader | snurra's `in_window`, 2026-12-17 | Qt finds what a finger explores by the first child that has the place, and the sheet is the last: a row touched read out the list behind it, and a double tap worked that. snurra's is for a window that is a plain `QWidget`; here a `QMainWindow` and a `QDialog` too |
| The row a double tap turned on, and it alone left selected | new, for snurra's report | the first selected was taken, so in a list of which many can be selected nothing came of the second row on |
| A combo box described by its label | bbq-predictor `src/ui/main_window.cpp` | Qt's bridge to TalkBack tells no relation, and a combo box's name is its value: "80 MHz", and never of what. By hand there, for each |
| On a desktop a message is a `QMessageBox` | new | fuzzypickles' is a sheet there too |

The suite counts the windows, chooses as TalkBack does, by the cell's
toggle action, and asks what is at a place as Qt's Android half does.
**Tried under TalkBack itself on 2026-12-17**, Android 16 on an emulator, by
touches TalkBack sees: a row over a main window with a list behind it is read
and chosen, and the window behind can be explored once it has closed. snurra
has tried a submenu, a combo box, a sheet over a dialog and Back on
Android 14. A question, with more than one answer, is the notice bar's.
bbq-predictor took it the same day: 8 rows of 8 chosen by a double tap. Two
things it saw: TalkBack's green frame stays round the combo box until
something in the sheet is explored; and a `QInputDialog` makes a combo box of
Qt's own, whose list a double tap only marks a row in, where
`QInputDialog::UseListViewForComboBoxItems` is the way round.
fuzznet's `press_again.h` (the same button twice within ten seconds) and
its `fzn_select_rows_through_cells`, for a tree under a screen reader,
stay there: no second tree has wanted either.

**The menus Qt opens by itself** (`qtkit_menus_in_window`, 2026-12-23): a
field's, a text's, `Qt::ActionsContextMenu`, and no tooltips. snurra
(`src/in_window.cpp`) and netcfgd (`gui/src/in_window.cpp`) had each written
it, and fuzzypickles calls snurra's. snurra's knew the line edit alone and
netcfgd's the texts too. New: a spin box's and an editable combo box's, whose
line leaves the menu to them; a selectable label's Copy, which netcfgd
swallowed; a widget that asked for its menu by a signal keeps it; and **what is
selected stays so**: a field lets go of it as the focus goes to the sheet, so
Copy copied nothing. The list takes the focus as a popup does now, in every
sheet of a menu.

**A sheet stands where the window's margins put it now** (2026-12-24): placed
at the window's resize alone, it was left in mid-screen as the keyboard went,
in fuzzypickles, whose window keeps its size and has the keyboard as its
layout's bottom margin. Placed at each layout request as well.

**A tap that comes as one of Qt's menus is being shown waits until it is**
(`qtkit_hold_taps_for_menus`, 2026-12-25). beerssh ended once with a null
pointer in `QMenu`, a tap on a submenu's entry on a busy machine. Read in Qt
6.12: `internalDelayedPopup()` shows the submenu and then uses `activeMenu`
without asking whether it is still there; on Android `QPlatformWindow::setVisible()`
has what is queued handled within the show, and a tap beside the menus closes
both, which clears it. The suite does that and Qt ends the program; on the
emulator `make test-phone`, `submenu`, and `submenu-as-qt` to see it end. The
mouse's events alone are held, by the show event, and given by a queued call,
which that flush does not run. What closes the menus in there otherwise, a
second Back say, is not held.

**A program's own `QMenu::exec`, `setMenu` and `QDialog` still make
windows**. Nothing here finds them: the guard below makes them safe.

**In a tree with a branch open** a double tap chose another row, where whole
rows are chosen: Qt hands the row's number within its parent to what takes it for
the place among all rows on show (`QAccessibleTableCell::selectCell()`, Qt 6.12).
fuzznet's mend is taken (2026-12-25), cells chosen one at a time and each made its
row, but only while a reader is there and for a tree of which one row is
chosen: the arrow keys go from cell to cell with it.

**One thing is left**: in a list of which many can be selected, a double tap
on the row already chosen takes it out of the selection and does nothing
else, as a list being cleared looks the same; the next chooses it again.

## A second window {#second-window}

Status: settled 2026-12-17
Decides: surface-guard

`include/qtkit/qtkit_surface_guard.h`, from beerssh's
`src/platform/android_surface_guard`, its one copy: one call in `main()`, and
no window of the program ends it under a screen reader. The abort is Qt's, in
`eglSurface()` at a window's first drawing while Android's thread waits in an
accessibility query; the guard makes the surface first, at a moment when none
is under way. What each wait is for is in the source.

Measured here on 2026-12-17 with a small program on an emulator (Android 16,
Qt 6.12.0, TalkBack), opening Qt's own menu and then its submenu: **without it
the program ended in 10 tries of 10, with it in 0 of 10**. beerssh had 25 of
25 and 0 of 25 in its own. A window took 0.2 to 0.5 s to come up with it on
that loaded machine, where beerssh measured 0.1.

**The keyboard asks as a reader does** (2026-12-27). Until then the guard slept
while no accessibility service ran. But whatever Android's keyboard asks, the
words round the caret or that it stop composing, takes the same lock until Qt's
thread has answered, and is under way just as a button beside the field opens a
dialog: diskcfgd's phone program ended so for somebody with no reader, as it
joined (2026-12-25, `runOnQtThread()` in Android's log), and laid its page inside
the window for it. So it works while a field has the focus and for five seconds
after, and does then only what the abort needs, nothing that is for a reader.
`make test-phone`, `keyboard-asks`, has the keyboard asking all along as twelve
dialogs open.

**Both are wanted, and for different things.** A dialog of Qt's is read and
worked by TalkBack as it should be, so the guard is all it needs. **A menu of
Qt's is not**: an entry chosen by a double tap does its work and the menu
stays open over the window. The sheet closes, so menus go through the sheet.

**The controls in the windows are kept within a reader's reach too**, from
beerssh the same day, which found with the abort gone that its program could
be opened and not read. After the first menu or dialog closes Qt counts no
surface and answers nothing about the window behind; its view for a reader
lies under each later window; and an entry shown in a second menu is called
invisible. And the guard as first taken (efe2bb3) could end a program itself:
waiting for the lock it ran every queued call, and one that opened a dialog
had its window come up in there, unguarded. Tried here under TalkBack on the
emulator: 23 menus and dialogs and no abort, and the window behind could be
read and worked after them.

A dialog put back as a window by `setParent(owner, flags)` after it closed,
and never shown again, lowers the same count as it is destroyed (netcfgd,
2026-12-17); the guard does not see that one, until the next window.

**And as the program comes back**: Qt destroys every surface when it is put
behind and makes them anew, by the same lock (`applicationStateChanged()` in
`qandroidplatformopenglwindow.cpp`). beerssh saw its program end there once on
a Fold, and its guard and this one went by the first surface alone, until
2026-12-17. 22 returns without it ended nothing on the emulator, so what is
held is that each goes by the guard: `make test-phone`, `reader-return`. Off
Android the call does nothing.

Not taken, as the guard does their work: snurra's dialogs laid inside the
window under a title and a close button, and its filter for the three
windows named above (`in_window`).

## Back {#back}

Status: settled 2026-12-17
Decides: back-key

`include/qtkit/qtkit_back_key.h`. bbq-predictor's `src/ui/back_key`,
beerssh's and snurra's (`app/back_key`) grown from it, and netcfgd's
`gui/src/phone/one_back`, all four read in full.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| A press that closed something taken whole | beerssh | its release found the window behind, and left the program |
| A dialog cancelled, not closed | bbq-predictor, snurra | beerssh and netcfgd close it |
| A swipe's finger that closed a menu has used its Back | bbq-predictor | netcfgd does not have it |
| 1500 ms for its Back to come, and for a finger said to have lifted only where it began at a side of the screen and went somewhere | beerssh, whose second was 400 ms from any finger | snurra drops that one, one swipe in seven. 400 was too short on a loaded emulator, and a tap that picks an entry is never to take the next Back |
| A menu that was open as the finger came down and is not now | new | beerssh and bbq-predictor wait to hear that its window is hidden, and the Back can come while it is being hidden |
| The keys kept by a dialog tapped beside | all but netcfgd | beerssh's test of who has them, which lets a dialog's own child have them |
| Two presses with no release between are one Back | netcfgd, which has a third of a second | beerssh and bbq-predictor know only a key repeat. 1.5 s here: the second came later than 333 ms on a loaded emulator and went back twice |
| A press Qt drops taken all the same | new | see below |
| The program's step back, asked by a function | new | snurra's filter knew its own library |
| A dialog that is not modal, in front, closed as well | dirigent `src/gui/layout.cpp`, 2026-12-28 | on a phone it lies over the window, and Back turned the page there with nobody seeing it. dirigent makes each modal. One with no parent is the program's own window, and Back leaves it. By the window it is of too: Android raises a window that is touched over its own dialogs, and the swipe for Back touches it, so the key closed one and the swipe left the program (`swipe/aside`, the same day) |
| A `QMessageBox` answered with its escape button, or not at all | new, for hydra's report, 2026-12-24 | rejected, as other dialogs are, it closed with no button clicked, which its program then took for some other answer |
| And drawn by Qt on Android | new | Qt has Android draw it, in a window of Android's that has the keys, and has that refuse Back where the box has buttons. `QT_USE_ANDROID_NATIVE_DIALOGS`, which Qt's loader sets, is turned off as `qtkit_back_key` is made; Qt reads it for message boxes alone, so Android's file chooser stays |
| The keyboard put away first | beerssh | Qt did, until Android gave the key to us |
| Android's thread not waited on | all four | Qt waits, and froze where a drop-down was opening: netcfgd, 5 of 24 cold starts |
| The Menu key too | beerssh | the one other key Qt waits for an answer to: a menu opened by its press was being given its surface as the release came, and Android ended the program. It goes on to the program as any key |

**Tried on an emulator on 2026-12-17**, Android 16 and Qt 6.12.0, and kept as
`make test-phone` (`test/phone/`): a menu, a sheet, a drop-down, a dialog, a
dialog tapped beside, a menu and a sheet over a dialog, the keyboard, two
steps back and out, each by the key and by the swipe, in a program that has
Android's Back callback on and in one that has it off. A swipe begun on the
keyboard itself gives the program nothing at all, and was not looked into; one
elsewhere is now and then seen as a finger and no Back, by Android's doing.
bbq-predictor on a hull phone: its own filter, which gives the focus back,
missed 3 swipes of 10 beside a dialog, and this one none of 12.

**A swipe beside a dialog left the program**, with the dialog up, or did
nothing. The finger gives the keys to the window behind, and giving them back
takes a round by Android's thread; a press that comes before that is dropped
by Qt, in `processKeyEvent()`, before any filter hears of it (a
`ShortcutOverride` too). So on Android every event is looked at ahead of Qt,
by `QWindowSystemEventHandler`, and a Back that would be dropped is taken
there. 67 of 80 swipes beside a dialog came that way; 79 of the 80 closed it, and the one that did nothing was not seen again.

**Back is taken from Android ahead of Qt, by Java of qtkit's own**,
`android/qtkit_back.java`. With Qt's way Back within 0.2 s of tapping Qt's
`QComboBox` stopped the program for good in 18 tries of 30, and with a class
like this in 0 of 30; a `qtkit_combo_box`, which opens a sheet, makes no
window and went on in 18 of 18 without one. bbq-predictor, beerssh, snurra and netcfgd
each had the same forty lines in their own package, and an object that has to
be told of them leaves the freeze to whoever forgets, so `qtkit_back_key` asks
for it as it is made.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| The window's callback wrapped | all four | an activity of one's own moves the home-screen icon's name |
| Android 13's Back callback registered too | new | the four turn it off in the manifest, where a swipe is then a key. A program that says nothing has it on, and its swipes went by Qt |
| Registered again as the window gets the focus | new | the latest is asked first: Qt registers its own each time the program comes back, and the keyboard its own as it is shown, which is to go before ours |
| And as the program is resumed | new, 2026-12-28 | an intent to the program in front resumes it with the focus where it was, and Qt's own callback was the latest from then on: a Back as a drop-down opened could stop it for good (`race-after`) |
| The key left alone where the callback has had it | new | the Back key comes by both |

**How Java gets into a program's package**: `qtkit.pri` adds it to `INSTALLS`,
as Qt's `apk` and `aab` run `make install` into `android-build`, and Gradle
compiles what is in `java/` there. The program's own `ANDROID_PACKAGE_SOURCE_DIR`
is not touched. Not in `src/`, where androiddeployqt takes away what the
program's own has not, and not a `.jar`, which would want a compiler at
qmake's time. A package made some other way has no class: `qtkit.back` warns
of it and Qt has Back as before.

## Fonts {#fonts}

Status: settled 2026-12-17
Decides: scaled-font

`include/qtkit/qtkit_font.h`. The same function was written in
fuzzypickles, snurra, bbq-predictor and beerssh (there twice): a font sized
in pixels, as Android's is, answers -1 in points, and scaling that is
refused with a warning nobody reads. hydra, diskcfgd, netcfgd and hull
still scale points alone in places. fuzzypickles' fixed font
at the text's size comes with it, as `systemFont` has a size of its own.

**TDE's own font** (`qtkit_follow_desktop_font`, called by
`qtkit_follow_desktop`): kdeglobals' `font=` is a size smaller than what Qt
gives a program there, measured at 8 points against 9 (claude-guidelines,
2026-11-24), so every window was an eighth larger than TDE's beside it. It had
waited for a tree to write it while fuzzypickles and diskcfgd each waited for
it here. In a TDE session alone, and not over a platform theme somebody named
nor a font the program or its command line chose. `fixed=` is the family
`qtkit_fixed_font()` gives.

**Emoji in colour** (`qtkit_colour_emoji`, from fuzzypickles'
`fzp_follow_emoji_font`, its one copy). Measured here with Noto Color Emoji
installed: Qt 6.8.2 takes a thumb from Noto Sans Symbols2 and a face from
DejaVu Sans, black outlines, and a flag as two boxes; 6.12 takes all three
from the colour face by itself. So from 6.9 the call does nothing, which is
also better: naming the face turns a cogwheel and a play mark to colour as
well, in either version, and Qt's own does not. That is why it is asked for
and not done for everybody.

## The size of the text {#text-size}

Status: settled 2026-12-20
Decides: text-size

`include/qtkit/qtkit_text_size.h`. Android's "Font size", which Qt does not
follow: the text of whoever cannot read the usual one grew in every other
program. Both copies were read in full, fuzzypickles' `gui/src/text_size` and
beerssh's `src/ui/interface_scale`.

| Part | Taken from | Why, and what the other did |
|---|---|---|
| Read again as the program comes to the front | both | Android tells a Qt program nothing of it |
| And heard from Android whenever it changes | new | the program was in front 0.7 s before Android had told it, on a busy phone, and stayed large (`make test-phone`, 2026-12-23); and the quick settings change it with the program in front all along |
| From the size each font began at | both | Android's are in whole pixels, and one carried on from the last drifts |
| The fonts of classes as well | fuzzypickles | Android's theme gives buttons and lists their own, and beerssh's set the application's alone |
| Every widget given a font of its own | beerssh | fuzzypickles' titles each had to say so, and what forgot stayed small |
| One with a style sheet polished again | beerssh | it keeps the font it was polished with |
| One given another size since, from that | new | beerssh went by the first it had seen |
| A widget that says its font is a fact left alone | beerssh | a sample of a terminal's font |
| Off, and back to what it was | beerssh | its setting |

A size the program sets itself stands until the phone's is changed (2026-12-28): it
was undone each time the program was gone back to, on a desktop too.

`make test-phone`, `text-size`, changes it in Android with the program behind.

**Installed at a large size** (bbq-predictor, 2026-12-21): Qt reads Android's
fonts at a program's first start on a phone, as large as they are then, and
keeps them in a file that does not say so. Scaled again, an install at 2.0 had
its text at four times the size. bbq-predictor wrote the scale down beside
Qt's file, telling a new file by its age. Here Qt's own font is held against
the size Android's theme has written, which knows no scale, so nothing is kept
and no clock is asked; and the font is said to be the program's, or Qt reads
it anew from another file, with another scale, as the phone turns dark. From
Android 14 large text grows by less than small, so a control whose text is not
the plain text's size may be a few per cent off after such an install. Where
that file is missing or half written Qt falls back on a font of its own, a
third larger than the phone's, and gets Android's size here.
`make test-phone`, `text-fresh`.

## One copy of a program {#single-instance}

Status: settled 2026-12-20
Decides: single-instance

`include/qtkit/qtkit_single_instance.h`. Written five times: netcfgd's
`gui/src/one_window`, diskcfgd's and hydra's `src/single_instance`, qtview's
`app/remote` and dirigent's `src/gui/main.cpp`, all read in full.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| An abstract socket | netcfgd | taken in one step and given back by the kernel. A socket's file has to be told from one left behind: qtview and dirigent look, then remove it and listen, and two started together can each remove the other's (hydra measured it) |
| For this user on this display | netcfgd | diskcfgd has one for a user, so a second desktop's launch raised the window on the first |
| Whose the other is, asked of the kernel | netcfgd, diskcfgd | an abstract name is anybody's to take |
| Words handed over, files or addresses | hydra, qtview | the others say "show" and nothing more |
| What came before there was a window kept for it | hydra, netcfgd | one that comes at a login, before the window is made |
| Looked for and not asked, at a login | netcfgd, dirigent | |
| Said to have the words once it has read them | new (2026-12-28) | they were in the kernel's queue and nobody's: a copy that hung was "brought forward" sixteen times, and one that was ending took the files with it. Now that one's name is claimed |
| No wait on a copy that hangs past a few seconds | new | connecting to one waits for good once its queue is full, in netcfgd's and diskcfgd's: every later launch hung |
| Claimed after all where the other ended meanwhile | new | netcfgd's and diskcfgd's went on without the name, and the next launch made two. Tried for 200 ms: another that is just taking the name does not listen yet, and one pair in 400 started together both went on |
| The window raised as large as it was | netcfgd, diskcfgd | dirigent's `showNormal()` makes a maximised one small |

**hydra keeps its own**: what it guards is a directory that two writers
ruin, and for that a lock in the directory is right. **qtview's remote
control** keeps its socket too: its commands are its own.

## Upgraded under it {#upgrade}

Status: settled 2026-12-28
Decides: go-on-as-upgraded

`include/qtkit/qtkit_upgrade.h`. Written twice on one day, both read in full:
diskcfgd's `src/self_replaced` with its `main()`, and dirigent's
`src/core/process.cpp` with `src/gui/main.cpp`. A program behind its icon in the
panel runs the old file until the next login; diskcfgd's window showed for four days
a fault that its upgrade had mended. netcfgd, hydra, beerssh and bbq-predictor
have such an icon too.

| Part | Taken from | Why, and what the other did |
|---|---|---|
| The kernel's word that the file is gone, at two looks a minute apart | both | dpkg may not have done with what it needs |
| The same file at both, by its number, size and time | new | another upgrade may come between |
| The new one asked for its version first | dirigent | diskcfgd ended, and was gone where the new one did not start |
| Asked without waiting for it | new | dirigent's window waits up to five seconds |
| Only with no window shown, the panel's own not counted | dirigent | diskcfgd goes on with its window up where there is no panel, and it opens again |
| The program asked too | dirigent, for its drafts | |
| Run as `main()` has returned | both | what is kept is written, and the name the next copy asks for is free |
| The words as the kernel has them | new | `QApplication` takes its own out of `main()`'s; both keep a copy from before |
| `qtkit_went_on()`, by the process's number in the environment | new | dirigent takes `--window` out of the words, which is its own; what the program starts has the variable too, and another number |

## Told to stop {#stop-signals}

Status: settled 2026-12-20
Decides: stop-signals

`include/qtkit/qtkit_stop_signals.h`. A logout, `kill` or Ctrl-C ended a
process with nothing saved and what it had started left running. Read in full:
hydra's `src/shutdown_signals`, diskcfgd's `src/posix_signals` and snurra's in
its `src/main.cpp`. All write a byte in the handler and work in the loop.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| The first takes the handlers away, so that another ends it | hydra, diskcfgd | snurra's stays, and a hung one took every Ctrl-C |
| All of them, whichever came | new | there only the one that came: Ctrl-C and then `kill` at a hung program did nothing |
| `errno` as it was | hydra | |
| SIGHUP too, unless told otherwise | hydra | diskcfgd reads its settings again by it |
| One ignored stays so | new | under `nohup` each would have ended with the terminal |
| Before `exec()` the signal ends it | new (2026-12-28) | `quit()` does nothing there, so a program waiting in a loop of its own, as snurra's `--scan` does, swallowed the first Ctrl-C |

## Full screen {#full-screen}

Status: settled 2026-12-28
Decides: full-screen

`qtkit_fill_screen(window, screen)`, from snurra's `full_screen_on` and qtview's
`toggle_fullscreen`: what is shown to a room, on the projector. Sent there a
window has to be given a place on that screen first, and that place is then what
Qt goes back to. snurra's window came back as large as the projector's screen and
on it; qtview's put its place back by hand, twice, and lost that it had been
maximized, which any `showNormal()` out of a full screen does.

- **Whoever ends it**, the program's `showNormal()` or the desktop's own key, the
  window is as it was: the change of its state is what is acted on, so there is no
  second call to forget.
- **What the window system says comes later**, a step at a time, so for 150 ms
  nothing it says is taken for the window having left, and the place and maximized
  are asked for again 150 and 450 ms after it did. twin's late word of a window
  that had been maximized was taken for that, one time in two, and it came back
  small.
- **`qtkit_keep_window()` keeps nothing meanwhile**: a film on the projector is
  not how the program opens next.
- With no window manager a full screen is as large as it was before, so it is given
  the screen's size.

Tried with two monitors made by `xrandr --setmonitor` in an Xvfb, under twin
(TDE's) and with no window manager: there, from one to the other, back to its
place, and maximized again. xfwm4 does not see such monitors. The suite has two
screens of Qt's offscreen platform. Not tried under Wayland, where a program does
not place its windows and Qt asks for the screen by the window's own.

## Staying awake {#awake}

Status: settled 2026-12-20
Decides: awake

`include/qtkit/qtkit_awake.h`: the screen for a film, or the computer for what
is under way. Read in full: qtview's `app/screen_awake`, snurra's in
`src/tile.cpp`, and beerssh's in `src/platform/platform_desktop.cpp`, which is
about sleep and not the screen.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| The X server told every half minute | snurra, qtview | TDE's locker goes by it, and serves nothing on the bus |
| `org.freedesktop.ScreenSaver` | qtview | |
| The portal where that refuses and there is no X server | snurra | qtview had nothing there |
| systemd's lock and the old power manager's | beerssh | |
| Nothing waited for, and an answer that comes too late given back | snurra, beerssh | qtview asks and waits, half a second where nobody answers |
| A server that starts again is asked again | new (2026-12-28) | what it held went with it, and its number was the next one's to give another program |
| Android's own flag on the window | new | none had it: snurra says so of its films |

## Finding {#finding}

Status: settled 2026-12-20
Decides: find-bar

`include/qtkit/qtkit_find_bar.h`, from hydra's `src/find_bar` and beerssh's
`src/ui/find_bar`.

| Part | Taken from | Why, and what the other did |
|---|---|---|
| The count as wide as its longest words | hydra | beerssh's moved the buttons with every letter |
| Shift+Return back, and capitals where they can count | hydra | |
| Anew or on, said apart | hydra | beerssh has a signal for each |
| The style's arrows | hydra | beerssh writes them, and a phone's font once had none |
| Names for a screen reader | beerssh | hydra's had the tooltip alone |
| No word before the field | beerssh | hydra's "Find:" takes a phone's room |
| Return kept from the window | new | a dialog's default button had it as well |
| A finger's height by the bar itself, where `qtkit_set_touch()` is on | beerssh | the style does it, and beerssh has its own: they stood 23 to 28 pixels. 40 wide and not 48, or four of them leave a phone no room for the words |
| Back closes it, by `qtkit_back_key` itself | hydra, 2026-12-24 | Back left the program past it. hydra and beerssh each have it in their own step |
| The keyboard asked for as it opens, on Android | hydra, 2026-12-24 | Android brings it up for a finger on a field, and Find comes from a menu |

## Waiting {#waiting}

Status: settled 2026-12-23
Decides: wait-bar

`include/qtkit/qtkit_wait_bar.h`, from hydra's `src/wait_bar` (the holder,
2026-12-23: "Make progress bar in this now, and later in everything that may
take time"). qtview has the same by hand three times (`duplicates_window`,
`search_window`, `maintenance_dialog`) and fuzzypickles once.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| Hidden, moving or counted by one call each | hydra | qtview sets a range, a value and shows, at each place |
| Timed against an estimate, and moving once past it | hydra | |
| Following a status that ends in an ellipsis | hydra | |
| Moving where the total is not known | new | a range of nothing to nothing is that by accident, and 0 of 0 was full in hydra's |
| Bytes, past what an `int` holds | new | a file of 3 GB would count backwards |
| The range given only where it is another | new | |
| A line high whatever the font | hydra | there as the font was when it was made, and it was cut or thin after the text's size changed |

## The activity {#activity}

Status: settled 2026-12-25
Decides: display-size, stopped-activity, missed-surface, bars-kept

`include/qtkit/qtkit_activity.h`, four calls and a filter for Android, the first two from two trees each:

| Part | Taken from | Why, and what the other did |
|---|---|---|
| "Display size" drawn at once, each screen's scale pinned | beerssh `src/platform/platform_android.cpp`, by way of fuzzypickles' `gui/src/display_scale` | Qt reads the density before the activity has the new one, and Android's thread writes it while Qt paints. Both have the same mend; fuzzypickles' watcher needs nothing else of the program |
| Not taken for a wait when Android froze the whole process | fuzzypickles, 2026-12-23 | the watch stood still too and looked before Qt's thread had its turn, at each return after some 70 s behind; a look that comes late asks anew (`make test-phone`, `frozen`) |
| No endless wait for a surface while stopped | beerssh, its hang watchdog and `BsshSurfaceFeed.java` | hydra's needs an activity class of its own; by callbacks any program's activity does |
| The watch only while the activity is stopped | hydra `HydraActivity.java` | beerssh's thread polls for as long as the program runs |
| Qt's thread asked, each 250 ms for the first 10 s behind and each second after, and helped where it has not answered by the next | new, 2026-12-27 | until then it beat each second and was helped after 4 s of silence, 5 in all: put away in a call, the other end heard nothing for so long (fuzzypickles). *A wrong guess costs nothing*, below |
| Nothing where the manifest does not ask to go on | new | Qt's loop stands still then by design |

**The keyboard's room, told again after a layout** (netcfgd, 2026-12-28; Qt
6.12.0, Android 16, with `adjustResize`). A move from one field to the next left
the window as high as without a keyboard, its lowest button under it. Two
readings of one value: the insets handed down to Qt's window have the keyboard's
room among the bars, as Android's own action-bar layout adds it, and
`QtWindow.java` takes the bars of them; but after each layout of the window it
takes them of the root insets, where the keyboard is apart. A field's place and
kind are given to Android by a layout, so each move to a field of another kind
ended that way, 9 of 20 in `to-and-fro` once the keyboard stayed up, and one in
3 to 6 before, by which reading came last. Android does not hand the insets down
again unchanged, and `requestApplyInsets()` stops at that layout too, so they are
given to the content from here, posted behind Qt's. Without `adjustResize`
nothing is done: Android moves the window then.

**A file dialog's filter, none on Android** (`qtkit_name_filter`; fuzzypickles
`gui/src/file_filter.h` and fuzznet `gui/staged_file.h` had the same two
lines): `*.fzs` became `application/vnd.fuzzysheet` where Android calls the
file `application/octet-stream`, and stock Android's picker offered none.
Samsung's ignores the type, so a Samsung phone does not show it.

**A wrong guess costs nothing**, which is why it need not wait to be sure
(`qandroidplatformwindow.cpp`, Qt 6.12). A spare surface given to a thread that
was only busy is passed over where the window has asked for none, and is let go
of with the real one as the thread hears of the stop. Looked for and not found:
a sign that it waits and is not busy. The view a surface is drawn on would be
one, as a waiting thread has just asked for it; but Qt queues that until the
program is in front again, so none comes.

`make test-phone` has both, and `paints` shows this one: a window and a dialog
painted once the program has heard that it is behind, which waits each time.
`display` fails with the mend left out: drawn at 420
dots where Android had 560. **`behind` passes without it too**, 60 times put
away and brought back on Android 16 in hull (2026-12-23), so it shows that the
mend does no harm and not that it mends. The endless wait was seen by hydra and
beerssh, on Qt 6.12 and an Android 16 emulator, about one time in twelve and
otherwise than here: the screen turned off, the display resized meanwhile, and
something repainting all along (their `tool/check-surface-wait.sh`).

**A window that comes up black, and stays so** (`qtkit_watch_window`;
fuzzypickles `gui/src/window_watch`, its one copy, 2026-12-25: a basic mend of
Qt's window, and any program here could meet it). Two things Android says of
the window are missed by Qt 6.12, once each, and it waits for the next time:

- **The size, while the program starts.** Qt takes none from when its platform
  is made until `exec()` has handled its first event. Turned in that time, 5
  starts of 12 were laid out for the way the phone was held before, and none of
  24 with the mend (Android 16 in hull); fuzzypickles saw windows of no size too. Told again once events are
  handled; asked in `main()` it is dropped as well.
- **The surface, made before Qt has noted that it asked.**
  `QAndroidPlatformWindow::createSurface()` asks Android's thread and sets
  `m_androidSurfaceCreated` after; `setSurface()` passes over a window without
  it, and `eglSurface()` waits for good. With Qt's jar changed to come back 40
  ms late from that call, 9 starts of 10 were black and the tenth stood still
  at its first dialog; with the mend none of 10, the surface told again 25
  times. fuzzypickles had it twice in 300 taps with nothing changed. New here:
  the later windows, menus and dialogs, whose surface is of another kind (a
  `TextureView`, where the first window's is a `SurfaceView`).

**Android's bars, gone for good after an app that hid them** (`qtkit_keep_bars`;
fuzzypickles `gui/src/phone_bars` and `PhoneBars.java`, its one copy,
2026-12-25). As a program comes back Qt looks whether the status bar is there,
and takes one that is away for its own window's full screen, which it asks for
again (`restoreFullScreenVisibility`). It is the film's or the game's before it
that is still away, so the program had no clock and no Back until started anew.
Every program can be come back to from one, so it is with the mends of the
whole program. Left there is that its store pictures hide the clock: such a
program leaves the mend out by its flag. `make test-phone`, `bars-kept`. A window
with `Qt::ExpandedClientAreaHint` is drawn under the bars again afterwards.

**Kept out of screenshots** (`qtkit_keep_from_pictures`; beerssh
`set_hide_from_screenshots`, fuzzypickles `fzp_screen_private`): one flag of the
activity's window, which every window of Qt's is in. hydra's private activity has
it from the start and by itself. `make test-phone`, `unseen`.

**A process that stays at its end** (the same call as the surface's; fuzzypickles 0a911316,
`end_in_time`, 2026-12-24). Swiped away among the recent programs, one end in
five left its process there, and every later start stood at its picture. Qt
ends the program in the activity's `onDestroy`, on Android's thread, which
waits for Qt's; that one, closing its windows, paints once more and waits for a
surface that only Android's thread would make. fuzzypickles ends the process
after five seconds; here the end goes on in order, whatever the program writes
as it ends written: a surface nobody sees comes from a thread that waits for
neither, one second after the activity's end and each second after. The watch
for a stopped activity could not do it, as it goes through Android's thread.
With a program that paints as it closes, 7 ends of 12 hung without it and
none of 24 with it (Android 16 in hull). With nothing painted none of 12 did
here, so fuzzypickles' own one in five has not been tried with it. An end that hangs
over something else is not mended: nothing here ends a process by force. Some
ends abort in Android's drawing threads once `main()` has returned, with the
mend and without: Qt's and Android's `exit()` beside each other, and nobody
sees it.

The Java is in Qt's own package, since what it calls is private to it, and
qtkit.pri brings it as it does Back's. hydra, snurra, netcfgd and
bbq-predictor list `density` among their configChanges and mend none of the
first; snurra and fuzzypickles go on behind and mend none of the second.

Staying in beerssh, each its one copy and with a policy in it: the end of the
process as its window is swiped away, and the keys of a hardware keyboard
after a monitor has gone.

## Values and old phones {#value-guard}

Status: settled 2026-12-23
Decides: value-guard

`include/qtkit/qtkit_value_guard.h`, from bbq-predictor's
`src/ui/accessibility`, its one copy, and with nothing for a program to do.
Before Android 11 (API 30) a program of Qt 6.12 ends at a touch while a screen
reader, or any other accessibility service, runs: Qt tells of a value with a
constructor those have not, and leaves the refusal standing. bbq-predictor met
it on a Note 9 with a button remapper. A scroll bar has a value, so it is
every program with a list; hydra, netcfgd, fuzzypickles, snurra and beerssh
had nothing against it.

| Part | Taken from | Why, and what bbq-predictor did |
|---|---|---|
| No value of a slider, scroll bar, dial or progress bar | bbq-predictor | Qt then asks for nothing |
| Nor of a spin box | new | it has one as well |
| The value among the words instead | new | there a slider is read out without it |
| On an Android before 11 alone | new | there on every phone, and a newer one was told of no value either |

`make test-phone PHONE_CASES=old-reader` with `ANDROID_SERIAL` naming a phone
of API 29, which hull has (`android:29/google_apis`).

## A picked file {#picked}

Status: settled 2026-12-25
Decides: picked-file

`include/qtkit/qtkit_picked.h`: what `QFileDialog` gives on Android is no path
but a content:// name, and `QFile::open()` fails for some. Qt takes the name
apart and writes it again, a bracket in it otherwise than Android did, and the
program is let at the one Android wrote. "x (1).txt" is what Android itself calls
the second file of a name, so a save the person made twice was empty.
fuzzypickles found it (2026-10-29) and has it in `fzp_open_picked`; fuzznet copied
it (`fzn_open_picked`). hydra, beerssh and snurra open what was picked by QFile.
Qt first and Android where Qt fails, as both have it: what works is left alone.

`qtkit_picked_name()` is what to show. Qt has the provider's name where its
address was left whole, and else the address's end, "blue%20%281%29.txt", which
fuzznet and fuzzypickles showed and sent until each undid the escapes. The
provider is asked here, by the address made again, as undoing escapes spoils a
name with a "%" in it; they are undone only where it does not answer.

What a program does with the file is its own: fuzznet's copy for a node that
cannot open the name itself, and its Open and Share.

## Handed over {#handed-over}

Status: settled 2026-12-28
Decides: handed-over

`include/qtkit/qtkit_opened.h` with `android/qtkit_opened.java`: what another app
gives this one, by VIEW, SEND or SEND_MULTIPLE. Four copies were read: hydra's
`HydraIntents.java`, snurra's `snurra_opened.java` with `app/opened.cpp`,
fuzzypickles' `ShareTarget` in `DaemonService.java`, and beerssh's
`platform_android.cpp`.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| None heard where the program is opened from the recent ones | hydra | Android gives the task's first intent again; the others opened it again |
| Several that come during the start wait in turn | hydra | four links were one tab, each in the place of the one before |
| None heard where the activity is made again after Android ended the program | new | the mark each took off the intent, or none, was on the copy in the process and gone with it |
| The path where there is one that can be read | snurra | it keeps what it knows of a tune by its path |
| That path from Android's own two providers alone, and with the right to read | new | snurra asked every provider, and one may name any file |
| The name from the provider | snurra, fuzzypickles | by `qtkit_picked_name()`; beerssh had none |
| No folder in the name | fuzzypickles | "../x" from a provider; its 200 bytes to a name are for whoever copies |
| Several files, text that is styled, an own provider refused with a user's number before it | fuzzypickles | the others took one stream, and what any app named |
| An own file refused by where it is | fuzzypickles, narrowed | it refuses every `file:`; snurra gave every one, and some file managers still send them |
| The intent not kept from other listeners | snurra | beerssh ended the round with it |

**An activity made again is known by its saved state**, which Android gives to it
and never to a new one. Nothing else tells: the intent is the same, and one text
shared twice is two. Qt's activity does not pass it on, and by the time the
program's library is loaded, inside `onCreate`, the first callback has been; so
it is taken from `onActivityPostCreated`, which is Android 10's. The intent
itself is left as it was. A remembered hash with its time was the other way, and
takes the second of two equal shares for the first.

**What remains**:

- On Android 9 a hand-over is heard again when Android has ended the program.
- One that came and was not heard yet as the program ended is lost.
- With `singleTop`, Qt's own manifest, a share from another app's task makes a
  second activity, and Qt then ends the program and starts it with nothing
  (`restartApplication()`). It is said in the log; the README names `singleTask`.
- An app without the right to the shared storage can name a file in it by
  `file:`, and a program that has the right opens it. So a file is a suggestion:
  one that is sent on is shown to the person first.
- The name and the type are asked of the other app on Qt's thread, which stands
  still if that app does. On Android's it would be "not responding".

Copying is the program's own, as is what it says of a file that cannot be read.
`make test` has the waiting and whose a path is; `make test-phone`, `opened`,
the rest (Android 16). Not tried: several at once, a `content:` address of another
app's, a start from the recent programs.

## Android's pages {#android-page}

Status: settled 2026-12-25
Decides: android-page

`include/qtkit/qtkit_android_page.h`, from beerssh, beersshd and snurra, some
sixty lines of Java each. Android asks once for a permission, and after a
refusal the way back is a page of its settings that nobody finds. Not every
maker's Android has every page: beerssh's two then opened a second one with
nothing to catch, and would have ended. The question about the battery closes
itself where its permission is not in the manifest, with no word of it. And each had
the page as a task of its own, from which Back went to the home screen. Here each goes on to the next nearest,
and the program's own page, which every Android has, is last. In C++, so that a
program has no Java to copy.

## How it ended before {#ended}

Status: settled 2026-12-25
Decides: ended-before

`include/qtkit/qtkit_ended.h`, from beerssh's `BsshExits` and snurra's
`snurra_exits`: Android 11 and later keep why a program ended, with the trace of
a hang, and of a crash from 12. What to write and where is the program's; both
wrote to a file of their own, and each named the reasons in its own words.

## Secrets {#secrets}

Status: settled 2026-12-25
Decides: secrets

`include/qtkit/qtkit_secret.h`, from hydra's `src/vault_window.cpp`, the one
copy. Copied for half a minute and marked for the programs that keep what was
copied; fuzznet copies a password and netcfgd what is given to log in, and
both leave them there. New: Android is told as well, which else shows what is
copied in a corner of the screen; it is taken away as the program is next in
front and has the keys, as Android shows the clipboard to nobody else; and its
print is kept to know it by, not the secret. Marked in the one call that copies
it: by Qt's clipboard it was there unmarked for a moment, and shown. The button that shows a password while it is typed
is hydra's too; new is that a phone's keyboard goes on being told not to learn it,
which Qt takes back with the dots.

## Starting at the login {#login-start}

Status: settled 2026-12-20
Decides: login-start

`include/qtkit/qtkit_login_start.h`: one file in `~/.config/autostart`, which
is the choice and the only copy of it. Read in full: diskcfgd's
`src/autostart`, dirigent's `src/gui/login_start` and fuzzypickles'
`gui/src/desktop_watch`.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| Off as the desktop's dialog writes it, `Hidden` and GNOME's own key | diskcfgd | dirigent knew the first, and fuzzypickles neither: it showed on what was off |
| The program by its name where that finds it | dirigent | a path goes stale with an update that moves it |
| A path's percent doubled | diskcfgd | `%f` in a path runs the wrong thing and nothing says so |
| A quote's backslash doubled as text | fuzzypickles | diskcfgd left it single, an escape the format does not have. dirigent escaped nothing |
| Whole or not at all | all | |
| Whether it has been answered | diskcfgd | for a program that offers it once |
| A no is written, `Hidden=true` | new (2026-12-28) | all three took the file away, and then nobody had answered: diskcfgd offered it again; and an entry of the system's by that name would have started it |

Tried through GLib's launcher (`gio launch`): a program in a folder whose name
has spaces, quotes, a dollar sign, backquotes and a backslash was started, and
its arguments came as they were given. A percent in the program's own path is
the one thing GLib cannot start, though the entry is right and freedesktop's
checker takes it: it looks for the program before it undoes the doubling.

## Files listed {#file-list}

Status: settled 2026-12-28
Decides: file-list

`include/qtkit/qtkit_file_list.h`: Qt's own file dialog, and its file system
model, open every file they list whose name does not say what it is, and read its
start for an icon and a type. snurra's folder held its database: closing a file
drops every POSIX lock the process holds on it, SQLite's too, and a second
snurra deleted the store's log under the first (2026-12-25). qtview's folder tree
spent minutes in a folder of photographs over it (2026-12-14). Their two icon
providers are one here, snurra's, which goes by the name; qtview's calls
everything a file, to be quicker still, and does not look a type up.

- **Every dialog of Qt's by `qtkit_start()`**, where snurra had functions of its
  own to call in place of `QFileDialog::getOpenFileName()`. The dialog lists its
  folder in its constructor, before anything of it is polished or shown; the
  model is made just before the widgets are, and each of those is told to a
  filter as a child, so it is caught there, before the folder is set.
- **A model of the program's own is not touched**: it has no parent to be known
  by. It takes `qtkit_icons_by_name()`.
- A dialog of the desktop's is another program's, or another toolkit's.

## Fields {#fields}

Status: settled 2026-12-17
Decides: fields

`include/qtkit/qtkit_field.h`, each from one copy.

- **A value chosen or typed** (netcfgd `gui/src/choice_edit.h`; the holder,
  2026-12-13: text fields where there should be drop-down lists). New: the
  names can be offered anew with what is typed staying, and completion is a
  list rather than in the line, where `eth` typed was read as `eth0`
  (measured: the suite shows Qt's own doing it). That list is a window, so in
  the window there is none as one types (netcfgd, 2026-12-24). On a phone its names are the
  sheet of *In the window* (netcfgd, 2026-12-23): with Qt's own list a program
  that took it lost what its own `qtkit_combo_box` had. The row ticked there is
  the one whose words stand in the field, and the blank is read out as "None". netcfgd's list of
  countries is about regulatory domains and stays there.
- **A line that grows with its text** (fuzznet `gui/line_box.h`). New:
  signals in place of functions; what goes past the most allowed is not put
  in, and where it comes by another way is cut from what was just added. Cut
  afterwards by itself, it was undone back in and cut again, and nothing before
  it could be undone (2026-12-28); the rows
  and the font can change. A hint that changes is painted (fuzznet's, sec
  2015): Qt 6.12's `QPlainTextEdit` paints only as one appears or goes.

- **A few fixed words as boxes to tick** (netcfgd `gui/src/word_checks`),
  their order and a word it has no box for kept. New: `edited`, a person's
  change.

- **What a phone's Enter does over a field** (fuzznet `gui/enter_key.h`): Qt
  answers Next wherever another widget is below it, so Enter under a line
  with a Send button went to the button and sent nothing.

- **The word still being written, taken as a button is pressed**
  (`qtkit_commit_by_buttons`, fuzzypickles `gui/src/main.cpp`; hydra and
  netcfgd do it by hand where each had met it): a phone's keyboard has the
  last word as a suggestion, outside the field's text, and "Hello from ana"
  was sent as "Hello from". One call for every button. **And under a finger a
  button takes the focus as it lifts**: taken as it landed, the keyboard went,
  the page moved down by 312 pixels under the finger and nothing was clicked
  (`make test-phone`, `finger/word`, with `adjustResize`; beerssh's password
  prompt had it, and its buttons take no focus at all). Before the click, so
  that a slot giving it back to the field is obeyed. Not by the button's focus
  policy: the page a button is on takes what the button does not, and the
  keyboard went all the same. The button stands in for the field, as its focus
  proxy, while Qt gives the focus by the press. A combo box, which opens as
  the finger lifts, the same; and a list, whose last rows come down as it grows
  into the keyboard's room, so that another row was under the finger. A screen reader's
  double tap is no press and is not covered: a program that sends by a button
  still calls `QInputMethod::commit()` there. **And the keyboard is asked to go
  again** 200 ms after the focus has left the text for what takes none, and for as
  long as it stays, two seconds at the most and no more once it has gone
  (fuzzypickles, 2026-12-24: it stood over the list of people of a new group,
  and the button below, tapped, only sent it away). Qt asks at once and once,
  and Android shows a keyboard 15 ms after it was asked for one, so that a show
  just before wins. On a slow phone it came 800 ms later, called hidden by
  Android while it was being shown; and by Qt, whose word for it is wrong after
  a hide that Android refuses, so Android's insets are what is asked. That way is what `make test-phone`, `finger/step`, makes;
  fuzzypickles' own steps were not run here. fuzzypickles had met the same
  leaving a conversation, and asked again after 150 ms. **Between two fields it
  stays** (netcfgd, 2026-12-28): `QWidget::focusOutEvent()` has it go and the
  next field has it come, and Android, asked for both at once, sometimes ended
  with none, or with one over a window that was as high as without. Not asked to
  go, it has nothing to get wrong (`make test-phone`, `to-and-fro`). It is asked
  to show itself for the next all the same, as only that tells Android the field's
  kind and its Enter key. The Done of a
  last field is Qt's own hiding, and where a program goes on from it to another
  field the keyboard is asked for again if it has not come 0.6 s later. Only within a second of
  a press or a key that Qt has seen: hydra's web page is Android's own and brings
  the keyboard up for itself, and Qt's asking puts that away too. Not taken: the button
  standing in for a list with the focus, as there is then no keyboard.
- **A line shows its beginning** once the program has filled it (2026-12-25).
  `QLineEdit::setText()` leaves the cursor at the end and scrolls there, and five
  programs undo it by hand, a field at a time: hydra (`put_value`), beerssh,
  fuzznet, dirigent and diskcfgd. For every line by `qtkit_start()`. The cursor
  goes back to the end when the program gives the line the focus, so that a
  name offered for changing is written on from its end. Not as the focus leaves
  a line that was typed in, which hydra's address does: a picker beside a line
  puts its letters where the cursor is, and would put them first.
- **The cursor stands after ten seconds** with no key or press (`qtkit_rest_caret`,
  2026-12-28), snurra's `motion.cpp`, by GTK's rule: a window left with a field
  open was drawn twice a second for good. By every one through `qtkit_start()`.
- **The keyboard for a field the program gave the focus** (`qtkit_bring_keyboard`;
  hydra's find bar, beerssh's password prompt, ours): Android brings it for a
  finger alone.
- **Hosts, users and codes** are typed as they are after
  `qtkit_plain_typing(field)`: netcfgd did it for every field and beerssh and
  fuzznet for some. By the field, as a message wants its capitals.

Their text goes by `text()` and `setText()`, `QLineEdit`'s names and not
ours, so that a form changes the type and nothing else.

## The flow layout {#flow-layout}

Status: settled 2026-11-20
Decides: flow-layout

`include/qtkit/qtkit_flow_layout.h`. A row of widgets that wraps to more rows
when it will not fit, so a narrow window reflows buttons instead of
cutting their labels. Both copies, hydra's and fuzzypickles', were read in
full with hydra's test; qtkit's is written fresh, not taken from either.

| Part | Taken from | Why, and what the other did |
|---|---|---|
| sizeHint is the unwrapped row | hydra | a dialog with room opens as one row; fuzzypickles' hint was the widest item, so a dialog sized to it opened a line per button |
| Spacing: the style's push-button gap, then the layout's own | hydra | Fusion answers -1 to `layoutSpacing` and 6 through `spacing()`, measured on Qt 6.8; fuzzypickles asked `pixelMetric`, which gives 6 there too, so neither was wrong on these styles |
| One walk for heightForWidth and setGeometry | both | the height reported and the places given cannot disagree |
| Same places as a QHBoxLayout at the natural width | hydra's test | moving a row onto it changes nothing on a wide window; checked against a real QHBoxLayout |
| Hidden widgets take no room | new | neither skipped `isEmpty()` items, so hiding a button left its gap; every Qt layout skips them |
| A lone over-wide item given the line, not below its minimum | new | both placed its full hint past the right edge, the "pen Folde" shape one level down |
| Right to left mirrored | new | QBoxLayout mirrors; neither copy did |
| An item asked for its height at the width it gets | new | netcfgd's check boxes, a flow within a flow, were cut to their first line: 15 of 20 out of sight at 412 px (2026-12-23) |

The first three new parts were each removed in turn and the suite failed on
every one.

## The icon theme {#icon-theme}

Status: settled 2026-12-12
Decides: icon-theme

`include/qtkit/qtkit_icons.h`, and called by `qtkit_follow_desktop`, so every
program making that call gets it. On TDE Qt names the theme `hicolor`,
which carries no action icons, and every `QIcon::fromTheme` comes back
null; with the theme kdeglobals names (`crystalsvg`) they draw
(claude-guidelines' inbox, 2026-11-24, measured on Qt 6.8.2). Two copies
were read in full: hydra's `src/theme.cpp` (`apply_icon_theme`) and hull's
`gui/src/icons.cpp`.

| Part | Taken from | Why, and what the other did |
|---|---|---|
| A theme is kept only if `document-open` then loads | both | present is not usable: Adwaita is installed nearly everywhere and draws no action icons; hydra probed `go-previous`, the skill names `document-open` |
| The XDG data directories added to the search path first | both | a Qt with no platform theme does not search them all |
| `/opt/trinity/share/icons` searched | hull | where TDE installs crystalsvg; hydra found it only through `XDG_DATA_DIRS` |
| One reader for kdeglobals, GTK's files and lxqt.conf | hydra | kdeglobals read under `[Icons]` alone, where a bare `Theme=` elsewhere is the colours'; hull read kdeglobals only; lxqt.conf's `icon_theme` is new |
| The running session's file first | qtkit's theme | the order the colours are read in; hydra read GTK's files before kdeglobals, so a stale GTK file beat the desktop running |
| A `-dark` variant on a dark scheme, where installed | hydra | hull had none |
| crystalsvg, breeze, oxygen after the named one | hull, hydra | crystalsvg is TDE's default; hydra's Adwaita and hicolor never pass the probe |
| No name left behind when nothing draws | both | a name that draws nothing is believed by the next thing to ask |
| The search paths given again after that | new | Qt drops them when the name is cleared, so a program's own icon beside hicolor was not found; seen on the NAS, which has no theme that draws, where this machine's crystalsvg had hidden it |

The suite builds its own themes, one with an action icon and one without;
with the probe reduced to "a name is set" it fails.

Measured on the holder's TDE: crystalsvg carries no `network-*` icon at
all, so a tray asking for `network-wireless` still draws its own fallback
there. The theme gives buttons and menus their icons, not a status icon.

## The desktop notifier {#desktop-notifier}

Status: settled 2026-12-13
Decides: desktop-notifier

`include/qtkit/qtkit_desktop_notifier.h`. A notification of the
program's own through `org.freedesktop.Notifications`, one per key,
replaced rather than stacked. Three copies were read in full: hydra's
`src/desktop_notifier`, fuzzypickles' `gui/src/desktop_notifier`
(modelled on hydra's; fuzzypickles' inbox, 2026-12-05), and raidcfgd's
`src/desktop_notifier`, written apart from both and wrapped round its
alerts.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| One notification per key, replaces_id from the last reply | hydra, fuzzypickles | raidcfgd sends 0 every time; its alerts are batches |
| Asynchronous calls only | all three | a wedged server costs an error reply, not a frozen window |
| Nothing asked with no bus address | all three | `sessionBus()` autolaunches a daemon nothing reaps |
| Caller's actions, app name and desktop entry at construction, `withdraw(key)` | fuzzypickles | hydra hard-coded all three and had only `withdraw_all` |
| `act()` and `asked`, for a suite with no server | fuzzypickles | |
| Category hint, `live()`, `withdraw_all()` | hydra | |
| The body escaped only for a server with `body-markup` | raidcfgd | hydra and fuzzypickles always escaped, so a plain-text server showed `&lt;` |
| Urgency as a byte | raidcfgd | an int goes as `i`, which some servers read as none |
| A bus of the caller's choosing; the suite's private dbus-daemon and fake server | raidcfgd | the other two could not test a call at all |
| `served()`: whether a server runs, can be started, or neither and why; `may()` goes by it | diskcfgd, 2026-12-25 | it closes its window only where an alert will be seen, and a bus with no server had answered `allowed`. diskcfgd asked once; here at each call, as a program begun at the login may be there first |
| A picture, a `QImage`, as `image-data` | diskcfgd, 2026-12-25 | its badge for how bad it is. No larger than 256 px: a server draws an icon, and a photograph is megabytes on the bus |
| A show for a key whose last call is unanswered waits for that answer | new | all three sent at once, replacing nothing, so two quick shows stacked |

Actions are sent whatever the server says: the specification lets a
client send them to a server without `actions`, which then shows none.
raidcfgd withholds them there; nothing measured says a server refuses.

The new part and the markup rule were each broken in turn and the suite
failed on both.

**The server is followed** (2026-12-28). An id is the server's that gave it, and
the next server counts from the start again: some end by themselves with nothing
to show, and then a show replaced, and `withdraw()` closed, what another program
had up under that number. And what a server can do was asked once, at the
program's start: begun at a login before the server, it had "nothing" for good,
and the server that came was given names unescaped which it read as markup. As
the name on the bus changes hands the ids are forgotten, each told as closed,
and the new one is asked.

### The Android notifier {#android-notifier}

Status: settled 2026-12-25
Decides: android-notifier

`include/qtkit/qtkit_android_notifier.h` with `android/qtkit_notifier.java`,
asked for by diskcfgd. Four copies were read: beerssh's `BsshNotify.java` and
`request_notification_permission()`, hydra's `PagePrompt.java` and
`HydraDownloads.java`, fuzzypickles' `DaemonService.java` with
`gui/src/notification_open`, and diskcfgd's `phone_notice.java` with
`src/phone/phone_alerts`.

**One call site for both systems**: `qtkit_notifier` holds what the desktop's
and Android's have in common, `of_platform()` makes the one that fits, and
`qtkit_desktop_notifier` is used as before.

| Part | Taken from | Why, and what the others did |
|---|---|---|
| The permission asked for when there is something to show, the reason first | diskcfgd, beerssh | asked at the first start it is refused by reflex |
| By itself once, kept in the program's preferences | hydra, diskcfgd | a refusal is an answer; a button of the program's may ask again |
| Asked on Android's own thread | beerssh | from another the request was dropped |
| The answer from Qt's private `requestPermission()` | new | diskcfgd took it from the program going behind and coming back, and after three seconds took it that no question was shown |
| What waits for the answer is held, the newest of each key | diskcfgd | hydra and beerssh lost the first one |
| A key as the tag, one number for all | hydra | an id made of a hash (diskcfgd) can be another's |
| Three kinds by urgency, each made when first used | beerssh, diskcfgd; hydra's sorter | made ahead, Android's settings list kinds nothing uses |
| A group of its own for each | hydra | Android puts two together by itself, and a tap on them took both away unopened |
| Those gone with nothing said looked for as the program comes forward | beerssh | the same, on an Android that groups them all the same |
| A tap read from the intent, and taken off it | fuzzypickles | else told again as the phone is turned |
| Heard once, also by a program that Android had ended | new, 2026-12-28 | Android gives a program it starts anew the intent it was first started by, extras and all, so each tap has a number and the last one heard is kept |
| Clear of what is over the program | new, 2026-12-28 | with Android's settings or a chooser on top a tap made a second activity, which Qt answers by ending the program and starting it, the tap lost |
| A question that Android takes away is no answer | new, 2026-12-28 | the program ended as it asked for the result, and was not to ask again |
| Buttons by a broadcast, taking the notification down | beerssh | |
| A kind the person has turned off is refused, and a manifest without the permission is said in the log | new | both looked like success |

**A tap names the activity and is not a launcher's start.** fuzzypickles found
a running program only brought forward by the launcher's intent, hearing of no
tap, and it and beerssh each have an activity of their own in the manifest for
that. Tried here on Android 10 and 16 the launcher's intent was heard as well,
so this is care and not a finding. **The tap is listened for from the moment the
program's library is loaded**, and that is one: where Android had ended the
program and kept its place, the tap comes before there is a notifier, and
listened for from the first notifier on it was lost.

Left out: the notification a service has to have, which is the service's own;
fuzzypickles' Reply field, one copy and on a service; and a button that works
with the program ended, which needs a receiver in the manifest.

## Next

Status: open
Decides: qtkit-next

From the survey of 2026-11-20, what is left and why:

- **The About window is not a piece.** hydra, fuzzypickles and situ each
  make one `QMessageBox::about` call with their own text; the one shared
  lesson, escaping the address in rich text, is a paragraph in
  `project-attribution`, not code. beerssh's licences page is its own.
- **No phone has run the pieces for one from here**, only an emulator of
  Android 16 (*Fingers*, *Back*, *In the window*, *A second window*). How a
  drag feels, and a maker's own Android, are for the tree that takes them;
  the trees were asked on 2026-12-17 to write back.

Moving a program onto qtkit is that program's own work, done when its
session next touches the code it replaces; qtkit does not edit them.
hydra's `flow_layout` and fuzzypickles' `fzp_flow_layout` are the
candidates now, with the theme copies.

- **Android's bars are not a piece.** fuzzypickles' `android_insets`,
  bbq-predictor's `apply_safe_area` and netcfgd's `ClearOfBars.java` each
  keep a window's contents clear of the status and gesture bars, from when
  Qt's safe area was the display's cutout alone. Qt 6.12 counts the bars in
  (`QtWindow.java`) and a main window's layout keeps clear of them; the
  keyboard makes the window lower where the manifest has `adjustResize`.
  Seen on Android 16 with Qt 6.12.0, and `make test-phone` holds it. What the
  three do beyond that, a title bar of Android's and a Fold that says two
  things, is for them to weigh as they touch it.

### Not yet taken {#candidates}

Status: open
Decides: qtkit-candidates

Reported by the trees since 2026-12-11. What holds each back:

- **The flow layout's third copy** is fuzznet's `flow_row`. fuzznet vendors
  qtkit since 2026-12, so it can go when its session next touches it.
- **Asking for a permission** (2026-12-28): ten copies of Qt's own switch over its
  three answers. What differs is all there is to them, the words and what goes on
  after; `qtkit_open_android_page()` is the button beside a no.
- **How long ago, in words** (2026-12-28): six, each worded for its own place.
- **HTTPS by Android's own stack** (2026-12-28; snurra, beerssh, bbq-predictor): no
  widget, and Qt has its own where OpenSSL is packed.
- **An act's answer near the act** (fuzznet `gui/answer_near.h`,
  2026-12-17): the line a view answers on moved under the row whose button
  was pressed, so it is in sight on a phone. One copy, and it rearranges a
  program's own layout; taken when a second program wants it.
- **A progress bar in a list's row** (hydra `progress_delegate`,
  2026-12-17): drawn with its words over it, since several styles cut them at
  a row's height, and busy where nothing is known yet. One copy, and no other
  program has such a list; taken when a second wants it.
- **A size in words is not a piece** (2026-12-20): fuzznet and fuzzypickles
  each write one, and `QLocale::formattedDataSize()` does it in the person's
  own language.
- **A QR code is fuzznet's, shown and read** (2026-12-25): `gui/qr_view` and
  `gui/camera_feed` there serve every program that pairs. dirigent's
  `phone/code_reader` is the one copy beside them.
- **A page over the window, inside it** (netcfgd `ncfg_exec`, snurra's cover,
  diskcfgd `phone_cover`): three copies, each written for the abort that the guard
  is for (*A second window*). A dialog is safe as it is with it, so none is taken.
- **A tray icon is not a piece** (2026-12-20): hydra, netcfgd, diskcfgd and
  dirigent each have one, read in full, and what they share is
  `QSystemTrayIcon`. The menu and the state drawn are each program's own.

## Who uses it

Status: open
Decides: qtkit-adoption

On 2026-12-28, in the evening, read from each tree's gitlink, all twelve as
`qtkit/` at the root: dirigent, beerssh, netcfgd and snurra at `2a4da9a`,
fuzzypickles at `ef24352`, diskcfgd and hydra at `b0d72fd`, fuzznet and hull at
`e6a7931`, bbq-predictor at `52cc439`, situ at `0b626f1`, qtview at `d0f42df`. beerssh has
its menus in the window only while a screen reader runs. No tree includes the old header names any more (*Every file is named*,
above). qtkit's remote is
`funklord/qtkit`.
