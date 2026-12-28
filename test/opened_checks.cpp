#include "opened_checks.h"

#include "../src/qtkit_handed.h"
#include "check.h"

#include <QCoreApplication>
#include <QStringList>

#include <thread>

namespace {

void hand(const QString &text)
{
	qtkit_hand_over({ text, QString(), {} });
}

// Each once, whoever listens and whenever.
void test_heard_once()
{
	QStringList heard;
	hand("before");
	std::thread([] { hand("of another thread"); }).join();
	QCoreApplication::processEvents();
	{
		QObject window;
		qtkit_on_opened(&window, [&](const qtkit_opened &given) {
			heard << given.text;
			// As a dialog would, in which the next one comes.
			if (given.text == "asks") {
				hand("meanwhile");
				QCoreApplication::processEvents();
				heard << "answered";
			}
		});
		check(heard.isEmpty(), "none is heard inside the call that asks to hear them");
		QCoreApplication::processEvents();
		check(heard == QStringList({ "before", "of another thread" }), "what came before anybody listened is heard, in turn");
		hand("asks");
		hand("after");
		hand(QString());
		QCoreApplication::processEvents();
		check(heard.mid(2) == QStringList({ "asks", "after", "meanwhile", "answered" }),
		      "one that comes while another is being answered waits for no answer, and one with nothing in it is none");
	}
	heard.clear();
	hand("to nobody");
	QCoreApplication::processEvents();
	check(heard.isEmpty(), "a window that has gone hears none");
	QObject window;
	qtkit_on_opened(&window, [&](const qtkit_opened &given) { heard << given.text; });
	QCoreApplication::processEvents();
	check(heard == QStringList("to nobody"), "the next window hears it, and nothing twice");
}

void test_whose()
{
	const auto shared = [](const char *path) { return qtkit_path_is_shared(QString::fromUtf8(path), "se.vibes.Kit"); };
	check(shared("/storage/emulated/0/Music/set.mp3") && shared("/sdcard/x") && shared("/storage/1A2B-3C4D/x"),
	      "a file in the shared storage or on a card is another app's to give");
	check(shared("/storage/emulated/0/Android/data/se.vibes.kitchen/x"), "and so is one of an app with a longer name");
	check(!shared("/data/data/se.vibes.Kit/files/keys") && !shared("/data/user/0/se.vibes.Kit/x") &&
	      !shared("/proc/self/environ") && !shared("/storage") && !shared(""),
	      "the program's own files and the system's are not");
	check(!shared("/storage/emulated/0/Android/data/se.vibes.Kit/files/keys") &&
	      !shared("/storage/emulated/0/Android/obb/se.vibes.Kit"), "nor its own in the shared storage");
	check(!shared("/storage/emulated/0/ANDROID/Data/se.vibes.kit/x") &&
	      !shared("/storage/emulated/0/Android/da\u200bta/se.vibes.\u212ait/x"),
	      "in capitals or with letters the storage passes over");
	check(qtkit_name_without_folder("../a b (1).txt") == ".._a b (1).txt" && qtkit_name_without_folder("..") == "_",
	      "a name another app gives leads to no other folder");
}

}

void test_opened()
{
	test_heard_once();
	test_whose();
}
