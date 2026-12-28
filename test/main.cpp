// The tests for qtkit, run offscreen by `make test`. Plain checks rather than
// QtTest, so no crash handler can attach a debugger to a failing run.
//
// Every case builds the desktop it asks about -- HOME, the session's name and
// the files it writes -- in a directory of its own, so the machine's real
// desktop never answers.

#include "back_checks.h"
#include "check.h"
#include "field_checks.h"
#include "finger_checks.h"
#include "fit_checks.h"
#include "instance_checks.h"
#include "label_checks.h"
#include "list_checks.h"
#include "notifier_checks.h"
#include "opened_checks.h"
#include "page_checks.h"
#include "plain_checks.h"
#include "sheet_checks.h"
#include "start_checks.h"
#include "style_checks.h"
#include "text_checks.h"
#include "wheel_checks.h"

#include "qtkit/qtkit_desktop_notifier.h"
#include "qtkit/qtkit_android_page.h"
#include "qtkit/qtkit_awake.h"
#include "qtkit/qtkit_ended.h"
#include "qtkit/qtkit_stop_signals.h"
#include "qtkit/qtkit_flow_layout.h"
#include "qtkit/qtkit_icons.h"
#include "qtkit/qtkit_theme.h"

#include <QApplication>
#include <QDBusArgument>
#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusMessage>
#include <QDBusVirtualObject>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QProcess>
#include <QTemporaryFile>
#include <QTimer>
#include <QVariantMap>
#include <QDir>
#include <QFile>
#include <QHBoxLayout>
#include <QIcon>
#include <QImage>
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStyle>
#include <QStyleHints>
#include <QTemporaryDir>
#include <QWidget>

#include <csignal>
#include <cstdio>
#include <cstring>
#include <functional>
#include <memory>
#include <utility>
#include <sys/prctl.h>

#include <QDBusObjectPath>
#include <QDBusUnixFileDescriptor>
#include <QTest>
#include <csignal>
#include <poll.h>
#include <unistd.h>

namespace {

void write(const QString &path, const char *text)
{
	QDir().mkpath(path.left(path.lastIndexOf(QLatin1Char('/'))));
	QFile file(path);
	if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate))
		std::fprintf(stderr, "cannot write %s\n", qPrintable(path));
	file.write(text);
}

const char *dark_kdeglobals =
    "[General]\nwindowBackground=0,42,78\nwindowForeground=255,255,255\n";
const char *light_kdeglobals =
    "[General]\nwindowBackground=239,239,239\nwindowForeground=0,0,0\n";
const char *dark_lxqt =
    "[Palette]\nwindow_color=#232323\nwindow_text_color=#ffffff\n";
const char *light_lxqt =
    "[Palette]\nwindow_color=#efefef\nwindow_text_color=#101010\n";

// A desktop of our own: nothing of the machine's is read, and no bus is
// named, so the portal abstains without autolaunching one.
struct desktop {
	QTemporaryDir root;
	QString trinity() const { return root.path() + "/trinity/share/config/kdeglobals"; }
	QString lxqt() const { return root.path() + "/config/lxqt/lxqt.conf"; }

	explicit desktop(const char *session)
	{
		qputenv("HOME", root.path().toLocal8Bit());
		qputenv("TDEHOME", (root.path() + "/trinity").toLocal8Bit());
		qputenv("KDEHOME", (root.path() + "/kde").toLocal8Bit());
		qputenv("XDG_CONFIG_HOME", (root.path() + "/config").toLocal8Bit());
		qputenv("XDG_CURRENT_DESKTOP", session);
		qputenv("DBUS_SESSION_BUS_ADDRESS", "");
		qunsetenv("QTKIT_TEST_THEME");
	}
};

void test_scheme_of()
{
	check(qtkit_scheme_of(Qt::black, Qt::white) == qtkit_scheme::dark, "black on white is dark");
	check(qtkit_scheme_of(Qt::white, Qt::black) == qtkit_scheme::light, "white under black is light");
	check(qtkit_scheme_of(Qt::gray, Qt::gray) == qtkit_scheme::unknown, "identical says nothing");
	check(qtkit_scheme_of(QColor(), Qt::white) == qtkit_scheme::unknown, "invalid says nothing");
}

void test_files()
{
	QTemporaryDir dir;
	const QString a = dir.path() + "/a", b = dir.path() + "/b";
	write(a, dark_kdeglobals);
	check(qtkit_scheme_from_files({a}) == qtkit_scheme::dark, "kdeglobals triples");
	write(a, dark_lxqt);
	check(qtkit_scheme_from_files({a}) == qtkit_scheme::dark, "lxqt hex");
	write(a, "[General]\nwindowBackground=#000000\nwindowForeground=#ffffff\n");
	check(qtkit_scheme_from_files({a}) == qtkit_scheme::dark, "hex read in either dialect");
	write(a, "[Other]\nwindowBackground=0,0,0\nwindowForeground=255,255,255\n"
	         "[General]\nwindowBackground=255,255,255\nwindowForeground=0,0,0\n");
	check(qtkit_scheme_from_files({a}) == qtkit_scheme::light, "another section is not read");
	write(a, "[General]\nwindowBackground=0,0,300\nwindowForeground=255,255,255\n");
	check(qtkit_scheme_from_files({a}) == qtkit_scheme::unknown, "a channel past 255 says nothing");
	write(b, light_lxqt);
	check(qtkit_scheme_from_files({dir.path() + "/none", a, b}) == qtkit_scheme::light,
	      "the first file that answers");
}

void test_portal_gate()
{
	qputenv("DBUS_SESSION_BUS_ADDRESS", "");
	bool asked = true;
	check(qtkit_portal_scheme(&asked) == -1, "no bus, no answer");
	check(!asked, "no bus named: the bus is not touched");
}

void test_order()
{
	desktop tde("TDE");
	write(tde.trinity(), dark_kdeglobals);
	write(tde.lxqt(), light_lxqt);
	check(qtkit_desktop_scheme() == qtkit_scheme::dark, "the running session's file first (TDE)");
	qputenv("XDG_CURRENT_DESKTOP", "LXQt");
	check(qtkit_desktop_scheme() == qtkit_scheme::light, "the running session's file first (LXQt)");
	qputenv("XDG_CURRENT_DESKTOP", "");
	check(qtkit_desktop_scheme() == qtkit_scheme::dark, "no session named: any file before the palette");
	QFile::remove(tde.trinity());
	QFile::remove(tde.lxqt());
	check(qtkit_desktop_scheme() == qtkit_scheme::light, "no file: the palette Qt gave, light here");
	qputenv("QTKIT_TEST_THEME", "dark");
	check(qtkit_desktop_scheme("QTKIT_TEST_THEME") == qtkit_scheme::dark, "the override first");
	check(qtkit_desktop_scheme() == qtkit_scheme::light, "an override not named is not read");
}

void test_theme_follows(QApplication &application)
{
	desktop tde("TDE");
	write(tde.trinity(), dark_kdeglobals);
	const QPalette light_palette = application.palette();

	qtkit_theme theme(application);
	int notices = 0;
	QObject::connect(&theme, &qtkit_theme::applied_changed, [&] { ++notices; });
	check(theme.applied() == qtkit_scheme::dark, "a dark desktop is applied dark");
	check(application.palette().color(QPalette::Window) ==
	          qtkit_dark_palette().color(QPalette::Window),
	      "the dark palette is on the application");
	check(application.palette().color(QPalette::Mid).lightness() <
	          application.palette().color(QPalette::WindowText).lightness(),
	      "the shading roles are dark too");
	check(application.palette().color(QPalette::Mid).lightness() <
	              application.palette().color(QPalette::Window).lightness() &&
	          application.palette().color(QPalette::Midlight).lightness() >
	              application.palette().color(QPalette::Window).lightness(),
	      "Mid below the window and Midlight above it, as the header says");

	theme.reapply();
	check(notices == 0, "nothing changed, nothing re-applied");

	// The trap: where the platform theme honours setColorScheme, Qt then
	// reports OUR answer as its hint, and without skipping it the desktop
	// going light would never be seen. Offscreen ignores the request, so
	// the trap is not exercised here; say so rather than pass silently.
	if (QGuiApplication::styleHints()->colorScheme() != Qt::ColorScheme::Dark)
		std::printf("note: this platform ignores setColorScheme; the "
		            "read-back guard is not exercised\n");
	write(tde.trinity(), light_kdeglobals);
	theme.reapply();
	check(theme.applied() == qtkit_scheme::light, "the desktop going light is followed");
	check(application.palette().color(QPalette::Window) ==
	          application.style()->standardPalette().color(QPalette::Window),
	      "light is the style's own palette, not ours");
	check(notices == 1, "one change, one notice");

	theme.set_choice(qtkit_choice::dark);
	check(theme.applied() == qtkit_scheme::dark, "chosen dark on a light desktop");
	theme.set_choice(qtkit_choice::system);
	check(theme.applied() == qtkit_scheme::light, "back to following the desktop");
	(void)light_palette;
}

// A fixed-size widget, so a size is a number the test chose.
QWidget *box(QWidget *host, int width, int height)
{
	QWidget *widget = new QWidget(host);
	widget->setFixedSize(width, height);
	return widget;
}

void test_flow_layout()
{
	QWidget host;
	auto *flow = new qtkit_flow_layout(&host, 0, 10, 10);
	QWidget *a = box(&host, 80, 20), *b = box(&host, 80, 20), *c = box(&host, 120, 30);
	flow->addWidget(a);
	flow->addWidget(b);
	flow->addWidget(c);
	check(flow->minimumSize().width() == 120, "the minimum is the widest item, not the row");
	check(flow->sizeHint() == QSize(300, 30), "the hint is the unwrapped row");
	check(flow->heightForWidth(300) == 30, "one line at the hint");
	check(flow->heightForWidth(299) == 60, "a pixel less wraps the last item");
	check(flow->heightForWidth(120) == 90, "the minimum: a line each");

	flow->setGeometry(QRect(0, 0, 200, 60));
	check(a->geometry() == QRect(0, 0, 80, 20) && b->geometry() == QRect(90, 0, 80, 20) &&
	          c->geometry() == QRect(0, 30, 120, 30),
	      "placed left to right, wrapped below the tallest of the line");

	b->hide();
	check(flow->sizeHint() == QSize(210, 30), "a hidden widget takes no room");
	flow->setGeometry(QRect(0, 0, 210, 30));
	check(c->geometry() == QRect(90, 0, 120, 30), "nor leaves a gap");
	b->show();

	// A plain widget's hint is its fixed size; one that may shrink needs a
	// hint of its own to be too wide.
	struct shrinkable : QWidget {
		using QWidget::QWidget;
		QSize sizeHint() const override { return QSize(120, 30); }
	};
	auto *wide = new shrinkable(&host);
	wide->setMinimumWidth(60);
	flow->addWidget(wide);
	flow->setGeometry(QRect(0, 0, 100, 400));
	check(wide->geometry().width() == 100, "a lone item too wide is given the line");
	flow->setGeometry(QRect(0, 0, 40, 400));
	check(wide->geometry().width() == 60, "but not below its own minimum");
	delete wide;

	QWidget outer;
	auto *rows = new qtkit_flow_layout(&outer, 0, 10, 10);
	{
		QWidget by_qt, by_us;
		QHBoxLayout *row = new QHBoxLayout(&by_qt);
		row->setContentsMargins(0, 0, 0, 0);
		qtkit_flow_layout *flowing = new qtkit_flow_layout(&by_us, 0, 6, 6);
		QList<QWidget *> theirs, ours;
		for (QLayout *layout : { static_cast<QLayout *>(row), static_cast<QLayout *>(flowing) }) {
			QPushButton *high = new QPushButton(QStringLiteral("high"));
			high->setFixedHeight(60);
			for (QWidget *each : QWidgetList{ new QLabel(QStringLiteral("Name")), new QLineEdit, new QCheckBox(QStringLiteral("on")), high }) {
				layout->addWidget(each);
				(layout == row ? theirs : ours) << each;
			}
		}
		by_qt.resize(by_qt.sizeHint());
		by_us.resize(by_us.sizeHint());
		by_qt.show();
		by_us.show();
		bool level = true;
		for (int at = 0; at < 4; ++at)
			level = level && theirs.at(at)->y() == ours.at(at)->y() && theirs.at(at)->height() == ours.at(at)->height();
		check(level && ours.at(1)->y() > 5, "a field, a label and a box stand in a line as a plain row has them");
	}
	QWidget *nested = new QWidget;
	auto *within = new qtkit_flow_layout(nested, 0, 10, 10);
	for (int i = 0; i < 5; ++i)
		within->addWidget(box(nested, 80, 20));
	rows->addWidget(nested);
	check(rows->sizeHint() == QSize(440, 20) && rows->heightForWidth(440) == 20, "a flow in a flow is one row with room");
	check(rows->heightForWidth(170) == 80, "and as tall as all its rows without");
	rows->setGeometry(QRect(0, 0, 170, 80));
	check(nested->geometry() == QRect(0, 0, 170, 80), "which it is given");

	host.setLayoutDirection(Qt::RightToLeft);
	flow->setGeometry(QRect(0, 0, 200, 60));
	check(a->geometry() == QRect(120, 0, 80, 20), "right to left mirrors");
}

// At the unwrapped width it lays out as a QHBoxLayout does, with the gap the
// style gives -- so a row moved onto it changes nothing on a wide window.
void test_flow_matches_a_row()
{
	QWidget flow_host, row_host;
	auto *flow = new qtkit_flow_layout(&flow_host, 0);
	auto *row = new QHBoxLayout(&row_host);
	row->setContentsMargins(0, 0, 0, 0);
	QList<QWidget *> in_flow, in_row;
	for (int width : {70, 50, 90}) {
		in_flow << box(&flow_host, width, 24);
		in_row << box(&row_host, width, 24);
		flow->addWidget(in_flow.last());
		row->addWidget(in_row.last());
	}
	check(flow->horizontal_spacing() >= 0, "the style's gap is a real number");
	check(flow->sizeHint() == row->sizeHint(), "the same hint as a row");
	const QRect natural(QPoint(0, 0), row->sizeHint());
	flow->setGeometry(natural);
	row->setGeometry(natural);
	bool same = true;
	for (int i = 0; i < in_flow.size(); ++i)
		same = same && in_flow[i]->geometry() == in_row[i]->geometry();
	check(same, "the same places as a row at the natural width");
}

void test_icon_theme_files()
{
	QTemporaryDir dir;
	const QString kde = dir.path() + "/kdeglobals", gtk = dir.path() + "/settings.ini";
	write(kde, "[General]\nTheme=dark-colours\n[Icons]\nTheme=crystalsvg\n");
	check(qtkit_icon_theme_from({kde}) == "crystalsvg", "kdeglobals: [Icons] Theme");
	write(kde, "[General]\nTheme=dark-colours\n");
	check(qtkit_icon_theme_from({kde}).isEmpty(), "kdeglobals: another section's Theme is the colours'");
	write(gtk, "[Settings]\ngtk-icon-theme-name=breeze-dark\n");
	check(qtkit_icon_theme_from({kde, gtk}) == "breeze-dark", "GTK's settings.ini, read whole");
	write(gtk, "gtk-icon-theme-name = \"Papirus\"\n");
	check(qtkit_icon_theme_from({gtk}) == "Papirus", "a gtkrc's quoted name");
	write(gtk, "[General]\nicon_theme=oxygen\n");
	check(qtkit_icon_theme_from({gtk}) == "oxygen", "lxqt.conf's icon_theme");
	write(kde, "[Icons]\nTheme=\n");
	check(qtkit_icon_theme_from({kde}).isEmpty(), "an empty name names nothing");
}

// An icon theme on disk; with `draws`, it carries an action icon.
void make_icon_theme(const QString &icons, const QString &name, bool draws)
{
	write(icons + "/" + name + "/index.theme",
	      "[Icon Theme]\nName=x\nDirectories=16x16/actions\n\n"
	      "[16x16/actions]\nSize=16\nType=Fixed\n");
	if (!draws)
		return;
	QImage image(16, 16, QImage::Format_ARGB32);
	image.fill(Qt::red);
	QDir().mkpath(icons + "/" + name + "/16x16/actions");
	check(image.save(icons + "/" + name + "/16x16/actions/document-open.png"), "an icon is written");
}

void test_icons_follow()
{
	desktop tde("TDE");
	const QString icons = tde.root.path() + "/data/icons";
	qputenv("XDG_DATA_DIRS", (tde.root.path() + "/data").toLocal8Bit());
	make_icon_theme(icons, "kitpad", true);
	make_icon_theme(icons, "kitpad-dark", true);
	make_icon_theme(icons, "symbolic", false);
	QIcon::setThemeName(QString());

	write(tde.trinity(), "[Icons]\nTheme=symbolic\n");
	check(qtkit_follow_desktop_icons() != "symbolic", "present is not usable: a theme with no action icon is passed over");
	check(QIcon::themeSearchPaths().contains(icons), "the XDG data directories are searched");

	QIcon::setThemeName(QString());
	write(tde.trinity(), "[Icons]\nTheme=kitpad\n");
	check(qtkit_follow_desktop_icons() == "kitpad", "the theme the desktop names, where it draws");
	check(!QIcon::fromTheme("document-open").isNull(), "  and an action icon then draws");

	write(tde.trinity(), "[Icons]\nTheme=symbolic\n");
	check(qtkit_follow_desktop_icons() == "kitpad", "a theme that already draws is kept");

	QIcon::setThemeName(QString());
	write(tde.trinity(), "[Icons]\nTheme=kitpad\n");
	check(qtkit_follow_desktop_icons(qtkit_scheme::dark) == "kitpad-dark", "a dark scheme takes the -dark variant");
	check(qtkit_follow_desktop_icons(qtkit_scheme::light) == "kitpad", "and a light one the plain, while it runs");
	check(qtkit_follow_desktop_icons(qtkit_scheme::dark) == "kitpad-dark" && qtkit_follow_desktop_icons() == "kitpad-dark",
	      "and back");
	QIcon::setThemeName(QStringLiteral("kitpad"));
	check(qtkit_follow_desktop_icons(qtkit_scheme::dark) == "kitpad", "and one that somebody else set stays");
	const QString lxqt = tde.root.path() + "/lxqt.conf";
	write(lxqt, "[General]\ntheme=frost\n");
	check(qtkit_icon_theme_from({ lxqt }).isEmpty(), "LXQt's panel theme is no icon theme");
	write(lxqt, "[General]\ntheme=frost\nicon_theme=oxygen\n");
	check(qtkit_icon_theme_from({ lxqt }) == "oxygen", "and the one after it is");
	qunsetenv("XDG_DATA_DIRS");
}

// Spin the event loop until `done` holds or `ms` have passed: QtDBus
// delivers calls and replies through it.
bool wait_until(const std::function<bool()> &done, int ms = 5000)
{
	QElapsedTimer clock;
	clock.start();
	while (!done() && clock.elapsed() < ms) {
		QEventLoop loop;
		QTimer::singleShot(10, &loop, &QEventLoop::quit);
		loop.exec();
	}
	return done();
}

// A bus of the suite's own, from raidcfgd's test_notifier: the session bus
// is somebody's desktop. What stops it: SIGTERM from the destructor, and
// PR_SET_PDEATHSIG for a suite that ends any other way. Its socket is in a
// temporary directory removed with it.
struct private_bus {
	QTemporaryDir dir;
	QProcess daemon;
	QString address;

	bool start()
	{
		if (!dir.isValid())
			return false;
		const QString config = dir.filePath(QStringLiteral("bus.conf"));
		QFile file(config);
		if (!file.open(QIODevice::WriteOnly))
			return false;
		file.write(QStringLiteral(
		               "<!DOCTYPE busconfig PUBLIC \"-//freedesktop//DTD D-Bus Bus "
		               "Configuration 1.0//EN\" \"http://www.freedesktop.org/standards/"
		               "dbus/1.0/busconfig.dtd\">\n<busconfig><type>session</type>"
		               "<listen>unix:dir=%1</listen><auth>EXTERNAL</auth>"
		               "<policy context=\"default\"><allow send_destination=\"*\"/>"
		               "<allow receive_sender=\"*\"/>"
		               "<allow own=\"*\"/></policy><servicedir>%1</servicedir></busconfig>\n")
		               .arg(dir.path())
		               .toUtf8());
		file.close();
		daemon.setChildProcessModifier([] { prctl(PR_SET_PDEATHSIG, SIGTERM); });
		daemon.setProcessChannelMode(QProcess::ForwardedErrorChannel);
		daemon.start(QStringLiteral("dbus-daemon"),
		             { QStringLiteral("--config-file=") + config, QStringLiteral("--nofork"),
		               QStringLiteral("--print-address") });
		if (!daemon.waitForStarted(5000))
			return false;
		QElapsedTimer clock;
		clock.start();
		while (!daemon.canReadLine() && clock.elapsed() < 5000)
			daemon.waitForReadyRead(200);
		address = QString::fromLatin1(daemon.readLine()).trimmed();
		return !address.isEmpty();
	}

	~private_bus()
	{
		if (daemon.state() == QProcess::NotRunning)
			return;
		daemon.terminate();
		if (!daemon.waitForFinished(3000)) {
			daemon.kill();
			daemon.waitForFinished(3000);
		}
	}
};

// The notification server, faked: every call kept as it arrived, read off
// the message so the wire's types are what is checked.
struct fake_server : QDBusVirtualObject {
	struct call {
		QString member;
		QVariantList arguments;
	};
	QStringList capabilities;
	QList<call> received;
	uint next_id = 40;
	// Replies held back, to put a second show behind an unanswered first.
	bool hold = false;
	QList<QDBusMessage> held;
	QDBusConnection *connection = nullptr;

	QString introspect(const QString &) const override { return QString(); }

	bool handleMessage(const QDBusMessage &message, const QDBusConnection &bus) override
	{
		if (message.type() != QDBusMessage::MethodCallMessage)
			return false;
		received.append({ message.member(), message.arguments() });
		if (message.member() == QLatin1String("GetCapabilities")) {
			bus.send(message.createReply(QVariant(capabilities)));
		} else if (message.member() == QLatin1String("Notify")) {
			const uint replaces = message.arguments().value(1).toUInt();
			const QDBusMessage reply =
			    message.createReply(QVariant::fromValue<uint>(replaces ? replaces : ++next_id));
			if (hold)
				held.append(reply);
			else
				bus.send(reply);
		} else {
			bus.send(message.createReply());
		}
		return true;
	}

	int count(const char *member) const
	{
		int n = 0;
		for (const call &c : received)
			n += c.member == QLatin1String(member);
		return n;
	}

	const call *last(const char *member) const
	{
		for (int i = int(received.size()) - 1; i >= 0; --i)
			if (received.at(i).member == QLatin1String(member))
				return &received.at(i);
		return nullptr;
	}
};

void test_notifier_without_bus()
{
	qputenv("DBUS_SESSION_BUS_ADDRESS", "");
	qtkit_desktop_notifier notifier(QStringLiteral("Test"), QStringLiteral("se.vibes.test"));
	QStringList asked;
	QObject::connect(&notifier, &qtkit_desktop_notifier::asked,
	                 [&](const QString &key, const QString &summary, const QStringList &) {
		asked << key + QLatin1Char('=') + summary;
	});
	QStringList acted;
	QObject::connect(&notifier, &qtkit_desktop_notifier::acted,
	                 [&](const QString &key, const QString &action) {
		acted << key + QLatin1Char('=') + action;
	});
	notifier.show(QStringLiteral("alarm"), QStringLiteral("Wake"), QStringLiteral("now"),
	              { QStringLiteral("default"), QStringLiteral("Open") });
	notifier.act(QStringLiteral("alarm"), QStringLiteral("default"));
	check(!notifier.on_bus(), "notifier: no bus named, none asked");
	check(asked == QStringList{ QStringLiteral("alarm=Wake") },
	      "notifier: a show with no bus is still observed");
	check(acted == QStringList{ QStringLiteral("alarm=default") },
	      "notifier: act() is driven without a server");
	check(notifier.live() == 0, "notifier: nothing is up with no bus");
	QStringList refused;
	QObject::connect(&notifier, &qtkit_desktop_notifier::refused, [&](const QString &key, const QString &) { refused << key; });
	QCoreApplication::processEvents();
	check(refused == QStringList{ QStringLiteral("alarm") }, "notifier: and whoever asked is told so");
}

// A desktop's portal that answers when it is told to.
struct slow_portal : QDBusVirtualObject {
	QList<QDBusMessage> asked;
	QString introspect(const QString &) const override { return QString(); }
	bool handleMessage(const QDBusMessage &message, const QDBusConnection &) override
	{
		asked.append(message);
		return true;
	}
};

// Last of all that would ask the session bus: it is the first one named.
void test_slow_portal(QApplication &application)
{
	private_bus bus;
	const bool started = bus.start();
	check(started, "a bus of its own for the portal");
	if (!started)
		return;
	desktop none("");
	qputenv("DBUS_SESSION_BUS_ADDRESS", bus.address.toLatin1());
	QDBusConnection side = QDBusConnection::connectToBus(bus.address, QStringLiteral("portal"));
	slow_portal portal;
	side.registerVirtualObject(QStringLiteral("/org/freedesktop/portal/desktop"), &portal);
	side.registerService(QStringLiteral("org.freedesktop.portal.Desktop"));
	{
		QElapsedTimer clock;
		clock.start();
		qtkit_theme theme(application);
		check(clock.elapsed() < 5000, "a portal that hangs does not hold the start for long");
		check(theme.applied() == qtkit_scheme::light, "which goes on with what else says");
		clock.start();
		theme.reapply();
		check(clock.elapsed() < 500, "nor is it waited for again");
		wait_until([&] { return portal.asked.size() >= 2; });
		check(portal.asked.size() == 2, "it was asked once more, beside the program");
		if (portal.asked.size() == 2)
			side.send(portal.asked.at(1).createReply(
			    QVariant::fromValue(QDBusVariant(QVariant::fromValue(QDBusVariant(uint(1)))))));
		check(wait_until([&] { return theme.applied() == qtkit_scheme::dark; }), "and its answer is taken as it comes");
		theme.set_choice(qtkit_choice::light);
	}
	QDBusConnection::disconnectFromBus(QStringLiteral("portal"));
	qputenv("DBUS_SESSION_BUS_ADDRESS", "");
}

// Told to stop, in a process of its own: "running" in exec(), "before" it, and
// where another handler was there first.
void of_its_own(int)
{
	_exit(3);
}

int stopped(QApplication &application, const QByteArray &how)
{
	if (how == "other")
		signal(SIGTERM, of_its_own);
	int times = 0;
	qtkit_on_stop_signals(how == "other" ? std::function<void(int)>([&](int) { times++; }) : nullptr);
	QTimer::singleShot(50, [] { raise(SIGTERM); });
	QTimer::singleShot(5000, [] { _exit(4); });
	if (how == "running")
		return application.exec();
	QEventLoop loop;
	if (how == "other")
		QTimer::singleShot(500, [&] { raise(times == 1 ? SIGTERM : SIGKILL); });
	loop.exec();
	return 5;
}

// What keeps things awake, faked: screen saver, portal, power manager and
// logind, every call kept as "member arguments".
struct fake_keeper : QDBusVirtualObject {
	QStringList received;
	QStringList deaf;       // the services that refuse
	bool hold = false;
	QList<QDBusMessage> held;
	QDBusConnection *connection = nullptr;

	QString introspect(const QString &) const override { return QString(); }
	void answer(const QDBusMessage &message)
	{
		if (message.member() != QLatin1String("Inhibit")) {
			connection->send(message.createReply());
		} else if (message.interface().contains(QLatin1String("portal"))) {
			connection->send(message.createReply(
			    QVariant::fromValue(QDBusObjectPath(QStringLiteral("/org/freedesktop/portal/desktop/request/1")))));
		} else if (message.interface().contains(QLatin1String("login1"))) {
			int ends[2];
			check(pipe(ends) == 0, "a pipe for logind's lock");
			connection->send(message.createReply(QVariant::fromValue(QDBusUnixFileDescriptor(ends[1]))));
			close(ends[1]);
			lock = ends[0];
		} else {
			connection->send(message.createReply(QVariant(77u)));
		}
	}
	bool handleMessage(const QDBusMessage &message, const QDBusConnection &) override
	{
		QStringList said{ message.interface().section(QLatin1Char('.'), 2), message.member() };
		for (const QVariant &argument : message.arguments())
			if (argument.canConvert<QString>())
				said << argument.toString();
		received << said.join(QLatin1Char(' '));
		for (const QString &each : std::as_const(deaf))
			if (message.interface().contains(each)) {
				connection->send(message.createErrorReply(QDBusError::AccessDenied, QStringLiteral("no")));
				return true;
			}
		if (hold)
			held << message;
		else
			answer(message);
		return true;
	}
	// Whether somebody has logind's lock still: its other end is at its end
	// once nobody has.
	bool locked() const
	{
		pollfd end = { lock, POLLIN, 0 };
		return lock >= 0 && poll(&end, 1, 0) == 0;
	}
	int lock = -1;
};

void test_awake()
{
	private_bus bus;
	if (!bus.start()) {
		std::printf("note: no private dbus-daemon could start; staying awake went unchecked\n");
		return;
	}
	QDBusConnection server = QDBusConnection::connectToBus(bus.address, QStringLiteral("qtkit-keeper"));
	const QString asking = QStringLiteral("qtkit-awake");
	QDBusConnection::connectToBus(bus.address, asking);
	fake_keeper fake;
	fake.connection = &server;
	bool there = true;
	for (const char *service : { "org.freedesktop.ScreenSaver", "org.freedesktop.portal.Desktop",
	                             "org.freedesktop.PowerManagement", "org.freedesktop.login1" })
		there = there && server.registerService(QLatin1String(service));
	check(there && server.registerVirtualObject(QStringLiteral("/org/freedesktop"), &fake, QDBusConnection::SubPath),
	      "awake: the fakes take their names");
	const auto said = [&](const char *what) {
		return wait_until([&] { return fake.received.filter(QLatin1String(what)).size() > 0; });
	};
	{
		qtkit_awake screen(qtkit_awake::what::screen);
		screen.ask_buses(asking, asking);
		screen.set(true, QStringLiteral("a film"));
		screen.set(true, QStringLiteral("a film"));
		check(said("ScreenSaver Inhibit") && fake.received.constLast().endsWith(QLatin1String(" a film")) &&
		          fake.received.size() == 1,
		      "the screen saver is asked once, and told what for");
		QTest::qWait(50);
		screen.set(false);
		check(said("ScreenSaver UnInhibit 77") && fake.received.size() == 2, "and let go of by its number");
		fake.received.clear();
		fake.hold = true;
		screen.set(true);
		check(wait_until([&] { return fake.held.size() == 1; }), "an answer is slow");
		screen.set(false);
		fake.answer(fake.held.takeFirst());
		fake.hold = false;
		check(said("UnInhibit 77"), "one that comes when it is no more wanted is given back");
		QTest::qWait(50);
		fake.received.clear();
		const QString service = QStringLiteral("org.freedesktop.ScreenSaver");
		screen.set(true, QStringLiteral("the rest of it"));
		check(said("ScreenSaver Inhibit"), "on again");
		QTest::qWait(50);
		server.unregisterService(service);
		QTest::qWait(50);
		fake.received.clear();
		server.registerService(service);
		check(said("ScreenSaver Inhibit") && fake.received.constLast().endsWith(QLatin1String(" the rest of it")),
		      "a screen saver that started again is asked again");
		QTest::qWait(50);
		server.unregisterService(service);
		QTest::qWait(50);
		fake.received.clear();
		screen.set(false);
		QTest::qWait(50);
		check(fake.received.filter(QStringLiteral("UnInhibit")).isEmpty(),
		      "and one that has gone is given nothing back");
		server.registerService(service);
		QTest::qWait(50);
		check(fake.received.isEmpty(), "nor asked once it is no more wanted");
		fake.deaf << QStringLiteral("ScreenSaver");
		screen.set(true);
		check(said("portal.Inhibit Inhibit"), "a desktop with no screen saver has its portal asked");
		QTest::qWait(50);
	}
	check(said("portal.Request Close"), "which is let go of with what asked");
	fake.received.clear();
	check(!qtkit_open_android_page(qtkit_android_page::this_program) &&
	          qtkit_android_allows(qtkit_android_page::notifications) && qtkit_ends_since(QDateTime()).isEmpty(),
	      "a computer has no page of Android's, and forbids nothing by one");
	qtkit_awake computer(qtkit_awake::what::computer);
	computer.ask_buses(asking, asking);
	computer.set(true, QStringLiteral("a copy"));
	check(said("PowerManagement.Inhibit Inhibit") && said("login1.Manager Inhibit sleep:idle") &&
	          fake.received.filter(QStringLiteral("ScreenSaver")).isEmpty(),
	      "the computer is kept by those who put it to sleep, and the screen is not");
	QTest::qWait(100);
	check(fake.locked(), "logind's lock is held");
	computer.set(false);
	check(said("UnInhibit 77") && wait_until([&] { return !fake.locked(); }), "until it is no more wanted");
	close(fake.lock);
	QDBusConnection::disconnectFromBus(asking);
	QDBusConnection::disconnectFromBus(QStringLiteral("qtkit-keeper"));
}

void test_stop_signals()
{
	struct sigaction ignored, before[3], now;
	const int numbers[] = { SIGTERM, SIGINT, SIGHUP };
	for (int at = 0; at < 3; ++at)
		sigaction(numbers[at], nullptr, &before[at]);
	signal(SIGHUP, SIG_IGN);
	int told = 0, times = 0;
	check(qtkit_on_stop_signals([&](int number) { told = number; ++times; }) && !qtkit_on_stop_signals(),
	      "stop signals are followed, once");
	sigaction(SIGHUP, nullptr, &ignored);
	check(ignored.sa_handler == SIG_IGN, "one that was ignored stays so");
	raise(SIGTERM);
	check(times == 0, "nothing is done in the handler");
	check(wait_until([&] { return times > 0; }) && told == SIGTERM && times == 1, "but by the event loop");
	bool as_before = true;
	for (const int number : { SIGTERM, SIGINT }) {
		sigaction(number, nullptr, &now);
		as_before = as_before && now.sa_handler == SIG_DFL;
	}
	check(as_before, "and another, of either kind, ends a program that hangs");
	const auto apart = [](const char *how) {
		QProcess program;
		program.setProcessChannelMode(QProcess::ForwardedChannels);
		program.start(QCoreApplication::applicationFilePath(), { QStringLiteral("--stopped"), QString::fromLatin1(how) });
		check(program.waitForFinished(20000), "a program told to stop ends");
		return program.exitStatus() == QProcess::CrashExit ? 1000 + program.exitCode() : program.exitCode();
	};
	check(apart("running") == 0, "quit in order where it runs");
	check(apart("before") == 1000 + SIGTERM, "and as ever where it waits in a loop of its own before exec()");
	check(apart("other") == 3, "a handler of the program's own from before is there for the second");
	for (int at = 0; at < 3; ++at)
		sigaction(numbers[at], &before[at], nullptr);
}

void test_notifier_on_a_bus()
{
	private_bus bus;
	if (!bus.start()) {
		std::printf("note: no private dbus-daemon could start; the notifier's "
		            "calls went unchecked\n");
		return;
	}
	const QString service = QStringLiteral("org.freedesktop.Notifications");
	QDBusConnection server_side =
	    QDBusConnection::connectToBus(bus.address, QStringLiteral("qtkit-test-server"));
	fake_server fake;
	fake.capabilities = { QStringLiteral("actions"), QStringLiteral("body") };
	check(server_side.registerService(service) &&
	          server_side.registerVirtualObject(QStringLiteral("/org/freedesktop/Notifications"),
	                                            &fake),
	      "notifier: the fake server takes the name on a private bus");

	{
		qtkit_desktop_notifier notifier(QStringLiteral("Test"), QStringLiteral("se.vibes.test"),
		                                bus.address);
		QStringList acted;
		QObject::connect(&notifier, &qtkit_desktop_notifier::acted,
		                 [&](const QString &key, const QString &action) {
			acted << key + QLatin1Char('=') + action;
		});
		check(notifier.on_bus(), "notifier: on the bus it was given");
		int told = 0;
		QObject::connect(&notifier, &qtkit_notifier::delivered, [&] { ++told; });

		qtkit_notification first;
		first.summary = QStringLiteral("Anna");
		first.body = QStringLiteral("a < b & c");
		first.actions = QStringList{ QStringLiteral("default"), QStringLiteral("Open") };
		first.category = QStringLiteral("im.received");
		first.urgency = 2;
		first.picture = QImage(3, 2, QImage::Format_RGB32);
		first.picture.fill(QColor(200, 30, 10));
		notifier.show(QStringLiteral("anna"), first);
		check(wait_until([&] { return notifier.live() == 1; }), "notifier: one is up");
		check(notifier.capabilities_known() &&
		          fake.received.value(0).member == QLatin1String("GetCapabilities"),
		      "notifier: the capabilities are asked before the first Notify");
		const fake_server::call *call = fake.last("Notify");
		const QVariantList a = call ? call->arguments : QVariantList();
		check(notifier.served() == qtkit_desktop_notifier::server::running &&
		          notifier.may() == qtkit_notifier::permission::allowed,
		      "notifier: a server that runs is known to");
		check(a.size() == 8, "notifier: Notify has its eight arguments");
		if (a.size() == 8) {
			const QVariantMap hints = qdbus_cast<QVariantMap>(a.at(6));
			const QDBusArgument sent = hints.value(QStringLiteral("image-data")).value<QDBusArgument>();
			check(sent.currentSignature() == QLatin1String("(iiibiiay)"), "notifier: a picture goes as the struct it is");
			if (sent.currentSignature() == QLatin1String("(iiibiiay)")) {
				int wide = 0, high = 0, row = 0, bits = 0, samples = 0;
				bool alpha = false;
				QByteArray pixels;
				sent.beginStructure();
				sent >> wide >> high >> row >> alpha >> bits >> samples >> pixels;
				sent.endStructure();
				check(wide == 3 && high == 2 && row == 12 && alpha && bits == 8 && samples == 4 && pixels.size() == 24 &&
				          pixels.startsWith(QByteArray::fromHex("c81e0aff")),
				      "notifier: with its pixels, red first");
			}
			check(a.at(0).toString() == QLatin1String("Test") && a.at(1).toUInt() == 0 &&
			          a.at(2).toString() == QLatin1String("se.vibes.test") &&
			          a.at(3).toString() == QLatin1String("Anna"),
			      "notifier: app name, nothing replaced, icon and summary");
			check(a.at(4).toString() == QLatin1String("a < b & c"),
			      "notifier: the body unescaped for a server without body-markup");
			check(qdbus_cast<QStringList>(a.at(5)) == first.actions,
			      "notifier: the caller's actions");
			check(hints.value(QStringLiteral("desktop-entry")).toString() ==
			              QLatin1String("se.vibes.test") &&
			          hints.value(QStringLiteral("category")).toString() ==
			              QLatin1String("im.received"),
			      "notifier: the desktop entry and the category as hints");
			check(hints.value(QStringLiteral("urgency")).userType() == QMetaType::UChar &&
			          hints.value(QStringLiteral("urgency")).toInt() == 2,
			      "notifier: urgency as the byte the specification names");
			check(a.at(7).toInt() == -1, "notifier: the server's own timeout");
		}

		// The same key again replaces the one up.
		notifier.show(QStringLiteral("anna"), QStringLiteral("Anna"), QStringLiteral("two"));
		check(wait_until([&] { return fake.count("Notify") == 2; }) &&
		          fake.last("Notify")->arguments.value(1).toUInt() == 41,
		      "notifier: a second show for a key replaces the first");

		// Two shows before the first is answered: the second waits for the id.
		fake.hold = true;
		notifier.show(QStringLiteral("bo"), QStringLiteral("Bo"), QStringLiteral("one"));
		notifier.show(QStringLiteral("bo"), QStringLiteral("Bo"), QStringLiteral("two"));
		wait_until([&] { return fake.held.size() == 1; });
		wait_until([] { return false; }, 100);
		check(fake.count("Notify") == 3, "notifier: the second show waits for the first");
		fake.hold = false;
		for (const QDBusMessage &reply : std::exchange(fake.held, {}))
			server_side.send(reply);
		check(wait_until([&] { return fake.count("Notify") == 4; }) &&
		          fake.last("Notify")->arguments.value(1).toUInt() == 42 &&
		          fake.last("Notify")->arguments.value(4).toString() == QLatin1String("two"),
		      "notifier: and then replaces it, not stacked beside it");
		// Up since the first answer; the second is waited for by itself, or what is
		// shown next takes the place of what is still to be sent.
		check(wait_until([&] { return told == 4; }) && notifier.live() == 2, "notifier: two keys, two up");

		// One shown as another of its key is told of, with a third waiting.
		fake.hold = true;
		notifier.show(QStringLiteral("bo"), QStringLiteral("Bo"), QStringLiteral("three"));
		notifier.show(QStringLiteral("bo"), QStringLiteral("Bo"), QStringLiteral("four"));
		wait_until([&] { return fake.held.size() == 1; });
		fake.hold = false;
		const auto once = std::make_shared<QMetaObject::Connection>();
		*once = QObject::connect(&notifier, &qtkit_notifier::delivered, [&, once] {
			QObject::disconnect(*once);
			notifier.show(QStringLiteral("bo"), QStringLiteral("Bo"), QStringLiteral("five"));
		});
		for (const QDBusMessage &reply : std::exchange(fake.held, {}))
			server_side.send(reply);
		check(wait_until([&] { return fake.count("Notify") == 7; }) &&
		          fake.last("Notify")->arguments.value(4).toString() == QLatin1String("five"),
		      "notifier: the newest is the last to be shown");

		// Signals are broadcast: only this object's ids act.
		auto signal = [&](const char *member, const QVariantList &arguments) {
			QDBusMessage message = QDBusMessage::createSignal(
			    QStringLiteral("/org/freedesktop/Notifications"), service,
			    QString::fromLatin1(member));
			message.setArguments(arguments);
			server_side.send(message);
		};
		signal("ActionInvoked", { QVariant::fromValue<uint>(99), QStringLiteral("default") });
		signal("ActionInvoked", { QVariant::fromValue<uint>(41), QStringLiteral("default") });
		check(wait_until([&] { return !acted.isEmpty(); }) &&
		          acted == QStringList{ QStringLiteral("anna=default") },
		      "notifier: an action on our id acts, another's is ignored");
		QStringList closed;
		QObject::connect(&notifier, &qtkit_notifier::closed, [&](const QString &key) { closed << key; });
		signal("NotificationClosed", { QVariant::fromValue<uint>(42), QVariant::fromValue<uint>(2) });
		check(wait_until([&] { return notifier.live() == 1; }) && closed == QStringList{ QStringLiteral("bo") },
		      "notifier: one the server closed is no longer up, and told");

		notifier.withdraw(QStringLiteral("anna"));
		check(wait_until([&] { return fake.count("CloseNotification") == 1; }) &&
		          fake.last("CloseNotification")->arguments.value(0).toUInt() == 41 &&
		          notifier.live() == 0,
		      "notifier: withdraw closes the key's notification");
	}

	{
		fake.capabilities << QStringLiteral("body-markup");
		qtkit_desktop_notifier notifier(QStringLiteral("Test"), QString(), bus.address);
		notifier.show(QStringLiteral("k"), QStringLiteral("s"), QStringLiteral("a < b"));
		check(wait_until([&] { return notifier.live() == 1; }) &&
		          fake.last("Notify")->arguments.value(4).toString() == QLatin1String("a &lt; b"),
		      "notifier: the body escaped for a server that reads markup");
		notifier.show(QStringLiteral("j"), QStringLiteral("s"), QStringLiteral("b"));
		wait_until([&] { return notifier.live() == 2; });
		const int closes = fake.count("CloseNotification");
		notifier.withdraw_all();
		check(wait_until([&] { return fake.count("CloseNotification") == closes + 2; }) &&
		          notifier.live() == 0,
		      "notifier: withdraw_all closes every one");
	}

	{
		// As at a login: the program first, and then the server; and that one
		// ends, and another comes, which counts from the start again.
		server_side.unregisterService(service);
		qtkit_desktop_notifier notifier(QStringLiteral("Test"), QString(), bus.address);
		wait_until([&] { return notifier.capabilities_known(); });
		check(notifier.capabilities().isEmpty(), "notifier: with no server nothing is known of it");
		server_side.registerService(service);
		check(wait_until([&] { return notifier.capabilities().contains(QStringLiteral("body-markup")); }),
		      "notifier: one that comes later is asked what it can do");
		notifier.show(QStringLiteral("k"), QStringLiteral("s"), QStringLiteral("a < b"));
		check(wait_until([&] { return notifier.live() == 1; }) &&
		          fake.last("Notify")->arguments.value(4).toString() == QLatin1String("a &lt; b"),
		      "notifier: and is given what it reads as markup escaped");
		QStringList closed;
		QObject::connect(&notifier, &qtkit_notifier::closed, [&](const QString &key) { closed << key; });
		server_side.unregisterService(service);
		check(wait_until([&] { return notifier.live() == 0; }) && closed == QStringList{ QStringLiteral("k") },
		      "notifier: what was up went with its server, and is told");
		server_side.registerService(service);
		wait_until([&] { return notifier.capabilities_known(); });
		notifier.show(QStringLiteral("k"), QStringLiteral("s"), QStringLiteral("b"));
		check(wait_until([&] { return notifier.live() == 1; }) && fake.last("Notify")->arguments.value(1).toUInt() == 0,
		      "notifier: the next server is not told an id of the last one's, by now another program's");
	}

	{
		// Nobody owns the name: refused through the event loop, not waited on.
		server_side.unregisterService(service);
		qtkit_desktop_notifier notifier(QStringLiteral("Test"), QString(), bus.address);
		QString why;
		check(notifier.served(&why) == qtkit_desktop_notifier::server::none && !why.isEmpty() &&
		          notifier.may() == qtkit_notifier::permission::none,
		      "notifier: a bus alone shows nobody anything, and it says what is missing");
		write(bus.dir.filePath(QStringLiteral("notify.service")),
		      "[D-BUS Service]\nName=org.freedesktop.Notifications\nExec=/bin/true\n");
		server_side.call(QDBusMessage::createMethodCall(
		    QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
		    QStringLiteral("org.freedesktop.DBus"), QStringLiteral("ReloadConfig")));
		check(notifier.served(&why) == qtkit_desktop_notifier::server::starts && why.isEmpty() &&
		          notifier.may() == qtkit_notifier::permission::allowed,
		      "notifier: one the bus can start is one there is");
		QFile::remove(bus.dir.filePath(QStringLiteral("notify.service")));
		server_side.call(QDBusMessage::createMethodCall(
		    QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
		    QStringLiteral("org.freedesktop.DBus"), QStringLiteral("ReloadConfig")));
		why.clear();
		QObject::connect(&notifier, &qtkit_desktop_notifier::refused,
		                 [&](const QString &, const QString &said) { why = said; });
		QElapsedTimer clock;
		clock.start();
		notifier.show(QStringLiteral("k"), QStringLiteral("s"), QStringLiteral("b"));
		check(clock.elapsed() < 1000, "notifier: show returns at once with no server");
		check(wait_until([&] { return !why.isEmpty(); }) && notifier.live() == 0,
		      "notifier: with no server the show is refused, and says why");
	}
	QDBusConnection::disconnectFromBus(QStringLiteral("qtkit-test-server"));
}

void test_choice_names()
{
	check(qtkit_choice_from_name(" Dark ") == qtkit_choice::dark, "a choice read leniently");
	check(qtkit_choice_from_name("purple") == qtkit_choice::system, "an unknown word is system");
	check(qtkit_choice_name(qtkit_choice::system) == "system", "system by name");
}

// Qt's platform for no display takes its screens from a file.
void test_two_screens()
{
	QTemporaryFile screens;
	check(screens.open(), "a file of two screens can be written");
	screens.write(R"({ "screens": [
		{ "name": "desk", "x": 0, "y": 0, "width": 1000, "height": 700, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1 },
		{ "name": "room", "x": 1000, "y": 0, "width": 1280, "height": 720, "logicalDpi": 96, "logicalBaseDpi": 96, "dpr": 1 } ] })");
	screens.close();
	check(QProcess::execute(QCoreApplication::applicationFilePath(),
	                        { QStringLiteral("-platform"), QStringLiteral("offscreen:configfile=") + screens.fileName(),
	                          QStringLiteral("--screens") }) == 0, "full screen, with two screens");
}

}

int main(int argc, char **argv)
{
	// Before the application exists, so no platform theme answers for the
	// desktop under test.
	qputenv("QT_QPA_PLATFORMTHEME", "");
	// The upgraded one is asked it first.
	if (argc == 2 && std::strcmp(argv[1], "--version") == 0)
		return 0;
	QApplication application(argc, argv);
	if (application.arguments().value(1) == QLatin1String("--upgraded"))
		return upgraded(application);
	if (application.arguments().value(1) == QLatin1String("--stopped"))
		return stopped(application, application.arguments().value(2).toLatin1());
	if (application.arguments().contains(QLatin1String("--start"))) {
		test_start(application);
		std::printf("%d check(s) of one call, %d failure(s)\n", checks_made(), checks_failed());
		return checks_failed() == 0 && checks_made() > 0 ? 0 : 1;
	}
	if (application.arguments().contains(QLatin1String("--screens"))) {
		test_full_screen();
		std::printf("%d check(s) of two screens, %d failure(s)\n", checks_made(), checks_failed());
		return checks_failed() == 0 && checks_made() > 0 ? 0 : 1;
	}
	// By itself, while it is worked on: it waits for true time throughout.
	if (application.arguments().contains(QLatin1String("--finger"))) {
		test_finger();
		std::printf("%d check(s) of fingers, %d failure(s)\n", checks_made(), checks_failed());
		return checks_failed() == 0 && checks_made() > 0 ? 0 : 1;
	}
	test_scheme_of();
	test_files();
	test_portal_gate();
	test_order();
	test_theme_follows(application);
	test_icon_theme_files();
	test_icons_follow();
	test_choice_names();
	test_flow_layout();
	test_flow_matches_a_row();
	test_notifier_without_bus();
	test_notifier_on_a_bus();
	test_android_notifier();
	test_awake();
	test_stop_signals();
	test_style(application);
	test_labels();
	test_wheel();
	test_list();
	test_fit();
	test_two_screens();
	test_field();
	test_finger();
	test_opened();
	test_page();
	test_back(application);
	test_sheet(application);
	test_instance();
	test_upgrade();
	test_start_apart();
	test_text(application);
	test_plain(application);
	test_slow_portal(application);
	std::printf("%d check(s), %d failure(s)\n", checks_made(), checks_failed());
	return checks_failed() == 0 && checks_made() > 0 ? 0 : 1;
}
