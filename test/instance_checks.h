#ifndef INSTANCE_CHECKS_H
#define INSTANCE_CHECKS_H

class QApplication;

void test_instance();
void test_upgrade();

// A program put another in the place of, by itself; run by test_upgrade().
int upgraded(QApplication &application);

#endif
