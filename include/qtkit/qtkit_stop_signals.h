// qtkit_stop_signals.h -- an ordinary end for a program told to stop from
// outside (project.md, *Told to stop*).
//
// A logout, a shutdown, `kill` and Ctrl-C end a process where it stands: no
// closeEvent(), which is what saves, and no destructor, which is what stops a
// program it had started.

#ifndef QTKIT_STOP_SIGNALS_H
#define QTKIT_STOP_SIGNALS_H

#include <functional>

// SIGTERM, SIGINT and, unless told otherwise, SIGHUP call `stop` once, with the
// signal, from the event loop, where anything may be done; with none they quit
// the application, which closes its windows first. Before exec(), in a dialog
// or a loop of the program's own, there is nothing to quit yet and they end it
// as ever; a `stop` that calls quit() has the same to think of. After the
// application exists. The first one puts all of them back as they were, so that another
// ends a program whose own ending hangs. One that is ignored, as under nohup,
// stays so. False where nothing could be arranged, and they end it as before.
bool qtkit_on_stop_signals(std::function<void(int)> stop = {}, bool hang_up = true);

#endif
