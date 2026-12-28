# The phone program and its run, by `make test-phone` at the root. Never part
# of `make` or `make test`: it wants a Qt kit for Android, its SDK, and an
# emulator or a phone. Run from the root, as android.mk takes only a build
# directory below where it is run.
#
#   ANDROID_SERIAL=emulator-5554   a device that is up already
#   PHONE_AVD=name                 one to start, read-only, and stop after
#   PHONE_LOG=file                 keep Android's log there
#   PHONE_CASES="swipe/dialog ..." only these
#
# For another ABI than the emulator's, ANDROID_ABI=arm64-v8a.

APP_ID  = org.qtproject.example.qtkit_phone_callback
VERSION := $(shell cat VERSION)
ANDROID_ABI       ?= x86_64
PHONE_BUILD_DIR   ?= build-phone
ANDROID_BUILD_DIR  = $(PHONE_BUILD_DIR)/$(ANDROID_ABI)/callback
KEY_DIR            = $(PHONE_BUILD_DIR)/$(ANDROID_ABI)/key

.DEFAULT_GOAL := run
include tool/android.mk

PHONE_APKS = $(ANDROID_BUILD_DIR)/android-build/qtkit_phone_callback.apk \
             $(KEY_DIR)/android-build/qtkit_phone_key.apk

# Qt's own manifest, asking to go on behind, to show notifications and to be handed
# files and text, which it does not by itself; and for `key` with two lines said otherwise. All are looked for, since a template
# that has lost one would test the same thing twice.
ON_BEHIND = s|^\( *\)</activity>|<meta-data android:name="android.app.background_running" android:value="true"/>\n&|
HANDED = s|</activity>|<intent-filter><action android:name="android.intent.action.VIEW"/><category android:name="android.intent.category.DEFAULT"/><data android:scheme="file"/><data android:scheme="content"/><data android:mimeType="*/*"/></intent-filter>\n<intent-filter><action android:name="android.intent.action.SEND"/><action android:name="android.intent.action.SEND_MULTIPLE"/><category android:name="android.intent.category.DEFAULT"/><data android:mimeType="*/*"/></intent-filter>\n&|
NOTIFY = s|^ *<!-- %%INSERT_PERMISSIONS -->|<uses-permission android:name="android.permission.POST_NOTIFICATIONS"/>\n&|
$(ANDROID_BUILD_DIR)/package/AndroidManifest.xml: $(ANDROID_BUILD_DIR)/kit.source test/phone/Makefile
	mkdir -p $(@D)
	sed -e '$(ON_BEHIND)' -e '$(NOTIFY)' -e '$(HANDED)' $(QT_ANDROID_ROOT)/src/android/templates/AndroidManifest.xml > $@
	@grep -q background_running $@ && grep -q POST_NOTIFICATIONS $@ && grep -q SEND_MULTIPLE $@ || \
		{ echo "phone: Qt's manifest template is not as this expects" >&2; rm -f $@; exit 1; }
$(KEY_DIR)/package/AndroidManifest.xml: $(KEY_DIR)/kit.source test/phone/Makefile
	mkdir -p $(@D)
	sed -e '$(ON_BEHIND)' -e '$(NOTIFY)' -e '$(HANDED)' -e 's/enableOnBackInvokedCallback="true"/enableOnBackInvokedCallback="false"/' \
	    -e 's/android:launchMode="singleTop"/& android:windowSoftInputMode="adjustResize"/' \
	    $(QT_ANDROID_ROOT)/src/android/templates/AndroidManifest.xml > $@
	@grep -q background_running $@ && grep -q POST_NOTIFICATIONS $@ && grep -q SEND_MULTIPLE $@ && grep -q 'Callback="false"' $@ && grep -q adjustResize $@ || \
		{ echo "phone: Qt's manifest template is not as this expects" >&2; rm -f $@; exit 1; }

$(ANDROID_BUILD_DIR)/Makefile $(KEY_DIR)/Makefile: %/Makefile: test/phone/phone.pro qtkit.pri %/kit.source
	cd $* && $(QT_ANDROID_ROOT)/bin/qmake $(CURDIR)/test/phone/phone.pro PHONE=$(notdir $*)

$(ANDROID_BUILD_DIR)/Makefile $(KEY_DIR)/Makefile: %/Makefile: %/package/AndroidManifest.xml

# Qt's `apk` puts the library and qtkit's Java in and runs Gradle. make
# cannot know what changed below it, so it is always asked.
$(ANDROID_BUILD_DIR)/android-build/qtkit_phone_callback.apk: $(ANDROID_BUILD_DIR)/Makefile FORCE
	$(MAKE) -C $(ANDROID_BUILD_DIR) apk
$(KEY_DIR)/android-build/qtkit_phone_key.apk: $(KEY_DIR)/Makefile FORCE
	$(MAKE) -C $(KEY_DIR) apk

build: android-check $(PHONE_APKS)

run: build
	python3 test/phone/run.py $(if $(PHONE_AVD),--avd $(PHONE_AVD)) $(if $(PHONE_LOG),--log $(PHONE_LOG)) --adb $(ANDROID_ADB) $(PHONE_APKS) -- $(PHONE_CASES)

.PHONY: build run FORCE
FORCE:
