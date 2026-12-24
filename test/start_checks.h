#ifndef START_CHECKS_H
#define START_CHECKS_H

class QApplication;

// qtkit_start.h, in a program of its own, since what it turns on stays on: the
// suite runs itself for it.
void test_start_apart();
void test_start(QApplication &application);

#endif
