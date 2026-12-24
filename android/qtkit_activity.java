package org.qtproject.qt.android;

import android.app.Activity;
import android.app.Application;
import android.content.ComponentCallbacks;
import android.content.res.Configuration;
import android.graphics.PixelFormat;
import android.media.Image;
import android.media.ImageReader;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.view.Surface;
import android.view.View;
import android.view.ViewGroup;

/*
 * What Qt is not told of its activity, or never hears the end of
 * (project.md, *The activity*); brought into a program's package by
 * qtkit.pri and used by src/qtkit_activity.cpp and src/qtkit_text_size.cpp.
 *
 * In Qt's package because QtNative.activity(), QtWindow and
 * QtDisplayManager.updateScreenDensity() are package private: a Qt that
 * changes them fails the build, where reflection would go quiet on a phone.
 */
public final class qtkit_activity {
	private qtkit_activity() {
	}

	/* On Android's thread; must not wait for Qt's. */
	private static native void scale_changed();

	/*
	 * A view in Qt's window hears the activity's configuration once the
	 * activity has the new one, which Qt does not wait for. It has no size
	 * and draws nothing.
	 */
	public static boolean watch_scale() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		activity.runOnUiThread(() -> {
			final View watcher = new View(activity) {
				private int density = getResources().getConfiguration().densityDpi;

				@Override
				protected void onConfigurationChanged(Configuration now) {
					super.onConfigurationChanged(now);
					if (now.densityDpi == density) {
						return;
					}
					density = now.densityDpi;
					/* Once the rest of the window has heard of it too. */
					post(() -> scale_changed());
				}
			};
			((ViewGroup) activity.getWindow().getDecorView()).addView(watcher, 0, 0);
		});
		return true;
	}

	/* The density from the activity as it is now. On Qt's thread. */
	public static void read_scale() {
		final Activity activity = QtNative.activity();
		if (activity != null) {
			QtDisplayManager.updateScreenDensity(activity);
		}
	}

	/* On Android's thread; must not wait for Qt's. */
	private static native void text_changed(float scale);

	/* The owner's text size, whenever it changes. The program may be back in
	 * front before Android has told it, and need not have been away. */
	public static boolean watch_text() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		activity.runOnUiThread(() -> activity.registerComponentCallbacks(new ComponentCallbacks() {
			private float scale = activity.getResources().getConfiguration().fontScale;

			@Override
			public void onConfigurationChanged(Configuration now) {
				if (now.fontScale != scale) {
					scale = now.fontScale;
					text_changed(scale);
				}
			}

			@Override
			@SuppressWarnings("deprecation")
			public void onLowMemory() {
			}
		}));
		return true;
	}

	private static final int SILENT_MS = 4000;
	private static final int LOOK_MS = 2000;

	private static volatile long beaten = SystemClock.uptimeMillis();
	/* The activity while it is stopped, and null otherwise. */
	private static volatile Activity stopped;
	private static Handler watch;
	/* Made on first need and kept: Qt may still be drawing into it. */
	private static ImageReader spare;

	/* From Qt's thread, each second while the program is behind. */
	public static void beat() {
		beaten = SystemClock.uptimeMillis();
	}

	public static boolean watch_stops() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		final HandlerThread thread = new HandlerThread("qtkit surface watch");
		thread.start();
		watch = new Handler(thread.getLooper());
		activity.getApplication().registerActivityLifecycleCallbacks(new Application.ActivityLifecycleCallbacks() {
			@Override
			public void onActivityStarted(Activity which) {
				if (which == stopped) {
					stopped = null;
				}
			}

			@Override
			public void onActivityStopped(Activity which) {
				if (which != QtNative.activity()) {
					return;
				}
				beat();
				stopped = which;
				look_later(which);
			}

			@Override
			public void onActivityDestroyed(Activity which) {
				if (which == stopped) {
					stopped = null;
				}
			}

			@Override
			public void onActivityCreated(Activity which, Bundle state) {
			}

			@Override
			public void onActivityResumed(Activity which) {
			}

			@Override
			public void onActivityPaused(Activity which) {
			}

			@Override
			public void onActivitySaveInstanceState(Activity which, Bundle state) {
			}
		});
		return true;
	}

	private static void look_later(Activity activity) {
		final long due = SystemClock.uptimeMillis() + LOOK_MS;
		watch.postDelayed(() -> look(activity, due), LOOK_MS);
	}

	private static void look(Activity activity, long due) {
		watch.removeCallbacksAndMessages(null);
		if (stopped != activity) {
			return;
		}
		/* Late, it was stood still itself: Android freezes the whole process
		 * after a minute or so behind, and Qt's thread has not had its turn
		 * since. A thread that does wait is found by the looks after. */
		if (SystemClock.uptimeMillis() - due > LOOK_MS) {
			beat();
		}
		if (SystemClock.uptimeMillis() - beaten > SILENT_MS) {
			activity.runOnUiThread(() -> release(activity));
		}
		look_later(activity);
	}

	/* A surface nobody sees, which ends the wait; the suspend queued behind
	 * it takes it away again, and starting brings the real one. */
	private static void release(Activity activity) {
		if (stopped != activity) {
			return;
		}
		if (spare == null) {
			spare = ImageReader.newInstance(64, 64, PixelFormat.RGBA_8888, 2);
			spare.setOnImageAvailableListener(reader -> {
				final Image image = reader.acquireLatestImage();
				if (image != null) {
					image.close();
				}
			}, new Handler(Looper.getMainLooper()));
		}
		final int windows = feed(activity.getWindow().getDecorView(), spare.getSurface());
		/* Not by Qt's log, whose thread is the one that waits. */
		Log.w("qtkit.activity", "Qt's thread silent for over " + SILENT_MS + " ms with the activity stopped; "
		      + windows + " window(s) given a surface nobody sees");
	}

	private static int feed(View view, Surface surface) {
		int windows = 0;
		if (view instanceof QtWindow) {
			((QtWindow) view).onSurfaceChanged(surface);
			windows++;
		}
		if (view instanceof ViewGroup) {
			final ViewGroup group = (ViewGroup) view;
			for (int i = 0; i < group.getChildCount(); i++) {
				windows += feed(group.getChildAt(i), surface);
			}
		}
		return windows;
	}
}
