#!/usr/bin/env python3
"""Write a consumer of qtkit.pri that also holds a sibling library whose
files carry every name qtkit's do, less the prefix -- a theme.cpp beside
qtkit_theme.cpp, a desktop_notifier.h with Q_OBJECT beside
qtkit_desktop_notifier.h -- for `make test` to build and run.

qmake names an object, and moc its output, by the file's base name in one
directory, so a sibling's theme.cpp and one of qtkit's once built one over
the other and the link failed (fuzzypickles, 2026-11-23). The build is the
check: it links only if no name meets another.

Also refuses a file listed in qtkit.pri whose name is not qtkit_*, which is
what keeps a new file from bringing the fault back. --build-only skips that,
to watch the build itself fail against a tree from before the prefix.

And refuses a function that takes the QApplication and is not called by
qtkit_start(): a mend that every program would have to hear of and add.

The consumer is built without Qt's keywords, and takes in every header of
qtkit's: `signals:` and `emit` are no words to a program that has
QT_NO_KEYWORDS, and it could include six of them only by a copy of what they
declare (fuzznet, 2026-12-25).

Usage: sibling.py QTKIT_ROOT OUT_DIR [--build-only]
"""

import os
import re
import sys

WHOLE = re.compile(r"^\w[\w *]*?\b(qtkit_\w+)\(QApplication &", re.M)
# The upgrade is for a program with an icon, whose main() returns.
# The theme takes the name of a program's own variable, and is kept by it.
ASKS_MORE = {"qtkit_start", "qtkit_follow_desktop", "qtkit_go_on_as_upgraded"}
LISTED = re.compile(r"\$\$QTKIT_ROOT/((?:src|include/qtkit)/[\w.]+\.(?:cpp|h))")


def main():
	args = [a for a in sys.argv[1:] if not a.startswith("--")]
	build_only = "--build-only" in sys.argv[1:]
	if len(args) != 2:
		sys.exit(__doc__)
	root, out = (os.path.abspath(a) for a in args)

	with open(os.path.join(root, "qtkit.pri")) as pri:
		listed = LISTED.findall(pri.read())
	if not listed:
		sys.exit("sibling.py: qtkit.pri lists no file; the pattern has gone stale")
	unprefixed = [p for p in listed if not os.path.basename(p).startswith("qtkit_")]
	if unprefixed and not build_only:
		sys.exit("sibling.py: not named qtkit_*: " + ", ".join(unprefixed))
	whole = set()
	for path in listed:
		if path.startswith("include/"):
			with open(os.path.join(root, path)) as header:
				whole.update(WHOLE.findall(header.read()))
	if not build_only:
		with open(os.path.join(root, "src", "qtkit_start.cpp")) as start:
			called = set(re.findall(r"^\t\t(qtkit_\w+)\(application\);", start.read(), re.M))
		missing = whole - called - ASKS_MORE
		if missing or not called:
			sys.exit("sibling.py: not called by qtkit_start(): " + ", ".join(sorted(missing)))

	names = sorted({re.sub(r"^qtkit_", "", os.path.splitext(os.path.basename(p))[0])
	                for p in listed})
	for sub in ("src", "include/sibling"):
		os.makedirs(os.path.join(out, "sibling", sub), exist_ok=True)

	sources, headers = [], []
	for name in names:
		header = os.path.join(out, "sibling", "include", "sibling", name + ".h")
		source = os.path.join(out, "sibling", "src", name + ".cpp")
		write(header,
		      "#pragma once\n#include <QObject>\n"
		      "class sibling_%s : public QObject {\n\tQ_OBJECT\n"
		      "public:\n\tint value() const;\nQ_SIGNALS:\n\tvoid changed();\n};\n" % name)
		write(source,
		      '#include "sibling/%s.h"\n'
		      "int sibling_%s::value() const { return %d; }\n" % (name, name, len(name)))
		sources.append(source)
		headers.append(header)

	write(os.path.join(out, "sibling", "sibling.pri"),
	      "INCLUDEPATH += $$PWD/include\n"
	      "SOURCES += " + " ".join(sources) + "\n"
	      "HEADERS += " + " ".join(headers) + "\n")

	checks = "".join(
	    "\tok = ok && sibling_%s().value() == %d && "
	    "sibling_%s::staticMetaObject.className() == QByteArray(\"sibling_%s\");\n"
	    % (n, len(n), n, n) for n in names)
	write(os.path.join(out, "main.cpp"),
	      "".join('#include "sibling/%s.h"\n' % n for n in names) +
	      "".join('#include "qtkit/%s"\n' % os.path.basename(p)
	              for p in listed if p.startswith("include/")) +
	      "#include <QByteArray>\n#include <QColor>\n#include <cstdio>\n"
	      "int main()\n{\n\tbool ok = true;\n" + checks +
	      "\tok = ok && qtkit_scheme_of(QColor(Qt::black), QColor(Qt::white)) == qtkit_scheme::dark;\n"
	      "\tok = ok && qtkit_theme::staticMetaObject.className() == QByteArray(\"qtkit_theme\");\n"
	      "\tok = ok && qtkit_flow_layout::staticMetaObject.className() == QByteArray(\"qtkit_flow_layout\");\n"
	      "\tok = ok && qtkit_desktop_notifier::staticMetaObject.className() =="
	      " QByteArray(\"qtkit_desktop_notifier\");\n"
	      "\tstd::printf(\"%%s: qtkit and a sibling holding %d of its names, in one program\\n\",\n"
	      "\t            ok ? \"ok\" : \"FAILED\");\n"
	      "\treturn ok ? 0 : 1;\n}\n" % len(names))

	write(os.path.join(out, "consumer.pro"),
	      "TEMPLATE = app\nTARGET = consumer\nCONFIG += console\nCONFIG -= app_bundle\n"
	      "CONFIG += no_keywords\nQT += dbus\n"
	      "include(sibling/sibling.pri)\n"
	      "include(%s)\n"
	      "SOURCES += main.cpp\n" % os.path.join(root, "qtkit.pri"))


# Only where the text differs, so a second `make test` rebuilds nothing.
def write(path, text):
	try:
		with open(path) as f:
			if f.read() == text:
				return
	except FileNotFoundError:
		pass
	with open(path, "w") as f:
		f.write(text)


if __name__ == "__main__":
	main()
