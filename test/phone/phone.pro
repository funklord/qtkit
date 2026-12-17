# The phone program, built by test/phone/Makefile only.
TEMPLATE = app
CONFIG += c++17
QT += widgets
SOURCES = main.cpp
# Two of them, since a program may have Android's Back callback on, as Qt's
# own manifest has, or off, and Back comes another way in each. `key` has
# adjustResize too, the other way a keyboard makes room.
TARGET = qtkit_phone_$$PHONE
ANDROID_TARGET_SDK_VERSION = 36
equals(PHONE, key): ANDROID_PACKAGE_SOURCE_DIR = $$OUT_PWD/package
include(../../qtkit.pri)
