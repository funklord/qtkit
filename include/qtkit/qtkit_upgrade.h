// qtkit_upgrade.h -- a program that stays behind its icon goes on as the new
// one once it has been upgraded (project.md, *Upgraded under it*).

#ifndef QTKIT_UPGRADE_H
#define QTKIT_UPGRADE_H

#include <functional>

class QApplication;

// An upgrade puts another file in the program's place, and what runs is the
// old one until the next login: a program with an icon in the panel ran for four
// days with a fault that had been mended. Looked for each minute; once the file
// has stood there for two looks, answers `--version` with 0 as a program that can
// be started does, and nobody is at a window of this one, the application is told
// to quit, and as main() returns the new file is run in this process with the
// words this was started with. `may` is asked too: false while something is under
// way, a transfer or a draft.
//
// Called once, in main(), by a program that has an icon and lets its window be
// closed; one that ends with its window has no need of it. main() must return,
// not call _exit(). On Linux; nothing on Android, which stops what it upgrades.
void qtkit_go_on_as_upgraded(QApplication &application, std::function<bool()> may = {});
// Whether this program is one that went on so. It was behind its icon, so it is
// to show no window by itself, whatever its words say.
bool qtkit_went_on();

#endif
