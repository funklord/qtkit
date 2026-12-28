// qtkit_icons.cpp -- see include/qtkit/qtkit_icons.h.

#include "qtkit/qtkit_icons.h"

#include <QDir>
#include <QFile>
#include <QIcon>
#include <QLoggingCategory>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTextStream>

namespace {

Q_LOGGING_CATEGORY(icons_log, "qtkit.icons", QtInfoMsg)

QString home_or(const char *variable, const QString &fallback)
{
	const QString set = qEnvironmentVariable(variable);
	return set.isEmpty() ? fallback : set;
}

// Can the theme draw what a toolbar asks for? `hicolor` cannot, and Qt
// reports it rather than an empty name when nothing is set -- so a guard on
// the name alone keeps a theme that draws nothing (hydra lost an hour to it).
bool theme_draws()
{
	if (QIcon::themeName().isEmpty())
		return false;
	const QIcon probe = QIcon::fromTheme(QStringLiteral("document-open"));
	return !probe.isNull() && !probe.availableSizes().isEmpty();
}

// The one set here, which is the only one changed again.
QString chosen;

// Every XDG data directory's icons, which a Qt with no platform theme does
// not all search, TDE's own tree, and the per-user one that predates XDG.
void seed_search_paths()
{
	QStringList paths = QIcon::themeSearchPaths();
	QStringList more = QStandardPaths::locateAll(QStandardPaths::GenericDataLocation,
	                                             QStringLiteral("icons"),
	                                             QStandardPaths::LocateDirectory);
	more << QStringLiteral("/opt/trinity/share/icons")
	     << QDir::homePath() + QStringLiteral("/.icons");
	for (const QString &dir : more)
		if (!paths.contains(dir) && QFile::exists(dir))
			paths << dir;
	if (paths != QIcon::themeSearchPaths())
		QIcon::setThemeSearchPaths(paths);
}

bool installed(const QString &theme)
{
	for (const QString &dir : QIcon::themeSearchPaths())
		if (QFile::exists(dir + QLatin1Char('/') + theme + QStringLiteral("/index.theme")))
			return true;
	return false;
}

// `breeze` and `breeze-dark` are one set of icons drawn for opposite
// backgrounds; the one for the scheme in use, where it is installed (hydra).
QString variant_for(const QString &theme, qtkit_scheme scheme)
{
	if (scheme == qtkit_scheme::unknown)
		return theme;
	const bool want_dark = scheme == qtkit_scheme::dark;
	const bool is_dark = theme.endsWith(QLatin1String("-dark"));
	if (want_dark == is_dark)
		return theme;
	const QString other = want_dark ? theme + QStringLiteral("-dark") : theme.chopped(5);
	return installed(other) ? other : theme;
}

}  // namespace

QString qtkit_icon_theme_from(const QStringList &paths)
{
	static const QRegularExpression line_re(
	    QStringLiteral("^\\s*(?:gtk-icon-theme-name|icon_theme)\\s*=\\s*\"?([^\"\\r\\n]*?)\"?\\s*$"),
	    QRegularExpression::CaseInsensitiveOption);
	static const QRegularExpression kde_re(QStringLiteral("^\\s*Theme\\s*=\\s*\"?([^\"\\r\\n]*?)\"?\\s*$"),
	                                       QRegularExpression::CaseInsensitiveOption);
	for (const QString &path : paths) {
		QFile file(path);
		if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
			continue;
		QTextStream in(&file);
		// Sections matter in a kdeglobals alone, where [General] Theme= is
		// the colour scheme. GTK's settings.ini puts everything under
		// [Settings] and lxqt.conf under [General]: gating those on [Icons]
		// skipped the whole file in hydra's first version.
		const bool sectioned = path.endsWith(QLatin1String("kdeglobals"));
		bool in_icons = !sectioned;
		while (!in.atEnd()) {
			const QString line = in.readLine();
			const QString trimmed = line.trimmed();
			if (sectioned && trimmed.startsWith(QLatin1Char('['))) {
				in_icons = trimmed.compare(QLatin1String("[Icons]"), Qt::CaseInsensitive) == 0;
				continue;
			}
			if (!in_icons)
				continue;
			// LXQt's own theme= is that of its panel.
			const QRegularExpressionMatch match = (sectioned ? kde_re : line_re).match(line);
			if (match.hasMatch() && !match.captured(1).trimmed().isEmpty())
				return match.captured(1).trimmed();
		}
	}
	return QString();
}

QString qtkit_desktop_icon_theme()
{
	const QString home = QDir::homePath();
	const QString config = home_or("XDG_CONFIG_HOME", home + QStringLiteral("/.config"));
	const QString trinity = home_or("TDEHOME", home + QStringLiteral("/.trinity"))
	                        + QStringLiteral("/share/config/kdeglobals");
	const QString kde3 = home_or("KDEHOME", home + QStringLiteral("/.kde"))
	                     + QStringLiteral("/share/config/kdeglobals");
	const QString kde = config + QStringLiteral("/kdeglobals");
	const QString lxqt = config + QStringLiteral("/lxqt/lxqt.conf");
	const QStringList gtk = { config + QStringLiteral("/gtk-4.0/settings.ini"),
		                  config + QStringLiteral("/gtk-3.0/settings.ini"),
		                  home + QStringLiteral("/.gtkrc-2.0") };

	// The running session's files first, as qtkit_theme.cpp reads the
	// colours: an old file of another desktop installed beside it says
	// nothing here.
	const QString desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP").toUpper();
	QStringList session;
	if (desktop.contains(QLatin1String("TDE")))
		session << trinity;
	if (desktop.contains(QLatin1String("KDE")))
		session << kde << kde3;
	if (desktop.contains(QLatin1String("LXQT")))
		session << lxqt;
	if (desktop.contains(QLatin1String("GNOME")) || desktop.contains(QLatin1String("XFCE")) ||
	    desktop.contains(QLatin1String("MATE")) || desktop.contains(QLatin1String("CINNAMON")))
		session << gtk;
	const QString named = qtkit_icon_theme_from(session);
	if (!named.isEmpty())
		return named;
	return qtkit_icon_theme_from(QStringList{ trinity, kde, kde3, lxqt } + gtk);
}

QString qtkit_follow_desktop_icons(qtkit_scheme scheme)
{
	// First, or nothing below can see the themes on disk.
	seed_search_paths();
	if (theme_draws()) {
		const QString now = QIcon::themeName();
		const QString other = now == chosen ? variant_for(now, scheme) : now;
		if (other != now) {
			QIcon::setThemeName(other);
			if (!theme_draws())
				QIcon::setThemeName(now);
			chosen = QIcon::themeName();
			qCDebug(icons_log, "the icons of \"%s\" now, for the other scheme", qPrintable(chosen));
		}
		return QIcon::themeName();
	}
	// So a theme that inherits still resolves what it does not carry; set
	// before probing, since a candidate's answer depends on it.
	QIcon::setFallbackThemeName(QStringLiteral("hicolor"));
	QStringList tried;
	for (const QString &candidate : { qtkit_desktop_icon_theme(), QStringLiteral("crystalsvg"),
	                                  QStringLiteral("breeze"), QStringLiteral("oxygen") }) {
		if (candidate.isEmpty() || tried.contains(candidate) || !installed(candidate))
			continue;
		tried << candidate;
		const QString theme = variant_for(candidate, scheme);
		QIcon::setThemeName(theme);
		if (theme_draws()) {
			chosen = theme;
			return theme;
		}
	}
	// A name that draws nothing is worse than none: the next thing to ask
	// themeName() would believe it.
	QIcon::setThemeName(QString());
	// And again: with no name set Qt drops the search paths given it, and a
	// program's own icon, installed beside hicolor, would not be found.
	seed_search_paths();
	return QString();
}
