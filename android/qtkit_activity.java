package org.qtproject.qt.android;

import android.app.Activity;
import android.app.Application;
import android.content.ComponentCallbacks;
import android.content.res.Configuration;
import android.graphics.PixelFormat;
import android.graphics.SurfaceTexture;
import android.media.Image;
import android.media.ImageReader;
import android.os.Bundle;
import android.os.Handler;
import android.os.HandlerThread;
import android.os.Looper;
import android.os.SystemClock;
import android.util.Log;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.TextureView;
import android.view.View;
import android.view.ViewGroup;

import java.util.Collections;
import java.util.Map;
import java.util.Set;
import java.util.WeakHashMap;

/*
 * What Qt is not told of its activity, or never hears the end of
 * (project.md, *The activity*); brought into a program's package by
 * qtkit.pri and used by src/qtkit_activity.cpp and src/qtkit_text_size.cpp.
 *
 * In Qt's package because QtNative.activity(), QtRootLayout, QtWindow, its two
 * kinds of surface and QtDisplayManager are package private: a Qt that changes
 * them fails the build, where reflection would go quiet on a phone.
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
	/* One for each window, as two cannot draw into the same. Made on first need
	 * and kept: Qt may still be drawing into it. */
	private static final Map<View, ImageReader> spares = new WeakHashMap<>();

	/* A thread of its own: what it looks for has both others standing still. */
	private static synchronized Handler watch() {
		if (watch == null) {
			final HandlerThread thread = new HandlerThread("qtkit surface watch");
			thread.start();
			watch = new Handler(thread.getLooper());
		}
		return watch;
	}

	/* From Qt's thread, each second while the program is behind. */
	public static void beat() {
		beaten = SystemClock.uptimeMillis();
	}

	public static boolean watch_stops() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		watch();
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
		final int windows = feed(activity.getWindow().getDecorView());
		/* Not by Qt's log, whose thread is the one that waits. */
		Log.w("qtkit.activity", "Qt's thread silent for over " + SILENT_MS + " ms with the activity stopped; "
		      + windows + " window(s) given a surface nobody sees");
	}

	private static synchronized Surface spare(View window) {
		ImageReader spare = spares.get(window);
		if (spare == null) {
			spare = ImageReader.newInstance(64, 64, PixelFormat.RGBA_8888, 2);
			spare.setOnImageAvailableListener(reader -> {
				final Image image = reader.acquireLatestImage();
				if (image != null) {
					image.close();
				}
			}, watch());
			spares.put(window, spare);
		}
		return spare.getSurface();
	}

	private static int feed(View view) {
		int windows = 0;
		if (view instanceof QtWindow) {
			((QtWindow) view).onSurfaceChanged(spare(view));
			windows++;
		}
		if (view instanceof ViewGroup) {
			final ViewGroup group = (ViewGroup) view;
			for (int i = 0; i < group.getChildCount(); i++) {
				windows += feed(group.getChildAt(i));
			}
		}
		return windows;
	}

	/*
	 * The window's size as it is now. Qt drops what Android says of it from
	 * when its platform is made until its first event is handled, seconds later
	 * on a slow phone. Laid out or turned in between, the program had a screen
	 * of no size with nothing drawn, or the size of the way the phone was held
	 * before. The size Qt has already changes nothing.
	 */
	public static boolean tell_size() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		activity.runOnUiThread(() -> {
			final ViewGroup content = activity.findViewById(android.R.id.content);
			for (int i = 0; content != null && i < content.getChildCount(); i++) {
				final View view = content.getChildAt(i);
				if (view instanceof QtRootLayout && view.getWidth() > 0 && view.getHeight() > 0) {
					QtDisplayManager.handleLayoutSizeChanged(view.getWidth(), view.getHeight());
				}
			}
		});
		return true;
	}

	private static final int ANSWER_MS = 1000;

	/* On Android's thread; must not wait for Qt's, which answers by
	 * answered(). */
	private static native void ask(int number);

	/* Android's thread's alone, but for the answer. */
	private static Handler front;
	private static int asked;
	private static volatile int answered;
	/* What a window draws on, a view for each; it goes with its view. */
	private static final Set<View> known = Collections.newSetFromMap(new WeakHashMap<>());

	/* From Qt's thread, the number it was asked. */
	public static void answered(int number) {
		answered = number;
	}

	/*
	 * A window's surface, which Qt can miss. Qt's thread asks Android's for one
	 * and only then notes that it has asked; a surface that comes before the
	 * note is passed over, and the thread waits for it for good. So whenever
	 * Android has made one, Qt's thread is asked to answer, and where it does
	 * not within a second it is told of the surface again, by the call that
	 * told it first. A thread that was only busy draws once more, so each next
	 * time comes after twice as long.
	 */
	public static boolean watch_surfaces() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		activity.runOnUiThread(() -> {
			front = new Handler(Looper.getMainLooper());
			final View top = activity.getWindow().getDecorView();
			top.getViewTreeObserver().addOnGlobalLayoutListener(() -> find_surfaces(top));
			find_surfaces(top);
		});
		return true;
	}

	private static void find_surfaces(View view) {
		if (view instanceof QtSurface) {
			if (known.add(view)) {
				watch_surface((QtSurface) view);
			}
		} else if (view instanceof QtTextureView) {
			if (known.add(view)) {
				watch_surface((QtTextureView) view);
			}
		} else if (view instanceof ViewGroup) {
			final ViewGroup group = (ViewGroup) view;
			for (int i = 0; i < group.getChildCount(); i++) {
				find_surfaces(group.getChildAt(i));
			}
		}
	}

	/* The first window's. */
	private static void watch_surface(QtSurface view) {
		final SurfaceHolder holder = view.getHolder();
		final Runnable again = () -> view.surfaceCreated(holder);
		holder.addCallback(new SurfaceHolder.Callback() {
			@Override
			public void surfaceCreated(SurfaceHolder made) {
				ask_after(view, again);
			}

			@Override
			public void surfaceChanged(SurfaceHolder changed, int format, int width, int height) {
			}

			@Override
			public void surfaceDestroyed(SurfaceHolder gone) {
			}
		});
		/* There before it was found: its making was not heard here. */
		if (has_surface(view)) {
			ask_after(view, again);
		}
	}

	/* And every later one's, which has a single listener: Qt's own. */
	private static void watch_surface(QtTextureView view) {
		final Runnable again = () -> view.onSurfaceTextureAvailable(view.getSurfaceTexture(), view.getWidth(), view.getHeight());
		view.setSurfaceTextureListener(new TextureView.SurfaceTextureListener() {
			@Override
			public void onSurfaceTextureAvailable(SurfaceTexture texture, int width, int height) {
				view.onSurfaceTextureAvailable(texture, width, height);
				ask_after(view, again);
			}

			@Override
			public void onSurfaceTextureSizeChanged(SurfaceTexture texture, int width, int height) {
				view.onSurfaceTextureSizeChanged(texture, width, height);
			}

			@Override
			public boolean onSurfaceTextureDestroyed(SurfaceTexture texture) {
				return view.onSurfaceTextureDestroyed(texture);
			}

			@Override
			public void onSurfaceTextureUpdated(SurfaceTexture texture) {
				view.onSurfaceTextureUpdated(texture);
			}
		});
		if (has_surface(view)) {
			ask_after(view, again);
		}
	}

	private static boolean has_surface(View view) {
		if (!view.isAttachedToWindow()) {
			return false;
		}
		return view instanceof QtSurface ? ((QtSurface) view).getHolder().getSurface().isValid()
		                                 : ((QtTextureView) view).isAvailable();
	}

	private static void ask_after(View view, Runnable again) {
		final int number = ++asked;
		ask(number);
		final long since = SystemClock.uptimeMillis();
		front.postDelayed(() -> look_for_answer(view, again, number, since), ANSWER_MS);
	}

	private static void look_for_answer(View view, Runnable again, int number, long since) {
		/* A surface gone meanwhile is asked after anew when it is back. */
		if (answered - number >= 0 || !has_surface(view)) {
			return;
		}
		final long silent = SystemClock.uptimeMillis() - since;
		/* Not by Qt's log, whose thread is the one that waits. */
		Log.w("qtkit.activity", "Qt's thread silent for " + silent + " ms after a window's surface was made; told of it again");
		again.run();
		front.postDelayed(() -> look_for_answer(view, again, number, since), silent);
	}

	private static final int END_MS = 1000;

	/*
	 * The end of the activity, swiped away among the recent ones say. Qt ends
	 * the process there, on Android's thread, which waits for Qt's; and that
	 * one, closing its windows, may paint once more and wait for a surface,
	 * which Android's thread alone would make. The process stayed, and every
	 * later start stood at its picture. So once the end has taken a second the
	 * windows are given a surface from a thread that waits for neither.
	 */
	public static boolean watch_end() {
		final Activity activity = QtNative.activity();
		if (activity == null) {
			return false;
		}
		activity.getApplication().registerActivityLifecycleCallbacks(new Application.ActivityLifecycleCallbacks() {
			@Override
			public void onActivityDestroyed(Activity which) {
				if (which != activity || which.isChangingConfigurations()) {
					return;
				}
				final Handler end = new Handler(watch().getLooper());
				end.postDelayed(new Runnable() {
					@Override
					public void run() {
						final int windows = feed(which.getWindow().getDecorView());
						Log.w("qtkit.activity", "the program has not ended a while after its activity; "
						      + windows + " window(s) given a surface nobody sees");
						end.postDelayed(this, END_MS);
					}
				}, END_MS);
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
		});
		return true;
	}
}
