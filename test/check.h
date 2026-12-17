// check.h -- one check of the suite, counted.
#ifndef CHECK_H
#define CHECK_H

void check(bool ok, const char *what);
// What the checks so far came to.
int checks_made();
int checks_failed();

#endif
