package se.vibes.qtkit;

import android.app.Activity;
import android.app.Application;
import android.content.Context;
import android.content.Intent;
import android.content.pm.PackageManager;
import android.content.pm.ProviderInfo;
import android.database.Cursor;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.os.Environment;
import android.provider.DocumentsContract;
import android.provider.MediaStore;
import android.util.Log;

import org.qtproject.qt.android.QtActivityBase;

import java.util.ArrayList;

/*
 * What another app hands over (project.md, *Handed over*); brought into a
 * program's package by qtkit.pri. Who hears it is src/qtkit_opened.cpp's.
 */
public final class qtkit_opened implements Application.ActivityLifecycleCallbacks {
	private qtkit_opened() {
	}

	private static final String TAG = "qtkit.opened";

	private static boolean made;

	/* On Android's thread; must not wait for Qt's. */
	private static native void handed(String text, String link, String type, String[] addresses);

	/* While the activity is being made, so that its onActivityPostCreated is
	 * the first thing heard. Android 9 has none, and there it is not known
	 * whether the activity is made again. */
	public static void listen(Context context) {
		((Application) context.getApplicationContext()).registerActivityLifecycleCallbacks(new qtkit_opened());
		if (Build.VERSION.SDK_INT < Build.VERSION_CODES.Q && context instanceof QtActivityBase) {
			given(context, ((Activity) context).getIntent(), false);
		}
	}

	/* An activity made again has the intent it was first made with, also after
	 * Android ended the program, and what was saved of it: only then. */
	@Override
	public void onActivityPostCreated(Activity activity, Bundle saved) {
		if (activity instanceof QtActivityBase) {
			made = true;
			given(activity, activity.getIntent(), saved != null);
		}
	}

	@Override
	public void onActivityCreated(Activity activity, Bundle saved) {
		if (made && activity instanceof QtActivityBase) {
			Log.w(TAG, "a second activity, for which Qt ends the program and starts it anew: what was handed over"
			      + " is lost. The manifest needs android:launchMode=\"singleTask\"");
		}
	}

	@Override public void onActivityStarted(Activity activity) {}
	@Override public void onActivityResumed(Activity activity) {}
	@Override public void onActivityPaused(Activity activity) {}
	@Override public void onActivityStopped(Activity activity) {}
	@Override public void onActivitySaveInstanceState(Activity activity, Bundle out) {}
	@Override public void onActivityDestroyed(Activity activity) {}

	@SuppressWarnings("deprecation") /* the typed getters are Android 13's */
	public static void given(Context context, Intent intent, boolean again) {
		/* Whoever sent it may have put anything in it, and what that throws
		 * would end the program. */
		try {
			final String action = intent == null ? null : intent.getAction();
			final ArrayList<Uri> uris = new ArrayList<>();
			CharSequence text = null;
			String link = null;
			if (Intent.ACTION_VIEW.equals(action)) {
				uris.add(intent.getData());
			} else if (Intent.ACTION_SEND.equals(action)) {
				uris.add(intent.getParcelableExtra(Intent.EXTRA_STREAM));
				text = intent.getCharSequenceExtra(Intent.EXTRA_TEXT);
			} else if (Intent.ACTION_SEND_MULTIPLE.equals(action)) {
				final ArrayList<Uri> several = intent.getParcelableArrayListExtra(Intent.EXTRA_STREAM);
				uris.addAll(several == null ? new ArrayList<>() : several);
				text = intent.getCharSequenceExtra(Intent.EXTRA_TEXT);
			} else {
				return;
			}
			if (again || (intent.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0) {
				Log.i(TAG, "not handed over again: the activity is " + (again ? "made anew" : "from the recent ones"));
				return;
			}
			final ArrayList<String> addresses = new ArrayList<>();
			for (Uri each : uris) {
				if (each == null) {
					continue;
				}
				final Uri uri = each.normalizeScheme();
				final String address = address(context, uri);
				if (address != null) {
					addresses.add(address);
				} else if (Intent.ACTION_VIEW.equals(action) && !"content".equals(uri.getScheme())
				           && !"file".equals(uri.getScheme())) {
					link = uri.toString();
				} else {
					Log.w(TAG, "a file refused, not another app's to give: " + uri.getScheme() + ": of " + uri.getAuthority());
				}
			}
			handed(text == null ? null : text.toString(), link, intent.getType(), addresses.toArray(new String[0]));
		} catch (RuntimeException e) {
			Log.w(TAG, "what was handed over cannot be read: " + e);
		}
	}

	/* What is named to the program is opened with the program's own rights, so
	 * its own provider would answer. The authority may have a user's number
	 * before an @, which Android drops as it looks the provider up. A path is
	 * judged in C++. */
	private static String address(Context context, Uri uri) {
		if ("file".equals(uri.getScheme())) {
			return uri.getPath();
		}
		if (!"content".equals(uri.getScheme()) || uri.getAuthority() == null) {
			return null;
		}
		final String authority = uri.getAuthority().substring(uri.getAuthority().lastIndexOf('@') + 1);
		final ProviderInfo provider = context.getPackageManager().resolveContentProvider(authority, 0);
		return provider != null && context.getPackageName().equals(provider.packageName) ? null : uri.toString();
	}

	/* These two ask another app, and are for Qt's thread. */

	public static String type(Context context, String address) {
		try {
			return context.getContentResolver().getType(Uri.parse(address));
		} catch (RuntimeException e) {
			return null;
		}
	}

	/* Of Android's own two providers alone, and where the sender could let the
	 * program at the file: else it could name one that it may not read itself. */
	public static String path(Context context, String address) {
		final Uri uri = Uri.parse(address);
		try {
			if (context.checkCallingOrSelfUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION)
			        != PackageManager.PERMISSION_GRANTED) {
				return null;
			}
			if ("com.android.externalstorage.documents".equals(uri.getAuthority())) {
				/* "primary:Music/set.mp3", or a card's name for "primary". */
				final String[] parts = DocumentsContract.getDocumentId(uri).split(":", 2);
				final String root = "primary".equals(parts[0]) ? Environment.getExternalStorageDirectory().getPath()
				                                               : "/storage/" + parts[0];
				return parts.length < 2 ? null : root + "/" + parts[1];
			}
			if (!MediaStore.AUTHORITY.equals(uri.getAuthority())) {
				return null;
			}
			try (Cursor row = context.getContentResolver().query(uri, new String[] {"_data"}, null, null, null)) {
				return row != null && row.moveToFirst() ? row.getString(0) : null;
			}
		} catch (RuntimeException e) {
			return null;
		}
	}
}
