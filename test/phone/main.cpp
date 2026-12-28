// The phone program: every part of qtkit a finger or Back works, in one
// window, saying in Android's log what happens and where each part is.
// test/phone/run.py works it from outside; see there.

#include <QtWidgets>
#include <QJniEnvironment>
#include <QJniObject>
#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include "qtkit/qtkit_activity.h"
#include "qtkit/qtkit_android_page.h"
#include "qtkit/qtkit_announce.h"
#include "qtkit/qtkit_awake.h"
#include "qtkit/qtkit_back_key.h"
#include "qtkit/qtkit_ended.h"
#include "qtkit/qtkit_field.h"
#include "qtkit/qtkit_finger.h"
#include "qtkit/qtkit_fit.h"
#include "qtkit/qtkit_list.h"
#include "qtkit/qtkit_notifier.h"
#include "qtkit/qtkit_opened.h"
#include "qtkit/qtkit_picked.h"
#include "qtkit/qtkit_secret.h"
#include "qtkit/qtkit_sheet.h"
#include "qtkit/qtkit_start.h"
#include "qtkit/qtkit_style.h"
#include "qtkit/qtkit_surface_guard.h"
#include "qtkit/qtkit_text_size.h"
#include "qtkit/qtkit_theme.h"
#include "qtkit/qtkit_value_guard.h"

#include <qpa/qwindowsysteminterface.h>

#include <algorithm>
#include <cstring>

#define SAY(...) qInfo("PROBE " __VA_ARGS__)

static void where(QWidget *w)
{
	const qreal r = w->devicePixelRatioF();
	const QPoint p = w->mapToGlobal(QPoint(0, 0));
	SAY("at %s %d %d %d %d dp %d shown %d", qPrintable(w->objectName()), int(p.x() * r), int(p.y() * r),
	    int(w->width() * r), int(w->height() * r), w->height(), int(!w->visibleRegion().isEmpty()));
}

struct watcher : QObject {
	bool eventFilter(QObject *o, QEvent *e) override
	{
		const auto t = e->type();
		if (o->isWindowType() && (t == QEvent::KeyPress || t == QEvent::KeyRelease))
			SAY("key %s %d on %s", t == QEvent::KeyPress ? "press" : "release",
			    static_cast<QKeyEvent *>(e)->key(), o->metaObject()->className());
		if (o->isWindowType() && (t == QEvent::TouchBegin || t == QEvent::TouchEnd || t == QEvent::TouchCancel))
			SAY("touch %s", t == QEvent::TouchBegin ? "begin" : t == QEvent::TouchEnd ? "end" : "cancel");
		if (QWidget *w = qobject_cast<QWidget *>(o)) {
			const bool mine = w->isWindow() || w == sheet;
			if (t == QEvent::Show && w->isWindow())
				SAY("window %s shown", w->metaObject()->className());
			if (t == QEvent::Hide && mine)
				SAY("window %s hidden", w->metaObject()->className());
			// Put away and then ended, it paints once more, as Qt does by itself
			// now and then: into a surface nobody makes.
			if (t == QEvent::Close && qobject_cast<QMainWindow *>(w)) {
				SAY("closing");
				w->repaint();
			}
		}
		return false;
	}
	QPointer<QWidget> sheet;
};

struct early_tap : QObject {
	explicit early_tap(QMenu *on) : menu(on) {}
	bool eventFilter(QObject *o, QEvent *e) override
	{
		if (e->type() == QEvent::Show && o->isWindowType() && o == menu->windowHandle() && !tapped) {
			tapped = true;
			// Beside both menus, which closes them.
			const QPointF at(4, 4);
			for (const QEvent::Type type : { QEvent::MouseButtonPress, QEvent::MouseButtonRelease })
				QWindowSystemInterface::handleMouseEvent<QWindowSystemInterface::AsynchronousDelivery>(
				    nullptr, at, at, type == QEvent::MouseButtonPress ? Qt::LeftButton : Qt::NoButton,
				    Qt::LeftButton, type);
			SAY("tapped early");
		}
		return false;
	}
	QMenu *menu;
	bool tapped = false;
};

static void say_clicks(QPushButton *button, const char *name)
{
	button->setObjectName(name);
	QObject::connect(button, &QPushButton::clicked, [name] { SAY("clicked %s", name); });
}

// Instead of the page, by a word: a text to read, and a list too short to scroll.
static QWidget *to_read()
{
	QWidget *page = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(page);
	QTextBrowser *text = new QTextBrowser;
	text->setObjectName("reader");
	text->setOpenLinks(false);
	QString words = "<p><a href='there'>abcdefghijklmnopqrstuvwxyz abcdefghijklmnopqrstuvwxyz</a></p>";
	for (int i = 0; i < 200; ++i)
		words += QString("<p>Permission is granted to whoever reads line %1, which is as long as this</p>").arg(i);
	text->setHtml(words);
	QObject::connect(text, &QTextBrowser::anchorClicked, [](const QUrl &to) { SAY("link %s", qPrintable(to.toString())); });
	QObject::connect(text, &QTextBrowser::selectionChanged,
	                 [text] { SAY("text chosen %d", int(text->textCursor().selectedText().size())); });
	QObject::connect(text->verticalScrollBar(), &QScrollBar::valueChanged, [](int v) { SAY("text at %d", v); });
	column->addWidget(text, 1);
	QListWidget *few = new QListWidget;
	few->setObjectName("few");
	for (int i = 0; i < 4; ++i)
		few->addItem(QString("one of few %1").arg(i));
	few->setFixedHeight(220);
	QObject::connect(few, &QListWidget::itemClicked, [](QListWidgetItem *i) { SAY("few clicked %s", qPrintable(i->text())); });
	QObject::connect(few, &QListWidget::itemSelectionChanged, [few] { SAY("few chosen %d", int(few->selectedItems().size())); });
	column->addWidget(few);
	return page;
}

// Or a table longer and broader than the screen, whose rows can be dragged and
// several of them chosen: what keeps a finger from scrolling it, all at once.
static QWidget *long_table()
{
	QTableWidget *table = new QTableWidget(2000, 12);
	table->setObjectName("long");
	table->setSelectionMode(QAbstractItemView::ExtendedSelection);
	table->setSelectionBehavior(QAbstractItemView::SelectRows);
	table->setDragEnabled(true);
	for (int row = 0; row < 2000; ++row)
		table->setItem(row, 0, new QTableWidgetItem(QString("line %1").arg(row)));
	table->verticalScrollBar()->setObjectName("longbar");
	table->selectRow(1);
	QObject::connect(table, &QTableWidget::cellClicked, [](int row) { SAY("long clicked %d", row); });
	QObject::connect(table, &QTableWidget::itemSelectionChanged,
	                 [table] { SAY("long chosen %d", int(table->selectionModel()->selectedRows().size())); });
	QObject::connect(table->selectionModel(), &QItemSelectionModel::currentChanged,
	                 [](const QModelIndex &now) { SAY("long current %d", now.row()); });
	QTimer *tell = new QTimer(table);
	QObject::connect(tell, &QTimer::timeout, table, [table] {
		SAY("long at %d of %d across %d", table->verticalScrollBar()->value(), table->verticalScrollBar()->maximum(),
		    table->horizontalScrollBar()->value());
	});
	tell->start(300);
	// How dark a disabled row's words are beside another's, 0 to 255.
	const auto darkest = [](bool enabled) {
		QListWidget one;
		QListWidgetItem *row = new QListWidgetItem("Back up ay now", &one);
		row->setFlags(enabled ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::ItemIsSelectable);
		one.setFrameShape(QFrame::NoFrame);
		one.resize(300, 60);
		const QImage drawn = one.grab().toImage();
		const int ground = qGray(drawn.pixel(drawn.width() - 3, drawn.height() - 3));
		int most = 0;
		for (int y = 0; y < drawn.height(); ++y)
			for (int x = 0; x < drawn.width(); ++x)
				most = qMax(most, qAbs(qGray(drawn.pixel(x, y)) - ground));
		return most;
	};
	SAY("words stand out by %d, disabled %d", darkest(true), darkest(false));
	return table;
}

// Or a form of two steps: a name, and then people to tick with a button below.
static QWidget *in_steps()
{
	QWidget *page = new QWidget;
	QStackedLayout *steps = new QStackedLayout(page);
	QWidget *naming = new QWidget, *people = new QWidget;
	QVBoxLayout *first = new QVBoxLayout(naming), *then = new QVBoxLayout(people);
	QLineEdit *name = new QLineEdit;
	name->setObjectName("name");
	qtkit_enter_key(name, Qt::EnterKeyDone);
	QPushButton *next = new QPushButton("Next");
	say_clicks(next, "next");
	// Without adjustResize Android moves the whole window for the keyboard, and
	// for a field right at the top it moves it down, by the bar's height.
	first->addSpacing(200);
	first->addWidget(name);
	first->addWidget(next);
	first->addStretch(1);
	QListWidget *list = new QListWidget;
	list->setObjectName("people");
	for (int i = 0; i < 5; ++i) {
		QListWidgetItem *one = new QListWidgetItem(QString("person %1").arg(i), list);
		one->setCheckState(Qt::Unchecked);
	}
	QPushButton *add = new QPushButton("Add the ones ticked");
	say_clicks(add, "add");
	then->addWidget(list, 1);
	then->addWidget(add);
	steps->addWidget(naming);
	steps->addWidget(people);
	// As from a tap on the field right before: Android has yet to show it.
	const auto on = [steps] {
		QGuiApplication::inputMethod()->show();
		steps->setCurrentIndex(1);
	};
	QObject::connect(next, &QPushButton::clicked, page, on);
	QObject::connect(name, &QLineEdit::returnPressed, page, on);
	return page;
}

// The keyboard's questions, as many as Android's thread has time for: a real
// one asks in bursts, and to meet one with a window's first drawing took luck.
struct keyboard_asks : QThread {
	using QThread::QThread;
	void run() override
	{
		while (!isInterruptionRequested()) {
			QNativeInterface::QAndroidApplication::runOnAndroidMainThread([] {
				QJniObject::callStaticMethod<jstring>("org/qtproject/qt/android/QtNativeInputConnection",
				                                      "getTextBeforeCursor", "(II)Ljava/lang/String;", jint(8), jint(0));
				QJniEnvironment().checkAndClearExceptions();
			}).waitForFinished();
			msleep(1);
		}
	}
	~keyboard_asks() override
	{
		requestInterruption();
		wait(3000);
	}
};

// Two fields one under the other and a button at the bottom, gone between by the
// keyboard's Next, which has it hidden and shown at once.
// `apart` in a page that scrolls, the second out of sight.
static QWidget *fields(bool apart)
{
	QWidget *page = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(page);
	QList<QLineEdit *> all;
	for (const char *name : { "first", "second" }) {
		QLineEdit *field = new QLineEdit;
		field->setObjectName(name);
		column->addWidget(field);
		if (apart && all.isEmpty())
			column->addSpacing(1200);
		all << field;
	}
	all[1]->setEchoMode(QLineEdit::Password);
	QTimer::singleShot(500, page, [] {
		// How dark an empty line's hint is beside the same words written.
		const auto darkest = [](bool written) {
			QLineEdit line;
			written ? line.setText("Back up now") : line.setPlaceholderText("Back up now");
			line.setFrame(false);
			line.resize(300, 50);
			const QImage drawn = line.grab().toImage();
			const int ground = qGray(drawn.pixel(drawn.width() - 3, drawn.height() / 2));
			int most = 0;
			for (int y = 8; y < drawn.height() - 8; ++y)
				for (int x = 0; x < drawn.width(); ++x)
					most = qMax(most, qAbs(qGray(drawn.pixel(x, y)) - ground));
			return most;
		};
		SAY("a line's words stand out by %d, its hint %d", darkest(true), darkest(false));
	});
	column->addStretch(1);
	QPushButton *low = new QPushButton("Low");
	say_clicks(low, "low");
	column->addWidget(low);
	for (int at = 0; at < 2; ++at)
		QObject::connect(all[at], &QLineEdit::returnPressed, page, [all, at] { all[1 - at]->setFocus(Qt::TabFocusReason); });
	if (apart) {
		QScrollArea *area = new QScrollArea;
		area->setWidgetResizable(true);
		area->setWidget(page);
		return area;
	}
	return page;
}

// Its own notifications, in place of most of the page: a button for each thing
// done to them.
static QWidget *notices(QApplication &app)
{
	qtkit_notifier *notifier = qtkit_notifier::of_platform("phone", QString(), &app);
	notifier->name_kind(0, "Small things", "Of no hurry");
	QObject::connect(notifier, &qtkit_notifier::permission_answered, [](bool allowed) { SAY("notices allowed %d", int(allowed)); });
	QObject::connect(notifier, &qtkit_notifier::delivered, [](const QString &key) { SAY("notice up %s", qPrintable(key)); });
	QObject::connect(notifier, &qtkit_notifier::refused, [](const QString &key) { SAY("notice refused %s", qPrintable(key)); });
	QObject::connect(notifier, &qtkit_notifier::closed, [](const QString &key) { SAY("notice closed %s", qPrintable(key)); });
	QObject::connect(notifier, &qtkit_notifier::acted, [](const QString &key, const QString &action) {
		SAY("notice acted %s %s", qPrintable(key), qPrintable(action));
	});
	QWidget *page = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(page);
	const auto add = [&](const char *name, std::function<void()> act) {
		QPushButton *button = new QPushButton(name);
		button->setObjectName(name);
		QObject::connect(button, &QPushButton::clicked, button, std::move(act));
		column->addWidget(button);
	};
	add("n_first", [notifier] { notifier->show("one", "First words", "the body", { "default", "Open", "later", "Put off" }); });
	add("n_second", [notifier] { notifier->show("one", "Second words", "the body", { "default", "Open", "later", "Put off" }); });
	add("n_other", [notifier] {
		qtkit_notification low;
		low.summary = "Other words";
		low.category = "im.received";
		low.urgency = 0;
		notifier->show("other", low);
	});
	add("n_down", [notifier] { notifier->withdraw("one"); });
	// Android's file chooser, in the program's own task and over it.
	add("n_over", [] {
		const QJniObject intent("android/content/Intent", "(Ljava/lang/String;)V",
		                        QJniObject::fromString("android.intent.action.OPEN_DOCUMENT").object<jstring>());
		intent.callObjectMethod("setType", "(Ljava/lang/String;)Landroid/content/Intent;",
		                        QJniObject::fromString("*/*").object<jstring>());
		QJniObject(QNativeInterface::QAndroidApplication::context())
		    .callMethod<void>("startActivity", "(Landroid/content/Intent;)V", intent.object());
	});
	// The question asked by somebody else a moment before, which has Android
	// take the notifier's away at once.
	add("n_taken", [notifier] {
		QNativeInterface::QAndroidApplication::runOnAndroidMainThread([] {
			QJniEnvironment env;
			const jobjectArray names = env->NewObjectArray(1, env->FindClass("java/lang/String"),
			    QJniObject::fromString("android.permission.POST_NOTIFICATIONS").object());
			QJniObject(QNativeInterface::QAndroidApplication::context())
			    .callMethod<void>("requestPermissions", "([Ljava/lang/String;I)V", names, jint(77));
		}).waitForFinished();
		notifier->show("one", "First words", "the body");
		SAY("asked twice");
	});
	QTimer *tell = new QTimer(page);
	QObject::connect(tell, &QTimer::timeout, page, [page] {
		for (QPushButton *button : page->findChildren<QPushButton *>())
			where(button);
	});
	tell->start(500);
	return page;
}

static void fill_bar(QMenuBar *bar)
{
	for (const char *name : { "File", "View" })
		bar->addMenu(name)->addAction("one");
}

int main(int argc, char **argv)
{
	// The scroller's own account of a drag is long, and is asked for.
	const bool scroller = argc > 1 && std::any_of(argv + 1, argv + argc, [](const char *word) {
		return std::strcmp(word, "--scroller-told") == 0;
	});
	qputenv("QT_LOGGING_RULES", scroller ? "qtkit.*=true;qt.widgets.scroller=true" : "qtkit.*=true");
	QApplication app(argc, argv);
	qtkit_theme theme(app);
	qtkit_set_touch(true);
	// Left out where a case is to see what it is there for.
	qtkit_mends without;
	without.setFlag(qtkit_mend_follow_display_size, app.arguments().contains("--display-as-qt"));
	without.setFlag(qtkit_mend_go_on_behind, app.arguments().contains("--behind-as-qt"));
	without.setFlag(qtkit_mend_fill_screen_by_dialogs, app.arguments().contains("--dialogs-as-qt"));
	without.setFlag(qtkit_mend_commit_by_buttons, app.arguments().contains("--focus-as-qt"));
	without.setFlag(qtkit_mend_hold_taps_for_menus, app.arguments().contains("--taps-as-qt"));
	without.setFlag(qtkit_mend_guard_surfaces, app.arguments().contains("--windows-as-qt"));
	without.setFlag(qtkit_mend_keep_bars, app.arguments().contains("--bars-as-qt"));
	without.setFlag(qtkit_mend_watch_window, app.arguments().contains("--window-as-qt"));
	qtkit_start(app, without);
	watcher watch;

	QMainWindow window;
	if (app.arguments().contains("--menu-bar")) {
		QMenuBar *bar = window.menuBar();
		bar->setObjectName("menubar");
		fill_bar(bar);
		QTimer *tell = new QTimer(bar);
		QObject::connect(tell, &QTimer::timeout, bar, [bar] { where(bar); });
		tell->start(500);
	}
	QWidget *middle = new QWidget;
	QVBoxLayout *column = new QVBoxLayout(middle);
	QGridLayout *top = new QGridLayout;
	column->addLayout(top);
	int depth = 0;
	qtkit_awake awake(qtkit_awake::what::screen); // three steps down, and not else
	int cell = 0;
	QLabel *state = new QLabel("depth 0");
	auto button = [&](const char *name, QLayout *into) {
		QPushButton *b = new QPushButton(name);
		b->setObjectName(name);
		QObject::connect(b, &QPushButton::pressed, [name] { SAY("pressed %s", name); });
		QObject::connect(b, &QPushButton::released, [name] { SAY("released %s", name); });
		QObject::connect(b, &QPushButton::clicked, [name] { SAY("clicked %s", name); });
		if (into == top) {
			top->addWidget(b, cell / 3, cell % 3);
			++cell;
		} else {
			into->addWidget(b);
		}
		return b;
	};
	auto fill = [](QMenu *m) {
		for (const char *n : { "one", "two", "three" })
			m->addAction(n, [n] { SAY("chosen %s", n); });
		return m;
	};
	QPushButton *qmenu = button("qmenu", top);
	QObject::connect(qmenu, &QPushButton::clicked, [&] {
		QMenu *m = fill(new QMenu(&window));
		m->setAttribute(Qt::WA_DeleteOnClose);
		m->popup(qmenu->mapToGlobal(QPoint(60, 300)));
	});
	QPushButton *sheet = button("sheet", top);
	QObject::connect(sheet, &QPushButton::clicked, [&] {
		QMenu *m = fill(new QMenu(&window));
		qtkit_popup_menu(m, sheet, sheet->mapToGlobal(QPoint(0, 300)));
	});
	QObject::connect(button("dialog", top), &QPushButton::clicked, [&] {
		QDialog d(&window);
		d.setWindowTitle("A question");
		QVBoxLayout *l = new QVBoxLayout(&d);
		QLabel *words = new QLabel("Words of the dialog");
		words->setObjectName("d_words");
		l->addWidget(words);
		// One laid out for a desktop, taller than most of a phone.
		if (app.arguments().contains("--tall")) {
			QFormLayout *form = new QFormLayout;
			for (int row = 0; row < 12; ++row)
				form->addRow("Field", new QLineEdit);
			l->addLayout(form);
		}
		QPushButton *a = button("d_qmenu", l);
		QPushButton *b = button("d_sheet", l);
		QObject::connect(a, &QPushButton::clicked, [&] {
			QMenu *m = fill(new QMenu(&d));
			m->popup(a->mapToGlobal(QPoint(10, 10)));
		});
		QObject::connect(b, &QPushButton::clicked, [&] {
			qtkit_popup_menu(fill(new QMenu(&d)), b, b->mapToGlobal(QPoint(10, 10)));
		});
		QObject::connect(&d, &QDialog::rejected, [] { SAY("dialog rejected"); });
		QObject::connect(&d, &QDialog::accepted, [] { SAY("dialog accepted"); });
		QTimer::singleShot(700, &d, [&] {
			for (QToolButton *back : d.findChildren<QToolButton *>("qtkit_heading_back"))
				where(back);
		});
		QTimer::singleShot(700, &d, [&] { where(words); where(a); where(b); d.setObjectName("dialogbox"); where(&d); });
		d.exec();
	});
	QObject::connect(button("deeper", top), &QPushButton::clicked, [&] {
		state->setText(QString("depth %1").arg(++depth));
		awake.set(depth == 3);
		SAY("depth %d", depth);
	});
	QPushButton *left = button("left", top);
	QPushButton *right = button("right", top);
	qtkit_own_finger(left);
	qtkit_own_finger(right);
	column->addWidget(state);
	qtkit_announce_changes(state);

	QScrollArea *area = new QScrollArea;
	area->setWidgetResizable(true);
	if (app.arguments().contains("--notices"))
		column->addWidget(notices(app));
	QWidget *page = new QWidget;
	QVBoxLayout *l = new QVBoxLayout(page);
	area->setWidget(page);
	column->addWidget(area, 1);
	button("p0", l);
	QComboBox *combo = new qtkit_combo_box;
	combo->setObjectName("sheetcombo");
	QComboBox *choice = new qtkit_choice_edit({ "red", "green" });
	choice->setObjectName("choice");
	QComboBox *plain = new QComboBox;
	plain->setObjectName("plaincombo");
	for (QComboBox *c : { combo, plain }) {
		c->addItems({ "red", "green", "blue", "white" });
		l->addWidget(c);
		QObject::connect(c, &QComboBox::currentTextChanged,
		                 [c](const QString &t) { SAY("%s is %s", qPrintable(c->objectName()), qPrintable(t)); });
	}
	l->addWidget(choice);
	QObject::connect(choice, &QComboBox::currentTextChanged, [](const QString &t) { SAY("choice is %s", qPrintable(t)); });
	QHBoxLayout *secrets = new QHBoxLayout;
	l->addLayout(secrets);
	QObject::connect(button("secret", secrets), &QPushButton::clicked, [] { qtkit_copy_secret("hidden words", 6000); });
	QObject::connect(button("copied", secrets), &QPushButton::clicked,
	                 [] { SAY("copied is %d long", int(QGuiApplication::clipboard()->text().size())); });
	QListWidget *list = new QListWidget;
	list->setObjectName("list");
	list->setFixedHeight(240);
	for (int i = 0; i < 60; ++i)
		list->addItem(QString("row %1").arg(i));
	l->addWidget(list);
	QObject::connect(list, &QListWidget::itemClicked, [](QListWidgetItem *i) { SAY("row clicked %s", qPrintable(i->text())); });
	QObject::connect(list->selectionModel(), &QItemSelectionModel::currentChanged,
	                 [](const QModelIndex &i) { SAY("row current %d", i.row()); });
	list->viewport()->setContextMenuPolicy(Qt::DefaultContextMenu);
	list->setContextMenuPolicy(Qt::CustomContextMenu);
	QObject::connect(list, &QWidget::customContextMenuRequested, [&](const QPoint &p) {
		SAY("menu asked");
		qtkit_popup_menu(fill(new QMenu(&window)), list, list->viewport()->mapToGlobal(p));
	});
	qtkit_menu_on_hold(list->viewport());
	for (const char *n : { "p1", "p2", "p3", "p4", "p5", "p6", "p7", "p8", "p9", "p10", "p11", "p12" })
		button(n, l);
	QLineEdit *field = new QLineEdit;
	qtkit_menu_on_hold(field);
	field->setObjectName("field");
	QHBoxLayout *line = new QHBoxLayout;
	line->addWidget(field, 1);
	l->addLayout(line);
	QObject::connect(button("read", line), &QPushButton::clicked, [field] { SAY("field has %d", int(field->text().size())); });
	QComboBox *pick = new QComboBox;
	pick->addItems({ "a", "b" });
	pick->setObjectName("pick");
	line->addWidget(pick);
	QObject::connect(field, &QLineEdit::textChanged, [](const QString &t) { SAY("field told %d", int(t.size())); });
	qtkit_scroll_by_finger(area);
	qtkit_keep_caret_in_sight(area);

	QObject::connect(area->verticalScrollBar(), &QScrollBar::valueChanged, [](int v) { SAY("page %d", v); });
	QObject::connect(list->verticalScrollBar(), &QScrollBar::valueChanged, [](int v) { SAY("rows %d", v); });
	QObject::connect(QGuiApplication::inputMethod(), &QInputMethod::visibleChanged,
	                 [] { SAY("keyboard %d", int(QGuiApplication::inputMethod()->isVisible())); });
	QObject::connect(&app, &QGuiApplication::applicationStateChanged, [](Qt::ApplicationState s) { SAY("state %d", int(s)); });

	if (app.arguments().contains("--long")) {
		QLoggingCategory::setFilterRules("qtkit.finger.debug=true\nqt.widgets.scroller.debug=true");
		qtkit_set_touch(true);
		window.setCentralWidget(long_table());
	} else if (app.arguments().contains("--fields")) {
		QWidget *page = fields(app.arguments().contains("--apart"));
		// Over them a heading, which goes as the keyboard comes.
		if (app.arguments().contains("--round")) {
			QWidget *both = new QWidget;
			QVBoxLayout *rows = new QVBoxLayout(both);
			QLabel *heading = new QLabel("What they are for");
			heading->setObjectName("round");
			rows->addWidget(heading);
			rows->addWidget(page, 1);
			qtkit_make_way(heading);
			page = both;
		}
		window.setCentralWidget(page);
		if (app.arguments().contains("--unseen"))
			qtkit_keep_from_pictures(true);
	} else if (app.arguments().contains("--to-read") || app.arguments().contains("--in-steps")) {
		QWidget *instead = app.arguments().contains("--to-read") ? to_read() : in_steps();
		window.setCentralWidget(instead);
	} else {
		window.setCentralWidget(middle);
	}
	qtkit_back_key back(app, [&] {
		if (!depth)
			return false;
		state->setText(QString("depth %1").arg(--depth));
		awake.set(depth == 3);
		SAY("stepped back to %d", depth);
		return true;
	});
	// As a program of its own menu does: open on the Menu key's press.
	QShortcut menu_key(QKeySequence(Qt::Key_Menu), &window);
	QObject::connect(&menu_key, &QShortcut::activated, [&] {
		SAY("menu key");
		QMenu *m = fill(new QMenu(&window));
		m->setAttribute(Qt::WA_DeleteOnClose);
		m->popup(window.mapToGlobal(QPoint(60, 300)));
	});
	qtkit_on_opened(&window, [](const qtkit_opened &given) {
		SAY("opened text '%s' link '%s' files %d", qPrintable(given.text), qPrintable(given.link), int(given.files.size()));
		for (const qtkit_opened_file &file : given.files)
			SAY("opened %s called %s type %s", qPrintable(file.address), qPrintable(file.name), qPrintable(file.type));
	});
	QObject::connect(&back, &qtkit_back_key::leaving, [] { SAY("leaving"); });
	app.installEventFilter(&watch); // after Back's, so asked first
	// Where everything is, whenever it has changed, and that the program is alive.
	QTimer tell;
	QString last;
	QObject::connect(&tell, &QTimer::timeout, [&] {
		QString now;
		const QWidgetList all = window.findChildren<QWidget *>();
		for (QWidget *w : all)
			if (!w->objectName().isEmpty() && !w->objectName().startsWith("qt_"))
				now += QString("%1%2%3 ").arg(w->mapToGlobal(QPoint()).y()).arg(w->height()).arg(w->visibleRegion().isEmpty());
		static int beat = 0;
		QWidget *open = qtkit_open_sheet();
		QWidget *popup = QApplication::activePopupWidget();
		QWidget *modal = QApplication::activeModalWidget();
		SAY("beat %d sheet %d popup %d modal %d depth %d page %d rows %d keyboard %d text %d dark %d ratio %d wide %d", ++beat, int(open != nullptr),
		    int(popup != nullptr), int(modal != nullptr), depth, area->verticalScrollBar()->value(),
		    list->verticalScrollBar()->value(), int(QGuiApplication::inputMethod()->isVisible()),
		    QFontMetrics(state->font()).height() * 10, int(theme.applied() == qtkit_scheme::dark),
		    int(window.devicePixelRatioF() * 160), int(window.width() * window.devicePixelRatioF()));
		// Something to paint while it is put away: that is where it may stop.
		state->update();
		if (now == last)
			return;
		last = now;
		for (QWidget *w : all) {
			static const QStringList told = { "qmenu", "sheet", "dialog", "deeper", "left", "right", "p1", "p2", "p3",
				                          "sheetcombo", "plaincombo", "choice", "list", "field", "read", "pick", "qtkit_sheet_list",
				                          "reader", "few", "name", "next", "people", "add", "long", "longbar",
				                          "first", "second", "low", "round", "secret", "copied" };
			if (told.contains(w->objectName()))
				where(w);
		}
		area->setObjectName("area");
		where(area);
	});
	tell.start(250);
	// Put away, it paints all its windows once it has heard so, as a picture that
	// comes in a call does: into surfaces a stopped activity is not given.
	if (app.arguments().contains("--paints-behind")) {
		QObject::connect(&app, &QGuiApplication::applicationStateChanged, &window, [](Qt::ApplicationState now) {
			if (now != Qt::ApplicationSuspended)
				return;
			QTimer::singleShot(700, qApp, [] {
				for (QWidget *w : QApplication::topLevelWidgets()) {
					if (!w->isVisible() || !w->windowHandle())
						continue;
					QElapsedTimer took;
					took.start();
					SAY("paints behind");
					// In the format of the window's own drawing, which the surface has to fit.
					QSurfaceFormat format = w->windowHandle()->requestedFormat();
					format.setDepthBufferSize(24);
					format.setStencilBufferSize(8);
					QOpenGLContext context;
					context.setFormat(format);
					if (context.create() && context.makeCurrent(w->windowHandle())) {
						context.functions()->glClear(GL_COLOR_BUFFER_BIT);
						context.swapBuffers(w->windowHandle());
						context.doneCurrent();
					}
					SAY("painted behind in %d", int(took.elapsed()));
				}
			});
		});
	}
	// Beside a field that has the focus dialogs come and go, one after another.
	if (app.arguments().contains("--keyboard-asks")) {
		field->setFocus();
		(new keyboard_asks(&window))->start();
		QTimer *next = new QTimer(&window);
		QObject::connect(next, &QTimer::timeout, &window, [&window, next, field, done = 0]() mutable {
			next->stop();
			QDialog box(&window);
			QVBoxLayout *l = new QVBoxLayout(&box);
			l->addWidget(new QPushButton("Close"));
			QTimer::singleShot(400, &box, &QDialog::accept);
			box.exec();
			SAY("dialogs beside the keyboard %d", ++done);
			field->setFocus();
			if (done < 12)
				next->start();
		});
		next->start(1500);
	}
	// To see it end on an old phone, which the guard is there to prevent.
	if (app.arguments().contains("--values-told"))
		qtkit_set_values_told(true);
	// A file saved by Android's own dialog, under the name after the word.
	if (const qsizetype at = app.arguments().indexOf("--save"); at >= 0) {
		QTimer::singleShot(1500, &window, [&window, name = app.arguments().value(at + 1)] {
			const QString path = QFileDialog::getSaveFileName(&window, QString(), name);
			QFile by_qt(path), ours(path), again(path);
			const bool qt = by_qt.open(QIODevice::WriteOnly);
			by_qt.close();
			const bool wrote = qtkit_open_picked(ours, QIODevice::WriteOnly) && ours.write("saved") == 5;
			ours.close();
			const bool read = qtkit_open_picked(again, QIODevice::ReadOnly);
			SAY("called %s", qPrintable(qtkit_picked_name(path)));
			SAY("picked qt %d ours %d read %d %s", int(qt), int(wrote), int(read && again.readAll() == "saved"), qPrintable(path));
		});
	}
	if (app.arguments().contains("--full-screen"))
		window.showFullScreen();
	else
		window.showMaximized();
	// One the program goes on beside, which Qt gives no Back of Android's.
	if (app.arguments().contains("--aside")) {
		QDialog *aside = new QDialog(&window);
		aside->setWindowTitle("Beside it");
		(new QVBoxLayout(aside))->addWidget(new QLabel("Words"));
		QObject::connect(aside, &QDialog::rejected, [] { SAY("aside closed"); });
		QTimer::singleShot(2000, aside, [aside] {
			aside->show();
			SAY("aside shown");
		});
	}
	if (app.arguments().contains("--ask")) {
		QTimer::singleShot(3000, &window, [&] {
			// As Android's own box, which Qt has it draw by itself.
			if (app.arguments().contains("--box-as-qt"))
				qputenv("QT_USE_ANDROID_NATIVE_DIALOGS", "1");
			QMessageBox box(QMessageBox::Question, "Close it?", "There is more in it that would be lost.",
			                QMessageBox::NoButton, &window);
			QPushButton *keep = box.addButton("Keep Open", QMessageBox::RejectRole);
			box.addButton("Close", QMessageBox::DestructiveRole);
			box.setEscapeButton(keep);
			SAY("asking");
			box.exec();
			SAY("answered %s", box.clickedButton() == keep ? "keep" : "else");
		});
	}
	// A tap queued as a submenu's window is shown, which Qt handles in there.
	QMenu deep(&window);
	QMenu *deeper = fill(deep.addMenu("More"));
	early_tap early(deeper);
	if (app.arguments().contains("--submenu")) {
		app.installEventFilter(&early);
		QTimer::singleShot(3000, &window, [&] { deep.popup(window.mapToGlobal(QPoint(60, 300))); });
		QTimer::singleShot(5000, &window, [&] {
			deep.setActiveAction(deeper->menuAction());
			SAY("submenu opened %d", int(deeper->isVisible()));
		});
	}
	if (app.arguments().contains("--pages")) {
		SAY("allows %d %d", int(qtkit_android_allows(qtkit_android_page::notifications)),
		    int(qtkit_android_allows(qtkit_android_page::battery)));
		QTimer::singleShot(4000, &window, [&] {
			const QString which = app.arguments().last();
			const qtkit_android_page page = which == "notifications" ? qtkit_android_page::notifications
			                                : which == "all_files"   ? qtkit_android_page::all_files
			                                : which == "battery"     ? qtkit_android_page::battery
			                                                         : qtkit_android_page::this_program;
			SAY("page opened %d", int(qtkit_open_android_page(page)));
		});
	}
	if (app.arguments().contains("--ends")) {
		QTimer::singleShot(3000, &window, [] {
			for (const qtkit_ended &end : qtkit_ends_since(QDateTime()))
				SAY("end %s trace %d: %s", qPrintable(end.how), int(end.trace.size()), qPrintable(end.line));
			SAY("ends told");
		});
	}
	// As on a slow phone: Qt takes no size until its first event is handled.
	if (app.arguments().contains("--starts-slowly"))
		QThread::sleep(3);
	return app.exec();
}
