# qtkit -- see project.md.
#
# TARGETS
#   make            the static library, in $(BUILD_DIR)/lib
#   make test       build and run the tests (never built by plain make)
#   make test-sanitize  the tests under gcc's address and undefined sanitizers
#   make test-phone Back and fingers on Android: ANDROID_SERIAL= or PHONE_AVD=
#   make style      the style gate: its suite, whitespace and indentation, docs
#   make hooks      install the commit-msg hook
#   make clean      the build's own clean; veryclean removes the build trees

QMAKE ?= $(shell command -v qmake6 2>/dev/null || command -v qmake 2>/dev/null || echo qmake6)

BUILD_DIR      ?= build
TEST_BUILD_DIR ?= $(BUILD_DIR)-test

PHONE_BUILD_DIR ?= $(BUILD_DIR)-phone

LIB      = $(BUILD_DIR)/lib/libqtkit.a
TEST_BIN = $(TEST_BUILD_DIR)/qtkit-tests

# A consumer holding qtkit and a sibling with every one of qtkit's names
# less the prefix, written by test/sibling.py: it links only if no object or
# moc output of one is built over the other's.
CONSUMER_DIR = $(TEST_BUILD_DIR)/consumer

# A wall-clock ceiling on the test binary, inside the target rather than
# around it.
TEST_TIMEOUT ?= 120

SOURCES = $(wildcard src/*.cpp)
HEADERS = $(wildcard include/qtkit/*.h)

.DEFAULT_GOAL := all

all: $(LIB)

$(BUILD_DIR)/Makefile: qtkit.pro qtkit.pri
	mkdir -p $(BUILD_DIR)
	cd $(BUILD_DIR) && $(QMAKE) ../qtkit.pro CONFIG+=release

$(LIB): $(BUILD_DIR)/Makefile $(SOURCES) $(HEADERS) FORCE
	$(MAKE) -C $(BUILD_DIR)

$(TEST_BUILD_DIR)/Makefile: test/test.pro qtkit.pri
	mkdir -p $(TEST_BUILD_DIR)
	cd $(TEST_BUILD_DIR) && $(QMAKE) ../test/test.pro

# Two builds that need nothing of each other, side by side under -j.
tests-build: suite-build consumer-build

suite-build: $(TEST_BUILD_DIR)/Makefile FORCE
	$(MAKE) -C $(TEST_BUILD_DIR)

consumer-build: FORCE
	mkdir -p $(TEST_BUILD_DIR)
	python3 test/sibling.py . $(CONSUMER_DIR)
	cd $(CONSUMER_DIR) && { [ Makefile -nt consumer.pro ] || $(QMAKE) consumer.pro; }
	$(MAKE) -C $(CONSUMER_DIR)

# Offscreen, and with no session bus named, so nothing of the desktop this
# runs on answers and no dbus-daemon is autolaunched. A run over no binary
# is a failure, not a pass.
test: tests-build
	@[ -x $(TEST_BIN) ] || { echo "test: no test binary at $(TEST_BIN)" >&2; exit 1; }
	QT_QPA_PLATFORM=offscreen DBUS_SESSION_BUS_ADDRESS= timeout $(TEST_TIMEOUT) ./$(TEST_BIN)
	@[ -x $(CONSUMER_DIR)/consumer ] || { echo "test: no consumer at $(CONSUMER_DIR)" >&2; exit 1; }
	DBUS_SESSION_BUS_ADDRESS= timeout $(TEST_TIMEOUT) ./$(CONSUMER_DIR)/consumer

# The same checks with gcc's sanitizers in, in a build of their own, the first
# thing found ending the run. Leaks are not asked about: Qt and fontconfig
# keep theirs to the end.
SANITIZED_DIR = $(TEST_BUILD_DIR)/sanitized
test-sanitize:
	mkdir -p $(SANITIZED_DIR)
	cd $(SANITIZED_DIR) && $(QMAKE) $(CURDIR)/test/test.pro CONFIG+=sanitized
	$(MAKE) -C $(SANITIZED_DIR)
	QT_QPA_PLATFORM=offscreen DBUS_SESSION_BUS_ADDRESS= ASAN_OPTIONS=detect_leaks=0 \
		UBSAN_OPTIONS=halt_on_error=1:print_stacktrace=1 \
		timeout 600 ./$(SANITIZED_DIR)/qtkit-tests

# Wants an Android kit and an emulator or a phone; see test/phone/Makefile.
test-phone:
	$(MAKE) -f test/phone/Makefile PHONE_BUILD_DIR=$(PHONE_BUILD_DIR)

# The gate's own suite first, since a gate's pass means something only once
# the gate is known to work.
style:
	python3 tool/test_style_gate.py
	python3 tool/style_gate.py check
	python3 tool/style_gate.py docs

hooks:
	@dir=$$(git rev-parse --git-common-dir 2>/dev/null); \
	if [ -z "$$dir" ]; then echo "hooks: not a git repository" >&2; exit 1; fi; \
	set -e; \
	mkdir -p "$$dir/hooks"; \
	install -m 0755 tool/hooks/commit-msg "$$dir/hooks/commit-msg"; \
	echo "hooks: commit-msg installed into $$dir/hooks/"

clean:
	@if [ -f $(BUILD_DIR)/Makefile ]; then $(MAKE) -C $(BUILD_DIR) clean; fi
	@if [ -f $(TEST_BUILD_DIR)/Makefile ]; then $(MAKE) -C $(TEST_BUILD_DIR) clean; fi

# The build trees are this Makefile's own creations, named by variables that
# are checked non-empty and relative before anything is removed.
veryclean: clean
	@for dir in $(BUILD_DIR) $(TEST_BUILD_DIR) $(PHONE_BUILD_DIR); do \
		test -n "$$dir" || { echo "veryclean: refusing an empty path" >&2; exit 1; }; \
		case "$$dir" in \
			/*) echo "veryclean: refusing the absolute path $$dir" >&2; exit 1 ;; \
			*..*) echo "veryclean: refusing $$dir -- it escapes the tree" >&2; exit 1 ;; \
			.|./) echo "veryclean: refusing the working directory" >&2; exit 1 ;; \
		esac; \
		echo "rm -rf $$dir"; rm -rf "$$dir"; \
	done

.PHONY: all test tests-build suite-build consumer-build test-sanitize test-phone style hooks clean veryclean FORCE
FORCE:
