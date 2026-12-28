// qtkit_file_list.cpp -- see include/qtkit/qtkit_file_list.h.

#include "qtkit/qtkit_file_list.h"
#include "qtkit_once.h"

#include <QAbstractFileIconProvider>
#include <QApplication>
#include <QEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QFileSystemModel>
#include <QIcon>
#include <QLoggingCategory>
#include <QMimeDatabase>
#include <QStyle>

namespace {

Q_LOGGING_CATEGORY(file_list_log, "qtkit.file_list", QtInfoMsg)

// Asked from the model's own thread, so what is the style's is taken before.
class icons_by_name : public QAbstractFileIconProvider {
public:
	icons_by_name()
	    : m_folder(QApplication::style()->standardIcon(QStyle::SP_DirIcon)),
	      m_file(QApplication::style()->standardIcon(QStyle::SP_FileIcon)),
	      m_drive(QApplication::style()->standardIcon(QStyle::SP_DriveHDIcon))
	{
	}

	QIcon icon(IconType type) const override
	{
		switch (type) {
		case Folder:
			return m_folder;
		case File:
			return m_file;
		case Drive:
			return m_drive;
		default:
			return QAbstractFileIconProvider::icon(type);
		}
	}

	QIcon icon(const QFileInfo &info) const override
	{
		if (info.isRoot())
			return m_drive;
		if (info.isDir())
			return m_folder;
		const QMimeType type = by_name(info);
		if (type.isDefault())
			return m_file;
		const QIcon themed = QIcon::fromTheme(type.iconName());
		return themed.isNull() ? QIcon::fromTheme(type.genericIconName(), m_file) : themed;
	}

	QString type(const QFileInfo &info) const override
	{
		if (info.isRoot())
			return QCoreApplication::translate("qtkit_file_list", "Drive");
		if (info.isDir())
			return QCoreApplication::translate("qtkit_file_list", "Folder");
		const QMimeType type = by_name(info);
		if (!type.isDefault())
			return type.comment();
		return info.suffix().isEmpty() ? QCoreApplication::translate("qtkit_file_list", "File")
		                               : QCoreApplication::translate("qtkit_file_list", "%1 file").arg(info.suffix());
	}

private:
	QMimeType by_name(const QFileInfo &info) const
	{
		return m_types.mimeTypeForFile(info.fileName(), QMimeDatabase::MatchExtension);
	}

	const QIcon m_folder, m_file, m_drive;
	const QMimeDatabase m_types;
};

// A dialog lists its folder before it is polished or shown, in its constructor.
// It makes its model and then its widgets, one by one, and each is told of:
// the first one after the model comes before the folder is set.
class dialog_watch : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *watched, QEvent *event) override
	{
		if (event->type() != QEvent::ChildAdded)
			return false;
		QFileDialog *dialog = qobject_cast<QFileDialog *>(watched);
		if (!dialog || dialog->property(k_seen).toBool())
			return false;
		QFileSystemModel *model = dialog->findChild<QFileSystemModel *>(QString(), Qt::FindDirectChildrenOnly);
		if (!model)
			return false;
		dialog->setProperty(k_seen, true);
		model->setIconProvider(qtkit_icons_by_name());
		qCDebug(file_list_log, "a file dialog of Qt's own lists by name, and opens nothing");
		return false;
	}

private:
	static constexpr const char *k_seen = "qtkit_lists_by_name";
};

}

QAbstractFileIconProvider *qtkit_icons_by_name()
{
	static icons_by_name *made = new icons_by_name;
	return made;
}

void qtkit_list_files_by_name(QApplication &application)
{
	if (qtkit_once(application, "qtkit_list_files_by_name"))
		application.installEventFilter(new dialog_watch(&application));
}
