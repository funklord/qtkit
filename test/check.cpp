#include "check.h"

#include <cstdio>

namespace {

int failures = 0;
int checks = 0;

}

void check(bool ok, const char *what)
{
	++checks;
	if (!ok) {
		++failures;
		std::fprintf(stderr, "FAIL: %s\n", what);
	}
}

int checks_made() { return checks; }
int checks_failed() { return failures; }
