package se.vibes.qtkit;

import android.app.Activity;
import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.content.BroadcastReceiver;
import android.content.Context;
import android.content.Intent;
import android.content.IntentFilter;
import android.content.pm.PackageManager;
import android.os.Build;
import android.service.notification.StatusBarNotification;
import android.util.Log;

import java.io.File;
import java.io.IOException;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.util.ArrayList;
import java.util.Arrays;
import java.util.List;
import java.util.UUID;

/*
 * Android's calls for the program's own notifications (project.md, *The Android
 * notifier*); brought into a program's package by qtkit.pri. What is said, and
 * when the person is asked, is src/qtkit_android_notifier.cpp's.
 */
public final class qtkit_notifier {
	private qtkit_notifier() {
	}

	private static final String TAG = "qtkit.notifier";
	private static final String PERMISSION = "android.permission.POST_NOTIFICATIONS";
	private static final String ACTION = "se.vibes.qtkit.NOTIFICATION";
	/* On the intent a tap brings. */
	private static final String KEY = "se.vibes.qtkit.notification";
	private static final String ACT = "se.vibes.qtkit.act";
	private static final String TAP = "se.vibes.qtkit.tap";
	private static final int HEARD = 50;
	/* Every one is known by its tag, the key, and all have this number, by
	 * which they are told from the program's other ones. */
	private static final int ID = 0x71746b;
	private static final int MOST_BUTTONS = 3;

	private static boolean listening;

	/* On Android's thread; must not wait for Qt's. `act` is null for one that
	 * is gone with nothing chosen. */
	private static native void told(String key, String act);

	private static NotificationManager manager(Context context) {
		return context.getSystemService(NotificationManager.class);
	}

	/* There once the person has been asked. Where no backup takes it: put back
	 * on a new phone, whose Android has asked nobody, it had them never asked. */
	private static File asked(Context context) {
		return new File(context.getNoBackupFilesDir(), "qtkit_asked_to_notify");
	}

	/* 1 shown when posted, 0 not, and Android would ask the person, -1 not.
	 * Before Android 13 there is no permission, only the person's switch. */
	public static int may(Context context) {
		if (manager(context).areNotificationsEnabled()) {
			return 1;
		}
		if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU
		        || context.checkSelfPermission(PERMISSION) == PackageManager.PERMISSION_GRANTED) {
			return -1;
		}
		if (!declared(context)) {
			Log.w(TAG, "the manifest does not have " + PERMISSION + ": Android shows no notification and asks nobody");
			return -1;
		}
		/* True once somebody else in the program has asked and was refused. */
		final boolean refused = context instanceof Activity
		        && ((Activity) context).shouldShowRequestPermissionRationale(PERMISSION);
		return refused || asked(context).exists() ? -1 : 0;
	}

	private static boolean declared(Context context) {
		try {
			final String[] all = context.getPackageManager()
			        .getPackageInfo(context.getPackageName(), PackageManager.GET_PERMISSIONS).requestedPermissions;
			return all != null && Arrays.asList(all).contains(PERMISSION);
		} catch (PackageManager.NameNotFoundException e) {
			return false;
		}
	}

	public static void was_asked(Context context) {
		try {
			asked(context).createNewFile();
		} catch (IOException e) {
			Log.w(TAG, "that the person was asked cannot be kept: " + e);
		}
	}

	/* The key of the one whose tap this intent is, or null, and each tap is
	 * heard once. The mark is taken off the intent, for the program turned on its
	 * side; Android keeps the intent as it was sent, and gives it again to a
	 * program that it had ended and starts anew: the one it was first started
	 * by, so the last ones heard are kept in a file, and not only the last. */
	public static String tapped(Context context, Intent intent) {
		final String key = intent.getStringExtra(KEY);
		if (key == null || (intent.getFlags() & Intent.FLAG_ACTIVITY_LAUNCHED_FROM_HISTORY) != 0) {
			return null;
		}
		intent.removeExtra(KEY);
		final String tap = intent.getStringExtra(TAP);
		if (tap == null) {
			return key;
		}
		final File kept = new File(context.getNoBackupFilesDir(), "qtkit_tap_heard");
		try {
			final List<String> heard = new ArrayList<>();
			if (kept.exists()) {
				heard.addAll(Files.readAllLines(kept.toPath(), StandardCharsets.UTF_8));
			}
			if (heard.contains(tap)) {
				return null;
			}
			heard.add(tap);
			Files.write(kept.toPath(), heard.subList(Math.max(0, heard.size() - HEARD), heard.size()), StandardCharsets.UTF_8);
		} catch (IOException e) {
			Log.w(TAG, "which tap was heard cannot be kept: " + e);
		}
		return key;
	}

	/* Buttons and dismissals, of those a run before this one left up too. */
	public static synchronized void listen(Context context) {
		if (listening) {
			return;
		}
		final Context application = context.getApplicationContext();
		final BroadcastReceiver receiver = new BroadcastReceiver() {
			@Override
			public void onReceive(Context from, Intent intent) {
				final String key = intent.getStringExtra(KEY);
				final String act = intent.getStringExtra(ACT);
				if (key == null) {
					return;
				}
				/* A button leaves its notification up, and it is done with. */
				if (act != null) {
					cancel(application, key);
				}
				told(key, act);
			}
		};
		if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
			application.registerReceiver(receiver, new IntentFilter(ACTION), Context.RECEIVER_NOT_EXPORTED);
		} else {
			application.registerReceiver(receiver, new IntentFilter(ACTION));
		}
		listening = true;
	}

	/* Two are the same to Android whatever their extras are, and the newer
	 * takes the older's place, unless a number or a name tells them apart. */
	private static int apart(Intent intent, String key, String act) {
		final String name = key + "\n" + act;
		if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.Q) {
			intent.setIdentifier(name);
		}
		return name.hashCode();
	}

	private static PendingIntent word(Context context, String key, String act) {
		final Intent intent = new Intent(ACTION).setPackage(context.getPackageName()).putExtra(KEY, key);
		if (act != null) {
			intent.putExtra(ACT, act);
		}
		return PendingIntent.getBroadcast(context, apart(intent, key, act), intent,
		                                  PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
	}

	/* The program's own first activity by its name. As the launcher starts it,
	 * a running one may only be brought forward and hear nothing (fuzzypickles).
	 * CLEAR_TOP, or with Android's own settings, a file chooser or a question
	 * over it Android makes a second, which Qt answers by ending the program and
	 * starting anew, with the tap lost. */
	private static PendingIntent tap(Context context, String key) {
		final Intent launch = context.getPackageManager().getLaunchIntentForPackage(context.getPackageName());
		if (launch == null) {
			return null;
		}
		final Intent open = new Intent().setComponent(launch.getComponent()).putExtra(KEY, key)
		        .putExtra(TAP, UUID.randomUUID().toString())
		        .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK | Intent.FLAG_ACTIVITY_CLEAR_TOP | Intent.FLAG_ACTIVITY_SINGLE_TOP);
		return PendingIntent.getActivity(context, apart(open, key, null), open,
		                                 PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
	}

	/* Made as it is first used, so that the settings list none that nothing
	 * uses; made again it only takes the new name. What the person set stays. */
	private static NotificationChannel channel(NotificationManager manager, int urgency, String name,
	                                           String description) {
		final String[] ids = {"qtkit_low", "qtkit_normal", "qtkit_urgent"};
		final int[] weights = {NotificationManager.IMPORTANCE_LOW, NotificationManager.IMPORTANCE_DEFAULT,
		                       NotificationManager.IMPORTANCE_HIGH};
		final NotificationChannel made = new NotificationChannel(ids[urgency], name, weights[urgency]);
		made.setDescription(description);
		manager.createNotificationChannel(made);
		return manager.getNotificationChannel(ids[urgency]);
	}

	private static int icon(Context context, int urgency) {
		final int own = context.getResources().getIdentifier("ic_notification", "drawable", context.getPackageName());
		if (own != 0) {
			return own;
		}
		return urgency == 2 ? android.R.drawable.stat_notify_error : android.R.drawable.ic_dialog_info;
	}

	/* "" where it was put up, and else why not. `buttons` is an action's key
	 * and its words, in turn. */
	public static String post(Context context, String key, String title, String body, String[] buttons,
	                          int urgency, String category, long gone_after_ms, String kind, String description) {
		try {
			final Context application = context.getApplicationContext();
			final NotificationManager manager = manager(application);
			final NotificationChannel channel = channel(manager, urgency, kind, description);
			if (channel.getImportance() == NotificationManager.IMPORTANCE_NONE) {
				return "the person has turned \"" + channel.getName() + "\" off in Android's settings";
			}
			final Notification.Builder made = new Notification.Builder(application, channel.getId())
			        .setSmallIcon(icon(application, urgency))
			        .setContentTitle(title)
			        .setContentText(body.split("\n", 2)[0])
			        .setStyle(new Notification.BigTextStyle().bigText(body))
			        .setContentIntent(tap(application, key))
			        .setDeleteIntent(word(application, key, null))
			        /* Its own, or Android puts several together by itself, and a
			         * tap on them takes all away unopened. */
			        .setGroup("qtkit " + key)
			        .setAutoCancel(true);
			if (!category.isEmpty()) {
				made.setCategory(category);
			}
			for (int i = 0; i + 1 < buttons.length && i < 2 * MOST_BUTTONS; i += 2) {
				made.addAction(new Notification.Action.Builder(null, buttons[i + 1],
				                                               word(application, key, buttons[i])).build());
			}
			if (gone_after_ms > 0) {
				made.setTimeoutAfter(gone_after_ms);
			}
			manager.notify(key, ID, made.build());
			return "";
		} catch (RuntimeException e) {
			Log.w(TAG, "not put up", e);
			return e.toString();
		}
	}

	public static void cancel(Context context, String key) {
		manager(context).cancel(key, ID);
	}

	public static String[] standing(Context context) {
		final ArrayList<String> keys = new ArrayList<>();
		for (StatusBarNotification each : manager(context).getActiveNotifications()) {
			if (each.getId() == ID && each.getTag() != null) {
				keys.add(each.getTag());
			}
		}
		return keys.toArray(new String[0]);
	}
}
