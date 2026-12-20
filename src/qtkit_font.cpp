// qtkit_font.cpp -- see include/qtkit/qtkit_font.h.

#include "qtkit/qtkit_font.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QFontInfo>
#include <QLoggingCategory>
#include <QTextStream>

namespace {

Q_LOGGING_CATEGORY(font_log, "qtkit.font", QtInfoMsg)

// `key` under [General] in TDE's kdeglobals, written as Qt 3 did, which Qt 6
// still reads. Only in a TDE session: where no desktop is named the file may
// be an old one, and a size taken from it is a guess. Empty where it does not
// say.
QString tde_font(QLatin1String key)
{
	if (!qEnvironmentVariable("XDG_CURRENT_DESKTOP").toUpper().contains(QLatin1String("TDE")) ||
	    !qEnvironmentVariableIsEmpty("QT_QPA_PLATFORMTHEME"))
		return QString();
	const QString set = qEnvironmentVariable("TDEHOME");
	QFile file((set.isEmpty() ? QDir::homePath() + QStringLiteral("/.trinity") : set) +
	           QStringLiteral("/share/config/kdeglobals"));
	if (!file.open(QIODevice::ReadOnly | QIODevice::Text) || file.size() > 1024 * 1024)
		return QString();
	QTextStream in(&file);
	bool general = false;
	while (!in.atEnd()) {
		const QString line = in.readLine().trimmed();
		if (line.startsWith(QLatin1Char('[')))
			general = line.compare(QLatin1String("[General]"), Qt::CaseInsensitive) == 0;
		else if (general && line.section(QLatin1Char('='), 0, 0).trimmed() == key)
			return line.section(QLatin1Char('='), 1).trimmed();
	}
	return QString();
}

// False for what is no font, or has no size to be read at.
bool read_font(const QString &written, QFont *font)
{
	const QStringList parts = written.split(QLatin1Char(','));
	if (parts.size() < 10 || parts.constFirst().trimmed().isEmpty() ||
	    (parts.at(1).toDouble() <= 0 && parts.at(2).toInt() <= 0))
		return false;
	return font->fromString(written);
}

}

QFont qtkit_scaled_font(const QFont &font, qreal factor)
{
	QFont scaled = font;
	if (factor <= 0)
		return scaled;
	if (font.pointSizeF() > 0)
		scaled.setPointSizeF(font.pointSizeF() * factor);
	else if (font.pixelSize() > 0)
		scaled.setPixelSize(qMax(1, qRound(font.pixelSize() * factor)));
	return scaled;
}

QFont qtkit_fixed_font(const QFont &body)
{
	QFont fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
	if (QFont chosen; read_font(tde_font(QLatin1String("fixed")), &chosen))
		fixed = chosen;
	if (body.pointSizeF() > 0)
		fixed.setPointSizeF(body.pointSizeF());
	else if (body.pixelSize() > 0)
		fixed.setPixelSize(body.pixelSize());
	return fixed;
}

bool qtkit_follow_desktop_font()
{
	const QString written = tde_font(QLatin1String("font"));
	if (written.isEmpty())
		return false;
	QFont font;
	if (!read_font(written, &font)) {
		qCWarning(font_log, "TDE's font \"%s\" cannot be read; the text stays at %g points", qPrintable(written),
		          QApplication::font().pointSizeF());
		return false;
	}
	const QFont now = QApplication::font();
	if (now != QFontDatabase::systemFont(QFontDatabase::GeneralFont)) {
		qCInfo(font_log, "TDE's font is not taken, as the program has chosen %s %g", qPrintable(now.family()),
		       now.pointSizeF());
		return false;
	}
	qCInfo(font_log, "the text in TDE's font, %s %g, where Qt had %s %g", qPrintable(font.family()),
	       font.pointSizeF(), qPrintable(now.family()), now.pointSizeF());
	QApplication::setFont(font);
	return true;
}

QList<QByteArray> qtkit_font_classes()
{
	// Qt's, in QApplicationPrivate::initializeWidgetFontHash().
	return { "QMenu", "QMenuBar", "QMenuItem", "QMessageBox", "QLabel", "QTipLabel", "QStatusBar",
		 "QMdiSubWindowTitleBar", "QDockWidgetTitle", "QPushButton", "QCheckBox", "QRadioButton", "QToolButton",
		 "QAbstractItemView", "QListView", "QListBox", "QHeaderView", "QComboBox", "QComboMenuItem",
		 "QComboLineEdit", "QLineEdit", "QAbstractSpinBox", "QTabBar", "QGroupBox", "QSmallFont", "QMiniFont",
		 "QPlainTextEdit", "QTextEdit", "QToolBar" };
}

QString qtkit_colour_emoji()
{
#if QT_VERSION < QT_VERSION_CHECK(6, 9, 0)
	// The maker's own first, so that they look as in the programs beside this
	// one, then what a Linux desktop may have.
	QString face;
	for (const char *name : { "Apple Color Emoji", "Segoe UI Emoji", "SamsungColorEmoji", "Noto Color Emoji",
	                          "Twemoji", "JoyPixels" })
		if (face.isEmpty() && QFontDatabase::hasFamily(QLatin1String(name)))
			face = QLatin1String(name);
	if (face.isEmpty()) {
		qCInfo(font_log, "no colour emoji face is installed; emoji stay as Qt draws them");
		return face;
	}
	// The family the font came to and not the name it was asked by: after an
	// alias such as "Sans Serif", the figures went to the emoji face.
	const auto with_emoji = [&face](const QFont &font) {
		QFont with = font;
		const QString first = QFontInfo(font).family();
		if (first != face)
			with.setFamilies({ first, face });
		return with;
	};
	const QFont all = QApplication::font();
	QList<QPair<QByteArray, QFont>> own;
	for (const QByteArray &name : qtkit_font_classes())
		if (const QFont its = QApplication::font(name.constData()); its != all)
			own.append({ name, with_emoji(its) });
	QApplication::setFont(with_emoji(all));
	for (const auto &[name, its] : std::as_const(own))
		QApplication::setFont(its, name.constData());
	return face;
#else
	return QString();
#endif
}
