// qtkit_android_page.h -- Android's settings for this program (project.md,
// *Android's pages*).

#ifndef QTKIT_ANDROID_PAGE_H
#define QTKIT_ANDROID_PAGE_H

enum class qtkit_android_page {
	this_program,  // what Android knows of it, its permissions among that
	notifications, // whether it may show any, and which kinds
	all_files,     // the manifest has MANAGE_EXTERNAL_STORAGE
	battery,       // a question where the manifest has REQUEST_IGNORE_BATTERY_OPTIMIZATIONS, else a list
};

// Opens it over the program, for a button the person pressed: after a refusal
// Android asks nobody again, and this is the only way back. Where a phone has
// no such page the nearest it has, down to the program's own. False where none
// came up, and elsewhere than on Android, where the button is not to be shown.
bool qtkit_open_android_page(qtkit_android_page page);

// Whether the person has let it, as it is now: asked when the program is in
// front again, since nothing tells of it. True elsewhere, and of `this_program`.
bool qtkit_android_allows(qtkit_android_page page);

#endif
