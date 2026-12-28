# The tests, built by `make test` only. With QtDBus, so the portal's bus
# gate is compiled and can be checked.
#
# At -Os, as the library ships (qtkit.pro) and as a consumer builds it: a
# suite at qmake's default -O2 has never seen the code that ships. beerssh
# measured why -- a rewrap fault passed 860 tests at -O2.

TEMPLATE = app
TARGET = qtkit-tests
CONFIG += console
CONFIG -= app_bundle
# testlib for its touches alone; without QTEST_MAIN no crash handler comes.
QT += dbus testlib

# A keyboard with a word on it is made up by Qt's private headers, where the
# machine has them; the suite says so where it does not. Qt names the module
# without them too, as Debian has them in a package of their own.
exists($$[QT_INSTALL_HEADERS]/QtGui/$$QT_VERSION/QtGui/private/qinputmethod_p.h) {
	QT += gui-private
	DEFINES += HAVE_QT_PRIVATE
}

include(../qtkit.pri)

QMAKE_CXXFLAGS += -Wall -Wextra
QMAKE_CXXFLAGS_RELEASE -= -O2
QMAKE_CXXFLAGS_RELEASE += -Os
# `make test-sanitize`.
sanitized {
	QMAKE_CXXFLAGS += -fsanitize=address,undefined -g
	QMAKE_LFLAGS += -fsanitize=address,undefined
}
SOURCES += \
	back_checks.cpp \
	check.cpp \
	field_checks.cpp \
	finger_checks.cpp \
	fit_checks.cpp \
	instance_checks.cpp \
	label_checks.cpp \
	list_checks.cpp \
	main.cpp \
	notifier_checks.cpp \
	opened_checks.cpp \
	page_checks.cpp \
	plain_checks.cpp \
	sheet_checks.cpp \
	start_checks.cpp \
	style_checks.cpp \
	text_checks.cpp \
	wheel_checks.cpp
