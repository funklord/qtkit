#!/usr/bin/env python3
"""Work the phone program on an emulator or a phone, and say what it did.

    run.py [--avd NAME | --serial SERIAL] callback.apk key.apk [-- CASE...]

Each case starts the program anew, puts something up, does one thing as a
finger or Back would, and reads the program's own account of it in Android's
log. A case that could not be set up is a failure, never a pass: an
"isn't responding" box of Android's own over the program once had a whole
run touch nothing and report nothing wrong (2026-12-17).

Ends by itself: every command and every wait has a limit, and an emulator
this started is stopped however it ends. One given by --serial is left up.
"""
import argparse
import os
import re
import signal
import socket
import subprocess
import sys
import tempfile
import time

ACTIVITY = "org.qtproject.qt.android.bindings.QtActivity"
NOTHING_OPEN = {"sheet": 0, "popup": 0, "modal": 0, "keyboard": 0}


class Device:
	def __init__(self, adb, serial, log_path):
		self.adb_command = [adb, "-s", serial]
		self.log_path = log_path
		self.log = open(log_path, "wb")
		self.reader = None
		self.mark = 0
		self.package = ""
		self.start_mark = 0

	def adb(self, *arguments, limit=90):
		return subprocess.run(self.adb_command + list(arguments), capture_output=True, text=True,
		                      errors="replace", timeout=limit).stdout

	def shell(self, command, limit=90):
		return self.adb("shell", command, limit=limit)

	def prepare(self, packages):
		for path in packages:
			# Android says it has started before it can do this, and has died
			# of being asked at once: the service comes back by itself.
			for attempt in range(8):
				done = subprocess.run(self.adb_command + ["install", "-r", path], capture_output=True,
				                      text=True, timeout=300)
				if "Success" in done.stdout:
					break
				time.sleep(15)
			else:
				sys.exit(f"phone: {path} would not install: {done.stdout}{done.stderr}")
		self.shell("settings put global hide_error_dialogs 1;"
		           "settings put secure immersive_mode_confirmations confirmed;"
		           "settings put secure show_ime_with_hard_keyboard 1;"
		           "settings put secure stylus_handwriting_enabled 0;"
		           "cmd overlay enable com.android.internal.systemui.navbar.gestural")
		size = re.findall(r"(\d+)x(\d+)", self.shell("wm size"))[-1]
		self.width, self.height = int(size[0]), int(size[1])
		self.adb("logcat", "-c")
		self.reader = subprocess.Popen(self.adb_command + ["logcat", "-v", "brief"], stdout=self.log,
		                               stderr=subprocess.DEVNULL)

	def close(self):
		if self.reader:
			self.reader.kill()
			self.reader.wait()
		self.log.close()

	# What the program has said since the last forget().
	def said(self, everything=False):
		with open(self.log_path, "rb") as log:
			log.seek(self.mark)
			text = log.read().decode(errors="replace")
		lines = [re.split(r"PROBE |\): (?!PROBE )", line, maxsplit=1)[1] for line in text.splitlines()
		         if "PROBE " in line or re.search(r"/qtkit\.(back|surface)", line)]
		return [line for line in lines if everything or not line.startswith(("beat ", "at "))]

	# Android's account of a program that ended, this case's.
	def of_android(self):
		with open(self.log_path, "rb") as log:
			log.seek(self.start_mark)
			text = log.read().decode(errors="replace")
		return [line.strip()[:300] for line in text.splitlines()
		        if re.search(r"Fatal signal|FATAL|Abort message|AndroidRuntime.*(Exception|Error|at )|"
		                     r"(ANR in|has died|Killing|Force finishing).*qtkit|#\d\d pc .*(qtkit|Qt6)", line)][:25]

	def forget(self):
		self.mark = os.path.getsize(self.log_path)

	# How things stand now, or nothing where the program says no more.
	def state(self, limit=30):
		start = os.path.getsize(self.log_path)
		end = time.time() + limit
		while time.time() < end:
			with open(self.log_path, "rb") as log:
				log.seek(start)
				beats = re.findall(rb"PROBE beat (.*)", log.read())
			# The first may have been under way as this was asked.
			if len(beats) > 1:
				words = beats[-1].decode().split()[1:]
				return dict(zip(words[::2], map(int, words[1::2])))
			time.sleep(0.2)
		return None

	def wait_for(self, limit=20, **wanted):
		end = time.time() + limit
		state = None
		while time.time() < end:
			state = self.state()
			if state and all(state[key] == value for key, value in wanted.items()):
				return state
		raise NotSetUp(f"never {wanted}, but {state}")

	# Getting ready is not what is tried: a tap lost on a busy machine is
	# made again.
	def tap_until(self, name, **wanted):
		for attempt in range(3):
			self.tap(name)
			try:
				return self.wait_for(limit=8, **wanted)
			except NotSetUp as problem:
				lost = problem
		raise lost

	def start(self, package, words="", how=""):
		for attempt in range(3):
			try:
				return self.start_once(package, words, how)
			except NotSetUp as problem:
				lost = problem
		raise lost

	def start_once(self, package, words="", how="", covered=False):
		self.package = package
		# And Android's file dialog and settings, which stand on in the program's own
		# task and are all that a later start brings up.
		self.shell(f"am force-stop {package}; for each in com.google.android.documentsui com.android.documentsui"
		           " com.android.settings; do"
		           " am force-stop $each; done")
		time.sleep(0.5)
		self.start_mark = os.path.getsize(self.log_path)
		self.shell(f"am start -W {how} -n {package}/{ACTIVITY}" + (f" -e applicationArguments '{words}'" if words else ""))
		if not self.state(60):
			raise NotSetUp("it did not start")
		end = time.time() + 30
		# By a dialog of Android's that it opens at once.
		while not covered and not self.in_front():
			self.wait_button()
			if time.time() > end:
				raise NotSetUp("something else has the focus: " +
				               self.shell("dumpsys window | grep mCurrentFocus").strip())
			time.sleep(1)
		time.sleep(0.5)
		self.forget()

	# A box of Android's own over the program, that some other is not
	# responding, as from a busy start: told to wait, which closes it.
	def wait_button(self):
		if "Not Responding" not in self.shell("dumpsys window | grep mCurrentFocus"):
			return
		there = re.search(r'text="Wait"[^>]*bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"',
		                  self.on_show())
		if there:
			left, top, right, bottom = map(int, there.groups())
			self.shell(f"input tap {(left + right) // 2} {(top + bottom) // 2}")

	# What is on the screen, Android's own included. By a file: asked to write
	# to /dev/tty it says it did, and over adb nothing comes. One left from
	# before, its caller gone, keeps every later one from starting.
	def on_show(self):
		# By itself: in one line with the dump it would end its own shell.
		self.shell("pkill -f '[u]iautomator'")
		return self.shell("rm -f /sdcard/qtkit.xml; timeout 40 uiautomator dump /sdcard/qtkit.xml >/dev/null; cat /sdcard/qtkit.xml")

	def in_front(self):
		return self.package + "/" in self.shell("dumpsys window | grep mCurrentFocus")

	def left(self):
		return self.package not in self.shell("dumpsys activity activities | grep -m1 topResumedActivity")

	def place(self, name):
		# Told a moment after the program has started.
		end = time.time() + 10
		while True:
			with open(self.log_path, "rb") as log:
				log.seek(self.start_mark)
				found = re.findall(rf"PROBE at {name} (.*)", log.read().decode(errors="replace"))
			if found:
				break
			if time.time() > end:
				raise NotSetUp(f"{name} is nowhere")
			time.sleep(0.5)
		x, y, width, height = map(int, found[-1].split()[:4])
		return x, y, width, height

	def is_shown(self, name):
		with open(self.log_path, "rb") as log:
			log.seek(self.start_mark)
			found = re.findall(rf"PROBE at {name} .* shown (\d)", log.read().decode(errors="replace"))
		return bool(found) and found[-1] == "1"

	def said_since_start(self):
		with open(self.log_path, "rb") as log:
			log.seek(self.start_mark)
			return re.findall(r"PROBE ([^\r\n]*)", log.read().decode(errors="replace"))

	def middle(self, name, down=0.5):
		x, y, width, height = self.place(name)
		return x + width // 2, int(y + height * down)

	def tap(self, name, ms=90, down=0.5):
		x, y = self.middle(name, down)
		self.drag(x, y, x, y, ms)

	def drag(self, x, y, to_x, to_y, ms):
		self.shell(f"input swipe {x} {y} {to_x} {to_y} {ms}")

	def back_key(self):
		self.shell("input keyevent 4")

	def back_swipe(self, down=0.4, from_x=2):
		y = int(self.height * down)
		self.drag(from_x, y, from_x + self.width // 2, y, 250)


class NotSetUp(Exception):
	pass


# A swipe Android made no Back of, whose finger closed what was open all the
# same. That is all a person asked for, and another swipe would be a Back over
# nothing; the case is begun again, to have one with its Back.
class NoBack(Exception):
	pass


def expect(wanted, what):
	if not wanted:
		raise AssertionError(what)


# --- Back ---------------------------------------------------------------

def opened(device, name, **wanted):
	device.tap_until("deeper", depth=1)
	device.tap_until(name, **wanted)


def over_dialog(device, name, **wanted):
	opened(device, "dialog", modal=1)
	time.sleep(1)  # the dialog says where its buttons are
	device.tap_until(name, **wanted)


HANDED = "Back, handed over by Android"


# A swipe Android makes no Back of is made again: on a busy machine it now and
# then gives the program the finger and nothing else. True where the finger had
# closed something by then.
def go_back(device, back):
	for attempt in range(3):
		device.forget()
		back()
		time.sleep(1.5)
		if back != device.back_swipe or device.left() or any("Back" in line or line.startswith(("key ", "keyboard"))
		                                                     for line in device.said()):
			return False
		if any(line.startswith("window ") and line.endswith(" hidden") for line in device.said()):
			return True
	raise AssertionError("no Back came of three swipes")


def after_back(device, back, **wanted):
	finger_alone = go_back(device, back)
	state = device.state(8)
	expect(state, "the program says nothing more")
	said = device.said()
	expect(sum(line.startswith("key press") for line in said) <= said.count(HANDED),
	       "Back came by Qt, which Android's thread then waits for")
	expect(not device.left(), "the program was left")
	for key, value in wanted.items():
		expect(state[key] == value, f"{key} is {state[key]}, not {value}")
	if finger_alone:
		raise NoBack


def one_thing(name, **wanted):
	def case(device, back):
		opened(device, name, **wanted)
		device.forget()
		after_back(device, back, depth=1, **NOTHING_OPEN)
	return case


def beside(device, back):
	opened(device, "dialog", modal=1)
	device.drag(device.width // 2, int(device.height * 0.92), device.width // 2, int(device.height * 0.92), 90)
	device.wait_for(modal=1)
	device.forget()
	after_back(device, back, depth=1, **NOTHING_OPEN)


def two_things(name, **wanted):
	def case(device, back):
		over_dialog(device, name, **wanted)
		device.forget()
		after_back(device, back, depth=1, modal=1, sheet=0, popup=0)
		after_back(device, back, depth=1, **NOTHING_OPEN)
	return case


def to_the_field(device):
	# Two fifths of the page at a time, until the field is in sight.
	for _ in range(8):
		device.drag(device.width // 2, int(device.height * 0.85), device.width // 2,
		            int(device.height * 0.45), 800)
		time.sleep(1)
		device.state()
		_, y, _, height = device.place("field")
		_, top, _, room = device.place("area")
		if y + height <= top + room:
			break
	else:
		raise NotSetUp("the field never came into sight")
	device.tap_until("field", keyboard=1)


def keyboard(device, back):
	device.tap_until("deeper", depth=1)
	to_the_field(device)
	device.forget()
	after_back(device, back, depth=1, **NOTHING_OPEN)
	after_back(device, back, depth=0)


def steps(device, back):
	for depth in (1, 2):
		device.tap_until("deeper", depth=depth)
	device.forget()
	after_back(device, back, depth=1)
	after_back(device, back, depth=0)
	go_back(device, back)
	time.sleep(1)
	expect(device.left(), "with nothing to go back from the program stayed")
	# Back in it, Qt has asked Android for Back once more.
	device.shell(f"am start -W -n {device.package}/{ACTIVITY}")
	expect(device.state(20), "it did not come back")
	time.sleep(1)
	device.tap_until("deeper", depth=1)
	after_back(device, back, depth=0)


# Back 0 to 0.2 s after the tap that opens a window of Qt's.
def race(device, _):
	for attempt in range(8):
		x, y = device.middle("plaincombo")
		device.shell(f"input swipe {x} {y} {x} {y} 90; sleep {attempt % 4 * 0.05 + 0.02}; input keyevent 4")
		time.sleep(1.5)
		state = device.state(12)
		if not state and device.left():
			# The Back came before the list, and had only the program to leave.
			device.shell(f"am start -W -n {device.package}/{ACTIVITY}")
			state = device.state(15)
		expect(state, f"stopped for good at try {attempt + 1}")
		if state["popup"]:
			device.back_key()
			device.wait_for(popup=0)


# The same after something came to the program in front as an intent, which
# has Qt ask Android for Back anew and the window keep the focus throughout.
def race_after(device, _):
	for _ in range(2):
		device.shell(f"am start -n {device.package}/{ACTIVITY} -a android.intent.action.VIEW")
		time.sleep(2)
	expect(device.state(15), "it stopped as it was given an intent")
	device.forget()
	opened(device, "sheet", sheet=1)
	after_back(device, device.back_swipe, depth=1, **NOTHING_OPEN)
	race(device, _)


# --- Fingers ------------------------------------------------------------

def said_once(device, line):
	expect(device.said().count(line) == 1, f"not one \"{line}\" but {device.said()}")


def tap_button(device, _):
	device.tap("p1")
	time.sleep(1)
	said_once(device, "clicked p1")


def drag_page(device, _):
	x, y = device.middle("p3")
	device.drag(x, y, x, y - device.height // 3, 2000)
	time.sleep(1.5)
	expect(device.state()["page"] > 0, "the page did not move")
	expect(not [line for line in device.said() if line.startswith("clicked")], "the button dragged by was clicked")
	expect(device.said().count("pressed p3") == device.said().count("released p3"),
	       "the button was never said to be let go of")


def drag_list(device, _):
	x, y = device.middle("list", 0.85)
	device.drag(x, y, x, y - device.height // 6, 2000)
	time.sleep(1.5)
	state = device.state()
	expect(state["rows"] > 0 and state["page"] == 0, f"the list at {state['rows']}, the page at {state['page']}")
	expect(not [line for line in device.said() if line.startswith("row clicked")], "a row was clicked")


def tap_row(device, _):
	device.tap("list", down=0.3)
	time.sleep(1)
	expect([line for line in device.said() if line.startswith("row clicked")], "no row was clicked")
	expect("menu asked" not in device.said(), "a tap asked for the menu")


def hold_row(device, _):
	device.tap("list", 900, down=0.3)
	time.sleep(1)
	said_once(device, "menu asked")
	expect(device.state()["sheet"] == 1, "the menu did not stay open")


def quick_combo(name, **wanted):
	def case(device, _):
		device.tap(name, 40)
		time.sleep(1.5)
		state = device.state()
		for key, value in wanted.items():
			expect(state[key] == value, f"{key} is {state[key]}, not {value}")
	return case


def drag_combo(device, _):
	x, y = device.middle("plaincombo")
	device.drag(x, y, x, y - device.height // 5, 1500)
	time.sleep(1.5)
	state = device.state()
	expect(state["page"] > 0 and not state["popup"], f"the page at {state['page']}, the list {state['popup']}")


def edge(device, _):
	device.tap_until("deeper", depth=1)
	device.forget()
	_, y = device.middle("p2")
	# From just inside, so that the button has the press before it is taken.
	device.back_swipe(y / device.height, from_x=36)
	time.sleep(1.5)
	expect(not [line for line in device.said() if line.startswith("clicked")], "the swipe clicked a button")
	expect(device.state()["depth"] == 0, "the swipe did not go back")


# With adjustResize only: else Android moves the whole window up, which
# neither the program nor its log is told of.
def caret(device, _):
	if not device.package.endswith("_key"):
		return
	to_the_field(device)
	time.sleep(2)
	keys = re.search(r"type=ime frame=\[\d+,(\d+)\]", device.shell("dumpsys window"))
	if not keys:
		raise NotSetUp("Android knows of no keyboard")
	_, y, _, height = device.place("field")
	expect(y + height <= int(keys.group(1)), f"the field, to {y + height}, is under the keyboard at {keys.group(1)}")


# Android's own "Display size", chosen larger and smaller under a program that
# runs: drawn in it at once, and as wide as the screen.
def display(device, words):
	usual = int(re.findall(r"(\d+)", device.shell("wm density"))[-1])
	device.start(device.package, words)
	try:
		for density in (560, 340, 560, 480, usual):
			device.shell(f"wm density {density}")
			time.sleep(3)
			state = device.state(15)
			expect(state, f"it ended at a density of {density}")
			expect(abs(state["ratio"] - density) < 8, f"drawn at {state['ratio']} where the display is {density}")
			expect(abs(state["wide"] - device.width) < 12, f"{state['wide']} wide on a screen of {device.width}")
	finally:
		device.shell("wm density reset")


# Put away by Home, by the screen going off and as its display changes, while
# it has something to paint: it goes on behind.
def behind(device, words):
	device.start(device.package, words)
	try:
		for cycle in range(12):
			gap = (0, 0.1, 0.3, 0.8, 2)[cycle % 5]
			away = "input keyevent " + ("3" if cycle % 2 else "223")
			device.shell(away + "; wm size 840x2000; wm density 340")
			time.sleep(gap)
			expect(device.state(25), f"it stood still behind, cycle {cycle + 1}")
			device.shell(f"input keyevent 224; wm size reset; wm density reset; wm dismiss-keyguard; am start -W -n {device.package}/{ACTIVITY}")
			time.sleep(gap)
			expect(device.state(25), f"it stood still as it came back, cycle {cycle + 1}")
	finally:
		device.shell("input keyevent 224; wm size reset; wm density reset; wm dismiss-keyguard")


# A dialog's window is given its surface otherwise than the first. What is on
# Qt's thread, a call's sound say, is still for as long as this takes.
def paints(words):
	def case(device, _):
		device.start(device.package, "--paints-behind " + words)
		device.tap_until("dialog", modal=1)
		for cycle in range(4):
			device.forget()
			device.shell("input keyevent 3")
			end = time.time() + 20
			took = []
			while len(took) < 2 and time.time() < end:
				time.sleep(0.5)
				said = device.said()
				took = [int(line.split()[-1]) for line in said if line.startswith("painted behind in ")]
			if not any(line.startswith("paints behind") for line in said):
				raise NotSetUp("it did not paint behind")
			expect(len(took) == 2, f"it stood still behind for good, cycle {cycle + 1}: {took}")
			expect(max(took) < 3000, f"it stood still behind for {max(took)} ms, cycle {cycle + 1}")
			device.shell(f"am start -W -n {device.package}/{ACTIVITY}")
			expect(device.state(25), f"it stood still as it came back, cycle {cycle + 1}")
	return case


# Android stops the whole process a minute or so after it went behind. Come back,
# nothing of it is to say that Qt's thread alone had stood still.
def frozen(device, _):
	for cycle in range(3):
		start = os.path.getsize(device.log_path)
		device.shell("input keyevent 3")
		time.sleep(4)
		said = device.shell(f"am freeze {device.package}")
		if "rror" in said or "nknown" in said:
			raise NotSetUp(f"it is not frozen: {said[:200]}")
		time.sleep(7)
		device.shell(f"am start -W -n {device.package}/{ACTIVITY}")
		expect(device.state(25), f"it stood still as it came back, cycle {cycle + 1}")
		with open(device.log_path, "rb") as log:
			log.seek(start)
			hangs = re.findall(rb"(?m)^.*silent for .* with the activity stopped.*$", log.read())
		expect(not hangs, f"taken for a hang, cycle {cycle + 1}: {hangs}")


def dialogs(device, _):
	for words, fills in (("", False), ("--tall --dialogs-as-qt", False), ("--tall", True)):
		device.start(device.package, words)
		device.tap_until("dialog", modal=1)
		x, y, width, height = device.place("dialogbox")
		whole = width > device.width * 0.95 and height > device.height * 0.8
		expect(whole == fills, f"with '{words}' the dialog is {width} x {height} of {device.width} x {device.height}")
		expect(x >= 0 and y >= 0 and x + width <= device.width and y + height <= device.height,
		       f"with '{words}' it is off the screen: {width} x {height} at {x}, {y}")
		if fills:
			_, title, _, tall = device.place("qtkit_heading_back")
			expect(title >= bar_edges(device)[0] and title + tall <= device.place("d_words")[1],
			       f"its heading is at {title}, {tall} high, and not between the bar and the dialog's words")
		_, button, _, high = device.place("d_sheet")
		expect(button + high <= y + height, f"with '{words}' its last button is outside it")
		top, bottom = bar_edges(device)
		_, first, _, _ = device.place("d_words")
		expect(first >= top and button + high <= bottom,
		       f"with '{words}' it goes from {first} to {button + high}, and Android's bars leave {top} to {bottom}")


# A window's menus are in it, and not in a bar of Android's over its top row.
def menu_bar(device, _):
	device.start(device.package, "--menu-bar")
	_, y, width, height = device.place("menubar")
	expect(width > device.width * 0.9 and height > 20, f"the menu bar is {width} x {height}")
	expect(y >= bar_edges(device)[0], f"the menu bar is at {y}, under Android's own")


# A window that is a full screen stays one, and one that comes after another's
# has Android's bars back.
def bars_kept(words):
	def case(device, _):
		def clock():
			said = device.shell("dumpsys window InsetsStateController; dumpsys window displays | grep -i 'type=statusBars'")
			found = re.findall(r"type=statusBars.*?visible=(true|false)", said)
			if not found:
				raise NotSetUp("Android says nothing of its status bar")
			return found[0] == "true"

		def comes(wanted):
			end = time.time() + 8
			while time.time() < end:
				if clock() == wanted:
					return True
				time.sleep(0.5)
			return False
		mine = device.package
		other = mine[:-len("_key")] + "_callback" if mine.endswith("_key") else mine.replace("_callback", "_key")
		try:
			device.start(mine, words)
			expect(comes(True), "no clock over it as it started")
			# Of what the image has, its camera hides them so that they are still
			# away as this one is resumed; the other program here did not.
			said = device.shell("am start -W -a android.media.action.IMAGE_CAPTURE")
			if "Error" in said or not comes(False):
				raise NotSetUp(f"no camera here that is a full screen: {said.strip()[:200]}")
			device.shell("input keyevent 4")
			time.sleep(3)
			expect(comes(True), "no clock over it, come back to from the camera")
			device.start(other, "--full-screen")
			if not comes(False):
				raise NotSetUp("the other program is no full screen")
			for cycle in range(2):
				device.shell(f"am start -W -n {mine}/{ACTIVITY}")
				time.sleep(2)
				expect(comes(True), f"no clock over it, come back to after a full screen, cycle {cycle + 1}")
				device.shell(f"am start -W -n {other}/{ACTIVITY}")
				time.sleep(2)
				expect(comes(False), f"a full screen come back to is none, cycle {cycle + 1}")
		finally:
			device.shell(f"am force-stop {other}")
			device.package = mine
	return case


# With the keyboard asking for the words round the caret all along, a dialog's
# first drawing finds the lock taken, which ends the program in Qt.
def keyboard_asks(words):
	def case(device, _):
		device.start(device.package, "--keyboard-asks " + words)
		end = time.time() + 60
		while time.time() < end:
			time.sleep(1)
			done = [line for line in device.said() if line.startswith("dialogs beside the keyboard")]
			if done and done[-1].endswith(" 12"):
				expect(device.state(15), "it stood still after the last")
				return
			if not device.shell(f"pidof {device.package}").strip():
				raise AssertionError(f"it ended after {len(done)} dialogs")
		raise AssertionError(f"{len(done)} dialogs of 12 in a minute")
	return case


# What Android hands its screen readers, read as one of them.
def read_out(device, _):
	told = "/data/local/tmp/qtkit_events"
	listening = subprocess.Popen(device.adb_command + ["shell", f"timeout 60 uiautomator events > {told} 2>&1"])
	time.sleep(6)
	of_ours = lambda: [line for line in device.shell(f"cat {told}").splitlines() if device.package in line]
	try:
		device.tap_until("deeper", depth=1)
		said = comes_true(lambda: any("TYPE_ANNOUNCEMENT" in line and "depth 1" in line for line in of_ours()), 15)
		heard = of_ours()
	finally:
		# By itself: it ends its own shell where that names the program too. One left
		# listening keeps the next from hearing anything.
		device.shell("pkill -f '[u]iautomator'")
		device.shell(f"rm -f {told}")
		listening.kill()
		listening.wait()
	if not heard:
		raise NotSetUp("Android told of nothing the program did")
	expect(said, f"no screen reader was told what the line says: {heard[-4:]}")


# The second save of one name, which Android calls "(1)" and Qt cannot open.
def picked(device, _):
	folder = "/sdcard/Download"
	device.shell(f"mkdir -p {folder}; rm -f {folder}/qtkit_save*; echo first > {folder}/qtkit_save.txt")
	device.start_once(device.package, "--save qtkit_save.txt", covered=True)
	press(device, 'text="(?i:Save)"[^>]*enabled="true"')
	end = time.time() + 30
	while not (told := [line for line in device.said() if line.startswith("picked ")]):
		if time.time() > end:
			raise NotSetUp("Android's dialog saved nothing")
		time.sleep(1)
	expect("ours 1 read 1" in told[0], f"what was picked could not be written and read: {told[0]}")
	# Android puts the number before the ending or after it, by the type it was told.
	name = [line[7:] for line in device.said() if line.startswith("called ")]
	expect(name and name[0] in ("qtkit_save (1).txt", "qtkit_save.txt (1)"), f"it is not called what the person sees it called: {name}")
	expect(device.shell(f"cat '{folder}/{name[0]}'").strip() == "saved", "it is not in the file")
	expect(device.shell(f"cat {folder}/qtkit_save.txt").strip() == "first", "the first of the name was written")
	if "qt 1" in told[0]:
		print("note: Qt opens a name with brackets itself here", flush=True)


# Swiped away from the recent ones some seconds after its start: the process
# ends, and the program opened again comes up. One end in five hung.
def end(device, words):
	hung = 0
	for cycle in range(12):
		if cycle or words:
			device.start(device.package, words)
		time.sleep(5)
		pid = device.shell(f"pidof {device.package}").strip()
		task = re.search(r"Task\{\S+ #(\d+)[^\n]*" + re.escape(device.package), device.shell("dumpsys activity activities"))
		if not pid or not task:
			raise NotSetUp(f"no process ({pid}) or no task")
		device.shell(f"am stack remove {task.group(1)}")
		limit = time.time() + 15
		while device.shell(f"pidof {device.package}").strip() == pid:
			if time.time() > limit:
				hung += 1
				break
			time.sleep(0.5)
	expect(not hung, f"its process stayed after {hung} of 12 ends")


# Turned while it starts: laid out for the way the phone is held once it is up.
def turned(device, words):
	words = ((words or "") + " --starts-slowly").strip()
	wrong = []
	try:
		for cycle in range(12):
			side = cycle % 2
			device.shell(f"am force-stop {device.package}; settings put system accelerometer_rotation 0;"
			             f"settings put system user_rotation {1 - side}")
			time.sleep(1)
			device.shell(f"am start -n {device.package}/{ACTIVITY} -e applicationArguments '{words}'"
			             f"; sleep {0.6 + 0.2 * cycle:.1f}; settings put system user_rotation {side}")
			expect(device.state(60), f"nothing of it, start {cycle + 1}")
			time.sleep(4)
			wide = (device.width, device.height)[side]
			state = device.state(15)
			# What Android's bars take of the longer side is not looked into.
			if not state or abs(state["wide"] - wide) >= 0.15 * wide:
				wrong.append(f"{state and state['wide']} for {wide}")
		expect(not wrong, f"laid out for another screen in {len(wrong)} of 12 starts: {', '.join(wrong)}")
	finally:
		device.shell("settings put system user_rotation 0")


def top_of_keyboard(device):
	keys = re.search(r"type=ime frame=\[\d+,(\d+)\]", device.shell("dumpsys window"))
	if not keys:
		raise NotSetUp("Android knows of no keyboard")
	return int(keys.group(1))


# Whether it can be tapped with the keyboard up. The package whose window is
# made smaller moves it over the keyboard, a while later on a busy machine. In
# the other Android moves the whole window, and Qt does not say how far.
def over_keyboard(device, name):
	end = time.time() + 15
	while True:
		_, y, _, height = device.place(name)
		if y + height <= top_of_keyboard(device):
			return True
		if time.time() > end:
			break
		time.sleep(0.5)
	if device.package.endswith("key"):
		raise NotSetUp(f"{name} stayed under the keyboard")
	print(f"note: {name} is under the keyboard as Qt has it, and is not tapped", flush=True)
	return False


# Three letters on the keyboard itself, which keeps them as a word it may yet
# change; `input text` comes as keys and never is one.
def word(device, _):
	to_the_field(device)
	time.sleep(2)
	top = top_of_keyboard(device)
	x, y = device.width // 2, top + int((device.height - top) * 0.45)
	device.forget()
	for _ in range(3):
		device.drag(x, y, x, y, 60)
		time.sleep(0.5)
	# The keyboard of Android 16's image does; the desktop suite holds a word.
	if any(line.startswith("field told 3") for line in device.said()):
		print("note: this keyboard gives each letter at once, so no word was held", flush=True)
	if over_keyboard(device, "read"):
		device.tap("read")
		time.sleep(1.5)
		said_once(device, "field has 3")


# What the finger is on must not move as it lands, as in word(). With words the
# program is started again, and leaves out what sees to it.
def pick(device, words):
	if words:
		device.start(device.package, words)
	to_the_field(device)
	time.sleep(2)
	if not over_keyboard(device, "pick"):
		return
	device.forget()
	device.tap("pick")
	time.sleep(1.5)
	expect(device.state()["popup"] == 1, f"no list opened: {device.said()}")


# The page of a text and a short list, in place of the usual one.
def text_to_read(device, _):
	device.start(device.package, "--to-read")
	x, y, width, height = device.place("reader")
	def chosen():
		return [line for line in device.said() if line.startswith("text chosen ") and line != "text chosen 0"]
	# On the link, which is the first line.
	device.drag(x + width // 3, y + 60, x + width // 3, y + 60, 80)
	time.sleep(1)
	said_once(device, "link there")
	device.forget()
	device.drag(x + width // 3, y + height // 2, x + width // 3, y + height // 2, 900)
	time.sleep(1)
	expect(chosen(), "held still, no word was chosen")
	expect(not any(line.startswith("text at") for line in device.said()), "held still, it was scrolled")
	device.start(device.package, "--to-read")
	for ms in (300, 1500):
		device.forget()
		device.drag(x + width // 2, y + height * 3 // 4, x + width // 2, y + height // 4, ms)
		time.sleep(1.5)
		expect(any(line.startswith("text at") for line in device.said()), f"it did not go with a drag of {ms} ms")
		expect(not chosen(), f"words were chosen by a drag of {ms} ms")


# Where the long table is, once it has come to rest: down, across, and the end.
def long_at(device):
	last = None
	for _ in range(40):
		time.sleep(0.7)
		found = [tuple(map(int, re.findall(r"\d+", line))) for line in device.said() if line.startswith("long at ")]
		if found and found[-1] == last:
			return last[0], last[2], last[1]
		last = found[-1] if found else None
	raise NotSetUp("the table never came to rest")


def untouched(device, how):
	told = [line for line in device.said() if re.match("long (clicked|chosen|current)", line)]
	expect(not told, f"{how}: {told}")


# Fingers, each going by the places of its way at `each` ms between them and
# after a rest of its own. All in one program of Android's: a program to a
# movement takes a second on a busy machine, which is a finger held still.
def fingers(device, *ways, each=16):
	said = ["type= raw events", "count= 1", "speed= 1.0", "start data >>"]
	for rest, way in ways:
		said.append(f"UserWait({rest})")
		for n, (x, y) in enumerate(way + way[-1:]):
			kind = 0 if n == 0 else 1 if n == len(way) else 2
			said += [f"DispatchPointer(0,{n * each},{kind},{x},{y},1,1,0,1,1,0,0)", f"UserWait({each})"]
	path = "/data/local/tmp/qtkit-fingers"
	told = device.shell("printf '%s\\n' " + " ".join(f"'{line}'" for line in said) + f" > {path}; monkey -f {path} 1 2>&1; rm -f {path}",
	                    limit=120)
	if "Events injected" not in told:
		raise NotSetUp(f"Android sent no finger: {told[-300:]}")


def way(x, y, to_x, to_y, steps):
	return [(x + (to_x - x) * n // steps, y + (to_y - y) * n // steps) for n in range(steps + 1)]


def long_table(device, _):
	device.start(device.package, "--long")
	x, y, width, height = device.place("long")
	across, low, high, step = x + width // 2, y + height * 3 // 4, y + height // 3, height // 40
	for each in (16, 60, 150):
		device.forget()
		before = long_at(device)[0]
		fingers(device, (0, way(across, low, across, high, 12)), each=each)
		expect(long_at(device)[0] > before, f"it did not go with a finger drawn up in {12 * each} ms")
		untouched(device, f"a finger drawn up in {12 * each} ms")
	device.forget()
	before = long_at(device)
	fingers(device, (0, way(across, low, across + 4 * step, low - step, 6) +
	                 way(across + 4 * step, low - 2 * step, across + 5 * step, low - 14 * step, 12)))
	after = long_at(device)
	expect(after[0] > before[0] and after[1] == before[1], f"a finger that went sideways first: {before}, {after}")
	untouched(device, "a finger that went sideways first")


def long_tap(device, _):
	device.start(device.package, "--long")
	x, y, width, height = device.place("long")
	device.forget()
	long_at(device)
	fingers(device, (0, [(x + width // 2, y + height // 2)] * 4))
	time.sleep(1)
	expect(len([line for line in device.said() if line.startswith("long clicked")]) == 1, "a tap clicked no row, or two")


def long_stopped(device, _):
	device.start(device.package, "--long")
	x, y, width, height = device.place("long")
	across, low = x + width // 2, y + height * 3 // 4
	device.forget()
	fingers(device, (0, way(across, low, across, y + height // 5, 6)), (150, [(across, y + height // 2)] * 3))
	at = long_at(device)[0]
	expect(at > 0, "it did not go")
	untouched(device, f"a finger put on it as it ran on, at {at}")


def long_bar(device, _):
	device.start(device.package, "--long")
	x, y, width, height = device.place("longbar")
	middle = x + width // 2
	device.forget()
	_, _, most = long_at(device)
	fingers(device, (0, way(middle, y + height // 40, middle, y + height // 2, 40)))
	at = long_at(device)[0]
	expect(most // 4 < at < most * 3 // 4, f"the handle drawn half way has it at {at} of {most}")
	fingers(device, (0, [(middle, y + height * 9 // 10)] * 70))
	expect(long_at(device)[0] - at < 2 * height, "a finger resting on the bar paged on")
	at = long_at(device)[0]
	fingers(device, (0, way(middle, y + height * 9 // 10, middle, y + height * 7 // 10, 40)))
	now = long_at(device)[0]
	expect(at < now < at + 3 * height, f"drawn up beside the handle it went from {at} to {now}")
	untouched(device, "a finger on the bar")


def disabled_row(device, _):
	device.start(device.package, "--long")
	with open(device.log_path, "rb") as log:
		log.seek(device.start_mark)
		found = re.findall(rb"words stand out by (\d+), disabled (\d+)", log.read())
	if not found:
		raise NotSetUp("it did not say")
	lit, off = map(int, found[-1])
	expect(lit > 80 and off < lit * 3 // 4, f"words stand out by {lit}, and disabled by {off}")


def short_list(device, _):
	device.start(device.package, "--to-read")
	x, y, width, height = device.place("few")
	device.drag(x + width // 2, y + height // 10, x + width // 2, y + height * 6 // 10, 500)
	time.sleep(1)
	last = [line for line in device.said() if line.startswith("few ")][-1:]
	expect(last in ([], ["few chosen 0"]), f"a drag left a row chosen: {last}")
	device.drag(x + width // 2, y + height // 10, x + width // 2, y + height // 10, 80)
	time.sleep(1)
	said_once(device, "few clicked one of few 0")


# A step of a form turned from its field to a list, while the keyboard may yet
# be on its way: it stands over the list no longer, and the button below hears
# the first tap. With words, as in pick().
def step_to_list(device, words):
	for attempt in range(3):
		device.start(device.package, "--in-steps" + (" " + words if words else ""))
		device.tap_until("name", keyboard=1)
		time.sleep(1)
		device.tap("next")
		time.sleep(3)
		if "clicked next" not in device.said():
			raise NotSetUp("the step was not turned")
		shown = device.shell("dumpsys input_method | grep -m1 mInputShown")
		expect("mInputShown=false" in shown, f"the keyboard is over the list, try {attempt + 1}: {shown.strip()}")
		device.tap("add")
		time.sleep(1.5)
		said_once(device, "clicked add")


# Qt does this itself since 6.12: the status bar and the gesture bar are
# Android's to draw, over a window that is the whole screen.
def bar_edges(device):
	found = device.shell("dumpsys window | grep -E 'type=(statusBars|navigationBars) '")
	top = re.search(r"type=statusBars frame=\[\d+,\d+\]\[\d+,(\d+)\]", found)
	bottom = re.search(r"type=navigationBars frame=\[\d+,(\d+)\]", found)
	if not top or not bottom:
		raise NotSetUp(f"Android says nothing of its bars: {found[:300]}")
	expect(0 < int(top.group(1)) and int(bottom.group(1)) < device.height, "Android has no bars to keep clear of")
	return int(top.group(1)), int(bottom.group(1))


def bars(device, _):
	top, bottom = bar_edges(device)
	first = device.place("qmenu")[1]
	_, y, _, height = device.place("area")
	expect(first >= top, f"{first} is under the status bar, to {top}")
	expect(y + height <= bottom, f"{y + height} is under the bar at {bottom}")


# A tap on a row under the gesture bar is the bar's. The sheet is placed by
# hand, so Qt keeps nothing of it clear.
def sheet_bars(device, _):
	_, bottom = bar_edges(device)
	device.tap_until("sheet", sheet=1)
	time.sleep(1)  # it says where its rows are
	_, y, _, height = device.place("qtkit_sheet_list")
	expect(y + height <= bottom, f"the sheet's last row, to {y + height}, is under the bar at {bottom}")


# As a film asks for it: the flag is on the program's window and on no other.
def awake(device, _):
	def kept():
		return device.shell("dumpsys window windows | grep -A40 'Window{.*qtkit' | grep -c KEEP_SCREEN_ON").strip() != "0"
	expect(not kept(), "the screen is kept on with nobody asking")
	for depth in (1, 2, 3):
		device.tap_until("deeper", depth=depth)
	time.sleep(1)
	expect(kept(), "the screen was not kept on")
	device.back_key()
	device.wait_for(depth=2)
	time.sleep(1)
	expect(not kept(), "the screen was never let go of")


# The owner's "Font size", changed as a person does it: from the settings, with
# the program behind them.
def text_size(device, _):
	usual = device.state()["text"]
	try:
		for scale in (1.5, 1.0):
			device.shell(f"input keyevent 3; sleep 1; settings put system font_scale {scale}; sleep 1;"
			             f"am start -W -n {device.package}/{ACTIVITY}")
			time.sleep(2)
			state = device.state()
			expect(state, "it did not come back")
			expect(abs(state["text"] / usual - scale) < 0.12, f"text of {usual} is {state['text']} at {scale}")
		# In front all along, as from the tile in the quick settings.
		for scale in (1.5, 1.0):
			device.shell(f"settings put system font_scale {scale}")
			time.sleep(4)
			state = device.state()
			expect(abs(state["text"] / usual - scale) < 0.12, f"text of {usual} is {state['text']} at {scale}, in front")
		expect(not any(line.startswith("window QMainWindow shown") for line in device.said()), "it was begun anew")
	finally:
		device.shell("settings put system font_scale 1.0")


# Installed at a large size: Qt keeps Android's fonts as large as they are at
# the first start, in a file of its own that does not say so. A program that
# scaled those had its text four times as large at twice the size.
def text_fresh(device, _):
	usual = device.state()["text"]
	try:
		for night in ("no", "yes"):
			device.shell(f"cmd uimode night {night}; settings put system font_scale 2.0")
			for scale, clear in ((2.0, True), (2.0, False), (1.0, False)):
				if clear:
					device.shell(f"am force-stop {device.package}; pm clear {device.package}")
				device.shell(f"settings put system font_scale {scale}")
				device.start(device.package)
				state = device.state()
				expect(abs(state["text"] / usual - scale) < 0.12,
				       f"text of {usual} is {state['text']} at {scale}, night {night}, {'installed' if clear else 'started again'}")
	finally:
		device.shell("cmd uimode night no; settings put system font_scale 1.0")


# Android turned dark and light under a program that runs, begun in either.
def night(device, _):
	try:
		for first in (0, 1):
			device.shell(f"cmd uimode night {'yes' if first else 'no'}")
			time.sleep(2)
			device.start(device.package)
			for dark in (first, 1 - first, first):
				device.shell(f"cmd uimode night {'yes' if dark else 'no'}")
				time.sleep(4)
				expect(device.state(12)["dark"] == dark, f"begun with dark {first}, it is not {dark} as Android is")
	finally:
		device.shell("cmd uimode night no")


# A menu opened by the Menu key's press, its release coming as Android's thread
# is wanted for the menu's window.
def menu_key(device, _):
	for attempt in range(8):
		device.forget()
		device.shell("input keyevent 82")
		time.sleep(1.5)
		state = device.state(12)
		expect(state, f"stopped for good at try {attempt + 1}")
		said_once(device, "menu key")
		expect(state["popup"] == 1, "its menu did not open")
		device.back_key()
		device.wait_for(popup=0)


# The arrow of a field that can be typed in as well.
def choice(device, _):
	x, y, width, height = device.place("choice")
	device.drag(x + width - height // 3, y + height // 2, x + width - height // 3, y + height // 2, 60)
	state = device.wait_for(limit=10, sheet=1)
	expect(not state["popup"], "Qt's own list opened too")
	time.sleep(1)
	device.forget()
	_, top, _, rows = device.place("qtkit_sheet_list")
	device.drag(device.width // 2, int(top + rows * 0.5), device.width // 2, int(top + rows * 0.5), 90)
	device.wait_for(limit=10, sheet=0)
	said_once(device, "choice is red")


# A question with buttons, which is answered by Back as by Escape.
def question(words):
	def case(device, back):
		device.start(device.package, words)
		device.wait_for(modal=1)
		time.sleep(1)
		go_back(device, back)
		time.sleep(1)
		expect(device.state()["modal"] == 0 and "answered keep" in device.said(), f"it stands: {device.said()}")
		expect(not device.left(), "the program was left")
	return case


# A tap that closes the menus, handled as a submenu's window is being shown.
def submenu(words):
	def case(device, _):
		device.start(device.package, words)
		time.sleep(7)
		state = device.state(12)
		expect(state, "it ended as the submenu opened")
		expect(state["popup"] == 0, "the tap did not close the menus")
		with open(device.log_path, "rb") as log:
			log.seek(device.start_mark)
			told = log.read()
		if b"PROBE tapped early" not in told or b"PROBE submenu opened" not in told:
			raise NotSetUp("no tap came as the submenu opened")
	return case


# --- The program's own notifications ------------------------------------

# What Android has of the program's: a title for each key.
def shown_notices(device):
	return dict(re.findall(r"NotificationRecord\([^\n]*pkg=" + re.escape(device.package) +
	                       r" [^\n]*id=7435371 tag=(\S+) .*?android\.title=String \((.*?)\)\n",
	                       device.shell("dumpsys notification --noredact").split("mArchive")[0], re.S))


def wait_notices(device, **wanted):
	end = time.time() + 15
	while time.time() < end:
		found = shown_notices(device)
		if found == wanted:
			return
		time.sleep(0.5)
	raise AssertionError(f"Android shows {found}, not {wanted}")


def wait_said(device, line, limit=25):
	end = time.time() + limit
	while line not in device.said():
		expect(time.time() < end, f"never \"{line}\" but {device.said()}")
		time.sleep(0.5)


# Something of Android's own, by what it says of itself.
def on_screen(device, pattern, limit=30):
	end = time.time() + limit
	while time.time() < end:
		device.wait_button()
		there = re.search(r"<node[^>]*" + pattern + r'[^>]*bounds="\[(\d+),(\d+)\]\[(\d+),(\d+)\]"',
		                  device.on_show())
		if there:
			left, top, right, bottom = map(int, there.groups()[-4:])
			return (left + right) // 2, (top + bottom) // 2
		time.sleep(1)
	raise NotSetUp(f"nothing on the screen has {pattern}")


def touch(device, pattern):
	x, y = on_screen(device, pattern)
	device.shell(f"input tap {x} {y}")


# A button of a dialog of Android's, which hears nothing while it comes up.
def press(device, pattern):
	touch(device, pattern)
	for _ in range(3):
		time.sleep(2)
		if not re.search(r"<node[^>]*" + pattern, device.on_show()):
			return
		touch(device, pattern)


def open_shade(device):
	device.shell("input keyevent 3; sleep 1; cmd statusbar expand-notifications")
	time.sleep(2)


# As a person starts it: a later start by the same words only brings it
# forward, where one by its name alone comes to it as something new.
BY_LAUNCHER = "-a android.intent.action.MAIN -c android.intent.category.LAUNCHER -f 0x10200000"


# As newly installed: nobody asked yet.
def notices_afresh(device):
	device.shell(f"am force-stop {device.package}; pm clear {device.package}")
	device.start(device.package, "--notices", BY_LAUNCHER)


def comes_true(asked, limit=20):
	end = time.time() + limit
	while not asked():
		if time.time() > end:
			return False
		time.sleep(0.5)
	return True


# Android's settings for the program, over it, and back.
def pages(device, _):
	for page in ("this_program", "notifications", "all_files", "battery"):
		device.start(device.package, "--pages " + page)
		wait_said(device, "page opened 1")
		in_settings = lambda: "com.android.settings" in device.shell("dumpsys window | grep mCurrentFocus")
		expect(comes_true(in_settings), f"for '{page}' there is no page of Android's settings")
		# One that closes by itself has said nothing to anybody.
		time.sleep(3)
		expect(in_settings(), f"the page for '{page}' did not stay")
		device.back_key()
		expect(comes_true(device.in_front), f"Back from '{page}' does not lead to the program")


# Its last ends, asked at its next start.
def ends(device, _):
	if int(device.shell("getprop ro.build.version.sdk")) < 30:
		raise NotSetUp("Android tells of it from 11 on")
	pid = device.shell(f"pidof {device.package}").strip()
	device.shell(f"run-as {device.package} kill -SEGV {pid}")
	# Stopped by the next start while Android writes of it, it is no crash.
	if not comes_true(lambda: not device.shell(f"pidof {device.package}").strip(), 60):
		raise NotSetUp("it did not end of the signal")
	time.sleep(5)
	device.start(device.package, "")
	device.start(device.package, "--ends")
	wait_said(device, "ends told")
	told = [line for line in device.said() if line.startswith("end ")]
	expect(told and told[-1].startswith("end closed"), f"the last end was by the hand of somebody: {told[-2:]}")
	crash = [line for line in told if line.startswith("end crash trace ")]
	expect(crash, f"no crash among them: {told[-3:]}")
	expect(int(device.shell("getprop ro.build.version.sdk")) < 31 or int(crash[-1].split()[3].rstrip(":")) > 1000,
	       f"without what it was doing: {crash[-1]}")


def notices(device, _):
	try:
		put_notices(device)
	finally:
		device.shell("cmd statusbar collapse")


def ended_behind(device):
	device.shell("input keyevent 3")
	time.sleep(2)
	pid = device.shell(f"pidof {device.package}").strip()
	# It does so only once the program has been behind for a while.
	for _ in range(15):
		device.shell(f"am kill {device.package}")
		time.sleep(2)
		if device.shell(f"pidof {device.package}").strip() != pid:
			return
	raise NotSetUp("Android did not end it")


# What another app hands over: each heard once, as it starts the program, while
# it runs and after Android has ended it.
def handed(device, _):
	def text(words):
		return f"-a android.intent.action.SEND -t text/plain --es android.intent.extra.TEXT {words}"

	def hand(what):
		device.shell(f"am start {what} -n {device.package}/{ACTIVITY}")

	def heard():
		return [line for line in device.said() if line.startswith("opened ")]

	def only(*lines, limit=60):
		wait_said(device, lines[-1], limit)
		time.sleep(4)
		expect(heard() == list(lines), f"heard {heard()}, not {list(lines)}")

	def said(words):
		return f"opened text '{words}' link '' files 0"

	device.start(device.package, "", text("starting"))
	device.mark = device.start_mark
	only(said("starting"))
	device.forget()
	hand(text("running"))
	only(said("running"))

	device.forget()
	device.shell("echo words > '/sdcard/Download/qtkit opened (1).txt'")
	hand("-a android.intent.action.VIEW -t text/plain -d 'file:///sdcard/Download/qtkit%20opened%20(1).txt'")
	only("opened text '' link '' files 1", "opened /storage/emulated/0/Download/qtkit opened (1).txt called "
	     "qtkit opened (1).txt type text/plain")
	device.shell("rm -f '/sdcard/Download/qtkit opened (1).txt'")

	# The program's own are not another's to give; the next one is heard.
	device.forget()
	for own in (f"file:///data/data/{device.package}/files/keys", f"file:///data/user/0/{device.package}/files/keys",
	            f"content://{device.package}.qtprovider/files/keys", f"content://0@{device.package}.qtprovider/keys"):
		hand(f"-a android.intent.action.VIEW -t text/plain -d {own}")
		time.sleep(1)
	hand(text("last"))
	only(said("last"))

	# Android 9 does not say that it makes an activity again.
	if int(device.shell("getprop ro.build.version.sdk")) < 29:
		return
	ended_behind(device)
	device.forget()
	device.shell(f"am start -W {BY_LAUNCHER} -n {device.package}/{ACTIVITY}")
	expect(device.state(60), "it did not come back")
	time.sleep(4)
	expect(not heard(), f"heard again as the program is come back to: {heard()}")
	ended_behind(device)
	device.forget()
	hand(text("ended"))
	only(said("ended"))


# A question of ours that Android takes away unanswered.
def question_taken(device):
	notices_afresh(device)
	device.tap("n_taken")
	press(device, r'resource-id="[^"]*permission_deny_button"')
	expect(device.state(15), "the program ended")
	expect("asked twice" in device.said(), "nothing was asked")


def put_notices(device):
	asks = int(device.shell("getprop ro.build.version.sdk")) >= 33
	if asks:
		question_taken(device)
	notices_afresh(device)
	if asks:
		device.tap("n_first")
		press(device, r'resource-id="[^"]*permission_deny_button"')
		wait_said(device, "notice refused one")
		expect("notices allowed 0" in device.said(), "the refusal was not told")
		device.forget()
		device.tap("n_second")
		wait_said(device, "notice refused one")
		expect(device.in_front(), "the person was asked again by itself")
		wait_notices(device)
		notices_afresh(device)
	device.tap("n_first")
	if asks:
		press(device, r'resource-id="[^"]*permission_allow_button"')
		wait_said(device, "notices allowed 1")
	wait_notices(device, one="First words")
	device.tap("n_second")
	wait_notices(device, one="Second words")
	device.tap("n_other")
	wait_notices(device, one="Second words", other="Other words")
	device.tap("n_down")
	wait_notices(device, other="Other words")
	expect(not any("closed" in line or "acted" in line for line in device.said()), f"told of more: {device.said()}")

	device.tap("n_first")
	wait_notices(device, one="First words", other="Other words")
	device.forget()
	open_shade(device)
	touch(device, 'text="First words"')
	wait_said(device, "notice acted one default")
	wait_said(device, "notice closed one")
	wait_notices(device, other="Other words")
	time.sleep(1)
	expect(device.in_front(), "the tap did not bring it forward")

	# With something else of Android's over the program in its own task.
	pid = device.shell(f"pidof {device.package}").strip()
	device.tap("n_first")
	wait_notices(device, one="First words", other="Other words")
	def task_in_front():
		return re.search(r" t(\d+)\b", device.shell("dumpsys activity activities | grep -m1 topResumedActivity"))[1]

	task = task_in_front()
	device.tap("n_over")
	time.sleep(4)
	if device.in_front() or task_in_front() != task:
		raise NotSetUp("Android's file chooser did not come over the program in its own task")
	device.forget()
	device.shell("cmd statusbar expand-notifications")
	time.sleep(2)
	touch(device, 'text="First words"')
	wait_said(device, "notice acted one default")
	expect(device.shell(f"pidof {device.package}").strip() == pid, "the tap started the program again")
	time.sleep(3) # it slides in
	expect(device.in_front(), "the tap left the file chooser over it")

	# The shade takes what is touched while it goes up.
	for _ in range(4):
		device.tap("n_first")
		time.sleep(2)
		if "touch begin" in device.said():
			break
	wait_notices(device, one="First words", other="Other words")
	device.forget()
	open_shade(device)
	touch(device, 'text="(?i:Put off)"')
	wait_said(device, "notice acted one later")
	wait_said(device, "notice closed one")
	wait_notices(device, other="Other words")
	expect(not device.in_front(), "the button brought it forward")

	# A quick one is lost on a phone that stutters.
	for ms in (150, 300, 600, 150, 300, 600):
		x, y = on_screen(device, 'text="Other words"')
		device.drag(x // 2, y, device.width - 5, y, ms)
		time.sleep(3)
		if not shown_notices(device):
			break
	else:
		raise NotSetUp("Android let no notification be swiped away")
	wait_said(device, "notice closed other")
	expect("notice acted other default" not in device.said(), "put away was told as a tap")
	device.shell("cmd statusbar collapse")

	# Ended by Android behind, as for its memory, with its place kept.
	device.start(device.package, "--notices", BY_LAUNCHER)
	device.tap("n_other")
	wait_notices(device, other="Other words")
	ended_behind(device)
	device.forget()
	open_shade(device)
	touch(device, 'text="Other words"')
	wait_said(device, "notice acted other default", 60)
	expect(device.said().count("notice acted other default") == 1, "the tap was told twice")

	# Ended once more, and come back to: Android starts it by the tap's intent.
	ended_behind(device)
	device.forget()
	device.shell(f"am start -W {BY_LAUNCHER} -n {device.package}/{ACTIVITY}")
	expect(device.state(60), "it did not come back")
	time.sleep(4)
	expect("notice acted other default" not in device.said(), "a tap of before was told again")


# A copied password, its time up while the notifications are pulled down over
# the program: it can read no clipboard, and must not take that for another's.
def secret(device, _):
	device.tap("secret")
	time.sleep(1.5)
	device.tap("copied")
	wait_said(device, "copied is 12 long")
	device.shell("cmd statusbar expand-notifications")
	time.sleep(9)
	device.shell("cmd statusbar collapse")
	time.sleep(4)
	device.forget()
	device.tap("copied")
	wait_said(device, "copied is 0 long")


# The keyboard hidden and shown again at once, by its Next (netcfgd: one time in
# three to six the window stayed as high as the screen, under it).
def to_and_fro(device, _):
	device.start(device.package, "--fields")
	device.tap_until("first", keyboard=1)
	time.sleep(2)
	under, gone = [], []
	# On a machine with time to spare it was seen less.
	device.shell("for one in 1 2 3 4 5 6; do timeout 180 sh -c 'while :; do :; done' > /dev/null 2>&1 & done")
	for attempt in range(20):
		device.shell("input keyevent 66")
		time.sleep(2.5)
		if attempt == 0:
			# A password's keys, and not those of the field before it.
			kinds = re.findall(r"inputType=0x([0-9a-f]+)", device.shell("dumpsys input_method"))
			expect("81" in [kind[-2:] for kind in kinds], f"the keyboard is not a password's: {kinds}")
		_, y, _, height = device.place("low")
		top = top_of_keyboard(device)
		# Shown when it can be, which on a machine this busy may be later.
		end = time.time() + 6
		while not top and time.time() < end:
			time.sleep(1)
			top = top_of_keyboard(device)
		if not top:
			gone.append(attempt + 1)
		elif y + height > top:
			under.append(attempt + 1)
	expect(not gone, f"the keyboard was gone at {gone} of 20")
	# The other package's window is not made lower.
	if device.package.endswith("key"):
		expect(not under, f"the button stayed under the keyboard at {under} of 20")


def next_field(device, _):
	device.start(device.package, "--fields --apart")
	device.tap_until("first", keyboard=1)
	time.sleep(2)
	device.shell("input keyevent 66")
	over_keyboard(device, "second")


# A heading makes way for the keyboard and comes back; with adjustResize only, as
# the window is no lower otherwise.
def make_way(device, _):
	shown = lambda: comes_true(lambda: device.is_shown("round"), 10)
	gone = lambda: comes_true(lambda: not device.is_shown("round"), 10)
	device.start(device.package, "--fields --round")
	expect(shown(), "there is no heading to begin with")
	device.tap_until("first", keyboard=1)
	if not device.package.endswith("_key"):
		time.sleep(2)
		expect(device.is_shown("round"), "the heading went in a window as high as before")
		return
	expect(gone(), "the heading stayed over the fields")
	device.back_key()
	expect(shown(), "the heading did not come back with the keyboard gone")
	device.tap_until("second", keyboard=1)
	expect(gone(), "the heading stayed the second time")


def hint(device, _):
	device.start(device.package, "--fields")
	told = lambda: [line for line in device.said_since_start() if line.startswith("a line's words")]
	if not comes_true(lambda: bool(told()), 15):
		raise NotSetUp("it did not say")
	words, its = map(int, re.findall(r"\d+", told()[-1]))
	expect(words > 100 and words // 4 < its < words * 3 // 4, f"a hint cannot be told from what is written: {told()[-1]}")


def aside(device, back):
	device.start(device.package, "--aside")
	if not comes_true(lambda: "aside shown" in device.said_since_start(), 15):
		raise NotSetUp("the dialog was not shown")
	time.sleep(2)
	go_back(device, back)
	expect("aside closed" in device.said(), "Back left the dialog up")
	expect(not device.left() and device.state(8), "and the program was left with it")


# How many colours there are in a screenshot between Android's bars.
def colours(device):
	raw = subprocess.run(device.adb_command + ["exec-out", "screencap"], capture_output=True, timeout=60).stdout
	expect(len(raw) >= device.width * device.height * 4, "no screenshot was taken")
	return len({raw[at:at + 3] for at in range(16 + 4 * device.width * (device.height // 14), 4 * device.width * (device.height * 19 // 20), 4 * 7)})


def unseen(device, _):
	device.start(device.package, "--fields")
	time.sleep(2)
	expect(colours(device) > 1, "the program is in no screenshot as it is")
	device.start(device.package, "--fields --unseen")
	time.sleep(2)
	expect(colours(device) == 1, "a program that asked not to be is in a screenshot")


# --- Under a screen reader ----------------------------------------------

TALKBACK = "com.google.android.marvin.talkback"


class reading:
	def __init__(self, device):
		self.device = device

	def __enter__(self):
		device = self.device
		if TALKBACK not in device.shell("pm list packages " + TALKBACK):
			raise NotSetUp("there is no TalkBack on it")
		# Asked for, the notice of its own would lie over the program.
		device.shell(f"pm grant {TALKBACK} android.permission.POST_NOTIFICATIONS;"
		             f"settings put secure enabled_accessibility_services {TALKBACK}/{TALKBACK}.TalkBackService;"
		             "settings put secure accessibility_enabled 1")
		time.sleep(12)
		if "touchExplorationEnabled=true" not in device.shell("dumpsys accessibility"):
			raise NotSetUp("TalkBack did not start")
		device.start(device.package)
		time.sleep(3)

	def __exit__(self, *_):
		self.device.shell("settings put secure accessibility_enabled 0;"
		                  "settings delete secure enabled_accessibility_services")
		time.sleep(3)


# Qt asks for a surface anew for a window that comes back, as TalkBack asks
# what is in it.
def reader_return(device, _):
	with reading(device):
		for attempt in range(10):
			device.forget()
			device.shell("input keyevent 3")
			time.sleep(0.6 + attempt % 4 * 0.4)
			device.shell(f"am start -W -n {device.package}/{ACTIVITY}")
			# It goes on saying how it stands from behind: back is when it says
			# so, and the going may yet come after the asking back.
			end = time.time() + 40
			while time.time() < end:
				expect(device.state(20), f"it ended as it came back the {attempt + 1}. time")
				states = [line for line in device.said() if line.startswith("state ")]
				if not states or states[-1] == "state 4":
					break
				# Asking pauses one that is back, and it was asked again at each
				# pause for the whole 40 s: only one that stays so is asked.
				time.sleep(2)
				if [line for line in device.said() if line.startswith("state ")][-1] == "state 4":
					break
				device.shell(f"am start -W -n {device.package}/{ACTIVITY}")
			else:
				raise NotSetUp("it did not come back")
			time.sleep(1)
			expect(not any(line.startswith("window QMainWindow shown") for line in device.said()),
			       f"it had ended and was begun anew the {attempt + 1}. time")
			# Unless it was back before it had gone behind.
			if "state 0" in device.said():
				expect(any(line.startswith("the surface of QMainWindow") and " made after" in line
				           for line in device.said()), "its surface was made unguarded")


# Qt tells a scroll bar's place with what Android has from 11 on (API 30), and
# before that the program ended. `uiautomator events` stands in for a screen
# reader, which an old image has none of: to Qt it is the same (bbq-predictor).
def old_reader(device, _):
	if int(device.shell("getprop ro.build.version.sdk")) >= 30:
		raise NotSetUp("this Android takes a control's value")
	client = subprocess.Popen(device.adb_command + ["shell", "uiautomator events"], stdout=subprocess.DEVNULL,
	                          stderr=subprocess.DEVNULL)
	def read_a_list():
		device.start_mark = os.path.getsize(device.log_path)
		x, y = device.width // 2, device.height // 2
		for _ in range(3):
			device.drag(x, y, x, y - device.height // 5, 600)
			device.drag(x, y - device.height // 5, x, y, 600)
			time.sleep(3)
		with open(device.log_path, "rb") as log:
			log.seek(device.start_mark)
			refused = b"RangeInfo" in log.read()
		return refused, device.state(20) is not None
	try:
		time.sleep(5)
		device.start(device.package)
		refused, alive = read_a_list()
		expect(alive and not refused, f"with the guard: refused {refused}, alive {alive}")
		# And that it was put to the question at all.
		device.start(device.package, "--values-told")
		refused, alive = read_a_list()
		if not refused or alive:
			raise NotSetUp(f"without the guard it is no different: refused {refused}, alive {alive}")
	finally:
		client.kill()
		client.wait()


CASES = {}
for name, case in (
	("menu", one_thing("qmenu", popup=1)),
	("sheet", one_thing("sheet", sheet=1)),
	("combo", one_thing("plaincombo", popup=1)),
	("dialog", one_thing("dialog", modal=1)),
	("beside", beside),
	("dialog-menu", two_things("d_qmenu", popup=1)),
	("dialog-sheet", two_things("d_sheet", sheet=1)),
	("keyboard", keyboard), ("aside", aside),
	("steps", steps),
):
	CASES["key/" + name] = (case, "key")
	CASES["swipe/" + name] = (case, "swipe")
for name, case in (
	("tap", tap_button), ("drag-page", drag_page), ("drag-list", drag_list),
	("tap-row", tap_row), ("hold-row", hold_row), ("sheet-combo", quick_combo("sheetcombo", sheet=1)),
	("combo", quick_combo("plaincombo", popup=1)), ("drag-combo", drag_combo), ("edge", edge), ("caret", caret), ("word", word), ("pick", pick),
	("text", text_to_read), ("short-list", short_list), ("step", step_to_list),
	("choice", choice), ("long", long_table), ("long-tap", long_tap), ("long-stopped", long_stopped),
	("long-bar", long_bar), ("disabled", disabled_row),
):
	CASES["finger/" + name] = (case, "")
for name, case in (
	("race", race), ("race-after", race_after), ("secret", secret), ("to-and-fro", to_and_fro), ("next-field", next_field), ("make-way", make_way), ("hint", hint), ("unseen", unseen), ("bars", bars), ("bars-kept", bars_kept("")), ("sheet-bars", sheet_bars), ("text-size", text_size), ("text-fresh", text_fresh),
	("menu-key", menu_key), ("night", night), ("display", display), ("behind", behind), ("paints", paints("")), ("frozen", frozen), ("end", end), ("turned", turned),
	("awake", awake), ("picked", picked), ("read-out", read_out), ("dialogs", dialogs), ("menu-bar", menu_bar), ("keyboard-asks", keyboard_asks("")), ("notices", notices), ("opened", handed), ("pages", pages), ("ends", ends),
	("reader-return", reader_return), ("old-reader", old_reader),
):
	CASES[name] = (case, "")
CASES["key/question"] = (question("--ask"), "key")
CASES["swipe/question"] = (question("--ask"), "swipe")
CASES["submenu"] = (submenu("--submenu"), "")
# What Qt does by itself, to see that they are put to the question.
AS_QT = {"key/question-as-qt": (question("--ask --box-as-qt"), "key"),
         "bars-kept-as-qt": (bars_kept("--bars-as-qt"), ""),
         "keyboard-asks-as-qt": (keyboard_asks("--windows-as-qt"), ""),
         "paints-as-qt": (paints("--behind-as-qt"), ""),
         "submenu-as-qt": (submenu("--submenu --taps-as-qt"), "")}
CASES.update(AS_QT)


def run(device, package, chosen):
	failed = 0
	for name in chosen:
		case, how = CASES[name]
		try:
			for attempt in range(4):
				device.start(package)
				try:
					case(device, {"key": device.back_key, "swipe": device.back_swipe, "": None}[how])
					break
				except NoBack:
					print(f"again: {name}: the finger closed what was open, and Android made no Back", flush=True)
			print(f"ok: {package.rsplit('_', 1)[1]} {name}", flush=True)
		except (AssertionError, NotSetUp, subprocess.TimeoutExpired) as problem:
			failed += 1
			kind = "NOT SET UP" if isinstance(problem, NotSetUp) else "FAIL"
			print(f"{kind}: {package.rsplit('_', 1)[1]} {name}: {problem}\n  {' | '.join(device.said())[:1200]}",
			      flush=True)
			for line in device.of_android():
				print(f"  android: {line}", flush=True)
	return failed


def start_emulator(adb, avd):
	emulator = os.path.join(os.path.dirname(os.path.dirname(adb)), "emulator", "emulator")
	# An adb server of its own, which the emulator makes itself known to: the
	# usual one is everybody's, and somebody restarting it lost this one
	# (2026-12-17). It looks for no other emulator, as theirs are not its.
	with socket.socket() as free:
		free.bind(("127.0.0.1", 0))
		os.environ["ANDROID_ADB_SERVER_PORT"] = str(free.getsockname()[1])
	os.environ["ADB_LOCAL_TRANSPORT_MAX_PORT"] = "5554"
	subprocess.run([adb, "start-server"], capture_output=True, timeout=60)
	for port in range(5680, 5800, 2):
		with socket.socket() as probe:
			if probe.connect_ex(("127.0.0.1", port)):
				break
	else:
		sys.exit("phone: no free port for an emulator")
	process = subprocess.Popen([emulator, "-avd", avd, "-read-only", "-no-window", "-no-audio", "-no-boot-anim",
	                            "-no-snapshot-save", "-port", str(port)],
	                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
	serial = f"emulator-{port}"
	print(f"phone: {avd} as {serial}", flush=True)
	end = time.time() + 600
	try:
		wait_for_boot(adb, serial, process, end)
	except BaseException:
		stop_emulator(adb, serial, process)
		raise
	return process, serial


# The emulator first and all the way: it starts an adb server where it finds
# none, and one was left behind.
def stop_emulator(adb, serial, process):
	try:
		subprocess.run([adb, "-s", serial, "emu", "kill"], capture_output=True, timeout=30)
		process.wait(30)
	except subprocess.TimeoutExpired:
		process.terminate()
		try:
			process.wait(30)
		except subprocess.TimeoutExpired:
			process.kill()
			process.wait()
	subprocess.run([adb, "kill-server"], capture_output=True, timeout=30)


def wait_for_boot(adb, serial, process, end):
	while time.time() < end and process.poll() is None:
		# As early as it is taken: the boxes come while it starts.
		try:
			booted = subprocess.run([adb, "-s", serial, "shell", "settings put global hide_error_dialogs 1;"
			                         "getprop sys.boot_completed"], capture_output=True, text=True,
			                        timeout=60).stdout.strip()
		except subprocess.TimeoutExpired:
			booted = ""
		if booted.endswith("1"):
			return wait_for_rest(adb, serial)
		time.sleep(3)
	sys.exit(f"phone: {serial} did not start")


# Started is not settled: a program put up at once is ended by Android for
# having no window with the focus yet. Until less is waiting to run than
# there are processors for, or as long as that is worth.
def wait_for_rest(adb, serial):
	end = time.time() + 420
	while time.time() < end:
		time.sleep(10)
		try:
			said = subprocess.run([adb, "-s", serial, "shell", "nproc; cat /proc/loadavg"], capture_output=True,
			                      text=True, timeout=60).stdout.split()
		except subprocess.TimeoutExpired:
			continue
		if len(said) > 1 and float(said[1]) < float(said[0]):
			return
	print("phone: still busy after seven minutes; going on", flush=True)


def main():
	parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
	parser.add_argument("--adb", default=os.path.expanduser("~/Android/Sdk/platform-tools/adb"))
	parser.add_argument("--avd", help="an emulator to start, and stop after")
	parser.add_argument("--serial", default=os.environ.get("ANDROID_SERIAL"), help="a device that is up")
	parser.add_argument("--log", help="keep Android's log here")
	parser.add_argument("packages", nargs=2, metavar="APK")
	parser.add_argument("cases", nargs="*", metavar="CASE", help="of: " + " ".join(CASES))
	options = parser.parse_args()
	unknown = [name for name in options.cases if name not in CASES]
	if unknown:
		sys.exit(f"phone: no case {' '.join(unknown)}; there are {' '.join(CASES)}")
	if not options.avd and not options.serial:
		sys.exit("phone: name a device that is up with ANDROID_SERIAL, or an emulator to start with PHONE_AVD")
	# Ended from outside, as by a time limit, it still stops its emulator.
	# Once: a second would end the stopping.
	def ended(*_):
		signal.signal(signal.SIGTERM, signal.SIG_IGN)
		sys.exit("phone: ended from outside")
	signal.signal(signal.SIGTERM, ended)
	emulator = None
	serial = options.serial
	if options.avd:
		emulator, serial = start_emulator(options.adb, options.avd)
	failed = ran = 0
	with tempfile.TemporaryDirectory(prefix="qtkit-phone-") as scratch:
		device = Device(options.adb, serial, options.log or os.path.join(scratch, "log"))
		try:
			device.prepare(options.packages)
			for path in options.packages:
				package = "org.qtproject.example." + os.path.basename(path).removesuffix(".apk")
				# Those an older Android alone can fail are asked for by name.
				chosen = options.cases or [name for name in CASES if name != "old-reader" and name not in AS_QT]
				failed += run(device, package, chosen)
				# It goes on behind, and its beats would be taken for the next's.
				device.shell(f"am force-stop {package}")
				ran += len(chosen)
		finally:
			device.close()
			if emulator:
				stop_emulator(options.adb, serial, emulator)
	print(f"{ran} case(s), {failed} failure(s)")
	return 1 if failed or not ran else 0


if __name__ == "__main__":
	sys.exit(main())
