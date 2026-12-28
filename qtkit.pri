# qtkit for a qmake consumer: include(path/to/qtkit/qtkit.pri) and qtkit's
# sources are compiled into the application.
#
# Compiled in rather than linked, as softkeys is: a consumer builds it with
# its own flags and its own Qt anyway, and its --gc-sections drops whatever
# of qtkit it does not call.
#
# The portal and the desktop notifier ask the bus only where the consumer
# links QtDBus: say QT += dbus BEFORE the include, or this sees no dbus and
# leaves them out.
#
# Include it AFTER the .pro's own `SOURCES = ...` and `HEADERS = ...`: an
# assignment below the include replaces what this added, and the link then
# fails on qtkit_follow_desktop (raidcfgd, 2026-11-24). `+=` is safe either
# side.
#
# Every file listed here is named qtkit_*: qmake names an object, and moc
# its output, by the file's base name in one directory, so a theme.cpp here
# and a sibling's theme.cpp built one over the other and the link failed
# (fuzzypickles with snurra.pri, 2026-11-23). `make test` builds a consumer
# holding a sibling with every unprefixed name, and checks this list.

QTKIT_ROOT = $$PWD

QT += widgets
CONFIG += c++17
INCLUDEPATH += $$QTKIT_ROOT/include
# Back is handed to Qt on Android by its platform interface, and a window's
# surface made ahead of it by its lock; both are private.
android: QT += core-private gui-private
# The Java half, beside the program's own and not in its package directory:
# Qt's `apk` and `aab` both run `make install` into android-build, and Gradle
# compiles what is in java/ there. Not in src/: androiddeployqt takes away
# from it what the program's own has not.
android {
	qtkit_java.files = $$QTKIT_ROOT/android/qtkit_back.java \
		$$QTKIT_ROOT/android/qtkit_notifier.java \
		$$QTKIT_ROOT/android/qtkit_opened.java
	qtkit_java.path = /java/se/vibes/qtkit
	qtkit_qt_java.files = $$QTKIT_ROOT/android/qtkit_activity.java
	qtkit_qt_java.path = /java/org/qtproject/qt/android
	INSTALLS += qtkit_java qtkit_qt_java
}
contains(QT, dbus) {
	DEFINES += QTKIT_HAVE_DBUS
	HEADERS += $$QTKIT_ROOT/src/qtkit_portal_listener.h
}

SOURCES += \
	$$QTKIT_ROOT/src/qtkit_activity.cpp \
	$$QTKIT_ROOT/src/qtkit_android_notifier.cpp \
	$$QTKIT_ROOT/src/qtkit_android_page.cpp \
	$$QTKIT_ROOT/src/qtkit_announce.cpp \
	$$QTKIT_ROOT/src/qtkit_awake.cpp \
	$$QTKIT_ROOT/src/qtkit_back_key.cpp \
	$$QTKIT_ROOT/src/qtkit_button.cpp \
	$$QTKIT_ROOT/src/qtkit_contrast.cpp \
	$$QTKIT_ROOT/src/qtkit_desktop_notifier.cpp \
	$$QTKIT_ROOT/src/qtkit_ended.cpp \
	$$QTKIT_ROOT/src/qtkit_field.cpp \
	$$QTKIT_ROOT/src/qtkit_file_list.cpp \
	$$QTKIT_ROOT/src/qtkit_find_bar.cpp \
	$$QTKIT_ROOT/src/qtkit_finger.cpp \
	$$QTKIT_ROOT/src/qtkit_fit.cpp \
	$$QTKIT_ROOT/src/qtkit_flow_layout.cpp \
	$$QTKIT_ROOT/src/qtkit_focus.cpp \
	$$QTKIT_ROOT/src/qtkit_font.cpp \
	$$QTKIT_ROOT/src/qtkit_full_screen.cpp \
	$$QTKIT_ROOT/src/qtkit_icons.cpp \
	$$QTKIT_ROOT/src/qtkit_list.cpp \
	$$QTKIT_ROOT/src/qtkit_login_start.cpp \
	$$QTKIT_ROOT/src/qtkit_navigation.cpp \
	$$QTKIT_ROOT/src/qtkit_notice.cpp \
	$$QTKIT_ROOT/src/qtkit_notifier.cpp \
	$$QTKIT_ROOT/src/qtkit_opened.cpp \
	$$QTKIT_ROOT/src/qtkit_picked.cpp \
	$$QTKIT_ROOT/src/qtkit_plain.cpp \
	$$QTKIT_ROOT/src/qtkit_refill.cpp \
	$$QTKIT_ROOT/src/qtkit_secret.cpp \
	$$QTKIT_ROOT/src/qtkit_sheet.cpp \
	$$QTKIT_ROOT/src/qtkit_single_instance.cpp \
	$$QTKIT_ROOT/src/qtkit_start.cpp \
	$$QTKIT_ROOT/src/qtkit_stop_signals.cpp \
	$$QTKIT_ROOT/src/qtkit_style.cpp \
	$$QTKIT_ROOT/src/qtkit_surface_guard.cpp \
	$$QTKIT_ROOT/src/qtkit_theme.cpp \
	$$QTKIT_ROOT/src/qtkit_text_size.cpp \
	$$QTKIT_ROOT/src/qtkit_upgrade.cpp \
	$$QTKIT_ROOT/src/qtkit_value_guard.cpp \
	$$QTKIT_ROOT/src/qtkit_wait_bar.cpp \
	$$QTKIT_ROOT/src/qtkit_wheel.cpp \
	$$QTKIT_ROOT/src/qtkit_wrapping_check.cpp \
	$$QTKIT_ROOT/src/qtkit_wrapping_label.cpp

HEADERS += \
	$$QTKIT_ROOT/src/qtkit_handed.h \
	$$QTKIT_ROOT/src/qtkit_once.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_activity.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_android_notifier.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_android_page.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_announce.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_awake.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_back_key.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_button.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_contrast.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_desktop_notifier.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_ended.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_field.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_file_list.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_find_bar.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_finger.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_fit.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_flow_layout.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_focus.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_font.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_full_screen.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_icons.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_list.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_login_start.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_navigation.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_notice.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_notifier.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_opened.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_picked.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_plain.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_refill.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_secret.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_sheet.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_single_instance.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_start.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_stop_signals.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_style.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_surface_guard.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_theme.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_text_size.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_upgrade.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_value_guard.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_wait_bar.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_wheel.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_wrapping_check.h \
	$$QTKIT_ROOT/include/qtkit/qtkit_wrapping_label.h
