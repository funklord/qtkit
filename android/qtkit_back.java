package se.vibes.qtkit;

import android.app.Activity;
import android.app.Application;
import android.content.Context;
import android.os.Build;
import android.os.Bundle;
import android.view.KeyEvent;
import android.view.Window;
import android.window.OnBackInvokedCallback;
import android.window.OnBackInvokedDispatcher;

import java.lang.reflect.InvocationTargetException;
import java.lang.reflect.Proxy;

/*
 * Takes Back before Qt does (project.md, *Back*); brought into a program's
 * package by qtkit.pri and used by src/qtkit_back_key.cpp, with nothing for
 * the program to say.
 *
 * Qt hands Back to its own thread and keeps Android's waiting for the
 * answer. Its own may be waiting for Android's at that moment, to be given
 * the surface of a drop-down it has just opened, and then neither ever goes
 * on.
 *
 * It comes in two ways: as a key, and, from Android 13 on and unless the
 * manifest turns that off, to a callback registered with the window. A
 * swipe is then the callback alone, and the key is both. The window's own
 * callback is wrapped for the first, rather than an activity made of our
 * own, because a home-screen icon names its activity.
 *
 * And the Menu key, the one other Qt waits for an answer to: a menu opened by
 * its press was being given its surface as the release came, and Android ended
 * the program (beerssh, 2026-12-17).
 */
public final class qtkit_back {
	private qtkit_back() {
	}

	/* Must not wait for Qt's thread. */
	private static native void pressed();
	private static native void menu(boolean down, boolean repeat);

	/* All of these on Android's own thread. */
	private static OnBackInvokedCallback invoked;
	private static boolean key_down;
	private static boolean given;

	/* False where there is no window to take it from, as in a service. */
	public static boolean take(Context context) {
		if (!(context instanceof Activity)) {
			return false;
		}
		final Activity activity = (Activity) context;
		activity.runOnUiThread(() -> {
			final Window window = activity.getWindow();
			final Window.Callback theirs = window.getCallback();
			window.setCallback((Window.Callback) Proxy.newProxyInstance(
			        qtkit_back.class.getClassLoader(), new Class<?>[] {Window.Callback.class},
			        (proxy, method, arguments) -> {
				if (method.getName().equals("dispatchKeyEvent")
				        && key((KeyEvent) arguments[0])) {
					return true;
				}
				if (method.getName().equals("onWindowFocusChanged") && (Boolean) arguments[0]) {
					register(activity);
				}
				try {
					return method.invoke(theirs, arguments);
				} catch (InvocationTargetException e) {
					throw e.getCause();
				}
			}));
			register(activity);
			if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU) {
				follow(activity);
			}
		});
		return true;
	}

	/* An intent to the program in front pauses it and resumes it with the focus
	 * where it was: Qt's was the latest again, and a Back as a drop-down opened
	 * stopped the program for good. */
	private static void follow(Activity activity) {
		activity.registerActivityLifecycleCallbacks(new Application.ActivityLifecycleCallbacks() {
			@Override
			public void onActivityPostResumed(Activity which) {
				register(activity);
			}

			@Override
			public void onActivityCreated(Activity which, Bundle state) {
			}

			@Override
			public void onActivityStarted(Activity which) {
			}

			@Override
			public void onActivityResumed(Activity which) {
			}

			@Override
			public void onActivityPaused(Activity which) {
			}

			@Override
			public void onActivityStopped(Activity which) {
			}

			@Override
			public void onActivitySaveInstanceState(Activity which, Bundle state) {
			}

			@Override
			public void onActivityDestroyed(Activity which) {
			}
		});
	}

	/* The latest registered is asked first. Qt registers its own each time
	 * the program is resumed, before the window has the focus; the keyboard
	 * as it is shown, and so goes before this one. */
	private static void register(Activity activity) {
		if (Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU) {
			return;
		}
		final OnBackInvokedDispatcher dispatcher = activity.getOnBackInvokedDispatcher();
		if (invoked == null) {
			invoked = () -> {
				given = key_down;
				pressed();
			};
		} else {
			dispatcher.unregisterOnBackInvokedCallback(invoked);
		}
		dispatcher.registerOnBackInvokedCallback(OnBackInvokedDispatcher.PRIORITY_DEFAULT, invoked);
	}

	/* One Back is one call, as the key is let go of; a press held is nothing
	 * more, a cancelled one is nothing, and one the callback has had is done. */
	private static boolean key(KeyEvent event) {
		if (event.getKeyCode() == KeyEvent.KEYCODE_MENU) {
			menu(event.getAction() == KeyEvent.ACTION_DOWN, event.getRepeatCount() > 0);
			return true;
		}
		if (event.getKeyCode() != KeyEvent.KEYCODE_BACK) {
			return false;
		}
		if (event.getAction() == KeyEvent.ACTION_DOWN) {
			if (event.getRepeatCount() == 0) {
				key_down = true;
				given = false;
			}
		} else if (event.getAction() == KeyEvent.ACTION_UP) {
			if (!given && !event.isCanceled()) {
				pressed();
			}
			key_down = given = false;
		}
		return true;
	}
}
