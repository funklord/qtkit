// qtkit_login_start.cpp -- see include/qtkit/qtkit_login_start.h.

#include "qtkit/qtkit_login_start.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

Q_LOGGING_CATEGORY(login_log, "qtkit.login_start", QtInfoMsg)

// Text in a desktop entry: a line of its own, in which a backslash begins an
// escape.
QString escaped(QString text)
{
	text.replace(QLatin1Char('\\'), QLatin1String("\\\\"));
	text.replace(QLatin1Char('\n'), QLatin1String("\\n"));
	text.replace(QLatin1Char('\t'), QLatin1String("\\t"));
	text.replace(QLatin1Char('\r'), QLatin1String("\\r"));
	return text;
}

// By the name a person would type, where that is this very program.
QString own_program()
{
	const QFileInfo self(QCoreApplication::applicationFilePath());
	const QString found = QStandardPaths::findExecutable(self.fileName());
	return !found.isEmpty() && QFileInfo(found).canonicalFilePath() == self.canonicalFilePath()
	           ? self.fileName()
	           : self.filePath();
}

}

QString qtkit_exec_argument(const QString &argument)
{
	// Three rules, and the reader undoes them from the last: a percent begins
	// a field code, such as %f for a file, inside quotes as well; some
	// characters stand only in double quotes, four of them behind a
	// backslash; and the whole is text in a desktop entry.
	QString value = argument;
	value.replace(QLatin1Char('%'), QLatin1String("%%"));
	static const QLatin1String reserved(" \t\n\r\"'\\><~|&;$*?#()`");
	bool plain = !value.isEmpty();
	QString quoted;
	for (const QChar c : std::as_const(value)) {
		plain = plain && !reserved.contains(c);
		if (c == QLatin1Char('"') || c == QLatin1Char('`') || c == QLatin1Char('$') || c == QLatin1Char('\\'))
			quoted += QLatin1Char('\\');
		quoted += c;
	}
	return plain ? value : escaped(QLatin1Char('"') + quoted + QLatin1Char('"'));
}

QString qtkit_login_start_path(const QString &id)
{
	return QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + QStringLiteral("/autostart/") +
	       id + QStringLiteral(".desktop");
}

bool qtkit_login_start_answered(const QString &id)
{
	return QFileInfo::exists(qtkit_login_start_path(id));
}

bool qtkit_starts_with_login(const QString &id)
{
	QFile file(qtkit_login_start_path(id));
	if (!file.open(QIODevice::ReadOnly) || file.size() > 1024 * 1024)
		return false;
	bool entry = false, starts = false;
	for (const QByteArray &line : file.readAll().split('\n')) {
		const QByteArray said = line.trimmed();
		if (said.startsWith('[')) {
			entry = said == "[Desktop Entry]";
			continue;
		}
		const qsizetype equals = said.indexOf('=');
		if (!entry || equals < 0)
			continue;
		const QByteArray key = said.left(equals).trimmed(), value = said.mid(equals + 1).trimmed();
		if (key == "Exec")
			starts = true;
		// The specification's way to turn one off, and GNOME's.
		if ((key == "Hidden" && value == "true") || (key == "X-GNOME-Autostart-enabled" && value == "false"))
			return false;
	}
	return starts;
}

bool qtkit_start_with_login(const qtkit_login_entry &entry, bool on, QString *why)
{
	const QString path = qtkit_login_start_path(entry.id);
	const auto failed = [&](const QString &reason) {
		qCWarning(login_log, "%s could not be written: %s", qPrintable(path), qPrintable(reason));
		if (why)
			*why = QStringLiteral("%1: %2").arg(path, reason);
		return false;
	};
	// As the desktop's own dialog wrote it.
	if (!on && qtkit_login_start_answered(entry.id) && !qtkit_starts_with_login(entry.id))
		return true;
	QString exec = qtkit_exec_argument(own_program());
	for (const QString &argument : entry.arguments)
		exec += QLatin1Char(' ') + qtkit_exec_argument(argument);
	QString text = QStringLiteral("[Desktop Entry]\nType=Application\n");
	const auto line = [&text](const char *key, const QString &value) {
		if (!value.isEmpty())
			text += QLatin1String(key) + QLatin1Char('=') + value + QLatin1Char('\n');
	};
	line("Name", escaped(entry.name.isEmpty() ? QCoreApplication::applicationName() : entry.name));
	line("Comment", escaped(entry.comment));
	line("Exec", exec);
	line("Icon", escaped(entry.icon));
	line("Terminal", QStringLiteral("false"));
	// A no that is written down: with the file gone nobody had answered, and
	// an entry of the system's by this name would start it.
	if (!on)
		line("Hidden", QStringLiteral("true"));
	QDir().mkpath(QFileInfo(path).path());
	// Whole or not at all, with what was there staying until then.
	QSaveFile file(path);
	if (!file.open(QIODevice::WriteOnly) || file.write(text.toUtf8()) < 0 || !file.commit())
		return failed(file.errorString());
	if (on)
		qCInfo(login_log, "a start at each login, as %s by %s", qPrintable(exec), qPrintable(path));
	else
		qCInfo(login_log, "no start at the login, by %s", qPrintable(path));
	return true;
}
